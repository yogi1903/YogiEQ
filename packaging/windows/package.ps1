[CmdletBinding(DefaultParameterSetName='Driver')]
param(
    [Parameter(Mandatory)][string]$BuildDirectory,
    [Parameter(Mandatory)][string]$QtBin,
    [Parameter(Mandatory,ParameterSetName='Driver')][string]$DriverPackage,
    [Parameter(Mandatory,ParameterSetName='AppOnly')][switch]$AppOnly,
    [Parameter(Mandatory)][string]$OutputDirectory,
    [string]$Version='0.1.0',
    [string]$CertificateThumbprint,
    [string]$TimestampServer='http://timestamp.digicert.com',
    [string]$InnoCompiler='ISCC.exe',
    [string]$SignTool='signtool.exe'
)
$ErrorActionPreference='Stop'
function Invoke-Checked([string]$Exe, [string[]]$Parameters) {
    & $Exe @Parameters
    if ($LASTEXITCODE) { throw "$Exe exited with code $LASTEXITCODE" }
}
if ($Version -notmatch '^\d+\.\d+\.\d+([.-][A-Za-z0-9.-]+)?$') { throw 'Use a numeric release version, optionally followed by a prerelease suffix' }
$root=(Resolve-Path "$PSScriptRoot/../..").Path
$build=(Resolve-Path $BuildDirectory).Path
$deployQt=(Resolve-Path (Join-Path $QtBin 'windeployqt.exe')).Path
$inno=(Get-Command $InnoCompiler -ErrorAction Stop).Source
if (!$AppOnly -or $CertificateThumbprint) { $sign=(Get-Command $SignTool -ErrorAction Stop).Source }
$out=(New-Item -ItemType Directory -Path $OutputDirectory -Force).FullName
$stage=(New-Item -ItemType Directory -Path (Join-Path ([IO.Path]::GetTempPath()) ("YogiEQ-"+[Guid]::NewGuid()))).FullName
try {
    Invoke-Checked 'cmake' @('--build',$build,'--config','Release')
    Invoke-Checked 'cmake' @('--install',$build,'--config','Release','--prefix',$stage)
    $bin=Join-Path $stage 'bin'
    $desktop=(Resolve-Path "$bin/YogiEQ.exe").Path
    $audioHost=(Resolve-Path "$bin/yogieq-host.exe").Path
    $helper=(Resolve-Path "$bin/eq-device-setup.exe").Path
    # vcpkg's application-local deployment puts dynamic zlib beside the build targets.
    foreach($dll in 'zlib1.dll','zlib.dll','z.dll') {
        foreach($folder in "$build/Release",$build) {
            $runtime=Join-Path $folder $dll
            if (Test-Path $runtime -PathType Leaf) { Copy-Item $runtime $bin -Force; break }
        }
    }
    # Scanning the QML source also deploys imports used through the embedded qrc.
    Invoke-Checked $deployQt @('--release','--compiler-runtime','--qmldir',"$root/apps/desktop/qml",'--dir',$bin,$desktop,$audioHost)
    if (!(Test-Path "$bin/platforms/qwindows.dll")) { throw 'Qt Windows platform plugin is missing from the deployment' }
    if (!(Get-ChildItem $bin -Filter 'Qt6Quick.dll' -File)) { throw 'Qt Quick runtime is missing from the deployment' }
    $innoArgs=@("/DStagePath=$stage","/DReleaseDir=$out","/DProductVersion=$Version")
    if ($AppOnly) {
        $innoArgs+='/DAppOnly=1'
    } else {
        $driver=(Resolve-Path $DriverPackage).Path
        $target=(New-Item -ItemType Directory -Path "$stage/driver").FullName
        foreach($name in 'LocalEqWave.inf','LocalEqWave.sys','LocalEqWave.cat') {
            Copy-Item (Resolve-Path (Join-Path $driver $name)).Path $target
        }
        # Verify both catalogue membership and the Windows kernel signing policy.
        foreach($name in 'LocalEqWave.sys','LocalEqWave.inf') {
            Invoke-Checked $sign @('verify','/kp','/c',"$target/LocalEqWave.cat",(Join-Path $target $name))
        }
    }
    if ($CertificateThumbprint) {
        foreach($exe in $desktop,$audioHost,$helper) {
            Invoke-Checked $sign @('sign','/sha1',$CertificateThumbprint,'/fd','SHA256','/tr',$TimestampServer,'/td','SHA256',$exe)
        }
    }
    $innoArgs+=(Join-Path $PSScriptRoot 'YogiEQ.iss')
    Invoke-Checked $inno $innoArgs
    $suffix=if ($AppOnly) { '-app-only' } else { '' }
    $installer=(Resolve-Path "$out/YogiEQ-$Version-windows-x64$suffix.exe").Path
    if ($CertificateThumbprint) {
        Invoke-Checked $sign @('sign','/sha1',$CertificateThumbprint,'/fd','SHA256','/tr',$TimestampServer,'/td','SHA256',$installer)
        Invoke-Checked $sign @('verify','/pa',$installer)
    }
    Get-FileHash -Algorithm SHA256 -Path $installer
} finally {
    Remove-Item -LiteralPath $stage -Recurse -Force
}
