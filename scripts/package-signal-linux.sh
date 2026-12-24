#!/usr/bin/env bash
# Native Debian package or cross-package a prebuilt executable with ARCH and BIN.
set -euo pipefail
cd "$(dirname "$0")/.."
arch="${ARCH:-$(dpkg --print-architecture)}"
if [ -z "${BIN:-}" ]; then
  make -j2 bin/cgterm-signal
  BIN=bin/cgterm-signal
fi
version="$(sed -n 's/^#define CGTERM_VERSION "\(.*\)"/\1/p' src/version.h)"
beta="$(sed -n 's/^#define CGTERM_BETA "\(.*\)"/\1/p' src/version.h)"
mkdir -p build dist
stage="$(mktemp -d "$PWD/build/deb.XXXXXX")"
trap 'rm -rf "$stage"' EXIT
pkg="$stage/pkg"
app="$pkg/usr/lib/cgterm-signal"
mkdir -p "$stage/debian" "$pkg/DEBIAN" "$pkg/usr/bin" "$app/bin" "$app/assets/fonts"
install -m 755 "$BIN" "$app/bin/cgterm-signal"
ln -s ../lib/cgterm-signal/bin/cgterm-signal "$pkg/usr/bin/cgterm-signal"
install -m 644 assets/*.{bmp,kbd,ans,wav,xm,txt} "$app/assets/"
install -m 644 assets/fonts/*.{bmp,txt} "$app/assets/fonts/"
install -Dm644 assets/signal.svg "$pkg/usr/share/icons/hicolor/scalable/apps/cgterm-signal.svg"
desktop-file-validate scripts/cgterm-signal.desktop
install -Dm644 scripts/cgterm-signal.desktop "$pkg/usr/share/applications/cgterm-signal.desktop"
docs="$pkg/usr/share/doc/cgterm-signal"
mkdir -p "$docs"
install -m 644 LICENSE "$docs/copyright"
install -m 644 THIRD-PARTY-NOTICES.txt assets/KEYBOARD-PROFILES.md "$docs/"
install -m 644 assets/fonts/C64_TrueType_v1.2.1-STYLE/license.txt "$docs/C64-Pro-font-license.txt"
printf 'Source: cgterm-signal\n\nPackage: cgterm-signal\nArchitecture: any\n' > "$stage/debian/control"
deps="$(cd "$stage" && DEB_HOST_ARCH="$arch" dpkg-shlibdeps -O "$app/bin/cgterm-signal" | sed -n 's/^shlibs:Depends=//p')"
test -n "$deps"
cat > "$pkg/DEBIAN/control" <<CONTROL
Package: cgterm-signal
Version: $version${beta:+~beta.$beta}
Architecture: $arch
Section: net
Priority: optional
Maintainer: CGTerm local preview <preview@localhost>
Depends: $deps, ca-certificates
Recommends: gnome-keyring | org.freedesktop.secrets, xclip | xsel | wl-clipboard
Description: CGTerm Signal desktop BBS terminal
 Keyboard-driven PETSCII and ANSI terminal with file transfers and a
 searchable directory. This preview uses a separate per-user profile.
CONTROL
dpkg-deb --root-owner-group --build "$pkg" "dist/CGTerm-Signal-$arch.deb"
