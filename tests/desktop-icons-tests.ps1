$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
# Build-All already requires native Python for the protocol contract. Avoid the
# Windows Store alias and MSYS Python when running the icon importer fixtures.
$python = $null
foreach ($candidate in @(Get-Command python.exe -All -ErrorAction SilentlyContinue)) {
    if ($candidate.Source -like '*\WindowsApps\*') { continue }
    $platform = & $candidate.Source -c "import sys; print('native' if sys.platform == 'win32' and sys.version_info >= (3, 10) else 'unsupported')"
    if ($LASTEXITCODE -eq 0 -and $platform -eq 'native') { $python = $candidate.Source; break }
}
if (!$python) { throw 'Native Windows Python 3.10+ is required on PATH for the desktop icon tests.' }
& $python -B -m unittest discover -s "$root/scripts/desktop_icons/tests" -v
if ($LASTEXITCODE -ne 0) { throw 'Desktop icon validation tests failed.' }
