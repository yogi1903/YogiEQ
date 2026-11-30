#!/bin/sh
set -eu
exec python3 - "$0" "$@" <<'PY'
import argparse
import os
import stat
import sys
import tempfile
from pathlib import Path

script = Path(sys.argv[1]).resolve()
parser = argparse.ArgumentParser(prog=script.name, description="Install or remove the YogiEQ input for your Linux user.")
parser.add_argument("module", nargs="?", type=Path, help="path to libasound_module_pcm_yogieq.so")
parser.add_argument("configs", nargs="?", type=Path, help="directory containing the two YogiEQ configuration files")
parser.add_argument("--uninstall", action="store_true", help="remove the user input registration")
args = parser.parse_args(sys.argv[2:])
if not args.uninstall and not args.module:
    parser.error("supply the built ALSA module, or use --uninstall")

home = Path.home()
config_home = Path(os.environ.get("XDG_CONFIG_HOME") or home / ".config")
data_home = Path(os.environ.get("XDG_DATA_HOME") or home / ".local/share")
module_path = data_home / "yogieq/alsa/libasound_module_pcm_yogieq.so"
sink_path = config_home / "pipewire/pipewire.conf.d/60-yogieq.conf"
asound = (home / ".asoundrc").resolve()  # Respect an existing dotfile symlink.
begin = b"# >>> YogiEQ Linux input >>>\n"
end = b"# <<< YogiEQ Linux input <<<\n"
sink_marker = b"# YogiEQ Linux desktop input\n"

def content(path):
    return path.read_bytes() if path.exists() else b""

def atomic_write(path, data, mode):
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as stream:
        temporary = Path(stream.name)
        try:
            stream.write(data)
            stream.flush()
            os.fchmod(stream.fileno(), mode)
            stream.close()
            os.replace(temporary, path)
        finally:
            temporary.unlink(missing_ok=True)

def registration(original, block):
    starts = original.count(begin)
    stops = original.count(end)
    if (starts, stops) == (0, 0):
        return block + original
    if (starts, stops) != (1, 1) or original.index(end) < original.index(begin):
        sys.exit("Incomplete or duplicate YogiEQ section in ~/.asoundrc. Repair its two markers before proceeding.")
    before, _, rest = original.partition(begin)
    _, _, after = rest.partition(end)
    return before + block + after

previous = content(asound)
old_sink = content(sink_path)
if sink_path.is_symlink() or (sink_path.exists() and not old_sink.startswith(sink_marker)):
    sys.exit(f"An independently managed PipeWire configuration occupies {sink_path}")

block = b""
if not args.uninstall:
    configs = (args.configs or script.parent).resolve()
    if not args.configs and not (configs / "60-yogieq.conf").is_file():
        configs = script.parent.parent / "share/yogieq/linux-input"
    alsa_config = (configs / "60-yogieq.conf").read_bytes()
    sink_config = (configs / "60-yogieq-pipewire.conf").read_bytes()
    if not sink_config.startswith(sink_marker):
        sys.exit("Unexpected PipeWire configuration file")
    module = args.module.read_bytes()
    if not module.startswith(b"\x7fELF"):
        sys.exit("Supply the built Linux ALSA shared library")
    path_text = str(module_path.resolve())
    if "\n" in path_text or "\r" in path_text:
        sys.exit("A newline in the module path cannot be represented in the ALSA configuration")
    escaped_path = path_text.replace("\\", "\\\\").replace('"', '\\"')
    block = begin + f'pcm_type.yogieq.lib "{escaped_path}"\n'.encode() + alsa_config.rstrip() + b"\n" + end

updated = registration(previous, block)
if updated != previous and asound.exists():
    with tempfile.NamedTemporaryFile(dir=asound.parent, prefix=".asoundrc.yogieq-backup-", delete=False) as backup:
        backup.write(previous)
    print(f"Backed up ALSA configuration to {backup.name}")
if not args.uninstall:
    if content(module_path) != module:
        atomic_write(module_path, module, 0o755)
    if old_sink != sink_config:
        atomic_write(sink_path, sink_config, 0o644)
if updated != previous:
    old_mode = stat.S_IMODE(asound.stat().st_mode) if asound.exists() else 0o600
    atomic_write(asound, updated, old_mode)
if args.uninstall:
    sink_path.unlink(missing_ok=True)
    module_path.unlink(missing_ok=True)
print("Restart your user PipeWire session or sign out and back in to refresh desktop audio devices.")
PY
