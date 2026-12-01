#!/bin/sh
# CLI video/screenshot capture — pure EGL surfaceless, no GUI, no xvfb.
cd "$(dirname "$0")/.." || exit 1

BIN=""
for candidate in ./build/acordion-capture ./acordion-capture; do
    if [ -x "$candidate" ]; then
        BIN="$candidate"
        break
    fi
done
if [ -z "$BIN" ]; then
    echo "acordion-capture is not built yet. Run: make acordion-capture" >&2
    exit 1
fi
exec "$BIN" "$@"
