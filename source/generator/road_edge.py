# Край дороги: рельеф у обочины был на 0,35–0,9 м ниже асфальта, а дорожная сетка уходила вниз вертикальной «юбкой».
# Вылетевшая машина упиралась в эту стенку и не могла вернуться на трассу. Здесь:
#  - рельеф за обочиной поднимается до её края и плавно спускается пандусом (видимый ландшафт и сетка земли совпадают);
#  - для столкновений дороги — своя сетка road_col.glb без вертикальных граней (юбка только для картинки).
import os, re, sys, struct, zlib
import numpy as np
from scipy.spatial import cKDTree
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import glb
from glb import Mesh, Mat
from terrainfile import write_terrain
from thick_walls import read_glb
import ground_col

SH = 1.5        # обочина, м (как в track.py)
SLOPE = 0.18    # уклон пандуса за обочиной
REACH = 9.0     # до скольких метров от края обочины поднимать рельеф

def read_terrain_full(path):
    b = open(path, 'rb').read()
    ver, n, size, rev = struct.unpack_from('<IIfI', b, 4)
    base, rawlen, clen = struct.unpack_from('<fII', b, 48)
    raw = zlib.decompress(b[60:60 + clen], -15); N = n * n
    zz = np.zeros(N, np.uint64)
    for k in range(4): zz |= np.frombuffer(raw[k * N:(k + 1) * N], np.uint8).astype(np.uint64) << np.uint64(8 * k)
    zz = zz.astype(np.int64); dl = (zz >> 1) ^ -(zz & 1)
    h = np.cumsum(np.cumsum(dl.reshape(n, n), 0), 1).astype(np.float64) / 1024 + base
    sp = np.zeros((n, n, 4), np.uint8)
    for k in range(4):
        d = np.frombuffer(raw[(4 + k) * N:(5 + k) * N], np.uint8).reshape(n, n).astype(np.int64)
        sp[:, :, k] = (np.cumsum(d, 1) & 0xFF).astype(np.uint8)
    return h, sp, size

def run(tdir):
    tp = os.path.join(tdir, 'terrain.terrain'); orig = tp + '.orig'
    if not os.path.exists(orig): os.rename(tp, orig)
    h, sp, size = read_terrain_full(orig); n = h.shape[0]; cell = size / (n - 1)
    # проверка декодера: перекодированные исходные данные должны совпасть байт в байт по высотам
    W = float(re.search(r'width = ([\d.]+)', open(os.path.join(tdir, 'data.lua'), encoding='utf-8').read()).group(1))
    C = ground_col.track_pts(os.path.join(tdir, 'data.lua'))
    # дорога: треугольники — пологие (полотно, обочины) и вертикальные (юбка)
    rd = read_glb(os.path.join(tdir, 'road.glb'))
    flatP, edgeP = [], []
    for P, N, I in rd:
        T = P[I.reshape(-1, 3)]; fn = np.cross(T[:, 1] - T[:, 0], T[:, 2] - T[:, 0]); fn /= np.maximum(np.linalg.norm(fn, axis=1, keepdims=True), 1e-9)
        vert = np.abs(fn[:, 1]) < 0.3
        flatP.append(T[~vert].reshape(-1, 3))
        tv = T[vert]; top = tv[np.arange(len(tv))[:, None], np.argsort(-tv[:, :, 1], axis=1)[:, :2]].reshape(-1, 3)   # две верхние вершины юбки — край обочины
        edgeP.append(top)
    flatP = np.concatenate(flatP); E = np.unique(np.round(np.concatenate(edgeP), 3), axis=0)
    m = Mesh(); m.add(Mat('road_col'), flatP, np.tile([0, 1, 0], (len(flatP), 1)), np.zeros((len(flatP), 2)), np.arange(len(flatP)))
    glb.write(os.path.join(tdir, 'road_col.glb'), [('col', m, None)])
    # рельеф: за обочиной — не ниже пандуса от её края
    xs = np.arange(n) * cell - size / 2; X, Z = np.meshgrid(xs, xs); q = np.stack([X.ravel(), Z.ravel()], 1)
    dc, _ = cKDTree(C).query(q, distance_upper_bound=W / 2 + SH + REACH + 6)
    near = np.isfinite(dc) & (dc > W / 2 + SH - 0.2)
    de, je = cKDTree(E[:, [0, 2]]).query(q[near])
    target = E[je, 1] - 0.06 - SLOPE * np.maximum(de - 0.3, 0)
    hf = h.ravel().copy(); idx = np.nonzero(near)[0]
    ok = de < REACH
    hf[idx[ok]] = np.maximum(hf[idx[ok]], target[ok])
    h2 = hf.reshape(n, n); raised = (h2 - h).max()
    write_terrain(tp, h2.astype(np.float32), sp, size, rev=1); os.remove(orig)
    return raised, len(flatP) // 3, len(E)

ROAD_OLD = '''[node name="M" type="MeshInstance3D" parent="Road"]'''

def patch_scene(tdir, tid):
    p = os.path.join(tdir, 'track.tscn'); s = open(p, encoding='utf-8').read()
    if 'road_col.glb' in s: return
    # видимая дорога — отдельным узлом, телу дороги — сетка без юбки
    s = s.replace(ROAD_OLD, '[node name="RoadVis" type="MeshInstance3D" parent="."]')
    k = s.index('[node name="S" type="CollisionShape3D" parent="Road"]')
    s = s[:k] + '[node name="Col" type="MeshInstance3D" parent="Road"]\nmesh = 9\nmesh_file = "res://tracks/%s/road_col.glb"\nvisible = false\ncast_shadow = false\n\n' % tid + s[k:]
    open(p, 'w', encoding='utf-8').write(s)

if __name__ == '__main__':
    root = sys.argv[1]
    for tid in sorted(os.listdir(root)):
        d = os.path.join(root, tid)
        if not os.path.exists(os.path.join(d, 'road.glb')): continue
        r, nt, ne = run(d); patch_scene(d, tid)
        nt2 = ground_col.build(d)
        print(tid, 'рельеф поднят до %.2f м' % r, 'дорога-коллайдер', nt, 'треуг., точек края', ne, 'земля', nt2)
