#!/bin/sh
# Start the GlassAsk tray daemon, building it first if needed.
#
#   ./start.sh          start the tray daemon
#   ./start.sh circle   open the circle-to-ask overlay
#   ./start.sh settings open settings
set -eu

ROOT="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
BIN="$ROOT/build/glassask"

if [ ! -x "$BIN" ]; then
    echo "glassask: no build found, building first..."
    "$ROOT/bin/build"
fi

# xdg-desktop-portal needs a discoverable desktop entry for the app ID.
# Point XDG_DATA_DIRS at a tiny local entry so running from the source tree
# works without installing the package first.
DATA="$ROOT/build/xdg-data"
mkdir -p "$DATA/applications"
cp "$ROOT/pkgbuild/glassask.desktop" "$DATA/applications/glassask.desktop"
export XDG_DATA_DIRS="$DATA:${XDG_DATA_DIRS:-/usr/local/share:/usr/share}"

exec "$BIN" "$@"
