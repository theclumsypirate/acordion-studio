#!/usr/bin/env python3
"""Authentic-looking pressed keys/buttons painted directly onto a baseline PNG.

No dots, no flat cyan blocks: each playable part is darkened/tilted inside its
exact projected footprint, with a soft shadow on the near edge and a thin
specular rim on the far edge.  Iterate on the small test render, then run the
same thing on the full accordion render.
"""
import argparse, json, math, os
import cv2, numpy as np

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ap = argparse.ArgumentParser()
ap.add_argument("--base", required=True)
ap.add_argument("--out", required=True)
ap.add_argument("--notes", default="")
ap.add_argument("--bass", default="")
ap.add_argument("--keymap", default=os.path.join(HERE, "assets", "key_map.json"))
a = ap.parse_args()

notes = set(x for x in a.notes.split(",") if x)
bass = set(x for x in a.bass.split(",") if x)
km = json.load(open(a.keymap))

base = cv2.imread(a.base, cv2.IMREAD_UNCHANGED)
H, W = base.shape[:2]
img = base.copy()

# camera of the fixed F3D view (dist 11, target -0.82,-0.11,0.33)
cx, cy, cz, dist = -0.82, -0.11, 0.33, 11.0
ex, ey, ez = cx, cy, cz + dist
fo = 1 / math.tan(math.radians(30) / 2)


def proj(p):
    d = np.array(p, dtype=float) - np.array([ex, ey, ez])
    z = d @ np.array([0, 0, -1.0])
    nx = (d[0] / z) * fo / (W / H)
    ny = (d[1] / z) * fo
    return np.array([(nx + 1) * 0.5 * W, (1 - ny) * 0.5 * H])


def shade_polygon(pts, dy=3, factor=0.90):
    """Depress the key: keep its real texture, shift it down a few pixels,
    darken the revealed strip, and add a soft contact shadow."""
    global img
    pts = np.round(pts).astype(np.int32)
    mask = np.zeros((H, W), np.uint8)
    cv2.fillPoly(mask, [pts], 255)
    if mask.sum() == 0:
        return
    # shift the real key pixels down (the key dips when pressed)
    M = np.float32([[1, 0, 0], [0, 1, dy]])
    shifted = cv2.warpAffine(img, M, (W, H), flags=cv2.INTER_LINEAR)
    shifted_mask = cv2.warpAffine(mask, M, (W, H), flags=cv2.INTER_NEAREST)
    # revealed strip at the top of the original footprint -> dark panel
    revealed = cv2.subtract(mask, shifted_mask)
    img[revealed > 0] = (img[revealed > 0] * 0.35).astype(np.uint8)
    # paste the shifted key
    sel = shifted_mask > 0
    img[sel] = shifted[sel]
    # slight overall darkening of the depressed key + contact shadow at top
    f = img.astype(np.float32)
    f[shifted_mask > 0] *= factor
    img[:] = np.clip(f, 0, 255).astype(np.uint8)
    ys = pts[:, 1]
    y0 = int(ys.min())
    band = np.zeros((H, W), np.float32)
    band[y0:y0 + 4] = 1.0
    s = (shifted_mask.astype(np.float32) / 255.0) * band
    f = img.astype(np.float32)
    f *= (1 - s[..., None] * 0.28)
    img[:] = np.clip(f, 0, 255).astype(np.uint8)


for e in km["keys"]:
    if e["name"] not in notes:
        continue
    pts = np.array(e.get("poly", []), dtype=float)
    if len(pts) < 3:
        c = np.array(e["pos"]); h = np.array(e["half"])
        pts = np.array([proj(c + np.array([sx * h[0], sy * h[1], 0]))
                        for sx, sy in [(-1, -1), (1, -1), (1, 1), (-1, 1)]])
    shade_polygon(pts)

for e in km["bass"]:
    if e["name"] not in bass:
        continue
    q = proj(np.array(e["pos"]))
    r = max(3, int(abs(proj(np.array(e["pos"]) + np.array([0, e["half"][1], 0]))[1] - q[1])))
    cv2.circle(img, tuple(q.astype(int)), r, (60, 60, 60), -1, cv2.LINE_AA)
    cv2.circle(img, tuple(q.astype(int)), r, (175, 175, 175), 1, cv2.LINE_AA)

os.makedirs(os.path.dirname(a.out), exist_ok=True)
cv2.imwrite(a.out, img)
print("edited ->", a.out, "keys", len(notes), "bass", len(bass))
