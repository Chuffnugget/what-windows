[CmdletBinding()]
param([Parameter(Mandatory,Position=0)][string]$Executable,
      [Parameter(Position=1,ValueFromRemainingArguments)][string[]]$Arguments = @())
$ErrorActionPreference = 'Stop'
$target = (Get-Command $Executable -CommandType Application -ErrorAction Stop | Select-Object -First 1).Source
$directory = Join-Path ([IO.Path]::GetTempPath()) ('WHAT-test-desktop-' + [guid]::NewGuid().ToString('N'))
$runner = Join-Path $directory 'TestDesktop.exe'
$argumentFile = Join-Path $directory 'arguments.bin'
New-Item -ItemType Directory -Path $directory -ErrorAction Stop | Out-Null
try {
    $compiler = Join-Path $env:WINDIR 'Microsoft.NET/Framework64/v4.0.30319/csc.exe'
    $source = Join-Path $PSScriptRoot 'TestDesktop.cs'
    & $compiler /nologo /target:winexe /optimize+ "/out:$runner" $source
    if ($LASTEXITCODE -ne 0) { throw 'Could not compile the private desktop test launcher.' }
    # Windows PowerShell 5.1 alters empty arguments, quotes and trailing backslashes when
    # invoking native programs. A length-prefixed argument file also handles embedded newlines.
    $writer = [IO.BinaryWriter]::new([IO.File]::OpenWrite($argumentFile))
    try {
        $writer.Write([int]($Arguments.Count + 1))
        $writer.Write([string]$target)
        foreach ($argument in $Arguments) { $writer.Write([string]$argument) }
    } finally { $writer.Dispose() }
    # Force redirected pipes even in an interactive console. Preserve live output in build transcripts.
    $ErrorActionPreference = 'Continue'
    & $runner --arguments $argumentFile 2>&1 | ForEach-Object { $_.ToString() }
    $code = $LASTEXITCODE
} finally {
    if (Test-Path -LiteralPath $argumentFile) { Remove-Item -LiteralPath $argumentFile -Force }
    if (Test-Path -LiteralPath $runner) { Remove-Item -LiteralPath $runner -Force }
    [IO.Directory]::Delete($directory)
}
if ($code -ne 0) { throw "$(Split-Path $Executable -Leaf) failed with exit code $code on the private test desktop." }
