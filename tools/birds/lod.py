# Лёгкие модели птиц для дальних планов, стай и мелочи: <имя>_lo.glb — те же кости и анимации, в 5–8 раз меньше треугольников, текстуры 512.
# python3 tools/birds/lod.py libmo.so [имя …]   libmo.so — meshoptimizer, собранный из исходников движка.
import sys, os, io, json, struct, ctypes
import numpy as np
from PIL import Image
D = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../game/assets/birds"); TARGET, TEX = 3200, 512
CT = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}; NC = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}
L = ctypes.CDLL(os.path.abspath(sys.argv[1])); L.simp.restype = ctypes.c_size_t; fp = ctypes.POINTER(ctypes.c_float); up = ctypes.POINTER(ctypes.c_uint)
L.simp.argtypes = [up, up, ctypes.c_size_t, fp, ctypes.c_size_t, fp, fp, ctypes.c_size_t, ctypes.c_size_t, fp]

def lod(name):
    b = open(f"{D}/{name}.glb", "rb").read(); n = struct.unpack("<I", b[12:16])[0]; j = json.loads(b[20:20 + n]); B = b[28 + n:]
    def acc(i):
        a = j["accessors"][i]; v = j["bufferViews"][a["bufferView"]]; t = np.dtype(CT[a["componentType"]]); c = NC[a["type"]]; off = v.get("byteOffset", 0) + a.get("byteOffset", 0); st = v.get("byteStride") or t.itemsize * c
        return np.ndarray((a["count"], c), t, B, off, (st, t.itemsize)).copy()
    new = {}; total0 = sum(j["accessors"][p["indices"]]["count"] for m in j["meshes"] for p in m["primitives"]) // 3; total1 = 0
    for m in j["meshes"]:
        for p in m["primitives"]:
            I = acc(p["indices"]).astype(np.uint32).ravel(); P = acc(p["attributes"]["POSITION"]).astype(np.float32); A = {k: acc(v) for k, v in p["attributes"].items()}
            at = np.hstack([A["NORMAL"].astype(np.float32), A["TEXCOORD_0"].astype(np.float32)]).astype(np.float32).copy(); w = np.array([.35, .35, .35, .8, .8], np.float32); P = np.ascontiguousarray(P); out = np.zeros_like(I); e = ctypes.c_float()
            want = max(60, int(len(I) / 3 * TARGET / total0)) * 3
            k = L.simp(out.ctypes.data_as(up), I.ctypes.data_as(up), len(I), P.ctypes.data_as(fp), len(P), at.ctypes.data_as(fp), w.ctypes.data_as(fp), 5, want, ctypes.byref(e)) if len(I) > want else 0
            I = out[:k].copy() if k else I; total1 += len(I) // 3
            used, inv = np.unique(I, return_inverse=True); new[p["indices"]] = inv.astype(np.uint32).reshape(-1, 1)
            for key, i in p["attributes"].items(): new[i] = A[key][used]
    img = {im["bufferView"]: im for im in j.get("images", [])}; out = bytearray(); views = []; remap = {}
    def view(data, **kw): 
        while len(out) % 4: out.append(0)
        views.append(dict(buffer=0, byteOffset=len(out), byteLength=len(data), **kw)); out.extend(data); return len(views) - 1
    for i, a in enumerate(j["accessors"]):
        x = new.get(i); x = acc(i) if x is None else x; a.pop("byteOffset", None); a["count"] = len(x)
        if i in new and a["type"] == "SCALAR": a["componentType"] = 5125
        a["bufferView"] = view(np.ascontiguousarray(x).tobytes())
        if "min" in a and i in new: a["min"], a["max"] = x.min(0).tolist(), x.max(0).tolist()
    for v, im in img.items():
        q = j["bufferViews"][v]; o = q.get("byteOffset", 0); pic = Image.open(io.BytesIO(B[o:o + q["byteLength"]])); pic = pic.convert("RGBA" if "A" in pic.getbands() else "RGB")
        if max(pic.size) > TEX: pic = pic.resize((max(1, pic.width * TEX // max(pic.size)), max(1, pic.height * TEX // max(pic.size))), Image.LANCZOS)
        f = io.BytesIO(); pic.save(f, "PNG" if pic.mode == "RGBA" else "JPEG", quality=90); im["bufferView"] = view(f.getvalue()); im["mimeType"] = "image/png" if pic.mode == "RGBA" else "image/jpeg"
    j["bufferViews"] = views; j["buffers"] = [{"byteLength": len(out)}]; s = json.dumps(j, ensure_ascii=False, separators=(",", ":")).encode(); s += b" " * (-len(s) % 4)
    while len(out) % 4: out.append(0)
    f = f"{D}/{name}_lo.glb"; open(f, "wb").write(struct.pack("<4sII", b"glTF", 2, 28 + len(s) + len(out)) + struct.pack("<I4s", len(s), b"JSON") + s + struct.pack("<I4s", len(out), b"BIN\0") + out); print(f"{name}: {total0} → {total1} треугольников, {os.path.getsize(f) // 1024} КБ")

for n in sys.argv[2:] or sorted(f[:-4] for f in os.listdir(D) if f.endswith(".glb") and not f.endswith("_lo.glb") and f != "argentavis.glb"): lod(n)
