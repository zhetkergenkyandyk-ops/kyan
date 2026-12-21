# Декорации трасс: здания, трибуны, контейнеры, краны, фонари, вода
import os, math
import numpy as np
import glb
from glb import Mat, Mesh
from track import tmat, sample_h
from qscene import N, C, model

def wallbox(mesh, mat, roof, c, s, rot, uv=(21.0, 42.0)):
    """Здание: стены с UV по метрам (uv — размер одной текстуры фасада), крыша отдельно"""
    c = np.asarray(c, float); hx, hy, hz = np.asarray(s, float) / 2; R = np.asarray(rot)
    def quad(m, P, n, U):
        P = np.array(P) @ R.T + c; Nn = np.repeat([np.array(n) @ R.T], 4, 0)
        m.add(mat if m is mesh else roof, P, Nn, U, [0, 1, 2, 0, 2, 3])
    W = [((hx, -hy, hz), (hx, -hy, -hz), (hx, hy, -hz), (hx, hy, hz), (1, 0, 0), 2 * hz),
         ((-hx, -hy, -hz), (-hx, -hy, hz), (-hx, hy, hz), (-hx, hy, -hz), (-1, 0, 0), 2 * hz),
         ((-hx, -hy, hz), (hx, -hy, hz), (hx, hy, hz), (-hx, hy, hz), (0, 0, 1), 2 * hx),
         ((hx, -hy, -hz), (-hx, -hy, -hz), (-hx, hy, -hz), (hx, hy, -hz), (0, 0, -1), 2 * hx)]
    for a, b, cc, d, n, w in W:
        quad(mesh, [a, b, cc, d], n, [(0, 2 * hy / uv[1]), (w / uv[0], 2 * hy / uv[1]), (w / uv[0], 0), (0, 0)])
    mesh.add(roof, np.array([(-hx, hy, hz), (hx, hy, hz), (hx, hy, -hz), (-hx, hy, -hz)]) @ R.T + c, np.repeat([np.array((0, 1, 0)) @ R.T], 4, 0),
             [(0, 0), (2 * hx / 8, 0), (2 * hx / 8, 2 * hz / 8), (0, 2 * hz / 8)], [0, 1, 2, 0, 2, 3])

class Occ:
    """Сетка занятости, чтобы постройки не пересекались"""
    def __init__(self, size, cell=4.0): self.c = cell; self.n = int(size / cell); self.g = np.zeros((self.n, self.n), bool); self.o = size / 2
    def _rc(self, pts):
        ij = ((np.asarray(pts) + self.o) / self.c).astype(int); return np.clip(ij, 0, self.n - 1)
    def rect(self, c, ax, az, hx, hz):
        u = np.linspace(-1, 1, max(2, int(hx * 2 / self.c) + 2)); v = np.linspace(-1, 1, max(2, int(hz * 2 / self.c) + 2))
        U, V = np.meshgrid(u, v); P = c[None, :] + (U.ravel()[:, None] * hx) * ax[None, :] + (V.ravel()[:, None] * hz) * az[None, :]
        return self._rc(P)
    def free(self, ij): return not self.g[ij[:, 1], ij[:, 0]].any()
    def mark(self, ij): self.g[ij[:, 1], ij[:, 0]] = True

def line_frame(line, i):
    t = np.array([line.t2[i, 0], line.t2[i, 1]]); r = np.array([line.r2[i, 0], line.r2[i, 1]]); return t, r

def clear_of_road(line, pts, min_d):
    d, _ = line.tree.query(pts); return (d > min_d).all()

def rot_y(ax2):
    """Матрица 3×3: локальная X вдоль ax2 (x,z), Y вверх"""
    x = np.array([ax2[0], 0, ax2[1]]); y = np.array([0, 1, 0.]); z = np.cross(x, y)
    return np.stack([x, y, z], 1)

