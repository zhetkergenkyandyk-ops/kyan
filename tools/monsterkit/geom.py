"""Геометрия монстров: примитивы SDF (лепка тела), трубки/листы для пальцев, рогов, волос, крыльев."""
import numpy as np

V = lambda *a: np.array(a, np.float64)


def norm(v):
    return v / (np.linalg.norm(v, axis=-1, keepdims=True) + 1e-12)


# ------------------------------------------------------------ SDF-примитивы
class Prim:
    """kind: cap (конусная капсула a→b, r1→r2), ell (эллипсоид), box (скруглённый), shell (полый эллипсоид с вырезом)"""
    def __init__(self, kind, bone, mat, k=0.03, sub=False, skin=None, floor=None, **p):
        self.floor = floor
        self.kind, self.bone, self.mat, self.k, self.sub, self.skin, self.p = kind, bone, mat, k, sub, skin, p

    def bounds(self):
        p = self.p
        if self.kind == 'cap':
            r = max(p['r1'], p['r2']); lo = np.minimum(p['a'], p['b']) - r; hi = np.maximum(p['a'], p['b']) + r
        elif self.kind in ('ell', 'shell'):
            lo = p['c'] - p['r']; hi = p['c'] + p['r']
        else:
            lo = p['c'] - p['h'] - p['round']; hi = p['c'] + p['h'] + p['round']
        return lo, hi

    def dist(self, x):
        d = self._dist(x)
        return d if self.floor is None else np.maximum(d, self.floor - x[..., 1])

    def _dist(self, x):
        p = self.p
        if self.kind == 'cap':
            a, b = p['a'], p['b']; ab = b - a; L2 = float(ab @ ab) + 1e-12
            t = np.clip(((x - a) @ ab) / L2, 0, 1)
            d = np.linalg.norm(x - a - t[..., None] * ab, axis=-1)
            return d - (p['r1'] + (p['r2'] - p['r1']) * t)
        if self.kind in ('ell', 'shell'):
            q = x - p['c']; r = p['r']
            k0 = np.linalg.norm(q / r, axis=-1); k1 = np.linalg.norm(q / (r * r), axis=-1)
            d = k0 * (k0 - 1.0) / (k1 + 1e-9)
            if self.kind == 'shell':
                d = np.abs(d + p['th'] * 0.5) - p['th'] * 0.5
                d = np.maximum(d, (x - p['cut_p']) @ p['cut_n'])   # срез: отверстие капюшона
            return d
        q = np.abs(x - p['c']) - p['h']
        return np.linalg.norm(np.maximum(q, 0), axis=-1) + np.minimum(q.max(axis=-1), 0) - p['round']


def smin(a, b, k):
    if k <= 1e-6:
        return np.minimum(a, b)
    h = np.clip(0.5 + 0.5 * (b - a) / k, 0, 1)
    return b + (a - b) * h - k * h * (1 - h)


def sdf_grid(prims, step, noise_fn=None):
    lo = np.full(3, 1e9); hi = np.full(3, -1e9)
    for p in prims:
        if not p.sub:
            a, b = p.bounds(); lo = np.minimum(lo, a); hi = np.maximum(hi, b)
    lo -= 4 * step; hi += 4 * step
    n = np.ceil((hi - lo) / step).astype(int) + 1
    xs = [lo[i] + np.arange(n[i]) * step for i in range(3)]
    F = np.full(tuple(n), 1.0, np.float32)
    for sub in (False, True):
        for p in prims:
            if p.sub != sub:
                continue
            a, b = p.bounds(); m = p.k + 3 * step
            i0 = np.clip(((a - m - lo) / step).astype(int), 0, n - 1)
            i1 = np.clip(np.ceil((b + m - lo) / step).astype(int) + 1, 0, n)
            if np.any(i1 <= i0):
                continue
            G = np.stack(np.meshgrid(*[xs[i][i0[i]:i1[i]] for i in range(3)], indexing='ij'), -1)
            d = p.dist(G).astype(np.float32)
            sl = tuple(slice(i0[i], i1[i]) for i in range(3))
            if not sub:
                F[sl] = smin(F[sl], d, p.k)
            else:
                F[sl] = -smin(-F[sl], d, p.k)
    return F, lo


def body_dist(prims, x):
    """расстояние до всего тела в точках x (N,3) — для запечённого затенения"""
    d = np.full(len(x), 1.0)
    for p in prims:
        if not p.sub:
            d = smin(d, p.dist(x), p.k)
    for p in prims:
        if p.sub:
            d = -smin(-d, p.dist(x), p.k)
    return d


