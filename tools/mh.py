"""Сборка персонажей: тело MakeHuman (CC0) + одежда + скелет → GLB со скином. Чистый numpy, без Blender."""
import gzip, struct, json, os, io
import numpy as np
from PIL import Image

MH = os.environ.get('MH_DIR', '/home/user/makehumancommunity/makehuman/makehuman/data')
ARA = os.environ.get('ARA_DIR', '/tmp/claude-0/s/801366856958/scratchpad/npm/ara3d-data/package/assets')
S = 0.1  # дециметры → метры


def read_pack(path):
    b = gzip.decompress(open(path, 'rb').read())
    n = struct.unpack_from('<I', b, 4)[0]
    j = json.loads(b[8:8 + n]); base = 8 + n
    base += (-base) % 4
    arr = {a['name']: np.frombuffer(b, dtype={'Uint32Array': '<u4', 'Float32Array': '<f4', 'Uint8Array': 'u1', 'Uint16Array': '<u2', 'Int32Array': '<i4'}[a['type']],
                                    count=a['length'], offset=base + a['offset']) for a in j['arrays']}
    return j['meta'], arr


# ---------------- тело ----------------
def load_base():
    V, T, F, FT = [], [], [], []
    grp = ''; joints = {}
    for l in open(f'{MH}/3dobjs/base.obj'):
        p = l.split()
        if not p: continue
        if p[0] == 'v': V.append([float(x) for x in p[1:4]])
        elif p[0] == 'vt': T.append([float(x) for x in p[1:3]])
        elif p[0] == 'g': grp = p[1]
        elif p[0] == 'f' and grp == 'body':
            q = [x.split('/') for x in p[1:]]
            F.append([int(x[0]) - 1 for x in q]); FT.append([int(x[1]) - 1 for x in q])
    return np.array(V), np.array(T), F, FT


def morph(V, spec):
    """spec: {имя цели MakeHuman: вес}"""
    V = V.copy()
    for name, w in spec.items():
        a = np.array([[float(x) for x in l.split()] for l in open(f'{MH}/targets/{name}.target') if l.strip() and l[0] != '#'])
        if len(a): V[a[:, 0].astype(int)] += a[:, 1:] * w
    return V


def macro(muscle=.5, weight=.5, height=.5, age='young', prop=1., eth='caucasian'):
    """muscle/weight 0..1 (0.5 — среднее)"""
    def tri(x, lo, mid, hi): return {lo: max(0, 1 - 2 * x), mid: 1 - abs(2 * x - 1), hi: max(0, 2 * x - 1)}
    s = {f'macrodetails/{eth}-male-{age}': 1.}
    for m, a in tri(muscle, 'minmuscle', 'averagemuscle', 'maxmuscle').items():
        for w, b in tri(weight, 'minweight', 'averageweight', 'maxweight').items():
            k = a * b
            if k <= 0: continue
            s[f'macrodetails/universal-male-{age}-{m}-{w}'] = k
            h = height * 2 - 1
            if h: s[f"macrodetails/height/male-{age}-{m}-{w}-{'maxheight' if h > 0 else 'minheight'}"] = k * abs(h)
            if prop: s[f'macrodetails/proportions/male-{age}-{m}-{w}-idealproportions'] = k * prop
    return s


# ---------------- скелет: 163 кости MakeHuman → 43 игровых ----------------
def bone_map():
    M = {}
    for b in json.load(open(f'{MH}/rigs/default.mhskel'))['bones']:
        side = b[-1].lower() if b[-2:] in ('.L', '.R') else ''
        n = b[:-2] if side else b
        if b in ('root',) or n == 'pelvis': r = 'pelvis'
        elif n in ('spine05', 'spine04'): r = 'spine1'
        elif n == 'spine03': r = 'spine2'
        elif n in ('spine02', 'spine01', 'breast'): r = 'spine3'
        elif n.startswith('neck'): r = 'neck'
        elif n in ('jaw', 'special04', 'oris04', 'oris03', 'oris07', 'oris06', 'oris02', 'oris01') or n.startswith('tongue'):
            r = 'jaw' if n in ('jaw', 'special04', 'oris04', 'oris03', 'oris02', 'oris01') or n.startswith('tongue') else 'head'
            if n in ('oris03', 'oris04') : r = 'head'
            if n in ('oris06', 'oris07', 'oris05'): r = 'jaw'
            if n in ('oris01', 'oris02'): r = 'jaw'
        elif n in ('clavicle', 'shoulder01'): r = 'clav_' + side
        elif n.startswith('upperarm'): r = 'upperarm_' + side
        elif n.startswith('lowerarm'): r = 'forearm_' + side
        elif n == 'wrist' or n.startswith('metacarpal'): r = 'hand_' + side
        elif n.startswith('finger'): r = f"f{n[6]}{'a' if n[8] == '1' else 'b'}_{side}"
        elif n.startswith('upperleg'): r = 'thigh_' + side
        elif n.startswith('lowerleg'): r = 'calf_' + side
        elif n == 'foot': r = 'foot_' + side
        elif n.startswith('toe'): r = 'toe_' + side
        else: r = 'head'
        M[b] = r
    return M