def city_blocks(T, R, root, rng, outdir, res, night=True, max_h=140, min_h=18, spacing=26, rows=3, lights=True):
    line = R['line']; h = R['h']; size = R['size']; hw = T['width'] / 2
    occ = Occ(size); mats = [tmat('fac%d' % k, 'facade%d' % k, emit=night, emissive=(1, 1, 1) if night else None) for k in range(4)]
    roof = tmat('roof', 'concrete', color=(0.4, 0.4, 0.42, 1))
    mesh = Mesh(); cnt = 0
    # тротуар у дороги занят
    for i in range(0, line.n, 3):
        ij = occ._rc([line.xz[i] + line.r2[i] * o for o in np.linspace(-hw - 10, hw + 10, 9)]); occ.mark(ij)
    for row in range(rows):
        for i in range(0, line.n, int(spacing / line.ds)):
            for side in (-1, 1):
                t, r = line_frame(line, i)
                w = rng.uniform(18, 36); dpt = rng.uniform(16, 32); ht = rng.uniform(min_h, max_h) * (0.55 + 0.45 * rng.random()) * (1 + row * 0.25)
                d = hw + T.get('runoff', 6) + 7 + dpt / 2 + row * 42 + rng.uniform(0, 6)
                c2 = line.xz[i] + r * side * d
                ij = occ.rect(c2, t, r, w / 2 + 2, dpt / 2 + 2)
                if not occ.free(ij): continue
                corners = [c2 + t * w / 2 * a + r * dpt / 2 * b for a in (-1, 1) for b in (-1, 1)]
                if not clear_of_road(line, np.array(corners + [c2]), hw + T.get('runoff', 6) + 4): continue
                occ.mark(ij)
                y0 = float(min(sample_h(h, size, p[0], p[1]) for p in corners)) - 1
                k = int(rng.integers(4))
                wallbox(mesh, mats[k], roof, (c2[0], y0 + ht / 2, c2[1]), (w, ht, dpt), rot_y(t))
                cnt += 1
    glb.write(os.path.join(outdir, 'city.glb'), [('city', mesh, None)])
    root.add(model('City', res + 'city.glb'))
    print('зданий', cnt)

def street_lights(T, R, root, rng, outdir, res, every=34.0, light_every=2, energy=6.0, color=(1.0, 0.82, 0.55), both=True, rng_light=28.0):
    """Фонари: столбы + светящиеся плафоны (одна модель) и точечные источники"""
    line = R['line']; hw = T['width'] / 2; mesh = Mesh()
    pole = tmat('pole', 'galv', metal=1, rough=1)
    lamp = Mat('lamp', color=(1, 1, 1, 1), rough=0.4, emissive=tuple(c * 12 for c in color))
    off = hw + T.get('runoff', 6) - 0.6
    k = 0
    for j, i in enumerate(range(0, line.n, int(every / line.ds))):
        for side in ((-1, 1) if both else (1 if j % 2 else -1,)):
            if both and (j + (side > 0)) % 2: continue
            t, r = line_frame(line, i); b = line.xz[i] + r * side * off; y = R['hr'][i] - 0.2
            rot = rot_y(t)
            glb.cylinder(mesh, pole, (b[0], y + 5, b[1]), 0.12, 10, seg=10)
            arm = b - r * side * 1.6
            glb.box(mesh, pole, ((b[0] + arm[0]) / 2, y + 10, (b[1] + arm[1]) / 2), (0.12, 0.12, 3.2), rot=rot)
            glb.box(mesh, lamp, (arm[0], y + 9.9, arm[1]), (0.5, 0.12, 0.9), rot=rot)
            if k % light_every == 0:
                root('L%d' % k, 'OmniLight3D', position=(float(arm[0]), float(y + 9.4), float(arm[1])), light_energy=energy, light_color=C(*color), omni_range=rng_light, light_size=0.3)
            k += 1
    glb.write(os.path.join(outdir, 'lights.glb'), [('lights', mesh, None)])
    root.add(model('Lamps', res + 'lights.glb'))

def water(T, R, root, rng, outdir, res, level=0.0, color=(0.03, 0.16, 0.2, 0.75), ice=False, size=None):
    s = size or R['size'] * 4
    if ice:
        root('Ice', 'MeshInstance3D', mesh=5, plane_size=(s, s), position=(0.0, level, 0.0), albedo_color=C(0.75, 0.85, 0.95), roughness=0.08, metallic=0.0)
    else:
        root('Water', 'MeshInstance3D', mesh=5, plane_size=(s, s), position=(0.0, level, 0.0), albedo_color=C(*color), roughness=0.03, transparency=2, water=True, cast_shadow=False)

