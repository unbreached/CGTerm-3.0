#!/usr/bin/env bash
#
# Build a self-contained CGTerm.app (no Homebrew required at runtime) and a
# distributable tarball. Bundles libSDL-1.2 (sdl12-compat), libopenmpt and its
# codec deps via dylibbundler, then copies in libSDL2 — which sdl12-compat
# dlopens at runtime and dylibbundler therefore cannot see.
set -euo pipefail

identity="${CGTERM_SIGN_IDENTITY:--}"
notary="${CGTERM_NOTARY_PROFILE:-}"
if [ -n "$notary" ] && [ "$identity" = - ]; then
  echo "Set CGTERM_SIGN_IDENTITY before requesting notarization." >&2
  exit 2
fi
sign_component() {
  if [ "$identity" = - ]; then
    codesign --force --sign - "$1"
  else
    codesign --force --options runtime --timestamp --sign "$identity" "$1"
  fi
}
notarize_package() {
  xcrun notarytool submit "$1" --keychain-profile "$notary" --wait
  xcrun stapler staple "$2"
  xcrun stapler validate "$2"
}

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DIST="$ROOT_DIR/dist"
NAME="CGTerm"
IDENTIFIER="com.cgterm.app"
BINARY=cgterm
ARCHIVE=CGTerm-3.0-macos.zip
if [ "${1:-}" = --signal ]; then
  NAME="CGTerm Signal"
  IDENTIFIER=com.cgterm.signal
  BINARY=cgterm-signal
  ARCHIVE=CGTerm-Signal-macos.zip
fi
APP="$DIST/$NAME.app"
MACOS="$APP/Contents/MacOS"
RES="$APP/Contents/Resources"
LIBS="$APP/Contents/libs"

# Version: single-sourced from src/version.h
VERSION="$(sed -n 's/^#define CGTERM_VERSION "\(.*\)"/\1/p' "$ROOT_DIR/src/version.h")"
[ -n "$VERSION" ] || { echo "[!] could not read the version from src/version.h"; exit 1; }
BETA="$(sed -n 's/^#define CGTERM_BETA "\(.*\)"/\1/p' "$ROOT_DIR/src/version.h")"
echo "[*] CGTerm $VERSION-beta.$BETA"

# Oldest macOS our own binaries should run on. The bundled Homebrew dylibs
# are built for the build machine's macOS and usually need something newer;
# the real minimum is worked out below and written into Info.plist.
export MACOSX_DEPLOYMENT_TARGET="${MACOSX_DEPLOYMENT_TARGET:-11.0}"

echo "[*] Building binaries (deployment target $MACOSX_DEPLOYMENT_TARGET)..."
make -C "$ROOT_DIR" OBJDIR=build/package-obj BIN_LOCAL_DIR=build/package-bin clean >/dev/null
make -C "$ROOT_DIR" -j4 OBJDIR=build/package-obj BIN_LOCAL_DIR=build/package-bin all >/dev/null

echo "[*] Creating bundle layout..."
rm -rf "$APP"
mkdir -p "$MACOS" "$RES" "$LIBS"

cp "$ROOT_DIR/build/package-bin/$BINARY" "$MACOS/CGTerm"
cp "$ROOT_DIR/build/package-bin/cgchat" "$MACOS/cgchat"
cp "$ROOT_DIR/build/package-bin/cgedit" "$MACOS/cgedit"

# assets -> Resources (paths.c maps .app/Contents/MacOS to ../Resources).
# Exclude demo font sources / archives; keep the .bmp grids the app loads.
rsync -a \
  --exclude='*.icns' --exclude='*.ico' --exclude='*.svg' --exclude='*.ttf' --exclude='*.otf' --exclude='*.zip' \
  --exclude='._*' --exclude='.DS_Store' \
  "$ROOT_DIR/assets/" "$RES/"

# Signal and classic share the original Mac application artwork.
cp "$ROOT_DIR/assets/AppIcon.icns" "$RES/AppIcon.icns"

