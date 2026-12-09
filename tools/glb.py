"""Минимальный писатель glTF 2.0 (.glb) для сгенерированных мешей.

Каждый примитив: позиции, нормали, (опционально) UV и индексы + свой материал.
"""
import json, struct
import numpy as np


def _pad(b, ch=b"\x00"):
    return b + ch * ((4 - len(b) % 4) % 4)


def write_glb(path, primitives, name="mesh"):
    """primitives: список dict(pos=(N,3), nrm=(N,3), idx=(M,), uv=(N,2)|None,
    color=(r,g,b,a), rough=float, metal=float, emissive=(r,g,b)|None,
    tex=str|None (путь к картинке base color, будет встроена), name=str)"""
    bin_chunks = []
    offset = 0
    buffer_views, accessors, materials, meshes_prims, images, textures = [], [], [], [], [], []

    def add_view(data, target=None):
        nonlocal offset
        data = _pad(data)
        bv = {"buffer": 0, "byteOffset": offset, "byteLength": len(data)}
        if target:
            bv["target"] = target
        buffer_views.append(bv)
        bin_chunks.append(data)
        offset += len(data)
        return len(buffer_views) - 1

    def add_acc(arr, comp, typ, target, minmax=False):
        arr = np.ascontiguousarray(arr)
        view = add_view(arr.tobytes(), target)
        acc = {"bufferView": view, "componentType": comp, "count": int(arr.shape[0]), "type": typ}
        if minmax:
            acc["min"] = [float(x) for x in arr.min(axis=0)]
            acc["max"] = [float(x) for x in arr.max(axis=0)]
        accessors.append(acc)
        return len(accessors) - 1

    tex_cache = {}
    for p in primitives:
        pos = np.asarray(p["pos"], np.float32)
        nrm = np.asarray(p["nrm"], np.float32)
        idx = np.asarray(p["idx"], np.uint32)
        if len(idx) == 0:
            continue
        attrs = {
            "POSITION": add_acc(pos, 5126, "VEC3", 34962, True),
            "NORMAL": add_acc(nrm, 5126, "VEC3", 34962),
        }
        if p.get("uv") is not None:
            attrs["TEXCOORD_0"] = add_acc(np.asarray(p["uv"], np.float32), 5126, "VEC2", 34962)
        ia = add_acc(idx, 5125, "SCALAR", 34963)
        mat = {
            "name": p.get("name", "mat"),
            "pbrMetallicRoughness": {
                "baseColorFactor": [float(c) for c in p.get("color", (1, 1, 1, 1))],
                "metallicFactor": float(p.get("metal", 0.0)),
                "roughnessFactor": float(p.get("rough", 0.6)),
            },
        }
        if p.get("emissive") is not None:
            mat["emissiveFactor"] = [float(c) for c in p["emissive"]]
        if p.get("tex"):
            t = p["tex"]
            if t not in tex_cache:
                data = open(t, "rb").read()
                view = add_view(data)
                mime = "image/png" if t.endswith(".png") else "image/jpeg"
                images.append({"bufferView": view, "mimeType": mime})
                textures.append({"source": len(images) - 1})
                tex_cache[t] = len(textures) - 1
            mat["pbrMetallicRoughness"]["baseColorTexture"] = {"index": tex_cache[t]}
        if p.get("double"):
            mat["doubleSided"] = True
        materials.append(mat)
        meshes_prims.append({"attributes": attrs, "indices": ia, "material": len(materials) - 1})

    gltf = {
        "asset": {"version": "2.0", "generator": "shadow-protocol-tools"},
        "scene": 0,
        "scenes": [{"nodes": [0]}],
        "nodes": [{"mesh": 0, "name": name}],
        "meshes": [{"name": name, "primitives": meshes_prims}],
        "materials": materials,
        "accessors": accessors,
        "bufferViews": buffer_views,
        "buffers": [{"byteLength": offset}],
    }
    if images:
        gltf["images"] = images
        gltf["textures"] = textures
        gltf["samplers"] = [{"magFilter": 9729, "minFilter": 9987}]
        for t in textures:
            t["sampler"] = 0
    js = _pad(json.dumps(gltf, separators=(",", ":")).encode(), b" ")
    binary = b"".join(bin_chunks)
    total = 12 + 8 + len(js) + 8 + len(binary)
    with open(path, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, total))
        f.write(struct.pack("<II", len(js), 0x4E4F534A))
        f.write(js)
        f.write(struct.pack("<II", len(binary), 0x004E4942))
        f.write(binary)


def smooth_normals(pos, tris):
    n = np.zeros_like(pos)
    a, b, c = pos[tris[:, 0]], pos[tris[:, 1]], pos[tris[:, 2]]
    fn = np.cross(b - a, c - a)
    for k in range(3):
        np.add.at(n, tris[:, k], fn)
    l = np.linalg.norm(n, axis=1, keepdims=True)
    l[l == 0] = 1
    return n / l
