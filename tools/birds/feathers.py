#!/usr/bin/env python3
"""python3 tools/birds/feathers.py <папка со старыми glb> <папка для новых> [виды…] — маховые, рулевые и кроющие перья отдельными деталями.

У моделей с гладким крылом кромка без перьев выглядит игрушечной. Здесь крыло утончается к задней кромке, а по ней (и вокруг хвоста)
раскладываются настоящие перья: по два слоя, сверху и снизу. Цвет каждого пера снят с самого крыла в том месте, откуда оно растёт, кости — те же.
"""
import io
import json
import math
import multiprocessing as mp
import os
import struct
import sys

import numpy as np
from PIL import Image
from scipy.ndimage import distance_transform_edt, gaussian_filter, gaussian_filter1d

CT = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
NC = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}
# вид: (выступ маховых второго порядка, выступ первостепенных — в долях хорды, пальцы 0..1, толщина крыла, рулевые: выступ, 0 — хвост не трогать)
BIRDS = dict(
    barn_owl=(.10, .16, .35, .7, .14), eagle_owl=(.10, .24, .7, .7, .14), snowy_owl=(.12, .24, .6, .55, .14), scarlet_macaw=(.16, .24, .55, .5, .10), raven=(.12, .32, .9, .7, .12), magpie=(.10, .22, .6, .7, .0),
    jay=(.12, .18, .5, .7, .12), kingfisher=(.10, .14, .3, .7, .14), puffin=(.07, .10, .15, .7, .16), pelican=(.14, .24, .8, .7, .14), mute_swan=(.14, .20, .5, .6, .14), lyrebird=(.10, .16, .3, .8, .0), peacock=(.14, .20, .4, .7, .0),
    toco_toucan=(.12, .18, .5, .7, .0), sparrow=(.12, .18, .4, .7, .14), starling=(.12, .16, .25, .7, .14), woodpecker=(.12, .20, .5, .7, .12),
    albatross=(.09, .12, .1, .8, .14), harpy=(.08, .10, .7, .8, .0), condor=(.08, .08, .9, .8, .0), golden_eagle=(.06, .05, .9, .85, .08), argentavis=(.06, .05, .9, .85, .08))


def st(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t)


def norm(v):
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)


def noise(x, seed):
    x = np.asarray(x, float); i = np.floor(x); f = x - i; f = f * f * (3 - 2 * f); h = lambda k: np.modf(np.abs(np.sin(k * 127.1 + seed * 311.7) * 43758.5453))[0]; return (h(i) * (1 - f) + h(i + 1) * f) * 2 - 1


def atlas(N=1024):
    """Три пера рядом: узкое первостепенное, широкое второстепенное, короткое кроющее. Яркость, прозрачность, рельеф."""
    w, h = N // 4, N; L, A, H = [], [], []
    for k, (kind, seed) in enumerate((("prim", 3), ("sec", 11), ("cov", 23), ("prim", 41))):
        v, u = np.mgrid[0:h, 0:w]; t, x = (v + .5) / h, (u + .5) / w * 2 - 1
        rach = {"prim": .34 if k == 0 else .28, "sec": .1, "cov": 0.}[kind]; xr = rach * (1 - t) ** .6 * (1 if kind != "cov" else 0)
        end = {"prim": .70, "sec": .80, "cov": .62}[kind]; p = {"prim": 2.0, "sec": 2.6, "cov": 2.2}[kind]
        wd = np.minimum(st(-.03, .10 if kind != "cov" else .2, t) * .2 + .76, .96) * np.sqrt(np.clip(1 - ((t - end) / (1 - end)).clip(0, 1) ** p, 0, 1))
        left, right = xr - (1 + xr) * wd, xr + (1 - xr) * wd; side = np.where(x < xr, (xr - x) / np.maximum(xr - left, 1e-3), (x - xr) / np.maximum(right - xr, 1e-3)); s = np.sign(x - xr)
        barb = t * (64 if kind != "cov" else 30) - np.abs(x - xr) * (9 if kind != "cov" else 7); fray = noise(barb * .9, seed + s * 2) * .035 + noise(barb * .21, seed + 5 + s) * .05
        a = np.clip((1 - side - np.maximum(fray, 0)) * w * .22, 0, 1); gap = (noise(barb * .17, seed + 9 + s * 3) > .80) & (side > .62 + .3 * noise(barb * .17, seed + 1)); a = np.where(gap, 0, a); a = np.maximum(a, (np.abs(x - xr) < .03) * (t < .95))
        fine = np.sin(barb * 2 * math.pi) * .5 + .5; rb = np.exp(-((x - xr) / .035) ** 2)
        l = .86 + .10 * fine * (1 - .4 * side) - .10 * st(.72, 1., side) + .05 * noise(barb * .33, seed + 4) - .16 * st(.16, .0, t) + .16 * rb * (1 - t) - .10 * np.exp(-((np.abs(x - xr) - .06) / .03) ** 2)
        L.append(l); A.append(a); H.append(.4 + .20 * fine * (1 - .5 * side) + .35 * (1 - side ** 2) * .5 + .5 * rb)
    L, A, H = (np.concatenate(q, 1) for q in (L, A, H)); H = gaussian_filter(H, .7); gy, gx = np.gradient(H); n = norm(np.stack([-gx * 3.2, gy * 3.2, np.ones_like(H)], -1))
    rgba = np.concatenate([np.repeat(L[..., None], 3, -1), A[..., None]], -1); out = []
    for im, q in ((Image.fromarray((rgba.clip(0, 1) * 255 + .5).astype("u1"), "RGBA"), 92), (Image.fromarray(((n * .5 + .5) * 255 + .5).astype("u1")), 92)):
        b = io.BytesIO(); im.save(b, "WEBP", quality=q, exact=True); out.append(b.getvalue())
    return out


