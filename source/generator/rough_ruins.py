# Руины из ровных кубиков выглядят чужеродно: каждая грань делится на части и сминается шумом по положению
# (одна точка — одно смещение, щелей нет), нормали — по граням. Запуск после tracks.py: python3 rough_ruins.py game
import sys, os, json, struct, math
import numpy as np

def noise(p):
    def h(i): return ((np.sin(i @ np.array([127.1, 311.7, 74.7])) * 43758.5453) % 1.0) * 2 - 1
    out = np.zeros_like(p)
    for scale, amp in ((1.1, 0.17), (3.3, 0.07)):
        q = p * scale; i = np.floor(q); f = q - i; f = f * f * (3 - 2 * f)
        for c in range(3):
            v = 0
            for k in range(8):
                o = np.array([k & 1, (k >> 1) & 1, (k >> 2) & 1])
                w = np.prod(np.where(o == 1, f, 1 - f), axis=1)
                v = v + w * h(i + o + c * 19.19)
            out[:, c] += v * amp
    return out

def split(tri, n):   # треугольник -> n*n треугольников, атрибуты интерполируются
    a, b, c = tri
    def P(i, j): return a + (b - a) * (i / n) + (c - a) * (j / n)
    for i in range(n):
        for j in range(n - i):
            yield P(i, j), P(i + 1, j), P(i, j + 1)
            if j < n - i - 1: yield P(i + 1, j), P(i + 1, j + 1), P(i, j + 1)

def run(path, n=5):
    f = open(path, 'rb').read(); jl = struct.unpack('<I', f[12:16])[0]; j = json.loads(f[20:20 + jl]); bin_ = f[20 + jl + 8:]
    if j['asset'].get('extras') == 'rough': return
    def acc(i):
        a = j['accessors'][i]; v = j['bufferViews'][a['bufferView']]; o = v.get('byteOffset', 0) + a.get('byteOffset', 0)
        dt = {5126: np.float32, 5125: np.uint32, 5123: np.uint16}[a['componentType']]; k = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3}[a['type']]
        return np.frombuffer(bin_, dt, a['count'] * k, o).reshape(-1, k)
    buf = bytearray(); views = []; accs = []
    def add(arr, typ):
        while len(buf) % 4: buf.append(0)
        views.append({'buffer': 0, 'byteOffset': len(buf), 'byteLength': arr.nbytes, 'target': 34962}); buf.extend(arr.tobytes())
        a = {'bufferView': len(views) - 1, 'componentType': 5126, 'count': len(arr), 'type': typ}
        if typ == 'VEC3': a['min'] = arr.min(0).tolist(); a['max'] = arr.max(0).tolist()
        accs.append(a); return len(accs) - 1
    for m in j['meshes']:
        for p in m['primitives']:
            P = acc(p['attributes']['POSITION']).astype(np.float64); U = acc(p['attributes']['TEXCOORD_0']).astype(np.float64)
            idx = acc(p['indices']).ravel() if 'indices' in p else np.arange(len(P))
            V = np.hstack([P, U]); out = []
            for t in V[idx].reshape(-1, 3, 5):
                for s in split(t, n): out.extend(s)
            out = np.array(out); pos = out[:, :3] + noise(out[:, :3]); tri = pos.reshape(-1, 3, 3)
            nr = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0]); nr /= np.maximum(np.linalg.norm(nr, axis=1, keepdims=True), 1e-9)
            p['attributes'] = {'POSITION': add(pos.astype(np.float32), 'VEC3'), 'NORMAL': add(np.repeat(nr, 3, 0).astype(np.float32), 'VEC3'), 'TEXCOORD_0': add(out[:, 3:].astype(np.float32), 'VEC2')}
            p.pop('indices', None)
    for mt in j['materials']:   # мох и камень темнее и спокойнее
        c = [0.3, 0.34, 0.22, 1] if 'moss' in mt['name'] else [0.42, 0.42, 0.37, 1]
        mt['pbrMetallicRoughness']['baseColorFactor'] = c
    j['accessors'] = accs; j['bufferViews'] = views; j['asset']['extras'] = 'rough'
    while len(buf) % 4: buf.append(0)
    j['buffers'] = [{'byteLength': len(buf)}]
    js = json.dumps(j, separators=(',', ':')).encode(); js += b' ' * (-len(js) % 4)
    with open(path, 'wb') as o:
        o.write(struct.pack('<III', 0x46546C67, 2, 28 + len(js) + len(buf)) + struct.pack('<II', len(js), 0x4E4F534A) + js + struct.pack('<II', len(buf), 0x004E4942) + bytes(buf))
    print('rough:', path, len(buf) // 1024, 'КБ')

root = sys.argv[1]
p = os.path.join(root, 'tracks', 'jungle', 'ruins.glb')
if os.path.exists(p): run(p)
tp = os.path.join(root, 'tracks', 'jungle', 'track.tscn')
s = open(tp).read()
if 'bark_tint' not in s:
    open(tp, 'w').write(s.replace('leaf_tint = Color(0.86, 1, 0.7, 1)', 'leaf_tint = Color(0.86, 1, 0.7, 1)\nbark_tint = Color(0.5, 0.42, 0.32, 1)'))
