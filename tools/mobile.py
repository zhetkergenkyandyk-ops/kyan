#!/usr/bin/env python3
"""Лёгкая копия игры для телефона: те же карты, птицы и правила, но картинки мельче.

python3 tools/mobile.py <игра> <куда>          — куда: новая или пустая папка
Дальше: quanta --apk <куда> libquanta.so игра.apk --label "Битва стай" --package com.quanta.bitvastay --cfg tools/android.cfg
"""
import io, json, os, shutil, struct, sys
from concurrent.futures import ProcessPoolExecutor
import numpy as np
from PIL import Image

GROUND, GROUND_N, MODEL, BIRD = 640, 512, 512, 1024      # сторона картинок: земля, её рельеф, модели, цвет птиц


def fit(im, n):
    k = n / max(im.size)
    return im if k >= 1 else im.resize((max(1, round(im.width * k)), max(1, round(im.height * k))), Image.LANCZOS)


def enc(im, q, fmt):
    o = io.BytesIO()
    if fmt == "WEBP":
        im.save(o, "WEBP", quality=q, method=6, alpha_quality=90, exact=True)
    elif fmt == "PNG":
        im.save(o, "PNG", optimize=True)
    else:
        im.convert("RGB").save(o, "JPEG", quality=q, subsampling=0)
    return o.getvalue()


def colour(j):
    """Номера картинок с цветом (остальные — рельеф и шероховатость, им хватает меньшего размера)."""
    def img(t):
        t = j["textures"][t["index"]]; return t.get("source", t.get("extensions", {}).get("EXT_texture_webp", {}).get("source"))
    return {img(m["pbrMetallicRoughness"]["baseColorTexture"]) for m in j.get("materials", []) if "baseColorTexture" in m.get("pbrMetallicRoughness", {})}


DT = {5120: "<i1", 5121: "<u1", 5122: "<i2", 5123: "<u2", 5125: "<u4", 5126: "<f4"}; NC = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


def pack(j, b, o):
    """Числа короче: номера вершин и развёртка — 16 бит, нормали, веса и цвет — 8 бит. {номер вида: (байты, шаг)}"""
    use = {}; A, V = j["accessors"], j["bufferViews"]; cnt = {}
    for a in A:
        if "bufferView" in a:
            cnt[a["bufferView"]] = cnt.get(a["bufferView"], 0) + 1
    for m in j.get("meshes", []):
        for p in m["primitives"]:
            for k, a in p["attributes"].items():
                use.setdefault(a, k)
            if "indices" in p:
                use[p["indices"]] = "I"
    out = {}
    for i, k in use.items():
        a = A[i]; v = V[a["bufferView"]]; n = NC[a["type"]]; t = np.dtype(DT[a["componentType"]])
        if "sparse" in a or cnt[a["bufferView"]] != 1 or v.get("byteStride", n * t.itemsize) != n * t.itemsize:
            continue
        x = np.frombuffer(b, t, a["count"] * n, o + v.get("byteOffset", 0) + a.get("byteOffset", 0)).reshape(-1, n); st = 0
        if k == "I" and t.itemsize == 4 and x.size and x.max() < 65535:
            x, ct, nm = x.astype("<u2"), 5123, False
        elif k == "NORMAL" and t.kind == "f":
            x = np.pad(np.rint(np.clip(x, -1, 1) * 127).astype("<i1"), ((0, 0), (0, 1))); ct, nm, st = 5120, True, 4
        elif k == "TEXCOORD_0" and t.kind == "f" and x.size and x.min() >= 0 and x.max() <= 1:
            x, ct, nm = np.rint(x * 65535).astype("<u2"), 5123, True
        elif k == "WEIGHTS_0" and t.kind == "f":
            w = x / np.maximum(x.sum(1, keepdims=True), 1e-9); q = np.floor(w * 255).astype(int); r = 255 - q.sum(1); q[np.arange(len(q)), w.argmax(1)] += r; x, ct, nm = q.astype("<u1"), 5121, True
        elif k == "JOINTS_0" and t.itemsize == 2 and x.size and x.max() < 256:
            x, ct, nm = x.astype("<u1"), 5121, False
        elif k == "COLOR_0" and t.kind == "f" and x.min() >= 0 and x.max() <= 1:
            x = np.rint(x * 255).astype("<u1"); x = np.pad(x, ((0, 0), (0, 4 - n)), constant_values=255); a["type"] = "VEC4"; ct, nm = 5121, True
        else:
            continue
        a["componentType"] = ct; a.pop("byteOffset", 0); a.pop("min", 0); a.pop("max", 0); out[a["bufferView"]] = (x.tobytes(), st)
        if nm:
            a["normalized"] = True
    return out