HEADJ = {'pelvis': None, 'spine1': 'spine05', 'spine2': 'spine03', 'spine3': 'spine02', 'neck': 'neck01', 'head': 'head', 'jaw': 'jaw'}
PARENT = {'pelvis': None, 'spine1': 'pelvis', 'spine2': 'spine1', 'spine3': 'spine2', 'neck': 'spine3', 'head': 'neck', 'jaw': 'head'}
for s in 'lr':
    U = s.upper()
    HEADJ.update({f'clav_{s}': f'clavicle.{U}', f'upperarm_{s}': f'upperarm01.{U}', f'forearm_{s}': f'lowerarm01.{U}', f'hand_{s}': f'wrist.{U}',
                  f'thigh_{s}': f'upperleg01.{U}', f'calf_{s}': f'lowerleg01.{U}', f'foot_{s}': f'foot.{U}', f'toe_{s}': f'toe2-1.{U}'})
    PARENT.update({f'clav_{s}': 'spine3', f'upperarm_{s}': f'clav_{s}', f'forearm_{s}': f'upperarm_{s}', f'hand_{s}': f'forearm_{s}',
                   f'thigh_{s}': 'pelvis', f'calf_{s}': f'thigh_{s}', f'foot_{s}': f'calf_{s}', f'toe_{s}': f'foot_{s}'})
    for k in '12345':
        HEADJ[f'f{k}a_{s}'] = f'finger{k}-1.{U}'; HEADJ[f'f{k}b_{s}'] = f'finger{k}-2.{U}'
        PARENT[f'f{k}a_{s}'] = f'hand_{s}'; PARENT[f'f{k}b_{s}'] = f'f{k}a_{s}'
BONES = list(PARENT)
BI = {b: i for i, b in enumerate(BONES)}
PI = [BI[PARENT[b]] if PARENT[b] else -1 for b in BONES]


def joints(V):
    d = json.load(open(f'{MH}/rigs/default.mhskel')); J = np.zeros((len(BONES), 3)); tails = {}
    for i, b in enumerate(BONES):
        if b == 'pelvis': J[i] = (V[d['joints'][d['bones']['upperleg01.L']['head']]].mean(0) + V[d['joints'][d['bones']['upperleg01.R']['head']]].mean(0)) / 2; continue
        J[i] = V[d['joints'][d['bones'][HEADJ[b]]['head']]].mean(0)
    for n, b in d['bones'].items(): tails[n] = V[d['joints'][b['tail']]].mean(0)
    return J, tails


def body_weights(nv):
    W = np.zeros((nv, len(BONES))); M = bone_map()
    for b, l in json.load(open(f'{MH}/rigs/default_weights.mhw'))['weights'].items():
        a = np.array(l); W[a[:, 0].astype(int), BI[M[b]]] += a[:, 1]
    s = W.sum(1, keepdims=True); s[s == 0] = 1
    return W / s


