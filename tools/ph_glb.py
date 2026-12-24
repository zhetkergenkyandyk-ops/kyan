"""glTF Poly Haven → массивы и GLB. load(имя) → [(узел, материал, v, n, uv, f)]"""
import json, os, io, struct, sys
import numpy as np
from PIL import Image
PH = os.environ.get('PH_DIR', '/tmp/claude-0/s/801366856958/scratchpad/phm')
def q2m(q): x, y, z, w = q; return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)], [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)], [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])
def load(a):
    d = f'{PH}/{a}'; j = json.load(open(f'{d}/{a}.gltf')); B = [open(os.path.join(d, os.path.basename(b['uri'])), 'rb').read() for b in j['buffers']]
    def acc(i):
        x = j['accessors'][i]; v = j['bufferViews'][x['bufferView']]; dt = {5126: '<f4', 5123: '<u2', 5125: '<u4', 5121: 'u1'}[x['componentType']]; k = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4}[x['type']]; o = v.get('byteOffset', 0) + x.get('byteOffset', 0); sz = np.dtype(dt).itemsize * k; st = v.get('byteStride', sz)
        if st == sz: return np.frombuffer(B[v['buffer']], dt, x['count'] * k, o).reshape(-1, k)
        return np.stack([np.frombuffer(B[v['buffer']], dt, k, o + st * i) for i in range(x['count'])])
    out = []
    def walk(i, M):
        n = j['nodes'][i]; L = np.eye(4)
        if 'matrix' in n: L = np.array(n['matrix']).reshape(4, 4).T
        else: L[:3, :3] = q2m(n.get('rotation', (0, 0, 0, 1))) * np.array(n.get('scale', (1, 1, 1))); L[:3, 3] = n.get('translation', (0, 0, 0))
        M = M @ L
        if 'mesh' in n:
            for p in j['meshes'][n['mesh']]['primitives']:
                at = p['attributes']; v = acc(at['POSITION']).astype(float) @ M[:3, :3].T + M[:3, 3]; nn = acc(at['NORMAL']).astype(float) @ np.linalg.inv(M[:3, :3]); nn /= np.maximum(np.linalg.norm(nn, axis=1, keepdims=True), 1e-9); f = acc(p['indices']).reshape(-1, 3).astype(int); out.append((n.get('name', ''), p.get('material', 0), v, nn, acc(at['TEXCOORD_0']).astype(float), f if np.linalg.det(M[:3, :3]) > 0 else f[:, ::-1]))
        for c in n.get('children', []): walk(c, M)
    for r in j['scenes'][j.get('scene', 0)]['nodes']: walk(r, np.eye(4))
    return out, j, d
if __name__ == '__main__':
    for a in sorted(os.listdir(PH)):
        L, j, d = load(a); lo = np.min([x[2].min(0) for x in L], 0); hi = np.max([x[2].max(0) for x in L], 0); print(a, lo.round(2).tolist(), hi.round(2).tolist(), 'тр', sum(len(x[5]) for x in L), 'мат', len(j['materials']), sorted({x[0].replace(a, '~') for x in L})[:9])
