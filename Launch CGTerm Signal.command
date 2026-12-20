#!/bin/sh
set -eu
cd "$(dirname "$0")"
if [ ! -x bin/cgterm-signal ]; then
  export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
  make bin/cgterm-signal
fi
export CGTERM_ASSET_DIR="$PWD/assets"
exec ./bin/cgterm-signal "$@"
