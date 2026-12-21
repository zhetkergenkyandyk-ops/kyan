# Сетка столкновений земли: по рельефу трассы (terrain.terrain) в полосе вокруг дороги.
# Физика движка сталкивает тела только с формами StaticBody3D, а Terrain3D сам по себе — лишь картинка:
# без этой сетки за пределами асфальта машина проваливалась сквозь землю.
import os, re, struct, zlib, sys
import numpy as np
from scipy.spatial import cKDTree
import glb
from glb import Mesh, Mat

STEP = 2        # через сколько вершин рельефа (2 м) — узел сетки: 4 м
BAND = 190.0    # ширина полосы от оси дороги, м (за ~100 м игра и так возвращает машину на трассу)

def read_terrain(path):
    b = open(path, 'rb').read()
    ver, n, size, rev = struct.unpack_from('<IIfI', b, 4)
    base, rawlen, clen = struct.unpack_from('<fII', b, 48)
    raw = zlib.decompress(b[60:60 + clen], -15); N = n * n
    zz = np.zeros(N, np.uint64)
    for k in range(4): zz |= np.frombuffer(raw[k * N:(k + 1) * N], np.uint8).astype(np.uint64) << np.uint64(8 * k)
    zz = zz.astype(np.int64); dl = (zz >> 1) ^ -(zz & 1)
    q = np.cumsum(np.cumsum(dl.reshape(n, n), 0), 1)
    return q.astype(np.float64) / 1024 + base, size

def track_pts(path):
    s = open(path, encoding='utf-8').read(); body = s[s.index('pts = {'):s.index('curv = {')]
    return np.array([[float(a), float(c)] for a, _, c in re.findall(r'\{([-\d.]+),([-\d.]+),([-\d.]+)\}', body)])

def build(tdir):
    h, size = read_terrain(os.path.join(tdir, 'terrain.terrain')); n = h.shape[0]; cell = size / (n - 1)
    idx = np.arange(0, n, STEP); hs = h[np.ix_(idx, idx)]; m = len(idx)
    xs = idx * cell - size / 2; X, Z = np.meshgrid(xs, xs)
    d, _ = cKDTree(track_pts(os.path.join(tdir, 'data.lua'))).query(np.stack([X.ravel(), Z.ravel()], 1), distance_upper_bound=BAND + 10)
    near = np.isfinite(d).reshape(m, m) & (d.reshape(m, m) < BAND)
    quad = near[:-1, :-1] | near[1:, :-1] | near[:-1, 1:] | near[1:, 1:]
    # под асфальтом земли нет: там дорога (road_col). Иначе кузов на скорости ловил «предсказанные» касания с землёй
    # в 0,6 м под собой и машину подбрасывало. Убираются клетки, все углы которых под полотном и обочинами
    W = float(re.search(r'width = ([\d.]+)', open(os.path.join(tdir, 'data.lua'), encoding='utf-8').read()).group(1))
    under = np.isfinite(d).reshape(m, m) & (d.reshape(m, m) < W / 2 + 1.2)
    quad &= ~(under[:-1, :-1] & under[1:, :-1] & under[:-1, 1:] & under[1:, 1:])
    zi, xi = np.nonzero(quad)
    used = np.zeros((m, m), bool); used[zi, xi] = used[zi + 1, xi] = used[zi, xi + 1] = used[zi + 1, xi + 1] = True
    vid = -np.ones((m, m), np.int64); vid[used] = np.arange(used.sum())
    P = np.stack([X[used], hs[used], Z[used]], 1)
    a, b, c, e = vid[zi, xi], vid[zi, xi + 1], vid[zi + 1, xi], vid[zi + 1, xi + 1]
    I = np.stack([a, c, b, b, c, e], 1).ravel()   # обход — против часовой сверху (нормаль вверх)
    mesh = Mesh(); mesh.add(Mat('ground_col'), P, np.tile([0, 1, 0], (len(P), 1)), np.zeros((len(P), 2)), I)
    glb.write(os.path.join(tdir, 'ground_col.glb'), [('col', mesh, None)])
    return len(I) // 3

NODE = '''[node name="Ground" type="StaticBody3D" parent="."]
groups = ["ground"]

[node name="Col" type="MeshInstance3D" parent="Ground"]
mesh = 9
mesh_file = "res://tracks/{id}/ground_col.glb"
visible = false
cast_shadow = false

[node name="S" type="CollisionShape3D" parent="Ground"]
shape = 4

'''

def patch_scene(tdir, tid):
    p = os.path.join(tdir, 'track.tscn'); s = open(p, encoding='utf-8').read()
    if 'parent="Ground/Col"' in s: s = s.replace('parent="Ground/Col"', 'parent="Ground"')
    # стены: форма была вложена в невидимую сетку, а не в тело — движок её не видел. Отдельное тело из сетки столкновений
    old = '[node name="Col" type="MeshInstance3D" parent="Walls"]'
    if old in s:
        s = s.replace(old, '[node name="WallsCol" type="StaticBody3D" parent="."]\ngroups = ["walls"]\n\n[node name="Col" type="MeshInstance3D" parent="WallsCol"]')
        s = s.replace('[node name="S" type="CollisionShape3D" parent="Walls/Col"]', '[node name="S" type="CollisionShape3D" parent="WallsCol"]')
    if 'name="Ground"' in s: open(p, 'w', encoding='utf-8').write(s); return
    k = s.index('[node name="Walls"'); s = s[:k] + NODE.format(id=tid) + s[k:]
    open(p, 'w', encoding='utf-8').write(s)

if __name__ == '__main__':
    root = sys.argv[1]
    for tid in sorted(os.listdir(root)):
        tdir = os.path.join(root, tid)
        if not os.path.exists(os.path.join(tdir, 'terrain.terrain')): continue
        nt = build(tdir); patch_scene(tdir, tid)
        print(tid, 'треугольников', nt, 'файл %.1f МБ' % (os.path.getsize(os.path.join(tdir, 'ground_col.glb')) / 1e6))
