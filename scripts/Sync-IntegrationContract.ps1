[CmdletBinding()]
param([string]$IntegrationRoot = (Join-Path (Split-Path $PSScriptRoot -Parent) '../what-integration'))
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/Release.Common.ps1"
$IntegrationRoot = [IO.Path]::GetFullPath($IntegrationRoot)
$destination = Join-Path (Split-Path $PSScriptRoot -Parent) 'tests/integration_contract'
$files = @(
    'custom_components/what/api.py',
    'custom_components/what/const.py',
    'custom_components/what/coordinator.py',
    'custom_components/what/reading_platform.py',
    'custom_components/what/connection_health.py',
    'custom_components/what/connection_info.py',
    'custom_components/what/device_groups.py',
    'custom_components/what/entity_cleanup.py',
    'custom_components/what/entity_maintenance.py',
    'custom_components/what/remote.py',
    'custom_components/what/mqtt_transport.py',
    'custom_components/what/protocol.py',
    'custom_components/what/custom_protocol.py',
    'custom_components/what/beacn_protocol.py',
    'custom_components/what/voicemeeter_protocol.py',
    'custom_components/what/displays_protocol.py',
    'custom_components/what/dynamic_lighting.py',
    'custom_components/what/icue_protocol.py',
    'custom_components/what/icue_automation_protocol.py',
    'tests/test_protocol.py',
    'tests/test_remote.py',
    'tests/test_mqtt_transport.py',
    'tests/test_transport_resilience.py',
    'tests/test_multiple_installations.py',
    'tests/test_live_app.py'
)
foreach ($file in $files) {
    if (!(Test-Path -LiteralPath "$IntegrationRoot/$file" -PathType Leaf)) { throw "Missing integration source: $file" }
}
$hashes = [ordered]@{}
foreach ($file in $files) {
    New-Item -ItemType Directory -Path (Split-Path "$destination/$file" -Parent) -Force | Out-Null
    $source = Read-IntegrationContractSource "$IntegrationRoot/$file"
    [IO.File]::WriteAllText("$destination/$file", $source, [Text.UTF8Encoding]::new($false))
    $hashes[$file] = (Get-FileHash -LiteralPath "$destination/$file" -Algorithm SHA256).Hash
}
@{ source = 'what-integration'; files = $hashes } | ConvertTo-Json -Depth 4 | Set-Content -Encoding UTF8 "$destination/source.json"
Write-Host 'Integration contract synchronized. Review and commit the bundled files with the Windows changes.'
