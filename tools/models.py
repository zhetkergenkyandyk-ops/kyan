"""Все собственные 3D-модели игры. Запуск: python3 tools/models.py → game/assets/models/*.glb"""
import math
import os

import numpy as np

from glb import Glb, srgb
from sdf import Blob

OUT = os.path.join(os.path.dirname(__file__), '..', 'game', 'assets', 'models')
os.makedirs(OUT, exist_ok=True)
rng = np.random.default_rng(7)


def blob_glb(name, blobs):
    """blobs: список (Blob, res, target, параметры материала, функция деформации)."""
    g = Glb()
    for item in blobs:
        b, res, target = item[:3]
        mp = item[3] if len(item) > 3 else {}
        v, f, n, c = b.mesh(res, target)
        if len(item) > 4:
            v, n = item[4](v, n)
        g.add(v, f, n, g.material(**mp), colors=c)
    g.save(f'{OUT}/{name}.glb')


def smooth_normals(v, f):
    n = np.zeros_like(v)
    a, b, c = v[f[:, 0]], v[f[:, 1]], v[f[:, 2]]
    fn = np.cross(b - a, c - a)
    for i in range(3):
        np.add.at(n, f[:, i], fn)
    return n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)


def grid_mesh(P, flip=False, wrap=False):
    """P: (rows, cols, 3) → вершины и треугольники."""
    R, C = P.shape[:2]
    idx = np.arange(R * C).reshape(R, C)
    cols = C if wrap else C - 1
    f = []
    for r in range(R - 1):
        for c in range(cols):
            a, b, d, e = idx[r, c], idx[r, (c + 1) % C], idx[r + 1, c], idx[r + 1, (c + 1) % C]
            f += [[a, b, d], [b, e, d]]
    f = np.array(f, np.int32)
    if flip:
        f = f[:, ::-1]
    return P.reshape(-1, 3).astype(np.float32), f


def vnoise(p, seed=0):
    """Гладкий 3D-шум −1…1."""
    p = np.asarray(p, float)
    i = np.floor(p).astype(np.int64)
    f = p - i
    f = f * f * (3 - 2 * f)

    def h(x, y, z):
        n = (x * 374761393 + y * 668265263 + z * 1442695041 + seed * 1013) & 0x7FFFFFFF
        n = ((n ^ (n >> 13)) * 1274126177) & 0x7FFFFFFF
        return (n & 0xFFFF) / 32767.5 - 1

    x, y, z = i[..., 0], i[..., 1], i[..., 2]
    fx, fy, fz = f[..., 0], f[..., 1], f[..., 2]
    r = 0
    for dx in (0, 1):
        for dy in (0, 1):
            for dz in (0, 1):
                w = (fx if dx else 1 - fx) * (fy if dy else 1 - fy) * (fz if dz else 1 - fz)
                r = r + w * h(x + dx, y + dy, z + dz)
    return r


def leaf_shape(length, width, curl=0.25, droop=0.0, fold=0.12, n=12, m=5, base=(0, 0, 0)):
    """Лист вдоль +X с заострённым кончиком, изгибом и центральной жилкой."""
    P = np.zeros((n, m, 3))
    for i in range(n):
        t = i / (n - 1)
        w = width * math.sin(math.pi * min(t * 0.92 + 0.04, 1)) ** 0.8 * (1 - t * 0.25)
        for j in range(m):
            s = j / (m - 1) * 2 - 1
            P[i, j] = (t * length, curl * math.sin(t * math.pi) * length * 0.3 - droop * t * t * length + abs(s) * w * fold, s * w / 2)
    v, f = grid_mesh(P)
    return v + np.array(base, np.float32), f


def leaf_colors(v, f, c1, c2, length):
    t = np.clip(np.linalg.norm(v - v[0], axis=1) / length, 0, 1)[:, None]
    return np.array(srgb(c1)) * (1 - t) + np.array(srgb(c2)) * t


def xform(v, ry=0.0, rz=0.0, rx=0.0, pos=(0, 0, 0), s=1.0):
    def R(a, i, j):
        M = np.eye(3)
        M[i, i] = M[j, j] = math.cos(a)
        M[i, j] = -math.sin(a)
        M[j, i] = math.sin(a)
        return M
    M = R(ry, 2, 0) @ R(rx, 1, 2) @ R(rz, 0, 1)
    return (v * s) @ M.T.astype(np.float32) + np.array(pos, np.float32)


class Leaves:
    """Накопитель листьев одной модели."""

    def __init__(self):
        self.v, self.f, self.c, self.count = [], [], [], 0

    def add(self, v, f, c):
        self.v.append(v)
        self.f.append(f + self.count)
        self.c.append(c)
        self.count += len(v)

    def leaf(self, length, width, c1, c2, ry, rz, pos, **kw):
        v, f = leaf_shape(length, width, **kw)
        c = leaf_colors(v, f, c1, c2, length)
        self.add(xform(v, ry=ry, rz=rz, pos=pos), f, c)

    def write(self, g, rough=0.55, emissive=None):
        v, f, c = np.concatenate(self.v), np.concatenate(self.f), np.concatenate(self.c)
        g.add(v, f, smooth_normals(v, f), g.material(rough=rough, double=True, emissive=emissive), colors=c)


# ─────────────────────────── Мико ───────────────────────────
FUR, FUR2, BELLY = '#4fd6b5', '#2aa58f', '#fff0cf'
SOFT = {'rough': 0.72}


def miko():
    body = Blob(0.08)
    body.ellipsoid((0, 0.46, 0), (0.31, 0.35, 0.28), FUR).ellipsoid((0, 0.32, -0.01), (0.33, 0.24, 0.29), FUR)
    body.paint((0, 0.42, 0.27), (0.23, 0.27, 0.2), BELLY)
    blob_glb('miko_body', [(body, 56, 2600, SOFT)])

    head = Blob(0.09)
    head.ellipsoid((0, 0.32, 0), (0.52, 0.45, 0.45), FUR)
    for s in (-1, 1):
        head.sphere((s * 0.27, 0.2, 0.17), 0.24, FUR)
        head.ellipsoid((s * 0.5, 0.2, 0.02), (0.12, 0.06, 0.09), FUR, k=0.05, rot=(0, 0, s * -0.5))
    head.ellipsoid((0, 0.2, 0.34), (0.2, 0.14, 0.16), FUR)
    head.paint((0, 0.15, 0.45), (0.3, 0.2, 0.28), BELLY)
    for s in (-1, 1):
        head.paint((s * 0.33, 0.17, 0.36), (0.1, 0.065, 0.12), '#ff8fab', soft=0.5)
    head.paint((0, 0.215, 0.5), (0.052, 0.032, 0.06), '#3a1c33', soft=0.1)
    head.paint((0, 0.118, 0.49), (0.075, 0.022, 0.08), '#7a2b45', soft=0.3)
    blob_glb('miko_head', [(head, 80, 6000, SOFT)])

    eye = Blob(0).ellipsoid((0, 0, 0), (0.1, 0.13, 0.065), '#15102a')
    eye.paint((0, -0.075, 0.05), (0.085, 0.055, 0.06), '#5340a0', soft=0.6)
    hi = Blob(0).sphere((0.034, 0.048, 0.057), 0.03, '#ffffff').sphere((-0.03, -0.038, 0.062), 0.013, '#ffffff')
    blob_glb('miko_eye', [(eye, 40, 900, {'rough': 0.08}), (hi, 40, 300, {'emissive': (1, 1, 1), 'strength': 0.9})])

    lid = Blob(0).capsule((-0.085, 0, 0), (0, 0.035, 0.012), 0.016, '#15102a').capsule((0, 0.035, 0.012), (0.085, 0, 0), 0.016, '#15102a')
    blob_glb('miko_eye_closed', [(lid, 40, 300)])

    for name, c1, c2, L, W, kw in (('miko_ear', FUR2, '#9af25a', 0.62, 0.34, dict(curl=0.2, fold=0.3)),
                                   ('miko_leaf', '#3fae3a', '#b6ff5c', 0.52, 0.27, dict(curl=0.45, fold=0.2))):
        g = Glb()
        lv = Leaves()
        lv.leaf(L, W, c1, c2, 0, 0, (0, 0, 0), n=14, m=7, **kw)
        lv.leaf(L * 0.86, W * 0.07, '#e8ffd0', '#e8ffd0', 0, 0, (0.02, 0.014, 0), n=14, m=3, curl=kw['curl'], fold=0.3)
        lv.write(g, rough=0.45)
        g.save(f'{OUT}/{name}.glb')

    stem = Blob(0.02).capsule((0, 0, 0), (0.02, 0.13, 0), 0.032, '#3f8f3a', 0.024).capsule((0.02, 0.13, 0), (0, 0.25, 0), 0.024, '#4ea544')
    stem.sphere((0, 0.26, 0), 0.042, '#b6ff5c')
    blob_glb('miko_stem', [(stem, 40, 400)])

    arm = Blob(0.06).capsule((0, 0, 0), (0.07, -0.2, 0.02), 0.085, FUR, 0.07).sphere((0.085, -0.24, 0.035), 0.092, BELLY, k=0.04)
    blob_glb('miko_arm', [(arm, 40, 700, SOFT)])

    foot = Blob(0.05).ellipsoid((0, 0.02, 0.05), (0.135, 0.092, 0.19), FUR2)
    foot.paint((0, 0.02, 0.22), (0.12, 0.08, 0.07), BELLY)
    blob_glb('miko_foot', [(foot, 36, 600, SOFT)])

    tail = Blob(0.06).capsule((0, 0, 0), (0, 0.0, -0.2), 0.1, FUR, 0.075).capsule((0, 0, -0.2), (0, 0.13, -0.33), 0.075, FUR, 0.05)
    blob_glb('miko_tail', [(tail, 40, 700, SOFT)])
    bulb = Blob(0).sphere((0, 0, 0), 0.13, '#fff48a')
    blob_glb('miko_bulb', [(bulb, 28, 500, {'emissive': (1.0, 0.85, 0.15), 'strength': 4.0, 'rough': 0.3})])

    sc = Blob(0.03).torus((0, 0, 0), 0.245, 0.062, '#ff6f3c')
    sc.sphere((0.2, -0.02, -0.16), 0.08, '#ff6f3c')
    sc.box((0.2, -0.11, -0.27), (0.07, 0.022, 0.16), '#ff8a4c', r=0.02, rot=(-0.55, 0.45, 0))
    blob_glb('miko_scarf', [(sc, 56, 1500, {'rough': 0.9})])

    bubble = Blob(0).sphere((0, 0, 0), 1.0, '#bfefff')
    blob_glb('bubble', [(bubble, 32, 900, {'rough': 0.02, 'alpha': 0.22})])


