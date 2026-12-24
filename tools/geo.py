"""Простая геометрия для реквизита и уровня: коробки с фаской, трубы, тела вращения, ткань."""
import numpy as np
from mh import GLB, fbm
TILE = {'wall_hosp': 3.2, 'wall_tile': 3.2, 'wall_conc': 3.2, 'floor_tile': 2.4, 'floor_white': 2.8, 'floor_conc': 3., 'ceil': 3., 'wood': 1., 'paper': 1., 'curtain': 2., 'rubber': .5, 'steel': 1.2, 'rust': 1.3, 'ceramic': 1., 'card': .8}
FLAT = {'glass': dict(color=(.05, .07, .07, .35), rough=.05), 'black': dict(color=(.012, .012, .013, 1), rough=.45), 'lens': dict(color=(.01, .01, .02, 1), rough=.03, metal=.3), 'lamp': dict(color=(.9, .9, .85, 1), rough=.4, emis=(1, .96, .86)), 'lampred': dict(color=(.5, .02, .02, 1), rough=.4, emis=(1, .05, .03)), 'lampoff': dict(color=(.45, .45, .42, 1), rough=.3), 'pill': dict(color=(.75, .73, .66, 1), rough=.35), 'orange': dict(color=(.55, .18, .03, 1), rough=.25), 'bottle': dict(color=(.03, .09, .045, 1), rough=.06), 'brass': dict(color=(.55, .38, .14, 1), rough=.3, metal=1.), 'blade': dict(color=(.62, .63, .64, 1), rough=.18, metal=1.), 'cable': dict(color=(.02, .02, .022, 1), rough=.5), 'wet': dict(color=(.16, .006, .006, 1), rough=.08), 'paperw': dict(color=(.62, .57, .44, 1), rough=.9), 'red': dict(color=(.35, .02, .015, 1), rough=.4)}


def rx(a): c, s = np.cos(np.radians(a)), np.sin(np.radians(a)); return np.array([[1, 0, 0], [0, c, -s], [0, s, c]])
def ry(a): c, s = np.cos(np.radians(a)), np.sin(np.radians(a)); return np.array([[c, 0, s], [0, 1, 0], [-s, 0, c]])
def rz(a): c, s = np.cos(np.radians(a)), np.sin(np.radians(a)); return np.array([[c, -s, 0], [s, c, 0], [0, 0, 1]])


