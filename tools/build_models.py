#!/usr/bin/env python3
"""Модели Poly Haven → лёгкие GLB для игры.

python3 tools/build_models.py <кэш fetch_assets> <gltfpack> <куда> [имена…]
Листва прореживается целыми листьями (оставшиеся чуть крупнее — крона не лысеет), твёрдые части упрощает meshoptimizer,
текстуры ужимаются в WebP, прозрачность листьев берётся из отдельной карты, ветки со сдвигом текстуры запекаются в развёртку.
"""
import io
import json
import math
import multiprocessing as mp
import os
import struct
import subprocess
import sys
import tempfile

import numpy as np
from PIL import Image
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components

# имя: (треугольников твёрдых частей, треугольников листвы, размер текстур, масштаб[, узлы])
M = {
    # лес и альпы
    "rock_moss_set_01": (26000, 0, 1024, 1), "rock_moss_set_02": (26000, 0, 1024, 1), "boulder_01": (14000, 0, 1024, 1),
    "rock_face_01": (20000, 0, 1024, 1), "rock_face_02": (22000, 0, 1024, 1), "mountainside": (60000, 0, 1024, 1),
    "dead_tree_trunk_02": (16000, 0, 1024, 1), "dead_tree_trunk": (12000, 0, 1024, 1), "tree_stump_01": (14000, 0, 1024, 1), "tree_stump_02": (14000, 0, 1024, 1),
    "root_cluster_01": (26000, 0, 1024, 1), "fern_02": (0, 6300, 1024, 1), "shrub_02": (0, 9000, 1024, 1), "shrub_03": (0, 8300, 512, 1),
    "shrub_04": (0, 9000, 512, 1), "nettle_plant": (0, 9000, 512, 1), "periwinkle_plant": (0, 9000, 512, 1), "weed_plant_02": (0, 8000, 512, 1),
    "dandelion_01": (0, 14000, 512, 1), "grass_medium_01": (0, 9000, 512, 1), "grass_medium_02": (0, 7800, 512, 1),
    # джунгли
    "jacaranda_tree": (26000, 110000, 1024, 1), "island_tree_01": (18000, 60000, 1024, 1), "island_tree_02": (18000, 56000, 1024, 1), "tree_small_02": (16000, 60000, 1024, 1),
    "pachira_aquatica_01": (5000, 14000, 1024, 1), "anthurium_botany_01": (0, 14000, 1024, 1), "calathea_orbifolia_01": (0, 12000, 1024, 1),
    # каньон
    "quiver_tree_01": (26000, 26000, 1024, 1), "quiver_tree_02": (24000, 0, 1024, 1), "dead_quiver_trunk": (8000, 0, 512, 1),
    "namaqualand_cliff_01": (30000, 0, 1024, 1), "namaqualand_cliff_02": (50000, 0, 1024, 1), "namaqualand_boulder_02": (14000, 0, 1024, 1), "namaqualand_boulder_03": (16000, 0, 1024, 1),
    "namaqualand_boulder_05": (9000, 0, 512, 1), "namaqualand_boulder_06": (9000, 0, 512, 1), "cheiridopsis_succulent": (12000, 3000, 512, 1), "flower_gazania": (0, 7000, 512, 1),
    "flower_ursinia": (0, 9000, 512, 1), "flower_empodium": (0, 3000, 512, 1), "wild_rooibos_bush": (3000, 9000, 512, 1), "othonna_cerarioides": (9000, 14000, 512, 1), "searsia_lucida": (8000, 26000, 1024, 1),
    # побережье
    "coastal_cliff_01": (52000, 0, 1024, 1), "coastal_cliff_02": (60000, 0, 1024, 1), "coastal_cliff_04": (70000, 0, 1024, 1), "coast_rocks_01": (40000, 0, 1024, 1), "coast_rocks_02": (46000, 0, 1024, 1),
    "coast_rocks_03": (30000, 0, 1024, 1), "coast_rocks_05": (14000, 0, 1024, 1), "coast_land_rocks_02": (24000, 0, 1024, 1), "coast_land_rocks_03": (24000, 0, 1024, 1), "coast_land_rocks_04": (24000, 0, 1024, 1),
    "crystalline_iceplant": (0, 7000, 512, 1),
}
LEAF = ("leaf", "leaves", "twig", "flower")
SOLID_TWIGS = ("wild_rooibos_bush_twigs", "searsia_lucida_twigs")
COMP = {5120: "i1", 5121: "u1", 5122: "<i2", 5123: "<u2", 5125: "<u4", 5126: "<f4"}
WID = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}


