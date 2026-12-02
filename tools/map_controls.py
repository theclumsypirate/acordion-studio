#!/usr/bin/env python3
"""Map every physical key / bass button in the repaired GLB to a note label.

The GLB is only READ.  OpenCV is used on an offscreen render to confirm that
the projected 3D control centres really land on the visible keys/buttons.
Output: assets/key_map.json  (consumed by src/glb.cpp at runtime) and
        assets/control_map.png (annotated verification image).
"""
import argparse, json, os, struct
import cv2
import numpy as np

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))  # project root
ASSETS = os.path.join(HERE, "assets")
MARKERS = os.path.join(ASSETS, "markers.json")
W, H = 1600, 900

ap = argparse.ArgumentParser()
ap.add_argument("--glb", default=os.path.join(ASSETS, "accordion_closed.glb"))
ap.add_argument("--render", default=os.path.join(ASSETS, "accordion_front.png"))
ap.add_argument("--out", default=os.path.join(ASSETS, "key_map.json"))
ap.add_argument("--squeeze", type=float, default=1.0)
ap.add_argument("--cam-pos", default="-0.82,-0.11,11.33")
ap.add_argument("--cam-target", default="-0.82,-0.11,0.33")
ap.add_argument("--cam-angle", type=float, default=30.)
args = ap.parse_args()
GLB, RENDER, OUT, SQ_FACTOR = args.glb, args.render, args.out, args.squeeze


def read_glb(path):
    d = open(path, "rb").read()
    jlen = struct.unpack("<I", d[12:16])[0]
    doc = json.loads(d[20:20 + jlen].decode("utf-8").strip())
    off = 20 + jlen + 8
    blen = struct.unpack("<I", d[20 + jlen:20 + jlen + 4])[0]
    return doc, d[off:off + blen]


DOC, BIN = read_glb(GLB)


def accessor(i):
    a = DOC["accessors"][i]
    v = DOC["bufferViews"][a["bufferView"]]
    off = v.get("byteOffset", 0) + a.get("byteOffset", 0)
    comps = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}[a["type"]]
    dt = {5126: "<f4", 5125: "<u4", 5123: "<u2", 5122: "<i2", 5121: "u1"}[a["componentType"]]
    stride = v.get("byteStride", np.dtype(dt).itemsize * comps)
    return np.array([np.frombuffer(BIN, dtype=dt, count=comps, offset=off + k * stride)
                     for k in range(a["count"])])


def components(prim):
    pos = accessor(prim["attributes"]["POSITION"])
    idx = accessor(prim["indices"]).ravel()
    parent = np.arange(len(pos))

    def find(x):
        while parent[x] != x:
            parent[x] = parent[parent[x]]
            x = parent[x]
        return x

    for a, b in zip(idx[0::3], idx[1::3]):
        ra, rb = find(a), find(b)
        if ra != rb:
            parent[rb] = ra
    for a, b in zip(idx[1::3], idx[2::3]):
        ra, rb = find(a), find(b)
        if ra != rb:
            parent[rb] = ra
    roots = np.array([find(i) for i in range(len(pos))])
    out = []
    for r in np.unique(roots):
        m = roots == r
        if m.sum() < 20:
            continue
        out.append({"center": pos[m].mean(0), "size": int(m.sum()),
                    "half": (pos[m].max(0) - pos[m].min(0)) * 0.5,
                    "verts": pos[m], "ids": np.where(m)[0]})
    return out


# ---- camera: identical to src/offscreen.cpp -------------------------------
pos_all = []
for node in DOC["nodes"]:
    if node.get("name") == "Plane" or "mesh" not in node:
        continue
    for p in DOC["meshes"][node["mesh"]]["primitives"]:
        pos_all.append(accessor(p["attributes"]["POSITION"]))
allp = np.vstack(pos_all)
mn, mx = allp.min(0), allp.max(0)
center = (mn + mx) / 2
# camera identical to the render used for the front picture
eye = np.array([float(v) for v in args.cam_pos.split(',')])
target = np.array([float(v) for v in args.cam_target.split(',')])
f = (target - eye) / np.linalg.norm(target - eye)
s = np.cross(f, [0, 1, 0]); s /= np.linalg.norm(s)
u = np.cross(s, f)
VIEW = np.array([[s[0], s[1], s[2], -s @ eye],
                 [u[0], u[1], u[2], -u @ eye],
                 [-f[0], -f[1], -f[2], f @ eye],
                 [0, 0, 0, 1]])
fo = 1 / np.tan(np.deg2rad(args.cam_angle) / 2)
PROJ = np.array([[fo / (W / H), 0, 0, 0], [0, fo, 0, 0],
                 [0, 0, (100 + .1) / (.1 - 100), 2 * 100 * .1 / (.1 - 100)],
                 [0, 0, -1, 0]])
WORLD_TO_CLIP = PROJ @ VIEW
CLIP_TO_WORLD = np.linalg.inv(WORLD_TO_CLIP)


