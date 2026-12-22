"""bakelib.py — чтение glTF Poly Haven и запекание карточек растительности (цвет, прозрачность, нормали) ортографическим растеризатором raster.cpp"""
import json, glob, os, subprocess, tempfile, numpy as np
from PIL import Image
Image.MAX_IMAGE_PIXELS = None
HERE = os.path.dirname(os.path.abspath(__file__)); S = os.path.join(HERE, '..', '..'); SRC = os.path.join(S, 'dl', 'veg')
CT = {5121: np.uint8, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}; NC = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4}

class Model:
    """P — вершины, F — треугольники, M — номер текстуры треугольника, uv, N; узлы — диапазоны треугольников"""
    def __init__(self, mid, res='4k'):
        d = os.path.join(SRC, mid); g = json.load(open(glob.glob(d + '/*.gltf')[0])); bufs = [np.fromfile(os.path.join(d, b['uri']), np.uint8) for b in g['buffers']]
        def acc(i):
            a = g['accessors'][i]; v = g['bufferViews'][a['bufferView']]; n = NC[a['type']]; t = CT[a['componentType']]; off = v.get('byteOffset', 0) + a.get('byteOffset', 0); st = v.get('byteStride', 0); it = np.dtype(t).itemsize * n
            b = bufs[v['buffer']]
            if st and st != it: return np.lib.stride_tricks.as_strided(b[off:], (a['count'], it), (st, 1)).copy().view(t).reshape(-1, n)
            return b[off:off + it * a['count']].view(t).reshape(-1, n)
        self.nodes = {}; P, F, M, UV, NN = [], [], [], [], []; nv = nf = 0
        for nd in g['nodes']:
            if 'mesh' not in nd: continue
            f0 = nf
            for p in g['meshes'][nd['mesh']]['primitives']:
                at = p['attributes']; v = acc(at['POSITION']); i = acc(p['indices']).reshape(-1, 3).astype(np.int64)
                uv = acc(at['TEXCOORD_0']).astype(np.float32); mt = g['materials'][p['material']]; tt = mt['pbrMetallicRoughness'].get('baseColorTexture', {}).get('extensions', {}).get('KHR_texture_transform')
                if tt: uv = uv * np.array(tt.get('scale', [1, 1]), np.float32) + np.array(tt.get('offset', [0, 0]), np.float32)
                P.append(v); F.append(i + nv); M.append(np.full(len(i), p['material'])); UV.append(uv); NN.append(acc(at['NORMAL'])); nv += len(v); nf += len(i)
            self.nodes[nd['name']] = (f0, nf)
        self.P, self.F, self.M, self.uv, self.N = np.concatenate(P), np.concatenate(F), np.concatenate(M), np.concatenate(UV), np.concatenate(NN)
        self.tex = []; self.names = [m['name'] for m in g['materials']]
        for m in g['materials']:
            im = Image.open(os.path.join(d, g['images'][g['textures'][m['pbrMetallicRoughness']['baseColorTexture']['index']]['source']]['uri']))
            im = im.convert('RGBA'); self.tex.append([np.asarray(im).copy(), m.get('alphaMode', 'OPAQUE')])
        self.dir = d; self.g = g

def bake(m, faces, R, box, W, H, ss=2, cut=0.5, pos=None):
    """R — 3×3: строки — оси кадра (вправо, вверх, к зрителю); box = (x0, y0, x1, y1) в метрах. → float массив H×W×7 (линейный цвет предумножен, альфа, нормаль)"""
    P = (m.P if pos is None else pos) @ R.T; N = m.N @ R.T; F = m.F[faces]
    rec = np.zeros((len(F), 25), np.float32)
    for k in range(3):
        v = F[:, k]; rec[:, k * 8:k * 8 + 3] = P[v]; rec[:, k * 8 + 3:k * 8 + 5] = m.uv[v]; rec[:, k * 8 + 5:k * 8 + 8] = N[v]
    rec[:, 24] = m.M[faces].astype(np.int32).view(np.int32).astype(np.int32).view(np.float32) if False else 0
    ri = rec.view(np.int32); ri[:, 24] = m.M[faces]
    with tempfile.TemporaryDirectory(dir=os.path.join(S, 'dl')) as d:
        with open(d + '/tris.bin', 'wb') as f: np.int32(len(rec)).tofile(f); rec.tofile(f)
        for k, (t, _) in enumerate(m.tex):
            with open(d + '/tex_%d.raw' % k, 'wb') as f: np.array([t.shape[1], t.shape[0]], np.int32).tofile(f); t.tofile(f)
        subprocess.check_call([os.path.join(HERE, 'raster'), d, str(W * ss), str(H * ss)] + ['%.6f' % b for b in box] + [str(len(m.tex)), str(cut)])
        o = np.fromfile(d + '/out.raw', np.float32).reshape(H * ss, W * ss, 8)
    return o.reshape(H, ss, W, ss, 8).mean(axis=(1, 3))

def srgb(x): x = np.clip(x, 0, 1); return np.where(x <= 0.0031308, x * 12.92, 1.055 * np.power(x, 1 / 2.4) - 0.055)
def lin(x): return np.where(x <= 0.04045, x / 12.92, np.power((x + 0.055) / 1.055, 2.4))
def preview(o, path, bg=(0.25, 0.4, 0.6)):
    c = o[..., :3] + (1 - o[..., 3:4]) * np.array(bg); Image.fromarray((srgb(c) * 255).astype(np.uint8)).save(path)