# ---------------- сетки ----------------
class Mesh:
    """v: позиции (м), f: список граней (индексы v), uv, ft: индексы uv, w: веса костей"""
    def __init__(s, v, f, uv, ft, w, mat='mat'):
        s.v = np.asarray(v, float); s.uv = np.asarray(uv, float); s.w = np.asarray(w, float); s.mat = mat
        tri, tt = [], []
        for a, b in zip(f, ft):
            for k in range(1, len(a) - 1):
                tri.append((a[0], a[k], a[k + 1])); tt.append((b[0], b[k], b[k + 1]))
        s.f = np.array(tri, int).reshape(-1, 3); s.ft = np.array(tt, int).reshape(-1, 3); s._n = None
    def copy(s):
        m = Mesh.__new__(Mesh); m.__dict__.update({k: (v.copy() if isinstance(v, np.ndarray) else v) for k, v in s.__dict__.items()}); return m
    def normals(s):
        n = np.zeros_like(s.v); a, b, c = (s.v[s.f[:, k]] for k in range(3)); fn = np.cross(b - a, c - a)
        for k in range(3): np.add.at(n, s.f[:, k], fn)
        l = np.linalg.norm(n, axis=1, keepdims=True); l[l == 0] = 1; return n / l
    def N(s): return s._n if s._n is not None else s.normals()
    def freeze(s): s._n = s.normals(); return s
    def keep(s, mask): s.f = s.f[mask]; s.ft = s.ft[mask]; return s
    def drop_verts(s, dv):
        d = np.zeros(len(s.v), bool); d[np.asarray(dv, int)] = True; return s.keep(~d[s.f].any(1))
    def smooth(s, it=1, k=.5, mask=None):
        A = s.adj(); v = s.v
        for _ in range(it):
            nb = np.zeros_like(v); np.add.at(nb, A[:, 0], v[A[:, 1]]); c = np.bincount(A[:, 0], minlength=len(v))[:, None]; c = np.where(c == 0, 1, c)
            nv = v + (nb / c - v) * k; has = np.bincount(A[:, 0], minlength=len(v)) > 0
            m = has if mask is None else has & mask; v = np.where(m[:, None], nv, v)
        s.v = v; return s
    def adj(s):
        e = np.concatenate([s.f[:, [0, 1]], s.f[:, [1, 2]], s.f[:, [2, 0]]]); e = np.concatenate([e, e[:, ::-1]]); return np.unique(e, axis=0)
    def islands(s):
        p = np.arange(len(s.v))
        def r(x):
            while p[x] != x: p[x] = p[p[x]]; x = p[x]
            return x
        for a, b, c in s.f:
            ra, rb, rc = r(a), r(b), r(c); p[rb] = ra; p[r(rc)] = ra
        return np.array([r(i) for i in range(len(p))])
    def split(s, side):
        """резка плоскостью: side — знаковое «расстояние» в вершинах. Возвращает (часть >0, часть <=0, контур)"""
        s._n = s.N(); out = []
        for sg in (1, -1):
            m = s.copy(); d = side * sg; V = [m.v]; W = [m.w]; NN = [m._n]; UV = [m.uv]; nv = len(m.v); nt = len(m.uv); ce = {}; te = {}; F = []; FT = []
            av, aw, an, au = [], [], [], []
            for t, tt in zip(m.f, m.ft):
                ds = d[t]; ins = ds > 0
                if ins.all(): F.append(t); FT.append(tt); continue
                if not ins.any(): continue
                poly = []
                for k in range(3):
                    i, j = t[k], t[(k + 1) % 3]; ti, tj = tt[k], tt[(k + 1) % 3]
                    if d[i] > 0: poly.append((i, ti))
                    if (d[i] > 0) != (d[j] > 0):
                        key = (min(i, j), max(i, j)); q = d[i] / (d[i] - d[j])
                        if key not in ce:
                            ce[key] = nv + len(av); av.append(m.v[i] + (m.v[j] - m.v[i]) * q); aw.append(m.w[i] + (m.w[j] - m.w[i]) * q); an.append(m._n[i] + (m._n[j] - m._n[i]) * q)
                        tk = (ti, tj, key)
                        if tk not in te: te[tk] = nt + len(au); au.append(m.uv[ti] + (m.uv[tj] - m.uv[ti]) * q)
                        poly.append((ce[key], te[tk]))
                for k in range(1, len(poly) - 1):
                    F.append((poly[0][0], poly[k][0], poly[k + 1][0])); FT.append((poly[0][1], poly[k][1], poly[k + 1][1]))
            if av: V.append(np.array(av)); W.append(np.array(aw)); NN.append(np.array(an)); UV.append(np.array(au))
            m.v = np.concatenate(V); m.w = np.concatenate(W); m._n = np.concatenate(NN); m.uv = np.concatenate(UV); m.f = np.array(F, int).reshape(-1, 3); m.ft = np.array(FT, int).reshape(-1, 3)
            out.append(m); ring = np.array(av)
        return out[0], out[1], ring


