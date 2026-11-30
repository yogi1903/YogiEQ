# Windows distribution

Build the desktop app with CMake and install it into a staging folder. The native CMake build also installs bin/eq-device-setup.exe. Build the WaveRT package with build-driver.ps1 in a VS 2022 Developer PowerShell with the Windows Driver Kit installed. For normal retail installation, complete Microsoft hardware signing with the exact driver package, then place the signed INF, SYS and catalogue in the staging folder's driver directory. Place install-driver.ps1 and uninstall-driver.ps1 at the staging folder root.

An administrator runs install-driver.ps1 once. It creates or updates Root\LocalDesktopEQ and rolls back a newly created device if Windows rejects the package. Players select YogiEQ Virtual Output; the desktop app selects the physical DAC. uninstall-driver.ps1 removes the device instances belonging to this hardware ID. Windows manages the staged driver-store package separately.

## CI release installer

Use a Windows x64 runner with VS 2022 Desktop C++, CMake, Qt 6.5+ MSVC x64, zlib, Windows SDK/WDK and Inno Setup 6. Put signtool.exe and ISCC.exe on PATH (or pass -SignTool and -InnoCompiler). The following commands run from the repository root in Developer PowerShell. The CI environment supplies Qt6_DIR_ROOT (Qt kit directory) and VCPKG_ROOT with the x64-windows zlib package installed.

    cmake -S . -B build/windows -G "Visual Studio 17 2022" -A x64 "-DCMAKE_PREFIX_PATH=$env:Qt6_DIR_ROOT" "-DCMAKE_TOOLCHAIN_FILE=$env:VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" -DVCPKG_TARGET_TRIPLET=x64-windows
    cmake --build build/windows --config Release
    ctest --test-dir build/windows -C Release --output-on-failure
    ./packaging/windows/build-driver.ps1 -Configuration Release -Output build/driver-submission
    ./packaging/windows/package.ps1 -BuildDirectory build/windows -QtBin "$env:Qt6_DIR_ROOT/bin" -DriverPackage "$env:SIGNED_DRIVER_DIR" -CertificateThumbprint "$env:WINDOWS_SIGNING_THUMBPRINT" -OutputDirectory dist -Version 0.1.0

SIGNED_DRIVER_DIR contains Microsoft's returned signed package for this exact SYS and INF. WINDOWS_SIGNING_THUMBPRINT identifies a code-signing certificate in the runner's certificate store. The packaging step verifies the signed catalogue covers the supplied SYS and INF, runs windeployqt for both executables, signs the project executables, builds the elevated x64 installer, signs it, and prints its SHA-256. Supply a statically linked zlib (for example vcpkg x64-windows-static-md) or ensure zlib1.dll is present beside the built host and desktop executable for application-local deployment. A clean VM must pass install, upgrade, audio routing and uninstall before release.

For development builds with an already installed driver, replace -DriverPackage with -AppOnly to generate an explicitly labelled app-only installer. Omitting -CertificateThumbprint leaves the application and installer unsigned. The app-only installer leaves an existing device installation in place.

For a first desktop test, install the app, select your speakers or DAC in Output, and open the Tone Generator from the bottom bar. Start at low volume, enable a sine tone, and toggle or adjust an EQ band to hear the change. The virtual driver is required to process audio from another app. Its test package has separate installation instructions. [Lab driver guide](LAB-DRIVER.md)

## Alpha test-driver CI

**Build Windows x64 lab driver** runs on driver and packaging changes and can be dispatched on a branch without inputs. It uploads **yogieq-windows-x64-lab-driver**. The desktop app is a separate artifact from the same revision. The lab job downloads the official SDK and WDK NuGet packages pinned to 10.0.26100.6584 and uses the Visual Studio x64 compiler, KMDF 1.31 libraries, StampInf, Inf2Cat and SignTool. Each run signs the SYS and catalogue with a short-lived disposable test certificate. The package includes the public certificate, hashes, setup helper and tester instructions. Keep these artifacts on the alpha test channel.

## Microsoft driver signing for standard Windows installs

The same workflow uploads **yogieq-windows-x64-unsigned-signing-submission** with a separate CAB containing the driver, INF, symbols and catalogue. Use the CAB for Microsoft submission. The lab ZIP is for test-signing environments.

An organization enrolled in the Microsoft Hardware Developer Program signs the CAB with its registered code-signing certificate, submits it in Partner Center, and downloads Microsoft's returned package. Use the returned INF, SYS and catalogue together in `SIGNED_DRIVER_DIR` for `package.ps1`. Verify the packaged driver on x64 Windows with normal kernel-signing policy before distributing it. [Microsoft submission instructions](https://learn.microsoft.com/en-us/windows-hardware/drivers/dashboard/code-signing-attestation)

To repeat the job from an x64 VS 2022 Developer PowerShell with PowerShell 7 and NuGet on PATH, use an empty destination directory.

    nuget install packaging/windows/packages.config -OutputDirectory build/wdk-packages -Source https://api.nuget.org/v3/index.json -NonInteractive
    ./packaging/windows/build-lab-driver.ps1 -Packages build/wdk-packages -Output build/windows-lab

Use LAB-DRIVER.md for test-OS installation, playback checks and cleanup. For hardware qualification, digitally capture the physical DAC route and compare a known sequence spanning signed extremes, silence, single-LSB changes and random words at 16, packed 24, 24-in-32 and 32 bits. Compare aligned valid words and report missing/duplicated frames across 44.1↔48 kHz transitions. Exercise playback longer than the period of expected device-clock drift, DAC removal/reconnection, sleep/resume, shared mode and protected-stream rejection. Record OS build, DAC firmware, driver hash, negotiated formats, clocks, underflows, overflows and certificate status alongside each result.
