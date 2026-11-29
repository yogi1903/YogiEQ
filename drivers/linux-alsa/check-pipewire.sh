#!/bin/sh
set -eu
exec python3 - "$0" "$@" <<'PY'
"""Exercise the installed endpoint against a private PipeWire daemon."""
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

if len(sys.argv) != 3:
    sys.exit("Usage: check-pipewire.sh /path/to/libasound_module_pcm_yogieq.so")
for binary in ("pipewire", "pw-dump"):
    if not shutil.which(binary):
        sys.exit(f"Install pipewire-bin to run this integration check ({binary} unavailable)")

source = Path(sys.argv[1]).resolve().parent
module = Path(sys.argv[2]).resolve()
with tempfile.TemporaryDirectory(prefix="yogieq-pipewire-") as folder:
    base = Path(folder)
    runtime = base / "run"
    runtime.mkdir(mode=0o700)
    env = os.environ.copy()
    for key in ("ALSA_CONFIG_PATH", "ALSA_CONFIG_DIR", "PIPEWIRE_CONFIG_DIR", "PIPEWIRE_CONFIG_NAME",
                "PIPEWIRE_CONFIG_PREFIX", "PIPEWIRE_REMOTE", "PIPEWIRE_RUNTIME_DIR"):
        env.pop(key, None)
    env.update(HOME=str(base), XDG_CONFIG_HOME=str(base/"config"), XDG_DATA_HOME=str(base/"data"),
               XDG_RUNTIME_DIR=str(runtime), PIPEWIRE_RUNTIME_DIR=str(runtime),
               DBUS_SESSION_BUS_ADDRESS="unix:path=" + str(runtime/"bus"))
    subprocess.run([str(source/"install-input.sh"), str(module)], env=env, check=True)
    with (base/"pipewire.log").open("w+") as log:
        server = subprocess.Popen(["pipewire"], cwd=base, env=env, stdout=log, stderr=log)
        try:
            deadline = time.monotonic() + 12
            while time.monotonic() < deadline and server.poll() is None:
                if (runtime/"pipewire-0").exists():
                    try:
                        result = subprocess.run(["pw-dump"], env=env, capture_output=True, timeout=2)
                        if result.returncode == 0:
                            for obj in json.loads(result.stdout):
                                props = (obj.get("info") or {}).get("props") or {}
                                if props.get("node.name") == "yogieq_input" and props.get("media.class") == "Audio/Sink":
                                    if props.get("api.alsa.path") != "yogieq_desktop":
                                        sys.exit("YogiEQ sink has an unexpected ALSA route")
                                    print("PipeWire published the YogiEQ stereo desktop sink")
                                    sys.exit(0)
                    except (subprocess.TimeoutExpired, ValueError):
                        pass
                time.sleep(0.15)
            log.seek(0)
            sys.exit("PipeWire did not publish the YogiEQ desktop sink\n" + log.read())
        finally:
            server.terminate()
            try:
                server.wait(timeout=3)
            except subprocess.TimeoutExpired:
                server.kill()
                server.wait()
PY
