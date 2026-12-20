#!/bin/sh
cd "$(dirname "$0")" || exit 1
if [ ! -x bin/cgterm-workspace ]; then
  make bin/cgterm-workspace || exit 1
fi
export CGTERM_ASSET_DIR="$PWD/assets"
exec ./bin/cgterm-workspace "$@"
