# Preview by default. Only the build/staging tree next to this script is eligible.
[CmdletBinding(SupportsShouldProcess)]
param([switch]$Apply)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$cutoff = [DateTime]::UtcNow.AddHours(-24)
$versionPattern = '^[0-9]+\.[0-9]+\.[0-9]+(?:-beta\.[1-9][0-9]{0,4})?$'
$runPattern = '^[0-9]{8}-[0-9]{6}-[0-9]{3}$'
$build = [IO.DirectoryInfo]::new((Join-Path (Split-Path $PSScriptRoot -Parent) 'build'))
$staging = [IO.DirectoryInfo]::new((Join-Path $build.FullName 'staging'))

function Assert-PlainStageItem([IO.FileSystemInfo]$Item) {
    if (!$Item.Exists -or ($Item.Attributes -band [IO.FileAttributes]::ReparsePoint) -or $Item.LinkType) {
        throw "Missing or linked path: $($Item.FullName)"
    }
}

function Assert-StageRecord($Record, [IO.DirectoryInfo]$Stage) {
    if ($Stage.Name -notmatch $runPattern -or $Stage.Parent.Name -notmatch $versionPattern -or
        $Stage.Parent.Parent.FullName -ne $staging.FullName -or $Record.version -ne $Stage.Parent.Name -or
        $Record.architecture -notin @('x64','arm64') -or
        [IO.Path]::GetFullPath($Record.release) -ne $Stage.FullName -or
        [IO.Path]::GetFullPath($Record.runtime) -ne (Join-Path $Stage.FullName 'portable')) {
        throw "Invalid release location for $($Stage.FullName)"
    }
}

function Get-ProtectedStages {
    $records = $build.GetFileSystemInfos('latest-release*.json')
    if (!$records.Length) { throw 'No latest-release records. Leaving staging untouched.' }
    foreach ($file in $records) {
        Assert-PlainStageItem $file
        $record = [IO.File]::ReadAllText($file.FullName) | ConvertFrom-Json
        $stage = [IO.DirectoryInfo]::new($record.release)
        Assert-StageRecord $record $stage
        Assert-PlainStageItem $stage.Parent
        Assert-PlainStageItem $stage
        Assert-PlainStageItem ([IO.DirectoryInfo]::new($record.runtime))
        $metadata = [IO.FileInfo]::new((Join-Path $stage.FullName 'release.json'))
        Assert-PlainStageItem $metadata
        $actual = [IO.File]::ReadAllText($metadata.FullName) | ConvertFrom-Json
        Assert-StageRecord $actual $stage
        if ($record.architecture -ne $actual.architecture) { throw "Inconsistent locator: $file" }
        $stage.FullName
    }
}

