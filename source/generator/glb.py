import os
import shutil
# Минимальный писатель GLB (glTF 2.0 binary): сетки с несколькими примитивами, PBR-материалы, встроенные текстуры.
import json, struct, io
import numpy as np

class Mat:
    def __init__(self, name, color=(1, 1, 1, 1), metal=0.0, rough=0.8, albedo=None, normal=None, orm=None, emissive=None, emissive_tex=None,
                 blend=False, mask=False, double=False, normal_scale=1.0):
        self.name = name; self.color = list(color) + [1.0] * (4 - len(color)); self.metal = metal; self.rough = rough
        self.albedo = albedo; self.normal = normal; self.orm = orm; self.emissive = emissive; self.emissive_tex = emissive_tex
        self.blend = blend; self.mask = mask; self.double = double; self.normal_scale = normal_scale

class Mesh:
    """Накопитель геометрии по материалам: add(mat, P, N, UV, I, COL=None)"""
    def __init__(self): self.parts = {}   # mat name -> [mat, [P], [N], [UV], [I], [COL], count]
    def add(self, mat, P, N, UV, I, COL=None):
        P = np.asarray(P, np.float32).reshape(-1, 3); N = np.asarray(N, np.float32).reshape(-1, 3); UV = np.asarray(UV, np.float32).reshape(-1, 2)
        I = np.asarray(I, np.int64).reshape(-1)
        e = self.parts.setdefault(mat.name, [mat, [], [], [], [], [], 0])
        e[1].append(P); e[2].append(N); e[3].append(UV); e[4].append(I + e[6])
        e[5].append(np.asarray(COL, np.float32).reshape(-1, 4) if COL is not None else np.ones((len(P), 4), np.float32)); e[6] += len(P)
    def empty(self): return not self.parts
    def bounds(self):
        allp = np.concatenate([np.concatenate(e[1]) for e in self.parts.values()])
        return allp.min(0), allp.max(0)

def calc_normals(P, I):
    P = np.asarray(P, np.float64); I = np.asarray(I).reshape(-1, 3); N = np.zeros_like(P)
    fn = np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]])
    for k in range(3): np.add.at(N, I[:, k], fn)
    l = np.linalg.norm(N, axis=1, keepdims=True); l[l == 0] = 1; return (N / l).astype(np.float32)

SHARED_DIR = None   # папка общих текстур (задаёт сборщик трасс); None — встраивать в glb

