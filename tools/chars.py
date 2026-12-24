"""Персонажи игры: курьер и трое охотников + ведущий. python3 chars.py <папка проекта> [имя …]"""
import sys, os
import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter
from mh import *
import gore_tex

TX = ARA + '/textures/'
_base = load_base(); _W = body_weights(len(_base[0]))
def img(n, size=None):
    im = Image.open(TX + n).convert('RGB')
    if size: im = im.resize((size, size), Image.LANCZOS)
    return np.asarray(im).astype(float) / 255
def lum(c): return c @ np.array([.3, .59, .11])
def to8(c): return (np.clip(c, 0, 1) * 255 + .5).astype(np.uint8)
def blur(a, r): return np.asarray(Image.fromarray(to8(a)).filter(ImageFilter.GaussianBlur(r))).astype(float) / 255
def height_nrm(h, k): return gore_tex.nrm(h, k)
def mixn(a, b):
    """сложение карт нормалей"""
    a, b = a / 127.5 - 1, b / 127.5 - 1; n = np.stack([a[..., 0] + b[..., 0], a[..., 1] + b[..., 1], a[..., 2] * b[..., 2]], -1); n /= np.linalg.norm(n, axis=-1, keepdims=True); return to8(n * .5 + .5)
def orm(r, m=0.): return to8(np.stack([np.ones_like(r), r, np.zeros_like(r) + m], -1))


class Body:
    def __init__(s, spec):
        V, T, F, FT = _base; V = morph(V, spec); s.y0 = V[:13380, 1].min(); V = (V - [0, s.y0, 0]) * S; s.V = V; s.W = _W
        s.J = joints(_base[0] * 0 + V)[0]; s.m = Mesh(V, F, T, FT, _W, 'skin'); s.H = V[:13380, 1].max(); s.parts = {}
    def px(s, name, mat, tuck=True):
        m, dv = proxy(name, s.V / S, s.W, mat); m.v = m.v * S
        return m, dv


# ---------------- кровь ----------------
from mh import _hash
def _h(i, k): return _hash(i.astype(np.int64) + k * 977)
def stain(P, c, r, seed, soft=.35, drip=0.):
    """пятно вокруг точки c радиуса r; drip — длина потёков вниз"""
    d = np.nan_to_num(P) - c; n = fbm(np.nan_to_num(P) * 14 / max(r, .05) * .1 + seed, 5) - .5; m = 1 - ss(1 - soft, 1 + soft * .3, np.linalg.norm(d, axis=-1) / r + n * 1.6)
    if drip:
        a = np.stack([P[..., 0] * 55, np.zeros_like(P[..., 0]) + seed, P[..., 2] * 55], -1); L = drip * noise(a) ** 2; k = (np.linalg.norm(d[..., [0, 2]], axis=-1) < r * .9) & (d[..., 1] < 0) & (-d[..., 1] < r * .5 + L); w = ss(.45, .6, noise(a * 1.7 + 5)); m = np.maximum(m, k * w)
    return m
def bleed(c, rough, b, dry=.3, k=.92):
    """накладывает кровь b (0..1) на цвет/шероховатость"""
    col = lerp(np.array([.30, .008, .010]), np.array([.13, .012, .010]), np.clip(b * 1.4 - .4, 0, 1)); c = lerp(c, col * (1 - dry * .3), np.clip(b * k, 0, 1)); return c, lerp2(rough, .22 + dry * .35, np.clip(b, 0, 1))
def lerp2(a, b, k): return a * (1 - k) + b * k


def atlas_bake(m, size, wbones=()):
    P, N = bake(m, size); ex = {}
    if wbones:
        q = m.copy(); q.v = np.stack([m.w[:, [BI[b] for b in g]].sum(1) for g in wbones] + [np.zeros(len(m.v))] * (3 - len(wbones)), 1); E = np.nan_to_num(bake(q, size)[0]); return P, N, E
    return P, N


FONT = '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'
def back_print(n=900):
    """собственная афиша на спину: вымышленный фестиваль"""
    im = Image.new('L', (n, int(n * 1.35)), 0); d = ImageDraw.Draw(im); f = lambda s: ImageFont.truetype(FONT, s)
    def ctr(y, t, s): w = d.textlength(t, font=f(s)); d.text(((n - w) / 2, y), t, 255, font=f(s))
    ctr(10, 'NIGHT', 210); ctr(210, 'SIGNAL', 178); d.rectangle((40, 420, n - 40, 432), fill=255)
    cx, cy = n // 2, 660   # вышка и волны
    for r in (90, 140, 190, 240): d.arc((cx - r, cy - 60 - r, cx + r, cy - 60 + r), 200, 340, 255, 14)
    d.polygon([(cx, cy - 70), (cx - 110, cy + 190), (cx - 84, cy + 190), (cx, cy - 10), (cx + 84, cy + 190), (cx + 110, cy + 190)], fill=255)
    for k in range(4): y = cy + 30 + k * 44; w = 22 + k * 17; d.line((cx - w, y, cx + w, y + 20), 255, 9); d.line((cx + w, y, cx - w, y + 20), 255, 9)
    for i, t in enumerate(('ГЛУХИЕ ЛЕСА * ПЕЧЬ № 9', 'ПОЛЫНЬ * ШУМ * СЕРЫЙ ДВОР', 'МЁРТВЫЙ ЭФИР * СОЛЬ', 'ОДНА НОЧЬ / 04:44 / ВХОД СВОБОДНЫЙ')): ctr(890 + i * 72, t, (50, 47, 56, 36)[i])
    a = np.asarray(im).astype(float) / 255; y, x = np.mgrid[0:a.shape[0], 0:a.shape[1]] / 9.; crack = ss(.30, .42, fbm(np.stack([x, y, x * 0], -1), 4)); return a * (.35 + .65 * crack)


def knit(P, N, k=900.):
    """мелкая вязка/ткань — высота"""
    q = np.nan_to_num(P); return .5 + .25 * np.sin(q[..., 1] * k) * np.sin((q[..., 0] + q[..., 2]) * k)


# ---------------- оболочки: капюшон, мешок ----------------
def radial(center, src, nth, nal, a0, a1, tmax, axis, margin, cap, cone=.32, it=3, tback=True):
    """оболочка вокруг центра: полярный угол a от оси axis (0 — вперёд), азимут t (0 — вверх)"""
    ax = np.asarray(axis, float); ax /= np.linalg.norm(ax); up = np.array([0, 1., 0]); up = up - ax * (up @ ax); up /= np.linalg.norm(up); rt = np.cross(up, ax)
    TT = np.linspace(-1, 1, nth); Al = np.linspace(0, 1, nal); D = np.zeros((nal, nth, 3))
    for i, q in enumerate(Al):
        T = TT * (tmax + (np.pi - tmax) * ss(.05, .5, q) if tback else tmax)
        for j, t in enumerate(T): a = (a0(t) if callable(a0) else a0); a = a + (a1 - a) * q; D[i, j] = ax * np.cos(a) + (up * np.cos(t) + rt * np.sin(t)) * np.sin(a)
    d = src - center; r = np.linalg.norm(d, axis=1); u = d / r[:, None]; ok = r < cap; u, r = u[ok], r[ok]
    C = np.einsum('ijk,lk->ijl', D, u); R = np.where(C > np.cos(cone), r * (1 - (1 - C) * 1.2), 0).max(-1)
    R = np.where(R <= 0, np.nan, R); R = np.where(np.isnan(R), np.nanmedian(R), R) + margin
    low = (D[..., 1] < -.1); R = np.where(low, np.minimum(R, .178), R); QQ = np.linspace(0, 1, nal)[:, None] * np.ones(nth); R = np.where((QQ > .35) & low, np.maximum(R, .160), R)
    for _ in range(it):
        q = np.pad(R, 1, mode='edge'); R = np.maximum(R * .35 + .65 * (q[2:, 1:-1] + q[:-2, 1:-1] + q[1:-1, 2:] + q[1:-1, :-2]) / 4, R - .02)
    return center + D * R[..., None], D, R
def gridmesh(P, uv0=(0, 0), uv1=(1, 1), w=None, mat='mat', close=False, flip=False):
    n, m = P.shape[:2]; F = []
    for i in range(n - 1):
        for j in range(m - (0 if close else 1)): q = [i * m + j, i * m + (j + 1) % m, (i + 1) * m + (j + 1) % m, (i + 1) * m + j]; F.append(q[::-1] if flip else q)
    uu = np.stack(np.meshgrid(np.linspace(uv0[0], uv1[0], m + (1 if close else 0)), np.linspace(uv0[1], uv1[1], n)), -1).reshape(-1, 2); mm = m + (1 if close else 0); FT = []
    for i in range(n - 1):
        for j in range(m - (0 if close else 1)): q = [i * mm + j, i * mm + j + 1, (i + 1) * mm + j + 1, (i + 1) * mm + j]; FT.append(q[::-1] if flip else q)
    W = np.zeros((n * m, len(BONES))) if w is None else w; return Mesh(P.reshape(-1, 3), F, uu, FT, W, mat)