def hats():
    g = Blob(0)
    for i in range(10):
        a = i / 10 * math.tau
        col = ['#ff6fa8', '#ffd84a', '#ffffff'][i % 3]
        g.sphere((math.cos(a) * 0.38, 0, math.sin(a) * 0.38), 0.085, col)
        g.sphere((math.cos(a + .3) * 0.39, -0.02, math.sin(a + .3) * 0.39), 0.05, '#4fae3a')
    blob_glb('hat_flower', [(g, 70, 2400)])
    g = Blob(0.02).ellipsoid((0, 0.02, 0), (0.6, 0.045, 0.6), '#d4b374').capsule((0, 0.03, 0), (0, 0.18, 0), 0.34, '#d4b374', 0.27)
    g.torus((0, 0.09, 0), 0.315, 0.04, '#7a4a2a', k=0)
    blob_glb('hat_explorer', [(g, 70, 2200)])
    g = Blob(0.03)
    for i in range(12):
        a, b = math.pi * i / 12, math.pi * (i + 1) / 12
        g.capsule((math.cos(a) * 0.54, math.sin(a) * 0.36 - 0.28, 0), (math.cos(b) * 0.54, math.sin(b) * 0.36 - 0.28, 0), 0.032, '#5a3a22')
    for s in (-1, 1):
        g.ellipsoid((s * 0.55, -0.28, 0), (0.11, 0.18, 0.18), '#c47a3c')
    blob_glb('hat_phones', [(g, 72, 2000)])
    g = Blob(0.04).ellipsoid((0, 0.09, 0), (0.33, 0.2, 0.3), '#232238').ellipsoid((0, 0.04, 0), (0.62, 0.07, 0.34), '#232238')
    g.torus((0, 0.05, 0), 0.34, 0.025, '#ffcf4a', k=0)
    g.sphere((0, 0.14, 0.29), 0.07, '#f4f0e0', k=0)
    blob_glb('hat_pirate', [(g, 70, 2200)])
    g = Blob(0.04).ellipsoid((0, 0.08, 0), (0.55, 0.33, 0.55), '#e5383b')
    g.cut((0, -0.65, 0), 0.68)
    for i in range(7):
        a = i * 2.4
        r = 0.18 + 0.2 * (i % 3) / 2
        g.paint((math.cos(a) * r, 0.36 - r * r * 0.7, math.sin(a) * r), (0.09, 0.09, 0.09), '#ffffff', soft=0.15)
    blob_glb('hat_mushroom', [(g, 70, 2600, {'rough': 0.4})])
    g = Blob(0.02).torus((0, 0, 0), 0.34, 0.05, '#ffcf30')
    for i in range(6):
        a = i / 6 * math.tau
        g.capsule((math.cos(a) * 0.34, 0.02, math.sin(a) * 0.34), (math.cos(a) * 0.37, 0.25, math.sin(a) * 0.37), 0.055, '#ffcf30', 0.015)
    gems = Blob(0)
    for i in range(6):
        a = i / 6 * math.tau
        gems.sphere((math.cos(a) * 0.37, 0.28, math.sin(a) * 0.37), 0.042, '#5affd0')
    blob_glb('hat_crown', [(g, 72, 2000, {'metal': 1.0, 'rough': 0.22}), (gems, 72, 800, {'emissive': (0.1, 1, 0.7), 'strength': 2.5})])


