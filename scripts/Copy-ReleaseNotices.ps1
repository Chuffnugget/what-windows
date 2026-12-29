[CmdletBinding(DefaultParameterSetName='Stage')]
param(
    [Parameter(Mandatory, ParameterSetName='Stage')][string]$Runtime,
    [Parameter(Mandatory, ParameterSetName='Verify')][switch]$VerifyOnly,
    [Parameter(Mandatory)][string]$QtRoot,
    [Parameter(Mandatory)][ValidateSet('x64','arm64')][string]$Architecture
)
$ErrorActionPreference = 'Stop'
$project = Split-Path $PSScriptRoot -Parent
$qt = Get-Content -LiteralPath "$PSScriptRoot/qt-release.json" -Raw | ConvertFrom-Json
$target = if ($Architecture -eq 'arm64') { 'arm64' } else { 'amd64' }

# Validate the target kit before staging anything. The ARM64 build runs the
# x64 host tools, but its upstream inventories must describe the ARM64 kit.
$inventories = foreach ($module in $qt.modules) {
    $stem = "$module-$($qt.version)"
    $binary = "$QtRoot/sbom/$stem.spdx.json"
    $source = "$QtRoot/sbom/$stem.source.spdx"
    foreach ($path in @($binary, $source)) {
        if (!(Test-Path -LiteralPath $path -PathType Leaf)) {
            throw "Missing Qt inventory for MSVC $Architecture at '$path'. Install $module $($qt.version) for this target or refresh the Qt kit cache."
        }
    }
    $document = Get-Content -LiteralPath $binary -Raw -Encoding UTF8 | ConvertFrom-Json
    if ($document.name -cne $stem -or $document.documentNamespace -cnotlike "*-target-windows-msvc-$target-*") {
        throw "Qt SBOM does not match $stem for MSVC $Architecture in $binary"
    }
    if ((Get-Content -LiteralPath $source -TotalCount 10) -cnotcontains "DocumentName: $module") {
        throw "Qt source SBOM does not describe $module in $source"
    }
    $binary
    $source
}
if ($VerifyOnly) { return }

$notices = Join-Path $Runtime 'licenses'
foreach ($name in @('LICENSE','COPYING.GPL-3.0','COPYRIGHT')) {
    Copy-Item -LiteralPath "$project/$name" -Destination $Runtime
}
New-Item -ItemType Directory -Path "$notices/sbom" -Force | Out-Null
# The checkout also contains historical MinGW SPDX files. Never ship those
# as inventories of an MSVC release or fall back to them if a kit is missing.
Get-ChildItem -LiteralPath "$project/licenses" | Where-Object Name -ne 'sbom' |
    Copy-Item -Destination $notices -Recurse -Force
Copy-Item -LiteralPath $inventories -Destination "$notices/sbom" -Force
Get-ChildItem -LiteralPath "$project/documentation/licenses" | Copy-Item -Destination $notices -Recurse -Force
foreach ($name in @('REBUILDING.md','REDISTRIBUTION.md','BRAND-ASSETS.md')) {
    Copy-Item -LiteralPath "$project/documentation/$name" -Destination $notices -Force
}
# The exact generated catalogue compiled into the application takes precedence.
Get-ChildItem -LiteralPath "$project/qml/desktop/mdi/licenses" -File | Copy-Item -Destination "$notices/mdi" -Force
Copy-Item -LiteralPath "$project/qml/desktop/mdi/provenance.json" -Destination "$notices/mdi" -Force
