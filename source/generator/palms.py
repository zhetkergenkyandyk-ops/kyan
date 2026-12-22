# Пальмы (кокосовые): изогнутый ствол с кольцами, крона из перистых листьев (альфа-маска), сухие листья, кокосы.
# python3 palms.py → $GAME/models/palm_<k>.glb (текстуры — общие в tex/m); в phm_info.jsonl — размеры для расстановки
import sys, os, json, math
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import glb
from glb import Mesh, Mat

GAME = os.environ.get('GAME', '/tmp/claude-0/s/276993531840/scratchpad/game')
glb.SHARED_DIR = os.path.join(GAME, 'tex', 'm')
T = 'out/tex/'

def frame(d):
    d = d / np.linalg.norm(d); a = np.array([1.0, 0, 0]) if abs(d[0]) < 0.9 else np.array([0, 0, 1.0])
    x = np.cross(d, a); x /= np.linalg.norm(x); z = np.cross(x, d); return x, z

def trunk(m, mat, path, r0, r1, seg=12):
    P, N, UV, I = [], [], [], []; n = len(path); L = 0
    for i in range(n):
        d = path[min(i + 1, n - 1)] - path[max(i - 1, 0)]; x, z = frame(d)
        if i: L += np.linalg.norm(path[i] - path[i - 1])
        r = r0 + (r1 - r0) * i / (n - 1); r *= 1 + 0.25 * max(0, 1 - i / 3)   # расширение у земли
        for k in range(seg + 1):
            a = k / seg * 2 * math.pi; nr = x * math.cos(a) + z * math.sin(a)
            P.append(path[i] + nr * r); N.append(nr); UV.append((k / seg * 2, L / 2.2))
    for i in range(n - 1):
        for k in range(seg):
            a = i * (seg + 1) + k; b = a + seg + 1; I += [a, b, a + 1, a + 1, b, b + 1]
    m.add(mat, P, N, UV, I)

def frond(m, mat, base, d0, length, width, droop, twist, rng, segs=10):
    """лист: полоса вдоль дуги, сложенная «домиком» по жилке; d0 — горизонтальное направление"""
    d0 = d0 / np.linalg.norm(d0); side = np.cross(np.array([0, 1.0, 0]), d0); side /= np.linalg.norm(side)
    P, N, UV, I = [], [], [], []
    pts = []; p = base.copy(); el = rng.uniform(0.35, 0.95)   # начальный подъём
    for s in range(segs + 1):
        t = s / segs; ang = el - droop * t ** 1.4
        pts.append(p.copy()); p = p + (d0 * math.cos(ang) + np.array([0, 1.0, 0]) * math.sin(ang)) * (length / segs)
    for s in range(segs + 1):
        t = s / segs; q = pts[s]; fw = pts[min(s + 1, segs)] - pts[max(s - 1, 0)]; fw /= np.linalg.norm(fw)
        up = np.cross(side, fw); up /= np.linalg.norm(up)
        w = width * math.sin(min(t * 1.15, 1) * math.pi) ** 0.6 * (1 - 0.3 * t) + 0.04
        fold = 0.22 + 0.12 * t   # «домик»: края ниже жилки
        tw = twist * t
        sd = side * math.cos(tw) + up * math.sin(tw)
        for k, (u, o) in enumerate(((-1, 0), (0, 1), (1, 0))):
            pos = q + sd * (u * w) - up * (abs(u) * w * fold) + up * 0.02 * o
            P.append(pos); UV.append(((u + 1) / 2, t)); N.append(up + sd * u * 0.3)
    for s in range(segs):
        a = s * 3; b = a + 3
        I += [a, b, a + 1, a + 1, b, b + 1, a + 1, b + 1, a + 2, a + 2, b + 1, b + 2]
    N = [n / np.linalg.norm(n) for n in N]
    m.add(mat, P, N, UV, I)

