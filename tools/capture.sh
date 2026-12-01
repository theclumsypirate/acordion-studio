#!/bin/sh
# CLI video/screenshot capture — pure EGL surfaceless, no GUI, no xvfb.
cd "$(dirname "$0")/.." || exit 1
exec ./build/acordeon-capture "$@"
