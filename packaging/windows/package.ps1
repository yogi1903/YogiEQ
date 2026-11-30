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
    $licenses=(New-Item -ItemType Directory -Path "$stage/share/YogiEQ/licenses" -Force).FullName
    Copy-Item "$PSScriptRoot/licenses/*.txt" $licenses -Force
    $kit=(Get-Item $QtBin).Parent.FullName
    foreach($folder in 'LICENSES','sbom') {
        if (Test-Path -LiteralPath "$kit/$folder" -PathType Container) {
            Copy-Item -LiteralPath "$kit/$folder" -Destination "$licenses/Qt-$folder" -Recurse -Force
        }
    }
    $qtVersion=(& "$QtBin/qmake.exe" -query QT_VERSION).Trim()
    if ($LASTEXITCODE -or $qtVersion -notmatch '^(\d+\.\d+)\.\d+$') { throw 'Could not identify the deployed Qt source version' }
    $qtSeries=$Matches[1]
    $qtArchive="https://download.qt.io/archive/qt/$qtSeries/$qtVersion/single/qt-everywhere-src-$qtVersion.tar.xz"
    @"
YogiEQ uses unmodified, dynamically linked Qt $qtVersion libraries from the Qt open-source Windows SDK.
Qt is copyright The Qt Company Ltd. and other contributors. See the included GNU LGPL v3 and GPL v3 texts and the module-specific notices in the corresponding source distribution.

Corresponding source for this Qt version, including the build scripts and third-party notices:
$qtArchive
Qt configurations and source build instructions: https://doc.qt.io/qt-6/windows-building.html

The Qt DLLs, plugins and QML modules are installed under bin. To run a compatible modified version, close YogiEQ and yogieq-host, replace those files with matching Microsoft x64 ABI builds and restart. Keep the same plugin and QML directory layout. You may debug changes to these libraries.
"@ | Set-Content -LiteralPath "$licenses/Qt-source.txt" -Encoding utf8
    $triplet=(Get-Content "$build/CMakeCache.txt" | Select-String '^VCPKG_TARGET_TRIPLET:[^=]*=(.+)$' | Select-Object -First 1)
    $installed=(Get-Content "$build/CMakeCache.txt" | Select-String '^VCPKG_INSTALLED_DIR:[^=]*=(.+)$' | Select-Object -First 1)
    if ($triplet -and $installed) {
        $zlibNotice=Join-Path $installed.Matches[0].Groups[1].Value ($triplet.Matches[0].Groups[1].Value+'/share/zlib/copyright')
        if (Test-Path -LiteralPath $zlibNotice -PathType Leaf) { Copy-Item -LiteralPath $zlibNotice -Destination "$licenses/zlib.txt" -Force }
    }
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