def glb(src, dst, big):
    b = open(src, "rb").read(); n = struct.unpack_from("<I", b, 12)[0]; j = json.loads(b[20:20 + n]); o = 28 + n; Q = pack(j, b, o) if j.get("meshes") else {}; blob = bytearray(); views = j.get("bufferViews", []); col = colour(j) if j.get("images") else set(); new = {}
    for k, im in enumerate(j.get("images", [])):
        v = views[im["bufferView"]]; d = b[o + v.get("byteOffset", 0):][:v["byteLength"]]; p = Image.open(io.BytesIO(d)); t = fit(p, big if k in col else MODEL)
        if t is not p or p.format == "PNG":
            f = "WEBP" if p.mode == "RGBA" or p.format == "WEBP" else "JPEG"; e = enc(t, 82, f)
            if len(e) < len(d) or t is not p:
                d = e; im["mimeType"] = "image/" + f.lower()
        new[im["bufferView"]] = d
    for k, v in enumerate(views):
        if k in Q:
            new[k] = Q[k][0]; v.pop("byteStride", 0)
            if Q[k][1]:
                v["byteStride"] = Q[k][1]
        d = new.get(k, None) or b[o + v.get("byteOffset", 0):][:v["byteLength"]]; blob.extend(b"\0" * (-len(blob) % 4)); v["byteOffset"] = len(blob); v["byteLength"] = len(d); blob.extend(d)
    blob.extend(b"\0" * (-len(blob) % 4)); j["buffers"] = [{"byteLength": len(blob)}]; s = json.dumps(j, separators=(",", ":")).encode(); s += b" " * (-len(s) % 4)
    with open(dst, "wb") as f:
        f.write(struct.pack("<4sII", b"glTF", 2, 28 + len(s) + len(blob)) + struct.pack("<I4s", len(s), b"JSON") + s + struct.pack("<I4s", len(blob), b"BIN\0") + blob)


def one(a):
    src, dst, rel = a; os.makedirs(os.path.dirname(dst), exist_ok=True)
    if rel.endswith(".glb"):
        glb(src, dst, BIRD if rel.startswith("assets/birds/") and not rel.endswith("_lo.glb") else MODEL)
    elif rel.startswith("assets/ground/"):
        im = Image.open(src); png = rel.endswith(".png"); open(dst, "wb").write(enc(fit(im, GROUND if png else GROUND_N), 90, "PNG" if png else "JPEG"))
    elif rel == "project.quanta":
        s = open(src, encoding="utf8").read(); s = s.replace("\nquality = 2\n", "\nquality = 0\n").replace("render_scale = 1.0\n", "render_scale = 0.67\n", 1).replace("textures/anisotropy = 8", "textures/anisotropy = 2"); open(dst, "w", encoding="utf8").write(s)
    else:
        shutil.copyfile(src, dst)
    return rel.split("/")[0] + "/" + (rel.split("/")[1] if rel.count("/") > 1 else ""), os.path.getsize(src), os.path.getsize(dst)


def main():
    src, dst = map(os.path.abspath, sys.argv[1:3])
    if os.path.isdir(dst) and os.listdir(dst):
        sys.exit(f"папка не пуста: {dst}")
    L = []
    for r, ds, fs in os.walk(src):
        ds[:] = [d for d in ds if not d.startswith(".")]
        for f in fs:
            p = os.path.join(r, f); rel = os.path.relpath(p, src).replace(os.sep, "/")
            if not f.endswith(".md") and f != "autotest.lua":
                L.append((p, os.path.join(dst, rel), rel))
    T = {}
    with ProcessPoolExecutor() as ex:
        for k, a, b in ex.map(one, L, chunksize=4):
            t = T.setdefault(k, [0, 0]); t[0] += a; t[1] += b
    for k, (a, b) in sorted(T.items(), key=lambda x: -x[1][1]):
        print(f"{k:22} {a / 1e6:7.1f} → {b / 1e6:6.1f} МБ")
    shutil.copyfile(os.path.join(os.path.dirname(os.path.abspath(__file__)), "icon.png"), os.path.join(dst, "icon.png"))
    print(f"{'всего':22} {sum(a for a, _ in T.values()) / 1e6:7.1f} → {sum(b for _, b in T.values()) / 1e6:6.1f} МБ")


if __name__ == "__main__":
    main()