def write(path, meshes, use_colors=False):
    """meshes: list of (name, Mesh, translation or None). Каждая — свой узел."""
    gl = {'asset': {'version': '2.0', 'generator': 'racegen'}, 'scene': 0, 'scenes': [{'nodes': []}], 'nodes': [], 'meshes': [], 'materials': [],
          'accessors': [], 'bufferViews': [], 'buffers': [], 'images': [], 'textures': [], 'samplers': [{'magFilter': 9729, 'minFilter': 9987, 'wrapS': 10497, 'wrapT': 10497}]}
    blob = io.BytesIO()
    def view(data, target=None):
        while blob.tell() % 4: blob.write(b'\0')
        off = blob.tell(); blob.write(data); bv = {'buffer': 0, 'byteOffset': off, 'byteLength': len(data)}
        if target: bv['target'] = target
        gl['bufferViews'].append(bv); return len(gl['bufferViews']) - 1
    def acc(arr, typ, comp=5126, target=34962, minmax=False):
        arr = np.ascontiguousarray(arr); v = view(arr.tobytes(), target)
        a = {'bufferView': v, 'componentType': comp, 'count': int(arr.shape[0]), 'type': typ}
        if minmax: a['min'] = arr.min(0).tolist(); a['max'] = arr.max(0).tolist()
        gl['accessors'].append(a); return len(gl['accessors']) - 1
    texcache = {}
    def tex(data):
        if data is None: return None
        if isinstance(data, str) and SHARED_DIR and os.path.abspath(data).startswith(os.path.dirname(os.path.abspath(SHARED_DIR)) + os.sep):   # уже лежит в игре — просто ссылка
            if data not in texcache:
                gl['images'].append({'uri': os.path.relpath(os.path.abspath(data), os.path.dirname(os.path.abspath(path))).replace(os.sep, '/')})
                gl['textures'].append({'sampler': 0, 'source': len(gl['images']) - 1}); texcache[data] = len(gl['textures']) - 1
            return texcache[data]
        if isinstance(data, str) and SHARED_DIR:   # общая текстура: файл рядом с игрой, в glb — только ссылка (один файл на все трассы)
            if data in texcache: return texcache[data]
            os.makedirs(SHARED_DIR, exist_ok=True); dst = os.path.join(SHARED_DIR, os.path.basename(data))
            if not os.path.exists(dst) or os.path.getmtime(dst) < os.path.getmtime(data) or os.path.getsize(dst) != os.path.getsize(data): shutil.copyfile(data, dst)
            uri = os.path.relpath(dst, os.path.dirname(os.path.abspath(path))).replace(os.sep, '/')
            gl['images'].append({'uri': uri}); gl['textures'].append({'sampler': 0, 'source': len(gl['images']) - 1})
            texcache[data] = len(gl['textures']) - 1; return texcache[data]
        if isinstance(data, str): data = open(data, 'rb').read()
        k = hash(data)
        if k in texcache: return texcache[k]
        mime = 'image/png' if data[:4] == b'\x89PNG' else 'image/jpeg'
        gl['images'].append({'bufferView': view(data), 'mimeType': mime}); gl['textures'].append({'sampler': 0, 'source': len(gl['images']) - 1})
        texcache[k] = len(gl['textures']) - 1; return texcache[k]
    matidx = {}
    def material(m):
        if m.name in matidx: return matidx[m.name]
        pbr = {'baseColorFactor': m.color, 'metallicFactor': m.metal, 'roughnessFactor': m.rough}
        d = {'name': m.name, 'pbrMetallicRoughness': pbr}
        t = tex(m.albedo)
        if t is not None: pbr['baseColorTexture'] = {'index': t}
        t = tex(m.orm)
        if t is not None: pbr['metallicRoughnessTexture'] = {'index': t}; d['occlusionTexture'] = {'index': t}
        t = tex(m.normal)
        if t is not None: d['normalTexture'] = {'index': t, 'scale': m.normal_scale}
        if m.emissive: d['emissiveFactor'] = list(m.emissive[:3])
        t = tex(m.emissive_tex)
        if t is not None: d['emissiveTexture'] = {'index': t}; d.setdefault('emissiveFactor', [1, 1, 1])
        if m.emissive and max(m.emissive) > 1:
            s = max(m.emissive); d['emissiveFactor'] = [c / s for c in m.emissive[:3]]; d['extensions'] = {'KHR_materials_emissive_strength': {'emissiveStrength': s}}
            gl.setdefault('extensionsUsed', []); 'KHR_materials_emissive_strength' in gl['extensionsUsed'] or gl['extensionsUsed'].append('KHR_materials_emissive_strength')
        if m.blend: d['alphaMode'] = 'BLEND'
        elif m.mask: d['alphaMode'] = 'MASK'; d['alphaCutoff'] = 0.5
        if m.double: d['doubleSided'] = True
        gl['materials'].append(d); matidx[m.name] = len(gl['materials']) - 1; return matidx[m.name]
    for name, mesh, tr in meshes:
        if mesh.empty(): continue
        prims = []
        for mname, e in mesh.parts.items():
            m = e[0]; P = np.concatenate(e[1]); N = np.concatenate(e[2]); UV = np.concatenate(e[3]); I = np.concatenate(e[4])
            if len(I) == 0: continue
            attrs = {'POSITION': acc(P.astype(np.float32), 'VEC3', minmax=True), 'NORMAL': acc(N.astype(np.float32), 'VEC3'), 'TEXCOORD_0': acc(UV.astype(np.float32), 'VEC2')}
            if use_colors: attrs['COLOR_0'] = acc(np.concatenate(e[5]).astype(np.float32), 'VEC4')
            big = P.shape[0] > 65535
            ind = acc(I.astype(np.uint32 if big else np.uint16), 'SCALAR', 5125 if big else 5123, 34963)
            prims.append({'attributes': attrs, 'indices': ind, 'material': material(m)})
        if not prims: continue
        gl['meshes'].append({'name': name, 'primitives': prims})
        nd = {'name': name, 'mesh': len(gl['meshes']) - 1}
        if tr is not None: nd['translation'] = list(map(float, tr))
        gl['nodes'].append(nd); gl['scenes'][0]['nodes'].append(len(gl['nodes']) - 1)
    for k in ('images', 'textures', 'accessors', 'bufferViews'):
        if not gl[k]: del gl[k]
    if 'textures' not in gl: del gl['samplers']
    while blob.tell() % 4: blob.write(b'\0')
    bin_ = blob.getvalue(); gl['buffers'] = [{'byteLength': len(bin_)}]
    js = json.dumps(gl, separators=(',', ':')).encode()
    while len(js) % 4: js += b' '
    with open(path, 'wb') as f:
        f.write(struct.pack('<III', 0x46546C67, 2, 12 + 8 + len(js) + 8 + len(bin_)))
        f.write(struct.pack('<II', len(js), 0x4E4F534A)); f.write(js)
        f.write(struct.pack('<II', len(bin_), 0x004E4942)); f.write(bin_)