# ─────────────────────────── жители и враги ───────────────────────────
def creatures():
    t = Blob(0.18)
    t.ellipsoid((0, 0.95, -0.1), (1.25, 0.85, 1.35), '#557a3c')
    for i in range(14):
        a, r = i * 2.4, 0.3 + (i % 4) * 0.22
        x, z = math.cos(a) * r, math.sin(a) * r - 0.1
        y = 0.95 + 0.83 * math.sqrt(max(0, 1 - (x / 1.25) ** 2 - ((z + 0.1) / 1.35) ** 2))
        t.ellipsoid((x, y - 0.05, z), (0.3, 0.16, 0.3), ['#8cc450', '#a8d860', '#6fae40'][i % 3], k=0.08)
    for x in (-0.95, 0.95):
        for z in (-0.9, 0.85):
            t.capsule((x * 0.8, 0.6, z * 0.8), (x, 0.18, z), 0.33, '#d2d995', 0.27)
    t.capsule((0, 0.8, 0.9), (0, 1.15, 1.5), 0.33, '#d2d995')
    blob_glb('turtle_body', [(t, 80, 7000, SOFT)])
    h = Blob(0.12).ellipsoid((0, 0.1, 0.1), (0.52, 0.46, 0.52), '#d2d995').ellipsoid((0, -0.05, 0.42), (0.34, 0.24, 0.26), '#dfe5a6')
    h.paint((0, -0.14, 0.64), (0.22, 0.035, 0.12), '#6a5030')
    glasses = Blob(0.0)
    for s in (-1, 1):
        glasses.torus((s * 0.2, 0.18, 0.58), 0.14, 0.022, '#c9962f', rot=(math.pi / 2, 0, 0))
    eyes = Blob(0).ellipsoid((-0.2, 0.18, 0.55), (0.075, 0.09, 0.05), '#1a1228').ellipsoid((0.2, 0.18, 0.55), (0.075, 0.09, 0.05), '#1a1228')
    blob_glb('turtle_head', [(h, 60, 2600, SOFT), (glasses, 90, 900, {'metal': 1, 'rough': 0.3}), (eyes, 60, 400, {'rough': 0.1})])

    ff = Blob(0).ellipsoid((0, 0, 0), (0.19, 0.2, 0.22), '#fff5a0')
    fe = Blob(0).sphere((-0.075, 0.04, 0.19), 0.042, '#20182c').sphere((0.075, 0.04, 0.19), 0.042, '#20182c')
    blob_glb('firefly', [(ff, 30, 600, {'emissive': (1, 0.82, 0.2), 'strength': 3.0}), (fe, 40, 200, {'rough': 0.1})])
    g = Glb()
    lv = Leaves()
    lv.leaf(0.34, 0.2, '#dff8ff', '#a8e4ff', 0, 0, (0, 0, 0), curl=0.1, fold=0)
    lv.write(g, rough=0.1, emissive=(0.25, 0.45, 0.55))
    g.save(f'{OUT}/wing.glb')

    def eyes_at(x, y, z, r, col='#ff3b30', glow=2.0):
        b = Blob(0).sphere((-x, y, z), r, col).sphere((x, y, z), r, col)
        c = srgb(col)
        return (b, 60, 500, {'emissive': c, 'strength': glow, 'rough': 0.2})

    b = Blob(0.08).ellipsoid((0, 0.45, -0.05), (0.52, 0.4, 0.6), '#8b46c8').ellipsoid((0, 0.4, 0.5), (0.33, 0.28, 0.26), '#33204a')
    b.paint((0, 0.82, -0.1), (0.05, 0.2, 0.6), '#d79bff')
    for s in (-1, 1):
        for z in (-0.35, 0.02, 0.36):
            b.capsule((s * 0.38, 0.32, z), (s * 0.66, 0.05, z * 1.3), 0.06, '#33204a', 0.04, k=0.04)
        b.capsule((s * 0.14, 0.6, 0.62), (s * 0.3, 0.95, 0.78), 0.028, '#33204a', k=0.02)
        b.sphere((s * 0.3, 0.96, 0.79), 0.065, '#ffb0ff', k=0.02)
    blob_glb('bug', [(b, 72, 2800, {'rough': 0.3}), eyes_at(0.14, 0.5, 0.73, 0.085, '#ffdc30')])

    s_ = Blob(0.02).sphere((0, 0.52, 0), 0.5, '#8a5a34')
    for i in range(30):
        y = 1 - (i / 29) * 1.45
        r = math.sqrt(max(0, 1 - y * y))
        a = i * 2.39996
        d = np.array((math.cos(a) * r, y, math.sin(a) * r))
        if d[2] > 0.7 and abs(d[1]) < 0.45:
            continue
        c = np.array((0, 0.52, 0))
        s_.capsule(c + d * 0.42, c + d * 0.82, 0.085, '#f4e2b4', 0.008)
    s_.paint((0, 0.46, 0.48), (0.32, 0.24, 0.2), '#e8c090')
    blob_glb('spiky', [(s_, 90, 5000, {'rough': 0.6}), eyes_at(0.15, 0.56, 0.47, 0.075, '#1a1028', 0.1)])

    st = Blob(0.08).capsule((0, 0, 0), (0.05, 0.5, -0.05), 0.15, '#3f8f3a', 0.11).capsule((0.05, 0.5, -0.05), (0, 1.0, 0), 0.11, '#4ea544')
    head = Blob(0.06).sphere((0, 1.28, 0), 0.48, '#d63a7d')
    head.cut((0, 1.2, 0.56), 0.3)
    head.paint((0, 1.2, 0.36), (0.3, 0.3, 0.25), '#3a0d28')
    for i in range(8):
        a = i * 2.4
        head.paint((math.cos(a) * 0.38, 1.28 + math.sin(a * 1.7) * 0.28, math.sin(a) * 0.38 - 0.05), (0.09, 0.09, 0.09), '#ffd0e4', soft=0.3)
    g = Glb()
    for bl, res, tgt in ((st, 60, 900), (head, 70, 3000)):
        v, f, n, c = bl.mesh(res, tgt)
        g.add(v, f, n, g.material(rough=0.5), colors=c)
    v, f, n, c = eyes_at(0.22, 1.56, 0.34, 0.085, '#ffe040')[0].mesh(60, 500)
    g.add(v, f, n, g.material(emissive=(1, 0.8, 0.1), strength=2.0), colors=c)
    lv = Leaves()
    for i in range(6):
        lv.leaf(0.8, 0.34, '#2f7d32', '#77c84a', i * 1.047, 0.45, (0, 0.05, 0), droop=0.5)
    lv.write(g)
    g.save(f'{OUT}/spitter.glb')

    w = Blob(0.06).ellipsoid((0, 0.5, 0.12), (0.34, 0.32, 0.33), '#ffc21f').ellipsoid((0, 0.46, -0.32), (0.3, 0.28, 0.4), '#ffc21f')
    for z in (-0.22, -0.46):
        w.paint((0, 0.47, z), (0.5, 0.5, 0.065), '#2b1a10', soft=0.2)
    w.capsule((0, 0.45, -0.65), (0, 0.42, -0.95), 0.07, '#2b1a10', 0.008)
    for s in (-1, 1):
        w.capsule((s * 0.1, 0.78, 0.25), (s * 0.24, 1.05, 0.38), 0.025, '#2b1a10', k=0.02).sphere((s * 0.24, 1.06, 0.39), 0.055, '#2b1a10', k=0.01)
    blob_glb('wasp', [(w, 72, 2800, {'rough': 0.35}), eyes_at(0.15, 0.58, 0.4, 0.09, '#ff3b30')])