class Geo:
    def __init__(s): s.p = {}; s.st = [(np.eye(3), np.zeros(3))]
    def at(s, pos=(0, 0, 0), R=None):
        A, b = s.st[-1]; R = np.eye(3) if R is None else R; s.st.append((A @ R, A @ np.asarray(pos, float) + b)); return s
    def __enter__(s): return s
    def __exit__(s, *a): s.st.pop()
    def add(s, mat, v, n, uv, f):
        A, b = s.st[-1]; d = s.p.setdefault(mat, [[], [], [], [], 0]); v = np.asarray(v, float) @ A.T + b; d[0].append(v); d[1].append(np.asarray(n, float) @ A.T); d[2].append(np.asarray(uv, float) / (TILE.get(mat, 1.) if mat not in FLAT else 1)); d[3].append(np.asarray(f, int) + d[4]); d[4] += len(v)
    def quad(s, mat, a, b, c, d, uv=None, n=None):
        a, b, c, d = map(lambda q: np.asarray(q, float), (a, b, c, d)); nn = np.cross(b - a, d - a); nn = nn / np.linalg.norm(nn); w, h = np.linalg.norm(b - a), np.linalg.norm(d - a); s.add(mat, [a, b, c, d], [nn] * 4, uv if uv is not None else [[0, h], [w, h], [w, 0], [0, 0]], [[0, 1, 2], [0, 2, 3]])
    def box(s, mat, c, sz, bev=.004, off=None):
        c = np.asarray(c, float); h = np.asarray(sz, float) / 2; b = min(bev, h.min() * .6); o = np.asarray(off if off is not None else (hash((round(c[0], 2), round(c[2], 2))) % 97 / 97., 0)); faces = []
        for ax in range(3):
            for sg in (-1, 1):
                u, v = (ax + 1) % 3, (ax + 2) % 3; n = np.zeros(3); n[ax] = sg; q = []
                for a1, b1 in ((-1, -1), (1, -1), (1, 1), (-1, 1)): p = np.zeros(3); p[ax] = sg * h[ax]; p[u] = a1 * (h[u] - b); p[v] = b1 * (h[v] - b); q.append(p)
                if sg < 0: q = q[::-1]
                q = np.array(q); uv = q[:, [2, 1]] if ax == 0 else q[:, [0, 2]] if ax == 1 else q[:, [0, 1]]; s.add(mat, q + c, [n] * 4, np.stack([uv[:, 0], -uv[:, 1]], 1) + o + c[[0, 1]] * .0, [[0, 1, 2], [0, 2, 3]])
        if b > 0:   # фаски рёбер и уголки
            for ax in range(3):
                u, v = (ax + 1) % 3, (ax + 2) % 3
                for su in (-1, 1):
                    for sv in (-1, 1):
                        def P(t, w): p = np.zeros(3); p[ax] = t * (h[ax] - b); p[u] = su * (h[u] - (0 if w else b)); p[v] = sv * (h[v] - (b if w else 0)); return p
                        nu = np.zeros(3); nu[u] = su; nv = np.zeros(3); nv[v] = sv; q = [P(-1, 1), P(1, 1), P(1, 0), P(-1, 0)]; nn = [nu, nu, nv, nv]; f = [[0, 1, 2], [0, 2, 3]]
                        if np.cross(q[1] - q[0], q[3] - q[0]) @ (nu + nv) < 0: f = [[0, 2, 1], [0, 3, 2]]
                        uv = [[p[ax], p[u] + p[v]] for p in q]; s.add(mat, np.array(q) + c, nn, np.array(uv) + o, f)
            for sx in (-1, 1):
                for sy in (-1, 1):
                    for sz_ in (-1, 1): g = np.array([sx, sy, sz_]); q = [g * (h - b) + np.eye(3)[k] * g * b for k in range(3)]; f = [[0, 1, 2]] if np.cross(q[1] - q[0], q[2] - q[0]) @ g > 0 else [[0, 2, 1]]; s.add(mat, np.array(q) + c, [np.eye(3)[k] * g for k in range(3)], [[0, 0], [b, 0], [0, b]], f)
    def tube(s, mat, pts, r, n=10, caps=True, closed=False):
        P = np.asarray(pts, float); m = len(P); T = np.gradient(P, axis=0) if not closed else np.roll(P, -1, 0) - np.roll(P, 1, 0); T /= np.maximum(np.linalg.norm(T, axis=1, keepdims=True), 1e-9); u = np.cross(T[0], [0, 1, 0]); u = u if np.linalg.norm(u) > .1 else np.cross(T[0], [1, 0, 0]); u /= np.linalg.norm(u); V, N, UV, F = [], [], [], []; L = 0; R = np.broadcast_to(np.asarray(r, float), (m,)); K = m + (1 if closed else 0); a = np.linspace(0, 2 * np.pi, n + 1)
        for i in range(K):
            k = i % m; t = T[k]; u = u - t * (u @ t); u /= np.linalg.norm(u); w = np.cross(t, u); L += np.linalg.norm(P[k] - P[k - 1]) if i else 0
            d = np.cos(a)[:, None] * u + np.sin(a)[:, None] * w; V.append(P[k] + d * R[k]); N.append(d); UV.append(np.stack([a * R[k], np.full(n + 1, L)], 1))
        for i in range(K - 1):
            for j in range(n): q = i * (n + 1) + j; F += [[q, q + 1, q + n + 2], [q, q + n + 2, q + n + 1]]
        s.add(mat, np.concatenate(V), np.concatenate(N), np.concatenate(UV), F)
        if caps and not closed:
            for i, sg in ((0, -1), (m - 1, 1)): rr = V[i][:-1]; f = [[0, k + 1, (k + 1) % n + 1] if sg > 0 else [0, (k + 1) % n + 1, k + 1] for k in range(n)]; s.add(mat, np.concatenate([P[i:i + 1], rr]), [T[i] * sg] * (n + 1), np.concatenate([[[0, 0]], np.stack([np.cos(a[:-1]), np.sin(a[:-1])], 1) * R[i]]), f)
    def cyl(s, mat, a, b, r, n=16): s.tube(mat, [a, (np.asarray(a, float) + b) / 2, b], r, n)
    def lathe(s, mat, prof, n=24, smooth=True):
        """профиль [(r, y)] вокруг оси Y"""
        pr = np.asarray(prof, float); a = np.linspace(0, 2 * np.pi, n + 1); 
        for i in range(len(pr) - 1):
            (r0, y0), (r1, y1) = pr[i], pr[i + 1]; l = np.hypot(r1 - r0, y1 - y0)
            if l < 1e-6: continue
            nr, ny = (y1 - y0) / l, -(r1 - r0) / l; d = np.stack([np.sin(a), np.zeros(n + 1), np.cos(a)], 1); v = np.concatenate([d * r0 + [0, y0, 0], d * r1 + [0, y1, 0]]); nn = np.tile(d * nr + [0, ny, 0], (2, 1)); uv = np.concatenate([np.stack([a * max(r0, r1), np.full(n + 1, y0 + r0)], 1), np.stack([a * max(r0, r1), np.full(n + 1, y1 + r1)], 1)]); f = []
            for j in range(n): f += [[j, j + 1, n + 2 + j], [j, n + 2 + j, n + 1 + j]]
            s.add(mat, v, nn, uv, f)
    def grid(s, mat, P, uv=None, two=False):
        P = np.asarray(P, float); n, m = P.shape[:2]; du = np.gradient(P, axis=1); dv = np.gradient(P, axis=0); N = np.cross(dv, du); N /= np.maximum(np.linalg.norm(N, axis=-1, keepdims=True), 1e-9); f = []
        for i in range(n - 1):
            for j in range(m - 1): q = i * m + j; f += [[q, q + m, q + m + 1], [q, q + m + 1, q + 1]]
        if uv is None: uv = np.stack(np.meshgrid(np.linspace(0, np.linalg.norm(P[0, 0] - P[0, -1]), m), np.linspace(0, np.linalg.norm(P[0, 0] - P[-1, 0]), n)), -1)
        s.add(mat, P.reshape(-1, 3), N.reshape(-1, 3), uv.reshape(-1, 2), f)
        if two: s.add(mat, P.reshape(-1, 3), -N.reshape(-1, 3), uv.reshape(-1, 2), np.array(f)[:, ::-1])
    def save(s, path, up='../tex/', name='m'):
        g = GLB(); pr = []
        for mat, (v, n, uv, f, _) in s.p.items():
            if mat in FLAT: k = g.material(mat, **FLAT[mat])
            elif mat.startswith('p_'): k = g.material(mat, tex=f'uri:{up}{mat}.jpg', rough=.85)
            elif mat.startswith('d_'): k = g.material(mat, tex=f'uri:{up}{mat}.png', nrm=f'uri:{up}{mat}_n.jpg' if mat[2] != 'w' or mat == 'd_wall' else None, rough=.12, mask=True)
            else: k = g.material(mat, tex=f'uri:{up}{mat}_c.jpg', nrm=f'uri:{up}{mat}_n.jpg', orm=f'uri:{up}{mat}_r.jpg', rough=1, metal=1)
            v, n, uv, f = np.concatenate(v), np.concatenate(n), np.concatenate(uv), np.concatenate(f); n = n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
            pr.append({'attributes': {'POSITION': g.acc(v.astype('f4'), 'VEC3', 34962, mm=True), 'NORMAL': g.acc(n.astype('f4'), 'VEC3', 34962), 'TEXCOORD_0': g.acc(uv.astype('f4'), 'VEC2', 34962)}, 'indices': g.acc(f.reshape(-1).astype('u4'), 'SCALAR', 34963), 'material': k})
        g.j['meshes'].append({'name': name, 'primitives': pr}); g.node(name, mesh=0); g.save(path); return sum(len(np.concatenate(x[3])) for x in s.p.values())
