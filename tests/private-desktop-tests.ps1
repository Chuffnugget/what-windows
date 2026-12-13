[CmdletBinding()]
param([switch]$Probe, [switch]$Descendant, [string]$ExpectedDesktop, [string]$SampleArgument)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
. "$root/scripts/TestDesktop.Common.ps1"
if ($Probe -or $Descendant) {
    if (!(Test-OnPrivateDesktop)) { throw 'Test process started outside its private desktop.' }
    if ($Descendant) {
        if ($ExpectedDesktop -cne $env:WHAT_TEST_DESKTOP) { throw 'Test child changed desktop.' }
        # Only create a visible window after verifying its Win32 desktop.
        Add-Type -AssemblyName System.Windows.Forms
        $form = [Windows.Forms.Form]::new()
        try {
            $form.Show()
            [Windows.Forms.Application]::DoEvents()
            if (!$form.Visible -or !$form.IsHandleCreated) { throw 'Private desktop window did not open.' }
        } finally { $form.Dispose() }
        Write-Output 'native window on inherited private desktop'
        return
    }
    if ($SampleArgument -cne 'argument with spaces\') { throw 'Test argument changed in transit.' }
    & (Get-Process -Id $PID).Path -NoProfile -NonInteractive -File $PSCommandPath -Descendant -ExpectedDesktop $env:WHAT_TEST_DESKTOP
    if ($LASTEXITCODE -ne 0) { throw 'Test descendant failed.' }
    [Console]::Error.WriteLine('private stderr')
    exit 29
}
$messages = [Collections.Generic.List[string]]::new()
try {
    & "$root/scripts/Invoke-TestDesktop.ps1" -Executable (Get-Process -Id $PID).Path -Arguments @(
        '-NoProfile','-NonInteractive','-ExecutionPolicy','Bypass','-File',$PSCommandPath,'-Probe',
        '-SampleArgument','argument with spaces\') | ForEach-Object { $messages.Add($_) }
    throw 'A failing private test was reported as passed.'
} catch {
    if ($_.Exception.Message -notmatch 'failed with exit code 29 on the private test desktop\.') { throw }
}
if ('private stderr' -notin $messages -or 'native window on inherited private desktop' -notin $messages) {
    throw "Private test lost output: $messages"
}
Write-Host 'PASS: isolated test and descendant window, arguments, live output streams and exit code.'
