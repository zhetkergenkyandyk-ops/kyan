"""Сборка монстра в .glb: сетка из SDF, веса скелета, UV-атлас, запекание текстур, анимации."""
import io, json, struct
import numpy as np
from PIL import Image
from scipy.ndimage import distance_transform_edt
from skimage.measure import marching_cubes
import fast_simplification, xatlas
from . import geom, shade, anim

STEP = 0.0085
BODY_TRIS = 11000
ATLAS = 1024


def body_mesh(m):
    F, lo = geom.sdf_grid(m.prims, STEP * max(m.k, 0.8))
    v, f, _, _ = marching_cubes(F, 0.0, spacing=(STEP * max(m.k, 0.8),) * 3)
    v = v + lo
    f = f[:, ::-1]
    if len(f) > BODY_TRIS:
        vs, fs = fast_simplification.simplify(v.astype(np.float32), f.astype(np.int32), target_reduction=1 - BODY_TRIS / len(f), agg=5)
        v, f = np.asarray(vs, float), np.asarray(fs, int)
    # ориентация наружу
    n = geom.normals(v, f)
    probe = v + n * 0.004
    if np.median(geom.body_dist(m.prims, probe)) < 0:
        f = f[:, ::-1]
    return v, f


def body_attribs(m, v):
    """по расстояниям до примитивов: веса костей и область материала каждой вершины"""
    bones = list(m.J.keys()); bi = {b: i for i, b in enumerate(bones)}
    solid = [p for p in m.prims if not p.sub]
    D = np.stack([p.dist(v) for p in solid], 1).astype(np.float32)
    subs = [p for p in m.prims if p.sub]
    dmin = D.min(1, keepdims=True)
    W = np.exp(-(D - dmin) / (0.016 * m.k))
    W[D - dmin > 0.07 * m.k] = 0
    out = np.zeros((len(v), len(bones)), np.float32)
    for j, p in enumerate(solid):
        if p.skin is None:
            out[:, bi[p.bone]] += W[:, j]
        else:   # юбка: сверху — таз, ниже — ноги
            _, hy, knee = p.skin
            add_skirt(out, bi, v, W[:, j], hy, knee)
    # область: ближайший примитив (вырезы — по своей поверхности)
    reg = np.array([p.mat for p in solid])[D.argmin(1)]
    for p in subs:
        d = np.abs(p.dist(v))
        reg = np.where((d < 0.006 * m.k) & (p.mat != reg), np.where(p.mat >= 0, p.mat, reg), reg)
    return out, reg


def add_skirt(out, bi, v, w, hy, knee):
    t = np.clip((hy - v[:, 1]) / max(hy - knee, 1e-3), 0, 1.4)
    leg = np.clip(t * 0.85, 0, 0.9)
    right = np.clip(0.5 + v[:, 0] / 0.18, 0, 1)
    out[:, bi['hips']] += w * (1 - leg)
    for side, frac in (('l', 1 - right), ('r', right)):
        shin = np.clip(t - 1.0, 0, 0.4)
        out[:, bi[side + '_thigh']] += w * leg * frac * (1 - shin)
        out[:, bi[side + '_shin']] += w * leg * frac * shin


def part_weights(m, part, bones, bi):
    n = len(part['v']); out = np.zeros((n, len(bones)), np.float32)
    w = part['weights']
    if w is None:
        out[:, bi[part['bone']]] = 1
    elif isinstance(w, tuple):
        add_skirt(out, bi, part['v'], np.ones(n, np.float32), w[1], w[2])
    else:
        for bone, val in w:
            out[:, bi[bone]] += val
    return out


def is_open(f):
    """сетка с краями (лист волос, перо, фартук)"""
    e = np.sort(np.concatenate([f[:, [0, 1]], f[:, [1, 2]], f[:, [2, 0]]]), 1)
    return (np.unique(e, axis=0, return_counts=True)[1] == 1).any()


def occlusion(m, p, n):
    ao = np.ones(len(p))
    for d, wgt in ((0.012, 0.35), (0.035, 0.35), (0.09, 0.3)):
        s = geom.body_dist(m.prims, p + n * d * m.k)
        ao -= wgt * np.clip(1 - s / (d * m.k), 0, 1)
    return np.clip(ao, 0.0, 1.0)