# ---------- примитивы ----------
def box(mesh, mat, c, s, uvscale=1.0, rot=None):
    """Коробка: центр c, размер s; uv — в метрах * uvscale. rot — 3x3 матрица"""
    c = np.asarray(c, float); h = np.asarray(s, float) / 2
    faces = [((1, 0, 0), (0, 0, -1), (0, 1, 0)), ((-1, 0, 0), (0, 0, 1), (0, 1, 0)), ((0, 1, 0), (1, 0, 0), (0, 0, -1)),
             ((0, -1, 0), (1, 0, 0), (0, 0, 1)), ((0, 0, 1), (1, 0, 0), (0, 1, 0)), ((0, 0, -1), (-1, 0, 0), (0, 1, 0))]
    P, N, UV, I = [], [], [], []
    for n, u, v in faces:
        n, u, v = map(np.array, (n, u, v)); cen = n * h
        su = abs(np.dot(np.abs(u), h)); sv = abs(np.dot(np.abs(v), h))
        base = len(P)
        for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
            P.append(cen + u * su * a + v * sv * b); N.append(n); UV.append(((a + 1) * su * uvscale, (1 - b) * sv * uvscale))
        I += [base, base + 1, base + 2, base, base + 2, base + 3]
    P = np.array(P); N = np.array(N)
    if rot is not None: P = P @ np.asarray(rot).T; N = N @ np.asarray(rot).T
    mesh.add(mat, P + c, N, UV, I)

def cylinder(mesh, mat, c, r, h, seg=16, axis='y', caps=True, uvscale=1.0):
    c = np.asarray(c, float); P, N, UV, I = [], [], [], []
    for i in range(seg + 1):
        a = i / seg * 2 * np.pi; x, z = np.cos(a), np.sin(a)
        for y in (-h / 2, h / 2):
            P.append((x * r, y, z * r)); N.append((x, 0, z)); UV.append((i / seg * 2 * np.pi * r * uvscale, (y + h / 2) * uvscale))
    for i in range(seg):
        a = i * 2; I += [a, a + 2, a + 1, a + 1, a + 2, a + 3]
    if caps:
        for y, ny in ((h / 2, 1), (-h / 2, -1)):
            b = len(P); P.append((0, y, 0)); N.append((0, ny, 0)); UV.append((0, 0))
            for i in range(seg + 1):
                a = i / seg * 2 * np.pi; P.append((np.cos(a) * r, y, np.sin(a) * r)); N.append((0, ny, 0)); UV.append((np.cos(a) * r * uvscale, np.sin(a) * r * uvscale))
            for i in range(seg):
                I += ([b, b + 1 + i + 1, b + 1 + i] if ny > 0 else [b, b + 1 + i, b + 1 + i + 1])
    P = np.array(P, float); N = np.array(N, float)
    if axis == 'x': P = P[:, [1, 0, 2]]; N = N[:, [1, 0, 2]]; I = [I[k] for k in range(len(I))]; I = np.array(I).reshape(-1, 3)[:, [0, 2, 1]].reshape(-1)
    elif axis == 'z': P = P[:, [0, 2, 1]]; N = N[:, [0, 2, 1]]; I = np.array(I).reshape(-1, 3)[:, [0, 2, 1]].reshape(-1)
    mesh.add(mat, P + c, N, UV, I)
