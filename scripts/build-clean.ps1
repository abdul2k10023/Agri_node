# Discard generated build files and rebuild from scratch.
[CmdletBinding()]
param([ValidateSet('Sender', 'Receiver')][string]$Role = 'Sender')
$ErrorActionPreference = 'Stop'
& (Join-Path $PSScriptRoot 'build.ps1') -Role $Role -Pristine
