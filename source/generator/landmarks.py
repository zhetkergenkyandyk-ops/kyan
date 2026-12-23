# Характер локаций: постройки, арки и мосты над дорогой, большие ориентиры, движение.
# python3 landmarks.py [трассы…] — всегда берёт исходники из lm_base (рельеф и сцена до застройки), поэтому можно запускать сколько угодно раз.
# Под постройками земля выравнивается и красится в грунт: на грунте движок не сажает деревья и траву.
import os, re, sys, json, math, struct, zlib
os.environ.setdefault('OMP_NUM_THREADS', '1')
import numpy as np
from scipy.spatial import cKDTree
import glb, ground_col
from terrainfile import write_terrain
from qscene import N, fmt
from track import sample_h
HERE = os.path.dirname(os.path.abspath(__file__)); S = os.path.dirname(HERE); GAME = os.path.join(S, 'game'); BASE = os.path.join(S, 'lm_base')
INFO = json.load(open(os.path.join(HERE, 'lm_info.json')))
for f in ('phm_info.jsonl', '../lm_info.txt'):
    for l in open(os.path.join(HERE, f), encoding='utf-8'):
        if l.startswith('{'): d = json.loads(l); INFO.setdefault(d['id'], d)
RUNOFF = dict(gp=0, coast=0)
YARD = dict(gp=3, lakes=3, frozen=2)
WATER = dict(coast=0.0, miami=0.0, port=0.0, sf=0.0, lakes=10.088, jungle=94.28)
A = lambda *a: np.array(a, float)

def read_splat(path):
    b = open(path, 'rb').read(); ver, n, size, rev = struct.unpack_from('<IIfI', b, 4); base, rawlen, clen = struct.unpack_from('<fII', b, 48); raw = zlib.decompress(b[60:60 + clen], -15); NN = n * n
    return np.stack([np.cumsum(np.frombuffer(raw[(4 + k) * NN:(5 + k) * NN], np.uint8).reshape(n, n), 1, dtype=np.uint64) & 255 for k in range(4)], -1).astype(np.uint8)