cat > "$APP/Contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>CFBundleName</key><string>${NAME}</string>
  <key>CFBundleDisplayName</key><string>${NAME}</string>
  <key>CFBundleExecutable</key><string>CGTerm</string>
  <key>CFBundleIdentifier</key><string>${IDENTIFIER}</string>
  <key>CFBundleVersion</key><string>${VERSION}b${BETA}</string>
  <key>CFBundleShortVersionString</key><string>${VERSION}</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>CFBundleIconFile</key><string>AppIcon</string>
  <key>NSHighResolutionCapable</key><true/>
  <key>NSLocalNetworkUsageDescription</key><string>Find Ultimate devices and send selected files to your C64 on this local network.</string>
  <key>LSMinimumSystemVersion</key><string>11.0</string>
</dict>
</plist>
PLIST

# install_name_tool warns "changes ... will invalidate the code signature" for
# every dylib we re-id. That is expected here: we re-sign everything inside-out
# further down, so drop those benign lines so a real error still stands out.
# (Using 2> >(...) keeps each command's own exit status, so set -e still fires.)
quiet_sig() { grep -v 'will invalidate the code signature' >&2 || true; }

command -v dylibbundler >/dev/null 2>&1 || { echo "[!] dylibbundler not found: brew install dylibbundler"; exit 1; }
echo "[*] Bundling linked libraries with dylibbundler..."
dylibbundler -of -b \
  -x "$MACOS/CGTerm" -x "$MACOS/cgchat" -x "$MACOS/cgedit" \
  -d "$LIBS" -p "@executable_path/../libs/" >/dev/null 2> >(quiet_sig)

echo "[*] Adding libSDL2 (dlopen'd by sdl12-compat, missed by dylibbundler)..."
BREW_ROOT="$(brew --prefix)"
SDL2_SRC="$BREW_ROOT/lib/libSDL2-2.0.0.dylib"
cp "$SDL2_SRC" "$LIBS/libSDL2-2.0.0.dylib"
chmod u+w "$LIBS/libSDL2-2.0.0.dylib"
# sdl12-compat dlopens "@loader_path/libSDL2-2.0.0.dylib" (relative to the
# bundled libSDL-1.2.0.dylib in Contents/libs), so this id makes it resolve.
install_name_tool -id "@loader_path/libSDL2-2.0.0.dylib" "$LIBS/libSDL2-2.0.0.dylib" 2> >(quiet_sig)

# Since late 2025 Homebrew's "sdl2" is sdl2-compat: an SDL2 API on top of
# SDL3 that dlopens "@loader_path/libSDL3.dylib" at load time and shows a
# modal "could not load SDL3" dialog (the app never starts) when it is
# missing. Bundle SDL3 next to it whenever the copied libSDL2 refers to it.
if LC_ALL=C grep -aq "libSDL3.dylib" "$LIBS/libSDL2-2.0.0.dylib"; then
  SDL3_SRC="$BREW_ROOT/lib/libSDL3.0.dylib"
  if [ ! -f "$SDL3_SRC" ]; then
    echo "[!] libSDL2 is sdl2-compat but libSDL3 was not found (brew install sdl3)"
    exit 1
  fi
  echo "[*] Adding libSDL3 (dlopen'd by sdl2-compat)..."
  cp "$SDL3_SRC" "$LIBS/libSDL3.dylib"
  chmod u+w "$LIBS/libSDL3.dylib"
  install_name_tool -id "@loader_path/libSDL3.dylib" "$LIBS/libSDL3.dylib" 2> >(quiet_sig)
fi

