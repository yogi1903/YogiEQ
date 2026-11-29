# YogiEQ Linux alpha

The Debian package targets Ubuntu 24.04 x86-64. It installs the desktop app, its audio host, the ALSA virtual PCM, and a PipeWire sink configuration. Local presets and measurements belong to the logged-in user.

## Install and try the alpha

1. Download the Ubuntu x86-64 `.deb` from the draft release, open a terminal in that directory and run `sudo apt install ./YogiEQ-0.1.0-alpha.1-ubuntu-24.04-amd64.deb`. APT installs the matching Qt runtime and QML modules from Ubuntu.
2. Launch **YogiEQ** from the applications menu. Pick the physical DAC in Output Settings. Exclusive mode opens its ALSA hardware PCM directly. Close other apps holding the same DAC if it reports busy.
3. To test a direct ALSA path, run `aplay -L` and look for `yogieq`. Play a known stereo WAV using `aplay -D yogieq recording.wav`. YogiEQ should report the input rate. Enable a band and toggle bypass to compare. Keep listening volume low for initial checks.
4. For a desktop player, start a new login session so PipeWire reads the installed configuration. Select the YogiEQ virtual output for the player in the desktop sound settings. In YogiEQ, select the physical DAC. With shared output, make the physical DAC the desktop default and route individual players to YogiEQ. This prevents a feedback loop from selecting YogiEQ as both the source and destination.
5. Confirm mute, release the active player, change from a 44.1 kHz to a 48 kHz file, and check that a replugged DAC can be selected again. Digital capture hardware is required to measure bit-for-bit transparency at a physical output. PipeWire desktop streams follow the server's mixer and graph rate.

If the app reports the device busy while using PipeWire, stop playback on the physical output and allow the desktop sound server to suspend it. For shared output, select a specific hardware card to open its ALSA mixing PCM. For the system default, the host uses `pactl` and the ALSA Pulse plugin to identify and pin the physical PulseAudio or PipeWire sink. If the default points back to YogiEQ, select a physical card first. The direct `yogieq` PCM and audio host run under the same login. Restart affected players after installation so they refresh their enumerated outputs.

The **System default mixer** entry always uses shared playback. Choose a physical ALSA device for exclusive playback or bit-perfect bypass testing.

To remove YogiEQ, run `sudo apt remove yogieq` and start a new login session to refresh PipeWire's device list.

## Build the package

On Ubuntu 24.04:

```sh
sudo apt update
sudo apt install build-essential cmake ninja-build dpkg-dev libxcb1-dev zlib1g-dev libasound2-dev \
  qt6-base-dev qt6-declarative-dev qt6-qpa-plugins qml6-module-qtqml \
  qml6-module-qtqml-models qml6-module-qtqml-workerscript qml6-module-qtquick \
  qml6-module-qtquick-controls qml6-module-qtquick-layouts qml6-module-qtquick-dialogs \
  qml6-module-qtquick-templates qml6-module-qtquick-window qml6-module-qt-labs-folderlistmodel
cmake --preset desktop -DCMAKE_INSTALL_PREFIX=/usr
cmake --build --preset desktop
ctest --preset desktop
packaging/linux/package.sh build/desktop dist '0.1.0~alpha.1'
```

The packager reads the linked libraries against the build host's package database, stages files without root, and emits the artifact and its SHA-256. Build on the distribution named in the release to get compatible library dependencies. The host supplies dynamically linked Qt and zlib. Application and measurement licenses ship under `/usr/share/doc/yogieq/`.