class Glb:
    def __init__(s, path):
        b = open(path, "rb").read(); n = struct.unpack("<I", b[12:16])[0]; s.j = json.loads(b[20:20 + n]); s.b = bytearray(b[28 + n:])

    def get(s, i):
        a = s.j["accessors"][i]; v = s.j["bufferViews"][a["bufferView"]]; t, n = CT[a["componentType"]], NC[a["type"]]; o = v.get("byteOffset", 0) + a.get("byteOffset", 0); z = np.dtype(t).itemsize * n; sd = v.get("byteStride", z)
        r = np.frombuffer(bytes(s.b[o:o + sd * (a["count"] - 1) + z]), "u1"); r = np.stack([r[k * sd:k * sd + z] for k in range(a["count"])]) if sd != z else r
        r = r.reshape(-1).view(t).reshape(-1, n); return r.astype(float) / np.iinfo(t).max if a.get("normalized") else r.copy()

    def view(s, data, **k):
        while len(s.b) % 4:
            s.b.append(0)
        s.j["bufferViews"].append({"buffer": 0, "byteOffset": len(s.b), "byteLength": len(data), **k}); s.b += data; return len(s.j["bufferViews"]) - 1

    def put(s, a, typ, mm=False, nrm=False, target=34962):
        a = np.ascontiguousarray(a); ct = {np.dtype(v): k for k, v in CT.items()}[a.dtype]; d = {"bufferView": s.view(a.tobytes(), target=target), "componentType": ct, "count": len(a), "type": typ}
        if mm:
            d["min"], d["max"] = a.min(0).tolist(), a.max(0).tolist()
        if nrm:
            d["normalized"] = True
        s.j["accessors"].append(d); return len(s.j["accessors"]) - 1

    def image(s, i):
        v = s.j["bufferViews"][s.j["images"][s.j["textures"][i]["source"]]["bufferView"]]; return Image.open(io.BytesIO(bytes(s.b[v["byteOffset"]:v["byteOffset"] + v["byteLength"]])))

    def save(s, path):
        while len(s.b) % 4:
            s.b.append(0)
        s.j["buffers"] = [{"byteLength": len(s.b)}]; js = json.dumps(s.j, separators=(",", ":"), ensure_ascii=False).encode(); js += b" " * (-len(js) % 4)
        open(path, "wb").write(struct.pack("<III", 0x46546C67, 2, 28 + len(js) + len(s.b)) + struct.pack("<II", len(js), 0x4E4F534A) + js + struct.pack("<II", len(s.b), 0x004E4942) + bytes(s.b))