function Add-StagedPayload([IO.DirectoryInfo]$Directory, [string]$Kind, $Plan) {
    Assert-PlainStageItem $Directory
    if ($Directory.LastWriteTimeUtc -ge $cutoff) { throw "Recent directory: $Directory" }
    $expected = @{}
    if ($Kind -ne 'icons') {
        $hashFile = [IO.FileInfo]::new((Join-Path $Directory.FullName 'SHA256SUMS.json'))
        Assert-PlainStageItem $hashFile
        $hashes = [IO.File]::ReadAllText($hashFile.FullName) | ConvertFrom-Json
        foreach ($entry in $hashes.PSObject.Properties) {
            if ($entry.Value -notmatch '^[a-f0-9]{64}$') { throw 'Invalid payload manifest' }
            $expected.Add($entry.Name, $entry.Value)
        }
        if (!$expected.ContainsKey('WHAT.exe') -or ($Kind -eq 'test-runtime' -and !$expected.ContainsKey('controller_tests.exe'))) {
            throw 'Missing WHAT payload markers'
        }
    }
    $pending = [Collections.Generic.Stack[IO.DirectoryInfo]]::new()
    $pending.Push($Directory)
    while ($pending.Count) {
        $folder = $pending.Pop()
        $Plan.Directories.Add($folder)
        foreach ($item in $folder.EnumerateFileSystemInfos()) {
            if (($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -or $item.LinkType) { throw "Linked path: $item" }
            if ($item.LastWriteTimeUtc -ge $cutoff) { throw "Recently modified: $item" }
            if ($item -is [IO.DirectoryInfo]) {
                $pending.Push($item)
                continue
            }
            # Never construct a deletion path from a manifest key.
            $relative = $item.FullName.Substring($Directory.FullName.Length + 1).Replace('\','/')
            if ($expected.ContainsKey($relative)) {
                $stream = $item.Open([IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::None)
                try { $digest = [BitConverter]::ToString($sha.ComputeHash($stream)).Replace('-','') }
                finally { $stream.Dispose() }
                if ($digest -ne $expected[$relative]) { throw "Modified payload: $relative" }
                $expected.Remove($relative)
            } elseif (!(($Kind -ne 'icons' -and $relative -eq 'SHA256SUMS.json') -or
                ($Kind -eq 'installer' -and $relative -match '^(AppxManifest\.xml|resources\.pri|Setup\.manifest|PayloadHashes\.txt|SetupAssemblyInfo\.cs)$') -or
                ($Kind -in @('installer','icons') -and $relative -match '^Assets/(Logo150|Logo44|StoreLogo|Logo44\.targetsize-[0-9]+_altform-(light)?unplated)\.png$'))) {
                throw "Unexpected file: $relative"
            }
            $Plan.Files.Add($item)
            $Plan.Bytes += $item.Length
        }
    }
    if ($expected.Count) { throw 'Incomplete staged payload' }
}

function Add-InstallerScratch([IO.DirectoryInfo]$Stage, [string]$Stamp, $Plan) {
    if ($Stage.Parent.GetFileSystemInfos("installer-$Stamp.lock").Length) { throw 'Packaging in progress' }
    Add-StagedPayload $Stage 'installer' $Plan
    $icons = [IO.DirectoryInfo]::new((Join-Path $Stage.Parent.FullName "icons-$Stamp"))
    Add-StagedPayload $icons 'icons' $Plan
    if (![IO.File]::Exists((Join-Path $icons.FullName 'Assets/Logo44.png')) -or
        ![IO.File]::Exists((Join-Path $Stage.FullName 'AppxManifest.xml'))) { throw 'Incomplete installer scratch' }
    $unsigned = [IO.FileInfo]::new((Join-Path $Stage.Parent.FullName "WHAT-unsigned-$Stamp.msix"))
    Assert-PlainStageItem $unsigned
    if ($unsigned.LastWriteTimeUtc -ge $cutoff) { throw 'Recent unsigned package' }
    $zip = [IO.Compression.ZipFile]::OpenRead($unsigned.FullName)
    try {
        if (!$zip.GetEntry('WHAT.exe') -or !$zip.GetEntry('AppxManifest.xml') -or !$zip.GetEntry('AppxBlockMap.xml') -or
            $zip.GetEntry('AppxSignature.p7x')) { throw 'Unexpected package' }
    } finally { $zip.Dispose() }
    $Plan.Files.Add($unsigned)
    $Plan.Bytes += $unsigned.Length
}

if (!$staging.Exists) { return }
for ($parent = $staging; $null -ne $parent; $parent = $parent.Parent) { Assert-PlainStageItem $parent }
Add-Type -AssemblyName System.IO.Compression.FileSystem
$protected = @(Get-ProtectedStages)
$sha = [Security.Cryptography.SHA256]::Create()
$total = 0L
$skipped = 0
try {
    foreach ($version in $staging.GetDirectories()) {
        if ($version.Name -notmatch $versionPattern -or ($version.Attributes -band [IO.FileAttributes]::ReparsePoint)) { continue }
        foreach ($stage in $version.GetDirectories()) {
            $stamp = $stage.Name -replace '^installer-', ''
            if ($stamp -notmatch $runPattern -or $stage.FullName -in $protected -or
                $stage.LastWriteTimeUtc -ge $cutoff -or ($stage.Attributes -band [IO.FileAttributes]::ReparsePoint)) { continue }
            $lock = $null
            try {
                if ([DateTime]::ParseExact($stamp,'yyyyMMdd-HHmmss-fff',[Globalization.CultureInfo]::InvariantCulture).ToUniversalTime() -ge $cutoff) { continue }
                $plan = @{Files=[Collections.Generic.List[IO.FileInfo]]::new(); Directories=[Collections.Generic.List[IO.DirectoryInfo]]::new(); Bytes=0L}
                if ($stage.Name -eq $stamp) {
                    # Keep validation logs, test profiles and release records. pytest can create
                    # junctions in validation, which must never be traversed by housekeeping.
                    $entries = $stage.GetFileSystemInfos()
                    if (!$entries.Length -or 'release.json' -notin $entries.Name -or 'portable' -notin $entries.Name -or
                        'test-runtime' -notin $entries.Name) { continue }
                    foreach ($entry in $entries) {
                        if ($entry.Name -notin @('release.json','.validation.lock','portable','test-runtime','validation','smoke-profile')) { throw "Unexpected stage entry: $entry" }
                        Assert-PlainStageItem $entry
                    }
                    $metadata = [IO.FileInfo]::new((Join-Path $stage.FullName 'release.json'))
                    $record = [IO.File]::ReadAllText($metadata.FullName) | ConvertFrom-Json
                    Assert-StageRecord $record $stage
                    if ($record.tests -notin @('passed','pending','failed') -or $metadata.LastWriteTimeUtc -ge $cutoff) { continue }
                    $lockPath = Join-Path $stage.FullName '.validation.lock'
                    if ([IO.File]::Exists($lockPath)) { $lock = [IO.File]::Open($lockPath,'Open','Read','None') }
                    foreach ($kind in @('portable','test-runtime')) {
                        Add-StagedPayload ([IO.DirectoryInfo]::new((Join-Path $stage.FullName $kind))) $kind $plan
                    }
                } else {
                    Add-InstallerScratch $stage $stamp $plan
                }
                $action = 'Would remove'
                if ($Apply -and $PSCmdlet.ShouldProcess($stage.FullName, 'Remove verified staging payloads')) {
                    for ($dir = $stage; $null -ne $dir; $dir = $dir.Parent) {
                        $dir.Refresh()
                        Assert-PlainStageItem $dir
                    }
                    if (!$lock -and $stage.Name -eq $stamp) { $lock = [IO.File]::Open($lockPath,'CreateNew','ReadWrite','None') }
                    if ($stage.FullName -in @(Get-ProtectedStages)) { continue }
                    # Remove only enumerated files. Never recursively delete a directory
                    # where a new user file may have appeared since the scan.
                    foreach ($dir in $plan.Directories) {
                        $dir.Refresh()
                        Assert-PlainStageItem $dir
                        if (!$dir.FullName.StartsWith($version.FullName + '\', [StringComparison]::OrdinalIgnoreCase) -or
                            $dir.LastWriteTimeUtc -ge $cutoff) { throw "Unexpected or changed directory: $dir" }
                    }
                    foreach ($file in $plan.Files) {
                        $modified = $file.LastWriteTimeUtc
                        $length = $file.Length
                        $file.Refresh()
                        if (!$file.FullName.StartsWith($version.FullName + '\', [StringComparison]::OrdinalIgnoreCase) -or
                            !$file.Exists -or $file.LastWriteTimeUtc -ne $modified -or $file.Length -ne $length -or
                            ($file.Attributes -band [IO.FileAttributes]::ReparsePoint) -or $file.LinkType) {
                            throw "Changed staged file: $file"
                        }
                    }
                    foreach ($file in $plan.Files) { [IO.File]::Delete($file.FullName) }
                    $plan.Directories.Reverse()
                    foreach ($dir in $plan.Directories) { [IO.Directory]::Delete($dir.FullName, $false) }
                    $action = 'Removed'
                }
                $total += $plan.Bytes
                [pscustomobject]@{ Action=$action; MiB=[math]::Round($plan.Bytes / 1MB,1); Stage=$stage.FullName; Reason='' }
            } catch {
                ++$skipped
                [pscustomobject]@{ Action='Kept'; MiB=0; Stage=$stage.FullName; Reason=$_.Exception.Message }
            } finally {
                if ($lock) { $lock.Dispose() }
            }
        }
    }
} finally { $sha.Dispose() }
$verb = if ($Apply -and !$WhatIfPreference) { 'removed' } else { 'eligible for removal' }
Write-Host ("Release staging: {0:N1} MiB {1}, {2} skipped. Latest and recent stages retained." -f ($total / 1MB), $verb, $skipped)
