"""Реквизит из фотосканов Poly Haven (CC0). python3 ph_props.py <папка props> [имя …]   (PH_DIR — загрузки ph_get.py)"""
import sys, os
import numpy as np
from PIL import Image
from mh import GLB
from ph_glb import load
def R(ax, a): a = np.radians(a); c, s = np.cos(a), np.sin(a); return {'x': np.array([[1, 0, 0], [0, c, -s], [0, s, c]]), 'y': np.array([[c, 0, s], [0, 1, 0], [-s, 0, c]]), 'z': np.array([[c, -s, 0], [s, c, 0], [0, 0, 1]])}[ax]
I = np.eye(3)


class Out:
    def __init__(s): s.g = GLB(); s.pr = {}; s.cnt = 0
    def add(s, asset, rot=I, scale=1., off=(0, 0, 0), only=None, skip=(), fit=None, center=None, tint=None, size=2048, skipmat=(), over=None, cut=None):
        """only/skip — части имён узлов; fit — (ширина, высота, глубина), None — не трогать ось; center — какие оси центрировать; cut — функция v → маска вершин"""
        L, j, d = load(asset); L = [x for x in L if x[1] not in skipmat and (only is None or any(o in x[0] for o in only)) and not any(o in x[0] for o in skip)]; P = [x[2] @ rot.T for x in L]; al = np.concatenate(P); lo, hi = al.min(0), al.max(0)
        k = np.full(3, float(scale)) if np.isscalar(scale) else np.array(scale, float)
        if fit: k = np.array([f / (b - a) if f else np.nan for f, a, b in zip(fit, lo, hi)]); k = np.where(np.isnan(k), np.nanmean(k), k)
        c = np.zeros(3)
        for i, ax in enumerate('xyz'):
            if center and ax in center: c[i] = (lo[i] + hi[i]) / 2
        for x, p in zip(L, P):
            n = x[3] @ rot.T / k; n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9); f = x[5]; v = (p - c) * k + np.asarray(off, float)
            if cut is not None: f = f[cut(p)[f].all(1)]
            if over and x[1] in over:
                if f'{asset}_{x[1]}o' not in s.g.mats: s.g.material(f'{asset}_{x[1]}o', **over[x[1]])
                s.raw(f'{asset}_{x[1]}o', v, n, x[4], f); continue
            if len(f): s.raw(s.mat(asset, j, d, x[1], tint, size), v, n, x[4], f)
        return s
    def mat(s, asset, j, d, i, tint, size):
        m = j['materials'][i]; nm = f'{asset}_{i}' + ('' if tint is None else '_t' + '_'.join(str(t) for t in tint)); p = m.get('pbrMetallicRoughness', {})
        def im(t, conv=None):
            if not t: return None
            a = Image.open(os.path.join(d, 'textures', os.path.basename(j['images'][j['textures'][t['index']]['source']]['uri']))); al = m.get('alphaMode', 'OPAQUE') != 'OPAQUE' and conv == 'c' and a.mode == 'RGBA'; a = a.convert('RGBA' if al else 'RGB'); a = a.resize((size, size), Image.LANCZOS) if a.width > size else a; q = np.asarray(a)
            if conv == 'c' and tint is not None: l = q[..., :3].mean(-1, keepdims=True) / 255.; q2 = np.clip(q[..., :3] / 255. * (1 - tint[3]) + np.array(tint[:3]) * (l / max(float(l.mean()), .05)) * tint[3], 0, 1) * 255; q = np.concatenate([q2.astype(np.uint8), q[..., 3:]], -1)
            return q
        s.g.material(nm, tuple(p.get('baseColorFactor', (1, 1, 1, 1))), tex=im(p.get('baseColorTexture'), 'c') if nm not in s.g.mats else None, nrm=im(m.get('normalTexture')) if nm not in s.g.mats else None, orm=im(p.get('metallicRoughnessTexture')) if nm not in s.g.mats else None, rough=p.get('roughnessFactor', 1.), metal=p.get('metallicFactor', 1.), mask=m.get('alphaMode', 'OPAQUE') != 'OPAQUE', double=m.get('doubleSided', False)); return nm
    def raw(s, mat, v, n, uv, f): s.pr.setdefault(mat, []).append((v, n, uv, f)); return s
    def geo(s, G, only=None):
        """детали из geo.Geo (матрасы, экраны …)"""
        from geo import TILE
        for m, d in G.p.items():
            if only and m not in only: continue
            if m not in s.g.mats: s.std(m)
            s.raw(m, np.concatenate(d[0]), np.concatenate(d[1]), np.concatenate(d[2]), np.concatenate(d[3]))
        return s
    def glow(s, i, c):
        for k, v in s.g.mats.items():
            if k.split('_t')[0].endswith(f'_{i}'): s.g.j['materials'][v]['emissiveFactor'] = [float(x) for x in c]
        return s
    def std(s, m):
        from geo import FLAT
        if m in FLAT: s.g.material(m, **FLAT[m])
        else: s.g.material(m, tex=f'uri:../tex/{m}_c.jpg', nrm=f'uri:../tex/{m}_n.jpg', orm=f'uri:../tex/{m}_r.jpg', rough=1, metal=1, double=m in ('sheet', 'curtain'))
    def save(s, path):
        P = []
        for m, L in s.pr.items():
            o = 0; F = []
            for v, n, uv, f in L: F.append(f + o); o += len(v)
            v, n, uv = (np.concatenate([x[i] for x in L]).astype('f4') for i in range(3)); P.append({'attributes': {'POSITION': s.g.acc(v, 'VEC3', 34962, mm=True), 'NORMAL': s.g.acc(n, 'VEC3', 34962), 'TEXCOORD_0': s.g.acc(uv, 'VEC2', 34962)}, 'indices': s.g.acc(np.concatenate(F).astype('u4').reshape(-1, 1), 'SCALAR', 34963), 'material': s.g.mats[m]})
        s.g.j['meshes'].append({'name': os.path.basename(path)[:-4], 'primitives': P}); s.g.node(os.path.basename(path)[:-4], None, mesh=0); s.g.save(path)


if __name__ == '__main__':
    import ph_recipes; out = sys.argv[1]
    for k, f in ph_recipes.ALL.items():
        if len(sys.argv) < 3 or k in sys.argv[2:]: o = Out(); f(o); o.save(f'{out}/{k}.glb'); print(k, os.path.getsize(f'{out}/{k}.glb') // 1024, 'КБ', flush=True)