def grandstands(T, R, root, rng, outdir, res, n_stands=4):
    """Трибуны со зрителями вдоль главной прямой, боксы, вышка"""
    line = R['line']; hw = T['width'] / 2; mesh = Mesh()
    conc = tmat('gs_conc', 'concrete'); crowd = tmat('crowd', 'crowd', rough=0.9); roofm = tmat('gs_roof', 'wall_dark', metal=0.6, rough=0.5)
    glass = Mat('gs_glass', color=(0.1, 0.14, 0.18, 1), metal=0.9, rough=0.05)
    off = hw + T.get('runoff', 6) + 3
    for s in range(n_stands):
        i0 = int((40 + s * 70) / line.ds) % line.n
        side = 1 if s % 2 == 0 else -1
        t, r = line_frame(line, i0); c2 = line.xz[i0] + r * side * (off + 9); y = R['hr'][i0]
        rot = rot_y(t); L = 60.0
        # ступени
        for k in range(8):
            d = 2 + k * 2.0
            p = line.xz[i0] + r * side * (off + d)
            glb.box(mesh, conc, (p[0], y + 0.6 + k * 1.2 / 2, p[1]), (L, 0.6 + k * 1.2, 2.0), rot=rot)
        # зрители — наклонная плоскость
        a = line.xz[i0] + r * side * (off + 1.5); b = line.xz[i0] + r * side * (off + 17.5)
        P = np.array([(a - t * L / 2), (a + t * L / 2), (b + t * L / 2), (b - t * L / 2)])
        P3 = np.array([[p[0], y + (1.5 if q < 2 else 10.3), p[1]] for q, p in enumerate(P)])
        if side > 0: P3 = P3[[1, 0, 3, 2]]
        mesh.add(crowd, P3, glb.calc_normals(P3, [0, 1, 2, 0, 2, 3]), [(0, 2), (L / 50, 2), (L / 50, 0), (0, 0)], [0, 1, 2, 0, 2, 3])   # зрители ~0,5 м шириной, ряды по 1 м (мельче — муар)
        # крыша и опоры
        rp = line.xz[i0] + r * side * (off + 12)
        glb.box(mesh, roofm, (rp[0], y + 15, rp[1]), (L + 4, 0.5, 20), rot=rot)
        for q in (-1, 0, 1):
            pp = line.xz[i0] + r * side * (off + 20) + t * q * L / 2.2
            glb.box(mesh, roofm, (pp[0], y + 7.5, pp[1]), (0.6, 15, 0.6), rot=rot)
    # боксы на противоположной стороне от первой трибуны
    i0 = int(20 / line.ds) % line.n; t, r = line_frame(line, i0)
    for k in range(10):
        i = (i0 + int(k * 14 / line.ds)) % line.n; t, r = line_frame(line, i)
        p = line.xz[i] + r * -1 * (off + 10); y = R['hr'][i]
        wallbox(mesh, conc, roofm, (p[0], y + 3.5, p[1]), (13.5, 7, 14), rot_y(t), uv=(14, 7))
        g = line.xz[i] + r * -1 * (off + 2.9)
        glb.box(mesh, glass, (g[0], y + 5.5, g[1]), (12.5, 2.2, 0.2), rot=rot_y(t))
    glb.write(os.path.join(outdir, 'stands.glb'), [('stands', mesh, None)])
    root.add(model('Stands', res + 'stands.glb'))

