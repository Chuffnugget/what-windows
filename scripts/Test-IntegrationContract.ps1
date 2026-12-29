[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Executable,
    [Parameter(Mandatory)][string]$OutputDirectory,
    [Parameter(Mandatory)][string]$ExpectedVersion,
    [string]$MqttFixture,
    [string]$IntegrationRoot = $env:WHAT_INTEGRATION_SOURCE
)
. "$PSScriptRoot/Release.Common.ps1"
. "$PSScriptRoot/TestDesktop.Common.ps1"
$bundled = Join-Path $ProjectRoot 'tests/integration_contract'
$manifest = Get-Content "$bundled/source.json" -Raw | ConvertFrom-Json
if (!$IntegrationRoot) {
    $sibling = Join-Path (Split-Path $ProjectRoot -Parent) 'what-integration'
    $IntegrationRoot = if (Test-Path -LiteralPath $sibling) { $sibling } else { $bundled }
}
$IntegrationRoot = [IO.Path]::GetFullPath($IntegrationRoot)
foreach ($entry in $manifest.files.PSObject.Properties) {
    $mirror = Join-Path $bundled $entry.Name
    if ((Get-FileHash -LiteralPath $mirror -Algorithm SHA256).Hash -ne $entry.Value) {
        throw "Bundled integration contract differs: $mirror. Run scripts/Sync-IntegrationContract.ps1 before releasing."
    }
    $file = Join-Path $IntegrationRoot $entry.Name
    if ($IntegrationRoot -ne [IO.Path]::GetFullPath($bundled) -and
        ![string]::Equals((Read-IntegrationContractSource $file), [IO.File]::ReadAllText($mirror), [StringComparison]::Ordinal)) {
        throw "Integration contract differs: $file. Run scripts/Sync-IntegrationContract.ps1 against the intended integration checkout, review, and commit the updated contract before releasing."
    }
}
# Release PATH includes MSYS2 for OpenSSL. Its Python uses a different venv
# layout and wheels; select the native Windows interpreter explicitly.
$python = $null
foreach ($candidate in @(Get-Command python.exe -All -ErrorAction SilentlyContinue)) {
    if ($candidate.Source -like '*\WindowsApps\*') { continue }
    $scheme = & $candidate.Source -c "import sys, sysconfig; print(sysconfig.get_default_scheme() if sys.version_info >= (3,12) else 'old')"
    if ($LASTEXITCODE -eq 0 -and $scheme -eq 'nt') { $python = $candidate.Source; break }
}
if (!$python) { throw 'Native Windows Python 3.12+ is required on PATH for the integration contract tests (not MSYS2 Python).' }
$venv = Join-Path $ProjectRoot 'build/contract-python-win32'
if (!(Test-Path "$venv/Scripts/python.exe")) { Invoke-Checked $python @('-m','venv',$venv) }
$python = "$venv/Scripts/python.exe"
$dependencies = @('pytest','aiohttp','voluptuous','PyYAML','Pillow')
$imports = @('pytest','aiohttp','voluptuous','yaml','PIL.Image')
if ($MqttFixture) {
    $MqttFixture = (Resolve-Path -LiteralPath $MqttFixture -ErrorAction Stop).Path
    $dependencies += @('amqtt==0.11.4','paho-mqtt>=2,<3','cryptography')
    $imports += @('amqtt','paho.mqtt.client','cryptography')
}
& $python -c "import importlib,sys; [importlib.import_module(m) for m in sys.argv[1:]]" @imports 2>$null
if ($LASTEXITCODE -ne 0) { Invoke-Checked $python (@('-m','pip','install') + $dependencies) }
$OutputDirectory = [IO.Path]::GetFullPath($OutputDirectory)
New-Item -ItemType Directory -Path $OutputDirectory -Force | Out-Null
$previousExe = $env:WHAT_TEST_EXE; $previousProfile = $env:WHAT_TEST_PROFILE; $previousVersion = $env:WHAT_EXPECTED_VERSION
$previousMqttFixture = $env:WHAT_MQTT_TEST_EXE
try {
    $env:WHAT_TEST_EXE = [IO.Path]::GetFullPath($Executable)
    $env:WHAT_TEST_PROFILE = Join-Path $OutputDirectory 'profile'
    $env:WHAT_EXPECTED_VERSION = $ExpectedVersion
    $env:WHAT_MQTT_TEST_EXE = $MqttFixture
    Push-Location $IntegrationRoot
    try {
        "Integration contract source: $IntegrationRoot; manifest SHA256: $((Get-FileHash "$bundled/source.json" -Algorithm SHA256).Hash); WHAT version: $ExpectedVersion" | Set-Content "$OutputDirectory/revisions.txt"
        # Run the complete mirrored modules, including the offline transport
        # cases. Only the two broker fixtures require WHAT_MQTT_TEST_EXE and
        # their own pytest markers skip them when no fixture was supplied.
        $cases = @('tests/test_live_app.py', 'tests/test_mqtt_transport.py',
                   'tests/test_transport_resilience.py',
                   'tests/test_multiple_installations.py', 'tests/test_protocol.py', 'tests/test_remote.py')
        $testArguments = @('-B','-m','pytest','-q','-p','no:cacheprovider') + $cases + @('--basetemp',"$OutputDirectory/temp",'--junitxml',"$OutputDirectory/results.xml")
        if (Test-OnPrivateDesktop) { Invoke-Checked $python $testArguments }
        else { & "$PSScriptRoot/Invoke-TestDesktop.ps1" -Executable $python -Arguments $testArguments }
    } finally { Pop-Location }
} finally {
    $env:WHAT_TEST_EXE = $previousExe; $env:WHAT_TEST_PROFILE = $previousProfile; $env:WHAT_EXPECTED_VERSION = $previousVersion
    $env:WHAT_MQTT_TEST_EXE = $previousMqttFixture
}
