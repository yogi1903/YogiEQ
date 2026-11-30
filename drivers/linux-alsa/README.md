# Linux audio input

Start YogiEQ, choose a physical DAC in Output Settings, then select one of these playback devices in your player.

| Player output | Audio path |
| --- | --- |
| ALSA PCM `yogieq` | A single player supplies stereo PCM directly to YogiEQ. Use the player's native ALSA output and its source-rate option for bit-perfect bypass. |
| Desktop device **YogiEQ** | PipeWire mixes desktop streams, then writes to ALSA PCM `yogieq_desktop`. PipeWire chooses the graph rate. The host reports this input as shared. |

The desktop route works with native PipeWire players and PulseAudio clients connected through `pipewire-pulse`. Stop desktop playback before opening the direct PCM. The session manager can suspend the idle sink after one second. In shared output mode, select the physical DAC or its desktop sink to keep the output clear of the YogiEQ input.

## Install for one user

The Debian package registers the audio input system-wide. For a local build, run the helper from the source checkout with the path to the built ALSA module.

```sh
drivers/linux-alsa/install-input.sh build/desktop/drivers/linux-alsa/libasound_module_pcm_yogieq.so
```

The helper installs the module under `$XDG_DATA_HOME/yogieq/alsa`, registers the two PCM names in a marked section in `~/.asoundrc`, and places the desktop sink drop-in in `$XDG_CONFIG_HOME/pipewire/pipewire.conf.d`. It backs up existing ALSA configuration before changing it. The defaults for the XDG directories are `~/.local/share` and `~/.config`.

Sign out and back in, or restart the user PipeWire service when convenient. Inspect registration with `aplay -L` and `wpctl status`. To send a stereo PCM WAV directly, run `aplay -D yogieq song.wav` while YogiEQ is running. A per-user registration can be removed with `drivers/linux-alsa/install-input.sh --uninstall`.

## Verify the desktop sink

On a machine with PipeWire and its ALSA SPA module installed, run the isolated publication check. It starts a private daemon with its own runtime directory and verifies the sink's class and PCM path.

```sh
drivers/linux-alsa/check-pipewire.sh build/desktop/drivers/linux-alsa/libasound_module_pcm_yogieq.so
```