def port(T, R, root, rng, outdir, res):
    """Контейнерный терминал: штабеля контейнеров, портальные краны, склады"""
    line = R['line']; h = R['h']; size = R['size']; hw = T['width'] / 2
    occ = Occ(size); mesh = Mesh()
    cm = [tmat('cont%d' % k, 'container%d' % k, metal=0.6, rough=1) for k in range(6)]
    craneM = Mat('crane', color=(0.85, 0.45, 0.08, 1), metal=0.5, rough=0.5)
    roof = tmat('wh_roof', 'galv', metal=1, rough=1); whm = tmat('wh', 'facade3')
    for i in range(0, line.n, 3):
        occ.mark(occ._rc([line.xz[i] + line.r2[i] * o for o in np.linspace(-hw - 9, hw + 9, 9)]))
    cnt = 0
    for i in range(0, line.n, int(14 / line.ds)):
        for side in (-1, 1):
            if rng.random() < 0.25: continue
            t, r = line_frame(line, i)
            nst = int(rng.integers(1, 5)); d = hw + T.get('runoff', 6) + 6 + rng.uniform(0, 40)
            c2 = line.xz[i] + r * side * d
            ij = occ.rect(c2, t, r, 7.5, 6.5)
            if not occ.free(ij) or not clear_of_road(line, np.array([c2 + t * 6.5, c2 - t * 6.5, c2]), hw + T.get('runoff', 6) + 4): continue
            occ.mark(ij); y = float(sample_h(h, size, c2[0], c2[1]))
            for row in range(2):
                for lvl in range(nst - (row and rng.random() < .5)):
                    p = c2 + r * (row - 0.5) * 2.6
                    glb.box(mesh, cm[int(rng.integers(6))], (p[0], y + 1.3 + lvl * 2.6, p[1]), (12.2, 2.59, 2.45), uvscale=1 / 12.2, rot=rot_y(t))
                    cnt += 1
    # краны
    for k in range(8):
        i = int(rng.integers(line.n)); t, r = line_frame(line, i); side = rng.choice([-1, 1])
        c2 = line.xz[i] + r * side * (hw + 60 + rng.uniform(0, 40)); y = float(sample_h(h, size, c2[0], c2[1])); rot = rot_y(t)
        for a in (-1, 1):
            for b in (-1, 1):
                p = c2 + t * a * 9 + r * b * 12
                glb.box(mesh, craneM, (p[0], y + 22, p[1]), (1.2, 44, 1.2), rot=rot)
        for b in (-1, 1):
            p = c2 + r * b * 12; glb.box(mesh, craneM, (p[0], y + 44, p[1]), (20, 1.5, 1.5), rot=rot)
        boom = c2 + r * side * 10
        glb.box(mesh, craneM, (boom[0], y + 46, boom[1]), (2.2, 2.2, 1), rot=rot)
        bc = c2 + r * 8 * side
        glb.box(mesh, craneM, (bc[0], y + 46, bc[1]), (2.0, 2.0, 2.0), rot=rot)
        for b in (-1, 1):
            p = c2 + t * b * 2; q = c2 + r * side * -30
            mid = (p + q) / 2 + r * side * 25
            glb.box(mesh, craneM, (mid[0], y + 47, mid[1]), (2.0, 1.6, 75), rot=np.stack([np.array([t[0], 0, t[1]]), [0, 1, 0], np.array([r[0], 0, r[1]])], 1))
    # склады
    for k in range(16):
        i = int(rng.integers(line.n)); t, r = line_frame(line, i); side = rng.choice([-1, 1])
        w, dd, ht = rng.uniform(50, 90), rng.uniform(30, 50), rng.uniform(10, 16)
        c2 = line.xz[i] + r * side * (hw + T.get('runoff', 6) + 20 + dd / 2 + rng.uniform(0, 60))
        ij = occ.rect(c2, t, r, w / 2 + 2, dd / 2 + 2)
        if not occ.free(ij) or not clear_of_road(line, np.array([c2 + t * w / 2 + r * dd / 2, c2 - t * w / 2 - r * dd / 2, c2 + t * w / 2 - r * dd / 2, c2 - t * w / 2 + r * dd / 2]), hw + 10): continue
        occ.mark(ij); y = float(sample_h(h, size, c2[0], c2[1])) - 0.5
        wallbox(mesh, whm, roof, (c2[0], y + ht / 2, c2[1]), (w, ht, dd), rot_y(t), uv=(21, 42))
    print('контейнеров', cnt); T['_occ'] = occ   # занятость — для наполнения (бочки и ящики не влезут в постройки)
    glb.write(os.path.join(outdir, 'port.glb'), [('port', mesh, None)])
    root.add(model('Port', res + 'port.glb'))
