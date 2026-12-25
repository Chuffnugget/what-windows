[CmdletBinding()]
param([Parameter(Mandatory)][string]$ReleaseDirectory, [Parameter(Mandatory)][string]$Version)
. "$PSScriptRoot/Release.Common.ps1"
. "$PSScriptRoot/TestDesktop.Common.ps1"
if (!(Test-OnPrivateDesktop)) { throw 'The staged GUI tests require a private test desktop.' }
$release = (Resolve-Path -LiteralPath $ReleaseDirectory).Path
$runtime = Join-Path $release 'portable'
$tests = Join-Path $release 'test-runtime'
$logs = Join-Path $release 'validation'
$oldPath = $env:PATH
$oldPlugins = $env:QT_PLUGIN_PATH
$oldQmlImports = $env:QML_IMPORT_PATH
$oldQml2Imports = $env:QML2_IMPORT_PATH
$oldPlatformPlugins = $env:QT_QPA_PLATFORM_PLUGIN_PATH
$oldBackend = $env:QSG_RHI_BACKEND
$oldSoftwareRenderer = $env:QSG_RHI_PREFER_SOFTWARE_RENDERER
$oldFontDirectory = $env:QT_QPA_FONTDIR
$oldQuickBackend = $env:QT_QUICK_BACKEND
try {
    # Match the hosted Windows runner even on a developer PC with a hardware GPU.
    $env:QSG_RHI_BACKEND = 'd3d11'
    $env:QSG_RHI_PREFER_SOFTWARE_RENDERER = '1'
    # Native tests must use the deployment's DLLs and QML, not the Qt kit.
    $env:PATH = "$runtime;$env:SystemRoot/System32;$env:SystemRoot"
    $env:QT_PLUGIN_PATH = $runtime
    $env:QT_QPA_PLATFORM_PLUGIN_PATH = "$tests/platforms"
    $env:QML_IMPORT_PATH = $null
    $env:QML2_IMPORT_PATH = $null
    & "$PSScriptRoot/Test-ControllerRuntime.ps1" -Executable "$tests/controller_tests.exe" -LogDirectory $logs
    Write-Host 'WHAT build task: Testing hardware readers'
    Invoke-Checked "$tests/reader_tests.exe" @()
    Invoke-QtTests "$tests/flux_controls_tests.exe" "$logs/flux-controls-tests.txt"
    Invoke-QtTests "$tests/update_tests.exe" "$logs/update-tests.txt"
    Invoke-QtTests "$tests/settings_tests.exe" "$logs/settings-tests.txt"
    $env:QT_QPA_FONTDIR = Join-Path $env:SystemRoot 'Fonts'
    foreach ($name in @('desktop_tests', 'desktop_border_tests', 'desktop_grid_tests', 'desktop_module_tests')) {
        $env:QT_QUICK_BACKEND = if ($name -eq 'desktop_grid_tests') { $null } else { 'software' }
        Invoke-QtTests "$tests/$name.exe" "$logs/$name.txt" @('-platform', 'offscreen')
    }
    $nativeCases = @('startupPreservesAnExplicitWindowChoice', 'nativeDesktopQueuedShortcutCancellation',
                     'nativeDesktopFocusAndTaskbar', 'nativeDesktopOpenStaysPinned', 'nativeDesktopShortcut')
    $nativeLog = "$logs/desktop-module-native.txt"
    Invoke-QtTests "$tests/desktop_module_tests.exe" $nativeLog (@('-platform', 'windows') + $nativeCases)
    # Qt exits successfully for skipped cases. Check each data row against the native run.
    $passed = @(foreach ($line in Get-Content -LiteralPath $nativeLog) {
        if ($line -cmatch '^PASS\s+:\s+(.+)$') { $Matches[1] }
    })
    foreach ($line in Get-Content -LiteralPath "$logs/desktop_module_tests.txt") {
        if ($line -cmatch '^SKIP\s+:\s+(.+\)) Requires the native Windows platform$' -and $Matches[1] -cnotin $passed) {
            throw "Missing native Windows test result for $($Matches[1])."
        }
    }
    $env:QT_QUICK_BACKEND = $oldQuickBackend
    # The contract harness needs the configured Windows Python on PATH.
    $env:PATH = "$runtime;$oldPath"
    Write-Host 'WHAT build task: Checking the integration contract'
    & "$PSScriptRoot/Test-IntegrationContract.ps1" -Executable "$runtime/WHAT.exe" -MqttFixture "$tests/controller_tests.exe" -OutputDirectory "$logs/integration-contract" -ExpectedVersion $Version
    Write-Host 'WHAT build task: Testing packaged application startup'
    # Keep developer Qt/OpenSSL folders out of the deployment smoke test.
    $env:PATH = "$env:SystemRoot/System32;$env:SystemRoot"
    $env:QT_PLUGIN_PATH = $runtime
    $env:QT_QPA_PLATFORM_PLUGIN_PATH = "$runtime/platforms"
    $smoke = Start-Process -FilePath "$runtime/WHAT.exe" -ArgumentList @('--test-mode', '--data-dir', "`"$release/smoke-profile`"", '--quit-after', '3') -WindowStyle Hidden -PassThru -Wait -RedirectStandardError "$logs/startup.txt"
    if ($smoke.ExitCode -ne 0) { throw "Packaged startup failed ($($smoke.ExitCode))." }
} finally {
    $env:PATH = $oldPath
    $env:QT_PLUGIN_PATH = $oldPlugins
    $env:QML_IMPORT_PATH = $oldQmlImports
    $env:QML2_IMPORT_PATH = $oldQml2Imports
    $env:QT_QPA_PLATFORM_PLUGIN_PATH = $oldPlatformPlugins
    $env:QSG_RHI_BACKEND = $oldBackend
    $env:QSG_RHI_PREFER_SOFTWARE_RENDERER = $oldSoftwareRenderer
    $env:QT_QPA_FONTDIR = $oldFontDirectory
    $env:QT_QUICK_BACKEND = $oldQuickBackend
}