def near_w(v, src, k=4):
    out = np.zeros((len(v), len(BONES)))
    for i, p in enumerate(v): d = ((src.v - p) ** 2).sum(1); o = np.argpartition(d, k)[:k]; a = 1 / (d[o] + 1e-5); out[i] = (src.w[o] * a[:, None]).sum(0) / a.sum()
    return out
def rigid(n, b): w = np.zeros((n, len(BONES))); w[:, BI[b]] = 1; return w
def used(m): return np.unique(m.f)


def rbox(c, sz, r=.35, n=14, bend=None, mat='mat'):
    """скруглённая «подушка» (сумка)"""
    th = np.linspace(0, 2 * np.pi, n * 4, endpoint=False); ph = np.linspace(-np.pi / 2, np.pi / 2, n); sg = lambda x, e: np.sign(x) * np.abs(x) ** e
    P = np.array([[[sg(np.cos(p), r) * sg(np.cos(t), r) * sz[0], sg(np.sin(p), r) * sz[1], sg(np.cos(p), r) * sg(np.sin(t), r) * sz[2]] for t in th] for p in ph]); P = P + c
    return gridmesh(P, w=None, mat=mat, close=True, flip=True)


# ---------------- рассечение и срезы ----------------
CUTS = {'head': ('neck', .30, 'head'), 'arm_r': ('upperarm_r', .45, 'forearm_r'), 'arm_l': ('upperarm_l', .45, 'forearm_l')}


def cap(ring, nrm, neck, bone_w, seed=1):
    """крышка среза: рваный край, кость чуть торчит"""
    c = ring.mean(0); n = nz(nrm); f = np.array([0, 0, 1.]) if neck else np.array([0, 1., 0]); f = nz(f - n * (f @ n)); r = np.cross(f, n) if neck else np.cross(f, n)
    d = ring - c; a = np.arctan2(d @ f, d @ r); rad = np.linalg.norm(d - np.outer(d @ n, n), axis=1); K = 48; A = np.linspace(-np.pi, np.pi, K, endpoint=False); R = np.zeros(K)
    for i, x in enumerate(A): w = np.exp(-((a - x + np.pi) % (2 * np.pi) - np.pi) ** 2 / .012); R[i] = np.quantile(np.repeat(rad, np.maximum(1, (w * 20 / w.max()).astype(int))), .95) if w.max() > 1e-6 else np.median(rad)
    R = np.maximum((R + np.roll(R, 1) + np.roll(R, -1)) / 3, .8 * np.median(R)); rng = np.random.default_rng(seed); P = []
    prof = [(1.0, -.012), (.985, .002), (.86, .006), (.62, .002), (.42, .006), (.27, .010), (.22, .016 if not neck else .010), (.10, .014 if not neck else .010), (0, .010)]
    for q, h in prof: P.append(c + (r * np.cos(A)[:, None] + f * np.sin(A)[:, None]) * (R * q)[:, None] * .97 + n * (h + rng.normal(0, .0025 if .3 < q < .95 else 0, K))[:, None])
    P = np.array(P); m = gridmesh(P, w=None, mat='gore', close=True, flip=True); ox = .5 if neck else 0; uv = []
    for q, h in prof:
        for A1 in np.append(A, np.pi): uv.append([ox + .25 + .245 * q * np.cos(A1), 1 - (.25 - .245 * q * np.sin(A1))])
    m.uv = np.array(uv); m.w = np.tile(bone_w, (len(m.v), 1)); fn = np.cross(m.v[m.f[:, 1]] - m.v[m.f[:, 0]], m.v[m.f[:, 2]] - m.v[m.f[:, 0]]).sum(0)
    if fn @ n < 0: m.f = m.f[:, ::-1]; m.ft = m.ft[:, ::-1]
    return m
def nz(v): v = np.asarray(v, float); return v / max(np.linalg.norm(v), 1e-9)


def dismember(ms, J, qn=.30):
    """режет все сетки: {'body': [...], 'head': [...], …} + крышки 'cap_*'; возвращает также отдельные части (для полёта)"""
    out = {'body': ms}; loose = {}
    for part, (b, q, b2) in CUTS.items():
        q = qn if part == 'head' else q
        a, e = J[BI[b]], J[BI[b2]]; c = a + (e - a) * q; n = nz(e - a) if part != 'head' else nz([0, 1, .38]); keep, cut, rings = [], [], []; rw = []
        for m in out['body']:
            side = (m.v - c) @ n
            wm = m.w[:, [i for i in range(len(BONES)) if chain(i, BI[b])]].sum(1) > .30   # только своя конечность
            side = np.where(wm, side, -.05 - np.abs(side)); u = used(m)
            if (side[u] <= 0).all(): keep.append(m); continue
            if (side[u] > 0).all(): cut.append(m); continue
            A, B, ring = m.split(side); cut.append(A); keep.append(B)
            if len(ring) > 5 and m.mat.startswith(('skin', 'cloth')): rings.append(ring); rw.append(m.w[wm & (np.abs(side) < .04)].mean(0))
        if not rings: raise ValueError(f'срез {part}: контур пуст')
        out['body'] = keep; out[part] = cut; R = min(rings, key=lambda r: np.linalg.norm(r - r.mean(0), axis=1).mean()); W = np.mean(rw, 0); W = W / W.sum(); R = R[np.abs((R - c) @ n) < .006]
        out['cap_' + part] = [cap(R, n, part == 'head', W)]; k = cap(R, -n, part == 'head', W, 5); loose[part] = (cut + [k], c, n); out['stub_' + part] = None
    return {k: v for k, v in out.items() if v is not None}, loose
def cutup(ms, J):
    for q in (.30, .45, .15, .60, .75, 0.):
        try: return dismember(ms, J, q)
        except ValueError as e: print(q, e)
    raise ValueError('не режется')
def chain(i, r):
    while i >= 0:
        if i == r: return True
        i = PI[i]
    return False


def gore_mat(g): g.material('gore', tex='uri:../tex/gore_c.jpg', nrm='uri:../tex/gore_n.jpg', orm='uri:../tex/gore_r.jpg', rough=1, metal=1, double=True)


# ---------------- общая сборка ----------------
def skin(B, tex, paint=None, size=2048, wb=()):
    c = img(tex, size); l = lum(c); hp = l - blur(l, 5); n = height_nrm(hp * 1.0 + .5, 5.); r = np.clip(.52 - hp * 1.2 + (blur(l, 12) - .5) * -.05, .3, .8); P = N = E = None
    if paint: P, N, E = atlas_bake(B.m, size, wb or (('head',),)); c, r, n = paint(c, r, n, P, N, E)
    return c, r, n
def cloth(m, name, paint, size=2048):
    c = img(name + '.jpg', size); try_n = TX + name + '_normal.jpg'; n = to8(img(name + '_normal.jpg', size)) if os.path.exists(try_n) else height_nrm(lum(c), 2.)
    P, N = bake(m, size); cloth.U = upper(m, size); return paint(c, np.full((size, size), .85), n, P, N)
def upper(m, size=None):
    """верх костюма (рубашка/куртка) отдельно от штанов: по связным кускам сетки"""
    k = m.islands(); u = used(m); hip = np.quantile(m.v[u, 1], .5); f = np.zeros(len(m.v))
    for i in np.unique(k[u]): s = k == i; f[s] = float(m.v[s, 1].mean() > hip)
    if size is None: return f
    q = m.copy(); q.v = np.stack([f] * 3, 1); return np.nan_to_num(bake(q, size)[0][..., 0]) > .5
def recolor(c, col, k=1., ref=None):
    """перекраска с сохранением складок"""
    l = lum(c); b = blur(l, 40); d = np.clip(l / np.maximum(b, .03), .3, 1.8) ** k; return d[..., None] * np.array(col)
def inflate(m, d, mask=None, folds=.0):
    n = m.normals(); k = d if mask is None else d * mask
    if folds: k = k + folds * (fbm(m.v * [9, 22, 9] + 3, 3) - .4) * (1 if mask is None else mask)
    m.v = m.v + n * np.broadcast_to(np.asarray(k), (len(m.v),))[:, None]; return m
def eyes(B, g, color, dead=False):
    m, _ = B.px('eyes_high-poly', 'eye'); c = img(f'eyes_{color}.png', 512)
    g.material('eye', tex=to8(c), rough=.08); return m