def join(ms):
    v, f, uv, ft, w, n = [], [], [], [], [], []; o = ot = 0
    for m in ms:
        v.append(m.v); uv.append(m.uv); w.append(m.w); n.append(m.N()); f.append(m.f + o); ft.append(m.ft + ot); o += len(m.v); ot += len(m.uv)
    r = ms[0].copy(); r.v = np.concatenate(v); r.uv = np.concatenate(uv); r.w = np.concatenate(w); r._n = np.concatenate(n); r.f = np.concatenate(f); r.ft = np.concatenate(ft); return r


def proxy(name, V, W, mat, offs=0.):
    meta, a = read_pack(f'{ARA}/proxies/{name}.pack'); n = meta['vertexCount']
    ref = a['refs'].reshape(n, 3); wt = a['weights'].reshape(n, 3); off = a['offsets'].reshape(n, 3)
    sc = np.array([abs(V[s[0]][k] - V[s[1]][k]) / s[2] for k, s in enumerate(meta['scale'])])
    v = (V[ref] * wt[:, :, None]).sum(1) + off * sc
    w = np.clip((W[ref] * wt[:, :, None]).sum(1), 0, None); w /= np.maximum(w.sum(1, keepdims=True), 1e-9)
    sz = a['faceSizes']; e = np.cumsum(sz); st = e - sz
    F = [a['faceVerts'][i:j] for i, j in zip(st, e)]; FT = [a['faceUVs'][i:j] for i, j in zip(st, e)]
    return Mesh(v, F, a['uvs'].reshape(-1, 2), FT, w, mat), a['deleteVerts']


# ---------------- запекание: картинка по координатам модели ----------------
import numba as nb
@nb.njit(cache=True)
def _rast(P, Nn, uv, f, ft, v, n, size):
    for t in range(len(f)):
        a, b, c = uv[ft[t, 0]], uv[ft[t, 1]], uv[ft[t, 2]]; x0 = max(int(min(a[0], b[0], c[0])) - 1, 0); y0 = max(int(min(a[1], b[1], c[1])) - 1, 0); x1 = min(int(max(a[0], b[0], c[0])) + 1, size - 1); y1 = min(int(max(a[1], b[1], c[1])) + 1, size - 1); D = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
        if abs(D) < 1e-12: continue
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                X = x + .5 - c[0]; Y = y + .5 - c[1]; l0 = ((b[1] - c[1]) * X + (c[0] - b[0]) * Y) / D; l1 = ((c[1] - a[1]) * X + (a[0] - c[0]) * Y) / D; l2 = 1 - l0 - l1
                if l0 > -.02 and l1 > -.02 and l2 > -.02:
                    for k in range(3): P[y, x, k] = l0 * v[f[t, 0], k] + l1 * v[f[t, 1], k] + l2 * v[f[t, 2], k]; Nn[y, x, k] = l0 * n[f[t, 0], k] + l1 * n[f[t, 1], k] + l2 * n[f[t, 2], k]
def bake(m, size, pad=6):
    """карта: для каждого текселя — позиция и нормаль на модели (NaN вне развёртки)"""
    P = np.full((size, size, 3), np.nan); Nn = np.zeros((size, size, 3)); _rast(P, Nn, np.stack([m.uv[:, 0] * size, (1 - m.uv[:, 1]) * size], 1), m.f, m.ft, m.v, m.N(), size)
    for _ in range(pad):
        h = np.isnan(P[..., 0])
        for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            q = np.roll(P, (dy, dx), (0, 1)); qn = np.roll(Nn, (dy, dx), (0, 1)); g = h & ~np.isnan(q[..., 0]); P[g] = q[g]; Nn[g] = qn[g]; h &= ~g
    return P, Nn


import numba as nb
@nb.njit(cache=True, fastmath=False)
def _h1(x, y, z):
    h = (x * 73856093) ^ (y * 19349663) ^ (z * 83492791); h = (h ^ (h >> 13)) * 1274126177; return ((h ^ (h >> 16)) & 0xffff) / 65535.
