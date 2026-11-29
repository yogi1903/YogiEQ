#!/usr/bin/env bash
set -euo pipefail
umask 022

if (( $# < 1 || $# > 3 )); then
    echo "Usage: package.sh CMAKE_BUILD_DIRECTORY [OUTPUT_DIRECTORY] [DEBIAN_VERSION]" >&2
    exit 2
fi
build=$(realpath "$1")
out=$(realpath -m "${2:-dist}")
version=${3:-0.1.0}
dpkg --validate-version "$version"
arch=$(dpkg-architecture -qDEB_HOST_ARCH)
multiarch=$(dpkg-architecture -qDEB_HOST_MULTIARCH)
here=$(cd "$(dirname "$0")" && pwd)
temp=$(mktemp -d)
trap 'rm -rf "$temp"' EXIT
stage="$temp/stage"
mkdir -p "$stage/DEBIAN" "$temp/debian" "$out"
DESTDIR="$stage" cmake --install "$build" --prefix /usr --strip

# CMake's default /usr/local configuration can leave the module in /usr/lib.
# libasound on Debian and Ubuntu looks in its multiarch plugin directory.
plugin_dir="$stage/usr/lib/$multiarch/alsa-lib"
plugin=libasound_module_pcm_yogieq.so
if [[ -f "$stage/usr/lib/alsa-lib/$plugin" && ! -f "$plugin_dir/$plugin" ]]; then
    mkdir -p "$plugin_dir"
    mv "$stage/usr/lib/alsa-lib/$plugin" "$plugin_dir/"
    rmdir "$stage/usr/lib/alsa-lib"
fi
for required in "bin/YogiEQ" "bin/yogieq-host" "lib/$multiarch/alsa-lib/$plugin" \
                "share/alsa/alsa.conf.d/60-yogieq.conf" "share/pipewire/pipewire.conf.d/60-yogieq.conf"; do
    if [[ ! -s "$stage/usr/$required" ]]; then
        echo "The staged installation is missing /usr/$required" >&2
        exit 1
    fi
done
mkdir -p "$stage/etc/alsa/conf.d"
ln -sfn /usr/share/alsa/alsa.conf.d/60-yogieq.conf "$stage/etc/alsa/conf.d/60-yogieq.conf"
install -Dm644 "$here/yogieq.desktop" "$stage/usr/share/applications/yogieq.desktop"
install -Dm644 "$here/README.md" "$stage/usr/share/doc/yogieq/README.md"
install -Dm644 "$here/../../LICENSE" "$stage/usr/share/doc/yogieq/copyright"
install -Dm644 "$here/../../THIRD-PARTY-NOTICES.md" "$stage/usr/share/doc/yogieq/THIRD-PARTY-NOTICES.md"
install -Dm644 "$here/../../resources/licenses/curve-credits.txt" "$stage/usr/share/doc/yogieq/curve-credits.txt"

# Resolve ABI versions against this distribution's dpkg database.
cat > "$temp/debian/control" <<'CONTROL'
Source: yogieq
Section: sound
Priority: optional
Maintainer: YogiEQ contributors <yogieq@users.noreply.github.com>

Package: yogieq
Architecture: any
Description: Local desktop parametric equalizer and virtual audio output
CONTROL
deps=$(cd "$temp" && dpkg-shlibdeps -O \
    -e"$stage/usr/bin/YogiEQ" -e"$stage/usr/bin/yogieq-host" -e"$plugin_dir/$plugin")
deps=${deps#shlibs:Depends=}
[[ -n "$deps" ]]
# QML imports and the window-system plugin are resolved at runtime.
qml="qt6-qpa-plugins, qml6-module-qtqml, qml6-module-qtqml-models, qml6-module-qtqml-workerscript, qml6-module-qtquick, qml6-module-qtquick-window, qml6-module-qtquick-controls, qml6-module-qtquick-layouts, qml6-module-qtquick-dialogs, qml6-module-qtquick-templates, qml6-module-qt-labs-folderlistmodel"
cat > "$stage/DEBIAN/control" <<CONTROL
Package: yogieq
Version: $version
Architecture: $arch
Section: sound
Priority: optional
Maintainer: YogiEQ contributors <yogieq@users.noreply.github.com>
Homepage: https://github.com/yogi1903/YogiEQ
Depends: $deps, $qml, ca-certificates
Recommends: pipewire, wireplumber, alsa-utils, pulseaudio-utils, libasound2-plugins, qt6-wayland
Installed-Size: $(du -sk "$stage/usr" | cut -f1)
Description: Local parametric equalizer and system audio output
 Stereo EQ, convolution, measurement fitting and a virtual playback endpoint.
CONTROL
pkg="$out/yogieq_${version}_${arch}.deb"
dpkg-deb --root-owner-group --build "$stage" "$pkg"
dpkg-deb --info "$pkg"
(cd "$out" && sha256sum "$(basename "$pkg")")