def raster(uv, f, size):
    """для каждого пикселя атласа: номер треугольника и барицентрики"""
    tri = np.full((size, size), -1, np.int32); bar = np.zeros((size, size, 3), np.float32)
    P = uv * size
    for t, (a, b, c) in enumerate(f):
        p0, p1, p2 = P[a], P[b], P[c]
        x0 = max(int(min(p0[0], p1[0], p2[0]) - 1), 0); x1 = min(int(max(p0[0], p1[0], p2[0]) + 2), size)
        y0 = max(int(min(p0[1], p1[1], p2[1]) - 1), 0); y1 = min(int(max(p0[1], p1[1], p2[1]) + 2), size)
        det = (p1[1] - p2[1]) * (p0[0] - p2[0]) + (p2[0] - p1[0]) * (p0[1] - p2[1])
        if x1 <= x0 or y1 <= y0 or abs(det) < 1e-9:
            continue
        gx, gy = np.meshgrid(np.arange(x0, x1) + 0.5, np.arange(y0, y1) + 0.5)
        l0 = ((p1[1] - p2[1]) * (gx - p2[0]) + (p2[0] - p1[0]) * (gy - p2[1])) / det
        l1 = ((p2[1] - p0[1]) * (gx - p2[0]) + (p0[0] - p2[0]) * (gy - p2[1])) / det
        l2 = 1 - l0 - l1
        eps = -0.6 / np.sqrt(abs(det) + 1e-9) - 0.02
        ins = (l0 >= eps) & (l1 >= eps) & (l2 >= eps)
        if not ins.any():
            continue
        ys, xs = np.nonzero(ins)
        tri[ys + y0, xs + x0] = t
        bar[ys + y0, xs + x0] = np.stack([l0[ys, xs], l1[ys, xs], l2[ys, xs]], 1)
    return tri, bar