@nb.njit(parallel=True, cache=True)
def _hashv(a):
    o = np.empty(len(a))
    for i in nb.prange(len(a)): o[i] = _h1(a[i, 0], a[i, 1], a[i, 2])
    return o
def _hash(i): i = np.asarray(i).astype(np.int64); return _hashv(np.ascontiguousarray(i).reshape(-1, 3)).reshape(i.shape[:-1])
@nb.njit(parallel=True, cache=True)
def _fbmv(p, o, g):
    r = np.empty(len(p))
    for n in nb.prange(len(p)):
        s = 0.; a = 1.; t = 0.
        for k in range(o):
            m = 2. ** k; q = 17.3 * k; X = p[n, 0] * m + q; Y = p[n, 1] * m + q; Z = p[n, 2] * m + q; fx = np.floor(X); fy = np.floor(Y); fz = np.floor(Z); x = X - fx; y = Y - fy; z = Z - fz; x = x * x * (3 - 2 * x); y = y * y * (3 - 2 * y); z = z * z * (3 - 2 * z); ix = int(fx); iy = int(fy); iz = int(fz); v = 0.
            for i in range(2):
                for j in range(2):
                    for l in range(2): v += _h1(ix + i, iy + j, iz + l) * (x if i else 1 - x) * (y if j else 1 - y) * (z if l else 1 - z)
            s += v * a; t += a; a *= g
        r[n] = s / t
    return r
def fbm(p, o=4, g=.5): p = np.nan_to_num(np.asarray(p, float)); return _fbmv(np.ascontiguousarray(p).reshape(-1, 3), o, g).reshape(p.shape[:-1])
def noise(p): return fbm(p, 1)
@nb.njit(parallel=True, cache=True)
def _dropv(p, seed, amount, scale):
    r = np.zeros(len(p)); C = (.045, .02, .009); A = (.16, .34, .55)
    for n in nb.prange(len(p)):
        best = 0.
        for k in range(3):
            c = C[k] * scale; th = A[k] * amount; u = p[n, 0] / c + seed * 7.1 + k * 3; v = p[n, 1] / c + seed * 7.1 + k * 3; w = p[n, 2] / c + seed * 7.1 + k * 3; iu = int(np.floor(u - .5)); iv = int(np.floor(v - .5)); iw = int(np.floor(w - .5))
            for i in range(iu, iu + 2):
                for j in range(iv, iv + 2):
                    for l in range(iw, iw + 2):
                        h = _h1(i + 3908, j + 3908, l + 3908)
                        if h >= th: continue
                        d = ((u - i - _h1(i + 977, j + 977, l + 977)) ** 2 + (v - j - _h1(i + 1954, j + 1954, l + 1954)) ** 2 + (w - l - _h1(i + 2931, j + 2931, l + 2931)) ** 2) ** .5 / (.05 + .45 * (h / th) ** 3)
                        x = min(max((d - .85) / .25, 0.), 1.); best = max(best, 1 - x * x * (3 - 2 * x))
        r[n] = best
    return r
def drops(P, seed, amount, scale=1.): return _dropv(np.ascontiguousarray(np.nan_to_num(P)).reshape(-1, 3), float(seed), float(amount), float(scale)).reshape(P.shape[:-1])
def ss(a, b, x): x = np.clip((x - a) / (b - a), 0, 1); return x * x * (3 - 2 * x)
def lerp(a, b, k): k = k[..., None] if np.ndim(k) and np.ndim(a) != np.ndim(k) or np.ndim(b) == 1 and np.ndim(k) else k; return np.asarray(a) * (1 - k) + np.asarray(b) * k


