#!/bin/sh
# Native Qt GUI. Works with both the in-tree build (./acordion-qt)
# and an out-of-source build (./build/acordion-qt).
cd "$(dirname "$0")/.." || exit 1

BIN=""
for candidate in ./build/acordion-qt ./acordion-qt; do
    if [ -x "$candidate" ]; then
        BIN="$candidate"
        break
    fi
done
if [ -z "$BIN" ]; then
    echo "acordion-qt is not built yet. Run: make acordion-qt" >&2
    exit 1
fi

# Only force Wayland when the session actually offers it.
if [ -z "${QT_QPA_PLATFORM:-}" ] && [ -n "${WAYLAND_DISPLAY:-}" ]; then
    export QT_QPA_PLATFORM=wayland
fi
exec "$BIN" "$@"
