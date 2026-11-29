[CmdletBinding()]
param([ValidateSet('Debug','Release')][string]$Configuration='Release',
      [string]$Output=(Join-Path $PSScriptRoot '../../build/driver/windows'))
$ErrorActionPreference='Stop'
$source=(Resolve-Path "$PSScriptRoot/../../drivers/windows-wavert").Path
& msbuild "$source/LocalEqWave.vcxproj" /m "/p:Configuration=$Configuration" /p:Platform=x64
if ($LASTEXITCODE) { throw "Driver build failed with $LASTEXITCODE" }
New-Item -Path $Output -ItemType Directory -Force | Out-Null
foreach($file in 'LocalEqWave.sys','LocalEqWave.inf') {
    $artifact=Get-ChildItem "$source/build/x64/$Configuration" -Recurse -Filter $file | Select-Object -First 1
    if (!$artifact) { throw "Driver build did not produce $file" }
    Copy-Item $artifact.FullName (Join-Path $Output $file) -Force
}
# Generate the catalogue from the exact package submitted for signing.
$kits=Get-ItemPropertyValue "HKLM:\SOFTWARE\Microsoft\Windows Kits\Installed Roots" KitsRoot10
$catalog=Get-ChildItem (Join-Path $kits 'bin') -Recurse -Filter Inf2Cat.exe |
    Where-Object { $_.Directory.Name -in 'x86','x64' } |
    Sort-Object FullName -Descending | Select-Object -First 1
if (!$catalog) { throw 'Install the WDK Inf2Cat tool' }
& $catalog.FullName "/driver:$((Resolve-Path $Output).Path)" '/os:10_X64' '/uselocaltime'
if ($LASTEXITCODE) { throw "Catalogue generation failed with $LASTEXITCODE" }
Write-Output "Stage the signed catalogue, INF and SYS together from $Output."