# ─────────────────────────── боссы ───────────────────────────
def bosses():
    C, F, D = '#9b5230', '#f2c796', '#5a2a18'
    t = Blob(0.3).ellipsoid((0, 2.1, 0), (2.0, 1.9, 1.55), C).ellipsoid((0, 1.1, -0.1), (1.6, 1.2, 1.35), C)
    for s in (-1, 1):
        t.ellipsoid((s * 1.2, 2.9, -0.1), (1.1, 1.0, 1.0), C)
        t.capsule((s * 1.0, 1.0, 0.1), (s * 1.6, 0.55, 0.9), 0.75, C, 0.6).ellipsoid((s * 1.7, 0.35, 1.25), (0.62, 0.35, 0.9), F, k=0.12)
    t.paint((0, 2.0, 1.45), (1.25, 1.35, 0.8), F)
    blob_glb('ape_body', [(t, 90, 9000, {'rough': 0.8})])
    h = Blob(0.2).sphere((0, 0.7, 0), 1.2, C).ellipsoid((0, 0.4, 0.75), (0.85, 0.65, 0.62), F)
    h.ellipsoid((0, 1.15, 0.75), (0.95, 0.28, 0.45), D, k=0.1)
    for s in (-1, 1):
        h.ellipsoid((s * 1.22, 0.75, 0), (0.28, 0.5, 0.42), F, k=0.1)
        h.paint((s * 0.22, 0.55, 1.36), (0.1, 0.075, 0.12), D, soft=0.2)
    h.paint((0, 0.08, 1.3), (0.48, 0.13, 0.3), '#4a1408')
    eyes = Blob(0).sphere((-0.36, 0.88, 1.06), 0.17, '#ff2a10').sphere((0.36, 0.88, 1.06), 0.17, '#ff2a10')
    blob_glb('ape_head', [(h, 80, 6000, {'rough': 0.8}), (eyes, 60, 500, {'emissive': (1, 0.08, 0.02), 'strength': 3})])
    g = Glb()
    lv = Leaves()
    for i, col in enumerate(['#ff3b5c', '#ffb020', '#2fd6a8', '#ffb020', '#ff3b5c']):
        lv.leaf(1.6 - abs(i - 2) * 0.22, 0.42, col, '#fff2c0', math.pi / 2, math.pi / 2 - (i - 2) * 0.3, ((i - 2) * 0.33, 1.65, 0.1), curl=0.1)
    lv.write(g)
    g.save(f'{OUT}/ape_feathers.glb')
    for side, name in ((1, 'ape_arm_r'), (-1, 'ape_arm_l')):
        a = Blob(0.2).sphere((0, 0, 0), 0.68, C).capsule((0, 0, 0), (side * 0.55, -1.25, 0.3), 0.55, C, 0.45)
        a.capsule((side * 0.55, -1.25, 0.3), (side * 0.5, -2.2, 0.75), 0.45, C, 0.55).sphere((side * 0.5, -2.45, 0.85), 0.68, F, k=0.1)
        blob_glb(name, [(a, 70, 3500, {'rough': 0.8})])
    drum = Blob(0.02).capsule((0, 0.35, 0), (0, 0.85, 0), 1.0, '#b86a30')
    drum.cut((0, -1.9, 0), 1.9).cut((0, 3.1, 0), 1.95)
    skin = Blob(0).ellipsoid((0, 1.17, 0), (0.93, 0.06, 0.93), '#f6e4bc')
    ringb = Blob(0).torus((0, 1.14, 0), 0.94, 0.08, '#4a2a14').torus((0, 0.14, 0), 0.94, 0.08, '#4a2a14')
    blob_glb('drum', [(drum, 56, 2000, {'rough': 0.5}), (skin, 60, 900, {'rough': 0.7}), (ringb, 90, 2500, {'rough': 0.35, 'metal': 0.6})])
    co = Blob(0.02).sphere((0, 0, 0), 0.55, '#6b4526')
    for x, y in ((-0.15, 0.1), (0.15, 0.1), (0, -0.14)):
        co.paint((x, y, 0.52), (0.09, 0.09, 0.14), '#1c0f06', soft=0.2)
    blob_glb('coconut', [(co, 36, 900, {'rough': 0.95})])
    gold = Blob(0).sphere((0, 0, 0), 0.58, '#ffd23a')
    blob_glb('coconut_gold', [(gold, 32, 800, {'emissive': (1, 0.6, 0.05), 'strength': 2.2, 'metal': 0.8, 'rough': 0.25})])

    FG = '#55b536'
    f = Blob(0.35).ellipsoid((0, 1.6, -0.1), (2.3, 1.55, 2.05), FG).ellipsoid((0, 2.15, 0.7), (1.75, 1.05, 1.35), FG)
    for s in (-1, 1):
        f.sphere((s * 0.95, 3.05, 0.75), 0.68, FG, k=0.2)
        f.capsule((s * 1.5, 1.2, -0.9), (s * 2.5, 0.9, -0.1), 0.8, '#449a2c', 0.55)
        f.capsule((s * 2.5, 0.9, -0.1), (s * 2.1, 0.25, -0.9), 0.5, '#449a2c', 0.35).ellipsoid((s * 2.3, 0.2, -0.3), (0.55, 0.2, 0.9), '#449a2c', k=0.15)
        f.capsule((s * 1.3, 1.1, 1.2), (s * 1.55, 0.3, 1.8), 0.45, FG, 0.3).ellipsoid((s * 1.6, 0.18, 2.05), (0.55, 0.18, 0.5), '#8fd05a', k=0.15)
    f.paint((0, 0.9, 1.5), (1.75, 1.15, 1.2), '#f0f5a8')
    f.paint((0, 1.88, 2.0), (1.5, 0.11, 0.6), '#7a1038', soft=0.15)
    for i in range(16):
        a = i * 2.4
        x, z = math.cos(a) * (0.5 + (i % 4) * 0.4), math.sin(a) * (0.5 + (i % 4) * 0.36) - 0.55
        f.paint((x, 3.0 - (x * x + z * z) * 0.17, z), (0.24, 0.28, 0.24), '#2f7d22', soft=0.25)
    blob_glb('frog_body', [(f, 100, 11000, {'rough': 0.28})])
    ey = Blob(0).sphere((0, 0, 0), 0.5, '#fff0b0')
    ey.paint((0, 0, 0.48), (0.17, 0.33, 0.2), '#190f26', soft=0.12)
    blob_glb('frog_eye', [(ey, 44, 1400, {'rough': 0.06, 'emissive': (0.12, 0.1, 0.02)})])
    tg = Blob(0.08).capsule((0, 0, 0), (0, 0, 1), 0.14, '#ff5c8a', 0.11).sphere((0, 0, 1.02), 0.2, '#ff5c8a')
    blob_glb('frog_tongue', [(tg, 60, 900, {'rough': 0.2})])

    N, N2, IV = '#27355f', '#3d5596', '#efe0b8'
    b = Blob(0.2).ellipsoid((0, 1.75, -0.5), (2.15, 1.35, 2.6), N).ellipsoid((0, 1.2, -0.3), (1.8, 0.8, 2.3), '#171e36')
    for s in (-1, 1):
        b.ellipsoid((s * 0.95, 2.45, -0.8), (1.1, 0.75, 1.95), N2, k=0.12, rot=(0, 0, s * -0.35))
    b.paint((0, 3.1, -0.8), (0.09, 0.7, 2.3), '#ff8a20', soft=0.4)
    for i in range(10):
        s = -1 if i % 2 else 1
        b.paint((s * (0.8 + (i % 3) * 0.35), 3.0 - (i % 3) * 0.28, -1.9 + (i // 2) * 0.6), (0.2, 0.3, 0.2), '#ffb45a', soft=0.3)
    blob_glb('beetle_body', [(b, 100, 10000, {'rough': 0.18, 'metal': 0.7})])
    core = Blob(0).ellipsoid((0, 0, 0), (0.6, 0.38, 0.85), '#ff6a1a')
    blob_glb('beetle_core', [(core, 32, 900, {'emissive': (1, 0.25, 0.02), 'strength': 4})])
    hd = Blob(0.15).ellipsoid((0, 0, 0), (1.15, 0.9, 0.95), '#1b2340')
    hd.capsule((0, 0.45, 0.6), (0, 1.35, 1.35), 0.38, IV, 0.24).capsule((0, 1.35, 1.35), (0, 2.35, 1.4), 0.24, IV, 0.03)
    for s in (-1, 1):
        hd.capsule((s * 0.55, -0.35, 0.75), (s * 0.95, -0.4, 1.5), 0.2, IV, 0.11, k=0.08).capsule((s * 0.95, -0.4, 1.5), (s * 0.35, -0.42, 1.9), 0.11, IV, 0.03, k=0.05)
    ey = Blob(0).sphere((-0.6, 0.22, 0.7), 0.25, '#ffb000').sphere((0.6, 0.22, 0.7), 0.25, '#ffb000')
    blob_glb('beetle_head', [(hd, 90, 5000, {'rough': 0.25, 'metal': 0.4}), (ey, 70, 600, {'emissive': (1, 0.5, 0), 'strength': 3.5})])
    for s, name in ((1, 'beetle_leg_r'), (-1, 'beetle_leg_l')):
        leg = Blob(0.1).capsule((0, 0, 0), (s * 0.95, 0.25, 0), 0.32, '#1b2340', 0.24).capsule((s * 0.95, 0.25, 0), (s * 1.45, -0.95, 0.15), 0.24, '#27355f', 0.1)
        blob_glb(name, [(leg, 50, 1200, {'rough': 0.3, 'metal': 0.5})])

    M, M2 = '#3c2868', '#1e1238'
    m = Blob(0.4).ellipsoid((0, 0, 0), (1.35, 1.6, 1.1), M)
    for i in range(9):
        a = i / 9 * math.tau
        x, z = math.cos(a), math.sin(a)
        m.capsule((x * 0.6, -0.9, z * 0.5), (x * 1.3, -2.3 - (i % 3) * 0.4, z * 1.0), 0.45, M2, 0.02, k=0.25)
    blob_glb('morok_body', [(m, 90, 7000, {'rough': 0.55})])
    mh = Blob(0.25).ellipsoid((0, 0.4, 0), (1.65, 1.38, 1.35), M)
    for s in (-1, 1):
        mh.sphere((s * 0.85, 0.1, 0.55), 0.7, M)
        mh.capsule((s * 0.55, 1.45, -0.1), (s * 1.35, 2.5, -0.3), 0.3, M2, 0.14).capsule((s * 1.35, 2.5, -0.3), (s * 1.15, 3.15, -0.2), 0.14, M2, 0.02)
        mh.capsule((s * 1.0, 2.05, -0.22), (s * 1.95, 2.45, -0.25), 0.14, M2, 0.02, k=0.08)
    mh.paint((0, -0.25, 1.3), (0.75, 0.14, 0.4), '#c25aff', soft=0.2)
    eyes = Blob(0).ellipsoid((-0.62, 0.45, 1.3), (0.34, 0.42, 0.16), '#e08cff', rot=(0, -0.3, 0.3)).ellipsoid((0.62, 0.45, 1.3), (0.34, 0.42, 0.16), '#e08cff', rot=(0, 0.3, -0.3))
    blob_glb('morok_head', [(mh, 100, 9000, {'rough': 0.55}), (eyes, 60, 900, {'emissive': (0.7, 0.2, 1), 'strength': 4})])
    hand = Blob(0.2).ellipsoid((0, 0, 0), (0.8, 0.55, 0.75), M)
    for i in range(-1, 2):
        hand.capsule((i * 0.45, -0.1, 0.45), (i * 0.65, -0.75, 1.05), 0.25, M2, 0.06, k=0.12)
    blob_glb('morok_hand', [(hand, 60, 2500, {'rough': 0.5})])
    orb = Blob(0).sphere((0, 0, 0), 0.5, '#9a30e0')
    blob_glb('orb', [(orb, 28, 600, {'emissive': (0.45, 0.05, 0.85), 'strength': 3})])
    orb2 = Blob(0).sphere((0, 0, 0), 0.5, '#60ffd0')
    blob_glb('orb_light', [(orb2, 28, 600, {'emissive': (0.1, 1, 0.7), 'strength': 3})])

    sp = Blob(0.14).ellipsoid((0, 0.55, 0), (0.42, 0.5, 0.38), '#8a6ad8').ellipsoid((0, 1.2, 0), (0.55, 0.48, 0.48), '#8a6ad8')
    for s in (-1, 1):
        sp.capsule((s * 0.3, 1.5, 0), (s * 0.62, 1.95, -0.05), 0.13, '#c8a8ff', 0.02)
        sp.capsule((s * 0.2, 0.25, 0), (s * 0.24, 0.03, 0.1), 0.15, '#6a4ab8', 0.13)
    sp.paint((0, 0.6, 0.35), (0.28, 0.32, 0.2), '#f0e4ff')
    sp.paint((0, 1.08, 0.45), (0.3, 0.18, 0.2), '#f0e4ff')
    ey = Blob(0).ellipsoid((-0.2, 1.24, 0.44), (0.1, 0.13, 0.07), '#1c1034').ellipsoid((0.2, 1.24, 0.44), (0.1, 0.13, 0.07), '#1c1034')
    blob_glb('morok_small', [(sp, 70, 4500, SOFT), (ey, 60, 500, {'rough': 0.1})])


# ─────────────────────────── предметы ───────────────────────────
def gem(name, color, emissive, sx=0.24, sy=0.36, strength=2.5):
    pts = [(0, sy, 0), (sx, 0, 0), (0, 0, sx), (-sx, 0, 0), (0, 0, -sx), (0, -sy, 0)]
    tris = []
    for i in range(4):
        a, b = 1 + i, 1 + (i + 1) % 4
        tris += [(0, b, a), (5, a, b)]
    v, f, n = [], [], []
    for t in tris:
        p = np.array([pts[i] for i in t], np.float32)
        nn = np.cross(p[1] - p[0], p[2] - p[0])
        nn = nn / np.linalg.norm(nn)
        f.append([len(v), len(v) + 1, len(v) + 2])
        v += list(p)
        n += [nn] * 3
    g = Glb()
    g.add(v, f, n, g.material(color=srgb(color), emissive=emissive, strength=strength, rough=0.15, metal=0.3))
    g.save(f'{OUT}/{name}.glb')


def props():
    gem('spark', '#ffd23a', (1.0, 0.62, 0.05), strength=2.2)
    gem('heart_gem', '#6affd0', (0.15, 1.0, 0.65), 0.5, 0.75, 3.5)
    gem('heart_shard', '#ff9ac0', (1.0, 0.3, 0.55), 0.2, 0.3, 3)

    p = Blob(0).box((0, 0, 0), (0.3, 0.4, 0.035), '#fff2d0', r=0.025)
    for i in range(5):
        p.paint((0, 0.22 - i * 0.11, 0.04), (0.2, 0.022, 0.05), '#8a6238', soft=0.2)
    blob_glb('page', [(p, 70, 1500, {'emissive': (0.5, 0.42, 0.22), 'rough': 0.6})])

    t = Blob(0.05).box((0, 0.55, 0), (0.55, 0.55, 0.5), '#8d8272', r=0.14).box((0, 1.5, 0), (0.48, 0.42, 0.45), '#a39784', r=0.16)
    for s in (-1, 1):
        t.ellipsoid((s * 0.55, 1.6, 0), (0.18, 0.28, 0.14), '#8d8272')
    t.ellipsoid((0, 1.38, 0.47), (0.11, 0.16, 0.1), '#a39784', k=0.02)
    t.paint((0, 1.12, 0.45), (0.25, 0.05, 0.15), '#3c342c')
    t.paint((0.2, 1.95, 0.1), (0.5, 0.18, 0.5), '#5c8a38', soft=0.4)
    blob_glb('totem', [(t, 80, 3000, {'rough': 0.95})])
    e = Blob(0).sphere((-0.2, 1.62, 0.46), 0.09, '#60ffd0').sphere((0.2, 1.62, 0.46), 0.09, '#60ffd0')
    blob_glb('totem_eyes', [(e, 60, 300, {'emissive': (0.1, 1, 0.7), 'strength': 4})])

    ring = Blob(0.06).torus((0, 1.9, 0), 1.75, 0.24, '#8a5a30', rot=(math.pi / 2, 0, 0))
    ring.torus((0, 1.9, 0.08), 1.62, 0.1, '#6a3f1e', rot=(math.pi / 2, 0, 0))
    v, f, n, c = ring.mesh(110, 5000)
    g = Glb()
    g.add(v, f, n, g.material(rough=0.9), colors=c)
    lv = Leaves()
    for i in range(46):
        a = i / 46 * math.tau
        if 1.5 * math.pi - 0.5 < a < 1.5 * math.pi + 0.5:
            continue
        lv.leaf(0.55, 0.3, '#2e8b3a', '#8be04e', rng.uniform(-0.6, 0.6), a + rng.uniform(-0.5, 0.9), (math.cos(a) * 1.8, 1.9 + math.sin(a) * 1.8, rng.uniform(-0.15, 0.25)))
    lv.write(g)
    g.save(f'{OUT}/portal.glb')

    for name, col, col2 in (('mush_red', '#ee4350', '#ffffff'), ('mush_blue', '#3aa0ff', '#d8f4ff'), ('mush_purple', '#b255e8', '#ffd8ff')):
        cap = Blob(0.08).ellipsoid((0, 0.6, 0), (1.25, 0.55, 1.25), col)
        cap.cut((0, -1.15, 0), 1.65)
        for i in range(9):
            a, r = i * 2.4, 0.25 + 0.75 * (i % 3) / 2
            cap.paint((math.cos(a) * r, 1.12 - r * r * 0.3, math.sin(a) * r), (0.2, 0.2, 0.2), col2, soft=0.15)
        stem = Blob(0.1).capsule((0, -0.1, 0), (0, 0.6, 0), 0.5, '#f8ecd2', 0.38)
        blob_glb(name, [(cap, 80, 4000, {'rough': 0.3}), (stem, 40, 900, {'rough': 0.8})])
    glow = Blob(0.05).ellipsoid((0, 0.55, 0), (0.45, 0.22, 0.45), '#7affea')
    glow.cut((0, -0.1, 0), 0.62)
    glow.capsule((0, 0, 0), (0.05, 0.5, 0), 0.09, '#d8fff6', 0.07, k=0.02)
    blob_glb('mush_glow', [(glow, 48, 900, {'emissive': (0.1, 0.9, 0.75), 'strength': 2.0})])

    for name, col, col2 in (('flower_pink', '#ff4f9a', '#ffd0e8'), ('flower_orange', '#ff8a20', '#ffe48a'), ('flower_violet', '#9a5cff', '#e8d8ff')):
        g = Glb()
        lv = Leaves()
        for i in range(8):
            lv.leaf(1.0, 0.55, col2, col, i * math.tau / 8, 0.45 + (i % 2) * 0.15, (0, 0.5, 0), droop=0.25, curl=0.35)
        for i in range(5):
            lv.leaf(1.25, 0.42, '#2a7a30', '#5cbc44', i * math.tau / 5 + 0.3, 0.1, (0, 0.05, 0), droop=0.35)
        lv.write(g)
        v, f, n, c = Blob(0.03).sphere((0, 0.56, 0), 0.22, '#ffe040').capsule((0, 0, 0), (0, 0.5, 0), 0.07, '#3f8f3a').mesh(48, 700)
        g.add(v, f, n, g.material(rough=0.6), colors=c)
        g.save(f'{OUT}/{name}.glb')

    pad = Blob(0).ellipsoid((0, -0.09, 0), (1.3, 0.11, 1.3), '#3fa04a')
    pad.cut((0, 0, 1.55), 0.55)
    for i in range(9):
        a = i / 9 * math.tau
        pad.paint((math.cos(a) * 0.62, 0, math.sin(a) * 0.62), (0.05 + abs(math.cos(a)) * 0.6, 0.2, 0.05 + abs(math.sin(a)) * 0.6), '#7cd460', soft=0.5)
    blob_glb('lilypad', [(pad, 80, 2200, {'rough': 0.35})])

    cr = Blob(0)
    for i, (x, z, h, tilt) in enumerate(((0, 0, 2.6, 0), (0.55, 0.2, 1.8, 0.3), (-0.6, -0.1, 2.0, -0.25), (0.15, 0.5, 1.3, 0.1))):
        cr.capsule((x, 0, z), (x + tilt, h, z), 0.36, '#8ae8ff', 0.05)
    blob_glb('crystal', [(cr, 56, 1400, {'emissive': (0.05, 0.35, 0.55), 'strength': 0.9, 'rough': 0.08, 'metal': 0.2})])

    th = Blob(0.04)
    for i in range(16):
        a, r = i * 2.4, 0.15 + (i % 4) * 0.22
        base = np.array((math.cos(a) * r, 0, math.sin(a) * r))
        tip = base * 1.35 + np.array((0, 0.6 + (i % 3) * 0.2, 0))
        th.capsule(base, tip, 0.13, '#5a2a52', 0.008)
        th.paint(tip, (0.16, 0.2, 0.16), '#ff6a5a', soft=0.3)
    blob_glb('thorns', [(th, 70, 2800, {'rough': 0.45})])

    bar = Blob(0.03).capsule((-3.6, 0, 0), (3.6, 0, 0), 0.3, '#8a5a30').sphere((-3.6, 0, 0), 0.45, '#5a2a52').sphere((3.6, 0, 0), 0.45, '#5a2a52')
    for i in range(-5, 6):
        a = i * 1.3
        if i:
            bar.capsule((i * 0.65, 0, 0), (i * 0.65, math.cos(a) * 0.62, math.sin(a) * 0.62), 0.1, '#f0e0b0', 0.008, k=0.02)
    blob_glb('spinner', [(bar, 120, 4000, {'rough': 0.6})])

    post = Blob(0.08).capsule((0, -0.5, 0), (0, 1.0, 0), 0.42, '#7a4f2a', 0.34)
    post.torus((0, 0.55, 0), 0.38, 0.07, '#4fae3a', k=0)
    blob_glb('post', [(post, 40, 900, {'rough': 0.95})])

    st = Blob(0.12).box((0, 1.2, 0), (1.45, 1.2, 1.45), '#8a7c6a', r=0.3)
    for s in (-1, 1):
        st.paint((s * 0.6, 1.35, 1.45), (0.28, 0.18, 0.3), '#2a1a10', soft=0.15)
    st.paint((0, 0.6, 1.45), (0.75, 0.14, 0.3), '#2a1a10', soft=0.15)
    st.paint((0, 2.4, 0), (1.6, 0.35, 1.6), '#587a34', soft=0.3)
    blob_glb('stomper', [(st, 72, 2600, {'rough': 0.95})])

    gy = Blob(0.1).torus((0, 0.1, 0), 0.85, 0.3, '#3a2c28')
    blob_glb('vent', [(gy, 56, 1200, {'rough': 0.95})])
    lava = Blob(0).ellipsoid((0, 0.04, 0), (0.75, 0.1, 0.75), '#ff5a10')
    blob_glb('vent_glow', [(lava, 36, 500, {'emissive': (1, 0.22, 0.01), 'strength': 4})])
    fl = Blob(0.35).capsule((0, 0, 0), (0, 1.6, 0), 0.72, '#ff7a18', 0.45).capsule((0, 1.6, 0), (0.1, 3.4, 0), 0.45, '#ffd040', 0.05)
    blob_glb('flame', [(fl, 36, 700, {'emissive': (1, 0.35, 0.03), 'strength': 3.5, 'alpha': 0.72})])

    seed = Blob(0.15).sphere((0, 0, 0), 1.9, '#8a5226')
    for i in range(30):
        y = 1 - 2 * (i + 0.5) / 30
        r = math.sqrt(1 - y * y)
        a = i * 2.39996
        d = np.array((math.cos(a) * r, y, math.sin(a) * r))
        seed.capsule(d * 1.75, d * 2.3, 0.3, '#d89a48', 0.03)
    blob_glb('boulder_seed', [(seed, 90, 6000, {'rough': 0.8})])

    cn = Blob(0.2).capsule((0, -0.1, 0), (0, 0.9, 0), 0.75, '#3f8f3a', 1.0)
    cn.cut((0, 1.9, 0), 1.1)
    g = Glb()
    v, f, n, c = cn.mesh(56, 2000)
    g.add(v, f, n, g.material(rough=0.5), colors=c)
    lv = Leaves()
    for i in range(9):
        lv.leaf(1.1, 0.6, '#ff5a3c', '#ffd84a', i * math.tau / 9, 0.75, (math.cos(i * math.tau / 9) * 0.7, 0.85, -math.sin(i * math.tau / 9) * 0.7), curl=0.4)
    lv.write(g)
    g.save(f'{OUT}/cannon.glb')

    rope = Blob(0.02)
    for i in range(20):
        rope.capsule((math.sin(i * 0.9) * 0.05, -i * 0.3, math.cos(i * 0.7) * 0.05), (math.sin((i + 1) * 0.9) * 0.05, -(i + 1) * 0.3, math.cos((i + 1) * 0.7) * 0.05), 0.075, '#4a7a2a')
    g = Glb()
    v, f, n, c = rope.mesh(120, 1800)
    g.add(v, f, n, g.material(rough=0.9), colors=c)
    lv = Leaves()
    for i in range(1, 18, 2):
        lv.leaf(0.36, 0.2, '#2e8b3a', '#8be04e', i * 2.4, -0.2, (0, -i * 0.3, 0))
    lv.write(g)
    g.save(f'{OUT}/vine.glb')
    knob = Blob(0.1).sphere((0, 0, 0), 0.3, '#ffcf40').torus((0, 0, 0), 0.42, 0.07, '#4a7a2a', k=0)
    blob_glb('vine_knot', [(knob, 40, 900, {'emissive': (0.5, 0.3, 0.02), 'strength': 1.5})])

    hw = Blob(0.25).ellipsoid((0, 1.3, 0), (1.9, 1.5, 1.9), '#c89a62')
    hw.cut((0, -1.6, 0), 2.0).cut((0, 0.5, 2.2), 0.95)
    hw.paint((0, 0.5, 1.6), (0.75, 0.95, 0.6), '#3a2414', soft=0.12)
    g = Glb()
    v, f, n, c = hw.mesh(70, 3500)
    g.add(v, f, n, g.material(rough=0.95), colors=c)
    lv = Leaves()
    for ring_i, (cnt, y, rad, ln) in enumerate(((16, 2.4, 0.5, 2.5), (11, 2.9, 0.2, 1.9), (6, 3.25, 0.0, 1.2))):
        for i in range(cnt):
            a = i * math.tau / cnt + ring_i * 0.3
            lv.leaf(ln, ln * 0.42, '#a8d84e', '#3f9a3a', a, -0.35 - ring_i * 0.15, (math.cos(a) * rad, y, -math.sin(a) * rad), droop=0.25, curl=0.2)
    lv.write(g)
    g.save(f'{OUT}/hut.glb')


# ─────────────────────────── растения и ландшафт ───────────────────────────
def plants():
    for name, c1, c2, count, ln, wd in (('banana', '#2f8a32', '#a6e24a', 9, 3.4, 1.3), ('palm_bush', '#1f6e4a', '#5ec27a', 13, 2.4, 0.55), ('red_bush', '#8a1f4a', '#ff7a5a', 11, 1.9, 0.75)):
        g = Glb()
        lv = Leaves()
        for i in range(count):
            a = i * 2.39996
            lift = 0.55 + rng.uniform(-0.2, 0.55)
            lv.leaf(ln * rng.uniform(0.75, 1.1), wd, c1, c2, a, lift, (0, 0.1, 0), droop=0.75, curl=0.25, n=14)
        lv.write(g)
        g.save(f'{OUT}/{name}.glb')

    for k in range(3):
        g = Glb()
        lv = Leaves()
        greens = [('#144d24', '#3f9a3a'), ('#1f6a2a', '#77c23c'), ('#0f4a3a', '#2f9a6a')][k]
        for i in range(150):
            y = rng.uniform(-0.45, 1)
            r = math.sqrt(max(0, 1 - y * y))
            a = rng.uniform(0, math.tau)
            d = np.array((math.cos(a) * r, y * 0.6, -math.sin(a) * r))
            lv.leaf(rng.uniform(1.5, 2.4), 1.1, greens[0], greens[1], a, rng.uniform(-0.7, 0.35), d * 3.2, droop=0.35, n=6, m=3)
        lv.write(g, rough=0.7)
        g.save(f'{OUT}/canopy{k}.glb')

    g = Glb()
    lv = Leaves()
    for s in range(4):
        x, z = rng.uniform(-1.2, 1.2), rng.uniform(-0.4, 0.4)
        ln = rng.uniform(4, 8)
        for i in range(int(ln * 3)):
            lv.leaf(0.55, 0.32, '#1c5e28', '#67b83c', i * 2.2, -0.7, (x + math.sin(i * 0.7) * 0.15, -i / 3, z), n=5, m=3)
        for i in range(int(ln * 2)):
            lv.leaf(0.55, 0.05, '#3a5a22', '#3a5a22', 0, -math.pi / 2, (x + math.sin(i * 1.05) * 0.15, -i / 2, z), n=2, m=2, curl=0)
    lv.write(g, rough=0.7)
    g.save(f'{OUT}/hanging.glb')

    # гигантские стволы с корнями и корой
    for k, (rad, h, lean) in enumerate(((1.6, 34, 1.5), (2.4, 40, -2.0), (1.1, 26, 3.0))):
        rows, cols = 40, 24
        P = np.zeros((rows, cols + 1, 3))
        U = np.zeros((rows, cols + 1, 2))
        for i in range(rows):
            t = i / (rows - 1)
            y = t * h
            for j in range(cols + 1):
                a = j / cols * math.tau
                flare = 1 + max(0, 1 - t * 6) ** 2 * (0.9 + 0.7 * max(0, math.sin(a * 5 + k)) ** 3)
                bump = 1 + 0.12 * float(vnoise(np.array((math.cos(a) * 2.2, y * 0.25, math.sin(a) * 2.2)), k))
                r = rad * (1 - 0.45 * t) * flare * bump
                P[i, j] = (math.cos(a) * r + lean * math.sin(t * 2.2), y, -math.sin(a) * r + lean * 0.4 * math.sin(t * 3.7))
                U[i, j] = (j / cols * 4, -y / 4)
        v, f = grid_mesh(P)
        n = smooth_normals(v, f)
        if np.mean(np.sum(n * (v - np.array((0, h / 2, 0))) * (1, 0, 1), axis=1)) < 0:
            f, n = f[:, ::-1], -n
        col = (0.45 + 0.55 * np.clip(v[:, 1] / 14, 0, 1))[:, None] * np.ones((1, 3))
        g = Glb()
        g.add(v, f, n, g.material(tex='../tex/bark_brown_02_col.jpg', normal='../tex/bark_brown_02_nor.jpg', rough=0.95), colors=col, uvs=U.reshape(-1, 2))
        g.save(f'{OUT}/trunk{k}.glb')

    # далёкие горы
    for k in range(2):
        rows, cols = 18, 36
        P = np.zeros((rows, cols + 1, 3))
        for i in range(rows):
            t = i / (rows - 1)
            for j in range(cols + 1):
                a = j / cols * math.tau
                nz = float(vnoise(np.array((math.cos(a) * 2.5, t * 5, math.sin(a) * 2.5)), 11 + k))
                r = (1 - t ** 1.7) * (1 + 0.35 * nz) * 20 + (0 if i == rows - 1 else 0.6)
                if j == cols:
                    nz = float(vnoise(np.array((2.5, t * 5, 0.0)), 11 + k))
                    r = (1 - t ** 1.7) * (1 + 0.35 * nz) * 20 + (0 if i == rows - 1 else 0.6)
                P[i, j] = (math.cos(a) * r, t * (34 + k * 12), -math.sin(a) * r)
        v, f = grid_mesh(P)
        n = smooth_normals(v, f)
        t = np.clip(v[:, 1] / (34 + k * 12), 0, 1)
        nz = vnoise(v * 0.25, 3)
        green = np.array(srgb('#2f6e3c'))[None] * (1 - t[:, None]) + np.array(srgb('#6fae5a'))[None] * t[:, None]
        rock = np.array(srgb('#6a6a72'))
        col = np.where((nz > 0.25)[:, None], rock, green)
        g = Glb()
        g.add(v, f, n, g.material(rough=1.0), colors=col)
        g.save(f'{OUT}/mountain{k}.glb')

    # руины
    col = Blob(0.05).capsule((0, 0.4, 0), (0, 4.6, 0), 0.6, '#a8a08c', 0.5)
    col.box((0, 0.25, 0), (0.85, 0.25, 0.85), '#968e7a', r=0.08).box((0, 4.9, 0), (0.8, 0.28, 0.8), '#968e7a', r=0.08)
    col.cut((0.6, 3.1, 0.3), 0.3).cut((-0.55, 1.6, 0.2), 0.22)
    col.paint((0.2, 5.1, 0.2), (0.9, 0.3, 0.9), '#5c8a38', soft=0.5).paint((-0.5, 0.7, 0.3), (0.6, 0.8, 0.6), '#5c8a38', soft=0.5)
    blob_glb('column', [(col, 90, 4000, {'rough': 0.95})])
    br = Blob(0.1).ellipsoid((0, 0.25, 0), (0.42, 0.3, 0.42), '#6a5a4a').capsule((0, -1.4, 0), (0, 0.1, 0), 0.14, '#4a3c30', 0.2)
    br.cut((0, 0.72, 0), 0.4)
    fire = Blob(0.15).capsule((0, 0.35, 0), (0, 0.75, 0), 0.22, '#ff9a20', 0.03)
    blob_glb('torch', [(br, 56, 1200, {'rough': 0.8}), (fire, 36, 400, {'emissive': (1, 0.42, 0.04), 'strength': 4.5})])


# ─────────────────────────── острова-платформы ───────────────────────────
THEMES = {
    't1': dict(top='forrest_ground_01', side='mossy_rock', grass='#8fd65a', lip='#6cc23e', rock='#c8c0b0'),
    't2': dict(top='brown_mud_leaves_01', side='aerial_rocks_02', grass='#9ac8a0', lip='#4fae8a', rock='#a8c0b8'),
    't3': dict(top='rocks_ground_05', side='rock_wall_10', grass='#e8b080', lip='#c86a30', rock='#a07868'),
    't4': dict(top='medieval_blocks_02', side='mossy_rock', grass='#b0b8e8', lip='#5a5aa8', rock='#8a86b0'),
}
BOXES = [(3, 3), (4, 4), (5, 5), (6, 6), (8, 8), (10, 10), (12, 12), (4, 10), (6, 12), (8, 16), (3, 8), (10, 20), (16, 16)]
ROUNDS = [1.2, 1.8, 2.5, 4, 15, 22]


def outline(w, l, round_r=None):
    """Точки контура сверху и наружные нормали."""
    pts, nrm = [], []
    if round_r:
        n = max(20, int(math.tau * round_r / 0.8))
        for i in range(n):
            a = i / n * math.tau
            pts.append((math.cos(a) * round_r, -math.sin(a) * round_r))
            nrm.append((math.cos(a), -math.sin(a)))
    else:
        c = min(0.7, w * 0.18, l * 0.18)
        hx, hz = w / 2, l / 2
        corners = [(hx - c, -(hz - c), 0), (-(hx - c), -(hz - c), 1), (-(hx - c), hz - c, 2), (hx - c, hz - c, 3)]
        for k, (cx, cz, q) in enumerate(corners):
            for i in range(5):
                a = (q + i / 4) * math.pi / 2
                pts.append((cx + math.cos(a) * c, cz - math.sin(a) * c))
                nrm.append((math.cos(a), -math.sin(a)))
            nx, nz, qq = corners[(k + 1) % 4]
            a = (qq) * math.pi / 2
            p0 = np.array(pts[-1])
            p1 = np.array((nx + math.cos(a) * c, nz - math.sin(a) * c))
            d = np.linalg.norm(p1 - p0)
            for s in range(1, max(1, int(d / 0.9))):
                t = s / max(1, int(d / 0.9))
                pts.append(tuple(p0 * (1 - t) + p1 * t))
                nrm.append(nrm[-1])
    return np.array(pts), np.array(nrm)


def island(name, th, w, l, round_r=None):
    pts, nrm = outline(w, l, round_r)
    n = len(pts)
    size = round_r * 2 if round_r else min(w, l)
    depth = min(0.8 + size * 0.28, 4.5)
    g = Glb()
    top_m = g.material(tex=f'../tex/{th["top"]}_col.jpg', normal=f'../tex/{th["top"]}_nor.jpg', rough=0.92)
    side_m = g.material(tex=f'../tex/{th["side"]}_col.jpg', normal=f'../tex/{th["side"]}_nor.jpg', rough=0.95)
    lip_m = g.material(rough=0.85, double=True)

    # верх: ровный (по нему ходят), с пятнами цвета
    rings = max(3, int(size / 2.2))
    scales = np.linspace(1, 0, rings + 1)[:-1]
    P = np.array([np.column_stack([pts[:, 0] * s, np.zeros(n), pts[:, 1] * s]) for s in scales] + [np.zeros((n, 3))])
    v, f = grid_mesh(P, wrap=True)
    a, b, c = v[f[:, 0]], v[f[:, 1]], v[f[:, 2]]
    if np.sum(np.cross(b - a, c - a)[:, 1]) < 0:
        f = f[:, ::-1]
    tint = np.array(srgb(th['grass']))
    nz = vnoise(v * 0.35, 5)[:, None]
    col = tint * (1 + 0.35 * nz)
    edge = np.zeros(len(v))
    edge[:n] = 1
    col = col * (1 - 0.15 * edge[:, None])
    g.add(v, f, np.tile((0, 1, 0), (len(v), 1)), top_m, colors=np.clip(col * 1.35, 0, 1), uvs=v[:, [0, 2]] / 3.0)

    # свисающая кромка мха и травы
    jag = 0.16 + 0.34 * np.abs(vnoise(np.column_stack([pts[:, 0], np.zeros(n), pts[:, 1]]) * 1.7, 9)) + (np.arange(n) % 2) * 0.1
    ring = lambda off, y: np.column_stack([pts[:, 0] + nrm[:, 0] * off, np.full(n, y) if np.isscalar(y) else y, pts[:, 1] + nrm[:, 1] * off])
    P = np.array([ring(0, 0.0), ring(0.11, -0.04), ring(0.13, -0.15), ring(0.07, -0.15 - jag)])
    v, f = grid_mesh(P, wrap=True)
    nm = smooth_normals(v, f)
    if np.mean(np.sum(nm[:, [0, 2]] * np.tile(nrm, (4, 1)), axis=1)) < 0:
        f, nm = f[:, ::-1], -nm
    lip = np.array(srgb(th['lip']))
    col = lip * (np.array([1.35, 1.2, 1.0, 0.75]).repeat(n)[:, None]) * (1 + 0.3 * vnoise(v * 1.3, 2)[:, None])
    g.add(v, f, nm, lip_m, colors=np.clip(col, 0, 1))

    # скалистое основание
    nr = 9
    P = np.zeros((nr, n, 3))
    for i in range(nr):
        t = i / (nr - 1)
        y = -0.05 - t * depth
        shrink = 1 - 0.55 * t ** 2.2
        for j in range(n):
            p = pts[j] * shrink
            q = np.array((pts[j, 0] * 0.55, y * 0.9, pts[j, 1] * 0.55))
            off = (float(vnoise(q, 21)) * 0.55 + float(vnoise(q * 2.7, 22)) * 0.22) * min(1, i * 0.6) * min(1.0, size / 4)
            off = min(off, 0.35) - 0.03
            P[i, j] = (p[0] + nrm[j, 0] * off, y + (float(vnoise(q * 1.7, 23)) * 0.3 if i > 1 else 0), p[1] + nrm[j, 1] * off)
    P = np.concatenate([P, P[:, :1]], axis=1)
    per = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(np.vstack([pts, pts[:1]]), axis=0), axis=1))])
    U = np.stack([np.tile(per / 3.0, (nr, 1)), -P[:, :, 1] / 3.0], axis=-1)
    v, f = grid_mesh(P)
    nm = smooth_normals(v, f)
    out_dir = np.tile(np.vstack([nrm, nrm[:1]]), (nr, 1))
    if np.mean(np.sum(nm[:, [0, 2]] * out_dir, axis=1)) < 0:
        f, nm = f[:, ::-1], -nm
    ao = np.clip(1 + v[:, 1] / (depth * 1.25), 0.25, 1)[:, None]
    g.add(v, f, nm, side_m, colors=np.clip(np.array(srgb(th['rock'])) * ao * 1.3, 0, 1), uvs=U.reshape(-1, 2))
    bottom = P[-1, :-1]
    center = np.array((0, -depth - min(1.6, size * 0.25), 0))
    v = np.vstack([bottom, center]).astype(np.float32)
    f = np.array([[j, (j + 1) % n, n] for j in range(n)], np.int32)
    nm = smooth_normals(v, f)
    if nm[-1, 1] > 0:
        f, nm = f[:, ::-1], -nm
    g.add(v, f, nm, side_m, colors=np.tile(np.array(srgb(th['rock'])) * 0.3, (len(v), 1)), uvs=v[:, [0, 2]] / 3.0)
    g.save(f'{OUT}/{name}.glb')