def palm(seed, height, lean, bend, out):
    rng = np.random.default_rng(seed)
    bark = Mat('palmbark', albedo=T + 'palmbark_albedo.png', normal=T + 'palmbark_normal.png', rough=0.9)
    leaf = Mat('frond%d' % (seed % 2), albedo=T + 'frond%d_albedo.png' % (seed % 2), rough=0.55, mask=True, double=True)
    dry = Mat('frond_dry', albedo=T + 'frond_dry_albedo.png', rough=0.8, mask=True, double=True)
    nut = Mat('coconut', color=(0.22, 0.18, 0.08, 1), rough=0.6)
    m = Mesh()
    yaw = rng.uniform(0, 2 * math.pi); hd = np.array([math.cos(yaw), 0, math.sin(yaw)])
    n = 22; path = []
    for i in range(n):
        t = i / (n - 1); off = hd * (lean * height * t ** 1.6 + bend * math.sin(t * math.pi) * 0.6)
        path.append(np.array([0, height * t, 0]) + off + np.array([0, 0, 0]))
    path = np.array(path); top = path[-1]
    trunk(m, bark, path, 0.3, 0.19)
    # «капуста» под кроной
    glb.cylinder(m, bark, top + [0, -0.1, 0], 0.22, 0.6, seg=10)
    nf = int(rng.integers(20, 26))
    for k in range(nf):
        a = k / nf * 2 * math.pi + rng.uniform(-0.15, 0.15); d0 = np.array([math.cos(a), 0, math.sin(a)])
        frond(m, leaf, top + [0, 0.15, 0], d0, rng.uniform(4.4, 6.0), rng.uniform(1.1, 1.4), rng.uniform(1.4, 2.4), rng.uniform(-0.4, 0.4), rng)
    for k in range(int(rng.integers(3, 6))):   # сухие висят вниз
        a = rng.uniform(0, 2 * math.pi); d0 = np.array([math.cos(a), 0, math.sin(a)])
        frond(m, dry, top + [0, -0.1, 0], d0, rng.uniform(2.5, 3.4), 0.6, 3.0, 0.0, rng, segs=6)
    for k in range(int(rng.integers(3, 7))):
        a = rng.uniform(0, 2 * math.pi); p = top + np.array([math.cos(a) * 0.28, -0.25 - rng.uniform(0, 0.2), math.sin(a) * 0.28])
        glb.cylinder(m, nut, p, 0.12, 0.22, seg=8)
    glb.write(out, [('palm', m, None)])
    P = np.concatenate([np.concatenate(e[1]) for e in m.parts.values()]); mn, mx = P.min(0), P.max(0)
    return dict(size=[round(float(v), 2) for v in mx - mn], min=[round(float(v), 2) for v in mn])

if __name__ == '__main__':
    os.chdir(os.path.dirname(os.path.abspath(__file__)))
    d = os.path.join(GAME, 'models'); os.makedirs(d, exist_ok=True)
    info = []
    for k, (h, lean, bend) in enumerate([(9.0, 0.08, 0.6), (11.5, 0.15, 1.2), (7.5, 0.03, 0.3), (13.0, 0.22, 1.6)]):
        inf = palm(70 + k, h, lean, bend, os.path.join(d, 'palm_%d.glb' % k)); inf['id'] = 'palm_%d' % k; info.append(inf)
        os.makedirs('phm', exist_ok=True)
        import shutil; shutil.copy(os.path.join(d, 'palm_%d.glb' % k), os.path.join('phm', 'palm_%d.glb' % k))
    lines = [l for l in open('phm_info.jsonl', encoding='utf-8') if not l.startswith('{"id": "palm_') and not l.startswith('{"id":"palm_')]
    with open('phm_info.jsonl', 'w', encoding='utf-8') as f:
        f.writelines(lines)
        for i in info: f.write(json.dumps({'id': i['id'], 'size': i['size'], 'min': i['min'], 'tris': 0, 'mats': [], 'meshes': 1, 'mb': 0}) + '\n')
    print(info)
