"""Оружие в руке, перчатка, белый фургон и мелкий реквизит → game/assets/models/*.glb.
Ориентация: «вперёд» = −Z, начало координат оружия — в месте хвата."""
import json, struct, sys
from pathlib import Path
import numpy as np
from skimage.measure import marching_cubes
import fast_simplification

ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT))
from monsterkit.geom import V, Prim, tube, bezier, ellipsoid, torus, sheet, normals, norm, sdf_grid

OUT = ROOT.parent / 'game' / 'assets' / 'models'


def mat(col, rough=0.5, metal=0.0, glow=None, alpha=1.0):
    lin = lambda c: [(x / 255.0) ** 2.2 for x in c]
    m = {'pbrMetallicRoughness': {'baseColorFactor': lin(col) + [alpha], 'metallicFactor': metal, 'roughnessFactor': rough},
         'doubleSided': True}
    if glow:
        s = max(glow)
        m['emissiveFactor'] = [g / s for g in glow]
        m['extensions'] = {'KHR_materials_emissive_strength': {'emissiveStrength': s}}
    if alpha < 1:
        m['alphaMode'] = 'BLEND'
    return m


class Model:
    def __init__(self):
        self.groups = {}

    def add(self, mesh, m, flat=False):
        v, f = np.asarray(mesh[0], float), np.asarray(mesh[1], int)
        if flat:
            v = v[f].reshape(-1, 3); f = np.arange(len(v)).reshape(-1, 3)
        key = json.dumps(m, sort_keys=True)
        g = self.groups.setdefault(key, [[], [], [], 0, m])
        g[0].append(v); g[1].append(f + g[3]); g[2].append(normals(v, f)); g[3] += len(v)

    def box(self, c, h, m, rot=None):
        c = np.array(c, float); h = np.array(h, float)
        vs, fs = [], []
        for ax in range(3):
            for s in (-1, 1):
                u, w = (ax + 1) % 3, (ax + 2) % 3
                q = []
                for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                    p = np.zeros(3); p[ax] = s * h[ax]; p[u] = a * h[u]; p[w] = b * h[w]
                    q.append(p)
                if s < 0:
                    q = q[::-1]
                n = len(vs); vs += q; fs += [(n, n + 1, n + 2), (n, n + 2, n + 3)]
        v = np.array(vs)
        if rot is not None:
            v = v @ np.asarray(rot).T
        self.add((v + c, np.array(fs)), m)

    def cyl(self, a, b, r, m, sides=20, r2=None):
        a = np.array(a, float); b = np.array(b, float); r2 = r if r2 is None else r2
        d = norm(b - a); e = min(np.linalg.norm(b - a) * 0.02, r * 0.1)
        v, f = tube([a, a + d * e, b - d * e, b], [r * 0.94, r, r2, r2 * 0.94], sides)
        self.add((v, f), m)

    def tube(self, pts, radii, m, sides=10):
        pts = [np.array(p, float) for p in pts]
        if np.isscalar(radii):
            radii = [radii] * len(pts)
        self.add(tube(pts, radii, sides), m)

    def ball(self, c, r, m, seg=18):
        r = V(r, r, r) if np.isscalar(r) else V(*r)
        self.add(ellipsoid(np.array(c, float), r, seg, seg // 2 + 2), m)

    def ring(self, c, R, r, m, axis=(0, 1, 0), seg=24, sx=1.0):
        self.add(torus(np.array(c, float), R, r, np.array(axis, float), seg, 8, sx), m)

    def sdf(self, prims, step, m, tris=8000):
        F, lo = sdf_grid(prims, step)
        v, f, _, _ = marching_cubes(F, 0.0, spacing=(step,) * 3)
        v = v + lo; f = f[:, ::-1]
        if len(f) > tris:
            vs, fs = fast_simplification.simplify(v.astype(np.float32), f.astype(np.int32), target_reduction=1 - tris / len(f))
            v, f = np.asarray(vs, float), np.asarray(fs, int)
        # ориентация: объём по формуле Гаусса должен быть положительным
        vol = np.einsum('ij,ij->', v[f[:, 0]], np.cross(v[f[:, 1]], v[f[:, 2]]))
        if vol < 0:
            f = f[:, ::-1]
        self.add((v, f), m)

    def save(self, name):
        bin_ = bytearray(); views = []; acc = []

        def put(arr, typ, ctype, target, mm=False):
            while len(bin_) % 4:
                bin_.append(0)
            data = arr.tobytes()
            views.append({'buffer': 0, 'byteOffset': len(bin_), 'byteLength': len(data), 'target': target}); bin_.extend(data)
            a = {'bufferView': len(views) - 1, 'componentType': ctype, 'count': len(arr), 'type': typ}
            if mm:
                a['min'] = arr.min(0).tolist(); a['max'] = arr.max(0).tolist()
            acc.append(a); return len(acc) - 1

        prims, mats = [], []
        for vs, fs, ns, _, m in self.groups.values():
            v = np.concatenate(vs).astype(np.float32); n = np.concatenate(ns).astype(np.float32); f = np.concatenate(fs).astype(np.uint32)
            mats.append(m)
            prims.append({'attributes': {'POSITION': put(v, 'VEC3', 5126, 34962, True), 'NORMAL': put(n, 'VEC3', 5126, 34962)},
                          'indices': put(f.reshape(-1), 'SCALAR', 5125, 34963), 'material': len(mats) - 1})
        js = {'asset': {'version': '2.0'}, 'scene': 0, 'scenes': [{'nodes': [0]}], 'nodes': [{'mesh': 0, 'name': name}],
              'meshes': [{'primitives': prims}], 'materials': mats, 'accessors': acc, 'bufferViews': views,
              'buffers': [{'byteLength': len(bin_)}], 'extensionsUsed': ['KHR_materials_emissive_strength']}
        while len(bin_) % 4:
            bin_.append(0)
        js['buffers'][0]['byteLength'] = len(bin_)
        j = json.dumps(js, separators=(',', ':')).encode()
        while len(j) % 4:
            j += b' '
        with open(OUT / (name + '.glb'), 'wb') as fh:
            fh.write(struct.pack('<III', 0x46546C67, 2, 12 + 8 + len(j) + 8 + len(bin_)))
            fh.write(struct.pack('<II', len(j), 0x4E4F534A)); fh.write(j)
            fh.write(struct.pack('<II', len(bin_), 0x004E4942)); fh.write(bin_)


SILVER = mat((214, 214, 222), 0.22, 1.0)
STEEL = mat((150, 150, 156), 0.35, 1.0)
IRON = mat((66, 62, 62), 0.55, 0.9)
BRASS = mat((188, 148, 62), 0.3, 1.0)
WOOD = mat((104, 66, 34), 0.6)
DWOOD = mat((62, 38, 22), 0.55)
BLACK = mat((18, 18, 20), 0.4)
RUBBER = mat((28, 28, 28), 0.8)
WHITE = mat((232, 232, 228), 0.7)
CLOTH = mat((150, 122, 86), 0.95)
LEATHER = mat((66, 40, 24), 0.6)
RED = mat((150, 18, 14), 0.4)
PAPER = mat((214, 196, 156), 0.9)


def rx(a):
    c, s = np.cos(a), np.sin(a)
    return np.array([[1, 0, 0], [0, c, -s], [0, s, c]])


def ry(a):
    c, s = np.cos(a), np.sin(a)
    return np.array([[c, 0, s], [0, 1, 0], [-s, 0, c]])


def rz(a):
    c, s = np.cos(a), np.sin(a)
    return np.array([[c, -s, 0], [s, c, 0], [0, 0, 1]])


# ---------------------------------------------------------------- рука в перчатке
def hand():
    M = Model()
    glove = mat((42, 30, 22), 0.55)
    sleeve = mat((44, 48, 40), 0.95)
    P = []

    def cap(a, b, r1, r2, k=0.008):
        P.append(Prim('cap', None, 0, k=k, a=V(*a), b=V(*b), r1=r1, r2=r2))
    # ладонь справа от хвата (ось хвата — вертикаль в начале координат)
    P.append(Prim('ell', None, 0, k=0.015, c=V(0.036, -0.012, 0.012), r=V(0.024, 0.052, 0.036)))
    cap((0.04, -0.03, 0.03), (0.075, -0.09, 0.11), 0.034, 0.038, 0.02)
    for i in range(4):   # пальцы обхватывают спереди
        y = 0.025 - i * 0.022
        cap((0.036, y, -0.006), (0.012, y, -0.034), 0.0115, 0.0105)
        cap((0.012, y, -0.034), (-0.022, y, -0.022), 0.0105, 0.0095)
        cap((-0.022, y, -0.022), (-0.028, y, 0.002), 0.0095, 0.0085)
    cap((0.032, 0.03, 0.028), (0.0, 0.042, 0.03), 0.0135, 0.012)     # большой
    cap((0.0, 0.042, 0.03), (-0.024, 0.042, 0.01), 0.012, 0.0095)
    M.sdf(P, 0.0035, glove, 4000)
    S = [Prim('cap', None, 0, k=0.01, a=V(0.072, -0.085, 0.1), b=V(0.2, -0.26, 0.38), r1=0.045, r2=0.065)]
    M.sdf(S, 0.006, sleeve, 2500)
    M.ring((0.078, -0.093, 0.114), 0.045, 0.007, LEATHER, (0.39, -0.54, 0.74))
    M.save('hand')


# ---------------------------------------------------------------- оружие
def weapons():
    # святая вода
    M = Model()
    glass = mat((150, 190, 220), 0.03, 0.0, alpha=0.45)
    water = mat((100, 160, 225), 0.05, 0.0, glow=(0.03, 0.09, 0.2))
    M.cyl((0, -0.06, 0), (0, 0.06, 0), 0.036, glass)
    M.cyl((0, -0.055, 0), (0, 0.035, 0), 0.031, water)
    M.cyl((0, 0.06, 0), (0, 0.085, 0), 0.036, glass, r2=0.014)
    M.cyl((0, 0.085, 0), (0, 0.11, 0), 0.014, glass)
    M.cyl((0, 0.108, 0), (0, 0.128, 0), 0.016, WOOD)
    M.box((0, 0.0, -0.037), (0.004, 0.028, 0.001), BRASS); M.box((0, 0.008, -0.037), (0.016, 0.004, 0.001), BRASS)
    M.save('holywater')
    # крест
    M = Model()
    M.box((0, 0.06, 0), (0.013, 0.13, 0.008), SILVER); M.box((0, 0.115, 0), (0.065, 0.013, 0.008), SILVER)
    for p in ((0, 0.19, 0), (0.065, 0.115, 0), (-0.065, 0.115, 0), (0, -0.07, 0)):
        M.ball(p, 0.015, SILVER, 12)
    M.ball((0, 0.115, -0.01), (0.014, 0.014, 0.006), mat((150, 10, 20), 0.05, 0.3, glow=(0.6, 0.02, 0.05)), 12)
    M.save('cross')
    # цепи
    M = Model()
    for i in range(34):
        t = i / 34 * 2 * np.pi * 2.2
        p = V(np.cos(t) * 0.06, i * 0.0035 - 0.03, np.sin(t) * 0.06)
        d = V(-np.sin(t), 0, np.cos(t))
        ax = V(0, 1, 0) if i % 2 else norm(np.cross(d, V(0, 1, 0)))
        M.ring(p, 0.016, 0.0042, IRON, ax, 10)
    for i in range(7):
        M.ring((0.06, -0.05 - i * 0.026, 0), 0.016, 0.0042, IRON, (1, 0, 0) if i % 2 else (0, 0, 1), 10)
    M.ball((0.06, -0.24, 0), 0.02, IRON)
    M.save('chains')
    M = Model()
    M.cyl((0, -0.04, 0.01), (0, 0.09, -0.05), 0.014, mat((236, 236, 246), 0.95, glow=(0.03, 0.03, 0.06)))
    M.cyl((0, -0.01, -0.002), (0, 0.03, -0.02), 0.0155, PAPER)
    M.save('chalk')
    M = Model()
    M.sdf([Prim('ell', None, 0, k=0.02, c=V(0, -0.01, 0), r=V(0.065, 0.075, 0.055)),
           Prim('cap', None, 0, k=0.025, a=V(0, 0.04, 0), b=V(0, 0.09, 0), r1=0.038, r2=0.03)], 0.004, CLOTH, 3000)
    M.ring((0, 0.068, 0), 0.033, 0.005, RED)
    rng = np.random.RandomState(1)
    for i in range(90):
        p = V(rng.randn() * 0.014, 0.093 + rng.rand() * 0.012, rng.randn() * 0.014)
        M.box(p, (0.0032,) * 3, mat((244, 244, 250), 0.25, glow=(0.05, 0.05, 0.06)), rot=ry(rng.rand() * 3) @ rx(rng.rand() * 3))
    M.save('salt')
    # уф-фонарь
    M = Model()
    M.cyl((0, 0, 0.08), (0, 0, -0.06), 0.022, BLACK)
    M.cyl((0, 0, -0.06), (0, 0, -0.11), 0.022, BLACK, r2=0.036)
    M.cyl((0, 0, -0.109), (0, 0, -0.113), 0.031, mat((130, 60, 255), 0.02, 0.2, glow=(1.2, 0.3, 3.2)))
    for z in (0.03, 0.045, 0.06):
        M.ring((0, 0, z), 0.0225, 0.0025, STEEL, (0, 0, 1))
    M.box((0, 0.024, -0.02), (0.008, 0.004, 0.012), RED)
    M.save('uvlamp')
    # зеркало
    M = Model()
    M.cyl((0, -0.1, 0), (0, 0.02, 0), 0.015, SILVER)
    M.ball((0, -0.11, 0), 0.02, SILVER)
    M.ball((0, 0.13, 0), (0.092, 0.112, 0.012), SILVER, 28)
    M.ball((0, 0.13, -0.008), (0.078, 0.098, 0.008), mat((235, 240, 250), 0.01, 1.0), 28)
    for i in range(14):
        a = i / 14 * 2 * np.pi
        M.ball((np.cos(a) * 0.089, 0.13 + np.sin(a) * 0.108, -0.006), 0.009, BRASS, 10)
    M.save('mirror')
    M = Model()
    M.cyl((0, -0.03, 0), (0, 0.06, 0), 0.016, DWOOD)
    M.tube([(0, -0.035, 0), (0, -0.055, 0), (0, -0.08, 0), (0, -0.11, 0), (0, -0.125, 0)], [0.012, 0.03, 0.04, 0.052, 0.068], BRASS, 24)
    M.ring((0, -0.125, 0), 0.066, 0.006, BRASS)
    M.ball((0, -0.135, 0), 0.015, IRON)
    M.ring((0, 0.072, 0), 0.015, 0.004, BRASS, (0, 0, 1))
    M.save('bell')
    M = Model()
    M.ring((0, 0.09, 0), 0.022, 0.005, BRASS, (0, 0, 1))
    for a in (0, 2.1, 4.2):
        M.tube([(0, 0.07, 0), (np.cos(a) * 0.052, -0.1, np.sin(a) * 0.052)], 0.0022, BRASS, 6)
    M.ball((0, -0.14, 0), (0.06, 0.05, 0.06), BRASS, 24)
    M.ball((0, -0.102, 0), (0.042, 0.038, 0.042), BRASS, 20)
    for i in range(8):
        a = i / 8 * 2 * np.pi
        M.ball((np.cos(a) * 0.054, -0.133, np.sin(a) * 0.054), 0.008, mat((255, 130, 30), 0.5, glow=(2.4, 0.8, 0.1)), 8)
    M.cyl((0, -0.19, 0), (0, -0.21, 0), 0.02, BRASS, r2=0.036)
    M.box((0, -0.048, 0), (0.004, 0.02, 0.004), BRASS); M.box((0, -0.043, 0), (0.013, 0.004, 0.004), BRASS)
    M.save('censer')
    M = Model()
    rng = np.random.RandomState(3)
    dry = mat((128, 116, 62), 0.95)
    for i in range(34):
        a = rng.rand() * 6.3; r = rng.rand() * 0.016
        p0 = V(np.cos(a) * r, -0.07, np.sin(a) * r)
        p2 = V(np.cos(a) * r * 6 + rng.randn() * 0.015, 0.12 + rng.rand() * 0.08, np.sin(a) * r * 4 - 0.02)
        M.tube([p0, (p0 + p2) / 2 + V(0, 0.01, 0), p2], [0.0028, 0.0022, 0.001], dry, 5)
        M.ball(p2, 0.0065 + rng.rand() * 0.004, mat((150, 76, 30), 0.6), 8)
    for y in (-0.03, -0.015, 0.0):
        M.ring((0, y, 0), 0.021, 0.0045, RED)
    M.save('adyraspan')
    # дробовик
    M = Model()
    for x in (-0.017, 0.017):
        M.cyl((x, 0.028, 0.02), (x, 0.028, -0.52), 0.017, IRON)
        M.cyl((x, 0.028, -0.515), (x, 0.028, -0.53), 0.0125, BLACK)
    M.box((0, 0.018, 0.075), (0.037, 0.034, 0.072), STEEL)
    M.box((0, -0.004, -0.17), (0.036, 0.018, 0.12), DWOOD)
    M.tube([(0, 0.0, 0.14), (0, -0.035, 0.2), (0, -0.075, 0.36), (0, -0.095, 0.44)], [0.028, 0.026, 0.042, 0.05], DWOOD, 14)
    M.tube([(0, -0.015, 0.12), (0, -0.05, 0.085), (0, -0.045, 0.05), (0, -0.015, 0.035)], 0.004, IRON, 6)
    M.ball((0, 0.05, -0.51), 0.005, BRASS, 8)
    M.save('shotgun')
    # арбалет
    M = Model()
    M.box((0, 0, -0.08), (0.022, 0.022, 0.24), WOOD)
    M.tube([(0, -0.01, 0.15), (0, -0.05, 0.24), (0, -0.07, 0.36)], [0.022, 0.032, 0.042], WOOD, 12)
    for s in (-1, 1):
        M.tube([(0, 0.012, -0.31), (s * 0.14, 0.012, -0.29), (s * 0.27, 0.012, -0.21)], [0.017, 0.012, 0.007], IRON, 8)
        M.tube([(s * 0.27, 0.014, -0.21), (0, 0.026, -0.02)], 0.0022, WHITE, 5)
    M.cyl((0, 0.031, -0.02), (0, 0.031, -0.34), 0.0065, mat((170, 150, 100), 0.6))
    M.tube([(0, 0.031, -0.34), (0, 0.031, -0.385)], [0.012, 0.0008], SILVER, 6)
    M.tube([(0, -0.02, 0.08), (0, -0.06, 0.06), (0, -0.03, 0.02)], 0.004, IRON, 6)
    M.save('crossbow')
    M = Model()
    M.tube([(0, -0.14, 0.02), (0, -0.02, 0.0), (0, 0.17, -0.04), (0, 0.26, -0.058)], [0.021, 0.024, 0.02, 0.001], mat((150, 120, 76), 0.8), 9)
    for y in (-0.085, -0.07, -0.055):
        M.ring((0, y, 0.01), 0.024, 0.004, LEATHER)
    M.save('stake')
    M = Model()
    for s in (-1, 1):
        M.tube([(s * 0.004, 0.02, 0), (-s * 0.022, 0.18, -0.01)], [0.011, 0.0012], STEEL, 6)
        M.tube([(s * 0.004, 0.02, 0), (s * 0.026, -0.045, 0)], 0.0065, SILVER, 8)
        M.ring((s * 0.035, -0.072, 0), 0.026, 0.0065, SILVER, (0, 0, 1))
    M.ball((0, 0.022, -0.008), 0.009, BRASS, 10)
    M.save('scissors')
    M = Model()   # баллончик
    M.cyl((0, -0.1, 0), (0, 0.075, 0), 0.034, mat((160, 30, 26), 0.3, 0.6))
    M.cyl((0, -0.045, 0), (0, 0.035, 0), 0.0345, mat((226, 210, 180), 0.6))
    M.cyl((0, 0.075, 0), (0, 0.092, 0), 0.026, STEEL, r2=0.012)
    M.box((0, 0.104, -0.006), (0.009, 0.012, 0.014), BLACK)
    M.cyl((0, 0.105, -0.018), (0, 0.105, -0.028), 0.004, WHITE)
    M.save('spraycan')
    M = Model()
    M.cyl((0, -0.1, 0), (0, 0.09, 0), 0.019, RED)
    M.cyl((0, -0.115, 0), (0, -0.1, 0), 0.021, BLACK)
    M.cyl((0, 0.09, 0), (0, 0.108, 0), 0.015, mat((255, 120, 60), 0.6, glow=(4.0, 0.7, 0.2)))
    M.cyl((0, -0.02, 0), (0, 0.04, 0), 0.0198, PAPER)
    M.save('flare')
    M = Model()
    M.cyl((0, -0.055, 0), (0, 0.055, 0), 0.04, STEEL)
    for y in (-0.03, 0.0, 0.03):
        M.ring((0, y, 0), 0.041, 0.004, IRON)
    M.cyl((0, 0.055, 0), (0, 0.078, 0), 0.016, BRASS)
    M.ring((0.02, 0.085, 0), 0.016, 0.003, STEEL, (0, 0, 1))
    M.cyl((0, -0.012, -0.038), (0, -0.012, -0.043), 0.014, mat((255, 250, 220), 0.1, glow=(1.0, 0.9, 0.7)))
    M.save('flashbang')
    M = Model()
    M.box((0, 0, 0), (0.075, 0.052, 0.022), mat((70, 70, 76), 0.45, 0.6))
    M.box((0, 0.008, -0.023), (0.062, 0.026, 0.001), BLACK)
    for x in (-0.03, 0.03):
        M.cyl((x, 0.008, -0.022), (x, 0.008, -0.028), 0.018, BRASS)
        M.cyl((x, 0.008, -0.027), (x, 0.008, -0.031), 0.005, BLACK)
    for i in range(4):
        M.box((-0.045 + i * 0.03, 0.058, 0), (0.011, 0.006, 0.012), STEEL if i else RED)
    M.ball((0.056, -0.028, -0.023), 0.005, mat((255, 30, 20), 0.3, glow=(3.0, 0.1, 0.05)), 8)
    M.save('recorder')
    M = Model()
    skin = mat((222, 196, 178), 0.3); dress = mat((108, 22, 36), 0.9)
    M.ball((0, 0.075, 0), (0.048, 0.055, 0.048), skin)
    M.ball((0, 0.095, 0.008), (0.054, 0.046, 0.054), mat((150, 104, 40), 0.8))
    for x in (-0.017, 0.017):
        M.ball((x, 0.08, -0.043), 0.009, mat((20, 24, 40), 0.05), 10)
    M.ball((0, 0.052, -0.045), (0.012, 0.005, 0.005), RED, 8)
    M.tube([(0, 0.03, 0), (0, -0.03, 0), (0, -0.09, 0)], [0.024, 0.04, 0.07], dress, 16)
    for s in (-1, 1):
        M.tube([(s * 0.02, 0.015, 0), (s * 0.075, -0.03, -0.01)], [0.012, 0.01], skin, 8)
        M.tube([(s * 0.022, -0.085, 0), (s * 0.028, -0.15, 0)], [0.013, 0.011], skin, 8)
        M.ball((s * 0.028, -0.155, -0.008), (0.014, 0.01, 0.022), BLACK, 8)
    M.save('doll')
    M = Model()
    M.cyl((-0.09, 0, 0), (0.09, 0, 0), 0.026, PAPER)
    for x in (-0.1, 0.1):
        M.cyl((x - 0.012, 0, 0), (x + 0.012, 0, 0), 0.014, DWOOD)
        M.ball((x + np.sign(x) * 0.016, 0, 0), 0.016, BRASS, 10)
    M.ring((0, 0, 0), 0.027, 0.006, RED, (1, 0, 0))
    M.ball((0, -0.004, -0.03), (0.018, 0.018, 0.007), RED, 12)
    M.save('scroll')
    M = Model()
    rng = np.random.RandomState(5)
    for i in range(-4, 5):
        x = i * 0.027
        for axis in (0, 1):
            pts = []
            for k in range(9):
                t = (k / 8 - 0.5) * 0.22
                p = V(x, t, 0) if axis == 0 else V(t, x, 0)
                p[2] = -0.05 * (1 - (p[0] ** 2 + p[1] ** 2) / 0.024) + rng.randn() * 0.004
                pts.append(p)
            M.tube(pts, 0.0024, SILVER, 5)
    for a in range(10):
        M.ball((np.cos(a * 0.628) * 0.12, np.sin(a * 0.628) * 0.12, 0.004), 0.011, IRON, 8)
    M.save('net')
    M = Model()
    rng = np.random.RandomState(7)
    bulb = mat((226, 214, 196), 0.55)
    M.tube([(0, 0.12, 0), (0, -0.12, 0)], 0.006, CLOTH, 6)
    for i in range(9):
        a = i * 2.4; y = 0.07 - i * 0.022
        p = V(np.cos(a) * 0.028, y, np.sin(a) * 0.028)
        M.ball(p, (0.027, 0.026, 0.027), bulb, 14)
        M.tube([p + V(0, 0.022, 0), p + V(-p[0] * 0.5, 0.048, -p[2] * 0.5)], [0.008, 0.002], PAPER, 6)
    M.save('garlic')
    M = Model()
    v = np.array([(-0.055, -0.04, 0.008), (0.055, -0.04, 0.008), (0, 0.05, 0.008), (-0.055, -0.04, -0.008), (0.055, -0.04, -0.008), (0, 0.05, -0.008)])
    f = np.array([(0, 1, 2), (5, 4, 3), (0, 3, 4), (0, 4, 1), (1, 4, 5), (1, 5, 2), (2, 5, 3), (2, 3, 0)])
    M.add((v, f), LEATHER, flat=True)
    for i in range(3):
        a, b = v[3 + i] + V(0, 0, -0.001), v[3 + (i + 1) % 3] + V(0, 0, -0.001)
        M.tube([a, b], 0.0035, SILVER, 6)
        M.tube([a, a + V(0, -0.05, 0)], 0.002, RED, 5) if i < 2 else None
    M.ball((0, -0.008, -0.012), 0.012, mat((30, 140, 150), 0.1, 0.4, glow=(0.05, 0.5, 0.5)), 12)
    M.tube([(-0.02, 0.08, 0), (0, 0.05, 0), (0.02, 0.08, 0)], 0.002, LEATHER, 5)
    M.save('tumar')


# ---------------------------------------------------------------- белый фургон
def van(closed=False):
    M = Model()
    paint = mat((226, 228, 230), 0.22, 0.25)
    dirty = mat((150, 140, 124), 0.8)
    trim = mat((26, 26, 28), 0.6)
    glass = mat((26, 40, 52), 0.02, 0.9)
    interior = mat((112, 108, 100), 0.85)
    P = []

    def box(c, h, rnd, k=0.05, sub=False):
        P.append(Prim('box', None, 0, k=k, sub=sub, c=V(*c), h=V(*h) - rnd, round=rnd))  # h — внешние полуразмеры
    # кузов: грузовой отсек и кабина с наклонным лобовым
    box((0, 1.45, 0.75), (0.93, 0.9, 1.62), 0.12)
    box((0, 1.05, -1.45), (0.93, 0.5, 0.75), 0.13)
    P.append(Prim('cap', None, 0, k=0.1, a=V(0, 1.72, -0.95), b=V(0, 1.3, -1.9), r1=0.5, r2=0.3))
    box((0, 1.68, -1.0), (0.87, 0.6, 0.32), 0.1, k=0.15)
    box((0, 1.03, -2.2), (0.9, 0.36, 0.3), 0.14, k=0.12)
    # полость кузова и открытый задний проём
    box((0, 1.47, 0.95), (0.86, 0.8, 1.52), 0.04, k=0.01, sub=True)
    box((0, 1.45, 2.45), (0.82, 0.75, 0.2), 0.04, k=0.01, sub=True)
    for z in (-1.62, 1.55):   # арки колёс
        for x in (-0.95, 0.95):
            P.append(Prim('cap', None, 0, k=0.02, sub=True, a=V(x - 0.25, 0.42, z), b=V(x + 0.25, 0.42, z), r1=0.46, r2=0.46))
    M.sdf(P, 0.024, paint, 26000)
    # пол и обшивка внутри
    M.box((0, 0.668, 0.95), (0.86, 0.012, 1.5), WOOD)
    for x in (-0.72, 0.72):   # кожухи колёс внутри кузова
        M.box((x, 0.72, 1.55), (0.14, 0.05, 0.46), interior)
    M.box((0, 1.47, -0.56), (0.86, 0.8, 0.012), interior)
    for x in (-0.855, 0.855):
        M.box((x, 1.0, 0.95), (0.008, 0.33, 1.48), interior)
        for y in (1.28, 1.66, 2.02):   # стеллажи для оружия
            M.box((x * 0.82, y, 0.85), (0.15, 0.014, 1.3), DWOOD)
            M.box((x * 0.66, y + 0.035, 0.85), (0.006, 0.022, 1.3), IRON)
        for z in (-0.42, 0.45, 1.3, 2.14):
            M.box((x * 0.96, 1.66, z), (0.016, 0.45, 0.016), IRON)
    M.box((0, 2.255, 0.9), (0.1, 0.012, 0.5), mat((255, 236, 200), 0.4, glow=(2.2, 1.7, 1.1)))
    # колёса
    for z in (-1.62, 1.55):
        for x in (-0.86, 0.86):
            s = np.sign(x)
            M.ring((x, 0.37, z), 0.265, 0.108, RUBBER, (1, 0, 0), 32)
            M.cyl((x - s * 0.05, 0.37, z), (x + s * 0.09, 0.37, z), 0.2, STEEL, 28)
            M.cyl((x + s * 0.09, 0.37, z), (x + s * 0.115, 0.37, z), 0.075, IRON, 16)
            for i in range(6):
                a = i / 6 * 2 * np.pi
                M.ball((x + s * 0.095, 0.37 + np.sin(a) * 0.13, z + np.cos(a) * 0.13), 0.028, BLACK, 8)
    # стёкла
    d = norm(V(0, 1.75 - 1.33, -1.42 + 1.93))
    ang = -np.arctan2(V(0, 0.64, 0).sum(), 0.72)
    M.box((0, 1.78, -1.56), (0.77, 0.012, 0.37), glass, rot=rx(-0.72))
    for x in (-0.935, 0.935):
        M.box((x, 1.77, -1.0), (0.006, 0.28, 0.3), glass)
        M.box((x * 1.002, 1.35, -0.66), (0.004, 0.75, 0.008), trim)      # щель двери кабины
        M.box((x * 1.002, 1.35, -1.42), (0.004, 0.55, 0.008), trim)
        M.box((x * 1.004, 1.42, -0.78), (0.012, 0.016, 0.07), trim)      # ручка
        M.box((x * 1.002, 1.45, 0.55), (0.004, 0.82, 0.008), trim)       # сдвижная дверь
        M.box((x * 1.002, 2.05, 1.25), (0.004, 0.008, 1.0), trim)
        M.box((x * 1.003, 0.82, 0.0), (0.006, 0.055, 0.7), trim)         # молдинг
        M.box((x * 0.998, 0.66, 0.0), (0.004, 0.07, 0.85), dirty)
        M.tube([(x, 1.62, -1.45), (x * 1.18, 1.66, -1.55)], 0.018, trim, 8)
        M.box((x * 1.21, 1.62, -1.56), (0.05, 0.16, 0.055), trim)
    # передок
    M.box((0, 0.74, -2.47), (0.93, 0.13, 0.08), trim)
    M.box((0, 1.04, -2.505), (0.42, 0.12, 0.012), trim)
    for i in range(4):
        M.box((0, 0.96 + i * 0.053, -2.52), (0.4, 0.008, 0.008), STEEL)
    for x in (-0.66, 0.66):
        M.ball((x, 1.07, -2.485), (0.15, 0.105, 0.05), mat((255, 244, 214), 0.05, 0.2, glow=(3.2, 2.8, 2.0)), 20)
        M.ball((x * 1.3, 1.07, -2.45), (0.045, 0.085, 0.04), mat((255, 140, 20), 0.1, glow=(1.0, 0.45, 0.05)), 12)
    M.box((0, 0.74, -2.56), (0.2, 0.055, 0.006), WHITE)
    # задок: распахнутые двери, фонари, бампер, подножка
    for s in (-1, 1):
        hinge = V(s * 0.92, 1.45, 2.38)
        R = ry(0.0 if closed else s * 1.95)
        c = hinge + R @ V(-s * 0.42, 0, 0)
        M.box(c, (0.42, 0.77, 0.028), paint, rot=R)
        M.box(c + R @ V(0, 0.3, 0.031), (0.3, 0.26, 0.004), glass, rot=R)
        if not closed:
            M.box(c + R @ V(0, -0.18, -0.031), (0.36, 0.5, 0.004), interior, rot=R)
        M.box((s * 0.88, 0.98, 2.4), (0.045, 0.17, 0.02), mat((180, 14, 10), 0.1, glow=(1.6, 0.08, 0.04)))
    M.box((0, 0.6, 2.46), (0.9, 0.07, 0.1), trim)
    M.box((0, 0.45, -0.0), (0.6, 0.1, 2.0), trim)
    # надпись газеты: плашка на борту
    for x in (-0.937, 0.937):
        M.box((x, 1.62, 1.35), (0.004, 0.14, 0.62), mat((24, 22, 26), 0.4))
        for i in range(9):
            M.box((x * 1.004, 1.62, 0.87 + i * 0.12), (0.003, 0.075 if i % 3 else 0.095, 0.036), mat((170, 20, 18), 0.4))
    M.save('van_closed' if closed else 'van')


# ---------------------------------------------------------------- реквизит
def props():
    stone = mat((118, 114, 104), 0.95)
    M = Model()   # балбал
    P = [Prim('cap', None, 0, k=0.08, a=V(0, 0.0, 0), b=V(0, 1.05, 0), r1=0.27, r2=0.22),
         Prim('ell', None, 0, k=0.04, c=V(0, 1.42, -0.01), r=V(0.19, 0.25, 0.17)),
         Prim('cap', None, 0, k=0.02, a=V(-0.12, 1.47, -0.17), b=V(0.12, 1.47, -0.17), r1=0.028, r2=0.028),
         Prim('cap', None, 0, k=0.02, a=V(0, 1.46, -0.18), b=V(0, 1.34, -0.19), r1=0.022, r2=0.035),
         Prim('cap', None, 0, k=0.01, a=V(-0.06, 1.28, -0.16), b=V(0.06, 1.28, -0.16), r1=0.016, r2=0.016),
         Prim('cap', None, 0, k=0.02, a=V(-0.26, 0.92, -0.06), b=V(0.02, 0.7, -0.24), r1=0.06, r2=0.05),
         Prim('cap', None, 0, k=0.02, a=V(0.26, 0.92, -0.06), b=V(-0.02, 0.62, -0.24), r1=0.06, r2=0.05),
         Prim('ell', None, 0, k=0.02, c=V(0, 0.68, -0.26), r=V(0.07, 0.09, 0.06))]
    M.sdf(P, 0.016, stone, 5000)
    M.save('balbal')
    for n, (w, h, round_) in enumerate(((0.32, 0.55, True), (0.26, 0.45, False), (0.36, 0.7, True))):
        M = Model()
        P = [Prim('box', None, 0, k=0.01, c=V(0, h / 2, 0), h=V(w - 0.02, h / 2 - 0.02, 0.055), round=0.02)]
        if round_:
            P.append(Prim('cap', None, 0, k=0.01, a=V(0, h, -0.05), b=V(0, h, 0.05), r1=w, r2=w))
            P.append(Prim('box', None, 0, k=0.01, sub=True, c=V(0, h, -0.16), h=V(0.02, 0.17, 0.07), round=0.004))
            P.append(Prim('box', None, 0, k=0.01, sub=True, c=V(0, h + 0.05, -0.16), h=V(0.1, 0.02, 0.07), round=0.004))
        else:
            P.append(Prim('box', None, 0, k=0.02, c=V(0, h + 0.16, 0), h=V(0.05, 0.2, 0.04), round=0.012))
            P.append(Prim('box', None, 0, k=0.02, c=V(0, h + 0.22, 0), h=V(0.18, 0.045, 0.04), round=0.012))
        P.append(Prim('box', None, 0, k=0.02, c=V(0, 0.04, 0), h=V(w + 0.05, 0.05, 0.13), round=0.02))
        M.sdf(P, 0.014, stone, 3000)
        M.save('grave%d' % (n + 1))
    M = Model()   # шатёр цирка: красно-белые клинья
    n = 24; R = 9.0; H1 = 3.2; H2 = 7.5
    for i in range(n):
        a0, a1 = i / n * 2 * np.pi, (i + 1) / n * 2 * np.pi
        col = mat((150, 26, 24), 0.9) if i % 2 else mat((196, 184, 160), 0.9)
        p = lambda a, r, y: V(np.sin(a) * r, y, np.cos(a) * r)
        if 0 < i < n - 1 or True:
            if i not in (n // 2 - 1, n // 2):   # вход
                M.add(sheet([[p(a0, R, H1), p(a1, R, H1)], [p(a0, R * 1.02, 0), p(a1, R * 1.02, 0)]]), col, flat=True)
        M.add(sheet([[p(a0, 0.3, H2), p(a1, 0.3, H2)], [p(a0, R * 0.55, H1 + 1.6), p(a1, R * 0.55, H1 + 1.6)], [p(a0, R, H1), p(a1, R, H1)]]), col, flat=True)
        M.tube([p(a0, R, H1), p((a0 + a1) / 2, R, H1 - 0.35), p(a1, R, H1)], 0.05, mat((188, 148, 62), 0.5, 0.6), 6)
    M.cyl((0, 0, 0), (0, H2 + 0.5, 0), 0.12, DWOOD)
    M.save('tent')


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    hand(); weapons(); van(); van(True); props()
    print('моделей:', len(list(OUT.glob('*.glb'))), 'всего %.1f МБ' % (sum(p.stat().st_size for p in OUT.glob('*.glb')) / 1e6))


if __name__ == '__main__':
    main()