def planks(name, w, l):
    g = Glb()
    m = g.material(tex='../tex/brown_planks_05_col.jpg', normal='../tex/brown_planks_05_nor.jpg', rough=0.85)

    def box(cx, cy, cz, hx, hy, hz, tone, uoff):
        faces = [((1, 0, 0), (0, 0, 1), (0, 1, 0)), ((-1, 0, 0), (0, 0, -1), (0, 1, 0)), ((0, 1, 0), (1, 0, 0), (0, 0, -1)),
                 ((0, -1, 0), (1, 0, 0), (0, 0, 1)), ((0, 0, 1), (-1, 0, 0), (0, 1, 0)), ((0, 0, -1), (1, 0, 0), (0, 1, 0))]
        h = np.array((hx, hy, hz))
        for nn, a, b in faces:
            nn, a, b = np.array(nn), np.array(a), np.array(b)
            if np.dot(np.cross(a, b), nn) < 0:
                a = -a
            v = np.array([(nn - a - b), (nn + a - b), (nn + a + b), (nn - a + b)]) * h + (cx, cy, cz)
            uv = np.column_stack([v @ np.abs(a), v @ np.abs(b)]) / 2.0 + uoff
            g.add(v, [[0, 1, 2], [0, 2, 3]], np.tile(nn, (4, 1)), m, colors=np.full((4, 3), tone), uvs=uv)

    cnt = max(2, int(round(l / 0.6)))
    step = l / cnt
    for i in range(cnt):
        z = -l / 2 + (i + 0.5) * step
        box(rng.uniform(-0.05, 0.05), -0.1, z, w / 2, 0.1, step / 2 - 0.025, rng.uniform(0.75, 1.0), rng.uniform(0, 3))
    for s in (-1, 1):
        box(s * (w / 2 - 0.25), -0.34, 0, 0.14, 0.13, l / 2 - 0.05, 0.5, 1.0)
    g.save(f'{OUT}/{name}.glb')


def fname(x):
    return str(x).replace('.', '_')


def islands():
    for key, th in THEMES.items():
        for w, l in BOXES:
            island(f'isl_{key}_{w}x{l}', th, w, l)
        for r in ROUNDS:
            island(f'isl_{key}_r{fname(r)}', th, r * 2, r * 2, r)
    for w, l in ((3, 3), (4, 4), (2, 6), (5, 5), (3, 8)):
        planks(f'plank_{w}x{l}', w, l)


if __name__ == '__main__':
    import sys
    for fn in [globals()[a] for a in sys.argv[1:]] or [miko, hats, creatures, bosses, props, plants, islands]:
        fn()
        print('ok', fn.__name__, flush=True)
    print(len(os.listdir(OUT)), 'моделей,', sum(os.path.getsize(f'{OUT}/{f}') for f in os.listdir(OUT)) // 1024, 'КБ')