def bake(m, v, n, f, uv, reg, two, seed):
    size = ATLAS
    tri, bar = raster(uv, f, size)
    mask = tri >= 0
    T = tri[mask]; B = bar[mask].astype(float)
    ids = f[T]
    P = (v[ids] * B[..., None]).sum(1)
    N = geom.norm((n[ids] * B[..., None]).sum(1))
    Rg = reg[ids[:, 0]]
    cnt = len(P)
    C = np.zeros((cnt, 3)); R = np.zeros(cnt); Mt = np.zeros(cnt); H = np.zeros(cnt); E = np.zeros((cnt, 3))
    Px = P + N * 0.0; eps = 0.0022
    # касательные треугольников (по UV)
    e1 = v[f[:, 1]] - v[f[:, 0]]; e2 = v[f[:, 2]] - v[f[:, 0]]
    d1 = uv[f[:, 1]] - uv[f[:, 0]]; d2 = uv[f[:, 2]] - uv[f[:, 0]]
    r = d1[:, 0] * d2[:, 1] - d2[:, 0] * d1[:, 1]
    r = np.where(np.abs(r) < 1e-12, 1e-12, r)
    Tg = (e1 * d2[:, 1:2] - e2 * d1[:, 1:2]) / r[:, None]
    Bt = (e2 * d1[:, 0:1] - e1 * d2[:, 0:1]) / r[:, None]
    Tg = Tg[T]; Bt = Bt[T]
    Tg = geom.norm(Tg - N * (Tg * N).sum(1, keepdims=True))
    Bv = geom.norm(Bt - N * (Bt * N).sum(1, keepdims=True))
    Hu = np.zeros(cnt); Hv = np.zeros(cnt)
    for i, g in enumerate(m.regions):
        s = Rg == i
        if not s.any():
            continue
        kind = g['kind']
        if kind == 'flat':
            C[s] = shade.col(g['col']) * (0.85 + 0.3 * shade.fbm(P[s] * 40))[:, None]; R[s] = 0.5
        elif kind == 'eyeball':
            c = np.tile(shade.col(g['col']), (s.sum(), 1))
            veins = 1 - np.abs(shade.fbm(P[s] * 75) * 2 - 1)
            c = shade.mix(c, c * shade.col((200, 40, 40)), shade.smooth(0.9, 0.99, veins))
            C[s] = c; R[s] = 0.08
        elif kind == 'static':
            nz = shade.vnoise(P[s] * 320 + seed); lines = 0.6 + 0.4 * np.sin(P[s][:, 1] * 520)
            C[s] = (nz * lines)[:, None] * shade.col(g['col']); R[s] = 0.1; E[s] = C[s] * 1.0
        else:
            c, rr, mt, h, e = shade.material(kind, g['col'], P[s], seed)
            C[s] = c; R[s] = rr; Mt[s] = mt; H[s] = h; E[s] = e
            _, _, _, hu, _ = shade.material(kind, g['col'], P[s] + Tg[s] * eps, seed)
            _, _, _, hv, _ = shade.material(kind, g['col'], P[s] + Bv[s] * eps, seed)
            Hu[s] = hu - h; Hv[s] = hv - h
        if g['rough'] is not None:
            R[s] = g['rough']
        if g['metal'] is not None:
            Mt[s] = g['metal']
        if g['glow'] is not None:
            gl = np.asarray(g['glow'], float)
            if kind == 'static':
                E[s] = C[s] * gl
            else:
                E[s] = np.tile(gl, (s.sum(), 1)); C[s] = shade.col(g['col'])
    # кровь
    s_amt = m.s['blood']
    bloodable = np.array([g['kind'] not in ('flat', 'eyeball', 'static', 'void') and g['glow'] is None for g in m.regions])
    if s_amt > 0:
        rng = np.random.RandomState(seed + 5)
        fn = int(3 + 4 * s_amt)
        hc = m.head_c
        cents = [hc + geom.V(0.012, -0.055, -0.09) * m.k, m.J['r_hand'] + geom.V(0, -0.06, 0), m.J['l_hand'] + geom.V(0, -0.06, 0)]
        rads = [0.028 * s_amt, 0.06, 0.05]
        front = np.nonzero((N[:, 2] < -0.3) & bloodable[Rg] & (P[:, 1] > 0.5 * m.k))[0]
        if len(front):
            for i in rng.choice(front, min(fn, len(front)), replace=False):
                cents.append(P[i]); rads.append(0.022 + 0.045 * rng.rand() * s_amt / 2)
        bm = bloodable[Rg]
        c2, r2, h2 = shade.blood(P[bm], C[bm], R[bm], H[bm], cents, np.array(rads) * m.k, seed, min(1.0, 0.45 + 0.3 * s_amt))
        C[bm] = c2; R[bm] = r2
    ao = occlusion(m, P, N)
    ts = two[ids[:, 0]]
    ao[ts] = np.maximum(ao[ts], occlusion(m, P[ts], -N[ts]))
    C = C * (0.35 + 0.65 * ao)[:, None]
    low = np.clip((0.35 - P[:, 1]) / 0.35, 0, 1)
    C = shade.mix(C, C * shade.col((120, 96, 76)), low * 0.8 * bloodable[Rg])
    # карта нормалей: возмущение по высоте
    strength = 0.00085 / eps
    nt = np.stack([-Hu * strength, Hv * strength, np.ones(cnt)], 1)
    nt = geom.norm(nt)

    def image(values, fill):
        img = np.zeros((size, size, values.shape[1])); img[:] = fill
        img[mask] = values
        _, (iy, ix) = distance_transform_edt(~mask, return_indices=True)
        img = img[iy, ix]
        return Image.fromarray(np.clip(img * 255 + 0.5, 0, 255).astype(np.uint8))

    albedo = image(np.clip(C, 0, 1), 0)
    normal = image(nt * 0.5 + 0.5, (0.5, 0.5, 1.0))
    orm = image(np.stack([ao, np.clip(R, 0.04, 1), np.clip(Mt, 0, 1)], 1), (1, 0.7, 0)).resize((size // 2, size // 2), Image.LANCZOS)
    emis = None; emax = float(E.max()) if cnt else 0
    if emax > 0.02:
        emis = image(np.clip(E / emax, 0, 1), 0).resize((size // 2, size // 2), Image.LANCZOS)
    return albedo, normal, orm, emis, emax


def quat(rx, ry, rz):
    def ax(i, a):
        q = [0.0, 0.0, 0.0, np.cos(a / 2)]; q[i] = np.sin(a / 2); return q
    def mul(a, b):
        ax_, ay, az, aw = a; bx, by, bz, bw = b
        return [aw * bx + ax_ * bw + ay * bz - az * by, aw * by - ax_ * bz + ay * bw + az * bx,
                aw * bz + ax_ * by - ay * bx + az * bw, aw * bw - ax_ * bx - ay * by - az * bz]
    return mul(mul(ax(1, ry), ax(0, rx)), ax(2, rz))


class Glb:
    def __init__(self):
        self.bin = bytearray(); self.views = []; self.acc = []

    def view(self, data, target=None):
        while len(self.bin) % 4:
            self.bin.append(0)
        v = {'buffer': 0, 'byteOffset': len(self.bin), 'byteLength': len(data)}
        if target:
            v['target'] = target
        self.bin += data; self.views.append(v); return len(self.views) - 1

    def add(self, arr, type_, ctype, target=None, minmax=False):
        a = {'bufferView': self.view(arr.tobytes(), target), 'componentType': ctype, 'count': len(arr), 'type': type_}
        if minmax:
            a['min'] = np.atleast_1d(arr.min(0)).tolist(); a['max'] = np.atleast_1d(arr.max(0)).tolist()
        self.acc.append(a); return len(self.acc) - 1

    def write(self, path, js):
        while len(self.bin) % 4:
            self.bin.append(0)
        js = dict(js, asset={'version': '2.0'}, accessors=self.acc, bufferViews=self.views, buffers=[{'byteLength': len(self.bin)}])
        j = json.dumps(js, separators=(',', ':')).encode()
        while len(j) % 4:
            j += b' '
        with open(path, 'wb') as fh:
            fh.write(struct.pack('<III', 0x46546C67, 2, 12 + 8 + len(j) + 8 + len(self.bin)))
            fh.write(struct.pack('<II', len(j), 0x4E4F534A)); fh.write(j)
            fh.write(struct.pack('<II', len(self.bin), 0x004E4942)); fh.write(self.bin)


def export(path, m, v, n, f, uv, W, images, clips):
    albedo, normal, orm, emis, emax = images
    bones = list(m.J.keys()); bi = {b: i for i, b in enumerate(bones)}
    idx = np.argsort(-W, 1)[:, :4]
    wt = np.take_along_axis(W, idx, 1)
    wt = wt / np.maximum(wt.sum(1, keepdims=True), 1e-9)
    idx = np.where(wt > 0, idx, 0)
    g = Glb()
    attr = {'POSITION': g.add(v.astype(np.float32), 'VEC3', 5126, 34962, True),
            'NORMAL': g.add(n.astype(np.float32), 'VEC3', 5126, 34962),
            'TEXCOORD_0': g.add(uv.astype(np.float32), 'VEC2', 5126, 34962),
            'JOINTS_0': g.add(idx.astype(np.uint8), 'VEC4', 5121, 34962),
            'WEIGHTS_0': g.add(wt.astype(np.float32), 'VEC4', 5126, 34962)}
    ind = g.add(f.astype(np.uint32).reshape(-1), 'SCALAR', 5125, 34963)
    nodes = []
    for b in bones:
        p = m.par[b]
        t = m.J[b] - (m.J[p] if p else 0)
        nodes.append({'name': b, 'translation': [float(x) for x in t]})
    for b in bones:
        ch = [bi[c] for c in bones if m.par[c] == b]
        if ch:
            nodes[bi[b]]['children'] = ch
    ibm = np.zeros((len(bones), 16), np.float32)
    for i, b in enumerate(bones):
        M = np.eye(4); M[:3, 3] = -m.J[b]; ibm[i] = M.T.reshape(-1)
    ibm_acc = g.add(ibm, 'MAT4', 5126)
    mesh_node = len(nodes)
    nodes.append({'name': 'body', 'mesh': 0, 'skin': 0})

    def img(pim, q=88):
        b = io.BytesIO(); pim.save(b, 'JPEG', quality=q, subsampling=0 if q > 88 else 2)
        return {'bufferView': g.view(b.getvalue()), 'mimeType': 'image/jpeg'}

    ims = [img(albedo, 86), img(normal, 90), img(orm, 82)]
    mat = {'name': 'monster', 'doubleSided': True,
           'pbrMetallicRoughness': {'baseColorTexture': {'index': 0}, 'metallicRoughnessTexture': {'index': 2}, 'metallicFactor': 1.0, 'roughnessFactor': 1.0},
           'normalTexture': {'index': 1}}
    used = []
    if emis is not None:
        ims.append(img(emis, 85))
        mat['emissiveTexture'] = {'index': 3}; mat['emissiveFactor'] = [1.0, 1.0, 1.0]
        mat['extensions'] = {'KHR_materials_emissive_strength': {'emissiveStrength': float(emax)}}
        used.append('KHR_materials_emissive_strength')
    anims = []
    for cname, clip in clips.items():
        times, poses, root = clip
        tacc = g.add(np.array(times, np.float32), 'SCALAR', 5126, None, True)
        samplers = []; channels = []
        names = set()
        for p in poses:
            names |= set(p.keys())
        for bn in bones:   # все кости — чтобы поза прошлого клипа не «залипала»
            if bn == 'root':
                continue
            q = np.array([quat(*p.get(bn, (0, 0, 0))) for p in poses], np.float32)
            for i in range(1, len(q)):
                if np.dot(q[i], q[i - 1]) < 0:
                    q[i] = -q[i]
            samplers.append({'input': tacc, 'output': g.add(q, 'VEC4', 5126), 'interpolation': 'LINEAR'})
            channels.append({'sampler': len(samplers) - 1, 'target': {'node': bi[bn], 'path': 'rotation'}})
        tr = np.array([m.J['root'] + np.array(r) * m.k for r in root], np.float32)
        samplers.append({'input': tacc, 'output': g.add(tr, 'VEC3', 5126), 'interpolation': 'LINEAR'})
        channels.append({'sampler': len(samplers) - 1, 'target': {'node': bi['root'], 'path': 'translation'}})
        rq = np.array([quat(*p.get('root', (0, 0, 0))) for p in poses], np.float32)
        samplers.append({'input': tacc, 'output': g.add(rq, 'VEC4', 5126), 'interpolation': 'LINEAR'})
        channels.append({'sampler': len(samplers) - 1, 'target': {'node': bi['root'], 'path': 'rotation'}})
        anims.append({'name': cname, 'samplers': samplers, 'channels': channels})
    js = {'scene': 0, 'scenes': [{'nodes': [bi['root'], mesh_node]}], 'nodes': nodes,
          'meshes': [{'primitives': [{'attributes': attr, 'indices': ind, 'material': 0}]}],
          'skins': [{'joints': [bi[b] for b in bones], 'inverseBindMatrices': ibm_acc, 'skeleton': bi['root']}],
          'materials': [mat], 'textures': [{'source': i, 'sampler': 0} for i in range(len(ims))], 'images': ims,
          'samplers': [{'magFilter': 9729, 'minFilter': 9987, 'wrapS': 33071, 'wrapT': 33071}], 'animations': anims}
    if used:
        js['extensionsUsed'] = used
    g.write(path, js)


def build(spec, path, style):
    from .body import Monster
    m = Monster(spec)
    bones = list(m.J.keys()); bi = {b: i for i, b in enumerate(bones)}
    v, f = body_mesh(m)
    W, reg = body_attribs(m, v)
    N = geom.normals(v, f)
    V_, F_, N_, W_, R_, T_ = [v], [f], [N], [W], [reg], [np.zeros(len(v), bool)]
    off = len(v)
    for p in m.parts:
        pv, pf = p['v'], p['f']
        V_.append(pv); F_.append(pf + off); off += len(pv)
        N_.append(geom.normals(pv, pf)); W_.append(part_weights(m, p, bones, bi)); R_.append(np.full(len(pv), p['mat']))
        T_.append(np.full(len(pv), is_open(pf)))
    v = np.concatenate(V_); f = np.concatenate(F_); N = np.concatenate(N_); W = np.concatenate(W_); reg = np.concatenate(R_); two = np.concatenate(T_)
    atlas = xatlas.Atlas()
    atlas.add_mesh(v.astype(np.float32), f.astype(np.uint32), N.astype(np.float32))
    po = xatlas.PackOptions(); po.resolution = ATLAS; po.padding = 2; po.bilinear = True
    co = xatlas.ChartOptions(); co.max_iterations = 1
    atlas.generate(co, po)
    vmap, fi, uv = atlas[0]
    fi = fi.astype(int)
    v, N, W, reg, two = v[vmap], N[vmap], W[vmap], reg[vmap], two[vmap]
    images = bake(m, v, N, fi, uv.astype(float), reg, two, spec.get('seed', 1))
    clips = anim.clips(m, style)
    export(path, m, v, N, fi, uv, W, images, clips)
    return dict(tris=len(fi), verts=len(v), height=float(v[:, 1].max()))
