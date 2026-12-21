# Сетка столкновений отбойников: была тонкой лентой высотой 1,3 м — на скорости машина цеплялась за верхнюю кромку
# и её подбрасывало через стену. Теперь — замкнутый брус 0,6 м толщиной и 2,6 м высотой (наружу от трассы).
import json, struct, sys, os
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import glb
from glb import Mesh, Mat

def read_glb(p):
    b = open(p, 'rb').read(); jl = struct.unpack_from('<I', b, 12)[0]; js = json.loads(b[20:20 + jl]); bin0 = 20 + jl + 8
    def acc(i, comps):
        a = js['accessors'][i]; bv = js['bufferViews'][a['bufferView']]; off = bin0 + bv.get('byteOffset', 0) + a.get('byteOffset', 0)
        dt = {5126: np.float32, 5125: np.uint32, 5123: np.uint16}[a['componentType']]
        return np.frombuffer(b, dt, a['count'] * comps, off).reshape(-1, comps) if comps > 1 else np.frombuffer(b, dt, a['count'], off)
    out = []
    for m in js['meshes']:
        for pr in m['primitives']:
            out.append((acc(pr['attributes']['POSITION'], 3).astype(np.float64), acc(pr['attributes']['NORMAL'], 3).astype(np.float64), acc(pr['indices'], 1).astype(np.int64)))
    return out

def thicken(P, N, H=2.6, T=0.6):
    # вершины ленты парами: чётная — низ (−0,5 м), нечётная — верх (+1,3 м); нормаль смотрит к трассе
    bot = P[0::2]; top = P[1::2]; n = N[0::2].copy(); n[:, 1] = 0; n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-6)
    up = top - bot; up /= np.maximum(np.linalg.norm(up, axis=1, keepdims=True), 1e-6)
    b0 = bot; t0 = bot + up * (H + 0.5); out = -n * T   # внутренняя грань — на месте старой ленты, наружу — толщина
    V = np.concatenate([b0, t0, t0 + out, b0 + out]); M = len(bot)
    I = []
    # швы между соседними точками: разрыв участка (две точки далеко) — не соединять
    gap = np.linalg.norm(np.diff(bot, axis=0), axis=1) > 12.0
    for i in range(M - 1):
        if gap[i]: continue
        for f in range(4):
            a = f * M + i; c = ((f + 1) % 4) * M + i
            I += [a, a + 1, c, c, a + 1, c + 1]
    return V, np.array(I)

def run(tdir):
    p = os.path.join(tdir, 'walls_col.glb'); bak = p + '.thin'
    if not os.path.exists(bak): os.rename(p, bak)
    mesh = Mesh(); mat = Mat('wall_col')
    for P, N, I in read_glb(bak):
        V, J = thicken(P, N); mesh.add(mat, V, np.tile([0, 1, 0], (len(V), 1)), np.zeros((len(V), 2)), J)
    glb.write(p, [('col', mesh, None)]); os.remove(bak)

if __name__ == '__main__':
    for tid in sorted(os.listdir(sys.argv[1])):
        d = os.path.join(sys.argv[1], tid)
        if os.path.exists(os.path.join(d, 'walls_col.glb')): run(d); print(tid, 'ok')
