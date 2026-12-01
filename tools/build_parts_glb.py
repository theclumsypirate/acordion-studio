#!/usr/bin/env python3
"""Derive a GLB whose keyboard/bass buttons are individual nodes.

The original accordion_closed.glb is NOT modified: this writes
assets/accordion_parts.glb, used at runtime to show real pressed geometry.
"""
import json, os, struct
import numpy as np

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ASSETS = os.path.join(HERE, "assets")
SRC = os.path.join(ASSETS, "accordion_closed.glb")
OUT = os.path.join(ASSETS, "accordion_parts.glb")
KEYMAP = json.load(open(os.path.join(ASSETS, "key_map.json")))


def read_glb(path):
    d = open(path, "rb").read()
    n = struct.unpack("<I", d[12:16])[0]
    return json.loads(d[20:20 + n].decode("utf-8").strip()), d[20 + n + 8:]


DOC, BIN = read_glb(SRC)


def acc(i):
    a = DOC["accessors"][i]
    v = DOC["bufferViews"][a["bufferView"]]
    off = v.get("byteOffset", 0) + a.get("byteOffset", 0)
    comps = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}[a["type"]]
    dt = {5126: "<f4", 5125: "<u4", 5123: "<u2"}[a["componentType"]]
    stride = v.get("byteStride", np.dtype(dt).itemsize * comps)
    return np.array([np.frombuffer(BIN, dtype=dt, count=comps, offset=off + k * stride)
                     for k in range(a["count"])])


def components(pos, idx):
    parent = np.arange(len(pos))
    def find(x):
        while parent[x] != x:
            parent[x] = parent[parent[x]]
            x = parent[x]
        return x
    for a, b in zip(idx[0::3], idx[1::3]):
        ra, rb = find(a), find(b)
        if ra != rb: parent[rb] = ra
    for a, b in zip(idx[1::3], idx[2::3]):
        ra, rb = find(a), find(b)
        if ra != rb: parent[rb] = ra
    roots = np.array([find(i) for i in range(len(pos))])
    out = []
    for r in np.unique(roots):
        m = roots == r
        if m.sum() >= 20:
            out.append((r, np.where(m)[0], pos[m].mean(0)))
    return out


def k1(v, k):
    c = np.linspace(v.min(), v.max(), k)
    for _ in range(60):
        idx = np.argmin(abs(v[:, None] - c[None, :]), axis=1)
        nc = np.array([v[idx == i].mean() if (idx == i).any() else c[i] for i in range(k)])
        if np.allclose(nc, c): c = nc; break
        c = nc
    return np.sort(c)[::-1]


newbuf = bytearray()
newviews, newaccs, newmeshes, newnodes = [], [], [], []
BV0 = len(DOC["bufferViews"])
ACC0 = len(DOC["accessors"])
MESH0 = len(DOC["meshes"])


def add_buffer(data, target):
    while len(newbuf) % 4: newbuf.append(0)
    off = len(BIN) + len(newbuf)
    newbuf.extend(data)
    newviews.append({"buffer": 0, "byteOffset": off,
                     "byteLength": len(data), "target": target})
    return BV0 + len(newviews) - 1


def part_mesh(pr, ids, mat, name):
    pos = acc(pr["attributes"]["POSITION"])
    nor = acc(pr["attributes"]["NORMAL"]) if "NORMAL" in pr["attributes"] else None
    uv = acc(pr["attributes"]["TEXCOORD_0"]) if "TEXCOORD_0" in pr["attributes"] else None
    idx = acc(pr["indices"]).ravel().astype(np.uint32)
    remap = {int(g): i for i, g in enumerate(ids)}
    sel = np.isin(idx, ids)
    nidx = np.array([remap[int(v)] for v in idx[sel]], dtype=np.uint32)
    attrs = {}
    p = pos[ids]
    bv = add_buffer(p.astype("<f4").tobytes(), 34962)
    newaccs.append({"bufferView": bv, "componentType": 5126, "count": len(p),
                    "type": "VEC3", "min": p.min(0).tolist(), "max": p.max(0).tolist()})
    attrs["POSITION"] = ACC0 + len(newaccs) - 1
    if nor is not None:
        bv = add_buffer(nor[ids].astype("<f4").tobytes(), 34962)
        newaccs.append({"bufferView": bv, "componentType": 5126,
                        "count": len(ids), "type": "VEC3"})
        attrs["NORMAL"] = ACC0 + len(newaccs) - 1
    if uv is not None:
        bv = add_buffer(uv[ids].astype("<f4").tobytes(), 34962)
        newaccs.append({"bufferView": bv, "componentType": 5126,
                        "count": len(ids), "type": "VEC2"})
        attrs["TEXCOORD_0"] = ACC0 + len(newaccs) - 1
    bv = add_buffer(nidx.tobytes(), 34963)
    newaccs.append({"bufferView": bv, "componentType": 5125,
                    "count": len(nidx), "type": "SCALAR",
                    "min": [int(nidx.min())], "max": [int(nidx.max())]})
    newmeshes.append({"name": name, "primitives": [{
        "attributes": attrs, "indices": ACC0 + len(newaccs) - 1,
        "material": pr.get("material", 0)}]})
    newnodes.append({"name": name, "mesh": MESH0 + len(newmeshes) - 1})