def teeth(B, g, dirt=.5):
    m, _ = B.px('teeth_teeth_base', 'teeth'); c = img('teeth_teeth_base.png', 512) * lerp(np.array([1, 1, 1.]), np.array([.75, .55, .3]), np.full((512, 512), dirt)); g.material('teeth', tex=to8(c), rough=.3)
    t, _ = B.px('tongue_tongue01', 'tongue'); g.material('tongue', tex=TX + 'tongue_tongue01.jpg', rough=.35); return [m, t]
def cards(B, g, name, key, color=(1, 1, 1)):
    m, _ = B.px(name, key); im = Image.open(f'{TX}{name}.png').convert('RGBA'); s = 1024 if im.width > 1024 else im.width; a = np.asarray(im.resize((s, s), Image.LANCZOS)).astype(float) / 255; a[..., :3] *= color
    g.material(key, tex=to8(a), rough=.6, mask=True, double=True); return m


def grips(J):
    """точки хвата в кистях: ось Y — вдоль рукояти (к большому пальцу), Z — лезвием вперёд"""
    from motion import Rig, m2q
    R = Rig(J); out = []
    for d in 'lr': f0, g0, pn = R.hand[d]; M = np.stack([np.cross(g0, f0), g0, f0], 1); out.append((f'grip_{d}', f'hand_{d}', f0 * .082 + pn * .030, m2q(M[None])[0]))
    return out


