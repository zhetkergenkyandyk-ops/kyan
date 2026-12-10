#!/usr/bin/env python3
"""Оптимизация сверхплотных деревьев Poly Haven под реальное время.

Каждый вариант дерева (узел glTF) сохраняется отдельным .gltf; примитивы листвы/хвои
прореживаются целыми связными компонентами (веточками), чтобы крона не дырявилась
отдельными треугольниками. Текстуры остаются общими (ссылки на ../<id>/textures).

thin_tree.py <папка_модели> <макс_треугольников_на_примитив>
"""
import json, os, sys
import numpy as np
from scipy import sparse
from scipy.sparse.csgraph import connected_components

COMP = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
NCOMP = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}


def read_acc(g, binb, ai):
    a = g["accessors"][ai]
    bv = g["bufferViews"][a["bufferView"]]
    dt = COMP[a["componentType"]]
    n = NCOMP[a["type"]]
    off = bv.get("byteOffset", 0) + a.get("byteOffset", 0)
    stride = bv.get("byteStride", 0)
    item = np.dtype(dt).itemsize * n
    if stride and stride != item:
        raw = np.frombuffer(binb, np.uint8, count=stride * a["count"], offset=off).reshape(a["count"], stride)
        return raw[:, :item].copy().view(dt).reshape(a["count"], n)
    arr = np.frombuffer(binb, dt, count=a["count"] * n, offset=off)
    return arr.reshape(a["count"], n) if n > 1 else arr.copy()


def main(folder, maxtri):
    mid = os.path.basename(folder.rstrip("/"))
    g = json.load(open(os.path.join(folder, mid + ".gltf")))
    binb = open(os.path.join(folder, g["buffers"][0]["uri"]), "rb").read()
    rng = np.random.default_rng(7)
    for ni, node in enumerate(g["nodes"]):
        if "mesh" not in node:
            continue
        mesh = g["meshes"][node["mesh"]]
        out = {"asset": g["asset"], "scene": 0, "scenes": [{"nodes": [0]}],
               "nodes": [{"mesh": 0, "name": node.get("name", "tree")}],
               "meshes": [{"primitives": []}], "materials": [], "textures": g.get("textures", []),
               "images": [dict(im, uri="../" + mid + "/" + im["uri"]) for im in g.get("images", [])],
               "samplers": g.get("samplers", []), "accessors": [], "bufferViews": [], "buffers": []}
        for k in ("rotation", "scale", "translation", "matrix"):
            if k in node:
                out["nodes"][0][k] = node[k]
        chunks = []
        off = 0
        matmap = {}

        def add(arr, comp, typ, target, mm=False):
            nonlocal off
            arr = np.ascontiguousarray(arr)
            b = arr.tobytes()
            b += b"\0" * ((4 - len(b) % 4) % 4)
            out["bufferViews"].append({"buffer": 0, "byteOffset": off, "byteLength": len(b), "target": target})
            chunks.append(b)
            off += len(b)
            acc = {"bufferView": len(out["bufferViews"]) - 1, "componentType": comp, "count": int(arr.shape[0]),
                   "type": typ}
            if mm:
                acc["min"] = arr.min(0).tolist()
                acc["max"] = arr.max(0).tolist()
            out["accessors"].append(acc)
            return len(out["accessors"]) - 1

        total = 0
        for p in mesh["primitives"]:
            idx = read_acc(g, binb, p["indices"]).astype(np.int64).reshape(-1, 3)
            attrs = {k: read_acc(g, binb, v) for k, v in p["attributes"].items()}
            nv = len(attrs["POSITION"])
            if len(idx) > maxtri:
                # связные компоненты по общим вершинам
                rows = np.concatenate([idx[:, 0], idx[:, 1]])
                cols = np.concatenate([idx[:, 1], idx[:, 2]])
                A = sparse.coo_matrix((np.ones(len(rows), np.int8), (rows, cols)), shape=(nv, nv))
                nc, lab = connected_components(A, directed=False)
                keep_ratio = maxtri / len(idx)
                keepc = rng.random(nc) < keep_ratio
                idx = idx[keepc[lab[idx[:, 0]]]]
            used = np.unique(idx)
            remap = -np.ones(nv, np.int64)
            remap[used] = np.arange(len(used))
            idx2 = remap[idx].astype(np.uint32).ravel()
            na = {}
            for k, arr in attrs.items():
                a2 = arr[used].astype(np.float32)
                typ = {1: "SCALAR", 2: "VEC2", 3: "VEC3", 4: "VEC4"}[a2.shape[1] if a2.ndim > 1 else 1]
                na[k] = add(a2, 5126, typ, 34962, mm=(k == "POSITION"))
            ia = add(idx2, 5125, "SCALAR", 34963)
            m = p.get("material")
            if m is not None and m not in matmap:
                out["materials"].append(g["materials"][m])
                matmap[m] = len(out["materials"]) - 1
            prim = {"attributes": na, "indices": ia}
            if m is not None:
                prim["material"] = matmap[m]
            out["meshes"][0]["primitives"].append(prim)
            total += len(idx2) // 3
        variant = chr(ord("a") + ni)
        name = f"{mid}_{variant}"
        od = os.path.join(os.path.dirname(folder.rstrip("/")), name)
        os.makedirs(od, exist_ok=True)
        out["buffers"] = [{"uri": name + ".bin", "byteLength": off}]
        open(os.path.join(od, name + ".bin"), "wb").write(b"".join(chunks))
        json.dump(out, open(os.path.join(od, name + ".gltf"), "w"))
        print(name, total, "треугольников", round(off / 1e6, 1), "МБ")


if __name__ == "__main__":
    main(sys.argv[1], int(sys.argv[2]))