def read(path):
    """→ список (материал, P, N, UV, I) в мировых координатах, glTF json."""
    d = open(path, "rb").read()
    if path.endswith(".glb"):
        n = struct.unpack("<I", d[12:16])[0]
        g = json.loads(d[20:20 + n]); bufs = [d[28 + n:]]
    else:
        g = json.loads(d); bufs = [open(os.path.join(os.path.dirname(path), b["uri"]), "rb").read() for b in g["buffers"]]

    def acc(i):
        a = g["accessors"][i]; v = g["bufferViews"][a["bufferView"]]
        dt = np.dtype(COMP[a["componentType"]]); w = WID[a["type"]]; st = v.get("byteStride") or dt.itemsize * w
        o = v.get("byteOffset", 0) + a.get("byteOffset", 0)
        raw = np.frombuffer(bufs[v["buffer"]], "u1", st * (a["count"] - 1) + dt.itemsize * w, o)
        x = np.lib.stride_tricks.as_strided(raw, (a["count"], dt.itemsize * w), (st, 1)).copy().view(dt).reshape(a["count"], w)
        return x

    def mat(n):
        if "matrix" in n:
            return np.array(n["matrix"], float).reshape(4, 4).T
        t, r, s = n.get("translation", (0, 0, 0)), n.get("rotation", (0, 0, 0, 1)), n.get("scale", (1, 1, 1))
        x, y, z, w = r
        R = np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)], [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)], [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])
        m = np.eye(4); m[:3, :3] = R * np.asarray(s); m[:3, 3] = t
        return m
    out = []

    def walk(i, M_):
        n = g["nodes"][i]; W = M_ @ mat(n)
        if "mesh" in n:
            for p in g["meshes"][n["mesh"]]["primitives"]:
                a = p["attributes"]; P = acc(a["POSITION"]).astype(float) @ W[:3, :3].T + W[:3, 3]
                N = acc(a["NORMAL"]).astype(float) @ np.linalg.inv(W[:3, :3]); N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-9)
                uv = acc(a["TEXCOORD_0"]).astype(float) if "TEXCOORD_0" in a else np.zeros((len(P), 2))
                I = acc(p["indices"]).reshape(-1, 3).astype(np.int64)
                if np.linalg.det(W[:3, :3]) < 0:
                    I = I[:, ::-1]
                out.append([p.get("material", 0), P, N, uv, I])
        for c in n.get("children", []):
            walk(c, W)
    for r in g["scenes"][g.get("scene", 0)]["nodes"]:
        walk(r, np.eye(4))
    return out, g


