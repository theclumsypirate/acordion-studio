#!/bin/sh
# High quality headless render of the closed GLB with F3D (no Qt shader).
cd "$(dirname "$0")/.." || exit 1
F3D="./bin/f3d"
[ -x "$F3D" ] || F3D=f3d
"$F3D" --rendering-backend egl --output "${2:-assets/accordion_front.png}" \
    --resolution 1600,900 --background-color '#444444' \
    --camera-position=-0.82,-0.11,11 --camera-focal-point=-0.82,-0.11,0.33 \
    --camera-view-up=0,1,0 --camera-view-angle=30 \
    "${1:-assets/accordion_closed.glb}"
