[CmdletBinding(DefaultParameterSetName = 'Publish')]
param(
    [Parameter(Mandatory, ParameterSetName = 'Publish')][string]$ArtifactDirectory,
    [Parameter(Mandatory, ParameterSetName = 'Check')][switch]$CheckOnly,
    [Parameter(Mandatory)][string]$Tag,
    [Parameter(Mandatory)][string]$Repository
)
$ErrorActionPreference = 'Stop'
if ($Tag -cnotmatch '^v(0|[1-9][0-9]{0,4})\.(0|[1-9][0-9]{0,4})\.(0|[1-9][0-9]{0,4})(?:-beta\.([1-9][0-9]{0,4}))?\z') { throw 'Invalid release tag.' }
$version = $Tag.Substring(1)
$packageVersion = & { . "$PSScriptRoot/Release.Common.ps1"; Get-PackageVersion $version }
if (@($packageVersion.Split('.') | Where-Object { [int]$_ -gt 65535 }).Count) { throw 'Release version exceeds Windows package limits.' }
if ($Repository -notmatch '^[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+$') { throw 'Invalid repository.' }
function Get-ReleaseTarget {
    # Listing releases includes drafts and distinguishes an unused tag from a
    # failed lookup. A network or authentication error must stop the build.
    $releases = & gh api "repos/$Repository/releases?per_page=100" --paginate --jq '.[] | {tagName: .tag_name, isDraft: .draft} | @json'
    if ($LASTEXITCODE -ne 0) { throw 'Could not check the release destination. Resolve the GitHub error before building.' }
    $existing = @($releases | ForEach-Object { $_ | ConvertFrom-Json } | Where-Object tagName -CEQ $Tag)
    if ($existing.Count -gt 1) { throw "More than one release uses $Tag." }
    if ($existing.Count -and $existing[0].isDraft -ne $true) {
        throw "Release $Tag is already published. Bump the project version and use a new tag; published assets cannot be replaced."
    }
    return $existing
}
if ($CheckOnly) {
    Get-ReleaseTarget | Out-Null
    Write-Host "Release destination is available: $Repository $Tag"
    return
}
# Build-Installers also writes a local report containing absolute paths. Keep
# that report on disk, outside both the upload and the expected remote set.
$files = @(Get-ChildItem -LiteralPath $ArtifactDirectory -File -Force | Where-Object Name -cne 'artifacts.json')
$manifests = @($files | Where-Object Name -cin @('update.json', 'update-arm64.json'))
if (!$manifests.Count) { throw 'No supported update manifest found.' }
$publicNames = @('Qt-source-SHA256SUMS.json', "WHAT-$version-Source.zip") + $manifests.Name
foreach ($manifest in $manifests) {
    $update = Get-Content -LiteralPath $manifest.FullName -Raw | ConvertFrom-Json
    $architecture = if ($manifest.Name -eq 'update.json') { 'x64' } else { 'arm64' }
    if ($update.architecture -cne $architecture -or $update.version -cne $version) {
        throw "Update manifest version or architecture differs: $($manifest.Name)"
    }
    foreach ($ending in @('Setup.exe', 'UpdatePayload.msix', 'Portable.zip')) {
        $name = "WHAT-$version-Windows-$architecture-$ending"
        if (@($files | Where-Object Name -ceq $name).Count -ne 1) { throw "Missing release asset: $name" }
        $publicNames += $name
    }
    $schema = $update.schema
    $minimum = $update.minimumUpdaterVersion
    if (($schema -isnot [long] -and $schema -isnot [int]) -or
        ($minimum -isnot [long] -and $minimum -isnot [int]) -or $minimum -ne $schema -or
        !(($schema -eq 1 -and $version -notlike '*-beta.*') -or
          ($schema -eq 2 -and $update.packageVersion -ceq $packageVersion))) {
        throw "Incompatible updater schema or package version: $($manifest.Name)"
    }
    $payload = "WHAT-$version-Windows-$architecture-UpdatePayload.msix"
    if ($update.installer -cne $payload -or $update.sha256 -isnot [string] -or
        $update.sha256 -ne (Get-FileHash -LiteralPath (Join-Path $ArtifactDirectory $payload) -Algorithm SHA256).Hash) {
        throw "Update manifest filename or SHA-256 differs from its payload: $($manifest.Name)"
    }
}
if (@($files | Where-Object Name -like '*Source.zip').Count -ne 1 -or "WHAT-$version-Source.zip" -cnotin $files.Name) {
    throw 'Expected one WHAT source archive matching the release version.'
}
if ('Qt-source-SHA256SUMS.json' -cnotin $files.Name) { throw 'Missing Qt source checksum inventory.' }
$qtSources = Get-Content -LiteralPath (Join-Path $ArtifactDirectory 'Qt-source-SHA256SUMS.json') -Raw | ConvertFrom-Json
$qt = Get-Content -LiteralPath "$PSScriptRoot/qt-release.json" -Raw | ConvertFrom-Json
$requiredQtSources = @($qt.modules | ForEach-Object { "$_-everywhere-src-$($qt.version).tar.xz" })
$qtArchives = @($files | Where-Object Name -like '*-everywhere-src-*.tar.xz')
if (!$qtArchives.Count -or $qtArchives.Count -ne @($qtSources.PSObject.Properties).Count -or
    $qtArchives.Count -ne $requiredQtSources.Count -or
    @($requiredQtSources | Where-Object { $_ -cnotin $qtArchives.Name }).Count) {
    throw 'Qt source archives do not match the required modules, version or checksum inventory.'
}
$publicNames += $requiredQtSources
$unexpected = @($files | Where-Object { $_.Name -cnotin $publicNames })
if ($unexpected.Count) {
    throw "Unexpected release assets: $($unexpected.Name -join ', '). Only public files for this tag and its architectures may be uploaded."
}
foreach ($archive in $qtArchives) {
    $checksum = $qtSources.PSObject.Properties[$archive.Name]
    if (!$checksum -or $checksum.Value -notmatch '^[a-fA-F0-9]{64}$' -or
        (Get-FileHash -LiteralPath $archive.FullName -Algorithm SHA256).Hash -ne $checksum.Value) {
        throw "Qt source checksum mismatch: $($archive.Name)"
    }
}
if ($files | Where-Object { $_.Length -eq 0 -or $_.Extension -in @('.pfx', '.key', '.pem') }) { throw 'Empty or private release asset.' }
function Invoke-ReleaseGh([string[]]$Arguments) {
    $output = & gh @Arguments
    if ($LASTEXITCODE -ne 0) { throw "GitHub release operation failed: $($Arguments[0]). The release remains unpublished." }
    return $output
}
# A rerun can resume a draft. Never overwrite a published release.
$existing = Get-ReleaseTarget
# Native /releases/latest/download links need filenames that survive version bumps.
# Keep the versioned assets for existing consumers and verify these identical
# stable-only copies alongside them before publishing the draft.
if ($Tag -notlike '*-beta.*') {
    $downloadDirectory = Join-Path $ArtifactDirectory 'latest-downloads'
    New-Item -ItemType Directory -Path $downloadDirectory -Force | Out-Null
    foreach ($manifest in $manifests) {
        $architecture = if ($manifest.Name -eq 'update.json') { 'x64' } else { 'arm64' }
        $installer = Join-Path $ArtifactDirectory "WHAT-$($Tag.Substring(1))-Windows-$architecture-Setup.exe"
        $download = Join-Path $downloadDirectory "WHAT-Windows-$architecture-Setup.exe"
        Copy-Item -LiteralPath $installer -Destination $download -Force
        $files += Get-Item -LiteralPath $download
    }
}
if (!$existing) {
    Invoke-ReleaseGh @('release', 'create', $Tag, '--repo', $Repository, '--verify-tag', '--draft', '--title', $Tag,
        '--notes', 'For Windows installation, download and run the Setup.exe asset. UpdatePayload.msix and update.json are for the in-app updater.', '--generate-notes') | Out-Host
}
Invoke-ReleaseGh (@('release', 'upload', $Tag, '--repo', $Repository, '--clobber') + @($files.FullName)) | Out-Host
# Verify the exact remote set and content before making the draft public. This
# deliberately fails closed on missing digests, interrupted uploads or stale assets.
# The REST release-by-tag endpoint only returns published releases. The CLI
# can find drafts and supplies the numeric ID needed to list their assets.
$release = (Invoke-ReleaseGh @('release', 'view', $Tag, '--repo', $Repository,
    '--json', 'databaseId,isDraft,tagName')) | ConvertFrom-Json
if ($release.isDraft -ne $true -or $release.tagName -cne $Tag) { throw 'Release changed during upload; refusing publication.' }
$assets = @(Invoke-ReleaseGh @('api', "repos/$Repository/releases/$($release.databaseId)/assets?per_page=100", '--paginate', '--jq', '.[] | @json') |
    ForEach-Object { $_ | ConvertFrom-Json })
if ($assets.Count -ne $files.Count) { throw 'Draft assets do not match this build; refusing publication.' }
foreach ($file in $files) {
    $asset = @($assets | Where-Object name -ceq $file.Name)
    $digest = 'sha256:' + (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
    if ($asset.Count -ne 1 -or $asset[0].state -ne 'uploaded' -or $asset[0].size -ne $file.Length -or $asset[0].digest -cne $digest) {
        throw "Draft asset verification failed: $($file.Name)."
    }
}
$flags = if ($Tag -like '*-beta.*') { @('--prerelease', '--latest=false') } else { @('--prerelease=false', '--latest') }
Invoke-ReleaseGh (@('release', 'edit', $Tag, '--repo', $Repository, '--draft=false') + $flags) | Out-Host
