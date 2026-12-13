[CmdletBinding()]
param([Parameter(Mandatory)][string]$ReleaseDirectory)
. "$PSScriptRoot/Release.Common.ps1"
. "$PSScriptRoot/Release.Stage.ps1"
$release = (Resolve-Path -LiteralPath $ReleaseDirectory).Path

function Invoke-StagedRuntimeTests {
    $sources = Get-SourceHashes
    if ($sources.Count -ne @($state.sources.PSObject.Properties).Count) { throw 'Source files changed since compilation.' }
    foreach ($entry in $state.sources.PSObject.Properties) {
        if (!$sources.Contains($entry.Name) -or $sources[$entry.Name] -ne $entry.Value) { throw "Source changed since compilation: $($entry.Name)" }
    }
    $runtime = Join-Path $release 'portable'
    $tests = Join-Path $release 'test-runtime'
    $logs = Join-Path $release 'validation'
    New-Item -ItemType Directory -Path $logs -Force | Out-Null
    foreach ($folder in @($runtime, $tests)) {
        $hashes = Get-Content -LiteralPath "$folder/SHA256SUMS.json" -Raw | ConvertFrom-Json
        $files = @(Get-ChildItem -LiteralPath $folder -Recurse -File | Where-Object Name -ne 'SHA256SUMS.json')
        if ($files.Count -ne @($hashes.PSObject.Properties).Count) { throw "Runtime file set changed: $folder" }
        foreach ($entry in $hashes.PSObject.Properties) {
            $path = Join-Path $folder $entry.Name
            if (!(Test-Path -LiteralPath $path) -or (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash -ne $entry.Value) {
                throw "Runtime changed since compilation: $path"
            }
        }
        & "$PSScriptRoot/Test-RuntimeArchitecture.ps1" -Runtime $folder -Architecture $state.architecture
    }
    $shell = (Get-Process -Id $PID).Path
    $worker = Join-Path $PSScriptRoot 'Invoke-StagedTestPrograms.ps1'
    & "$PSScriptRoot/Invoke-TestDesktop.ps1" -Executable $shell -Arguments @(
        '-NoProfile', '-NonInteractive', '-ExecutionPolicy', 'Bypass', '-File', $worker,
        '-ReleaseDirectory', $release, '-Version', $state.version)
}

$stageLock = Open-ReleaseStageLock $release
try {
    $state = Get-Content -LiteralPath "$release/release.json" -Raw | ConvertFrom-Json
    $native = if ($env:PROCESSOR_ARCHITEW6432) { $env:PROCESSOR_ARCHITEW6432 } else { $env:PROCESSOR_ARCHITECTURE }
    if ($state.architecture -eq 'arm64' -and $native -ne 'ARM64') { throw 'ARM64 runtime tests require a Windows ARM64 PC.' }
    if ($state.architecture -notin @('x64', 'arm64')) { throw 'Invalid release architecture.' }
    if ($state.version -ne (Get-ProjectVersion)) { throw 'Release version differs from this checkout.' }
    $suffix = if ($state.architecture -eq 'x64') { '' } else { '-arm64' }
    $latest = Join-Path $ProjectRoot "build/latest-release$suffix.json"
    Set-ReleaseTestState $release $state $latest 'running'
    try {
        Invoke-StagedRuntimeTests
    } catch {
        Set-ReleaseTestState $release $state $latest 'failed'
        throw
    }
    Set-ReleaseTestState $release $state $latest 'passed'
    Write-Host "Runtime tests passed: $($state.architecture)" -ForegroundColor Green
} finally {
    $stageLock.Dispose()
}
