#Requires -Version 7.0
param([string]$OutputDirectory = (Join-Path $env:TEMP ('what-pipeline-' + [guid]::NewGuid().ToString('N'))))
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$fixture = Join-Path $OutputDirectory 'clone with spaces'
New-Item -ItemType Directory -Path "$fixture/scripts", "$fixture/tests", "$fixture/build" -Force | Out-Null
Copy-Item -LiteralPath "$root/scripts/Invoke-ReleasePipeline.ps1" -Destination "$fixture/scripts"
@'
$script:ProjectRoot = Split-Path $PSScriptRoot -Parent
function Get-ProjectVersion { '0.1.0' }
function Read-Configuration { @{} }
function Get-ReleaseOpenSSLRoot($Config, $Architecture, [switch]$Prepare) {
    if ($Architecture -ne 'x64' -or !$Prepare) { throw 'Certificate fixtures need the prepared host tool.' }
    return Join-Path $script:ProjectRoot 'host toolkit'
}
'@ | Set-Content "$fixture/scripts/Release.Common.ps1"
$preflightTests = @('release-policy-tests', 'release-staging-tests', 'release-upload-tests', 'setup-layout-tests')
foreach ($name in $preflightTests) {
    @'
$root = Split-Path $PSScriptRoot -Parent
$name = [IO.Path]::GetFileNameWithoutExtension($PSCommandPath)
Add-Content "$root/build/calls.txt" $name
Write-Host 'warning C4996: intentional fixture output'
if ((Get-Content "$root/build/failure.txt") -eq $name) { exit 9 }
'@ | Set-Content "$fixture/tests/$name.ps1"
}
@'
param($OpenSSL)
$root = Split-Path $PSScriptRoot -Parent
if ([IO.Path]::GetFullPath($OpenSSL) -ne [IO.Path]::GetFullPath("$root/host toolkit/bin/openssl.exe")) {
    throw 'Wrong host OpenSSL passed to the renewal fixture.'
}
Add-Content "$root/build/calls.txt" 'renewal'
Write-Host 'warning C4996: intentional fixture output'
if ((Get-Content "$root/build/failure.txt") -eq 'renewal') { exit 8 }
'@ | Set-Content "$fixture/tests/signing-renewal-tests.ps1"
@'
param($Architecture, [switch]$Clean, $ResultPath)
Add-Content "$PSScriptRoot/../build/calls.txt" 'build'
@{ architecture=$Architecture; clean=[bool]$Clean } | ConvertTo-Json | Set-Content $ResultPath
'@ | Set-Content "$fixture/scripts/Build-Release.ps1"
@'
param($Architecture, $ReleaseDirectory, [switch]$SkipSourceArchives)
$root = Split-Path $PSScriptRoot -Parent
$expected = Get-Content "$root/build/package-arguments.json" -Encoding UTF8 -Raw | ConvertFrom-Json
if ($ReleaseDirectory -ne $expected.releaseDirectory) { throw 'Wrong release directory.' }
if ([bool]$SkipSourceArchives -ne $expected.skipSourceArchives) { throw 'Wrong source archive policy passed to packaging.' }
$suffix = if ($Architecture -eq 'x64') { '' } else { '-arm64' }
@{version='0.1.0'; updatePackage=$expected.packagePath} | ConvertTo-Json | Set-Content "$root/build/latest-installers$suffix.json"
'@ | Set-Content "$fixture/scripts/Build-Installers.ps1"
@'
param($PackagePath, $CertificatePath)
$root = Split-Path $PSScriptRoot -Parent
if ($PSVersionTable.PSVersion.Major -ne 5) { throw 'Updater tests must use Windows PowerShell.' }
$expected = Get-Content "$root/build/package-arguments.json" -Encoding UTF8 -Raw | ConvertFrom-Json
if ($PackagePath -ne $expected.packagePath -or $CertificatePath -ne $expected.certificatePath) { throw 'Wrong payload or certificate passed to updater tests.' }
Add-Content "$root/build/calls.txt" 'updater'
if ((Get-Content "$root/build/failure.txt") -eq 'updater') { exit 11 }
'@ | Set-Content "$fixture/tests/update-helper-tests.ps1"

