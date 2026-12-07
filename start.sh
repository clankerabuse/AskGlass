#!/bin/sh
# Start the AskGlass tray daemon, building it first if needed.
#
#   ./start.sh          start the tray daemon
#   ./start.sh circle   open the selection overlay
set -eu

ROOT="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
BIN="$ROOT/build/askglass"

if [ ! -x "$BIN" ]; then
    echo "askglass: no build found, building first..."
    "$ROOT/bin/build"
fi

# xdg-desktop-portal needs a discoverable desktop entry for the app ID.
# Point XDG_DATA_DIRS at a tiny local entry so running from the source tree
# works without installing the package first.
DATA="$ROOT/build/xdg-data"
mkdir -p "$DATA/applications"
cp "$ROOT/pkgbuild/askglass.desktop" "$DATA/applications/askglass.desktop"
export XDG_DATA_DIRS="$DATA:${XDG_DATA_DIRS:-/usr/local/share:/usr/share}"

exec "$BIN" "$@"
