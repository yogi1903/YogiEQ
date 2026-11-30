#Requires -RunAsAdministrator
[CmdletBinding()]
param([string]$SetupTool=(Join-Path $PSScriptRoot 'bin/eq-device-setup.exe'))
$ErrorActionPreference='Stop'
& (Resolve-Path $SetupTool).Path remove
if ($LASTEXITCODE) { throw "Driver removal failed with $LASTEXITCODE" }