function Reset-Fixture([string]$Failure = '') {
    Set-Content "$fixture/build/failure.txt" $Failure
    Set-Content "$fixture/build/calls.txt" ''
}
function Get-Calls { (@(Get-Content "$fixture/build/calls.txt" | Where-Object { $_ }) -join ',') }
Reset-Fixture
$output = & "$fixture/scripts/Invoke-ReleasePipeline.ps1" -Stage Preflight -Tag v0.1.0 6>&1 | Out-String
if ((Get-Calls) -ne ($preflightTests -join ',')) { throw 'Preflight omitted or reordered tests.' }
if ($output -match 'C4996') { throw 'Intentional fixture warnings leaked into the compilation report.' }
if ((Get-ChildItem "$fixture/build/logs/validation" -Recurse -Filter '*.txt' | Select-String 'C4996').Count -ne $preflightTests.Count) { throw 'Fixture output was not retained in logs.' }
Write-Host 'PASS: shared preflight checks, isolated shells and fixture logs.'
foreach ($failure in $preflightTests) {
    Reset-Fixture $failure
    $rejected = $false
    try { & "$fixture/scripts/Invoke-ReleasePipeline.ps1" -Stage Preflight 6>$null }
    catch { $rejected = $_.Exception.Message -like "$failure failed with exit code 9*" }
    if (!$rejected -or (Get-Calls).Split(',')[-1] -ne $failure) { throw "Failed preflight did not stop at $failure." }
}
Reset-Fixture
$rejected = $false
try { & "$fixture/scripts/Invoke-ReleasePipeline.ps1" -Stage Preflight -Tag v0.2.0 }
catch { $rejected = $_.Exception.Message -like 'Release tag*does not match*' }
if (!$rejected -or (Get-Calls)) { throw 'Tag mismatch must fail before validation work.' }
Write-Host 'PASS: preflight failures and tag mismatches stop immediately.'
foreach ($architecture in @('x64', 'arm64')) {
    Reset-Fixture 'renewal'
    $rejected = $false
    try { & "$fixture/scripts/Invoke-ReleasePipeline.ps1" -Stage Build -Architecture $architecture -ResultPath "$fixture/build/result.json" 6>$null }
    catch { $rejected = $_.Exception.Message -like 'signing-renewal-tests failed with exit code 8*'; if (!$rejected) { throw } }
    if (!$rejected -or (Get-Calls) -ne 'renewal') { throw 'Failed renewal validation did not stop the build.' }
    foreach ($clean in @($false, $true)) {
        Reset-Fixture
        $output = & "$fixture/scripts/Invoke-ReleasePipeline.ps1" -Stage Build -Architecture $architecture -Clean:$clean -ResultPath "$fixture/build/result.json" 6>&1 | Out-String
        if ((Get-Calls) -ne 'renewal,build' -or $output -match 'C4996') { throw 'Host renewal validation was skipped or leaked warnings.' }
        $result = Get-Content "$fixture/build/result.json" -Raw | ConvertFrom-Json
        if ($result.architecture -ne $architecture -or $result.clean -ne $clean) { throw 'Build arguments changed.' }
    }
    # Check the caller's literal arguments, not paths rebuilt from PSScriptRoot:
    # PowerShell expands Windows short names there, including CI's TEMP alias.
    # The dot segment also exercises differing spellings on machines without 8.3 names.
    $releaseDirectory = "$fixture/build/./release with spaces"
    $packagePath = "$fixture/build/$architecture/update.msix"
    # Exercise both the local default and the tagged workflow's shared archives.
    $packageOptions = @{}
    if ($architecture -eq 'arm64') { $packageOptions.SkipSourceArchives = $true }
    @{
        releaseDirectory = $releaseDirectory
        packagePath = $packagePath
        skipSourceArchives = $packageOptions.ContainsKey('SkipSourceArchives')
        certificatePath = Join-Path (Split-Path $packagePath -Parent) 'MSIX/WHAT.cer'
    } | ConvertTo-Json | Set-Content "$fixture/build/package-arguments.json"
    foreach ($failure in @('', 'updater')) {
        Reset-Fixture $failure
        $rejected = $false
        try { & "$fixture/scripts/Invoke-ReleasePipeline.ps1" -Stage Package -Architecture $architecture -ReleaseDirectory $releaseDirectory @packageOptions 6>$null }
        catch { $rejected = $_.Exception.Message -like 'update-helper-tests failed with exit code 11*'; if (!$rejected) { throw } }
        if ($rejected -ne [bool]$failure -or (Get-Calls) -ne 'updater') { throw 'Signed-package validation result was lost.' }
    }
}
Write-Host 'PASS: both architectures, literal path forwarding, clean forwarding and signed-package failures.'

