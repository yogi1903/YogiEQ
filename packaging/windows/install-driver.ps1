#Requires -RunAsAdministrator
[CmdletBinding()]
param([string]$DriverDirectory=(Join-Path $PSScriptRoot 'driver'),
      [string]$SetupTool=(Join-Path $PSScriptRoot 'bin/eq-device-setup.exe'))
$ErrorActionPreference='Stop'
$inf=(Resolve-Path (Join-Path $DriverDirectory 'LocalEqWave.inf')).Path
& (Resolve-Path $SetupTool).Path install $inf
if ($LASTEXITCODE) { throw "Driver installation failed with $LASTEXITCODE" }
