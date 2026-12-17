#Requires -Version 7.0
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$root = Split-Path $PSScriptRoot -Parent
$temporary = (Get-Item -LiteralPath $env:TEMP).FullName.TrimEnd('\','/')
$fixture = Join-Path $temporary ('what staging ' + [guid]::NewGuid().ToString('N'))
$build = Join-Path $fixture 'build'
$version = '0.3.0-beta.2'
$staging = Join-Path $build "staging/$version"
$scripts = Join-Path $fixture 'scripts'
$cleanup = Join-Path $scripts 'Clear-ReleaseStaging.ps1'
$old = [DateTime]::UtcNow.AddDays(-7)

function New-FixtureFile([string]$Path, [string]$Text='fixture') {
    [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($Path))
    [IO.File]::WriteAllText($Path,$Text)
}
function New-FixturePayload([string]$Path) {
    $hashes = @{}
    foreach ($name in @('WHAT.exe','controller_tests.exe','helpers/plugin.dll')) {
        New-FixtureFile "$Path/$name"
        $hashes[$name] = (Get-FileHash -LiteralPath "$Path/$name").Hash
    }
    New-FixtureFile "$Path/SHA256SUMS.json" ($hashes | ConvertTo-Json)
}
function New-FixtureRelease([string]$Stamp, [string]$Architecture='x64', [string]$Status='passed') {
    $dir = Join-Path $staging $Stamp
    foreach ($runtime in @('portable','test-runtime')) { New-FixturePayload "$dir/$runtime" }
    New-FixtureFile "$dir/release.json" (@{version=$version; architecture=$Architecture; release=$dir;
        runtime=(Join-Path $dir 'portable'); tests=$Status} | ConvertTo-Json)
    New-FixtureFile "$dir/.validation.lock" ''
    New-FixtureFile "$dir/validation/controller-tests.txt"
    New-FixtureFile "$dir/smoke-profile/test-settings.yaml"
    return $dir
}
function New-FixtureInstaller([string]$Stamp) {
    $dir = Join-Path $staging "installer-$Stamp"
    New-FixturePayload $dir
    New-FixtureFile "$dir/AppxManifest.xml"
    New-FixtureFile "$dir/Assets/Logo44.png"
    New-FixtureFile "$staging/icons-$Stamp/Assets/Logo44.png"
    $zip = [IO.Compression.ZipFile]::Open("$staging/WHAT-unsigned-$Stamp.msix",'Create')
    try { foreach ($name in @('WHAT.exe','AppxManifest.xml','AppxBlockMap.xml')) { [void]$zip.CreateEntry($name) } }
    finally { $zip.Dispose() }
}
function Assert-Kept([string]$Path) {
    if (!(Test-Path -LiteralPath $Path)) { throw "Retention lost $Path" }
}
function Assert-Refused {
    $rejected = $false
    try { & $cleanup -Apply | Out-Null } catch { $rejected = $true }
    if (!$rejected) { throw 'Cleanup accepted an unresolved latest record.' }
    Assert-Kept "$expired/portable/WHAT.exe"
}

$lock = $null
$junction = $null
try {
    [void][IO.Directory]::CreateDirectory($scripts)
    Copy-Item -LiteralPath "$root/scripts/Clear-ReleaseStaging.ps1" -Destination $scripts
    Copy-Item -LiteralPath "$root/scripts/Release.Stage.ps1" -Destination $scripts
    $expired = New-FixtureRelease '20200101-010000-001'
    $x64 = New-FixtureRelease '20200101-010000-002'
    $arm64 = New-FixtureRelease '20200101-010000-003' 'arm64' 'pending'
    $busy = New-FixtureRelease '20200101-010000-004'
    $invalid = New-FixtureRelease '20200101-010000-005'
    $extra = New-FixtureRelease '20200101-010000-006'
    $edited = New-FixtureRelease '20200101-010000-007'
    $touched = New-FixtureRelease '20200101-010000-008'
    $linked = New-FixtureRelease '20200101-010000-009'
    $running = New-FixtureRelease '20200101-010000-010' 'x64' 'running'
    $hardlink = New-FixtureRelease '20200101-010000-011'
    $recent = New-FixtureRelease (Get-Date -Format 'yyyyMMdd-HHmmss-fff')
    $other = New-FixtureRelease 'user-folder'
    $installer = '20200101-030000-001'
    $active = '20200101-030000-002'
    $unknown = '20200101-030000-003'
    foreach ($stamp in @($installer,$active,$unknown)) { New-FixtureInstaller $stamp }
    New-FixtureFile "$staging/installer-$active.lock" ''
    New-FixtureFile "$staging/icons-$unknown/Assets/user.png"
    New-FixtureFile "$invalid/release.json" '{'
    New-FixtureFile "$extra/test-runtime/helpers/notes.txt" 'personal'
    New-FixtureFile "$edited/portable/WHAT.exe" 'edited'
    $sentinels = @('build/installers/setup.exe','build/reports/report.txt','build/release/build.ninja',
        'build/logs/build.log','_local/signing/key.pfx','build/staging/notes.txt')
    foreach ($file in $sentinels) { New-FixtureFile "$fixture/$file" }
    # The linked file matches its recorded hash. Only link detection can reject it.
    [void](New-Item -ItemType HardLink -Path "$hardlink/portable/linked" -Target "$build/reports/report.txt")
    $manifestPath = "$hardlink/portable/SHA256SUMS.json"
    $hashes = Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json -AsHashtable
    $hashes['linked'] = (Get-FileHash -LiteralPath "$hardlink/portable/linked").Hash
    New-FixtureFile $manifestPath ($hashes | ConvertTo-Json)
    # Set dates before introducing any links. Never recurse into a junction.
    foreach ($item in (Get-ChildItem -LiteralPath $staging -Recurse -Force)) { $item.LastWriteTimeUtc = $old }
    [IO.File]::SetLastWriteTimeUtc("$touched/portable/WHAT.exe", [DateTime]::UtcNow)
    $junction = Join-Path $linked 'portable/junction'
    [void](New-Item -ItemType Junction -Path $junction -Target "$build/reports")
    [IO.Directory]::SetLastWriteTimeUtc("$linked/portable",$old)
    $lock = [IO.File]::Open("$busy/.validation.lock",'Open','ReadWrite','None')

    Assert-Refused
    Copy-Item -LiteralPath "$x64/release.json" -Destination "$build/latest-release.json"
    New-FixtureFile "$build/latest-release-arm64.json" '{'
    Assert-Refused
    $missing = Get-Content -LiteralPath "$arm64/release.json" -Raw | ConvertFrom-Json
    $missing.release = Join-Path $staging '20200101-040000-001'
    $missing.runtime = Join-Path $missing.release 'portable'
    New-FixtureFile "$build/latest-release-arm64.json" ($missing | ConvertTo-Json)
    Assert-Refused
    Copy-Item -LiteralPath "$arm64/release.json" -Destination "$build/latest-release-arm64.json" -Force
    Write-Host 'PASS: missing, unreadable and unresolved release locators protect every payload.'

    $preview = @(& $cleanup)
    if (@($preview | Where-Object Action -eq 'Would remove').Count -ne 2) { throw ($preview | Format-List | Out-String) }
    foreach ($dir in @($linked,$hardlink)) {
        if (!($preview | Where-Object { $_.Stage -eq $dir -and $_.Reason -like 'Linked path:*' })) { throw "Missed link in $dir" }
    }
    & $cleanup -WhatIf -Apply | Out-Null
    Assert-Kept "$expired/test-runtime/WHAT.exe"
    Assert-Kept "$staging/installer-$installer/WHAT.exe"
    Write-Host 'PASS: preview and WhatIf leave the generated payloads intact.'

    . "$scripts/Release.Stage.ps1"
    Invoke-ReleaseStageRetention
    foreach ($path in @("$expired/portable","$expired/test-runtime","$staging/installer-$installer",
                        "$staging/icons-$installer","$staging/WHAT-unsigned-$installer.msix")) {
        if (Test-Path -LiteralPath $path) { throw "Stale payload retained: $path" }
    }
    foreach ($dir in @($x64,$arm64,$busy,$invalid,$extra,$edited,$touched,$linked,$running,$hardlink,$recent,$other)) {
        Assert-Kept "$dir/portable/WHAT.exe"
        Assert-Kept "$dir/test-runtime/WHAT.exe"
    }
    foreach ($file in $sentinels) { Assert-Kept "$fixture/$file" }
    Assert-Kept "$expired/validation/controller-tests.txt"
    Assert-Kept "$expired/smoke-profile/test-settings.yaml"
    Assert-Kept "$expired/release.json"
    Assert-Kept "$extra/test-runtime/helpers/notes.txt"
    Assert-Kept "$staging/installer-$active/WHAT.exe"
    Assert-Kept "$staging/installer-$unknown/WHAT.exe"
    Assert-Kept "$staging/icons-$unknown/Assets/user.png"
    Assert-Kept $junction
    if (@(& $cleanup -Apply | Where-Object Action -eq 'Removed').Count) { throw 'Retention was not idempotent.' }
    Write-Host 'PASS: expired payloads pruned, both architectures, user files, locks, links and recent work retained.'
} finally {
    if ($lock) { $lock.Dispose() }
    if ($junction -and [IO.Directory]::Exists($junction)) { [IO.Directory]::Delete($junction, $false) }
    $target = [IO.Path]::GetFullPath($fixture)
    if ([IO.Path]::GetDirectoryName($target) -eq $temporary -and [IO.Path]::GetFileName($target) -match '^what staging [a-f0-9]{32}$') {
        Remove-Item -LiteralPath $target -Recurse -Force
    }
}
