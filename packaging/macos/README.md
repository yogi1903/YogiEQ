# macOS build and hardware qualification

On a Mac with Xcode command-line tools, CMake 3.23+, Qt 6.5+ and the Qt QuickControls2 module, build the app, HAL bundle and XPC broker together.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$(qtpaths --query QT_INSTALL_PREFIX)"
cmake --build build --config Release --target YogiEQ
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
packaging/macos/package.sh build
```

Set `MACDEPLOYQT` to the absolute path to the matching Qt deployment tool if it is outside PATH. For a universal package, configure with `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"` and use universal Qt libraries. Set `MACOS_SIGN_IDENTITY` to the Developer ID Application identity, `MACOS_INSTALLER_IDENTITY` to the Developer ID Installer identity and `MACOS_NOTARY_PROFILE` to an existing notarytool keychain profile for distribution. The packager also supports local development using ad-hoc code signatures.

Install the generated package with Installer.app. Installation reloads the system audio service and briefly interrupts playback. The package places the desktop application in /Applications, its output driver in /Library/Audio/Plug-Ins/HAL, and a launch-on-demand system broker in /Library/PrivilegedHelperTools. The broker accepts the installed host executable for the current console user and allocates a private shared memory object for that session. Launch the installed application to test audio routing.

## Device qualification

1. In Audio MIDI Setup, confirm YogiEQ appears as a stereo output. Select the virtual output in a player, select a separate physical DAC in YogiEQ and play a 48 kHz PCM file. The default output route should open exclusively, report the negotiated rate, and release its hog after the configured idle delay.
2. In a hog-capable player, select a non-mixable integer stream and enable bypass. Play known 16-bit and 24-bit PRBS vectors at 44.1, 48, 96 and 192 kHz. Capture the DAC's digital output using independently clocked test hardware locked to the digital stream. Align on the first PRBS word and compare both channels after removing only declared padding bits. Record the device model, format, rate, duration, and mismatch count.
3. Change source rate during playback, change the output to shared mode, and unplug the selected DAC. Check that the hardware follows supported rates on exclusive routes, shared streams are labelled appropriately and disconnect/reconnect recovers. A route that changes the stream in the HAL cannot certify raw bypass. Test with a second process already holding the DAC.
4. Enable a tone with the player stopped, confirm the DAC opens, then stop the tone and check idle release. Compare epoch changes and sequence continuity through a long loopback run at high and low sample rates. Repeat after logging out and back in.
5. Check `codesign --verify --deep --strict /Applications/YogiEQ.app`, `launchctl print system/app.yogieq.transport` and the package's Gatekeeper assessment. Test installation both on Apple silicon and on Intel before publishing a universal artifact.