# Info.plist used to claim macOS 11.0 while every binary in the bundle was
# stamped for the build machine's macOS (minos 26.0), so on anything older
# the app just failed to launch. Declare the real minimum: the highest
# "minos" of anything we ship. macOS then says "requires macOS N or later"
# instead of dying silently.
REAL_MIN="0"
for bin in "$MACOS"/* "$LIBS"/*.dylib; do
  m="$(otool -l "$bin" 2>/dev/null | awk '/LC_BUILD_VERSION/{f=1} f && /minos/{print $2; exit}')"
  [ -n "$m" ] || continue
  if [ "$(printf '%s\n%s\n' "$REAL_MIN" "$m" | sort -V | tail -1)" = "$m" ]; then REAL_MIN="$m"; fi
done
if [ "$REAL_MIN" != "0" ]; then
  /usr/libexec/PlistBuddy -c "Set :LSMinimumSystemVersion $REAL_MIN" "$APP/Contents/Info.plist"
  echo "[*] Minimum macOS for this bundle: $REAL_MIN (set by the bundled libraries)"
  case "$REAL_MIN" in
    11.*|12.*|13.*|14.*) ;;
    *) echo "[!] NOTE: this bundle will not run on macOS older than $REAL_MIN."
       echo "    To support older systems the bundled libraries must be built"
       echo "    with MACOSX_DEPLOYMENT_TARGET set, not taken from Homebrew bottles." ;;
  esac
fi

echo "[*] Collecting licence texts..."
LIC="$RES/licenses"
mkdir -p "$LIC"
cp "$ROOT_DIR/LICENSE" "$LIC/CGTerm-LICENSE.txt"
cp "$ROOT_DIR/THIRD-PARTY-NOTICES.txt" "$LIC/"
if [ "${SID_ENABLED:-0}" = 1 ]; then
  sid_license="${SID_LICENSE:-$(brew --prefix libsidplayfp)/COPYING}"
  cp "$sid_license" "$LIC/libsidplayfp-COPYING"
fi
for formula in sdl12-compat sdl2-compat sdl3 libopenmpt mpg123 libogg libvorbis; do
  fdir="$(brew --prefix "$formula" 2>/dev/null || true)"
  [ -n "$fdir" ] && [ -d "$fdir" ] || continue
  for lf in "$fdir"/LICENSE* "$fdir"/COPYING*; do
    [ -f "$lf" ] && cp "$lf" "$LIC/$formula-$(basename "$lf")"
  done
done

echo "[*] Signing app components (inside-out)..."
# Sign each bundled dylib explicitly. They live in Contents/libs (non-standard),
# which `codesign --deep` does NOT descend into — and install_name_tool above
# invalidated their signatures, so dyld would SIGKILL the app on load if we
# relied on --deep alone.
for dylib in "$LIBS"/*.dylib; do
  sign_component "$dylib"
done
# then the executables, then the bundle as a whole
sign_component "$MACOS/cgchat"
sign_component "$MACOS/cgedit"
sign_component "$MACOS/CGTerm"
sign_component "$APP"

echo "[*] Creating zip..."
cd "$DIST"
codesign --verify --deep --strict "$APP"
if [ -n "$notary" ]; then
  submission="$(mktemp -d)"
  trap 'rm -rf "$submission"' EXIT
  ditto -c -k --keepParent "$NAME.app" "$submission/app.zip"
  notarize_package "$submission/app.zip" "$APP"
  rm -rf "$submission"
  trap - EXIT
  codesign --verify --deep --strict "$APP"
fi
rm -f "$ARCHIVE"
ditto -c -k --keepParent "$NAME.app" "$ARCHIVE"
echo "[+] Built $ARCHIVE"
if [ "$BINARY" = cgterm-signal ]; then
  # The drag-and-drop disk image needs no privileged installer scripts.
  stage="$(mktemp -d)"
  trap 'rm -rf "$stage"' EXIT
  ditto "$APP" "$stage/$NAME.app"
  ln -s /Applications "$stage/Applications"
  hdiutil create -quiet -ov -format UDZO -volname "$NAME" -srcfolder "$stage" "$DIST/CGTerm-Signal.dmg"
  if [ "$identity" != - ]; then
    codesign --force --timestamp --sign "$identity" "$DIST/CGTerm-Signal.dmg"
    codesign --verify --strict "$DIST/CGTerm-Signal.dmg"
  fi
  if [ -n "$notary" ]; then
    notarize_package "$DIST/CGTerm-Signal.dmg" "$DIST/CGTerm-Signal.dmg"
  fi
  hdiutil verify -quiet "$DIST/CGTerm-Signal.dmg"
  echo "[+] Built CGTerm-Signal.dmg"
fi