class Field:
    """Поле высот куска тела сверху или снизу: высота и цвет поверхности в точке (x, z)."""

    def __init__(s, P, C, up, n=220):
        lo, hi = P[:, [0, 2]].min(0), P[:, [0, 2]].max(0); s.lo, s.st = lo - 1e-4, (hi - lo).max() / n + 1e-9; q = ((P[:, [0, 2]] - s.lo) / s.st).astype(int); s.sh = q.max(0) + 1; k = q[:, 0] * s.sh[1] + q[:, 1]
        o = np.lexsort((P[:, 1] * up, k)); last = np.nonzero(np.append(k[o][1:] != k[o][:-1], True))[0]; i = o[last]; Y = np.full(s.sh.prod(), np.nan); Col = np.zeros((s.sh.prod(), 3)); Y[k[i]] = P[i, 1]; Col[k[i]] = C[i]
        s.full = ~np.isnan(Y).reshape(s.sh); ix = distance_transform_edt(~s.full, return_distances=False, return_indices=True); Y = Y.reshape(s.sh)[tuple(ix)]; Col = Col.reshape(*s.sh, 3)[tuple(ix)]
        s.Y = gaussian_filter(Y, 1.6); s.C = np.stack([gaussian_filter(Col[..., c], 1.1) for c in range(3)], -1)

    def at(s, x, z):
        i = np.clip(((np.stack([x, z], -1) - s.lo) / s.st).astype(int), 0, s.sh - 1); return s.Y[i[..., 0], i[..., 1]], s.C[i[..., 0], i[..., 1]]


def samples(P, UV, I, M, tex, n, rng):
    """Случайные точки поверхности с цветом."""
    T = P[I]; ar = np.linalg.norm(np.cross(T[:, 1] - T[:, 0], T[:, 2] - T[:, 0]), axis=1); f = rng.choice(len(I), n, p=ar / ar.sum()); a, b = rng.random(n), rng.random(n); m = a + b > 1; a[m], b[m] = 1 - a[m], 1 - b[m]; w = np.stack([1 - a - b, a, b], 1)
    p = (T[f] * w[..., None]).sum(1); uv = (UV[I[f]] * w[..., None]).sum(1) % 1.; C = np.zeros((n, 3))
    for k, im in tex.items():
        q = M[f] == k; h, v = im.shape[:2]; C[q] = im[(uv[q, 1] * h).astype(int).clip(0, h - 1), (uv[q, 0] * v).astype(int).clip(0, v - 1), :3]
    return p, C


LEGS = dict(osprey=.95, peregrine=.5, puffin=.95, raven=.75, magpie=.75, jay=.8, golden_eagle=.7, bald_eagle=.7, snowy_owl=.75, eagle_owl=.5, barn_owl=.35, sparrow=.8, starling=.8, woodpecker=.7, toco_toucan=.8, peacock=.7, lyrebird=.5, scarlet_macaw=.6, harpy=.55, condor=.6, argentavis=.65)


def tuck(g, ang):
    """В полёте лапы прижаты назад, под хвост, а не висят: поворот бедра во всех кадрах полёта и планирования."""
    for an in g.j["animations"]:
        if an["name"] not in ("fly", "glide"):
            continue
        for c in an["channels"]:
            t = c["target"]
            if t["path"] != "rotation" or g.j["nodes"][t["node"]]["name"] not in ("legR", "legL"):
                continue
            a = g.j["accessors"][an["samplers"][c["sampler"]]["output"]]; v = g.j["bufferViews"][a["bufferView"]]; o = v.get("byteOffset", 0) + a.get("byteOffset", 0); q = np.frombuffer(bytes(g.b[o:o + a["count"] * 16]), "<f4").reshape(-1, 4); s_, c_ = math.sin(ang / 2), math.cos(ang / 2); x, y, z, w = q.T
            g.b[o:o + a["count"] * 16] = np.stack([c_ * x + s_ * w, c_ * y - s_ * z, c_ * z + s_ * y, c_ * w - s_ * x], 1).astype("<f4").tobytes()