# Execute only build-directory selection from the real script: clean builds must
# avoid existing CMake caches without deleting the incremental tree or keys.
$tokens = $null; $errors = $null
$ast = [Management.Automation.Language.Parser]::ParseFile("$root/scripts/Build-Release.ps1", [ref]$tokens, [ref]$errors)
$cleanBlock = $ast.Find({ param($node) $node -is [Management.Automation.Language.IfStatementAst] -and $node.Extent.Text.StartsWith('if ($Clean)') }, $true)
$ProjectRoot = $fixture; $runId = 'fixture'; $kitName = 'qt-fixture'; $Clean = $true
$build = "$fixture/build/release/$kitName"
New-Item -ItemType Directory -Path $build -Force | Out-Null
Set-Content "$build/CMakeCache.txt" 'keep existing cache'
. ([scriptblock]::Create($cleanBlock.Extent.Text))
if ($build -notlike "$fixture*build*release*clean-*qt-fixture" -or (Test-Path -LiteralPath $build) -or !(Test-Path "$fixture/build/release/$kitName/CMakeCache.txt")) { throw 'Clean build must select a new tree and retain previous output.' }
Write-Host 'PASS: clean compilation directory preserves existing builds.'

# Actions and Build-All must delegate all validation stages instead of growing
# independent lists of checks again.
foreach ($path in @("$root/scripts/Build-All.ps1", "$root/.github/workflows/windows-release.yml")) {
    $source = Get-Content $path -Raw
    foreach ($stage in @('Preflight', 'Build', 'Package')) {
        if ($source -notmatch "Invoke-ReleasePipeline\.ps1[^\r\n]*-Stage $stage\b") { throw "Missing shared $stage stage in $path" }
    }
}
Write-Host 'PASS: local and GitHub entry points use all shared stages.'

# Only select reviewed files from the contract mirror. A developer checkout
# can contain other HA tests that need an installed HA runtime or live devices.
$manifest = Get-Content -LiteralPath "$root/tests/integration_contract/source.json" -Raw | ConvertFrom-Json
$expected = @($manifest.files.PSObject.Properties.Name | Where-Object { $_ -cmatch '^tests/test_\w+\.py$' })
$ast = [Management.Automation.Language.Parser]::ParseFile("$root/scripts/Test-IntegrationContract.ps1", [ref]$tokens, [ref]$errors)
$selection = $ast.Find({ param($node)
    $node -is [Management.Automation.Language.AssignmentStatementAst] -and $node.Left.Extent.Text -ceq '$cases'
}, $true)
if ($errors.Count -or !$selection -or !$expected.Count) { throw 'Integration contract selection is missing.' }
$selected = @($selection.Right.FindAll({ param($node)
    $node -is [Management.Automation.Language.StringConstantExpressionAst]
}, $true) | ForEach-Object Value)
if ($selected.Count -ne $expected.Count -or (Compare-Object $expected $selected -CaseSensitive)) {
    throw 'The release runtime must select each mirrored integration test module exactly once.'
}
Write-Host 'PASS: all reviewed integration contract modules are selected.'