def glb_points(path, step=2.5):
    """Точки на поверхности сетки (для карты занятости городом)"""
    d = open(path, 'rb').read(); n = struct.unpack('<I', d[12:16])[0]; g = json.loads(d[20:20 + n]); B = d[28 + n:]; out = []
    def acc(i): a = g['accessors'][i]; v = g['bufferViews'][a['bufferView']]; o = v.get('byteOffset', 0) + a.get('byteOffset', 0); t = {5126: np.float32, 5125: np.uint32, 5123: np.uint16}[a['componentType']]; c = {'SCALAR': 1, 'VEC3': 3}[a['type']]; return np.frombuffer(B, t, a['count'] * c, o).reshape(-1, c)
    for m in g['meshes']:
        for p in m['primitives']:
            P = acc(p['attributes']['POSITION']).astype(float); T = P[acc(p['indices']).reshape(-1, 3).astype(int)] if 'indices' in p else P[:len(P) // 3 * 3].reshape(-1, 3, 3)
            L = np.maximum(np.linalg.norm(T[:, 1] - T[:, 0], axis=1), np.linalg.norm(T[:, 2] - T[:, 0], axis=1)); k = np.clip(np.ceil(L / step), 1, 30).astype(int)
            for q in np.unique(k):
                U = T[k == q]; u, v = np.meshgrid(np.linspace(0, 1, q + 1), np.linspace(0, 1, q + 1)); s = u + v <= 1.001
                for a, b in zip(u[s], v[s]): out.append(U[:, 0] + (U[:, 1] - U[:, 0]) * a + (U[:, 2] - U[:, 0]) * b)
    return np.concatenate(out)

class Land:
    def __init__(self, tid):
        self.id = tid; self.dir = os.path.join(GAME, 'tracks', tid); self.b = os.path.join(BASE, tid); s = open(os.path.join(self.dir, 'data.lua'), encoding='utf-8').read()
        body = s[s.index('pts = {'):s.index('curv = {')]; self.P = np.array([[float(x) for x in m] for m in re.findall(r'\{([-\d.]+),([-\d.]+),([-\d.]+)\}', body)]); self.n = len(self.P); self.xz = self.P[:, [0, 2]]
        self.W = float(re.search(r'width = ([\d.]+)', s).group(1)); import tracks; ro = re.findall(r"(?s)'?\"?%s\"?'?\s*[:=].*?runoff=([\d.]+)" % tid, open(os.path.join(HERE, 'tracks.py'), encoding='utf-8').read()); self.edge = self.W / 2 + float(ro[0]) + .8
        f = np.roll(self.xz, -3, 0) - np.roll(self.xz, 3, 0); self.t = f / np.linalg.norm(f, axis=1, keepdims=True); self.r = np.c_[-self.t[:, 1], self.t[:, 0]]; self.step = float(np.linalg.norm(np.diff(self.xz, axis=0), axis=1).mean())
        a = np.arctan2(self.t[:, 0], self.t[:, 1]); c = np.angle(np.exp(1j * (np.roll(a, -4) - np.roll(a, 4)))) / (8 * self.step); self.curv = np.convolve(np.r_[c[-6:], c, c[:6]], np.ones(13) / 13, 'valid'); self.tree = cKDTree(self.xz)
        self.h, self.size = ground_col.read_terrain(self.b + '/terrain.terrain'); self.h0 = self.h.copy(); self.sp = read_splat(self.b + '/terrain.terrain'); self.rng = np.random.default_rng(sum(map(ord, tid)) + 1)
        self.out = []; self.used = []; self.cut = []; self.anim = []; self.views = []; self.k = 0; self.water = WATER.get(tid); self.occ = None; self.stat = {}
        for g in ('city.glb', 'vict_city.glb', 'deco_city.glb', 'port.glb', 'bridge.glb', 'stands.glb', 'ruins.glb', 'lights.glb'):
            p = os.path.join(self.dir, g)
            if os.path.exists(p):
                q = glb_points(p); q = q[q[:, 1] > self.gh(q[:, 0], q[:, 2]) + 1.2]
                q = q[:, [0, 2]][q[:, 1] < self.gh(q[:, 0], q[:, 2]) + 13]; self.occ = np.r_[self.occ, q] if self.occ is not None else q
        self.occt = cKDTree(np.unique(np.round(self.occ), axis=0)) if self.occ is not None else None
    def gh(self, x, z): return sample_h(self.h, self.size, np.asarray(x, float), np.asarray(z, float))
    def pos(self, i, side=0.0, ahead=0.0): i = int(i) % self.n; return self.xz[i] + self.r[i] * side + self.t[i] * ahead
    def dist(self, p): return float(self.tree.query(p)[0])
    def free(self, p, rad, gap=0.0, road=True, city=True, flat=None, wet=None):
        if abs(p[0]) > self.size / 2 - 40 or abs(p[1]) > self.size / 2 - 40: return False
        if road and self.dist(p) < self.edge + rad + gap: return False
        if any((q[0] - p[0]) ** 2 + (q[1] - p[1]) ** 2 < (r + rad) ** 2 for q, r in self.used): return False
        if city and self.occt is not None and self.occt.query(p)[0] < rad: return False
        a = np.linspace(0, 6.283, 9)[:-1]; h = self.gh(np.r_[p[0], p[0] + np.cos(a) * rad], np.r_[p[1], p[1] + np.sin(a) * rad])
        if flat is not None and h.max() - h.min() > flat: return False
        if self.water is not None and wet is not True and h.min() < self.water + .5: return False
        if wet is True and h.max() > self.water - 1.2: return False
        return True
    # выровнять площадку и снять с неё растительность
    def pad(self, p, rad, y, blend=9.0, paint=True, level=True):
        c = self.size / (self.h.shape[0] - 1); R = rad + blend; i0 = [int(max(0, math.floor((q - R + self.size / 2) / c))) for q in p]; i1 = [int(min(self.h.shape[0] - 1, math.ceil((q + R + self.size / 2) / c))) for q in p]
        xs = np.arange(i0[0], i1[0] + 1) * c - self.size / 2; zs = np.arange(i0[1], i1[1] + 1) * c - self.size / 2; X, Z = np.meshgrid(xs, zs); d = np.hypot(X - p[0], Z - p[1]); sl = np.s_[i0[1]:i1[1] + 1, i0[0]:i1[0] + 1]
        dr = self.tree.query(np.c_[X.ravel(), Z.ravel()])[0].reshape(X.shape); keep = np.clip((dr - self.edge - .2) / 3.0, 0, 1)   # у дороги рельеф не трогаем
        if level: w = np.clip(1 - (d - rad) / blend, 0, 1); w = w * w * (3 - 2 * w) * keep; self.h[sl] = self.h[sl] * (1 - w) + y * w
        if paint:
            w = np.clip(1 - (d - rad * .95) / 2.5, 0, 1); w = np.where(dr < self.edge - 3, 0, w)[..., None]; k = YARD.get(self.id, 2); q = np.zeros(4); q[k] = 255
            v = self.sp[sl].astype(float) * (1 - w) + q * w; b = np.floor(v).astype(int); b[..., k] += 255 - b.sum(-1); self.sp[sl] = np.clip(b, 0, 255)
    def node(self, mid, p, y, yaw, scale=1.0, col=None, anim=None, shadow=True, rad=None, name=None):
        """mid — модель (lm_… без приставки или скан); col — столкновения: 'box' или список коробок (центр, размер)"""
        key = 'lm_' + mid if 'lm_' + mid in INFO else mid; I = INFO[key]; self.k += 1; nm = name or 'L%d' % self.k; self.stat[mid] = self.stat.get(mid, 0) + 1; sc = (scale,) * 3 if np.isscalar(scale) else tuple(scale)
        if key[:3] != 'lm_':
            import shutil; src = [os.path.join(HERE, d, mid + '.glb') for d in ('phm_new', 'phm')]; src = [q for q in src if os.path.exists(q)]; dst = os.path.join(GAME, 'models', mid + '.glb')
            if src and not os.path.exists(dst): shutil.copyfile(src[0], dst)
        kw = dict(position=(float(p[0]), float(y), float(p[1])), rotation=(0.0, float(yaw), 0.0)); mk = dict(mesh=9, mesh_file='res://models/%s.glb' % key, scale=tuple(map(float, sc)))
        if not shadow: mk['cast_shadow'] = False
        if col:
            b = N(nm, 'StaticBody3D', **kw); b.add(N('M', 'MeshInstance3D', **mk)); lo, sz = A(*I['min']) * sc, A(*I['size']) * sc
            for j, (c, s) in enumerate([(lo + sz / 2, sz * [.94, 1, .94])] if col == 'box' else [(A(*c) * sc, A(*s) * sc) for c, s in col]): b('S%d' % j, 'CollisionShape3D', shape=0, size=tuple(map(float, s)), position=tuple(map(float, c)))
        else: b = N(nm, 'MeshInstance3D', **mk, **kw)
        self.out.append(b)
        if anim: self.anim.append(dict(anim, node=nm))
        return b
    def rad(self, mid, s=1.0): I = INFO['lm_' + mid if 'lm_' + mid in INFO else mid]; return max(I['size'][0], I['size'][2]) * .5 * s
    def put(self, mid, p, yaw, scale=1.0, sink=0.0, pad=None, rad=None, col='box', y=None, gap=1.0, **kw):
        """Поставить на землю: площадка под постройкой, занять место"""
        r = rad or self.rad(mid, scale); a = np.linspace(0, 6.283, 9)[:-1]
        if y is None: hs = self.gh(np.r_[p[0], p[0] + np.cos(a) * r * .8], np.r_[p[1], p[1] + np.sin(a) * r * .8]); y = float(np.median(hs)) if pad != False else float(hs.min())
        if pad != False: self.pad(p, r * (pad or .95), y, 8 + r * .3)
        else: self.pad(p, r * .8, y, paint=True, level=False)
        self.used.append((A(*p), r * .92 + gap * .5)); self.cut.append((A(*p), r)); return self.node(mid, p, y - sink, yaw, scale, col if self.dist(p) < 60 + r else None, **kw), y
    def face(self, p, i=None, ang=0.0):   # фасадом к дороге
        j = self.tree.query(p)[1] if i is None else int(i) % self.n; d = self.xz[j] - p; return math.atan2(d[0], d[1]) + ang
    def row(self, mids, i0, length, side, back=4.0, step=None, scale=1.0, jit=0.0, flat=5.0, skip=0.0, seq=False, col='box', **kw):
        """Ряд вдоль дороги: фасадами к ней"""
        s = 0.0; k = 0; put = 0; self.views.append(int(i0) - 4)
        while s < length:
            m = mids[k % len(mids)] if seq else mids[int(self.rng.integers(len(mids)))]; k += 1; I = INFO['lm_' + m if 'lm_' + m in INFO else m]; sc = scale if np.isscalar(scale) else self.rng.uniform(*scale); w = I['size'][0] * sc; dp = I['size'][2] * sc; i = int(i0 + (s + w / 2) / self.step) % self.n
            d = self.edge + back + dp / 2 + self.rng.uniform(0, 1) * jit; p = self.pos(i, side * d); r = max(w, dp) * .5
            if self.rng.random() >= skip and self.free(p, r * .8, back - r * .8 + dp / 2 - .5, flat=flat): self.put(m, p, self.face(p, i), sc, col=col, gap=0, **kw); put += 1
            s += step or (w + 2.0)
        return put
    def scatter(self, mids, count, dist, scale=1.0, flat=6.0, face=True, i0=0, length=None, sep=0.0, wet=None, y=None, **kw):
        n = 0; L = int((length or self.n * self.step) / self.step)
        for _ in range(count * 25):
            if n >= count: break
            m = mids[int(self.rng.integers(len(mids)))]; s = scale if np.isscalar(scale) else self.rng.uniform(*scale); r = self.rad(m, s); i = int(i0 + self.rng.integers(L)); p = self.pos(i, self.rng.choice([-1, 1]) * (self.edge + r + self.rng.uniform(*dist)))
            if not self.free(p, r + sep, -sep, flat=flat, wet=wet): continue
            yw = self.face(p) + self.rng.normal(0, .15) if face else self.rng.uniform(0, 6.28)
            if wet: self.used.append((p, r + 3)); self.node(m, p, self.water, yw, s, **kw)
            else: self.put(m, p, yw, s, **kw)
            n += 1
        return n
    def along(self, mid, i0, length, step, off, sides=(-1, 1), turn=0.0, scale=1.0, facing='road', check=True, y=None, col=None, alt=False, sink=.05, occupy=.6, **kw):
        """Повтор вдоль дороги (фонари, флаги, колонны, заборы): off — от края зоны вылета"""
        n = 0
        for k, s in enumerate(np.arange(0, length, step)):
            i = int(i0 + s / self.step) % self.n; frac = s / self.step % 1
            for sd in ((sides[k % 2],) if alt else sides):
                m = mid[(k + (sd > 0)) % len(mid)] if isinstance(mid, (list, tuple)) else mid; p = self.pos(i, sd * (self.edge + off), frac * self.step); r = min(self.rad(m, scale if np.isscalar(scale) else 1), occupy * 4)
                if check and not self.free(p, occupy, off - occupy - .4): continue
                yw = {'road': math.atan2(*(-self.r[i] * sd)), 'fwd': math.atan2(*self.t[i])}[facing] + turn; a = np.linspace(0, 6.283, 7)[:-1]; gy = float(np.min(self.gh(np.r_[p[0], p[0] + np.cos(a) * r], np.r_[p[1], p[1] + np.sin(a) * r])))
                self.node(m, p, gy - sink, yw, scale, col, **kw); self.used.append((p, occupy)); self.cut.append((p, max(r, 1.0))); n += 1
        return n
    # --- над дорогой
    def straight(self, i, m=20): k = int(m / self.step); j = np.arange(i - k, i + k + 1) % self.n; return float(np.abs(self.curv[j]).max())
    def best(self, f, m, span=70, legs=9.0, avoid=90):
        """Самое удобное место возле доли круга f: прямой участок, ровная земля по бокам, свободно"""
        c = int(f * self.n); k = int(span / self.step); best = None
        for i in range(c - k, c + k + 1):
            i %= self.n
            if any(min(abs(i - g), self.n - abs(i - g)) * self.step < avoid for g in self.gates) or min(i, self.n - i) * self.step < 60: continue
            y = self.P[i, 1]; e = 0
            for s in (-1, 1):
                p = self.pos(i, s * (self.edge + legs * .5)); e += abs(float(self.gh(*p)) - y)
                if self.dist(p) < self.edge + legs * .3 or any(np.hypot(*(q - p)) < r + legs * .5 for q, r in self.used): e += 60
                if self.occt is not None and self.occt.query(p)[0] < legs * .55: e += 25
            c_ = self.straight(i, m) * 1500 + e + abs(i - c) * self.step * .02
            if best is None or c_ < best[0]: best = (c_, i, e)
        return best
    gates = ()
    def gate(self, mid, f, legs=8.0, limit=22, scale=None, padr=None, extra=0.0, y=0.0, flip=False, span=70, **kw):
        b = self.best(f, 14, span, legs)
        if b is None or b[2] >= limit: print('   нет места:', mid, '%.2f' % f, b and round(b[2])); return None
        i = b[1]; self.gates = list(self.gates) + [i]; e = self.edge + extra; sx = e / 13.0; sc = (sx, scale or 1.0, scale or 1.0); y0 = float(self.P[i, 1])
        for s in (-1, 1): p = self.pos(i, s * (self.edge + legs * .5)); self.pad(p, padr or legs * .62, y0 - .1, 7); self.used.append((p, legs * .55)); self.cut.append((p, legs * .7))
        I = INFO['lm_' + mid]; hw = I['size'][0] / 2; cols = [((s * (13 + (hw - 13) / 2 + .3), 5, 0), (max(hw - 13.3, .8), 10, min(I['size'][2], 8) * .8)) for s in (-1, 1)]
        self.node(mid, self.xz[i], y0 + y, math.atan2(*self.t[i]) + (math.pi if flip else 0), sc, cols, **kw); return i
    def tunnel(self, mid, f, count, end=None, span=160, limit=60):
        L = count * 10; b = self.best(f, L / 2, span, 6)
        if b is None or b[2] >= limit: print('   нет места: тоннель', mid, b and round(b[2])); return None
        sx = (self.edge + .3) / 13.0
        for k in range(-(count // 2), count - count // 2):
            i = (b[1] + int(round(k * 10 / self.step))) % self.n; fx = k * 10 - round(k * 10 / self.step) * self.step; p = self.pos(i, 0, fx); y = float(self.P[i, 1]); j = (i + 2) % self.n; g = (self.P[j, 1] - self.P[i - 2, 1]) / (4 * self.step); sz = 1 + self.edge * abs(self.curv[i]) * 1.25
            nd = self.node(mid, p, y, math.atan2(*self.t[i]), (sx, 1.0, sz), [((s * 13.9, 3.5, 0), (.8, 9, 10)) for s in (-1, 1)]); nd.props['rotation'] = (-math.atan(g), math.atan2(*self.t[i]), 0.0)
            for s in (-1, 1): q = self.pos(i, s * (self.edge + 1)); self.used.append((q, 5)); self.cut.append((q, 6)); self.pad(q, 4, y - .1, 6)
            if k % 2 == 0: self.out.append(N('TL%d' % self.k, 'OmniLight3D', position=(float(p[0]), y + 6.8, float(p[1])), light_color=(1.0, .78, .5, 1.0), light_energy=5.0, omni_range=18.0))
            if k % 3 == 0: self.gates = list(self.gates) + [i]
            if end and k in (-(count // 2), count - count // 2 - 1): s = -1 if k < 0 else 1; e = self.node(end, p + self.t[i] * s * (5.05 * sz), y + s * 5 * g, math.atan2(*self.t[i]) + (math.pi if s < 0 else 0), (sx, 1.0, 1.0))
        return b[1]
    # --- большие ориентиры: видны издалека по ходу движения
    def big(self, mid, f=None, dist=(20, 90), scale=1.0, flat=14.0, sink=0.0, look=140, pad=None, yaw=None, side=None, wet=None, tries=5000, **kw):
        r = self.rad(mid, scale); best = None
        for q in range(tries):
            i = int(self.rng.integers(self.n)) if f is None else int(f * self.n + self.rng.normal(0, .035 * self.n)); s = side or self.rng.choice([-1, 1]); d = self.edge + r + self.rng.uniform(*dist); p = self.pos(i, s * d)
            if not self.free(p, r, dist[0] * .8, flat=flat, wet=wet): continue
            k = np.arange(20, int(max(look, d * 2) / self.step) + 20, 4); v = p - self.xz[(i - k) % self.n]; L = np.linalg.norm(v, axis=1); c = (v * self.t[(i - k) % self.n]).sum(1) / L; score = float((c > .8).mean()) - d / 900
            if best is None or score > best[0]: best = (score, p, i)
            if q > 700 and best: break
        if not best: print('   нет места:', mid); return None
        p = best[1]; self.views.append(best[2] - int(min(90, 30 + np.hypot(*(p - self.xz[best[2] % self.n])) * .8) / self.step))
        if wet: self.used.append((p, r + 4)); nd = self.node(mid, p, self.water - sink, yaw if yaw is not None else self.face(p), scale, **kw); return p, self.water, nd.name, nd.props['rotation'][1]
        nd, y = self.put(mid, p, yaw if yaw is not None else self.face(p, best[2]), scale, sink, pad, **kw); return p, y - sink, nd.name, nd.props['rotation'][1]
    def spinner(self, base, rotor, hub, speed, scale=1.0, **kw):
        """Ориентир с вращающейся частью: hub — ось в координатах модели"""
        b = self.big(base, scale=scale, **kw)
        if not b: return None
        p, y, _, yw = b; h = A(*hub) * scale; q = p + A(h[0] * math.cos(yw) + h[2] * math.sin(yw), -h[0] * math.sin(yw) + h[2] * math.cos(yw)); self.node(rotor, q, y + h[1], yw, scale, anim=dict(kind='spin', speed=speed)); return p
    def path(self, mids, pts, speed, gap=11.0, loop='wrap', yaw=0.0, bob=0.0, scale=1.0, shadow=True):
        """Движение по ломаной: состав из mids, каждый следом за предыдущим"""
        for k, m in enumerate(mids): self.node(m, A(pts[0][0], pts[0][2]), pts[0][1], yaw, scale, shadow=shadow, anim=dict(kind='path', pts=[[round(float(c), 2) for c in q] for q in pts], speed=speed, lag=k * gap, loop=loop, yaw=yaw, bob=bob))
    def railway(self, f, L=1000, H=9.5, cars=('loco', 'wagon0', 'wagon0', 'wagon1', 'wagon1', 'wagon0'), speed=11.0):
        """Железная дорога поперёк трассы: ферма над полотном, эстакада по бокам, поезд ходит по кругу"""
        best = None
        for i in range(int((f - .1) * self.n), int((f + .1) * self.n), 3):
            i %= self.n
            for a in (-.35, 0, .35):
                d = self.r[i] * math.cos(a) + self.t[i] * math.sin(a); Q = [self.xz[i] + d * (k * 10) for k in range(-int(L / 20), int(L / 20) + 1)]; bad = 0
                for k, q in zip(range(-int(L / 20), int(L / 20) + 1), Q):
                    if abs(k) < 2: continue
                    near = self.dist(q) < self.edge + 3.5; bad += 9 * near * (abs(k) < 5) + near * float(self.P[self.tree.query(q)[1], 1] > self.P[i, 1] + H - 8.5) * 20; g = float(self.gh(*q)); y = self.P[i, 1] + H; bad += .1 * (y - g > 32) + .1 * (g > y + 1) * (abs(k) < 12) + 3 * any(np.hypot(*(q - u)) < r + 3 for u, r in self.used) + (self.water is not None and g < self.water) * .3
                bad += self.straight(i, 16) * 300 + 9 * any(min(abs(i - g), self.n - abs(i - g)) * self.step < 80 for g in self.gates)
                if best is None or bad < best[0]: best = (bad, i, d, Q)
        if best is None or best[0] > 12: print('   нет места: железная дорога', best and round(best[0], 1)); return None
        _, i, d, Q = best; y = float(self.P[i, 1]) + H; yw = math.atan2(*d); self.gates = list(self.gates) + [i]; self.node('truss', self.xz[i], y, yw)
        for k, q in enumerate(Q):
            k -= len(Q) // 2
            if abs(k) < 2: continue
            q = q + d * (5 if k > 0 else -5); g = float(self.gh(*q)); nr = self.dist(q) < self.edge + 3.5
            if g > y + 5: continue
            self.node('deck_rail' if nr or g > y - 1 else 'trestle', q, y, yw)
            if nr: continue
            self.used.append((q, 5)); self.cut.append((q, 6))
            self.pad(q, 5, 0, paint=True, level=False)
        a, b = Q[0], Q[-1]; self.path(cars, [[a[0], y, a[1]], [b[0], y, b[1]]], speed, 10.6); return i
    def cableway(self, f, length=520, side=1, speed=5.0):
        best = None
        for i in range(0, self.n, 6):
            for a in np.linspace(-1.2, 1.2, 9):
                d = self.r[i] * math.cos(a) + self.t[i] * math.sin(a); A0 = self.xz[i] - d * length * .4; q = [A0 + d * length * k / 4 for k in range(5)]
                if any(not self.free(p, 4, 1) for p in q): continue
                hs = [float(self.gh(*p)) for p in q]; sc = hs[-1] - hs[0] - abs(i / self.n - f) * 60 + 30
                if best is None or sc > best[0]: best = (sc, d, q, hs)
        if not best: print('   нет места: канатка'); return
        _, d, q, hs = best; yw = math.atan2(*d); top = []
        for p, h in zip(q, hs): self.put('pylon', p, yw, pad=.6, y=h); top.append(A(p[0], h + 25.6, p[1]))
        for s in (-4, 4):
            o = A(d[1] * s, 0, -d[0] * s); line = []
            for a, b in zip(top, top[1:]):
                for k in range(6): u = k / 6; line.append(a + (b - a) * u + o - [0, 5.5 * 4 * u * (1 - u), 0])
            line.append(top[-1] + o)
            for a, b in zip(line, line[1:]): v = b - a; Lh = float(np.linalg.norm(v)); nd = self.node('cable', a[[0, 2]], a[1], 0, (1, 1, Lh), shadow=False); nd.props['rotation'] = (float(-math.asin(v[1] / Lh)), float(math.atan2(v[0], v[2])), 0.0)
            ln = line if s > 0 else line[::-1]; n = 5
            for k in range(n): self.path(['gondola%d' % (k % 3)], ln, speed, loop='wrap'); self.anim[-1]['lag'] = k * length / n
    def edges(self):
        """Рельеф у кромки: в наклонных поворотах вершины под полотном лежали на 0,4–1,5 м ниже края — вдоль дороги получалась канава с чёрной стенкой.
        Под полотном земля идёт на 14 см ниже него, за кромкой — вровень с ней и дальше пологим пандусом"""
        R = glb_points(self.dir + '/road_col.glb', .5); R = R[np.unique(np.round(R / .25).astype(int), axis=0, return_index=True)[1]]; T = cKDTree(R[:, [0, 2]])
        n = self.h.shape[0]; xs = np.arange(n) * self.size / (n - 1) - self.size / 2; X, Z = np.meshgrid(xs, xs); q = np.stack([X.ravel(), Z.ravel()], 1)
        d, i = T.query(q, k=4, distance_upper_bound=9.0); ok = np.isfinite(d[:, 0]); i = np.where(np.isfinite(d), i, i[:, :1]); d0 = d[ok, 0]; y = R[:, 1][i[ok]]
        inside = d0 < .45; t = np.where(inside, y.min(1) - .14, y[:, 0] - .05 - .16 * np.maximum(d0 - .8, 0)); hf = self.h.ravel().copy(); k = np.nonzero(ok)[0]
        up = np.maximum(hf[k], t); up = np.where(inside, np.minimum(up, y.min(1) - .1), up); self.lift = float((up - hf[k]).max()); hf[k] = up; self.h = hf.reshape(n, n).astype(self.h.dtype)
    def write(self):
        s = open(self.b + '/track.tscn', encoding='utf-8').read(); head, *bl = re.split(r'(?m)^(?=\[node )', s); keep = []; drop = set(); C = [(p, r) for p, r in self.cut]; tr = cKDTree(np.array([p for p, _ in C])) if C else None; cr = np.array([r for _, r in C])
        for b in bl:
            m = re.match(r'\[node name="([^"]+)" type="(\w+)"(?: parent="([^"]*)")?', b); par = m[3] or ''; full = (par + '/' if par not in ('', '.') else '') + m[1]
            if any(par == d or par.startswith(d + '/') for d in drop): continue
            v = re.search(r'position = Vector3\(([-\d.e]+), ([-\d.e]+), ([-\d.e]+)\)', b)
            if v and tr is not None and (par == 'Dress' or re.match(r'(Rock|Bush|Palm)\d', m[1])):
                p = A(float(v[1]), float(v[3])); mm = re.search(r'models/(\w+)\.glb', b); base = m[1].rsplit('_', 1)[0]; w = INFO.get(mm[1] if mm else base); rr = min(max(w['size'][0], w['size'][2]) * .4, 9) if w and w.get('size') else 3
                if 'concrete_road_barrier' in b: rr = -1.5
                q = [j for j in tr.query_ball_point(p, 80) if np.hypot(*(C[j][0] - p)) < cr[j] + rr]
                if q: drop.add(full); continue
            b2 = b.replace('data_rev = 1', 'data_rev = 2') if m[1] == 'Terrain' else b; keep.append(b2.replace('plane_size = Vector2(16384.0, 16384.0)', 'plane_size = Vector2(90000.0, 90000.0)'))
        out = []
        def w(n, parent):
            out.append('[node name=%s type=%s parent=%s]' % (fmt(n.name), fmt(n.type), fmt(parent))); out.extend('%s = %s' % (k, fmt(v)) for k, v in n.props.items()); out.append('')
            for c in n.children: w(c, parent + '/' + n.name if parent != '.' else n.name)
        g = N('Land', 'Node3D'); g.children = self.out; w(g, '.')
        for nd, (k, pr) in ((None, x) for x in getattr(self, 'env', {}).items()): pass
        open(self.dir + '/track.tscn', 'w', encoding='utf-8').write(head + ''.join(keep).rstrip('\n') + '\n\n' + '\n'.join(out) + '\n')
        self.edges()
        write_terrain(self.dir + '/terrain.terrain', self.h, self.sp, self.size, rev=2); ground_col.build(self.dir)
        lua = lambda v: '{' + ', '.join((lua(x) if isinstance(x, (list, tuple, dict)) else '%.3f' % x if isinstance(x, float) else repr(x)) for x in v) + '}' if isinstance(v, (list, tuple)) else '{' + ', '.join('%s = %s' % (k, lua(x) if isinstance(x, (list, dict)) else '"%s"' % x if isinstance(x, str) else '%.3f' % x if isinstance(x, float) else x) for k, x in v.items()) + '}'
        open(self.dir + '/scenery.lua', 'w', encoding='utf-8').write('-- движение на трассе (сделано gen/landmarks.py)\nreturn {\n' + ''.join('  %s,\n' % lua(a) for a in self.anim) + '}\n')
        json.dump(dict(n=self.n, gates=[int(g) for g in self.gates], views=[int(v) % self.n for v in self.views]), open(os.path.join(S, 'lm_base', self.id + '.json'), 'w'))
        print('%-8s узлов %4d, убрано декора %4d, движется %3d, ворот %d; %s' % (self.id, len(self.out), len(drop), len(self.anim), len(self.gates), ' '.join('%s×%d' % x for x in sorted(self.stat.items(), key=lambda x: -x[1]))[:420]))

# ================================================================ замыслы трасс
def gp(L):   # автодром: рекламные мосты, колесо обозрения, воздушные шары, фан-зона
    for m, f in zip(('gpbridge0', 'gpbridge1', 'gpbridge2', 'gpbridge3', 'gpbridge0'), (.12, .3, .47, .66, .84)): L.gate(m, f, 5)
    L.spinner('ferris', 'ferris_wheel', (0, 34, 0), .06, f=.08, dist=(35, 110)); L.big('pagoda', .5, (60, 130), 1.0) if 0 else None
    for f in (.02, .4, .75): L.row(['marquee0', 'marquee1', 'marquee2', 'CoffeeCart_01', 'marquee0'], f * L.n, 130, 1, 10, 8.5, jit=3); L.row(['marquee1', 'marquee2', 'marquee0'], f * L.n, 110, -1, 12, 8.5, jit=4)
    L.along(['flag%d' % k for k in range(5)], 0, L.n * L.step, 34, 2.2, scale=1.1); L.scatter(['covered_car', 'outdoor_table_chair_set_01', 'wooden_picnic_table'], 40, (6, 40), sep=1)
    for k in range(9): sky(L, 'balloon%d' % (k % 4), k)
def sky(L, m, k, y=(55, 130), sc=1.6):
    i = int(k * L.n / 9 + L.rng.integers(60)); p = L.pos(i, L.rng.choice([-1, 1]) * L.rng.uniform(90, 330)); h = float(L.gh(*p)) + L.rng.uniform(*y); a = L.rng.uniform(0, 6.28); d = A(math.cos(a), math.sin(a)) * 160; q = p + d; L.path([m], [[p[0], h, p[1]], [q[0], h + 14, q[1]]], 1.3, loop='pingpong', bob=1.5, scale=sc); L.anim[-1]['turn'] = 0
def coast(L):   # Средиземноморье: деревни, маяк, арки, парусники
    L.gate('coastarch', .3, 14, 40); L.gate('bridge_stone', .62, 30, 60); L.gate('coastarch', .85, 14, 45); L.gate('castle_gate', .12, 10, 40)
    L.big('lighthouse', None, (15, 160), 1.25, 30, 1); L.big('church_med', .45, (8, 60), 1.25, 16)
    for f in (.2, .48, .72, .93):
        for s in (-1, 1): L.row(['med%d' % k for k in range(5)], f * L.n, 240, s, 5, jit=3, flat=11); L.row(['med%d' % k for k in range(5)], f * L.n + 3, 230, s, 21, jit=6, flat=14, skip=.15)
        L.along('street_lamp_01', f * L.n - 12, 250, 24, 1.0, alt=True, occupy=.4)
    L.scatter(['med%d' % k for k in range(5)], 26, (10, 120), 1.0, 14); L.scatter(['wine_barrel_01', 'outdoor_table_chair_set_01', 'cannon_01'], 40, (3, 14), sep=1); boats(L, 26, ('boat1', 'boat1', 'boat0', 'boat2'), (30, 700))
def boats(L, n, mids, dist, sail=6):
    for k in range(n):
        for _ in range(300):
            i = int(L.rng.integers(L.n)); p = L.pos(i, L.rng.choice([-1, 1]) * (L.edge + L.rng.uniform(*dist))); m = mids[int(L.rng.integers(len(mids)))]
            if not L.free(p, L.rad(m) + 6, 5, wet=True): continue
            a = L.rng.uniform(0, 6.28); d = A(math.cos(a), math.sin(a)) * 220; q = p + d
            if k < sail and all(L.free(p + d * u, 12, 5, wet=True) for u in (.33, .66, 1)): L.path([m], [[p[0], L.water, p[1]], [q[0], L.water, q[1]]], 4.0, loop='pingpong', bob=.25)
            else: L.path([m], [[p[0], L.water, p[1]], [p[0] + d[0] * .02, L.water, p[1] + d[1] * .02]], .15, loop='pingpong', bob=.2); L.anim[-1]['turn'] = 0
            L.used.append((p, L.rad(m) + 6)); break
def canyon(L):   # Дикий Запад: каменные арки, городок, железная дорога, столовые горы
    L.railway(.62)
    for k, f in enumerate((.1, .27, .43, .55, .77, .9)): L.gate('arch%d' % (k % 3), f, 15, 48, extra=.5)
    c = L.best(.33, 90, 240, 16)[1] - int(75 / L.step)
    for s in (-1, 1): L.row(['west%d' % k for k in ((0, 1, 3, 4, 2, 5) if s > 0 else (2, 5, 0, 3, 1, 4))], c, 150, s, 2.0, seq=True, flat=9)
    L.big('water_tower', (c + 40) / L.n, (6, 26), 1.15, 9); L.scatter(['wine_barrel_01', 'covered_car'], 14, (1, 6), i0=c, length=150, sep=.5)
    for f in (.05, .5, .83): L.spinner('windpump', 'pump_rotor', (0, 11.2, .7), 1.6, f=f, dist=(8, 35), flat=10)
    for f in (.2, .45, .7, .95): L.big('mesa%d' % (int(f * 20) % 2), f, (60, 200), 1.0, 70, 6, pad=.01)
    L.scatter(['hoodoo0', 'hoodoo1', 'hoodoo2'], 90, (3, 90), (.6, 1.6), 12, False, pad=False)
def alpine(L):   # Альпы: шале, церковь, галерея от снега, канатка, виадук
    L.tunnel('snowshed_mod', .3, 14); L.tunnel('snowshed_mod', .78, 10); L.gate('bridge_stone', .55, 30, 70); L.gate('timber_park', .08, 7, 40)
    for f in (.14, .45, .66, .92):
        for s in (-1, 1): L.row(['chalet0', 'chalet1', 'chalet2'], f * L.n, 150, s, 6, jit=5, flat=12, step=19)
        L.big('church_alp', f + .02, (22, 60), 1.15, 14) if f in (.14, .66) else None; L.along('fence', f * L.n - 10, 190, 4.2, 1.6, occupy=.5)
    L.cableway(.5); L.scatter(['cabin0', 'chalet2', 'logpile'], 26, (12, 90), 1.0, 13); [sky(L, 'balloon%d' % (k % 4), k) for k in range(3)]
def autumn(L):   # ферма: крытый красный мост, амбары, мельница, тюки сена
    L.tunnel('covered_mod', .24, 8, 'covered_end'); L.tunnel('covered_mod', .7, 6, 'covered_end'); L.gate('bridge_brick', .47, 30, 60); L.gate('timber_mill', .9, 7, 40)
    for f in (.1, .36, .57, .82):
        L.big('barn0', f, (8, 30), 1.0, 9); L.big('silo', f + .01, (14, 40), 1.0, 9); L.big('farmhouse', f + .015, (8, 26), 1.0, 9); L.big('barn1', f - .02, (10, 40), 1.0, 9); L.along('fence', f * L.n - 30, 240, 4.2, 1.6, occupy=.5)
        for s in (-1, 1): L.scatter(['hay'], 16, (3, 30), 1.0, 5, False, int(f * L.n - 25), 220, .3)
    for f in (.18, .64): L.spinner('windmill', 'mill_rotor', (0, 17, 5), .55, f=f, dist=(14, 50), flat=12)
    L.big('church_autumn', .42, (12, 50), 1.1, 10); L.scatter(['covered_car', 'wooden_picnic_table', 'stone_fire_pit', 'logpile'], 24, (4, 22), 1.0, 5)
def neon(L):   # неоновый город: монорельс над улицей, световые ворота, вывески
    i0, n = int(.36 * L.n), int(.3 * L.n); pts = []
    for s in np.arange(0, n * L.step, 12.0): i = int(i0 + s / L.step) % L.n; p = L.pos(i); L.node('mono_beam', p, L.P[i, 1] + 11.6, math.atan2(*L.t[i]), (1, 1, 1 + abs(L.curv[i]) * .5)); pts.append([p[0], L.P[i, 1] + 11.6, p[1]]); L.gates = list(L.gates) + [i] if int(s) % 72 == 0 else L.gates
    for s in np.arange(0, n * L.step, 36.0): i = int(i0 + s / L.step) % L.n; L.node('mono_portal', L.pos(i), L.P[i, 1], math.atan2(*L.t[i]), (L.edge / 13, 1, 1), [((s_ * 13.9, 4, 0), (1.3, 10, 1.6)) for s_ in (-1, 1)])
    tr = ['mono_head', 'mono_car', 'mono_car', 'mono_tail']; L.path(tr, pts, 24, 12.4); L.path(tr, pts, 24, 12.4)
    for a in L.anim[-4:]: a['lag'] += n * L.step * .5
    for k, f in enumerate((.05, .1, .15, .2, .25, .3, .71, .76, .81, .86, .92)): L.gate('neon%d' % (k % 4), f, 3, 200, span=50)
    L.along(['nsign%d' % k for k in range(6)], 0, L.n * L.step, 52, -1.2, check=False, turn=math.pi / 2, alt=True, occupy=.4)
    CG = ((1, .1, .55), (.1, .6, 1), (.65, .15, 1), (.1, 1, .6)); CS = ((1, .15, .5), (.2, .8, 1), (1, .7, .2), (1, .25, .15), (.3, 1, .6), (.75, .35, 1)); q = 0
    for b in list(L.out):   # цветной свет от ворот и вывесок — на асфальте и стенах
        m = (b.children[0] if b.children else b).props.get('mesh_file', ''); g = re.search(r'lm_(neon|nsign)(\d)', m)
        if not g: continue
        q += 1
        if g[1] == 'nsign' and q % 2: continue
        p = b.props['position']; c = (CG if g[1] == 'neon' else CS)[int(g[2])]; L.out.append(N('NL%d' % q, 'OmniLight3D', position=(p[0], p[1] + 7, p[2]), light_color=(*c, 1.0), light_energy=40.0, omni_range=32.0))
    for k in range(4): sky(L, 'balloon%d' % k, k * 2, (150, 220), 2)
def frozen(L):   # Арктика: ледяные арки, кристаллы, станция с куполами, ветряки, ледокол
    for k, f in enumerate((.09, .22, .37, .52, .68, .88)): L.gate('icearch%d' % (k % 3), f, 13, 45, extra=.5)
    L.tunnel('snowshed_mod', .78, 10)
    L.big('radar', .15, (8, 45), 1.1, 12); L.big('radar', .6, (8, 45), 1.0, 12); L.scatter(['ice0', 'ice1', 'ice2'], 90, (2, 60), (.7, 1.8), 10, False, pad=False)
    for f in (.03, .28, .45, .72, .93): L.spinner('turbine', 'turbine_rotor', (0, 53, 2.4), .9, f=f, dist=(30, 160), flat=40, rad=4)
    L.scatter(['cabin0', 'cabin1'], 14, (8, 40), 1.0, 9)
def port(L):   # порт: краны над дорогой, судно-контейнеровоз, резервуары
    for f in (.07, .19, .33, .46, .6, .72, .9): L.gate('gantry', f, 5, 120)
    for f in (.2, .7): L.big('cargo_ship', f, (20, 400), 1.0, 60, 2, wet=True, tries=9000)
    for f in (.12, .4, .55, .8): [L.big('tank', f + d, (6, 60), 1.0, 8) for d in (0, .008, .016)]
    L.along('ocean_buoy' if 0 else 'flag0', 0, L.n * L.step, 80, 1.5, alt=True); boats(L, 12, ('boat0', 'boat2'), (40, 600), 5); L.railway(.5, 700, 11, ('loco', 'wagon1', 'wagon1', 'wagon0', 'wagon0'))
def pines(L):   # тайга: лесопилка, срубы, пожарные вышки, тотемы, эстакада с поездом
    L.railway(.35, cars=('loco', 'wagon1', 'wagon1', 'wagon0')); L.gate('timber_park', .05, 7, 45); L.gate('timber_mill', .56, 7, 45); L.tunnel('covered_mod', .75, 6, 'covered_end'); L.gate('timber_park', .92, 7, 45)
    for f in (.12, .27, .48, .66, .85): L.scatter(['cabin0', 'cabin1'], 6, (4, 26), 1.0, 11, True, int(f * L.n), 170); L.scatter(['wooden_picnic_table', 'stone_fire_pit', 'covered_car', 'logpile'], 8, (2, 14), 1.0, 5, True, int(f * L.n), 170, .4)
    for f in (.2, .5, .8): L.big('watchtower', f, (6, 40), 1.35, 14)
    L.scatter(['logpile'], 16, (2, 12), 1.0, 5, True, int(.57 * L.n), 260); L.big('barn1', .6, (8, 40), 1.1, 12); L.along(['totem0', 'totem1'], int(.05 * L.n) - 30, 150, 25, 3.2, occupy=1.0); L.along(['totem1', 'totem0'], int(.9 * L.n), 150, 25, 3.2, occupy=1.0)
def dunes(L):   # Египет: пирамиды, пилоны и колоннады, обелиски, шатры
    L.big('pyramid', .12, (40, 180), 1.35, 60, 4, pad=.5); L.big('pyramid', .4, (40, 200), 1.0, 60, 4, pad=.5); L.big('pyramid', .75, (40, 180), 1.6, 60, 5, pad=.5); L.big('pyramid', .43, (60, 260), .6, 60, 3, pad=.5)
    for f in (.06, .28, .5, .66, .88):
        i = L.gate('pylon_gate', f, 15, 60)
        if i: [L.along(['column', 'column', 'column_b', 'column'], i + d, 130, 13, 3.0, occupy=1.4, col='box') for d in (int(16 / L.step), -int(146 / L.step))]
    L.gate('bridge_sand', .17, 24, 80); L.gate('arch1', .8, 15, 60)
    for f in (.35, .58, .95): L.scatter(['tent0', 'tent1', 'tent2'], 9, (4, 28), 1.1, 9, True, int(f * L.n), 160); L.scatter(['wine_barrel_01', 'carved_wooden_elephant'], 6, (3, 14), 1.0, 5, True, int(f * L.n), 160)
    L.scatter(['sruin0', 'sruin1', 'column_b'], 70, (2, 30), (.9, 1.5), 7); L.scatter(['palm_0', 'palm_1', 'palm_2'], 110, (3, 40), (.7, 1.1), 9, False, pad=False, col=None)
    L.along('obelisk', 0, L.n * L.step, 210, 6, occupy=2.5, col='box'); L.scatter(['bull_head', 'lion_head'], 14, (3, 9), 9.0, 7, rad=2.2)
def lakes(L):   # рыцарские озёра: замок, ворота с башнями, причалы, мельница
    L.big('castle', .5, (15, 120), 1.15, 40, 1, col=None); L.gate('castle_gate', .07, 10, 45); L.gate('castle_gate', .56, 10, 45); L.gate('bridge_stone', .3, 30, 60); L.gate('castle_gate', .78, 10, 45); L.gate('bridge_stone', .9, 30, 70)
    for f in (.15, .4, .68): [L.row(['chalet2', 'med2', 'chalet0', 'med4'], f * L.n, 130, s, 5, jit=4, flat=10, step=16) for s in (-1, 1)]; L.along('fence', f * L.n - 20, 190, 4.2, 1.6, occupy=.5)
    for f in (.22, .62, .97): L.big('tower', f, (5, 40), 1.1, 14)
    L.spinner('windmill', 'mill_rotor', (0, 17, 5), .5, f=.35, dist=(12, 50), flat=12); L.scatter(['horse_statue_01'], 6, (3, 8), 14.0, 6, rad=1.6); L.scatter(['gothic_statue', 'cannon_01', 'wine_barrel_01'], 26, (2, 10), 1.5, 6); boats(L, 14, ('boat0', 'boat1'), (5, 260), 4)
def jungle(L):   # храмы майя: змеиные ворота, ступенчатая пирамида, факелы, руины
    for f in (.06, .24, .42, .6, .79, .93):
        i = L.gate('jungle_gate', f, 9, 45)
        if i: L.along('torch', i - int(40 / L.step), 90, 14, 1.8, occupy=.7)
    L.big('maya', .3, (12, 60), 1.0, 40, 1, pad=.7); L.big('maya', .68, (12, 60), .8, 40, 1, pad=.7); L.big('maya', .97, (12, 80), .7, 40, 1, pad=.7)
    L.scatter(['ruin0', 'ruin1'], 60, (2, 26), (.8, 1.3), 6); L.scatter(['lion_head', 'bull_head'], 16, (2, 8), 10.0, 6, rad=2.2); L.scatter(['tent1', 'treasure'] if 0 else ['tent1'], 8, (5, 20), 1.0, 7)
def sf(L):   # Сан-Франциско: Чайна-таун, пагода, канатные трамвайчики
    for f in (.1, .3, .52, .74, .9): L.gate('paifang', f, 6, 160)
    L.big('pagoda', .32, (6, 160), 1.3, 14); L.big('pagoda', .75, (6, 200), 1.6, 14); trams(L)
    boats(L, 20, ('boat1', 'boat2', 'boat0'), (40, 900), 8); L.big('cargo_ship', .5, (80, 900), 1.0, 80, 2, wet=True, tries=9000); L.big('lighthouse', None, (30, 500), 1.2, 30, 1)
def trams(L):
    for f, s in ((.02, 1), (.4, -1), (.62, 1), (.8, -1)): i0 = int(f * L.n); o = L.edge + .9; pts = [[*(q := L.pos(i, s * o)), L.P[i % L.n, 1]] for i in range(i0, i0 + int(420 / L.step), 3)]; L.path(['cable_tram'], [[a, y - .05, b] for a, b, y in pts], 6.0, loop='pingpong')
def miami(L):   # пляж: неоновые ар-деко ворота, вышки спасателей, зонты, яхты, колесо обозрения
    for f in (.06, .22, .4, .56, .72, .9): L.gate('deco_gate', f, 4, 150)
    L.spinner('ferris', 'ferris_wheel', (0, 34, 0), .07, f=.45, dist=(10, 220), flat=14); L.scatter(['guard0', 'guard1', 'guard2'], 26, (3, 70), 1.0, 6); L.scatter(['umb%d' % k for k in range(4)], 170, (2, 60), 1.1, 4, False, pad=False, col=None)
    L.big('flamingo', .1, (4, 60), 1.3, 9); L.big('flamingo', .65, (4, 60), 1.3, 9); L.scatter(['CoffeeCart_01', 'outdoor_table_chair_set_01', 'marquee0', 'marquee2'], 30, (2, 16), 1.1, 5); boats(L, 34, ('boat2', 'boat1', 'boat2', 'boat0'), (40, 800), 12); [sky(L, 'balloon%d' % (k % 4), k * 2) for k in range(4)]

def one(t):
    L = Land(t); L.gates = []; globals()[t](L); L.write()
if __name__ == '__main__':
    from multiprocessing import Pool
    with Pool(3) as p: p.map(one, sys.argv[1:] or sorted(d for d in os.listdir(BASE) if '.' not in d), 1)