# ---------------- GLB ----------------
class GLB:
    def __init__(s):
        s.j = {'asset': {'version': '2.0', 'generator': 'kyan'}, 'scene': 0, 'scenes': [{'nodes': []}], 'nodes': [], 'meshes': [], 'materials': [], 'accessors': [], 'bufferViews': [], 'buffers': [{}],
               'textures': [], 'images': [], 'samplers': [{'magFilter': 9729, 'minFilter': 9987, 'wrapS': 10497, 'wrapT': 10497}], 'skins': [], 'animations': []}
        s.b = bytearray(); s.imgs = {}; s.mats = {}; s.keepalive = []
    def view(s, data, tgt=None):
        while len(s.b) % 4: s.b.append(0)
        v = {'buffer': 0, 'byteOffset': len(s.b), 'byteLength': len(data)}
        if tgt: v['target'] = tgt
        s.b += data; s.j['bufferViews'].append(v); return len(s.j['bufferViews']) - 1
    def acc(s, a, typ, tgt=None, norm=False, mm=False):
        a = np.ascontiguousarray(a); ct = {'float32': 5126, 'uint16': 5123, 'uint32': 5125, 'uint8': 5121, 'int16': 5122}[a.dtype.name]
        d = {'bufferView': s.view(a.tobytes(), tgt), 'componentType': ct, 'count': len(a), 'type': typ}
        if norm: d['normalized'] = True
        if mm: d['min'] = np.atleast_1d(a.min(0)).astype(float).tolist(); d['max'] = np.atleast_1d(a.max(0)).astype(float).tolist()
        s.j['accessors'].append(d); return len(s.j['accessors']) - 1
    def image(s, src, q=90):
        """src: путь или массив uint8 HxWx3/4"""
        key = src if isinstance(src, str) else id(src)
        if key in s.imgs: return s.imgs[key]
        if isinstance(src, str) and src.startswith('uri:'): s.j['images'].append({'uri': src[4:]}); s.j['textures'].append({'source': len(s.j['images']) - 1, 'sampler': 0}); s.imgs[key] = len(s.j['textures']) - 1; return s.imgs[key]
        if isinstance(src, str): data = open(src, 'rb').read(); png = data[:4] == b'\x89PNG'
        else:
            f = io.BytesIO(); im = Image.fromarray(src); png = src.shape[2] == 4; im.save(f, 'PNG' if png else 'JPEG', **({} if png else {'quality': q, 'subsampling': 0})); data = f.getvalue()
        s.j['images'].append({'bufferView': s.view(data), 'mimeType': 'image/png' if png else 'image/jpeg'}); s.j['textures'].append({'source': len(s.j['images']) - 1, 'sampler': 0})
        s.imgs[key] = len(s.j['textures']) - 1; s.keepalive.append(src); return s.imgs[key]
    def material(s, name, color=(1, 1, 1, 1), tex=None, nrm=None, orm=None, rough=.8, metal=0., nscale=1., mask=False, double=False, emis=None, etex=None):
        if name in s.mats: return s.mats[name]
        p = {'baseColorFactor': list(map(float, color)), 'roughnessFactor': rough, 'metallicFactor': metal}; m = {'name': name, 'pbrMetallicRoughness': p}
        if tex is not None: p['baseColorTexture'] = {'index': s.image(tex)}
        if orm is not None: p['metallicRoughnessTexture'] = {'index': s.image(orm)}
        if nrm is not None: m['normalTexture'] = {'index': s.image(nrm), 'scale': nscale}
        if mask: m['alphaMode'] = 'MASK'; m['alphaCutoff'] = .45
        if double: m['doubleSided'] = True
        if emis: m['emissiveFactor'] = list(emis)
        if etex is not None: m['emissiveTexture'] = {'index': s.image(etex)}
        s.j['materials'].append(m); s.mats[name] = len(s.j['materials']) - 1; return s.mats[name]
    def node(s, name, parent=None, **k):
        s.j['nodes'].append({'name': name, **k}); i = len(s.j['nodes']) - 1
        if parent is None: s.j['scenes'][0]['nodes'].append(i)
        else: s.j['nodes'][parent].setdefault('children', []).append(i)
        return i
    def prim(s, m, skin):
        n = m.N(); key = np.concatenate([m.f.reshape(-1, 1), m.ft.reshape(-1, 1)], 1); u, inv = np.unique(key, axis=0, return_inverse=True); inv = inv.reshape(-1)
        nn = n[u[:, 0]]; nn = nn / np.maximum(np.linalg.norm(nn, axis=1, keepdims=True), 1e-9)
        uv = m.uv[u[:, 1]].copy(); uv[:, 1] = 1 - uv[:, 1]
        at = {'POSITION': s.acc(m.v[u[:, 0]].astype('f4'), 'VEC3', 34962, mm=True), 'NORMAL': s.acc(nn.astype('f4'), 'VEC3', 34962), 'TEXCOORD_0': s.acc(uv.astype('f4'), 'VEC2', 34962)}
        if skin:
            w = m.w[u[:, 0]]; o = np.argsort(-w, 1)[:, :4]; ww = np.take_along_axis(w, o, 1); ww[ww < .01] = 0; ww /= np.maximum(ww.sum(1, keepdims=True), 1e-9)
            at['JOINTS_0'] = s.acc(o.astype('u1'), 'VEC4', 34962); at['WEIGHTS_0'] = s.acc(ww.astype('f4'), 'VEC4', 34962)
        return {'attributes': at, 'indices': s.acc(inv.astype('u4'), 'SCALAR', 34963), 'material': s.mats[m.mat]}
    def mesh(s, name, ms, skin=None, parent=None, **k):
        s.j['meshes'].append({'name': name, 'primitives': [s.prim(m, skin is not None) for m in ms if len(m.f)]})
        if skin is not None: k['skin'] = skin
        return s.node(name, parent, mesh=len(s.j['meshes']) - 1, **k)
    def skeleton(s, J, wpn=()):
        ids = []
        for i, b in enumerate(BONES):
            p = PI[i]; ids.append(s.node(b, None if p < 0 else ids[p], translation=(J[i] - (J[p] if p >= 0 else 0)).tolist()))
        ibm = np.tile(np.eye(4), (len(J) + len(wpn), 1, 1)); ibm[:len(J), :3, 3] = -J
        for n, par, pos, q in wpn: ids.append(s.node(n, ids[BI[par]], translation=list(map(float, pos)), rotation=list(map(float, q))))
        s.j['skins'].append({'joints': ids, 'inverseBindMatrices': s.acc(ibm.transpose(0, 2, 1).reshape(-1, 16).astype('f4'), 'MAT4'), 'skeleton': ids[0]}); s.ids = ids; return 0
    def anim(s, name, t, Q, root):
        """Q: кадры×кости×4 (xyzw), root: кадры×3"""
        a = {'name': name, 'samplers': [], 'channels': []}; ta = s.acc(t.astype('f4'), 'SCALAR', mm=True)
        def ch(node, path, arr, typ): a['samplers'].append({'input': ta, 'output': s.acc(arr.astype('f4'), typ), 'interpolation': 'LINEAR'}); a['channels'].append({'sampler': len(a['samplers']) - 1, 'target': {'node': node, 'path': path}})
        ch(s.ids[0], 'translation', root, 'VEC3')
        t2 = s.acc(np.array([t[0]], 'f4'), 'SCALAR', mm=True)
        for i in range(len(BONES)):
            q = Q[:, i]
            if np.abs(q - q[0]).max() < 1e-4:
                a['samplers'].append({'input': t2, 'output': s.acc(q[:1].astype('f4'), 'VEC4'), 'interpolation': 'LINEAR'}); a['channels'].append({'sampler': len(a['samplers']) - 1, 'target': {'node': s.ids[i], 'path': 'rotation'}})
            else: ch(s.ids[i], 'rotation', q, 'VEC4')
        s.j['animations'].append(a)
    def save(s, path):
        j = {k: v for k, v in s.j.items() if v != []}
        while len(s.b) % 4: s.b.append(0)
        j['nodes'] = s.j['nodes']; j['buffers'][0]['byteLength'] = len(s.b); js = json.dumps(j, separators=(',', ':')).encode(); js += b' ' * (-len(js) % 4)
        open(path, 'wb').write(struct.pack('<4sII', b'glTF', 2, 28 + len(js) + len(s.b)) + struct.pack('<I4s', len(js), b'JSON') + js + struct.pack('<I4s', len(s.b), b'BIN\0') + bytes(s.b))


if __name__ == '__main__':
    V, T, F, FT = load_base(); print(V.shape, len(F))
    V = morph(V, macro(.7, .45, .6)); W = body_weights(len(V)); J, _ = joints(V); print(dict(zip(BONES, np.round(J, 2).tolist())))
    print('h', V[:13380].min(0), V[:13380].max(0))
