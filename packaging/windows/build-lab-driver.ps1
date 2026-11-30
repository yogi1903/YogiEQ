[CmdletBinding()]
param([Parameter(Mandatory)][string]$Packages,
      [Parameter(Mandatory)][string]$Output,
      [string]$SigningSubmissionDirectory)
$ErrorActionPreference='Stop'
function Run([string]$Command,[string[]]$ArgumentList) {
    & $Command @ArgumentList
    if ($LASTEXITCODE) { throw "$Command failed with exit code $LASTEXITCODE" }
}
function Write-SigningSubmission([string]$Destination,[string]$Driver,[string]$Pdb,[string]$Work) {
    $destinationPath=(New-Item -ItemType Directory -Path $Destination -Force).FullName
    $cabinet=Join-Path $destinationPath 'YogiEQ-windows-x64-unsigned-driver.cab'
    if (Test-Path -LiteralPath $cabinet) { throw 'Specify a new location for the signing submission' }
    $files=@("$Driver/LocalEqWave.inf","$Driver/LocalEqWave.sys","$Driver/LocalEqWave.cat",$Pdb)
    $ddf=Join-Path $Work 'submission.ddf'
    @(
        '.OPTION EXPLICIT'
        '.Set Cabinet=ON'
        '.Set Compress=ON'
        '.Set CompressionType=MSZIP'
        '.Set CabinetNameTemplate=YogiEQ-windows-x64-unsigned-driver.cab'
        ".Set DiskDirectory1=`"$destinationPath`""
        '.Set DestinationDir=LocalEqWave'
    ) + ($files | ForEach-Object { '"' + $_ + '"' }) | Set-Content -LiteralPath $ddf -Encoding ASCII
    Push-Location -LiteralPath $Work
    try { Run 'makecab.exe' @('/F',$ddf) }
    finally { Pop-Location }

    $verify=(New-Item -ItemType Directory -Path "$Work/verify-cab").FullName
    Run 'tar.exe' @('-xf',$cabinet,'-C',$verify)
    $extracted=@(Get-ChildItem -LiteralPath $verify -File -Recurse)
    if ($extracted.Count -ne $files.Count) { throw 'Wrong number of files in the submission cabinet' }
    foreach($file in $files) {
        $copy=Join-Path "$verify/LocalEqWave" (Split-Path -Leaf $file)
        if ((Get-FileHash -LiteralPath $file).Hash -ne (Get-FileHash -LiteralPath $copy).Hash) {
            throw "Submission cabinet did not preserve $file"
        }
    }
    Write-Output "Verified unsigned Microsoft signing submission at $cabinet"
}
$kitVersion='10.0.26100.0'
$packageVersion='10.0.26100.6584'
$wdk=(Resolve-Path "$Packages/Microsoft.Windows.WDK.x64.$packageVersion/c").Path
$sdk=(Resolve-Path "$Packages/Microsoft.Windows.SDK.CPP.$packageVersion/c").Path
$source=(Resolve-Path "$PSScriptRoot/../../drivers/windows-wavert").Path
if ((Test-Path $Output) -and (Get-ChildItem $Output -Force)) { throw 'Specify an empty lab output directory' }
$out=(New-Item -ItemType Directory -Path $Output -Force).FullName
$driver=(New-Item -ItemType Directory -Path "$out/driver").FullName
$bin=(New-Item -ItemType Directory -Path "$out/bin").FullName
$work=(New-Item -ItemType Directory -Path (Join-Path ([IO.Path]::GetTempPath()) ("YogiEQ-lab-"+[Guid]::NewGuid()))).FullName
$cert=$null
try {
    $flags=@('/nologo','/c','/std:c++17','/kernel','/O2','/Oi','/GS','/GR-','/Zl','/Zc:alignedNew-','/D_AMD64_','/D_WIN32_WINNT=0x0A00',
             '/DNTDDI_VERSION=0x0A00000C','/DKMDF_VERSION_MAJOR=1','/DKMDF_VERSION_MINOR=31','/DPC_IMPLEMENTATION',
             '/D_USE_WAVERT_','/D_USE_IPortClsRuntimePower','/D_NEW_DELETE_OPERATORS_','/DUNICODE','/D_UNICODE','/DDEBUG_LEVEL=DEBUGLVL_TERSE',
             "/I$wdk/Include/$kitVersion/km","/I$sdk/Include/$kitVersion/shared","/I$wdk/Include/$kitVersion/km/crt",
             "/I$sdk/Include/$kitVersion/um","/I$wdk/Include/wdf/kmdf/1.31","/I$source","/I$source/sysvad")
    if ($SigningSubmissionDirectory) { $flags+='/Z7' }
    $objects=@()
    $sources=@(Get-ChildItem "$source/sysvad" -Filter '*.cpp' -File) + @(Get-Item "$source/feed.cpp")
    foreach($file in $sources) {
        $obj=Join-Path $work ($file.BaseName+'.obj')
        Run 'cl.exe' ($flags+@("/Fo$obj",$file.FullName))
        $objects+=$obj
    }
    $kernel="$wdk/Lib/$kitVersion/km/x64"
    $kmdf="$wdk/Lib/wdf/kmdf/x64/1.31"
    $libs=@("$kernel/portcls.lib","$kernel/stdunk.lib","$kernel/libcntpr.lib","$kernel/ntoskrnl.lib","$kernel/hal.lib",
            "$kernel/bufferoverflowfastfailk.lib","$kmdf/wdfdriverentry.lib","$kmdf/wdfldr.lib")
    $linkArgs=@('/NOLOGO','/DRIVER','/SUBSYSTEM:NATIVE,10.00','/MACHINE:X64','/DYNAMICBASE','/NXCOMPAT','/INTEGRITYCHECK',
                '/ENTRY:FxDriverEntry','/NODEFAULTLIB','/OPT:REF','/OPT:ICF',"/OUT:$driver/LocalEqWave.sys")
    $pdb=Join-Path $work 'LocalEqWave.pdb'
    if ($SigningSubmissionDirectory) { $linkArgs+=@('/DEBUG:FULL','/INCREMENTAL:NO',"/PDB:$pdb",'/PDBALTPATH:%_PDB%') }
    Run 'link.exe' ($linkArgs+$objects+$libs)
    Run 'cl.exe' @('/nologo','/std:c++20','/O2','/MT','/EHsc','/DUNICODE','/D_UNICODE',"/Fo$work/device-setup.obj",
                   "/Fe$bin/eq-device-setup.exe","$PSScriptRoot/device-setup.cpp",'/link','setupapi.lib','newdev.lib','uuid.lib','cfgmgr32.lib')
    $inf="$driver/LocalEqWave.inf"
    Copy-Item "$source/LocalEqWave.inx" $inf
    Run "$wdk/bin/$kitVersion/x64/stampinf.exe" @('-f',$inf,'-k','1.31','-a','amd64','-d','*','-v','1.0.0.0')
    $inf2cat="$wdk/bin/$kitVersion/x86/Inf2Cat.exe"
    $catalogueArgs=@("/driver:$driver",'/os:10_X64','/uselocaltime')
    if ($SigningSubmissionDirectory) {
        Run $inf2cat $catalogueArgs
        Write-SigningSubmission $SigningSubmissionDirectory $driver $pdb $work
        Remove-Item -LiteralPath "$driver/LocalEqWave.cat"
    }
    $cert=New-SelfSignedCertificate -Type CodeSigningCert -Subject 'CN=YogiEQ disposable Windows lab driver' -KeyExportPolicy NonExportable -HashAlgorithm SHA256 -NotAfter (Get-Date).AddMonths(3) -CertStoreLocation 'Cert:/CurrentUser/My'
    $sign="$sdk/bin/$kitVersion/x64/signtool.exe"
    foreach($exe in "$driver/LocalEqWave.sys","$bin/eq-device-setup.exe") {
        Run $sign @('sign','/fd','SHA256','/s','My','/sha1',$cert.Thumbprint,$exe)
    }
    Run $inf2cat $catalogueArgs
    Run $sign @('sign','/fd','SHA256','/s','My','/sha1',$cert.Thumbprint,"$driver/LocalEqWave.cat")
    Export-Certificate -Cert $cert -FilePath "$out/YogiEQ-lab.cer" | Out-Null
    Copy-Item "$PSScriptRoot/install-driver.ps1","$PSScriptRoot/uninstall-driver.ps1","$source/MS-PL.txt" $out
    $scripts=@("$out/install-driver.ps1","$out/uninstall-driver.ps1")
    foreach($script in $scripts) {
        Set-AuthenticodeSignature -LiteralPath $script -Certificate $cert -HashAlgorithm SHA256 | Out-Null
    }
    foreach($signed in (@("$driver/LocalEqWave.cat","$driver/LocalEqWave.sys","$bin/eq-device-setup.exe") + $scripts)) {
        $signature=Get-AuthenticodeSignature $signed
        if ($signature.SignerCertificate.Thumbprint -ne $cert.Thumbprint -or $signature.Status -eq 'HashMismatch') {
            throw "Missing or invalid signature on $signed ($($signature.Status))"
        }
    }
    Copy-Item "$PSScriptRoot/LAB-DRIVER.md" "$out/README.md"
    $manifest=Join-Path $out 'SHA256SUMS.txt'
    $payload=@(Get-ChildItem -LiteralPath $out -Recurse -File |
        Where-Object { $_.FullName -ine $manifest } | Sort-Object FullName)
    $checksums=@(foreach ($file in $payload) {
        $digest=(Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
        $relative=[IO.Path]::GetRelativePath($out,$file.FullName).Replace('\','/')
        "$digest  $relative"
    })
    [IO.File]::WriteAllLines($manifest,[string[]]$checksums,[Text.UTF8Encoding]::new($false))
} finally {
    if ($cert) { Remove-Item "Cert:/CurrentUser/My/$($cert.Thumbprint)" -DeleteKey }
    Remove-Item -LiteralPath $work -Recurse -Force
}
