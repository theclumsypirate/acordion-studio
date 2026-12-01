#!/bin/sh
# Native Qt GUI on Wayland.
cd "$(dirname "$0")/.." || exit 1
export QT_QPA_PLATFORM=wayland
exec ./build/acordeon-qt "$@"
