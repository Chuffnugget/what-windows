param([string]$OutputDirectory = (Join-Path $env:TEMP ('what-notices-' + [guid]::NewGuid().ToString('N'))))
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$root = Split-Path $PSScriptRoot -Parent
$copy = Join-Path $root 'scripts/Copy-ReleaseNotices.ps1'
$build = Get-Content -LiteralPath "$root/scripts/Build-Release.ps1" -Raw
if (!$build.Contains('& "$PSScriptRoot/Copy-ReleaseNotices.ps1" -Runtime $runtime -QtRoot $tools.Qt -Architecture $Architecture')) {
    throw 'Release staging must use the target Qt kit for third-party notices.'
}
$workflow = Get-Content -LiteralPath "$root/.github/workflows/windows-release.yml" -Raw
if ($workflow -notmatch '(?m)install-qt windows desktop [^\r\n]+ -m [^\r\n]*\bqtimageformats\b') {
    throw 'The Windows CI kits must explicitly install the Qt Image Formats add-on.'
}
if ($workflow -notmatch '(?m)key: windows-qt-.*hashFiles\(.*windows-release\.yml.*qt-release\.json') {
    throw 'The Qt cache key must track the installation recipe and required release modules.'
}
$modules = @('qtbase', 'qtdeclarative', 'qtimageformats', 'qtsvg', 'qtwebsockets')
$version = '6.11.2'
$OutputDirectory = (New-Item -ItemType Directory -Path $OutputDirectory -Force).FullName
function Assert-Notice([string]$Source, [string]$Destination) {
    if (!(Test-Path -LiteralPath $Destination -PathType Leaf) -or
        (Get-FileHash -LiteralPath $Source).Hash -ne (Get-FileHash -LiteralPath $Destination).Hash) {
        throw "Runtime licence notice missing or changed: $Destination"
    }
}

foreach ($architecture in @('x64','arm64')) {
    $target = if ($architecture -eq 'arm64') { 'arm64' } else { 'amd64' }
    $kit = Join-Path $OutputDirectory "kit-$architecture"
    $runtime = Join-Path $OutputDirectory "runtime-$architecture"
    $notices = Join-Path $runtime 'licenses'
    New-Item -ItemType Directory -Path "$kit/sbom",$runtime -Force | Out-Null
    foreach ($module in $modules) {
        $stem = "$module-$version"
        @{name=$stem; documentNamespace="https://qt.io/spdxdocs/$module-target-windows-msvc-$target-fixture"} |
            ConvertTo-Json | Set-Content -LiteralPath "$kit/sbom/$stem.spdx.json" -Encoding UTF8
        @("DocumentName: $module","DocumentNamespace: https://example.invalid/$target") |
            Set-Content -LiteralPath "$kit/sbom/$stem.source.spdx" -Encoding UTF8
    }
    & $copy -VerifyOnly -QtRoot $kit -Architecture $architecture
    foreach ($suffix in @('spdx.json', 'source.spdx')) {
        $name = "qtimageformats-$version.$suffix"
        $file = "$kit/sbom/$name"
        Rename-Item -LiteralPath $file -NewName "$name.missing"
        try {
            & $copy -VerifyOnly -QtRoot $kit -Architecture $architecture
            throw "Accepted a cached $architecture kit without $name."
        } catch {
            if ($_.Exception.Message -notlike "Missing Qt inventory for MSVC $architecture *$name'*") { throw }
        } finally {
            Rename-Item -LiteralPath "$file.missing" -NewName $name
        }
    }
    & $copy -Runtime $runtime -QtRoot $kit -Architecture $architecture
    if (@(Get-ChildItem -LiteralPath "$notices/sbom" -File).Count -ne 2 * $modules.Count) {
        throw "Unexpected Qt inventory count for $architecture."
    }
    foreach ($file in Get-ChildItem -LiteralPath "$kit/sbom" -File) {
        Assert-Notice $file.FullName "$notices/sbom/$($file.Name)"
    }
    foreach ($name in @('LICENSE','COPYING.GPL-3.0','COPYRIGHT')) {
        Assert-Notice "$root/$name" "$runtime/$name"
    }
    foreach ($name in @('REBUILDING.md','REDISTRIBUTION.md','BRAND-ASSETS.md')) {
        Assert-Notice "$root/documentation/$name" "$notices/$name"
    }
    foreach ($sourceRoot in @("$root/licenses", "$root/documentation/licenses")) {
        foreach ($file in Get-ChildItem -LiteralPath $sourceRoot -Recurse -File) {
            $relative = $file.FullName.Substring($sourceRoot.Length + 1).Replace('\','/')
            if ($relative -like 'sbom/*' -or $relative -like 'mdi/*') { continue }
            Assert-Notice $file.FullName "$notices/$relative"
        }
    }
    foreach ($file in Get-ChildItem -LiteralPath "$root/qml/desktop/mdi/licenses" -File) {
        Assert-Notice $file.FullName "$notices/mdi/$($file.Name)"
    }
    Assert-Notice "$root/qml/desktop/mdi/provenance.json" "$notices/mdi/provenance.json"
    foreach ($name in @('libtiff/COPYRIGHT','libtiff/qt_attribution.json','libwebp/COPYING',
                        'libwebp/PATENTS','libwebp/AUTHORS','libwebp/qt_attribution.json')) {
        if (!(Test-Path -LiteralPath "$notices/qtimageformats/src/3rdparty/$name" -PathType Leaf)) {
            throw "Qt Image Formats notice missing: $name"
        }
    }
    foreach ($file in Get-ChildItem -LiteralPath $notices -Filter qt_attribution.json -Recurse -File) {
        $records = Get-Content -LiteralPath $file.FullName -Raw -Encoding UTF8 | ConvertFrom-Json
        foreach ($record in $records) {
            foreach ($key in @('LicenseFile','LicenseFiles','CopyrightFile','CopyrightFiles')) {
                if (!$record.PSObject.Properties[$key]) { continue }
                foreach ($entry in $record.$key) {
                    if (!(Test-Path -LiteralPath (Join-Path $file.DirectoryName $entry) -PathType Leaf)) {
                        throw "Unresolved $entry in $($file.FullName)"
                    }
                }
            }
        }
    }
    Write-Output "PASS: $architecture release notices, Qt attribution files and target inventories."
}

function Assert-RejectedKit([string]$Kit, [string]$Reason) {
    try { & $copy -Runtime "$OutputDirectory/invalid" -QtRoot $Kit -Architecture arm64 }
    catch {
        if ($_.Exception.Message -notlike $Reason) { throw }
        return
    }
    throw 'Accepted invalid Qt inventory.'
}
Assert-RejectedKit "$OutputDirectory/kit-x64" 'Qt SBOM does not match*'
$broken = "$OutputDirectory/kit-arm64/sbom/qtimageformats-$version"
Set-Content -LiteralPath "$broken.source.spdx" -Value 'DocumentName: qtsvg'
Assert-RejectedKit "$OutputDirectory/kit-arm64" 'Qt source SBOM does not describe*'
@{name="qtimageformats-$version"; documentNamespace='https://qt.io/spdxdocs/qtimageformats-target-windows-mingw-arm64-fixture'} |
    ConvertTo-Json | Set-Content -LiteralPath "$broken.spdx.json" -Encoding UTF8
Assert-RejectedKit "$OutputDirectory/kit-arm64" 'Qt SBOM does not match*'
Write-Output 'PASS: host, mixed-module and MinGW inventories rejected for ARM64.'
