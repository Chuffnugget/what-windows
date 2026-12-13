[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Executable,
    [string]$QtBin,
    [string]$OpenSslBin
)

$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/../scripts/TestDesktop.Common.ps1"
if (!(Test-OnPrivateDesktop)) {
    $childArgs = @('-NoProfile', '-NonInteractive', '-ExecutionPolicy', 'Bypass', '-File',
                   $PSCommandPath, '-Executable', $Executable)
    if ($QtBin) { $childArgs += @('-QtBin', $QtBin) }
    if ($OpenSslBin) { $childArgs += @('-OpenSslBin', $OpenSslBin) }
    & "$PSScriptRoot/../scripts/Invoke-TestDesktop.ps1" -Executable (Get-Process -Id $PID).Path -Arguments $childArgs
    return
}
$executablePath = (Resolve-Path -LiteralPath $Executable).Path
$tempRoot = [IO.Path]::GetFullPath([IO.Path]::GetTempPath())
$profilePath = Join-Path $tempRoot ("what-dev-handoff-" + [guid]::NewGuid().ToString('N'))
$null = New-Item -ItemType Directory -Path $profilePath
$lockPath = Join-Path $profilePath 'app.lock'

function Start-TestInstance([int]$QuitAfter) {
    $start = [Diagnostics.ProcessStartInfo]::new()
    $start.FileName = $executablePath
    $start.Arguments = '--test-mode --data-dir "' + $profilePath + '" --quit-after ' + $QuitAfter
    $start.UseShellExecute = $false
    $start.CreateNoWindow = $true
    $process = [Diagnostics.Process]::Start($start)
    $null = $process.Handle
    return $process
}

function Wait-ForProfileOwner([Diagnostics.Process]$Process) {
    $timeout = [Diagnostics.Stopwatch]::StartNew()
    while ($timeout.Elapsed.TotalSeconds -lt 30) {
        if ($Process.HasExited) { throw "PID $($Process.Id) exited before acquiring its profile." }
        $owner = Get-Content -LiteralPath $lockPath -TotalCount 1 -ErrorAction SilentlyContinue
        if ($owner -eq [string]$Process.Id) { return }
        Start-Sleep -Milliseconds 25
    }
    throw "PID $($Process.Id) never acquired its profile."
}

$first = $second = $null
$previousPlatform = $env:QT_QPA_PLATFORM
$previousPath = $env:PATH
try {
    # Both instances need real native window handles for the graceful quit message.
    $env:QT_QPA_PLATFORM = 'windows'
    $env:PATH = (@($QtBin, $OpenSslBin, $previousPath) | Where-Object { $_ }) -join ';'
    $listener = [Net.Sockets.TcpListener]::new([Net.IPAddress]::Loopback, 0)
    $listener.Start()
    try { $port = $listener.LocalEndpoint.Port } finally { $listener.Stop() }
    @"
format: WHAT settings
version: 1
settings:
  port: $port
  sources/hwinfo: false
  modules/windows/enabled: false
"@ | Set-Content -LiteralPath (Join-Path $profilePath 'test-settings.yaml') -Encoding ascii
    $first = Start-TestInstance 90
    Wait-ForProfileOwner $first
    $second = Start-TestInstance 2
    if (!$first.WaitForExit(30000)) { throw 'The previous development session stayed open.' }
    if ($first.ExitCode -ne 0) { throw "The previous session exited with $($first.ExitCode)." }
    Wait-ForProfileOwner $second
    if (!$second.WaitForExit(20000) -or $second.ExitCode -ne 0) {
        throw 'The replacement development session did not shut down cleanly.'
    }
    Write-Host 'PASS: the development build gracefully takes over the same profile.'
} finally {
    foreach ($process in @($second, $first)) {
        if (!$process) { continue }
        if (!$process.HasExited) { $process.Kill(); $process.WaitForExit() }
        $process.Dispose()
    }
    $env:QT_QPA_PLATFORM = $previousPlatform
    $env:PATH = $previousPath
    $resolvedProfile = (Resolve-Path -LiteralPath $profilePath).Path
    if ([IO.Path]::GetDirectoryName($resolvedProfile) -ne $tempRoot.TrimEnd('\') -or
        [IO.Path]::GetFileName($resolvedProfile) -notmatch '^what-dev-handoff-[0-9a-f]{32}$') {
        throw "Unexpected test profile path: $resolvedProfile"
    }
    Remove-Item -LiteralPath $resolvedProfile -Recurse -Force
}
