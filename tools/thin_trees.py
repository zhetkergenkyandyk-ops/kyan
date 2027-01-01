# Облегчает растения: у моделей Poly Haven каждый лист — карточка из 20–60 треугольников, и движок вдали такую крону не упрощает.
# meshoptimizer упрощает сами карточки и стволы; третье число (меньше 1) ещё и оставляет лишь часть карточек, увеличив их.
# python3 tools/thin_trees.py libmo.so имя=листья[:ствол[:карточек]] …  (доли от исходного)      libmo.so — как в tools/birds/lod.py. Второй раз к той же модели не применять.
import sys, os, json, struct, ctypes
import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
D = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../game/assets/nature"); CT = {5121: np.uint8, 5123: np.uint16, 5125: np.uint32, 5126: np.float32, 5120: np.int8, 5122: np.int16}; NC = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}
L = ctypes.CDLL(os.path.abspath(sys.argv[1])); L.simp.restype = ctypes.c_size_t; fp = ctypes.POINTER(ctypes.c_float); up = ctypes.POINTER(ctypes.c_uint)
L.simp.argtypes = [up, up, ctypes.c_size_t, fp, ctypes.c_size_t, fp, fp, ctypes.c_size_t, ctypes.c_size_t, fp]

def run(name, leaf, bark, cards=1, info=False):
    b = open(f"{D}/{name}.glb", "rb").read(); n = struct.unpack("<I", b[12:16])[0]; j = json.loads(b[20:20 + n]); B = b[28 + n:]; new = {}; rep = []
    def acc(i):
        a = j["accessors"][i]; v = j["bufferViews"][a["bufferView"]]; t = np.dtype(CT[a["componentType"]]); c = NC[a["type"]]; st = v.get("byteStride") or t.itemsize * c
        return np.ndarray((a["count"], c), t, B, v.get("byteOffset", 0) + a.get("byteOffset", 0), (st, t.itemsize)).copy()
    for m in j["meshes"]:
        for p in m["primitives"]:
            I = acc(p["indices"]).astype(np.int64).ravel(); A = {k: acc(v) for k, v in p["attributes"].items()}; P = A["POSITION"].astype(np.float32); T = I.reshape(-1, 3); mat = j["materials"][p["material"]]; cut = mat.get("alphaMode", "OPAQUE") != "OPAQUE"
            _, w = np.unique(np.round(P, 5), axis=0, return_inverse=True); w = w.ravel(); e = np.vstack([T[:, :2], T[:, 1:]]); nc, lab = connected_components(coo_matrix((np.ones(len(e)), (w[e[:, 0]], w[e[:, 1]])), shape=(w.max() + 1,) * 2), directed=False); tl = lab[w[T[:, 0]]]; parts = len(np.unique(tl))
            rep.append(f"{mat.get('name')}{' (вырез)' if cut else ''}: {len(T)} тр., кусков {parts}, {len(T) / parts:.0f} на кусок")
            if info: continue
            if cut and parts > 60 and cards < 1:
                rng = np.random.default_rng(5); ids = np.unique(tl); keep = np.zeros(tl.max() + 1, bool); keep[rng.permutation(ids)[:max(40, int(parts * cards))]] = True; T = T[keep[tl]]; vl = lab[w]
                C = np.zeros((lab.max() + 1, 3)); N = np.bincount(vl, minlength=lab.max() + 1); [np.add.at(C[:, k], vl, P[:, k]) for k in range(3)]; C /= np.maximum(N, 1)[:, None]; P = (C[vl] + (P - C[vl]) * cards ** -.42).astype(np.float32); A["POSITION"] = P; I = T.ravel()
            want = leaf if cut else bark
            if want < 1 and len(T) > 400:
                at = np.hstack([A["NORMAL"].astype(np.float32), A["TEXCOORD_0"].astype(np.float32)]).astype(np.float32).copy(); ww = np.array([.1, .1, .1, .5, .5] if cut else [.3, .3, .3, .5, .5], np.float32); i0 = I.astype(np.uint32); out = np.zeros_like(i0); er = ctypes.c_float(); P = np.ascontiguousarray(P)
                k = L.simp(out.ctypes.data_as(up), i0.ctypes.data_as(up), len(i0), P.ctypes.data_as(fp), len(P), at.ctypes.data_as(fp), ww.ctypes.data_as(fp), 5, int(len(T) * want) * 3, ctypes.byref(er)); I = out[:k].astype(np.int64)
            used, inv = np.unique(I, return_inverse=True); new[p["indices"]] = inv.astype(np.uint32).reshape(-1, 1); rep[-1] += f" → {len(I) // 3}"
            for key, i in p["attributes"].items(): new[i] = A[key][used]
    if info: print(name, "|", " | ".join(rep)); return
    img = {im["bufferView"] for im in j.get("images", [])}; out = bytearray(); views = []
    def view(data):
        while len(out) % 4: out.append(0)
        views.append(dict(buffer=0, byteOffset=len(out), byteLength=len(data))); out.extend(data); return len(views) - 1
    for i, a in enumerate(j["accessors"]):
        x = new[i] if i in new else acc(i); a.pop("byteOffset", None); a["count"] = len(x)
        if i in new and a["type"] == "SCALAR": a["componentType"] = 5125
        a["bufferView"] = view(np.ascontiguousarray(x).tobytes())
        if "min" in a: a["min"], a["max"] = x.min(0).tolist(), x.max(0).tolist()
    for im in j.get("images", []): q = j["bufferViews"][im["bufferView"]]; o = q.get("byteOffset", 0); im["bufferView"] = view(B[o:o + q["byteLength"]])
    j["bufferViews"] = views; j["buffers"] = [{"byteLength": len(out)}]; s = json.dumps(j, ensure_ascii=False, separators=(",", ":")).encode(); s += b" " * (-len(s) % 4)
    while len(out) % 4: out.append(0)
    open(f"{D}/{name}.glb", "wb").write(struct.pack("<4sII", b"glTF", 2, 28 + len(s) + len(out)) + struct.pack("<I4s", len(s), b"JSON") + s + struct.pack("<I4s", len(out), b"BIN\0") + out); print(name, "|", " | ".join(rep))

for q in sys.argv[2:]:
    k, _, v = q.partition("="); z = [float(x) for x in v.split(":") if x] + [1, 1, 1]; run(k, z[0], z[1], z[2], not v)