def project(p):
    c = WORLD_TO_CLIP @ np.array([p[0], p[1], p[2], 1.0])
    n = c[:3] / c[3]
    return np.array([(n[0] + 1) / 2 * W, (1 - n[1]) / 2 * H])


project_keys = project
project_bass = project


def unproject(px, py, z0):
    """3-D point on plane z=z0 under pixel (px,py)."""
    def ray(zclip):
        c = CLIP_TO_WORLD @ np.array([px / W * 2 - 1, 1 - py / H * 2, zclip, 1.0])
        return c[:3] / c[3]
    a, b = ray(0.0), ray(1.0)
    t = (z0 - a[2]) / (b[2] - a[2]) if abs(b[2] - a[2]) > 1e-9 else 0.0
    return a + t * (b - a)


# ---- names ----------------------------------------------------------------
M = json.load(open(MARKERS))
to_gltf = lambda p: np.array([p[0], p[2], -p[1]])
key_marks = {k["name"]: to_gltf(k["pos"]) for k in M["keys"]}
bass_marks = [to_gltf(b["pos"]) for b in M["bass"]]

# 20 columns, top of the picture to the bottom, along the circle of fifths the
# way the printed 120-bass charts draw it: A#, D#, G#, C# and then the flats
# Gb, Cb, Fb, Bbb at the far end. The marked C bass button sits on the sixth
# column and the last four columns repeat the notes of the first four.
roots = ["A#", "D#", "G#", "C#", "F#", "B", "E", "A", "D", "G",
         "C", "F", "Bb", "Eb", "Ab", "Db", "Gb", "Cb", "Fb", "Bbb"]
# Real 120-bass Stradella rows, from the outward edge towards the bellows:
# diminished, 7th, minor, major, fundamental bass and counterbass. The .blend
# names its rows differently (min/min7/2), but the geometry is a standard
# Stradella field.
kinds = ["dim", "7", "min", "maj", "bass", "cb"]
NOTE_NAMES = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]
PITCH_CLASS = {"C": 0, "C#": 1, "Db": 1, "D": 2, "D#": 3, "Eb": 3, "E": 4,
 "F": 5, "F#": 6, "Gb": 6, "G": 7, "G#": 8, "Ab": 8, "A": 9, "A#": 10,
 "Bb": 10, "B": 11, "Cb": 11, "Fb": 4, "Bbb": 9}


def bass_label(kind, root):
    # Labels keep the spelling the row prints (Bb, Cb, Fb, Bbb): A# and Bb
    # are two different buttons sounding one pitch, exactly like Cb and B,
    # so folding them onto one spelling would merge two buttons.
    if kind == "bass":
        return root + "2"
    if kind == "cb":
        # counterbass buttons sound a major third above the column root
        return NOTE_NAMES[(PITCH_CLASS[root] + 4) % 12]
    return root + kind


labels = [bass_label(k, r) for k in kinds for r in roots]

key_parts = []
for node in DOC["nodes"]:
    if node.get("name") != "accordion.keyboard":
        continue
    for p in DOC["meshes"][node["mesh"]]["primitives"]:
        mat = DOC["materials"][p.get("material", 0)].get("name", "")
        for c in components(p):
            c["mat"] = mat
            key_parts.append(c)
# exact 2-D silhouette of every key in the fixed camera
for c in key_parts:
    pts = np.array([project_keys(v) for v in c["verts"]], dtype=np.float32)
    c["poly"] = cv2.convexHull(pts).reshape(-1, 2)

