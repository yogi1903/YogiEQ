# YogiEQ

A local stereo parametric equalizer for Windows and Linux. A player sends PCM to **YogiEQ Virtual Output**, and the YogiEQ desktop app routes the processed signal to a selected DAC. Presets, impulse responses, measurement pins and settings live on the computer. No account is required.

## Build and run

Install a C++20 compiler, CMake 3.23 or newer, Ninja, zlib development files, and a desktop Qt 6.4 or newer kit with Core, Gui, Widgets, Network, Concurrent, Quick, Quick Controls, Quick Dialogs and Qt Test. Set `CMAKE_PREFIX_PATH` to that Qt kit if CMake cannot find it. Windows requires the matching x64 MSVC environment. The driver build also requires the Windows Driver Kit. On Linux install the ALSA development headers and the distribution’s Qt Quick QML modules.

```sh
cmake --preset desktop
cmake --build --preset desktop
ctest --preset desktop
```

The app and its audio-host executable are built together. Launch `build/desktop/YogiEQ.exe` on Windows or `build/desktop/YogiEQ` on Linux.

1. Install the platform's virtual device following the [Windows distribution guide](packaging/windows/README.md) or [Linux distribution guide](packaging/linux/README.md).
2. Select YogiEQ as the player's audio output. Use WASAPI exclusive or the direct ALSA PCM in the player when testing sample transparency.
3. Select the physical output in the desktop toolbar. The hardware route defaults to exclusive. Output Settings includes shared-mode fallback and per-device settings.
4. Double-click the graph to add a band. Drag to edit frequency and gain, scroll over a node for Q, or enter numeric values in the band editor. The local preset menu saves or exports the current correction. The status strip shows the negotiated stream information.

On an X11 desktop the optional volume-key binding can control YogiEQ globally when the keys are available. On Wayland the desktop compositor manages global bindings and YogiEQ accepts focused media keys.

Settings lets you start YogiEQ at login, open it in the system tray when available, and choose whether it prompts to become the default playback device. Login startup and default-device changes are disabled initially.

For playback troubleshooting, open Output Settings and enable **Record audio for troubleshooting**. YogiEQ writes separate input and output WAVs in the local library’s `Taps` folder, with a five-minute or 256 MiB limit per session. Recording starts disabled at every launch.

A minimal build exercises the DSP and PCM transport without Qt or an installed driver.

```sh
cmake --preset core
cmake --build --preset core
ctest --preset core
```

## Signal flow

```mermaid
flowchart LR
    Player --> Virtual["WaveRT / ALSA virtual PCM"]
    Virtual --> Input["Frame ring, format and clock"]
    Input --> Switch{"Bypass?"}
    Switch -->|Yes| Raw["Copy or losslessly repack PCM words"]
    Switch -->|No| Decode["Decode to float64 / tone source"]
    Decode --> A["Active channel EQ, tilt, trim and IR"]
    Decode --> B["Reference channel EQ, tilt, trim and IR"]
    A --> AB["Delay-aligned A/B with loudness offset"]
    B --> AB
    AB --> SRC["FIR sample-rate conversion"]
    SRC --> Level["Volume, mute, balance and automatic headroom"]
    Level --> Encode["Encode negotiated DAC format"]
    Raw --> Output["WASAPI / ALSA output"]
    Encode --> Output
    Output --> DAC
```

Bypass ignores EQ, convolution, tilt, volume, automatic headroom, tone and resampling. Mute explicitly emits silence. Incompatible bypass formats pause the route. The bit-perfect indicator requires transparent packing plus evidence of exclusive input and output. Windows can preserve input words transferred from WaveRT while the endpoint alone cannot certify how its client obtained them. Digital loopback comparison is the release qualification for a given DAC and player.

| FIR profile | Prototype | Behavior |
| --- | ---: | --- |
| Low delay | 1,088 coefficients | Minimum phase. At 48 → 768 kHz, the measured 1 kHz group delay was 0.069 ms. |
| Reconstruction | 1,088 | Linear phase. The same conversion adds 0.708 ms filter delay. |
| HQ | 3,776 | Linear-phase reconstruction. |
| Performance | 2,097,152 | Partitioned long FIR. |
| Ultra | 7,340,032 | Partitioned long FIR. At 48 → 768 kHz, total algorithmic delay is about five seconds. |

Whole-device latency also includes the transport, device buffers, convolution and headroom lookahead. Ultra's worst callback in a synthetic Linux run exceeded a 128-frame deadline. Qualify the selected buffer and machine before using this tier live.

While the test tone runs, Performance and Ultra temporarily use the Low delay filter at the same output rate. This keeps the frequency sweep responsive. Stop the tone to resume using the selected filter.

## Local data and public sources

The measurement search waits 275 ms and queries enabled lightweight indexes. Selecting a result fetches its curve. The registry supports Squig.link measurers and GitHub repositories. An optional GitHub token stays in memory for the current session. The local library caches recently used curves and pins saved-preset measurements. Native JSON exports containing impulse responses have a sibling assets directory. Keep it alongside the JSON when moving presets. Equalizer APO / Peace export represents compatible parametric bands and preamp.

The local measurement dialog accepts REW, Squig.link and AutoEq text/CSV, with channel pairing, normalization, smoothing, rig selection and custom calibration. The bundled calibration data identifies the fixture, including pinna configuration. A missing fixture match is shown in the dialog. AutoEQ can preview or apply a bounded parametric fit or synthesize a linear-phase WAV. The default fit ceiling is 1 kHz.

The B&K 5128 Harman study approximation and the preference bounds have published provenance. The bounds use the middle half of listeners' preferred responses in a 56-listener study. Methods and source licenses accompany the data. [Curve credits](resources/licenses/curve-credits.txt)

## Repository and verification

| Directory | Responsibility |
| --- | --- |
| `apps/desktop` | Qt Quick editor, history, graph, local file actions and native volume keys |
| `apps/audio-host` | Separate audio process, route lifecycle, callback and telemetry |
| `libs/dsp`, `libs/control`, `libs/transport` | Float64 engine, prepared graphs, IR ingestion, raw PCM formats and device interface |
| `libs/measurements`, `libs/presets`, `libs/sources`, `resources` | On-demand catalogs, fitting, portable files and attributed curves |
| `drivers/windows-wavert`, `drivers/linux-alsa` | Windows PortCls/WaveRT miniport and Linux ALSA virtual PCM |
| `platform`, `packaging` | Native DAC output, installation and platform distribution scripts |
| `tests`, `.github/workflows` | DSP, format, transport, storage, network-fixture and desktop interaction checks |

The implementation milestones are the portable engine, virtual device and DAC transport, desktop editing, measurement/AutoEQ library, and platform packaging. Release qualification still requires a Microsoft-signed Windows driver and tests with a physical DAC on Windows and Linux. Platform guides describe the installation and verification procedures. See the [project license](LICENSE) and [third-party notices](THIRD-PARTY-NOTICES.md).