def build(name, src, dst, tiles):
    if name not in BIRDS:
        g = Glb(f"{src}/{name}.glb"); tuck(g, -LEGS.get(name.replace("_lo", ""), 0.) * .8); g.save(f"{dst}/{name}.glb"); return f"{name}: крылья прежние"
    e2, e1, finger, thick, et = BIRDS[name]; rng = np.random.default_rng(sum(map(ord, name))); g = Glb(f"{src}/{name}.glb"); tuck(g, -LEGS.get(name, 0.) * .8); j = g.j; prims = j["meshes"][0]["primitives"]; names = [j["nodes"][i]["name"] for i in j["skins"][0]["joints"]]; J = {n: i for i, n in enumerate(names)}
    Ps, Ws, Us, Is, Ms, off = [], [], [], [], [], 0; tex = {}
    for p in prims:
        A = p["attributes"]; P = g.get(A["POSITION"]).astype(float); jo, we = g.get(A["JOINTS_0"]).astype(int), g.get(A["WEIGHTS_0"]).astype(float); W = np.zeros((len(P), len(names))); np.put_along_axis(W, jo, 0, 1); [np.add.at(W, (np.arange(len(P)), jo[:, k]), we[:, k]) for k in range(4)]
        m = p["material"]; I = g.get(p["indices"]).reshape(-1, 3).astype(int); Ps.append(P); Ws.append(W / W.sum(1, keepdims=True)); Us.append(g.get(A["TEXCOORD_0"]).astype(float)); Is.append(I + off); Ms.append(np.full(len(I), m)); off += len(P)
        if m not in tex:
            bt = j["materials"][m]["pbrMetallicRoughness"].get("baseColorTexture"); fc = np.array(j["materials"][m]["pbrMetallicRoughness"].get("baseColorFactor", [1, 1, 1, 1]))[:3]; im = np.asarray(g.image(bt["index"]).convert("RGB"), float) / 255 if bt else np.ones((2, 2, 3)); tex[m] = np.where(im <= .04045, im / 12.92, ((im + .055) / 1.055) ** 2.4) * fc
    P, W, U, I, M = np.concatenate(Ps), np.concatenate(Ws), np.concatenate(Us), np.concatenate(Is), np.concatenate(Ms); P0 = P.copy(); O = dict(v=[], n=[], uv=[], c=[], w=[], i=[]); cnt = 0

    def card(tile, T, hw, Y, N_up, col, weight, tilt, flip):
        """Перо: T — точки стержня (k, 3) без высоты, hw — полуширина, Y — высота, col — цвет по длине."""
        nonlocal cnt
        k = len(T); d = norm(np.gradient(T, axis=0)); s = norm(np.stack([d[:, 2], np.zeros(k), -d[:, 0]], 1)); X = np.array([-1., 0., 1.]); V = np.zeros((k, 3, 3))
        for c, x in enumerate(X):
            V[:, c] = T + s * (x * hw)[:, None]; V[:, c, 1] = Y + tilt * x * hw + N_up * -.10 * abs(x) * hw
        tv = np.linspace(0, 1, k); uv = np.stack(np.broadcast_arrays((tile + .5 + X[None] * .485) / 4, tv[:, None]), -1); du, dv = np.gradient(V, axis=1), np.gradient(V, axis=0); n = norm(np.cross(dv, du)); n *= np.sign(n[..., 1:2] * N_up + 1e-9)
        q = [(a * 3 + b, a * 3 + b + 1, a * 3 + b + 3, a * 3 + b + 1, a * 3 + b + 4, a * 3 + b + 3) for a in range(k - 1) for b in range(2)]; ix = np.array(q).reshape(-1, 3); v = V.reshape(-1, 3); f = np.cross(v[ix[:, 1]] - v[ix[:, 0]], v[ix[:, 2]] - v[ix[:, 0]]); bad = f[:, 1] * N_up < 0; ix[bad] = ix[bad][:, ::-1]
        O["v"].append(v); O["n"].append(n.reshape(-1, 3)); O["uv"].append(uv.reshape(-1, 2)); O["c"].append(np.repeat(col, 3, 0)); O["w"].append(np.repeat(weight, 3, 0) if weight.ndim == 2 else np.repeat(weight[None], k * 3, 0)); O["i"].append(ix + cnt); cnt += k * 3

    def feather(tile, root, tip, width, F, mid, w, lift, tilt, k=6, bend=0., layers=(1, -1), inside=None, shade=1.):
        """Одно перо в два слоя; root, tip — (x, z)."""
        t = np.linspace(0, 1, k); d = tip - root; ln = np.hypot(*d); nx = np.array([d[1], -d[0]]) / max(ln, 1e-9); xz = root + d * t[:, None] + nx * (bend * ln * np.sin(t * math.pi) * .5)[:, None] if bend else root + d * t[:, None]
        tin = t if inside is None else np.minimum(t, inside); xi = root + d * tin[:, None]
        for up in layers:
            y, c = F[up].at(xi[:, 0], xi[:, 1]); ym, _ = mid(xi); over = np.clip((t - (inside if inside is not None else 1)) / max(1 - (inside if inside is not None else 1), 1e-3), 0, 1); a = st(0, .22, t); y = y + up * (lift * a - .0035 * (1 - a)); yt = ym + up * .0007 - (.012 if inside is not None else 0) * over ** 2 * ln * 4
            y = y * (1 - over) + yt * over if inside is not None else y; c = (c * .55 + c.mean(0) * .45) * shade * (1 - .07 * st(.55, 1, t))[:, None]
            card(tile, np.stack([xz[:, 0], np.zeros(k), xz[:, 1]], 1), np.full(k, width / 2), y, up, c, w, tilt * up, up < 0)

    ndrawn = 0
    for sd, sg in (("R", 1), ("L", -1)):
        wj = [J[n + sd] for n in ("sh", "el", "wr", "tip")]; ww = W[:, wj].sum(1); xs = abs(P0[:, 0][ww > .5]).min(); q = (ww > .55) & (P0[:, 0] * sg > 0); fq = q[I].all(1); X = P0[q, 0] * sg; x0, x1 = np.percentile(X, .5), X.max(); L = x1 - x0
        p, c = samples(P0, U, I[fq], M[fq], tex, 260000, rng); F = {1: Field(p, c, 1), -1: Field(p, c, -1)}; bins = np.linspace(x0, x1, 61); b = np.digitize(p[:, 0] * sg, bins) - 1; zl, zt = np.full(60, np.nan), np.full(60, np.nan)
        for i in range(60):
            z = p[b == i, 2]
            if len(z) > 20:
                zl[i], zt[i] = np.percentile(z, 1.), np.percentile(z, 99.)
        bc = (bins[1:] + bins[:-1]) / 2; ok = ~np.isnan(zl); zl, zt = np.interp(bc, bc[ok], zl[ok]), np.interp(bc, bc[ok], zt[ok]); zl, zt = gaussian_filter1d(zl, 1.3, mode="nearest"), gaussian_filter1d(zt, 1.8, mode="nearest"); lead, trail = lambda x: np.interp(x, bc, zl), lambda x: np.interp(x, bc, zt); ch = np.median((zt - zl)[10:36])
        mid = lambda a, F=F: ((F[1].at(a[:, 0], a[:, 1])[0] + F[-1].at(a[:, 0], a[:, 1])[0]) / 2, 0)
        # крыло тоньше к задней кромке и к концу
        xv = P0[q, 0] * sg; cc = np.clip((P0[q, 2] - lead(xv)) / np.maximum(trail(xv) - lead(xv), 1e-4), 0, 1); ym = mid(P0[q][:, [0, 2]])[0]; kk = 1 - st(.55, .9, ww[q]) * ((1 - thick) * .6 + (1 - thick * .45 - (1 - thick) * .6) * st(.25, .8, cc)); P[q, 1] = ym + (P0[q, 1] - ym) * np.clip(kk, .2, 1)
        for up in (1, -1):
            gx, gz = np.meshgrid(np.arange(F[up].sh[0]), np.arange(F[up].sh[1]), indexing="ij"); wx, wz = (gx + .5) * F[up].st + F[up].lo[0], (gz + .5) * F[up].st + F[up].lo[1]; F[up].cc = np.clip((wz - lead(wx * sg)) / np.maximum(trail(wx * sg) - lead(wx * sg), 1e-4), 0, 1)
        m_ = (F[1].Y + F[-1].Y) / 2; kk = np.clip(1 - ((1 - thick) * .6 + (1 - thick * .45 - (1 - thick) * .6) * st(.25, .8, F[1].cc)), .2, 1); F[1].Y, F[-1].Y = m_ + (F[1].Y - m_) * kk, m_ + (F[-1].Y - m_) * kk
        vw, Wq = P0[q][:, [0, 2]], W[q]
        near = lambda xz: (lambda d: (Wq[np.argsort(d)[:6]]).mean(0))(((vw - xz) ** 2).sum(1))
        # силуэт: задняя кромка от плеча к концу крыла — по ней раскладываются вершины перьев
        cx = np.concatenate([np.linspace(x0 + L * .05, x1 - L * .012, 200)]); cz = trail(cx); endz = lead(x1 - L * .01); cx = np.append(cx, x1); cz = np.append(cz, endz * .55 + cz[-1] * .45); s = np.concatenate([[0], np.cumsum(np.hypot(np.diff(cx), np.diff(cz)))]); s /= s[-1]
        n2, n1 = 12, 10; u = np.concatenate([np.linspace(.03, .56, n2, endpoint=False), .56 + .44 * np.linspace(0, 1, n1) ** .92]); N = n1 + n2
        for i in range(N):
            a = i / (N - 1); pr = i >= n2; h = (i - n2) / (n1 - 1) if pr else 0.; tx, tz = np.interp(u[i], s, cx), np.interp(u[i], s, cz)
            rx = x0 + L * (.03 + .50 * i / n2 if not pr else .53 + .27 * h); rx = min(rx, tx + .0) if not pr else rx; lz, tr = lead(rx), trail(rx); rz = lz + (tr - lz) * (.42 if not pr else .36 - .10 * h)
            r, tp = np.array([rx * sg, rz]), np.array([tx * sg, tz]); d = tp - r; ln = np.hypot(*d); ext = ch * (e2 * (1 + .12 * math.sin(i * 2.1)) if not pr else e2 + (e1 - e2) * math.sin(min(h * 1.25, 1) * math.pi / 2) * (1 - .25 * st(.85, 1, h))); full = ln + ext; tip = r + d / max(ln, 1e-6) * full
            gap = L * (.53 / n2) if not pr else full * math.radians(8.5); width = (gap * 2.1 if not pr else min(ch * .40, max(gap * (2.0 - .75 * finger * st(.15, .9, h)), ch * .16)))
            feather(1 if not pr else (0 if i % 2 else 3), r, tip, width, F, mid, near(r + d * .35), .0016 + .0011 * (1 - a), .05 * sg, k=7, bend=(-.10 if pr else -.05) * sg, inside=min(ln / full, .97) * .93, shade=1 + .05 * noise(i * 1.7, 5))
            ndrawn += 1
        # кроющие: два ряда поверх маховых
        for row, (ca, cb, n, wk) in enumerate(((.34, .70, 15, 1.9), (.16, .46, 17, 1.8))):
            for i in range(n):
                a = (i + .5 * (row % 2) + .3) / (n + .3); x = x0 + L * (.02 + .80 * a); lz, tr = lead(x), trail(x); sl = .10 + .55 * st(.45, 1, a); z0, z1 = lz + (tr - lz) * ca, lz + (tr - lz) * cb; ln = z1 - z0
                if ln < .01:
                    continue
                r, tip = np.array([x * sg, z0]), np.array([(x + ln * sl) * sg, z1]); feather(2, r, tip, L * .80 / n * wk, F, mid, near((r + tip) / 2), .0030 + .0012 * row, .06 * sg, k=5, layers=(1, -1) if row == 0 else (1,), shade=1 + .07 * noise(i * 1.3 + row * 9, 8)); ndrawn += 1
    # хвост: веер рулевых
    wt = W[:, [J["tail"], J["tail2"]]].sum(1); q = wt > .6; fq = q[I].all(1)
    if et and fq.sum() > 40:
        p, c = samples(P0, U, I[fq], M[fq], tex, 120000, rng); F = {1: Field(p, c, 1, 160), -1: Field(p, c, -1, 160)}; mid = lambda a: ((F[1].at(a[:, 0], a[:, 1])[0] + F[-1].at(a[:, 0], a[:, 1])[0]) / 2, 0); z0, z1 = np.percentile(p[:, 2], 1), np.percentile(p[:, 2], 99.5); base = np.array([0., z0 - (z1 - z0) * .25]); rel = p[:, [0, 2]] - base; ang = np.arctan2(rel[:, 0], rel[:, 1]); rad = np.hypot(*rel.T)
        far = rad > np.percentile(rad, 60); am = np.percentile(np.abs(ang[far]), 97); n = 12; vw, Wq = P0[q][:, [0, 2]], W[q]
        for i in np.argsort(-np.abs(np.arange(n) - (n - 1) / 2), kind="stable"):
            f = (i / (n - 1) * 2 - 1) * am; m = np.abs(ang - f) < am / n * 1.3
            if m.sum() < 30:
                continue
            r1 = np.percentile(rad[m], 98.5); dr = np.array([math.sin(f), math.cos(f)]); r, tip = base + dr * r1 * .42, base + dr * r1 * (1 + et * (1 - .25 * abs(f) / am)); ln = np.hypot(*(tip - r)); w = (Wq[np.argsort(((vw - (r + tip) / 2) ** 2).sum(1))[:6]]).mean(0)
            feather(1, r, tip, max(r1 * 2 * am / n * 1.9, .012), F, mid, w, .0014 + .0012 * (1 - abs(f) / am), .05 * np.sign(f), k=6, inside=min(r1 * .58 / ln, .97) * .94, shade=1 + .05 * noise(i * 2.3, 3)); ndrawn += 1
    # ---- запись: новые точки прежних деталей, отдельная деталь с перьями ----
    o = 0
    for p_ in prims:
        a = j["accessors"][p_["attributes"]["POSITION"]]; n = a["count"]; v = j["bufferViews"][a["bufferView"]]; x = P[o:o + n].astype("<f4"); at = v.get("byteOffset", 0) + a.get("byteOffset", 0); assert v.get("byteStride", 12) == 12; g.b[at:at + n * 12] = x.tobytes(); a["min"], a["max"] = x.min(0).tolist(), x.max(0).tolist(); o += n
    V, N_, UV, C, Wf, Ix = (np.concatenate(O[k]) for k in ("v", "n", "uv", "c", "w", "i")); jt = np.argsort(-Wf, 1)[:, :4]; w4 = np.take_along_axis(Wf, jt, 1); w4 /= w4.sum(1, keepdims=True); im = len(j["images"]); tx = len(j["textures"])
    for k, t in enumerate(tiles):
        j["images"].append({"bufferView": g.view(t), "mimeType": "image/webp"}); j["textures"].append({"source": im + k, **({"sampler": 0} if j.get("samplers") else {})})
    C = C / .93; cm = np.percentile(C, 99.5, axis=0).clip(.02, 1); C = C / cm   # цвет вершин — 8 бит: тёмное оперение хранится относительно самого светлого
    rough = j["materials"][0]["pbrMetallicRoughness"].get("roughnessFactor", .8); j["materials"].append({"name": "feathers", "alphaMode": "MASK", "alphaCutoff": .42, "pbrMetallicRoughness": {"baseColorTexture": {"index": tx}, "baseColorFactor": [*cm.tolist(), 1.], "metallicFactor": 0., "roughnessFactor": max(rough - .12, .3)}, "normalTexture": {"index": tx + 1, "scale": .8}})
    c8 = np.concatenate([C.clip(0, 1), np.ones((len(C), 1))], 1).clip(0, 1); prims.append({"attributes": {"POSITION": g.put(V.astype("<f4"), "VEC3", mm=True), "NORMAL": g.put(N_.astype("<f4"), "VEC3"), "TEXCOORD_0": g.put(UV.astype("<f4"), "VEC2"), "COLOR_0": g.put(c8.astype("<f4"), "VEC4"), "JOINTS_0": g.put(jt.astype("u1"), "VEC4"), "WEIGHTS_0": g.put(w4.astype("<f4"), "VEC4")}, "indices": g.put(Ix.reshape(-1, 1).astype("<u4"), "SCALAR", target=34963), "material": len(j["materials"]) - 1})
    g.save(f"{dst}/{name}.glb"); return f"{name}: перьев {ndrawn}, треугольников +{len(Ix)}"


if __name__ == "__main__":
    src, dst = sys.argv[1:3]; ids = sys.argv[3:] or sorted(f[:-4] for f in os.listdir(src) if f.endswith(".glb")); T = atlas()
    os.makedirs(dst, exist_ok=True)
    with mp.Pool(min(4, len(ids))) as pool:
        for r in pool.starmap(build, [(n, src, dst, T) for n in ids], 1):
            print(r, flush=True)
