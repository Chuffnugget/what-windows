[CmdletBinding()]
param([string]$Perl)
& "$PSScriptRoot/Prepare-OpenSSL.ps1" -Architecture arm64 -Perl $Perl
