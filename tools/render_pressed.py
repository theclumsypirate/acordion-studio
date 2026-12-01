#!/usr/bin/env python3
"""Render the ORIGINAL accordion GLB with selected keys/buttons depressed.

Only vertex coordinates inside a small sphere around each playable part are
shifted; the node graph, materials and textures are untouched, so F3D renders
it exactly like accordion_front.png (no artificial dots, no extra meshes).
"""
import argparse, json, os, struct, subprocess
import numpy as np

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ASSETS = os.path.join(HERE, "assets")

ap = argparse.ArgumentParser()
ap.add_argument("--model", default=os.path.join(ASSETS, "accordion_closed.glb"))
ap.add_argument("--out", nargs="?", default=os.path.join(HERE, "images_scratch", "pressed.png"))
ap.add_argument("--notes", default="")
ap.add_argument("--bass", default="")
ap.add_argument("--small", action="store_true", help="test mode: tiny GLB/fast render")
a = ap.parse_args()
os.makedirs(os.path.dirname(a.out), exist_ok=True)

notes = set(x for x in a.notes.split(",") if x)
bass = set(x for x in a.bass.split(",") if x)
keymap = json.load(open(os.path.join(ASSETS, "key_map.json")))

d = open(a.model, "rb").read()
jlen = struct.unpack("<I", d[12:16])[0]
doc = json.loads(d[20:20 + jlen].decode("utf-8").strip())
bin_chunk = bytearray(d[20 + jlen + 8:])


def acc(i):
    accs = doc["accessors"]
    x = accs[i]
    v = doc["bufferViews"][x["bufferView"]]
    off = v.get("byteOffset", 0) + x.get("byteOffset", 0)
    comps = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}[x["type"]]
    dt = {5126: "<f4", 5125: "<u4", 5123: "<u2"}[x["componentType"]]
    stride = v.get("byteStride", np.dtype(dt).itemsize * comps)
    arr = np.ndarray(shape=(x["count"], comps), dtype=dt, buffer=bytes(bin_chunk),
                     offset=off, strides=(stride, np.dtype(dt).itemsize))
    return arr, off, stride, dt, comps


# find the two primitives that contain the playable geometry
targets = []
for node in doc["nodes"]:
    name = node.get("name", "")
    if name not in ("accordion.keyboard", "accordion.basses"):
        continue
    is_key = name == "accordion.keyboard"
    for pr in doc["meshes"][node["mesh"]]["primitives"]:
        pos, off, stride, dt, comps = acc(pr["attributes"]["POSITION"])
        # exact connected components => only the played key/button moves
        from scipy.sparse import coo_matrix
        from scipy.sparse.csgraph import connected_components
        idx = acc(pr["indices"])[0].ravel().astype(np.int64)
        n = len(pos)
        m = len(idx) // 3
        g = coo_matrix((np.ones(2 * m, dtype=np.int8),
                        (np.concatenate([idx[0::3], idx[1::3]]),
                         np.concatenate([idx[1::3], idx[2::3]]))),
                       shape=(n, n))
        _, roots = connected_components(g, directed=False)
        uniq, counts = np.unique(roots, return_counts=True)
        big = uniq[counts >= 20]
        ctrs = np.array([pos[roots == r].mean(0) for r in big])
        for entry in (keymap["keys"] if is_key else keymap["bass"]):
            label = entry["name"]
            if label not in (notes if is_key else bass):
                continue
            c = np.array(entry["pos"], dtype=float)
            gi = int(np.argmin(((ctrs[:, :2] - c[:2]) ** 2).sum(axis=1)))
            root = big[gi]
            ids = np.where(roots == root)[0]
            # press = into the instrument / DOWN, never up toward the viewer
            shift = np.array([0.0, 0.0, -entry["press"] * 0.6], dtype=float)
            for vid in ids:
                p = off + int(vid) * stride
                vals = np.frombuffer(bin_chunk, dtype=dt, count=comps, offset=p)
                bin_chunk[p:p + np.dtype(dt).itemsize * comps] = (vals + shift).astype(dt).tobytes()
            targets.append((label, len(ids)))

import hashlib
_key = ",".join(sorted(notes)) + "|" + ",".join(sorted(bass))
suffix = "_small" if a.small else ""
tmp_glb = os.path.join(os.path.dirname(a.out),
                       "accordion_pressed" + suffix + "_" + hashlib.md5(_key.encode()).hexdigest() + ".glb")
if not os.path.exists(tmp_glb):
    if a.small:
        # test mode: drop every mesh except the playable keyboard and basses
        keep = {"accordion.keyboard", "accordion.basses"}
        doc["nodes"] = [n for n in doc["nodes"] if n.get("name") in keep]
        doc["scenes"][0]["nodes"] = list(range(len(doc["nodes"])))
    jc = json.dumps(doc, separators=(",", ":")).encode("utf-8")
    while len(jc) % 4: jc += b" "
    bc = bytes(bin_chunk) + b"\0" * ((-len(bin_chunk)) % 4)
    total = 12 + 8 + len(jc) + 8 + len(bc)
    with open(tmp_glb, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, total))
        f.write(struct.pack("<II", len(jc), 0x4E4F534A)); f.write(jc)
        f.write(struct.pack("<II", len(bc), 0x004E4942)); f.write(bc)

exe = os.path.join(HERE, "bin", "f3d")
if not os.access(exe, os.X_OK):
    exe = "f3d"
res = "800,450" if a.small else "1600,900"
cmd = [exe, "--rendering-backend", "egl", "--output", a.out,
       "--resolution", res, "--background-color", "#444444",
       "--camera-position=-0.82,-0.11,11.33",
       "--camera-focal-point=-0.82,-0.11,0.33",
       "--camera-view-up=0,1,0", "--camera-view-angle=30", tmp_glb]
r = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
if r.returncode != 0:
    print(r.stderr.decode("utf-8", "replace"))
    raise SystemExit(1)
print("pressed", targets, "->", a.out)
