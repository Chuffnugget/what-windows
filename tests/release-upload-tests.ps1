param([string]$OutputDirectory = (Join-Path $env:TEMP ('what-release-upload-tests-' + [guid]::NewGuid().ToString('N'))))
$ErrorActionPreference = 'Stop'
New-Item -ItemType Directory -Path $OutputDirectory -Force | Out-Null
$root = Split-Path $PSScriptRoot -Parent
# Exercise the production source packager offline, including distribution plugins.
$sourceFixture = Join-Path $OutputDirectory 'source-fixture'
$upstream = Join-Path $sourceFixture 'upstream'
$fixtureScripts = Join-Path $sourceFixture 'scripts'
$runtime = Join-Path $sourceFixture 'runtime'
New-Item -ItemType Directory -Path $upstream,$fixtureScripts,"$runtime/licenses" -Force | Out-Null
Copy-Item -LiteralPath "$root/scripts/Prepare-CorrespondingSource.ps1" -Destination $fixtureScripts -Force
Copy-Item -LiteralPath "$root/scripts/qt-release.json" -Destination $fixtureScripts -Force
$imagePlugins = @('qicns','qtiff','qwebp') | ForEach-Object { @{ file="imageformats/$_.dll" } }
@{ qt='6.11.2'; libraries=@($imagePlugins) } | ConvertTo-Json -Depth 4 | Set-Content "$runtime/licenses/DEPENDENCIES.json"
$fixtureModules = @('qtbase','qtdeclarative','qtimageformats','qtsvg','qtwebsockets')
foreach ($module in $fixtureModules) {
    Set-Content -LiteralPath "$upstream/$module-everywhere-src-6.11.2.tar.xz" -Value $module
}
& {
    function Invoke-WebRequest([uri]$Uri, [string]$OutFile, [switch]$UseBasicParsing) {
        if ($Uri.Host -ne 'download.qt.io' -or $Uri.AbsolutePath -notlike '/archive/qt/6.11/6.11.2/submodules/*') {
            throw "Incorrect versioned Qt source URL: $Uri"
        }
        $name = $Uri.Segments[-1]
        if ($name.EndsWith('.sha256')) {
            return @{ Content=(Get-FileHash -LiteralPath (Join-Path $upstream ($name -replace '\.sha256$',''))).Hash }
        }
        Copy-Item -LiteralPath (Join-Path $upstream $name) -Destination $OutFile
    }
    & "$fixtureScripts/Prepare-CorrespondingSource.ps1" -Runtime $runtime -Destination $OutputDirectory
}
$sourceManifest = Get-Content "$OutputDirectory/Qt-source-SHA256SUMS.json" -Raw | ConvertFrom-Json
foreach ($module in $fixtureModules) {
    $archive = "$module-everywhere-src-6.11.2.tar.xz"
    if ((Get-FileHash -LiteralPath (Join-Path $OutputDirectory $archive)).Hash -ne $sourceManifest.$archive) {
        throw "Missing or incorrect source for $module."
    }
}
Write-Host 'PASS: Qt release source archives cover deployed image plugins with matching upstream checksums.'
foreach ($name in @('WHAT-0.0.1-beta.5-Windows-x64-Setup.exe', 'WHAT-0.0.1-beta.5-Windows-x64-UpdatePayload.msix', 'WHAT-0.0.1-beta.5-Windows-x64-Portable.zip', 'WHAT-0.0.1-beta.5-Source.zip')) {
    Set-Content -LiteralPath (Join-Path $OutputDirectory $name) -Value "fixture:$name"
}
function Write-FixtureManifest($Directory, $Architecture, $Version) {
    $payload = "WHAT-$Version-Windows-$Architecture-UpdatePayload.msix"
    $manifest = @{ version=$Version; architecture=$Architecture; installer=$payload;
        sha256=(Get-FileHash -LiteralPath (Join-Path $Directory $payload)).Hash; schema=1; minimumUpdaterVersion=1 }
    if ($Version -like '*-beta.*') {
        $manifest.schema = 2
        $manifest.minimumUpdaterVersion = 2
        $manifest.packageVersion = $Version.Replace('-beta.', '.')
    }
    $name = if ($Architecture -eq 'x64') { 'update.json' } else { 'update-arm64.json' }
    $manifest | ConvertTo-Json | Set-Content (Join-Path $Directory $name)
}
Write-FixtureManifest $OutputDirectory 'x64' '0.0.1-beta.5'
$global:whatUploadFixtureAssets = @(Get-ChildItem -LiteralPath $OutputDirectory -File | ForEach-Object {
    @{
        name = $_.Name
        size = $_.Length
        state = 'uploaded'
        digest = 'sha256:' + (Get-FileHash -LiteralPath $_.FullName).Hash.ToLowerInvariant()
    }
})
$global:whatUploadFixtureTag = 'v0.0.1-beta.5'
# Replace the CLI boundary before invoking the real publication script.
# These tests make no network requests and do not modify GitHub releases.
function global:gh {
    $call = @($args)
    $global:whatUploadFixtureCalls.Add(($call -join ' '))
    $global:LASTEXITCODE = 0
    if ($call[0] -eq 'release' -and $call[1] -eq 'view') {
        if ($global:whatUploadFixtureCase -eq 'new' -and !$global:whatUploadFixtureCreated) {
            $global:LASTEXITCODE = 1
            return
        }
        if ($global:whatUploadFixtureUploaded -and $global:whatUploadFixtureCase -eq 'lookup-failed') {
            $global:LASTEXITCODE = 1
            return
        }
        $draft = $global:whatUploadFixtureCase -ne 'published'
        $tag = $global:whatUploadFixtureTag
        if ($global:whatUploadFixtureUploaded) {
            if ($global:whatUploadFixtureCase -eq 'published-during-upload') { $draft = $false }
            if ($global:whatUploadFixtureCase -eq 'tag-changed') { $tag = 'v0.0.1-beta.6' }
        }
        return @{databaseId=42; isDraft=$draft; tagName=$tag} | ConvertTo-Json -Compress
    }
    if ($call[0] -eq 'release' -and $call[1] -eq 'create') {
        $global:whatUploadFixtureCreated = $true
        return
    }
    if ($call[0] -eq 'release' -and $call[1] -eq 'upload') {
        if ($global:whatUploadFixtureCase -eq 'upload-failed') {
            $global:LASTEXITCODE = 1
            return
        }
        $global:whatUploadFixtureUploaded = $true
        return
    }
    if ($call[0] -eq 'release' -and $call[1] -eq 'edit') { return }
    if ($call[0] -eq 'api') {
        if ($call[1] -eq 'repos/fixture/what/releases?per_page=100') {
            if ($global:whatUploadFixtureCase -eq 'destination-lookup-failed') {
                $global:LASTEXITCODE = 1
                return
            }
            if ($global:whatUploadFixtureCase -eq 'destination-invalid-json') { return 'invalid json' }
            # Include another release to ensure the check matches the exact tag.
            @{tagName='v0.0.1-beta.4'; isDraft=$false} | ConvertTo-Json -Compress
            if ($global:whatUploadFixtureCase -ne 'new') {
                @{tagName=$global:whatUploadFixtureTag; isDraft=($global:whatUploadFixtureCase -ne 'published')} | ConvertTo-Json -Compress
            }
            return
        }
        # GitHub's release-by-tag endpoint does not return drafts.
        if ($call[1] -like '*/releases/tags/*') {
            $global:LASTEXITCODE = 1
            return
        }
        if ($call[1] -ne 'repos/fixture/what/releases/42/assets?per_page=100') {
            throw "Unexpected fixture API path: $($call[1])"
        }
        $assets = @($global:whatUploadFixtureAssets | ForEach-Object { $_.Clone() })
        if ($global:whatUploadFixtureCase -eq 'alias-missing') {
            $assets = @($assets | Where-Object name -ne 'WHAT-Windows-arm64-Setup.exe')
        }
        if ($global:whatUploadFixtureCase -eq 'alias-digest-mismatch') {
            ($assets | Where-Object name -eq 'WHAT-Windows-x64-Setup.exe').digest = 'sha256:wrong'
        }
        if ($global:whatUploadFixtureCase -eq 'digest-mismatch') { $assets[0].digest = 'sha256:wrong' }
        if ($global:whatUploadFixtureCase -eq 'missing') { $assets = $assets[1..($assets.Count - 1)] }
        if ($global:whatUploadFixtureCase -eq 'extra') {
            $assets += @{name='stale.zip'; size=1; state='uploaded'; digest='sha256:wrong'}
        }
        return $assets | ForEach-Object { $_ | ConvertTo-Json -Compress }
    }
    throw "Unexpected fixture CLI call: $($call -join ' ')"
}
function Assert-RejectedRelease([string]$Directory, [string]$ExpectedError = 'Qt source archives*') {
    $rejected = $false
    try { & "$root/scripts/Publish-Release.ps1" -ArtifactDirectory $Directory -Tag 'v0.0.1-beta.5' -Repository 'fixture/what' }
    catch {
        if ($_.Exception.Message -notlike $ExpectedError) { throw }
        $rejected = $true
    }
    if (!$rejected -or $global:whatUploadFixtureCalls.Count) { throw "Invalid release reached the release destination: $Directory" }
}
try {
    $incomplete = Join-Path $OutputDirectory 'missing-image-sources'
    New-Item -ItemType Directory -Path $incomplete -Force | Out-Null
    Get-ChildItem -LiteralPath $OutputDirectory -File | Where-Object Name -notlike 'qtimageformats-*.tar.xz' |
        Copy-Item -Destination $incomplete
    $global:whatUploadFixtureCalls = [Collections.Generic.List[string]]::new()
    Assert-RejectedRelease $incomplete
    Write-Host 'PASS: missing Qt image plugin source archive is rejected before upload.'
    # Dropping the archive and its checksum together used to pass the count check.
    $sourceManifest.PSObject.Properties.Remove('qtimageformats-everywhere-src-6.11.2.tar.xz')
    $sourceManifest | ConvertTo-Json | Set-Content "$incomplete/Qt-source-SHA256SUMS.json"
    Assert-RejectedRelease $incomplete
    Write-Host 'PASS: missing Qt image plugin archive and matching checksum are rejected together.'
    $stale = 'qtimageformats-everywhere-src-6.11.1.tar.xz'
    Set-Content "$incomplete/$stale" 'older module'
    $sourceManifest | Add-Member -NotePropertyName $stale -NotePropertyValue (Get-FileHash "$incomplete/$stale").Hash
    $sourceManifest | ConvertTo-Json | Set-Content "$incomplete/Qt-source-SHA256SUMS.json"
    Assert-RejectedRelease $incomplete
    Write-Host 'PASS: stale Qt module rejected even with a valid checksum and archive count.'

    $wrongVersion = Join-Path $OutputDirectory 'wrong-source-version'
    New-Item -ItemType Directory -Path $wrongVersion -Force | Out-Null
    Get-ChildItem -LiteralPath $OutputDirectory -File | Where-Object Name -notlike '*Source.zip' |
        Copy-Item -Destination $wrongVersion
    Set-Content "$wrongVersion/WHAT-0.0.1-beta.4-Source.zip" 'mismatched source'
    Assert-RejectedRelease $wrongVersion 'Expected one WHAT source archive*'
    Write-Host 'PASS: WHAT source archive must match the release tag.'
    foreach ($extra in @('build.log', 'WHAT-Windows-x64-Setup.exe', 'update-x64.json', 'ARTIFACTS.json')) {
        $unexpected = Join-Path $OutputDirectory "unexpected-$extra"
        New-Item -ItemType Directory -Path $unexpected -Force | Out-Null
        Get-ChildItem -LiteralPath $OutputDirectory -File | Copy-Item -Destination $unexpected
        Set-Content -LiteralPath (Join-Path $unexpected $extra) -Value 'local file'
        Assert-RejectedRelease $unexpected "Unexpected release assets: $extra.*"
    }
    Write-Host 'PASS: unexpected local files and stale download aliases are rejected before contacting GitHub.'
    # GitHub preserves asset case and the updater requires the exact spelling.
    $wrongCase = Join-Path $OutputDirectory 'wrong-manifest-case'
    New-Item -ItemType Directory -Path $wrongCase -Force | Out-Null
    Get-ChildItem -LiteralPath $OutputDirectory -File | Where-Object Name -ne 'update.json' |
        Copy-Item -Destination $wrongCase
    Copy-Item -LiteralPath "$OutputDirectory/update.json" -Destination "$wrongCase/UPDATE.JSON"
    Assert-RejectedRelease $wrongCase 'No supported update manifest*'
    Write-Host 'PASS: wrong-case update manifest rejected before contacting GitHub.'
    $manifestPath = Join-Path $OutputDirectory 'update.json'
    $originalManifest = [IO.File]::ReadAllBytes($manifestPath)
    foreach ($invalid in @(@{sha256=('0' * 64)}, @{installer='wrong.msix'}, @{schema=1; minimumUpdaterVersion=1},
                           @{schema='2'}, @{minimumUpdaterVersion=3}, @{packageVersion='0.0.1.4'})) {
        $broken = Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json
        foreach ($key in $invalid.Keys) { $broken.$key = $invalid[$key] }
        try {
            $broken | ConvertTo-Json | Set-Content -LiteralPath $manifestPath
            $rejected = $false
            try { & "$root/scripts/Publish-Release.ps1" -ArtifactDirectory $OutputDirectory -Tag 'v0.0.1-beta.5' -Repository 'fixture/what' }
            catch { $rejected = $_.Exception.Message -match 'payload|updater schema' }
            if (!$rejected -or $global:whatUploadFixtureCalls.Count) { throw "Invalid update manifest reached the release destination: $($invalid.Keys)" }
        } finally { [IO.File]::WriteAllBytes($manifestPath, $originalManifest) }
    }
    Write-Host 'PASS: incorrect payload, checksum, schema and package version are rejected before upload.'
    # Local packaging adds a report beside the public files. The expected
    # remote set above deliberately contains only the public files.
    $local = Join-Path $OutputDirectory 'local-installer-output'
    New-Item -ItemType Directory -Path $local -Force | Out-Null
    Get-ChildItem -LiteralPath $OutputDirectory -File | Copy-Item -Destination $local
    $report = Join-Path $local 'artifacts.json'
    Set-Content -LiteralPath $report -Value '{"installer":"local path"}'
    $reportHash = (Get-FileHash -LiteralPath $report).Hash
    $global:whatUploadFixtureCase = 'draft'
    & "$root/scripts/Publish-Release.ps1" -ArtifactDirectory $local -Tag 'v0.0.1-beta.5' -Repository 'fixture/what'
    $uploads = @($global:whatUploadFixtureCalls | Where-Object { $_ -like 'release upload*' })
    if ($uploads.Count -ne 1 -or $uploads[0] -like '*artifacts.json*' -or (Get-FileHash -LiteralPath $report).Hash -ne $reportHash) {
        throw 'The local installer report must remain on disk and out of the upload.'
    }
    Write-Host 'PASS: local installer report preserved and excluded from publication.'
    foreach ($case in @('new', 'draft', 'published', 'destination-lookup-failed', 'destination-invalid-json')) {
        $global:whatUploadFixtureCase = $case
        $global:whatUploadFixtureCalls = [Collections.Generic.List[string]]::new()
        $failure = $null
        try {
            & "$root/scripts/Publish-Release.ps1" -CheckOnly -Tag 'v0.0.1-beta.5' -Repository 'fixture/what'
        } catch { $failure = $_ }
        if (($null -eq $failure) -ne ($case -in @('new', 'draft'))) { throw "Incorrect release preflight result: $case. $failure" }
        if ($global:whatUploadFixtureCalls.Count -ne 1 -or $global:whatUploadFixtureCalls[0] -notlike 'api * --paginate --jq *') {
            throw "Preflight must only read release metadata: $case"
        }
        Write-Host "PASS: release preflight $case"
    }
    $cases = @('new', 'draft', 'published', 'upload-failed', 'digest-mismatch', 'missing', 'extra',
        'lookup-failed', 'published-during-upload', 'tag-changed', 'destination-lookup-failed', 'destination-invalid-json')
    foreach ($case in $cases) {
        $global:whatUploadFixtureCase = $case
        $global:whatUploadFixtureCalls = [Collections.Generic.List[string]]::new()
        $global:whatUploadFixtureCreated = $false
        $global:whatUploadFixtureUploaded = $false
        $failure = $null
        try {
            & "$root/scripts/Publish-Release.ps1" -ArtifactDirectory $OutputDirectory -Tag 'v0.0.1-beta.5' -Repository 'fixture/what'
        } catch {
            $failure = $_
        }
        $published = @($global:whatUploadFixtureCalls | Where-Object { $_ -like 'release edit*--draft=false*' }).Count
        if ($case -in @('new', 'draft')) {
            if ($failure -or $published -ne 1) { throw "Complete fixture did not publish: $case. $failure" }
            if (@($global:whatUploadFixtureCalls | Where-Object { $_ -like 'release edit*--prerelease --latest=false' }).Count -ne 1 -or
                @($global:whatUploadFixtureCalls | Where-Object { $_ -like 'release upload*WHAT-Windows-*-Setup.exe*' }).Count) {
                throw 'Beta releases must not replace the stable downloads.'
            }
        } elseif (!$failure -or $published -ne 0) {
            throw "Unsafe fixture was published: $case"
        }
        if ($case -eq 'new' -and !$global:whatUploadFixtureCreated) { throw 'New release was not created.' }
        if ($case -eq 'draft' -and $global:whatUploadFixtureCreated) { throw 'Existing draft was recreated.' }
        if ($case -in @('published', 'destination-lookup-failed', 'destination-invalid-json') -and
            @($global:whatUploadFixtureCalls | Where-Object { $_ -like 'release *' }).Count) {
            throw "Unsafe release destination was modified: $case"
        }
        Write-Host "PASS: release upload boundary $case"
    }
    # Add a second architecture to the same release, still using a mocked CLI.
    foreach ($ending in @('Setup.exe', 'UpdatePayload.msix', 'Portable.zip')) {
        Set-Content (Join-Path $OutputDirectory "WHAT-0.0.1-beta.5-Windows-arm64-$ending") 'ARM64 fixture'
    }
    Write-FixtureManifest $OutputDirectory 'arm64' '0.0.1-beta.5'
    $global:whatUploadFixtureAssets = @(Get-ChildItem -LiteralPath $OutputDirectory -File | ForEach-Object {
        @{ name=$_.Name; size=$_.Length; state='uploaded'; digest=('sha256:' + (Get-FileHash -LiteralPath $_.FullName).Hash.ToLowerInvariant()) }
    })
    $global:whatUploadFixtureCase = 'draft'
    $global:whatUploadFixtureCalls.Clear()
    & "$root/scripts/Publish-Release.ps1" -ArtifactDirectory $OutputDirectory -Tag 'v0.0.1-beta.5' -Repository 'fixture/what'
    if (@($global:whatUploadFixtureCalls | Where-Object { $_ -like 'release edit*--draft=false*' }).Count -ne 1) { throw 'Combined architecture release was rejected.' }
    @{ architecture='x64'; version='0.0.1-beta.5' } | ConvertTo-Json | Set-Content (Join-Path $OutputDirectory 'update-arm64.json')
    $global:whatUploadFixtureCalls.Clear()
    $rejected = $false
    try { & "$root/scripts/Publish-Release.ps1" -ArtifactDirectory $OutputDirectory -Tag 'v0.0.1-beta.5' -Repository 'fixture/what' }
    catch { $rejected = $_.Exception.Message -match 'architecture differs' }
    if (!$rejected -or $global:whatUploadFixtureCalls.Count) { throw 'Mismatched ARM64 manifest reached GitHub.' }
    Write-Host 'PASS: combined architectures and mismatched manifest rejection'

    # Stable releases publish two byte-identical installer aliases for the README.
    # Reuse the directory across attempts to exercise retries after a failed upload.
    $stableDirectory = Join-Path $OutputDirectory 'stable'
    New-Item -ItemType Directory -Path $stableDirectory -Force | Out-Null
    foreach ($architecture in @('x64', 'arm64')) {
        foreach ($ending in @('Setup.exe', 'UpdatePayload.msix', 'Portable.zip')) {
            Set-Content (Join-Path $stableDirectory "WHAT-0.0.1-Windows-$architecture-$ending") "Stable $architecture $ending fixture"
        }
        Write-FixtureManifest $stableDirectory $architecture '0.0.1'
    }
    Set-Content (Join-Path $stableDirectory 'WHAT-0.0.1-Source.zip') 'Stable source fixture'
    Get-ChildItem -LiteralPath $OutputDirectory -File | Where-Object { $_.Name -like '*.tar.xz' -or $_.Name -eq 'Qt-source-SHA256SUMS.json' } |
        Copy-Item -Destination $stableDirectory
    $global:whatUploadFixtureAssets = @(Get-ChildItem -LiteralPath $stableDirectory -File | ForEach-Object {
        @{ name=$_.Name; size=$_.Length; state='uploaded'; digest=('sha256:' + (Get-FileHash -LiteralPath $_.FullName).Hash.ToLowerInvariant()) }
    })
    foreach ($architecture in @('x64', 'arm64')) {
        $alias = ($global:whatUploadFixtureAssets | Where-Object name -eq "WHAT-0.0.1-Windows-$architecture-Setup.exe").Clone()
        $alias.name = "WHAT-Windows-$architecture-Setup.exe"
        $global:whatUploadFixtureAssets += $alias
    }
    $global:whatUploadFixtureTag = 'v0.0.1'
    foreach ($case in @('new', 'draft', 'alias-missing', 'alias-digest-mismatch', 'upload-failed', 'published', 'draft')) {
        $global:whatUploadFixtureCase = $case
        $global:whatUploadFixtureCalls.Clear()
        $global:whatUploadFixtureCreated = $false
        $global:whatUploadFixtureUploaded = $false
        $failure = $null
        try {
            & "$root/scripts/Publish-Release.ps1" -ArtifactDirectory $stableDirectory -Tag 'v0.0.1' -Repository 'fixture/what'
        } catch { $failure = $_ }
        $published = @($global:whatUploadFixtureCalls | Where-Object { $_ -like 'release edit*--draft=false*' }).Count
        if ($case -in @('new', 'draft')) {
            if ($failure -or $published -ne 1 -or
                @($global:whatUploadFixtureCalls | Where-Object { $_ -like 'release edit*--prerelease=false --latest' }).Count -ne 1) {
                throw "Stable release did not publish as latest: $case. $failure"
            }
        } elseif (!$failure -or $published) { throw "Invalid stable release was published: $case" }
        foreach ($architecture in @('x64', 'arm64')) {
            $original = Join-Path $stableDirectory "WHAT-0.0.1-Windows-$architecture-Setup.exe"
            $alias = Join-Path $stableDirectory "latest-downloads/WHAT-Windows-$architecture-Setup.exe"
            if ((Get-FileHash -LiteralPath $original).Hash -ne (Get-FileHash -LiteralPath $alias).Hash) {
                throw "Stable installer alias differs from the signed build: $architecture"
            }
            if ($case -in @('new', 'draft') -and
                @($global:whatUploadFixtureCalls | Where-Object { $_ -like "release upload*WHAT-Windows-$architecture-Setup.exe*" }).Count -ne 1) {
                throw "Stable installer alias was not uploaded: $architecture"
            }
        }
        Write-Host "PASS: stable installer links $case"
    }
} finally {
    Remove-Item Function:\gh
    Remove-Variable whatUploadFixtureTag,whatUploadFixtureAssets,whatUploadFixtureCase,whatUploadFixtureCalls,whatUploadFixtureCreated,whatUploadFixtureUploaded -Scope Global -ErrorAction SilentlyContinue
}