# keyboard: component order by material + pitch (Y) matches key_map ordering
key_parts = []
for node in DOC["nodes"]:
    if node.get("name") != "accordion.keyboard": continue
    for pr in DOC["meshes"][node["mesh"]]["primitives"]:
        mat = DOC["materials"][pr.get("material", 0)].get("name", "")
        for r, ids, c in components(acc(pr["attributes"]["POSITION"]),
                                    acc(pr["indices"]).ravel()):
            key_parts.append({"ids": ids, "c": c, "mat": mat})
for mat, filt in (("white", lambda n: "#" not in n), ("black", lambda n: "#" in n)):
    parts = sorted([p for p in key_parts if mat in p["mat"]], key=lambda p: -p["c"][1])
    names = sorted([k["name"] for k in KEYMAP["keys"] if filt(k["name"])],
                   key=lambda n: -[k["pos"] for k in KEYMAP["keys"] if k["name"] == n][0][1])
    for p, n in zip(parts, names):
        pr = next(pr for node in DOC["nodes"] if node.get("name") == "accordion.keyboard"
                  for pr in DOC["meshes"][node["mesh"]]["primitives"]
                  if mat in DOC["materials"][pr.get("material", 0)].get("name", ""))
        part_mesh(pr, p["ids"], pr.get("material", 0), "key_" + n.replace("is", "#"))

# basses: group fragments into the 6 x 20 grid, exact geometry centres
bass_parts = []
for node in DOC["nodes"]:
    if node.get("name") != "accordion.basses": continue
    for pr in DOC["meshes"][node["mesh"]]["primitives"]:
        for r, ids, c in components(acc(pr["attributes"]["POSITION"]),
                                    acc(pr["indices"]).ravel()):
            bass_parts.append({"ids": ids, "c": c, "pr": pr})
# use the exact key_map geometry centres as targets: every one of the 120
# buttons gets its fragments, no grid cell can be lost
targets = np.array([b["pos"] for b in KEYMAP["bass"]], dtype=float)
grid = {}
for p in bass_parts:
    gi = int(np.argmin(((targets - p["c"]) ** 2).sum(axis=1)))
    grid.setdefault(gi, []).append(p)
missing = 0
for i, b in enumerate(KEYMAP["bass"]):
    parts = grid.get(i, [])
    if not parts:
        missing += 1
        print("missing button", i, b["name"])
        continue
    ids = np.unique(np.concatenate([p["ids"] for p in parts]))
    part_mesh(parts[0]["pr"], ids, parts[0]["pr"].get("material", 0), "bass_" + b["name"])
print("bass buttons written:", 120 - missing)

# assemble the derived GLB
BIN2 = bytes(BIN) + bytes(newbuf)
DOC["buffers"][0]["byteLength"] = len(BIN2)
DOC["bufferViews"].extend(newviews)
DOC["accessors"].extend(newaccs)
DOC["meshes"].extend(newmeshes)
DOC["nodes"].extend(newnodes)
DOC["scenes"][0]["nodes"] = [i for i, n in enumerate(DOC["nodes"])
                             if n.get("name") not in ("accordion.keyboard", "accordion.basses")]
json_chunk = json.dumps(DOC, separators=(",", ":")).encode("utf-8")
while len(json_chunk) % 4: json_chunk += b" "
bin_chunk = BIN2 + b"\0" * ((-len(BIN2)) % 4)
total = 12 + 8 + len(json_chunk) + 8 + len(bin_chunk)
with open(OUT, "wb") as f:
    f.write(struct.pack("<III", 0x46546C67, 2, total))
    f.write(struct.pack("<II", len(json_chunk), 0x4E4F534A)); f.write(json_chunk)
    f.write(struct.pack("<II", len(bin_chunk), 0x004E4942)); f.write(bin_chunk)
print("wrote", OUT, "parts:", len(newmeshes), "size", os.path.getsize(OUT))
