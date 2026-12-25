[CmdletBinding()]
param([Parameter(Mandatory)][string]$Executable,
      [string]$LogDirectory = (Join-Path ([IO.Path]::GetTempPath()) ('WHAT-controller-' + [guid]::NewGuid().ToString('N'))))
. "$PSScriptRoot/Release.Common.ps1"
. "$PSScriptRoot/TestDesktop.Common.ps1"
$Executable = (Resolve-Path -LiteralPath $Executable).Path
$LogDirectory = [IO.Path]::GetFullPath($LogDirectory)
if (!(Test-OnPrivateDesktop)) {
    & "$PSScriptRoot/Invoke-TestDesktop.ps1" -Executable (Get-Process -Id $PID).Path -Arguments @(
        '-NoProfile','-NonInteractive','-ExecutionPolicy','Bypass','-File',$PSCommandPath,
        '-Executable',$Executable,'-LogDirectory',$LogDirectory)
    return
}
New-Item -ItemType Directory -Path $LogDirectory -Force | Out-Null
$clipboardCases = @('diagnosticReportPrivacyAndWorker', 'overviewInstallationEditingAndPairing',
                    'haEntityCopyUsesConfirmedRegistryId', 'diagnosticScrolling')
$inventory = @(Invoke-Checked $Executable @('-platform','offscreen','-functions'))
$cases = @(foreach ($line in $inventory) {
    if ($line -cmatch '^(\w+)\(\)$') { $Matches[1] }
    elseif ($line.Trim() -match '\(\)') { throw "Unrecognised Qt test name in inventory: $line" }
})
foreach ($name in $clipboardCases) {
    if ($name -cnotin $cases) { throw "Controller test inventory is missing $name." }
}
$native = @($cases | Where-Object { $_ -cnotin $clipboardCases })
if (!$native.Count) { throw 'Controller test inventory contains no native window tests.' }
# The Win32 clipboard belongs to the input desktop. Use Qt's in-memory clipboard for those cases.
# Preserve the rest of the suite's original order and include newly added tests automatically.
$previousBackend = $env:QT_QUICK_BACKEND
$previousFontDirectory = $env:QT_QPA_FONTDIR
$previousScale = $env:QT_SCALE_FACTOR
try {
    $env:QT_QUICK_BACKEND = 'software'
    $env:QT_QPA_FONTDIR = Join-Path $env:SystemRoot 'Fonts'
    Invoke-QtTests $Executable "$LogDirectory/controller-clipboard-tests.txt" (@('-platform','offscreen') + $clipboardCases)
    # Exercise both software clipping and fractional scaling independently of host DPI.
    foreach ($scale in @('1', '1.75')) {
        $env:QT_SCALE_FACTOR = $scale
        Invoke-QtTests $Executable "$LogDirectory/wizard-film-$scale.txt" @('-platform','offscreen','wizardFilmRespectsViewport')
    }
} finally {
    $env:QT_SCALE_FACTOR = $previousScale
    $env:QT_QUICK_BACKEND = $previousBackend
    $env:QT_QPA_FONTDIR = $previousFontDirectory
}
Invoke-QtTests $Executable "$LogDirectory/controller-tests.txt" (@('-platform','windows') + $native)