def finish(name, B, g, ms, loose_dir, anims, gore=True, extra=None):
    gore_mat(g); sk = g.skeleton(B.J, grips(B.J))
    if gore:
        parts, loose = cutup(ms, B.J)
        for k, v in parts.items(): g.mesh(k, v, sk)
        for k, (mm, c, n) in loose.items():
            q = GLB(); q.b = bytearray(); src = g
            # отдельная часть: та же палитра материалов, геометрия относительно среза
            q.mats = {}
            for m in mm:
                if m.mat not in q.mats: copy_mat(g, q, m.mat)
            q.mesh(k, [shift(m, -c) for m in mm]); q.save(f'{loose_dir}/{name}_{k}.glb')
    else:
        for k, v in (ms.items() if isinstance(ms, dict) else {'body': ms}.items()): g.mesh(k, v, sk)
    if extra: extra(g)
    for a in anims(B): g.anim(*a)
    g.save(f'{loose_dir}/{name}.glb'); print(name, 'H', round(B.H, 3), os.path.getsize(f'{loose_dir}/{name}.glb') // 1024, 'KB', sum(len(m.f) for m in ms) if isinstance(ms, list) else '', 'tris', flush=True)
def shift(m, d): m = m.copy(); m._n = m.N(); m.v = m.v + d; return m
def copy_mat(a, b, name):
    j = json.loads(json.dumps(a.j['materials'][a.mats[name]]))
    def tx(t):
        im = a.j['images'][a.j['textures'][t['index']]['source']]
        if 'uri' in im: b.j['images'].append(dict(im)); b.j['textures'].append({'source': len(b.j['images']) - 1, 'sampler': 0}); t['index'] = len(b.j['textures']) - 1; return
        v = a.j['bufferViews'][im['bufferView']]; data = bytes(a.b[v['byteOffset']:v['byteOffset'] + v['byteLength']])
        im2 = Image.open(io.BytesIO(data)); im2 = im2.resize((min(1024, im2.width),) * 2, Image.LANCZOS) if im2.width > 1024 else im2; f = io.BytesIO(); png = im2.mode == 'RGBA'; im2.save(f, 'PNG' if png else 'JPEG', **({} if png else {'quality': 88}))
        b.j['images'].append({'bufferView': b.view(f.getvalue()), 'mimeType': 'image/png' if png else 'image/jpeg'}); b.j['textures'].append({'source': len(b.j['images']) - 1, 'sampler': 0}); t['index'] = len(b.j['textures']) - 1
    p = j['pbrMetallicRoughness']
    for t in (p.get('baseColorTexture'), p.get('metallicRoughnessTexture'), j.get('normalTexture'), j.get('emissiveTexture')):
        if t: tx(t)
    b.j['materials'].append(j); b.mats[name] = len(b.j['materials']) - 1


# ================= КУРЬЕР =================
def hero(out, anims):
    B = Body({**macro(.55, .32, .56), 'head/head-oval': .5, 'nose/nose-scale-horiz-decr': .3}); g = GLB(); J = B.J; hd = J[BI['head']]
    sh, dv = B.px('outfit_male_casualsuit02', 'cloth'); hip = J[0][1]; up = upper(sh); inflate(sh, .011, up, .012); inflate(sh, .003, 1 - up, .004)
    shoes, dv2 = B.px('shoes_shoes04', 'shoes'); shoes.v[:, 1] = np.maximum(shoes.v[:, 1], 0)
    # капюшон
    src = np.concatenate([B.V[used(B.m)], sh.v]); ctr = hd + np.array([0, .055, .015])
    rim = lambda t: np.radians(66 - 10 * np.cos(t) + 16 * abs(np.sin(t / 2)) ** 4)
    P, D, R = radial(ctr, src, 57, 26, rim, np.pi, np.radians(142), [0, -.05, 1], .026, .25, .34, 5)
    qa = np.linspace(0, 1, 26)[:, None]; T = np.linspace(-1, 1, 57)[None]; w = fbm(P * [16, 9, 16] + 2, 3) - .5
    P = P + D * (w * .016)[..., None]; P[..., 2] -= .035 * np.exp(-((qa - .72) / .22) ** 2) * np.exp(-(T / .5) ** 2); P[..., 1] -= .012 * np.exp(-((qa - .5) / .2) ** 2) * np.exp(-(T / .4) ** 2)
    rimin = np.stack([P[0] + D[0] * -.004 - [0, 0, .001], P[0] - D[0] * .012 - np.array([0, 0, .012]), P[1] - D[1] * .014 - np.array([0, 0, .03])]); rimout = np.stack([P[0] + D[0] * .002 + [0, 0, .004]])
    PP = np.concatenate([rimin[::-1], rimout, P[0:1] + D[0:1] * .006, P[1:]]); hood = gridmesh(PP, mat='cloth_hood', flip=True); hw = near_w(hood.v, Mesh(B.V, _base[2], _base[1], _base[3], _W)); y = hood.v[:, 1]; k = ss(J[BI['neck']][1] - .02, hd[1] - .02, y)[:, None]; W = near_w(hood.v, sh); hood.w = W * (1 - k) + rigid(len(hood.v), 'head') * k
    # ткань: серая толстовка, чёрные джинсы, кровь, афиша на спине
    pr = back_print()
    def paint_c(c, r, n, P, N):
        y = np.nan_to_num(P[..., 1]); x = np.nan_to_num(P[..., 0]); z = np.nan_to_num(P[..., 2]); h = cloth.U * 1.; q = np.nan_to_num(P); logo = (1 - ss(.115, .15, np.abs(x))) * ss(J[BI['spine3']][1] - .20, J[BI['spine3']][1] - .16, y) * (N[..., 2] > .1); c = lerp(c, np.full(3, .5), logo * h)
        arm = ss(.0, .03, np.abs(x) - .23); spk = (_h(np.floor(q * 900), 3) - .5) * .10 + (fbm(q * 260, 2) - .5) * .10
        gr = recolor(c, (.40, .40, .405), .55) * (1 + spk)[..., None] * (.86 + .22 * fbm(q * 9, 3))[..., None]; bl = recolor(c, (.030, .031, .035), .9) * (.8 + .6 * fbm(q * [40, 200, 40], 3))[..., None]
        col = lerp(bl, gr, h); hem = sh.v[used(sh)][upper(sh)[used(sh)] > .5, 1].min(); rib = h * (1 - ss(hem + .055, hem + .062, y)); pk = np.abs(x) - (.135 - .05 * ss(hem + .10, hem + .21, y)); pq = np.maximum(pk, np.maximum(hem + .065 - y, y - hem - .22)); col *= (1 - .5 * np.exp(-(pq / .0022) ** 2) * (N[..., 2] > .2) * h)[..., None]; col *= (1 - .18 * rib * (.5 + .5 * np.sin(np.arctan2(x, z) * 160)))[..., None]
        # афиша
        bk = (N[..., 2] < -.25) & (np.abs(x) < .155); u = (-x + .155) / .31; v = (J[BI['spine3']][1] + .205 - y) / (.31 * 1.35); ok = bk & (u > 0) & (u < 1) & (v > 0) & (v < 1); ph, pw = pr.shape; ink = np.where(ok, pr[np.clip((v * ph).astype(int), 0, ph - 1), np.clip((u * pw).astype(int), 0, pw - 1)], 0); u2 = np.where(ok, ink, 0); col = lerp(col, np.array([.035, .035, .04]), u2 * .9)
        b = np.zeros_like(y); s = J[BI['spine3']]
        for c0, rr, sd, dr in ((s + [.16, .19, -.08], .10, 1, .18), (s + [-.19, .17, -.05], .085, 2, .12), (s + [.02, .20, -.12], .07, 5, .2), (J[BI['forearm_r']] + [0, .02, -.02], .07, 3, 0), (J[BI['hand_r']] + [0, .05, 0], .085, 6, 0), (J[BI['forearm_l']] + [0, -.04, 0], .05, 8, 0), (s + [-.05, -.02, .14], .09, 9, .16), (s + [.10, .10, .12], .06, 12, .1)): b = np.maximum(b, stain(P, c0, rr, sd, .4, dr))
        b = np.maximum(b * .8, drops(P, 3, .42, 1.2) * .85 * ss(.3, .6, fbm(q * 5 + 9, 3))); b = b * lerp2(.55, 1, h)
        col, r = bleed(col, r, b, .75, .72); fresh = np.clip(b, 0, 1) * h; col = lerp(col, np.array([.36, .055, .065]), fresh * .35); dirt = ss(.45, .75, fbm(q * 7 + 4, 4)) * .35 * (1 - ss(.0, .6, y)); col = lerp(col, np.array([.16, .13, .10]), dirt); n = mixn(n, height_nrm(knit(P, N), .5)); return col, r, n
    c, r, n = cloth(sh, 'outfit_male_casualsuit02', paint_c); g.material('cloth', tex=to8(c), nrm=n, orm=orm(r), rough=1, metal=1)
    def paint_h():
        P, N = bake(hood, 1024); q = np.nan_to_num(P); col = np.ones((1024, 1024, 3)) * [.235, .24, .25] * (1 + (_h(np.floor(q * 900), 3) - .5) * .10 + (fbm(q * 260, 2) - .5) * .1)[..., None] * (.80 + .36 * fbm(q * 14, 4))[..., None]; v = (np.mgrid[0:1024, 0:1024][0] / 1024.)
        seam = np.exp(-((np.abs(np.mgrid[0:1024, 0:1024][1] / 1024. - .5) - .10) / .003) ** 2); col *= (1 - .45 * seam)[..., None]; inn = ss(.90, .92, v); col = lerp(col, col * .5, inn)
        b = np.zeros((1024, 1024))
        for c0, rr, sd in ((ctr + [.07, .09, -.08], .085, 4), (ctr + [-.05, .02, -.15], .07, 7), (ctr + [.09, -.08, -.06], .075, 2), (ctr + [-.09, .08, .0], .05, 11)): b = np.maximum(b, stain(P, c0, rr, sd, .45, .1))
        b = np.maximum(b * .85, drops(P, 8, .5, 1.1) * .8 * ss(.4, .6, fbm(q * 9, 3))); rr = np.full(b.shape, .88); col, rr = bleed(col, rr, b, .75, .72); col = lerp(col, np.array([.38, .06, .07]), b * .4); g.material('cloth_hood', tex=to8(col), nrm=height_nrm(knit(P, N) * .5 + fbm(q * 14, 4) * 2.5 - seam * .6, 2.), orm=orm(rr), rough=1, metal=1, double=True)
    paint_h()
    # перчатки без пальцев, грязь и кровь на лице
    def paint_s(c, r, n, P, N, E):
        q = np.nan_to_num(P); hand = ss(.45, .55, E[..., 0]); tip = ss(.45, .55, E[..., 1]); gl = hand * (1 - tip); lea = np.array([.022, .022, .024]) * (.7 + .8 * fbm(q * 120, 3))[..., None]; c = lerp(c, lea, gl); r = lerp2(r, .55, gl); d = ss(.45, .7, fbm(q * 18, 4)) * .35; c = lerp(c, c * [.55, .47, .40], d)
        b = np.maximum(drops(P, 5, .35, .7) * ss(.4, .6, fbm(q * 12, 3)), stain(P, hd + [.05, .02, .09], .035, 3, .5, .06) * .8); b = np.maximum(b, stain(P, J[BI['hand_r']] + [-.02, -.06, .05], .05, 2, .6)); return (*bleed(c, r, b * .85, .5), n)
    s, r, n = skin(B, 'skin_young_caucasian_male.jpg', paint_s, 2048, (['hand_l', 'hand_r'] + [f'f{k}{x}_{d}' for k in '12345' for x in 'ab' for d in 'lr'], [f'f{k}b_{d}' for k in '12345' for d in 'lr'])); g.material('skin', tex=to8(s), nrm=n, orm=orm(r), rough=1, metal=1, nscale=.8)
    c = img('outfit_shoes04.jpg', 1024); g.material('shoes', tex=to8(recolor(c, (.028, .027, .027), .8)), nrm=to8(img('outfit_shoes04_normal.jpg', 1024)), rough=.55)
    body = B.m.copy().drop_verts(np.concatenate([dv, dv2])); hair = cards(B, g, 'hair_short04', 'hair', (.45, .38, .33)); hair.v = ctr + (hair.v - ctr) * .97
    # сумка через правое плечо, на левом бедре
    hipL = J[BI['thigh_l']] + np.array([.135, .055, -.035]); bag = rbox([0, 0, 0], (.062, .125, .165), .38, 14, mat='bag'); flap = rbox([.028, .035, 0], (.046, .098, .172), .30, 12, mat='bag')
    def tilt(m): R = rotz(-6) @ roty(-8); m.v = m.v @ R.T + hipL; m.w = rigid(len(m.v), 'pelvis') * .75 + rigid(len(m.v), 'thigh_l') * .25; return m
    for m in (bag, flap): m.v = m.v + (fbm(m.v * 22, 3) - .5)[:, None] * .02 * m.normals(); tilt(m)
    # ремень: плоскость через правое плечо и левое бедро
    a = J[BI['clav_r']] * .35 + J[BI['upperarm_r']] * .65 + np.array([.02, .03, 0]); b0 = hipL + [-.02, .10, 0]; ax = nz(a - b0); zf = np.array([0, 0, 1.]); pn = nz(np.cross(ax, zf)); c0 = (a + b0) / 2; allv = np.concatenate([sh.v, P[8:].reshape(-1, 3)]); L = []; TH = np.linspace(0, 2 * np.pi, 72, endpoint=False)
    dd = sh.v - c0; near = np.abs(dd @ pn) < .035; torso = near & (sh.w[:, [BI[f'forearm_{s}'] for s in 'lr'] + [BI[f'calf_{s}'] for s in 'lr']].sum(1) < .1) & ((dd @ ax) > -np.linalg.norm(a - b0) * .5 - .04); dd = dd[torso]; u = np.stack([dd @ ax, dd @ zf], 1); hull = [max((u @ [np.cos(t), np.sin(t)]).max(), .05) for t in TH]
    # выпуклая огибающая (опорная функция → точки)
    pts = []
    hr = np.array(hull)
    for t in TH: cs = np.cos(t - TH); pts.append(min((hr / np.where(cs > .05, cs, np.nan))[cs > .05]) + .006)
    pts = np.array(pts); pts = (np.roll(pts, 1) + pts * 2 + np.roll(pts, -1)) / 4; ctrline = np.array([c0 + ax * np.cos(t) * p + zf * np.sin(t) * p for t, p in zip(TH, pts)]); on = np.array([ax * np.cos(t) + zf * np.sin(t) for t in TH]); wd = .021
    ribs = np.stack([ctrline - pn * wd - on * .003, ctrline - pn * wd + on * .002, ctrline + pn * wd + on * .002, ctrline + pn * wd - on * .003, ctrline - pn * wd - on * .003]); strap = gridmesh(ribs, (0, 0), (8, 1), None, 'strap', True); strap.w = near_w(strap.v, sh)
    # декор сумки: ткань, вышивка
    def paint_b():
        n = 1024; P0, N0 = bake(flap, n); q = np.nan_to_num(P0) * 1.; col = np.ones((n, n, 3)) * [.105, .115, .060] * (.72 + .5 * fbm(q * 30, 4))[..., None] * (1 + .25 * (knit(P0, N0, 1500) - .5))[..., None]; yy, xx = np.mgrid[0:n, 0:n] / n
        im = Image.new('RGB', (n, n), 0); d = ImageDraw.Draw(im); mk = Image.new('L', (n, n), 0); d2 = ImageDraw.Draw(mk)
        for X, Y, R0, cc in ((985, 560, 20, (180, 60, 50)), (30, 610, 14, (190, 150, 60)), (60, 540, 11, (150, 70, 90))):
            for k in range(6): an = k * np.pi / 3; e = (X + np.cos(an) * R0 - R0 * .6, Y + np.sin(an) * R0 * 1.6 - R0 * .8, X + np.cos(an) * R0 + R0 * .6, Y + np.sin(an) * R0 * 1.6 + R0 * .8); d.ellipse(e, fill=cc); d2.ellipse(e, fill=230)
        col = lerp(col, np.asarray(im) / 255. * .8, np.asarray(mk) / 255.); st = np.exp(-((np.abs(yy - .5) - .30) / .002) ** 2) * (np.sin(xx * 900) > -.2); col = lerp(col, np.array([.35, .33, .2]), st * .6)
        b = np.maximum(drops(P0, 9, .3, 1.2), stain(P0, hipL + [.05, .10, -.10], .06, 4, .4, .1)); r = np.full((n, n), .9); col, r = bleed(col, r, b * .8, .7, .75); g.material('bag', tex=to8(col), nrm=height_nrm(knit(P0, N0, 1500) * .5 + fbm(q * 30, 4) * 2 - st, 1.5), orm=orm(r), rough=1, metal=1)
        g.material('strap', (.050, .054, .030, 1), rough=.9, double=True)
    paint_b()
    cords = []
    for sg in (-1, 1):
        n0 = J[BI['spine3']] + np.array([sg * .045, .23, 0]); ln = []
        for q in np.linspace(0, 1, 14): y = n0[1] - q * (.17 if sg > 0 else .21); xx = n0[0] + sg * .006 * np.sin(q * 5); w2 = sh.v[(np.abs(sh.v[:, 1] - y) < .02) & (np.abs(sh.v[:, 0] - xx) < .025)]; ln.append([xx, y, (w2[:, 2].max() if len(w2) else ln[-1][2]) + .005])
        ln = np.array(ln); ln[:, 2] = np.convolve(np.pad(ln[:, 2], 1, mode='edge'), [.25, .5, .25], 'valid'); tt = np.linspace(0, 2 * np.pi, 7, endpoint=False); m = gridmesh(np.array([[l + np.array([np.cos(a), 0, np.sin(a)]) * (.0032 if i < 13 else .0045) for a in tt] for i, l in enumerate(ln)]), mat='cord', close=True); m.w = near_w(m.v, sh); cords.append(m)
    g.material('cord', (.62, .60, .57, 1), rough=.9, double=True)
    ms = cords + [body, sh, hood, shoes, hair, eyes(B, g, 'grey'), cards(B, g, 'eyebrows_eyebrow001', 'brow', (.3, .25, .22)), cards(B, g, 'eyelashes_eyelashes01', 'lash')] + teeth(B, g, .1) + [bag, flap, strap]
    finish('hero', B, g, {'body': ms}, out, anims, gore=False); return B
def rotz(a): a = np.radians(a); return np.array([[np.cos(a), -np.sin(a), 0], [np.sin(a), np.cos(a), 0], [0, 0, 1]])
def roty(a): a = np.radians(a); return np.array([[np.cos(a), 0, np.sin(a)], [0, 1, 0], [-np.sin(a), 0, np.cos(a)]])


def dirty_cloth(cols, split, blood_pts, seed=1, dirt=.5, rough=.88):
    """cols: [(верх), (низ)] цвета, split: высота раздела"""
    def f(c, r, n, P, N):
        q = np.nan_to_num(P); y = q[..., 1]; h = cloth.U * 1.; col = lerp(recolor(c, cols[1], .9), recolor(c, cols[0], .75), h) * (.72 + .5 * fbm(q * 8 + seed, 4))[..., None]
        g1 = ss(.42, .72, fbm(q * [6, 4, 6] + seed * 3, 5)) * dirt; col = lerp(col, col * [.45, .37, .27] + [.012, .008, .003], g1); col = lerp(col, np.array([.05, .04, .03]), ss(.5, .75, fbm(q * 15 + 7 + seed, 4)) * dirt * .7); b = np.zeros_like(y)
        for c0, rr, dr in blood_pts: b = np.maximum(b, stain(P, np.array(c0), rr, seed + rr * 10, .4, dr))
        b = np.maximum(b, drops(P, seed, .55, 1.3) * ss(.35, .6, fbm(q * 4 + seed, 3)) * .95); col, r = bleed(col, r * 0 + rough, b, .5, .9); return col, r, mixn(n, height_nrm(knit(P, N, 1100), .4))
    return f


def sack(B, g, src, W, seed=3):
    """мешковина на голове: прорези глаз, верёвка на шее, кровь у рта"""
    hd = B.J[BI['head']]; ctr = hd + np.array([0, .06, .02]); nth = 64; T = np.linspace(-np.pi, np.pi, nth, endpoint=False); el = np.concatenate([np.linspace(np.pi / 2, -.95, 34)]); d = B.V[used(B.m)] - ctr; r = np.linalg.norm(d, axis=1); ok = (r < .22) & (B.V[used(B.m)][:, 1] > B.J[BI['neck']][1] + .02); u = d[ok] / r[ok][:, None]; r = r[ok]
    D = np.array([[[np.cos(e) * np.sin(t), np.sin(e), np.cos(e) * np.cos(t)] for t in T] for e in el]); C = D @ u.T; R = np.where(C > np.cos(.30), r * (1 - (1 - C)), 0).max(-1) + .012
    for _ in range(3): R = R * .4 + .15 * (np.roll(R, 1, 1) + np.roll(R, -1, 1) + np.concatenate([R[:1], R[:-1]]) + np.concatenate([R[1:], R[-1:]]))
    P = ctr + D * R[..., None]; e = el[:, None]; f = fbm(P * [30, 9, 30] + seed, 3) - .5; P = P + D * (f * .022)[..., None]; P[..., 1] += .035 * ss(.9, 1.5, e) * (1 + .5 * np.sin(T * 3))[None]; # сужение у шеи и складки юбкой
    nk = B.J[BI['neck']] + np.array([0, .035, .012]); skirt = []
    for k, (yy, rr, am) in enumerate(((.012, .076, .004), (.0, .070, .003), (-.014, .078, .006), (-.034, .098, .012), (-.052, .122, .016))): fr = 1 + 0 * T; skirt.append(np.stack([nk[0] + np.sin(T) * (rr + am * np.sin(T * 9 + k)), nk[1] + yy + am * .4 * np.sin(T * 7), nk[2] + np.cos(T) * (rr + am * np.sin(T * 9 + k)) * 1.05], -1))
    P = np.concatenate([P, np.array(skirt)]); m = gridmesh(P, mat='cloth_sack', close=True, flip=False); k = ss(nk[1] - .03, nk[1] + .04, m.v[:, 1])[:, None]; m.w = rigid(len(m.v), 'head') * k + rigid(len(m.v), 'neck') * (1 - k)
    a = np.linspace(0, 2 * np.pi, 40, endpoint=False); ropes = []
    for yy, rr in ((.004, .076), (-.006, .077)):
        tb = np.array([[[nk[0] + np.sin(t) * (rr + .006 * np.cos(q)), nk[1] + yy + .006 * np.sin(q), nk[2] + np.cos(t) * (rr + .006 * np.cos(q)) * 1.05] for t in a] for q in np.linspace(0, 2 * np.pi, 7)]); q = gridmesh(tb, (0, 0), (30, 1), None, 'rope', True, True); q.w = rigid(len(q.v), 'neck'); ropes.append(q)
    n = 1024; Pm, Nm = bake(m, n); q = np.nan_to_num(Pm); yy, xx = np.mgrid[0:n, 0:n] / n; wv = (.5 + .5 * np.sin(xx * 2 * np.pi * 150)) * .5 + (.5 + .5 * np.sin(yy * 2 * np.pi * 110)) * .5; wv = wv * (.7 + .6 * fbm(np.stack([xx * 150, yy * 12, xx * 0], -1), 2)); col = np.array([.34, .25, .145]) * (.45 + .75 * wv)[..., None] * (.6 + .7 * fbm(q * 11, 4))[..., None]; ho = np.zeros((n, n))
    ey = hd + np.array([0, .062, 0]); 
    for s in (-1, 1): dx = (q[..., 0] - s * .033) / .021; dy = (q[..., 1] - ey[1] - .002) / .014; ho = np.maximum(ho, (1 - ss(.8, 1.05, np.hypot(dx, dy) + (fbm(q * 90, 3) - .5) * .8)) * (q[..., 2] > ey[2] + .03))
    mouth = hd + np.array([0, -.022, .11]); ln = np.exp(-((q[..., 1] - mouth[1] - .004 * np.sin(q[..., 0] * 90)) / .0035) ** 2) * (np.abs(q[..., 0]) < .045) * (q[..., 2] > ey[2]); st = (np.abs(((q[..., 0] / .011) % 1) - .5) < .12) * (np.abs(q[..., 1] - mouth[1]) < .013) * (np.abs(q[..., 0]) < .046) * (q[..., 2] > ey[2])
    b = np.maximum(stain(Pm, mouth + [0, -.01, 0], .055, seed, .5, .14), stain(Pm, ctr + [.06, .10, .02], .06, seed + 3, .5, .12)); b = np.maximum(b, drops(Pm, seed, .5, .9) * .9); rr = np.full((n, n), .93); col, rr = bleed(col, rr, b, .5, .88); col = lerp(col, np.array([.008, .004, .004]), np.maximum(ho, ln)); col = lerp(col, np.array([.03, .025, .02]), st * .9)
    g.material('cloth_sack', tex=to8(col), nrm=height_nrm(wv * .8 + fbm(q * 40, 3) * 1.5 - ho * 2 - ln * 2 + st, 2.), orm=orm(rr), rough=1, metal=1, double=True); g.material('rope', (.20, .14, .08, 1), rough=.95); return [m] + ropes


# ================= САНИТАР (мешок на голове, комбинезон) =================
def orderly(out, anims):
    B = Body(macro(.8, .82, .62, 'old')); g = GLB(); J = B.J; sh, dv = B.px('outfit_male_worksuit01', 'cloth'); inflate(sh, .004, None, .006); shoes, dv2 = B.px('shoes_shoes03', 'shoes'); shoes.v[:, 1] = np.maximum(shoes.v[:, 1], 0); s3 = J[BI['spine3']]
    def pc(c, r, n, P, N):
        q = np.nan_to_num(P); blue = ss(.05, .16, c[..., 2] - c[..., 0]); col = lerp(recolor(c, (.50, .47, .40), .8), recolor(c, (.30, .335, .30), 1.), blue) * (.7 + .55 * fbm(q * 8, 4))[..., None]; g1 = ss(.4, .7, fbm(q * [6, 4, 6], 5)); col = lerp(col, col * [.45, .36, .25], g1 * .75); b = np.zeros(g1.shape)
        for c0, rr, dr in ((s3 + [.02, -.02, .20], .20, .5), (s3 + [-.08, -.28, .20], .17, .4), (J[BI['thigh_r']] + [0, -.1, .1], .13, .3), (J[BI['forearm_r']] + [0, .1, 0], .08, 0)): b = np.maximum(b, stain(P, c0, rr, 3 + rr * 9, .4, dr))
        b = np.maximum(b, drops(P, 4, .6, 1.5) * ss(.35, .6, fbm(q * 4, 3))); col, r = bleed(col, r, b, .5, .92); return col, r, mixn(n, height_nrm(knit(P, N, 900), .5))
    c, r, n = cloth(sh, 'outfit_male_worksuit01', pc); g.material('cloth', tex=to8(c), nrm=n, orm=orm(r), rough=1, metal=1)
    def ps(c, r, n, P, N, E):
        q = np.nan_to_num(P); c = c * [.80, .80, .74]; c = lerp(c, c * [.5, .42, .36], ss(.45, .7, fbm(q * 14, 4)) * .6); b = np.maximum(drops(P, 7, .6, 1.) * .9, ss(.35, .65, fbm(q * 13 + 5, 4)) * ss(.4, .9, E[..., 0])); return (*bleed(c, r, b, .35), n)
    s, r, n = skin(B, 'skin_old_caucasian_male.jpg', ps, 2048, (['forearm_l', 'forearm_r', 'hand_l', 'hand_r'] + [f'f{k}{x}_{d}' for k in '12345' for x in 'ab' for d in 'lr'],)); g.material('skin', tex=to8(s), nrm=n, orm=orm(r), rough=1, metal=1)
    g.material('shoes', tex=to8(recolor(img('outfit_shoes03.jpg', 1024), (.05, .045, .04), .8)), rough=.5); body = B.m.copy().drop_verts(np.concatenate([dv, dv2])); hw = body.w[:, [BI['head'], BI['jaw']]].sum(1); body.keep(~(hw[body.f] > .6).all(1))
    finish('orderly', B, g, [body, sh, shoes] + sack(B, g, None, None), out, anims); return B


# ================= ОХОТНИК (бинты) =================
def hunter(out, anims):
    B = Body({**macro(.75, .45, .60, 'young')}); g = GLB(); J = B.J; hd = J[BI['head']]; sh, dv = B.px('outfit_male_casualsuit05', 'cloth'); inflate(sh, .002, None, .004); shoes, dv2 = B.px('shoes_shoes01', 'shoes'); shoes.v[:, 1] = np.maximum(shoes.v[:, 1], 0); s3 = J[BI['spine3']]; hip = J[0][1]
    c, r, n = cloth(sh, 'outfit_male_casualsuit05', dirty_cloth(((.115, .105, .07), (.055, .058, .07)), hip - .09, ((s3 + [.05, .05, .17], .16, .4), (s3 + [-.12, -.2, .15], .13, .3), (J[BI['hand_l']] + [0, .08, 0], .10, 0), (J[BI['hand_r']] + [0, .08, 0], .11, 0), (J[BI['calf_l']] + [0, .1, .1], .09, .2)), 4, .7)); g.material('cloth', tex=to8(c), nrm=n, orm=orm(r), rough=1, metal=1)
    # бинты: витки по голове рельефом
    def turns(q): 
        d = q - (hd + [0, .06, .01]); a = np.arctan2(d[..., 0], d[..., 2]); t1 = d[..., 1] / .030 + .55 * np.sin(a + .7) + a / (2 * np.pi); t2 = (d[..., 1] * .75 + d[..., 0] * .66) / .034 + .3 * np.sin(a * 2); return a, t1, t2
    def ps(c, r, n, P, N, E):
        q = np.nan_to_num(P); a, t1, t2 = turns(q); hm = ss(.5, .6, E[..., 0]); f1, f2 = t1 % 1, t2 % 1; top = noise(np.stack([np.floor(t1), np.floor(t2), a * 0], -1) * 3.7) > .45; f = np.where(top, f1, f2); edge = ss(0, .10, f) * (1 - ss(.93, 1, f)); hgt = (.35 + .65 * f) * edge; gz = .5 + .25 * (np.sin(q[..., 1] * 5200) + np.sin((q[..., 0] + q[..., 2]) * 5200)); bd = np.array([.60, .54, .42]) * (.55 + .5 * edge)[..., None] * (.72 + .35 * gz)[..., None] * (.65 + .6 * fbm(q * 16, 4))[..., None]
        ey = hd + np.array([0, .062, .0]); fr = q[..., 2] > hd[2] + .03; gap = np.zeros(f.shape)
        for s in (-1, 1): gap = np.maximum(gap, (1 - ss(.75, 1.05, np.hypot((q[..., 0] - s * .032) / .026, (q[..., 1] - ey[1]) / .0145) + (fbm(q * 60, 2) - .5) * .35)) * fr)
        mo = (1 - ss(.7, 1.05, np.hypot(q[..., 0] / .034, (q[..., 1] - hd[1] + .020) / .017) + (fbm(q * 60 + 3, 2) - .5) * .5)) * fr; k = hm * (1 - np.maximum(gap, mo)); sc = c * [.72, .50, .42]; mt, mh_ = gore_tex.meat(q[..., 0] * 9, q[..., 1] * 9, 1.2, 4); sc = lerp(sc, mt * .9, np.maximum(gap, mo) * .75); c = lerp(sc, bd, k); hd2 = q - hd
        b = np.maximum.reduce([stain(P, hd + [.032, .055, .10], .040, 2, .5, .10), stain(P, hd + [-.032, .058, .10], .032, 5, .5, .12), stain(P, hd + [0, -.03, .10], .05, 7, .5, .12), stain(P, hd + [-.06, .13, .0], .06, 9, .5, .08), drops(P, 6, .45, .8)]); hands = ss(.4, .6, E[..., 1]) * ss(.35, .6, fbm(q * 15, 4)); r = lerp2(r, .92, k); c, r = bleed(c, r, np.maximum(b * .9, hands), .4, .85); nn = height_nrm(hgt * 1.3 * k + gz * .1 * k - gap * .3, 5.); n = np.where(k[..., None] > .4, nn, n); return c, r, n
    s, r, n = skin(B, 'skin_middleage_caucasian_male.jpg', ps, 2048, (['head', 'jaw'], ['hand_l', 'hand_r'] + [f'f{k}{x}_{d}' for k in '12345' for x in 'ab' for d in 'lr'])); g.material('skin', tex=to8(s), nrm=n, orm=orm(r), rough=1, metal=1)
    g.material('shoes', tex=to8(recolor(img('outfit_shoes01.jpg', 1024), (.06, .045, .035), .9)), nrm=to8(img('outfit_shoes01_normal.jpg', 1024)), rough=.55); body = B.m.copy().drop_verts(np.concatenate([dv, dv2])); hv = body.w[:, [BI['head'], BI['jaw']]].sum(1) > .55; vv = body.v.copy(); q0 = body.copy(); q0.smooth(6, .6, hv); d = vv - (hd + [0, .05, .02]); ear = hv & (np.abs(d[:, 0]) > .066); body.v = np.where(ear[:, None], q0.v, vv); inflate(body, .004, ss(.5, .9, body.w[:, BI['head']]) * (np.abs(d[:, 1] - .01) > .02))
    finish('hunter', B, g, [body, sh, shoes, eyes(B, g, 'ice')] + teeth(B, g, .9), out, anims); return B


# ================= БЕГУН (череп на лице) =================
def runner(out, anims):
    B = Body({**macro(.45, .12, .5)}); g = GLB(); J = B.J; hd = J[BI['head']]; sh, dv = B.px('outfit_male_casualsuit06', 'cloth'); inflate(sh, .002, None, .004); s3 = J[BI['spine3']]; hip = J[0][1]; shoes, dv2 = B.px('shoes_shoes02', 'shoes'); shoes.v[:, 1] = np.maximum(shoes.v[:, 1], 0)
    c, r, n = cloth(sh, 'outfit_male_casualsuit06', dirty_cloth(((.40, .37, .30), (.09, .10, .12)), hip - .07, ((s3 + [0, .08, .14], .17, .5), (s3 + [.1, -.22, .14], .15, .4), (s3 + [-.1, .1, -.12], .12, .3), (J[BI['thigh_r']] + [0, -.2, .1], .12, .3)), 8, .85)); g.material('cloth', tex=to8(c), nrm=n, orm=orm(r), rough=1, metal=1)
    def ps(c, r, n, P, N, E):
        q = np.nan_to_num(P); f = q - hd; hm = ss(.45, .6, E[..., 0]); fr = ss(.0, .045, f[..., 2]) * hm * ss(-.075, -.055, f[..., 1]); w = fbm(q * 45, 4); c = c * [.86, .83, .80]; white = lerp(c, np.array([.62, .60, .54]), np.clip(fr * (.55 + .6 * ss(.3, .6, w)), 0, 1)); bk = np.zeros(w.shape); wob = (w - .5) * .5
        for s in (-1, 1): bk = np.maximum(bk, 1 - ss(.85, 1.1, np.hypot((f[..., 0] - s * .034) / .029, (f[..., 1] - .058) / .027) + wob)); bk = np.maximum(bk, 1 - ss(.8, 1.1, np.hypot((f[..., 0] - s * .062) / .016, (f[..., 1] + .005) / .035) + wob))
        bk = np.maximum(bk, 1 - ss(.8, 1.1, np.abs(f[..., 0]) / np.maximum(.004 + (.045 - f[..., 1]) * .32, .001) + np.where((f[..., 1] > .008) & (f[..., 1] < .032), 0, 9) + wob)); ml = np.abs(f[..., 1] + .022 - f[..., 0] ** 2 * 5); bk = np.maximum(bk, (1 - ss(.0025, .0045, ml)) * (np.abs(f[..., 0]) < .055)); bk = np.maximum(bk, (np.abs((f[..., 0] / .0115) % 1 - .5) < .13) * (ml < .013) * (np.abs(f[..., 0]) < .052) * .9)
        c = lerp(white, np.array([.012, .011, .012]), bk * fr * (.75 + .35 * w)); c = lerp(c, c * [.5, .42, .36], ss(.45, .7, fbm(q * 14, 4)) * .55 * (1 - fr)); b = np.maximum.reduce([stain(P, hd + [0, -.04, .10], .05, 4, .5, .14), drops(P, 9, .6, 1.) * .9, ss(.35, .6, fbm(q * 13, 4)) * ss(.4, .8, E[..., 1])]); return (*bleed(c, r, b, .35, .88), n)
    s, r, n = skin(B, 'skin_young_caucasian_male2.jpg', ps, 2048, (['head', 'jaw', 'neck'], ['hand_l', 'hand_r'] + [f'f{k}{x}_{d}' for k in '12345' for x in 'ab' for d in 'lr'])); g.material('skin', tex=to8(s), nrm=n, orm=orm(r), rough=1, metal=1)
    g.material('shoes', tex=to8(img('outfit_shoes02.jpg', 1024) * [.5, .45, .4]), rough=.8); body = B.m.copy().drop_verts(np.concatenate([dv, dv2]))
    finish('runner', B, g, [body, sh, shoes, eyes(B, g, 'ice'), cards(B, g, 'eyelashes_eyelashes01', 'lash'), cards(B, g, 'hair_short02', 'hair', (.25, .22, .2))] + teeth(B, g, .8), out, anims); return B


# ================= РЕЖИССЁР (кинескоп вместо головы) =================
def director(out, anims):
    B = Body(macro(.85, .70, .80, 'old')); g = GLB(); J = B.J; hd = J[BI['head']]; sh, dv = B.px('outfit_toigo_male_double-breasted_suit', 'cloth'); shoes, dv2 = B.px('shoes_shoes03', 'shoes'); shoes.v[:, 1] = np.maximum(shoes.v[:, 1], 0); s3 = J[BI['spine3']]
    def pc(c, r, n, P, N):
        q = np.nan_to_num(P); col = c * [.62, .56, .50] * (.75 + .4 * fbm(q * 9, 4))[..., None]; b = np.maximum(drops(P, 2, .5, 1.4) * .9, stain(P, J[BI['hand_r']] + [0, .1, 0], .13, 4, .5)); b = np.maximum(b, stain(P, J[BI['hand_l']] + [0, .1, 0], .11, 6, .5)); col, r = bleed(col, r, b, .5, .9); return col, r * .95, n
    c, r, n = cloth(sh, 'outfit_toigo_male_double-breasted_suit', pc); g.material('cloth', tex=to8(c), nrm=n, orm=orm(r), rough=1, metal=1)
    def ps(c, r, n, P, N, E): q = np.nan_to_num(P); return (*bleed(c * [.85, .8, .76], r, np.maximum(drops(P, 3, .5), ss(.3, .55, fbm(q * 12, 4)) * .95), .2), n)
    s, r, n = skin(B, 'skin_old_caucasian_male.jpg', ps, 1024); g.material('skin', tex=to8(s), nrm=n, orm=orm(r), rough=1, metal=1); g.material('shoes', tex=TX + 'outfit_shoes03.jpg', rough=.25); body = B.m.copy().drop_verts(np.concatenate([dv, dv2])); hw = body.w[:, [BI['head'], BI['jaw']]].sum(1); body.keep(~(hw[body.f] > .75).all(1))
    # фартук мясника: огибающая груди и бёдер спереди
    src = np.concatenate([sh.v]); src = src[sh.w[:, [BI[f'{b}_{s}'] for b in ('upperarm', 'forearm', 'hand') for s in 'lr']].sum(1) < .25]; ys = np.linspace(s3[1] + .20, J[BI['calf_l']][1] + .02, 34); an = np.linspace(-1, 1, 29); rows = []; prev = None
    for y in ys:
        hw2 = np.interp(y, [ys[-1], J[0][1] - .1, J[0][1] + .15, s3[1] + .02, ys[0]], [1.45, 1.5, 1.45, .95, .50]); sl = src[np.abs(src[:, 1] - y) < .035]; cz = J[0][2] if y < s3[1] else s3[2]; t = np.arctan2(sl[:, 0], sl[:, 2] - cz); rad = np.hypot(sl[:, 0], sl[:, 2] - cz); rr = []
        for a in an * hw2: m = np.cos(t - a) > .92; rr.append((rad[m] * np.cos(t[m] - a)).max() if m.any() else .15)
        rr = np.array(rr) + .012; rr = rr if prev is None else np.maximum(rr, prev - .02) if y < J[0][1] else rr; prev = rr; rows.append(np.stack([np.sin(an * hw2) * rr, np.full(len(an), y), cz + np.cos(an * hw2) * rr], -1))
    P = np.array(rows); 
    for _ in range(3): Q = np.pad(P, ((1, 1), (1, 1), (0, 0)), mode='edge'); P[1:-1, 1:-1] = P[1:-1, 1:-1] * .4 + .15 * (Q[2:, 1:-1] + Q[:-2, 1:-1] + Q[1:-1, 2:] + Q[1:-1, :-2])[1:-1, 1:-1]
    P = P + np.stack([P[..., 0] * 0, P[..., 0] * 0, (fbm(P * [18, 6, 1], 3) - .5) * .03 * ss(J[0][1] + .1, J[0][1] - .3, P[..., 1])], -1); ap = gridmesh(P, mat='apron'); ap.w = near_w(ap.v, sh, 12); fn = ap.normals()[:, 2].mean()
    if fn < 0: ap.f = ap.f[:, ::-1]; ap.ft = ap.ft[:, ::-1]; ap._n = None
    Pm, Nm = bake(ap, 1024); q = np.nan_to_num(Pm); col = np.array([.52, .48, .40]) * (.6 + .6 * fbm(q * 10, 5))[..., None]; b = np.zeros((1024, 1024))
    for c0, rr, dr in ((s3 + [.05, -.08, .2], .19, .7), (s3 + [-.10, -.30, .2], .20, .6), (J[0] + [.1, -.2, .2], .18, .4), (J[0] + [-.12, -.38, .2], .13, .2)): b = np.maximum(b, stain(Pm, c0, rr, rr * 31, .4, dr))
    b = np.maximum(b, drops(Pm, 5, .8, 1.6)); rr = np.full(b.shape, .42); col = lerp(col, np.array([.30, .17, .09]), ss(.45, .7, fbm(q * 6 + 4, 4)) * .6); col, rr = bleed(col, rr, b, .1, .95); g.material('apron', tex=to8(col), nrm=height_nrm(fbm(q * 14, 4) * 2 + b * .4, 3.), orm=orm(rr), rough=1, metal=1, double=True); straps = []
    # телевизор
    tv = tvhead(g, hd + np.array([0, .075, .02])); finish('director', B, g, {'body': [body, sh, shoes, ap], 'tv': tv[:-1], 'screen': tv[-1:]}, out, anims, gore=False); return B


def tvhead(g, c):
    """старый телевизор: деревянный корпус, выпуклый экран, ручки, антенна"""
    ms = []; W, Hh, Dp = .245, .205, .20
    def sup(z, sx, sy, n=48, e=.28): t = np.linspace(0, 2 * np.pi, n, endpoint=False); sg = lambda v: np.sign(v) * np.abs(v) ** e; return np.stack([sg(np.sin(t)) * sx, sg(np.cos(t)) * sy, np.full(n, z)], -1)
    prof = [(-Dp * .95, .10, .085), (-Dp * .93, .13, .105), (-Dp * .55, .155, .125), (-Dp * .50, W * .98, Hh * .98), (-Dp * .48, W, Hh), (Dp * .78, W, Hh), (Dp * .82, W * .985, Hh * .985), (Dp * .82, W * .94, Hh * .93), (Dp * .74, W * .925, Hh * .91), (Dp * .74, .001, .001)]
    box = gridmesh(np.array([sup(z, a, b) for z, a, b in prof]) + c, mat='tvbox', close=True, flip=False); ms.append(box)
    # рамка экрана
    cx = -.035; fr = [(Dp * .74, .172, .152), (Dp * .85, .172, .152), (Dp * .86, .165, .145), (Dp * .79, .150, .130)]; f = gridmesh(np.array([sup(z, a, b, 48, .35) + [cx, 0, 0] for z, a, b in fr]) + c, mat='tvframe', close=True, flip=False); ms.append(f)
    for k, y in enumerate((.09, .02, -.05)):
        r = .024 if k < 2 else .017; t = np.linspace(0, 2 * np.pi, 20, endpoint=False); kn = np.array([np.stack([np.cos(t) * q, np.sin(t) * q, np.full(20, z)], -1) for z, q in ((Dp * .73, r), (Dp * .90, r * .9), (Dp * .91, r * .7), (Dp * .91, .001))]) + c + [.185, y, 0]; ms.append(gridmesh(kn, mat='tvframe', close=True, flip=True))
    for s in (-1, 1):
        t = np.linspace(0, 2 * np.pi, 6, endpoint=False); a = np.array([[[.02 * s + s * q * .22 + np.cos(u) * .0035, Hh + q * .30, np.sin(u) * .0035] for u in t] for q in (0, 1)]) + c; ms.append(gridmesh(a, mat='tvframe', close=True, flip=False))
    # провода и мясо у шеи
    t = np.linspace(0, 2 * np.pi, 24, endpoint=False); nk = np.array([np.stack([np.sin(t) * r * (1 + .08 * np.sin(t * 5 + i)), np.full(24, y), np.cos(t) * r * (1 + .08 * np.sin(t * 7 + i * 2)) - .02], -1) for i, (y, r) in enumerate(((-Hh * 1.0, .115), (-Hh * 1.05, .10), (-Hh * 1.18, .078), (-Hh * 1.45, .074), (-Hh * 1.7, .085)))]) + c; m = gridmesh(nk, (.52, .02), (.98, .48), None, 'gore', True, False); ms.append(m)
    rng = np.random.default_rng(4)
    for i in range(9):
        a = rng.uniform(0, 2 * np.pi); p0 = np.array([np.sin(a) * .11, -Hh * .97, np.cos(a) * .10 - .02]); p3 = np.array([np.sin(a + .5) * .095, -Hh * 1.85, np.cos(a + .5) * .095 - .02]); p1 = p0 + [np.sin(a) * .05, -.05, np.cos(a) * .05]; p2 = p3 + [np.sin(a) * .06, .05, np.cos(a) * .06]; u = np.linspace(0, 1, 12)[:, None]; L = (1 - u) ** 3 * p0 + 3 * u * (1 - u) ** 2 * p1 + 3 * u * u * (1 - u) * p2 + u ** 3 * p3; tt = np.linspace(0, 2 * np.pi, 6, endpoint=False); ms.append(gridmesh(np.array([[l + np.array([np.cos(v), 0, np.sin(v)]) * .005 for v in tt] for l in L]) + c, mat=('wire1', 'wire2')[i % 2], close=True, flip=False))
    v, u = np.meshgrid(np.linspace(1, -1, 16), np.linspace(-1, 1, 20), indexing='ij'); sc = np.stack([cx + u * .150, v * .130, Dp * .80 + .030 * (1 - .5 * u * u - .5 * v * v)], -1) + c; scr = gridmesh(sc, (0, 1), (1, 0), mat='screen'); ms.append(scr)
    for m in ms: m.w = rigid(len(m.v), 'head')
    for m in ms:
        n0 = m.normals(); out = ((m.v - m.v.mean(0)) * n0).sum()
        if out < 0: m.f = m.f[:, ::-1]; m.ft = m.ft[:, ::-1]
    n = 1024; P, N = bake(box, n); q = np.nan_to_num(P); gr = fbm(q * [14, 160, 14], 4) * .6 + fbm(q * [5, 60, 5], 3) * .4; col = lerp(np.array([.10, .045, .018]), np.array([.30, .15, .065]), gr) * (.7 + .5 * fbm(q * 9, 3))[..., None]; b = np.maximum(drops(P, 3, .7, 1.4), stain(P, c + [.12, Hh, .1], .12, 5, .5, .25)); r = .38 + .3 * fbm(q * 30, 3); front = (np.mgrid[0:n, 0:n][0] / n < .24); col = np.where(front[..., None], np.array([.045, .042, .038]) * (.7 + .6 * fbm(q * 40, 3))[..., None], col); col, r = bleed(col, r, b, .3); g.material('tvbox', tex=to8(col), nrm=height_nrm(gr, 1.5), orm=orm(r), rough=1, metal=1); g.material('tvframe', (.03, .03, .032, 1), rough=.35, metal=.2); g.material('wire1', (.02, .02, .02, 1), rough=.4); g.material('wire2', (.25, .02, .015, 1), rough=.4)
    # экран: улыбка-таблица из помех
    im = Image.new('L', (512, 448), 0); d = ImageDraw.Draw(im); 
    for x in (150, 362): d.ellipse((x - 42, 120, x + 42, 216), fill=255); d.ellipse((x - 14, 150, x + 14, 190), fill=0)
    d.arc((90, 60, 422, 380), 20, 160, 255, 26)
    for k in range(7): a = np.radians(30 + k * 20); d.line((256 + 150 * np.cos(a), 220 + 146 * np.sin(a), 256 + 178 * np.cos(a), 220 + 172 * np.sin(a)), 255, 9)
    a = np.asarray(im.filter(ImageFilter.GaussianBlur(3))) / 255.; y, x = np.mgrid[0:448, 0:512]; sl = .65 + .35 * np.sin(y * np.pi / 2); ns = np.random.default_rng(1).random((448, 512)); vig = 1 - .7 * np.hypot((x / 511 - .5) * 1.5, (y / 447 - .5) * 1.5) ** 3; e = np.clip((.10 + ns * .16 + a * .95) * sl * vig, 0, 1)[..., None] * np.array([.75, .95, 1.]); g.material('screen', (0.02, .02, .02, 1), rough=.08, emis=(1, 1, 1), etex=to8(np.asarray(Image.fromarray(to8(e)).resize((512, 512))) / 255.)); return ms


if __name__ == '__main__':
    out = sys.argv[1]; os.makedirs(out, exist_ok=True); names = sys.argv[2:] or ['hero', 'orderly', 'hunter', 'runner', 'director']
    try: import anims; A = anims.make
    except ImportError: A = lambda n: (lambda B: [])
    for n in names: globals()[n](out, A(n))
