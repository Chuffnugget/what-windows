function Invoke-ReleaseStageRetention {
    try {
        Write-Host 'WHAT build task: Checking old staging payloads'
        & "$PSScriptRoot/Clear-ReleaseStaging.ps1" -Apply | Out-Null
    } catch {
        # A busy folder or broken old locator must never turn a successful build into a failure.
        Write-Host "Staging cleanup skipped: $($_.Exception.Message)"
    }
}

# Packaging and validation must agree on the same staging directory, including on a retry.
function Open-ReleaseStageLock([string]$Directory) {
    $path = Join-Path $Directory '.validation.lock'
    try {
        return [IO.File]::Open($path, [IO.FileMode]::OpenOrCreate, [IO.FileAccess]::ReadWrite, [IO.FileShare]::None)
    } catch [IO.IOException] {
        throw "Cannot lock release staging directory '$Directory'. Check for another validation or packaging run. $($_.Exception.Message)"
    }
}

function Write-ReleaseRecord([string]$Path, $Record) {
    $temp = "$Path.$([guid]::NewGuid().ToString('N')).tmp"
    try {
        [IO.File]::WriteAllText($temp, ($Record | ConvertTo-Json -Depth 8))
        if (![IO.File]::Exists($Path)) {
            try { [IO.File]::Move($temp, $Path); return }
            catch [IO.IOException] { if (![IO.File]::Exists($Path)) { throw } }
        }
        [IO.File]::Replace($temp, $Path, [System.Management.Automation.Language.NullString]::Value)
    } finally {
        [IO.File]::Delete($temp)
    }
}

function Set-ReleaseTestState([string]$Directory, $Record, [string]$LatestPath, [string]$Status) {
    $Record.tests = $Status
    $Record.release = $Directory
    $Record.runtime = Join-Path $Directory 'portable'
    Write-ReleaseRecord (Join-Path $Directory 'release.json') $Record
    # Re-testing an older staging directory must not displace another build on failure.
    if ($Status -eq 'passed' -or ((Test-Path -LiteralPath $LatestPath) -and
        (Get-Content -LiteralPath $LatestPath -Raw | ConvertFrom-Json).release -eq $Directory)) {
        Write-ReleaseRecord $LatestPath $Record
    }
}
