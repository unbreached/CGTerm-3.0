#!/usr/bin/env bash
# Test the zipped app away from the build directory with a fresh profile.
set -euo pipefail
cd "$(dirname "$0")/.."
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
hdiutil verify -quiet dist/CGTerm-Signal.dmg
ditto -x -k dist/CGTerm-Signal-macos.zip "$tmp"
app="$tmp/CGTerm Signal.app"
codesign --verify --deep --strict "$app"
cmp assets/AppIcon.icns "$app/Contents/Resources/AppIcon.icns"
mkdir "$tmp/profile"
(
  cd "$tmp"
  export HOME="$tmp/profile" SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=dummy
  export CGTERM_ORBIT_PREVIEW="$tmp/rendered.png" CGTERM_SIGNAL_SYSTEM_CONFIG=0
  "$app/Contents/MacOS/CGTerm" -z 3 -s
  test -s rendered.png
  test -s profile/.cgterm-signal/.cgtermrc
  sips -g pixelWidth -g pixelHeight rendered.png
)
echo "Mac app verification, profile creation and first launch passed."