def glb(path, prims, mats, images=()):
    blob = bytearray(); views, accs = [], []

    def buf(b):
        while len(blob) % 4:
            blob.append(0)
        views.append({"buffer": 0, "byteOffset": len(blob), "byteLength": len(b)}); blob.extend(b)
        return len(views) - 1

    def acc(a, ct, ty, mm=False):
        r = {"bufferView": buf(a.tobytes()), "componentType": ct, "count": len(a), "type": ty}
        if mm:
            r["min"], r["max"] = a.min(0).tolist(), a.max(0).tolist()
        accs.append(r)
        return len(accs) - 1
    ps = []
    for m, P, N, U, I in prims:
        ps.append({"attributes": {"POSITION": acc(P.astype("<f4"), 5126, "VEC3", True), "NORMAL": acc(N.astype("<f4"), 5126, "VEC3"), "TEXCOORD_0": acc(U.astype("<f4"), 5126, "VEC2")},
                   "indices": acc(I.reshape(-1).astype("<u4"), 5125, "SCALAR"), "material": m})
    im = [{"bufferView": buf(b), "mimeType": t} for b, t in images]
    while len(blob) % 4:
        blob.append(0)
    g = {"asset": {"version": "2.0"}, "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"mesh": 0}], "meshes": [{"primitives": ps}], "materials": mats, "accessors": accs, "bufferViews": views, "buffers": [{"byteLength": len(blob)}]}
    if im:
        g.update(images=im, textures=[{"source": i, "sampler": 0} for i in range(len(im))], samplers=[{"magFilter": 9729, "minFilter": 9987}])
    js = json.dumps(g, separators=(",", ":")).encode(); js += b" " * (-len(js) % 4)
    with open(path, "wb") as f:
        f.write(struct.pack("<4sII", b"glTF", 2, 28 + len(js) + len(blob)) + struct.pack("<I4s", len(js), b"JSON") + js + struct.pack("<I4s", len(blob), b"BIN\0") + blob)


def prune(P, N, U, I, target, rng):
    """Оставить случайную долю листьев (связных кусков), оставшиеся увеличить."""
    if len(I) <= target:
        return P, N, U, I
    _, w = np.unique(np.round(P, 5), axis=0, return_inverse=True); w = w.reshape(-1)     # склейка по положению
    n = w.max() + 1; E = w[I]
    k, lab = connected_components(coo_matrix((np.ones(len(E) * 2), (E[:, [0, 1]].reshape(-1), E[:, [1, 2]].reshape(-1))), (n, n)), directed=False)
    vl = lab[w]; tl = vl[I[:, 0]]
    f = target / len(I); keep = rng.random(k) < f
    if k < 40:
        return P, N, U, I                                     # не россыпь листьев — упростит gltfpack
    T = keep[tl]; J = I[T]
    cnt = np.bincount(vl, minlength=k)[:, None]; ctr = np.stack([np.bincount(vl, P[:, i], k) for i in range(3)], 1) / np.maximum(cnt, 1)
    P = ctr[vl] + (P - ctr[vl]) * min(f ** -.5, 3.0 if f < .1 else 2.0)
    u, inv = np.unique(J.reshape(-1), return_inverse=True)
    return P[u], N[u], U[u], inv.reshape(-1, 3)


def pack(tool, prim, target, tmp, aggressive):
    m, P, N, U, I = prim
    if len(I) <= target * 1.05:
        return prim
    a, b = os.path.join(tmp, "a.glb"), os.path.join(tmp, "b.glb")
    glb(a, [(0, P, N, U, I)], [{"name": "x"}])
    for se in (1, .3, .1, .04, .015):                               # большая допустимая ошибка иногда схлопывает сетку целиком
        subprocess.run([tool, "-i", a, "-o", b, "-si", f"{target / len(I):.5f}", "-noq", "-kv", "-se", str(se)] + (["-sa"] if aggressive else []), check=True, capture_output=True)
        d = open(b, "rb").read()
        q = read(b)[0] if json.loads(d[20:20 + struct.unpack("<I", d[12:16])[0]]).get("nodes") else []
        if sum(len(x[4]) for x in q) > target * .3:
            break
    else:
        P, N, U, I = prune(P, N, U, I, target * 5, np.random.default_rng(1))
        return pack(tool, [m, P, N, U, I], target, tmp, False) if aggressive else [m, P, N, U, I]
    r = [m] + [np.concatenate([x[k] for x in q]) for k in (1, 2, 3)]
    o, I = 0, []
    for x in q:
        I.append(x[4] + o); o += len(x[1])
    return r + [np.concatenate(I)]


def job(a):
    name, cache, tool, out = a
    solid, leafy, tex, scale = M[name]
    d = os.path.join(cache, "models", name); rng = np.random.default_rng(5)
    prims, g = read(os.path.join(d, name + ".gltf"))
    by = {}
    for m, P, N, U, I in prims:
        by.setdefault(m, []).append((P, N, U, I))
    alpha = [os.path.join(d, "alpha", f) for f in os.listdir(os.path.join(d, "alpha"))] if os.path.isdir(os.path.join(d, "alpha")) else []
    mats, images, res, n0 = [], [], [], 0
    gm = g["materials"]
    isleaf = {m: bool(alpha) and ((any(k in gm[m]["name"][len(name):].lower() for k in LEAF) and gm[m]["name"] not in SOLID_TWIGS) or len(by) == 1) for m in by}
    tot = {k: sum(sum(len(x[3]) for x in by[m]) for m in by if isleaf[m] == k) for k in (True, False)}
    cacheimg = {}

    def image(ref, al=None, kind="c"):
        if ref is None:
            return None
        src = g["images"][g["textures"][ref["index"]]["source"]]["uri"]
        key = (src, al, kind)
        if key not in cacheimg:
            im = Image.open(os.path.join(d, src)).convert("RGB")
            im = im.resize((tex, tex), Image.LANCZOS) if im.width != tex else im
            if al:
                A = np.asarray(Image.open(al)).astype(float); A = A[..., 0] if A.ndim == 3 else A
                A = Image.fromarray((A / A.max() * 255).astype("u1")).resize((tex, tex), Image.LANCZOS)
                c = np.asarray(im).astype(float); w = np.asarray(A).astype(float)[..., None] / 255
                mean = (c * w).sum((0, 1)) / max(w.sum(), 1); c = c * w + mean * (1 - w)        # поля того же цвета — без каймы вдали
                im = Image.fromarray(np.concatenate([c, w * 255], 2).round().astype("u1"), "RGBA")
            b = io.BytesIO(); im.save(b, "WEBP", quality=86 if kind == "c" else 90, method=5)
            cacheimg[key] = len(images); images.append((b.getvalue(), "image/webp"))
        return {"index": cacheimg[key]}
    with tempfile.TemporaryDirectory() as tmp:
        for m, L in by.items():
            o = 0; I = []
            for x in L:
                I.append(x[3] + o); o += len(x[0])
            P, N, U = [np.concatenate([x[k] for x in L]) for k in range(3)]; I = np.concatenate(I)
            n0 += len(I); mt = gm[m]; pb = mt["pbrMetallicRoughness"]
            tr = pb["baseColorTexture"].get("extensions", {}).get("KHR_texture_transform")
            if tr:
                U = U * tr.get("scale", (1, 1)) + tr.get("offset", (0, 0))
            leaf = isleaf[m]; budget = max((leafy if leaf else solid) * len(I) / max(tot[leaf], 1), 60)
            if leaf:
                P, N, U, I = prune(P, N, U, I, budget, rng)
            pr = pack(tool, [len(mats), P * scale, N, U, I], budget, tmp, not leaf and len(by) > 1)
            res.append(pr)
            q = {"name": name + ("_foliage" if leaf else "_part"), "pbrMetallicRoughness": {"baseColorTexture": image(pb.get("baseColorTexture"), alpha[0] if leaf else None), "metallicFactor": 0., "roughnessFactor": 1.}, "doubleSided": leaf}
            nt, ar = image(mt.get("normalTexture"), kind="n"), image(pb.get("metallicRoughnessTexture"), kind="n")
            if nt:
                q["normalTexture"] = nt
            if ar:
                q["pbrMetallicRoughness"]["metallicRoughnessTexture"] = ar; q["occlusionTexture"] = ar
            if leaf:
                q["alphaMode"], q["alphaCutoff"] = "MASK", .4
            mats.append(q)
    lo = min(p[1][:, 1].min() for p in res)
    p = os.path.join(out, name + ".glb"); glb(p, res, mats, images)
    n1 = sum(len(x[4]) for x in res); hi = max(x[1][:, 1].max() for x in res)
    return f"{name:26s} {n0:8d} → {n1:6d} тр. {os.path.getsize(p) / 1e6:5.2f} МБ  y {lo:.2f}…{hi:.2f}"


if __name__ == "__main__":
    cache, tool, out = sys.argv[1:4]
    os.makedirs(out, exist_ok=True)
    ids = sys.argv[4:] or sorted(M, key=lambda n: -os.path.getsize(os.path.join(cache, "models", n, n + ".bin")) if os.path.exists(os.path.join(cache, "models", n, n + ".bin")) else 0)
    with mp.Pool(4) as p:
        for r in p.imap_unordered(job, [(n, cache, tool, out) for n in ids]):
            print(r, flush=True)
