[CmdletBinding()]
param([Parameter(Mandatory)][ValidateSet('x64','arm64')][string]$Architecture, [string]$Perl)
. "$PSScriptRoot/Release.Common.ps1"
$root = Join-Path $ProjectRoot 'build/dependencies'
$prefix = Join-Path $root "openssl-$Architecture"
$work = Join-Path $root "openssl-build-$Architecture"
$source = Join-Path $work 'openssl-3.5.9'
New-Item -ItemType Directory -Path $work -Force | Out-Null

function Get-VerifiedArchive([string]$Url, [string]$Path, [string]$Hash) {
    if ((Test-Path -LiteralPath $Path -PathType Leaf) -and
        (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash -eq $Hash) { return }

    $partial = "$Path.$([guid]::NewGuid().ToString('N')).partial"
    try {
        Write-Host "Downloading $(Split-Path $Path -Leaf)..."
        Invoke-WebRequest $Url -OutFile $partial -UseBasicParsing -ErrorAction Stop
        if ((Get-FileHash -LiteralPath $partial -Algorithm SHA256).Hash -ne $Hash) {
            throw "Downloaded archive checksum differs: $Url."
        }
        if ([IO.File]::Exists($Path)) {
            [IO.File]::Replace($partial, $Path, [NullString]::Value)
        } else {
            try { [IO.File]::Move($partial, $Path) }
            catch [IO.IOException] {
                # Another architecture may have finished the same download first.
                if (![IO.File]::Exists($Path) -or (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash -ne $Hash) { throw }
            }
        }
    } finally {
        if ([IO.File]::Exists($partial)) { [IO.File]::Delete($partial) }
    }
}

function Expand-PerlRuntime([string]$Archive, [string]$Destination) {
    $executable = Join-Path $Destination 'perl/bin/perl.exe'
    $completed = Join-Path $Destination '.what-perl-ready'
    if ((Test-Path -LiteralPath $completed -PathType Leaf) -and
        (Test-Path -LiteralPath $executable -PathType Leaf)) { return }

    if (Test-Path -LiteralPath $completed -PathType Leaf) { Remove-Item -LiteralPath $completed -Force }
    New-Item -ItemType Directory -Path $Destination -Force | Out-Null
    Write-Host 'Extracting the portable Perl runtime...'
    # MSVC supplies the compiler. Skip Strawberry's GCC tools and avoid
    # Expand-Archive's rollback, which can hide the original extraction error.
    Invoke-Checked 'tar.exe' @('-xf', $Archive, '-C', $Destination, 'perl/') | ForEach-Object { Write-Host $_ }
    if (!(Test-Path -LiteralPath $executable -PathType Leaf)) {
        throw "Perl extraction did not produce $executable."
    }
    # A partial extraction can already contain perl.exe. Only reuse a directory
    # after the complete runtime has been extracted successfully.
    Set-Content -LiteralPath $completed -Value '5.40.0.1' -Encoding ASCII
}

function Expand-OpenSSLSource([string]$Archive, [string]$SourceDirectory) {
    $ready = Join-Path $SourceDirectory '.what-source-ready'
    $configure = Join-Path $SourceDirectory 'Configure'
    if ((Test-Path -LiteralPath $ready -PathType Leaf) -and (Test-Path -LiteralPath $configure -PathType Leaf)) { return }
    if (Test-Path -LiteralPath $ready) { Remove-Item -LiteralPath $ready -Force }
    Invoke-Checked 'tar.exe' @('-xf', $Archive, '-C', (Split-Path -Parent $SourceDirectory))
    if (!(Test-Path -LiteralPath $configure -PathType Leaf)) { throw "OpenSSL extraction did not produce $configure." }
    Set-Content -LiteralPath $ready -Value 'complete' -Encoding ASCII
}

# A portable build tool, installed only under this checkout. MSYS Perl cannot
# generate a native MSVC build, so do not pick Git's perl.exe from PATH.
if (!$Perl) {
    $perlRoot = Join-Path $root 'strawberry-perl-5.40.0.1'
    $archive = Join-Path $root 'strawberry-perl-5.40.0.1.zip'
    Get-VerifiedArchive 'https://github.com/StrawberryPerl/Perl-Dist-Strawberry/releases/download/SP_54001_64bit_UCRT/strawberry-perl-5.40.0.1-64bit-portable.zip' $archive '754f3e2a8e473dc68d1540c7802fb166a025f35ef18960c4564a31f8b5933907'
    Expand-PerlRuntime $archive $perlRoot
    $Perl = "$perlRoot/perl/bin/perl.exe"
}
$archive = Join-Path $root 'openssl-3.5.9.tar.gz'
Get-VerifiedArchive 'https://github.com/openssl/openssl/releases/download/openssl-3.5.9/openssl-3.5.9.tar.gz' $archive '603f5602e2eef00d77fbd429d34dcd5822bb301757a1bc9cdb24c670f1eb859a'
Expand-OpenSSLSource $archive $source
$vswhere = Find-Tool 'vswhere.exe' @('C:/Program Files (x86)/Microsoft Visual Studio/Installer/vswhere.exe')
$vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$vs) { throw 'Install the Visual Studio Desktop C++ build tools.' }
if ($Architecture -eq 'arm64' -and !(Test-Path "$vs/VC/Tools/MSVC/14.44.*/bin/Hostx64/arm64/cl.exe")) {
    throw 'Install MSVC v143 14.44 ARM64 build tools first.'
}
$vcArguments = if ($Architecture -eq 'arm64') { 'amd64_arm64 -vcvars_ver=14.44' } else { 'amd64' }
$target = if ($Architecture -eq 'arm64') { 'VC-WIN64-ARM' } else { 'VC-WIN64A' }
$asm = if ($Architecture -eq 'x64' -and !(Get-Command nasm.exe -ErrorAction SilentlyContinue)) { 'no-asm' } else { '' }
$command = Join-Path $root "build-openssl-$Architecture.cmd"
@"
@echo off
call "$vs\VC\Auxiliary\Build\vcvarsall.bat" $vcArguments >nul
if errorlevel 1 exit /b 1
set "PATH=$(Split-Path $Perl);%PATH%"
rem Native Windows Perl does not recognize Unix UTF-8 locale names.
set "LC_ALL=C"
cd /d "$source"
"$Perl" Configure $target $asm shared no-tests no-makedepend --prefix="$prefix" --openssldir="$prefix/ssl" --libdir=lib
if errorlevel 1 exit /b 1
nmake /nologo
if errorlevel 1 exit /b 1
nmake /nologo install_sw
exit /b %errorlevel%
"@ | Set-Content -LiteralPath $command -Encoding ASCII
# Use the host stream so Build-All records this output during tool discovery.
Invoke-Checked $env:ComSpec @('/d', '/c', "`"$command`"") | ForEach-Object { Write-Host $_ }
Write-Host "$Architecture OpenSSL: $prefix"