# ------------------------------------------------------------ явные сетки (пальцы, когти, рога, волосы…)
def tube(points, radii, sides=8, cap=True):
    """трубка по ломаной с радиусами; возвращает (вершины, треугольники)"""
    P = np.asarray(points, float); R = np.asarray(radii, float); m = len(P)
    T = norm(np.gradient(P, axis=0))
    up = V(0, 0, 1) if abs(T[0] @ V(0, 0, 1)) < 0.9 else V(1, 0, 0)
    nrm = norm(np.cross(T[0], up)); frames = []
    for i in range(m):
        nrm = norm(nrm - T[i] * (nrm @ T[i])); frames.append((nrm, np.cross(T[i], nrm)))
    th = np.linspace(0, 2 * np.pi, sides, endpoint=False)
    verts = []
    for i in range(m):
        a, b = frames[i]
        verts.append(P[i] + R[i] * (np.cos(th)[:, None] * a + np.sin(th)[:, None] * b))
    verts = np.concatenate(verts)
    tris = []
    for i in range(m - 1):
        for k in range(sides):
            a0 = i * sides + k; a1 = i * sides + (k + 1) % sides; b0 = a0 + sides; b1 = a1 + sides
            tris += [(a0, a1, b0), (a1, b1, b0)]
    if cap:
        for end, i in ((0, 0), (1, m - 1)):
            c = len(verts); verts = np.vstack([verts, P[i] + T[i] * R[i] * (0.8 if end else -0.8)])
            for k in range(sides):
                a0 = i * sides + k; a1 = i * sides + (k + 1) % sides
                tris.append((a0, a1, c) if end else (a1, a0, c))
    return verts, np.array(tris)


def bezier(p0, p1, p2, n=10):
    t = np.linspace(0, 1, n)[:, None]
    return (1 - t) ** 2 * p0 + 2 * t * (1 - t) * p1 + t ** 2 * p2


def ellipsoid(c, r, seg=16, rings=10, R=None):
    verts = []; tris = []
    for i in range(rings + 1):
        phi = np.pi * i / rings
        for j in range(seg):
            th = 2 * np.pi * j / seg
            p = V(np.sin(phi) * np.sin(th), np.cos(phi), -np.sin(phi) * np.cos(th)) * r
            verts.append(c + (R @ p if R is not None else p))
    for i in range(rings):
        for j in range(seg):
            a = i * seg + j; b = i * seg + (j + 1) % seg; cc = a + seg; d = b + seg
            tris += [(a, b, cc), (b, d, cc)]
    return np.array(verts), np.array(tris)


def torus(c, R, r, axis=V(0, 1, 0), seg=28, sides=8, sx=1.0):
    axis = norm(axis)
    u = norm(np.cross(axis, V(0, 0, 1) if abs(axis[2]) < 0.9 else V(1, 0, 0))); w = np.cross(axis, u)
    verts = []; tris = []
    for i in range(seg):
        a = 2 * np.pi * i / seg
        d = np.cos(a) * u * sx + np.sin(a) * w
        for k in range(sides):
            b = 2 * np.pi * k / sides
            verts.append(c + d * R + norm(d) * np.cos(b) * r + axis * np.sin(b) * r)
    for i in range(seg):
        for k in range(sides):
            a = i * sides + k; b = i * sides + (k + 1) % sides
            cc = ((i + 1) % seg) * sides + k; d = ((i + 1) % seg) * sides + (k + 1) % sides
            tris += [(a, cc, b), (b, cc, d)]
    return np.array(verts), np.array(tris)


def sheet(rows):
    """лист по сетке точек rows[i][j] (волосы, перья, фартук)"""
    R = np.asarray(rows, float); n, m = R.shape[:2]
    verts = R.reshape(-1, 3); tris = []
    for i in range(n - 1):
        for j in range(m - 1):
            a = i * m + j; b = a + 1; c = a + m; d = c + 1
            tris += [(a, c, b), (b, c, d)]
    return verts, np.array(tris)


def normals(v, f):
    n = np.zeros_like(v)
    fn = np.cross(v[f[:, 1]] - v[f[:, 0]], v[f[:, 2]] - v[f[:, 0]])
    for i in range(3):
        np.add.at(n, f[:, i], fn)
    return norm(n)
