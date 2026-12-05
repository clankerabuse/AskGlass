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

exec "$BIN" "$@"
