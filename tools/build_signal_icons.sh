#!/bin/sh
# Regenerate native application icons from the Signal vector mark (macOS).
set -eu
cd "$(dirname "$0")/.."
staging="$(mktemp -d)"
trap 'rm -rf "$staging"' EXIT
mkdir "$staging/Signal.iconset"
for n in 16 32 128 256 512; do
  for zoom in 1 2; do
    suffix=""
    if [ "$zoom" = 2 ]; then suffix="@2x"; fi
    magick -background none -size "$((n*zoom))x$((n*zoom))" assets/signal.svg \
      "PNG32:$staging/Signal.iconset/icon_${n}x${n}${suffix}.png"
  done
done
iconutil -c icns "$staging/Signal.iconset" -o assets/Signal.icns
magick -background none assets/signal.svg -define icon:auto-resize=256,128,64,48,32,16 assets/Signal.ico
