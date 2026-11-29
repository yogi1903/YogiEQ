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