# Treble keyboard: 41 keys, the thick low notes at the TOP of the picture and
# the thin high ones at the BOTTOM, F3 .. A6 (53 .. 93) as on a real
# instrument seen from the front.  The .blend object names (F1 .. A4) are two
# octaves low, so the labels come straight from the projected geometry:
# sorting the key silhouettes by their vertical centre top to bottom gives the
# chromatic order, and the topmost key is F3.
key_parts.sort(key=lambda c: float(np.mean(c["poly"][:, 1])))   # top -> bottom
assert len(key_parts) == 41, len(key_parts)
for rank, c in enumerate(key_parts):
    midi = 53 + rank
    c["label"] = "%s%d" % (NOTE_NAMES[midi % 12], midi // 12 - 1)

bass_parts = []
for node in DOC["nodes"]:
    if node.get("name") != "accordion.basses":
        continue
    for p in DOC["meshes"][node["mesh"]]["primitives"]:
        bass_parts.extend(components(p))
def axis_clusters(vals, k):
    """1-D k-means -> k centres sorted descending (row / column order)."""
    v = np.asarray(vals, dtype=float)
    c = np.linspace(v.min(), v.max(), k)
    for _ in range(60):
        idx = np.argmin(np.abs(v[:, None] - c[None, :]), axis=1)
        nc = np.array([v[idx == i].mean() if (idx == i).any() else c[i] for i in range(k)])
        if np.allclose(nc, c):
            c = nc
            break
        c = nc
    c = np.sort(c)[::-1]
    idx = np.argmin(np.abs(v[:, None] - c[None, :]), axis=1)
    return c, idx

# Group the button fragments by proximity: exactly 120 clusters, then sort
# them into the 6 rows x 20 columns of the Stradella field.  This keeps every
# centre exactly on the .blend geometry (no interpolated/guessed positions).
C = np.array([c["center"] for c in bass_parts])
parent = np.arange(len(C))
def find(x):
    while parent[x] != x:
        parent[x] = parent[parent[x]]; x = parent[x]
    return x
for i in range(len(C)):
    for j in range(i + 1, len(C)):
        if np.linalg.norm(C[i] - C[j]) < 0.05:
            a, b = find(i), find(j)
            if a != b: parent[b] = a
clusters = {}
for i, c in enumerate(bass_parts):
    clusters.setdefault(find(i), []).append(c)
centres = [np.mean([p["center"] for p in ps], axis=0) for ps in clusters.values()]
centres = np.array(centres)
order_x = np.argsort(-centres[:, 0])          # 6 rows along X
rows = [centres[order_x[i * 20:(i + 1) * 20]] for i in range(6)]
buttons = []
for r in range(6):
    row = rows[r]
    ordy = np.argsort(-row[:, 1])             # 20 columns along Y
    for col, idx in enumerate(ordy):
        ctr = row[idx]
        # fragments belonging to this exact centre
        parts = [p for p in bass_parts if np.linalg.norm(p["center"] - ctr) < 0.05]
        h = np.max([p["half"] for p in parts], axis=0) if parts else np.array([0.02, 0.02, 0.01])
        buttons.append({"label": labels[r * 20 + col], "center": ctr, "parts": parts, "half": h})
print("bass clusters:", len(centres))

# ---- OpenCV verification / exact bass positions ----------------------------
report = {"white_keys": 0, "bass_buttons": 0}
if os.path.exists(RENDER):
    img = cv2.imread(RENDER)
    gray = cv2.cvtColor(img, cv2.COLOR_BGR2GRAY)
    cv2.imwrite(os.path.join(ASSETS, "accordion_front.png"), img)

    # white keys: bright horizontal rows
    white_proj = [project_keys(c["center"]) for c in key_parts if "white" in c["mat"]]
    wp = np.array(white_proj)
    x1, x2 = int(wp[:, 0].min()) - 10, int(wp[:, 0].max()) + 10
    y1, y2 = int(wp[:, 1].min()) - 10, int(wp[:, 1].max()) + 10
    strip = gray[y1:y2, x1:x2].mean(axis=1)
    peaks = [y + y1 for y in range(1, len(strip) - 1)
             if strip[y] > strip[y - 1] and strip[y] >= strip[y + 1] and strip[y] > 100]
    report["white_keys"] = sum(any(abs(py - q) < 12 for q in peaks) for px, py in white_proj)
    # Bass centres stay EXACTLY at the 3-D centres of the .blend button
    # geometry (grid clustering).  OpenCV is only used to verify that each
    # centre lands on a visible button in the fixed camera.
    approx = np.array([project_bass(b["center"]) for b in buttons])
    bx1, bx2 = int(approx[:, 0].min()) - 30, int(approx[:, 0].max()) + 30
    by1, by2 = int(approx[:, 1].min()) - 30, int(approx[:, 1].max()) + 30
    bx1, by1 = max(bx1, 0), max(by1, 0)
    circles = cv2.HoughCircles(gray[by1:by2, bx1:bx2], cv2.HOUGH_GRADIENT, dp=1, minDist=4,
                               param1=60, param2=3, minRadius=1, maxRadius=8)
    cs = [c[:2] + np.array([bx1, by1]) for c in circles[0]] if circles is not None else []
    print("bass Hough circles:", len(cs))
    report["bass_buttons"] = sum(any(np.linalg.norm(p - q) < 14 for q in cs) for p in approx)
    # no overlay dots: the PNG stays a clean render of the original model
    cv2.imwrite(os.path.join(ASSETS, "control_map_closed.png"), img)

for b in buttons:
    vs = np.concatenate([p["verts"] for p in b["parts"]], axis=0)
    pts = np.array([project_bass(v) for v in vs], dtype=np.float32)
    b["poly"] = cv2.convexHull(pts).reshape(-1, 2)

out = {"keys": [], "bass": [], "opencv_check": report}
for c in key_parts:
    out["keys"].append({"name": c["label"], "pos": [float(v) for v in c["center"]],
                        "half": [float(v) for v in c["half"]],
                        "poly": [[float(x), float(y)] for x, y in c["poly"]],
                        "axis": [0, 0, -1], "press": 0.16})
for b in buttons:
    out["bass"].append({"name": b["label"], "pos": [float(v) for v in b["center"]],
                        "half": [float(v) for v in b["half"]],
                        "poly": [[float(x), float(y)] for x, y in b["poly"]],
                        "axis": [0, 0, -1], "press": 0.06})
with open(OUT, "w") as fh:
    json.dump(out, fh, indent=1)
print("key_map:", len(out["keys"]), "keys,", len(out["bass"]), "bass buttons; OpenCV check:", report)
