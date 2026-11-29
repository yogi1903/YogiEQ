#!/bin/bash
set -euo pipefail
if [[ $# -lt 1 || $# -gt 2 ]]; then
    echo "Usage: package.sh BUILD_DIRECTORY [OUTPUT.pkg]" >&2
    exit 2
fi
here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../.." && pwd)
build=$(cd "$1" && pwd)
result=${2:-"$build/YogiEQ.pkg"}
deployment=${MACDEPLOYQT:-macdeployqt}
command -v "$deployment" >/dev/null || { echo "Set MACDEPLOYQT to your Qt installation's macdeployqt" >&2; exit 1; }
app=$(find "$build" -type d -name YogiEQ.app -print -quit)
driver=$(find "$build" -type d -name YogiEQ.driver -print -quit)
broker=$(find "$build" -type f -name yogieq-broker -print -quit)
[[ -f "$app/Contents/MacOS/yogieq-host" && -f "$app/Contents/MacOS/YogiEQ" &&
    -f "$driver/Contents/MacOS/YogiEQ" && -x "$broker" ]] || {
    echo "Build the YogiEQ, yogieq-hal and yogieq-broker targets first." >&2
    exit 1
}
temp=$(mktemp -d)
trap 'rm -rf "$temp"' EXIT
payload="$temp/payload"
appout="$payload/Applications/YogiEQ.app"
drvout="$payload/Library/Audio/Plug-Ins/HAL/YogiEQ.driver"
helper="$payload/Library/PrivilegedHelperTools/app.yogieq.transport"
daemon="$payload/Library/LaunchDaemons/app.yogieq.transport.plist"
mkdir -p "$(dirname "$appout")" "$(dirname "$drvout")" "$(dirname "$helper")" "$(dirname "$daemon")"
ditto "$app" "$appout"
ditto "$driver" "$drvout"
install -m 755 "$broker" "$helper"
install -m 644 "$here/app.yogieq.transport.plist" "$daemon"
mkdir -p "$appout/Contents/Resources/licenses"
ditto "$repo/resources/licenses" "$appout/Contents/Resources/licenses"
install -m 644 "$repo/LICENSE" "$appout/Contents/Resources/licenses/YogiEQ-LICENSE"
app_id=${MACOS_SIGN_IDENTITY:-}
pkg_id=${MACOS_INSTALLER_IDENTITY:-}
notary=${MACOS_NOTARY_PROFILE:-}
if [[ -n "$notary" && ( -z "$app_id" || -z "$pkg_id" ) ]]; then
    echo "Notarization needs both Developer ID Application and Developer ID Installer identities." >&2
    exit 1
fi
deploy=("$appout" "-qmldir=$repo/apps/desktop/qml" "-executable=$appout/Contents/MacOS/yogieq-host")
if [[ -n "$app_id" ]]; then deploy+=("-sign-for-notarization=$app_id"); fi
"$deployment" "${deploy[@]}"
sign() {
    if [[ -n "$app_id" ]]; then
        codesign --force --options runtime --timestamp --sign "$app_id" "$1"
    else
        codesign --force --sign - "$1"
    fi
}
sign "$appout/Contents/MacOS/yogieq-host"
sign "$appout"
sign "$drvout"
sign "$helper"
codesign --verify --deep --strict "$appout"
codesign --verify --strict "$drvout"
codesign --verify --strict "$helper"
chmod -R go-w "$appout" "$drvout"
# No relocation: the broker authenticates the installed host at its canonical system path.
pkgbuild --analyze --root "$payload" "$temp/components.plist"
/usr/bin/python3 - "$temp/components.plist" <<'PY'
import plistlib
import sys
path = sys.argv[1]
with open(path, 'rb') as f:
    components = plistlib.load(f)
def system_bundles(items):
    for entry in items:
        entry["BundleIsRelocatable"] = False
        system_bundles(entry.get("ChildBundles", []))
system_bundles(components)
with open(path, 'wb') as f:
    plistlib.dump(components, f)
PY
pkgbuild --identifier app.yogieq.package --version "${YOGIEQ_VERSION:-0.1.0}" --root "$payload" \
    --component-plist "$temp/components.plist" --install-location / --ownership recommended \
    --scripts "$here/scripts" "$temp/component.pkg"
args=(--package "$temp/component.pkg")
if [[ -n "$pkg_id" ]]; then args+=(--sign "$pkg_id"); fi
mkdir -p "$(dirname "$result")"
productbuild "${args[@]}" "$result"
if [[ -n "$notary" ]]; then
    xcrun notarytool submit "$result" --keychain-profile "$notary" --wait
    xcrun stapler staple "$result"
    xcrun stapler validate "$result"
    spctl --assess --type install --verbose "$result"
fi
echo "$result"

