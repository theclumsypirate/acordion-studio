#!/bin/sh
# CLI video/screenshot capture — pure EGL surfaceless, no GUI, no xvfb.
cd "$(dirname "$0")/.." || exit 1

BIN=""
for candidate in ./build/acordeon-capture ./acordeon-capture; do
    if [ -x "$candidate" ]; then
        BIN="$candidate"
        break
    fi
done
if [ -z "$BIN" ]; then
    echo "acordeon-capture is not built yet. Run: make acordeon-capture" >&2
    exit 1
fi
exec "$BIN" "$@"
