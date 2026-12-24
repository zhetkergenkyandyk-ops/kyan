"""Персонажи из Microsoft Rocketbox (MIT) на скелете и движениях игры.
python3 people.py <папка models> [имя …]   (RB_NPZ — папка с npz от rb_export.py, RB_DIR — Assets/Avatars)"""
import sys, os, glob
import numpy as np
from chars import *
RB = os.environ.get('RB_DIR', '/home/user/microsoft/microsoft-rocketbox/Assets/Avatars'); NPZ = os.environ.get('RB_NPZ', '/tmp/claude-0/s/801366856958/scratchpad/npz')


def bmap():
    M = {'Bip01': 'pelvis', 'Bip01 Pelvis': 'pelvis', 'Bip01 Spine': 'spine1', 'Bip01 Spine1': 'spine2', 'Bip01 Spine2': 'spine3', 'Bip01 Neck': 'neck', 'Bip01 Head': 'head'}
    for s, U in (('l', 'L'), ('r', 'R')):
        for a, b in (('Clavicle', 'clav'), ('UpperArm', 'upperarm'), ('Forearm', 'forearm'), ('Hand', 'hand'), ('Thigh', 'thigh'), ('Calf', 'calf'), ('Foot', 'foot'), ('Toe0', 'toe')): M[f'Bip01 {U} {a}'] = f'{b}_{s}'
        for k in range(5): M[f'Bip01 {U} Finger{k}'] = f'f{k + 1}a_{s}'; M[f'Bip01 {U} Finger{k}1'] = M[f'Bip01 {U} Finger{k}2'] = f'f{k + 1}b_{s}'
    return M
JAW = {'MJaw': 1., 'MBottomLip': 1., 'MTongue': 1., 'LMouthBottom': 1., 'RMouthBottom': 1., 'LMouthCorner': .5, 'RMouthCorner': .5, 'LMasseter': .45, 'RMasseter': .45}


class Person:
    def __init__(s, av, scale=1., wide=1.):
        d = np.load(f'{NPZ}/{av}.npz', allow_pickle=False); s.dir = glob.glob(f'{RB}/*/{av}')[0]; s.av = av; names = [str(x) for x in d['bones']]; ix = {n: i for i, n in enumerate(names)}; M = bmap(); W0 = d['w']; W = np.zeros((len(W0), len(BONES)))
        for i, n in enumerate(names):
            j = JAW.get(n.replace('Bip01 ', ''), 0.); b = M.get(n, 'head'); W[:, BI[b]] += W0[:, i] * (1 - j); W[:, BI['jaw']] += W0[:, i] * j
        W /= np.maximum(W.sum(1, keepdims=True), 1e-9); inv = {}
        for n, b in M.items():
            if n in ix and b not in inv: inv[b] = ix[n]
        inv['jaw'] = ix['Bip01 MJaw']; J = np.array([d['J'][inv[b]] for b in BONES]); J[0] = (J[BI['thigh_l']] + J[BI['thigh_r']]) / 2; k = np.array([wide, 1, wide]) * scale
        V = d['v'] - [0, d['v'][:, 1].min(), 0]; s.J = (J - [0, d['v'][:, 1].min(), 0]) * k; V = V * k; s.V = V; s.H = V[:, 1].max(); s.W = W; s.ms = {}
        whole = Mesh(V, [], d['uv'], [], W, 'x'); whole.f = d['f']; whole.ft = d['ft']; whole.freeze()
        for i, m in enumerate(d['mats']):
            if (d['mi'] != i).any() or True:
                q = whole.copy(); q.keep(d['mi'] == i)
                if len(q.f): kind = str(m).split('_', 1)[1]; q.mat = {'body': 'cloth_body', 'head': 'skin_head'}.get(kind, 'cloth_' + kind if kind in ('protection',) else kind); q.kind = kind; s.ms[kind] = q
    def tex(s, kind, what, size=2048):
        f = glob.glob(f'{s.dir}/Textures/*_{kind}_{what}.tga')
        if not f: return None
        im = Image.open(f[0]); im = im.convert('RGBA' if im.mode == 'RGBA' and what == 'color' and kind == 'opacity' else 'RGB'); w, h = im.size; im = im.resize((min(size, w), min(size, h)), Image.LANCZOS) if w > size else im; return np.asarray(im).astype(np.float32) / 255
    def bone(s, n, o=(0, 0, 0)): return s.J[BI[n]] + np.asarray(o, float)


def warp(q, f, a, s=0.): return q + np.stack([fbm(q * f + s + k * 11, 3) - .5 for k in range(3)], -1) * a
def splash(P, c, r, seed, drip=0., hard=.12):
    """брызнувшее пятно: рваный край, лучи и отдельные капли вокруг"""
    q = np.nan_to_num(P); d = q - c; l = np.linalg.norm(d, axis=-1) / r; u = d / np.maximum(np.linalg.norm(d, axis=-1, keepdims=True), 1e-6); ray = fbm(u * 5.5 + seed, 3) - .5; n = fbm(q * 38 + seed, 4) - .5; fine = fbm(q * 150 + seed, 3) - .5
    m = 1 - ss(1 - hard, 1 + hard, l + ray * 1.5 + n * .7 + fine * .25); sp = ss(.0, .04, fbm(warp(q, 60, .012, seed) * 210 + seed, 2) - (.60 + .13 * l)) * (l < 2.8); m = np.maximum(m, sp)
    if drip:
        a = np.stack([q[..., 0] * 85, q[..., 1] * 3, q[..., 2] * 85], -1) + seed; L = drip * noise(np.floor(a) * [1, 0, 1]) ** 1.5; k = (np.linalg.norm(d[..., [0, 2]], axis=-1) < r * .85) & (d[..., 1] < 0); w = ss(.50, .60, noise(a * [1, .3, 1] + 5)) * ss(0, .03, r * .4 + L + d[..., 1]); m = np.maximum(m, k * w)
    return m
def mist(P, seed, dens=.5, scale=1.):
    """мелкие неровные капли"""
    q = np.nan_to_num(P); z = ss(.42, .62, fbm(q * 6 + seed, 3)); w = warp(q, 90, .006, seed); a = fbm(w * 300 / scale + seed, 2); b = fbm(w * 130 / scale + seed + 9, 2); return np.maximum(ss(.80 - .08 * dens, .84 - .08 * dens, a), ss(.80 - .06 * dens, .83 - .06 * dens, b)) * z
CLEAN = True   # персонажи начинают чистыми: кровь появляется в игре из ран и брызг (E.wound, E.splash)
def gore_on(c, r, n, b, soak=1.):
    if CLEAN: return c, r, n
    """кровь: по краю подсохшая и темнее, в ткань впитывается, на коже блестит"""
    b = np.clip(b, 0, 1); l = lum(c)[..., None]; h, w = b.shape; v = fbm(np.stack([np.mgrid[0:h, 0:w][1] / w * 34, np.mgrid[0:h, 0:w][0] / h * 34, b * 0], -1), 4)
    if soak > .5:
        e = b * (1 - b) * 4; thick = ss(.55, 1., b) * ss(.35, .65, v); red = lerp(np.array([.21, .012, .011]), np.array([.10, .006, .007]), thick); base = red * (.55 + 1.1 * np.clip(l / max(float(l.mean()), .02), .3, 1.6)); c2 = lerp(c, base, ss(.05, .55, b) * .94) * (1 - e * .35)[..., None]; return c2, lerp2(lerp2(r, .72, b), .40, thick * .7), n
    # кожа: тонкий слой просвечивает, густой темнее, по краю подсохшая кайма
    th = b * (.30 + .75 * ss(.30, .70, v)); film = c * np.array([.78, .20, .17]); clot = np.array([.20, .010, .010]) * (.6 + .8 * v)[..., None]; c2 = lerp(lerp(c, film, ss(.02, .35, th)), clot, ss(.40, .95, th) * .85); edge = np.exp(-((b - .35) / .16) ** 2) * .4; return c2 * (1 - edge)[..., None], lerp2(r, .34, th * .85), n
def rough_from(sp, lo, hi, g=1.): l = lum(sp); return np.clip(hi - (hi - lo) * np.clip(l * g, 0, 1), .05, 1)
def detail(P, n, k=.35, f=1500.):
    """мелкое переплетение ткани поверх карты нормалей"""
    q = np.nan_to_num(P); h = .5 + .25 * (np.sin(q[..., 1] * f) * np.sin((q[..., 0] + q[..., 2]) * f)) + .25 * fbm(q * 420, 2); return mixn(n, gore_tex.nrm(h, k))
def u8(n): return to8(n)


def dress(A, g, kind, paint=None, lo=.35, hi=.95, gain=1.6, size=2048, det=0., name=None, **k):
    """материал части: цвет, рельеф и шероховатость из набора + грязь и кровь"""
    m = A.ms[kind]; c = A.tex(kind, 'color', size); al = c[..., 3:] if c.shape[2] == 4 else None; c = c[..., :3]; h, w = c.shape[:2]; n = A.tex(kind, 'normal', size); n = u8(n) if n is not None and n.shape[:2] == (h, w) else np.full((h, w, 3), [128, 128, 255], np.uint8); sp = A.tex(kind, 'specular', size); r = rough_from(sp, lo, hi, gain) if sp is not None and sp.shape[:2] == (h, w) else np.full((h, w), .7)
    S0 = max(h, w); P, N = bake(m, S0)
    if (h, w) != (S0, S0): iy = (np.arange(h) * S0 // h); ix = (np.arange(w) * S0 // w); P, N = P[iy][:, ix], N[iy][:, ix]
    if det: n = detail(P, n, det)
    if paint: c, r, n = paint(c, r, n, P, N)
    o = orm(np.clip(r, .05, 1)); t = to8(c) if al is None else to8(np.concatenate([c, al], -1)); g.material(name or m.mat, tex=t, nrm=n, orm=o, rough=1, metal=1, mask=al is not None, double=al is not None, **k)
def face_paint(A, blood, tone=(1, 1, 1), bruise=0., seed=1, eyes=0., mask=None):
    """лицо и кисти на карте головы: оттенок кожи, синяки, кровь"""
    hd = A.bone('head')
    def f(c, r, n, P, N):
        q = np.nan_to_num(P); f1 = q - hd; c = c * np.array(tone); s = c.max(-1) - c.min(-1)
        if bruise: k = ss(.5, .72, fbm(q * 26 + seed, 4)) * bruise; c = lerp(c, c * [.62, .45, .52], k)
        c = c * (1 - .35 * ss(.5, .75, fbm(q * 40 + 3 + seed, 4)))[..., None]
        if mask: c, r = mask(c, r, q, f1, N)
        b = np.zeros(c.shape[:2]); calm = A.av != 'Male_Adult_18'
        if not calm:
            for o, rr, sd, dr in blood: b = np.maximum(b, splash(P, hd + np.array(o), rr, sd, dr))
        b = np.maximum(b, mist(P, seed, .15 if calm else .5, .7) * (.6 if calm else .95)); return gore_on(c, r, n, b, 0.)
    return f
def cloth_paint(A, blood, tint=None, dirt=.5, seed=1, hands=.6, mul=(1, 1, 1), mistk=.6):
    """одежда: перекраска, грязь по низу, кровь; кисти рук в крови"""
    HB = [BI[f'hand_{s}'] for s in 'lr'] + [BI[f'f{k}{x}_{s}'] for k in '12345' for x in 'ab' for s in 'lr']; m = A.ms['body']
    def f(c, r, n, P, N):
        q = np.nan_to_num(P); y = q[..., 1]; E = m.copy(); hw = m.w[:, HB].sum(1); E.v = np.stack([hw] * 3, 1); S0 = P.shape[0]; H = np.nan_to_num(bake(E, S0)[0][..., 0]); c = c * np.array(mul)
        if tint: c = tint(c, q, N, H)
        g1 = ss(.42, .70, fbm(warp(q, 8, .06, seed) * [7, 5, 7] + seed * 3, 5)) * dirt; c = lerp(c, c * [.50, .41, .31], g1); low = (1 - ss(.05, .45, y + (fbm(q * 12, 3) - .5) * .3)) * dirt; c = lerp(c, np.array([.055, .043, .032]), low * .75); r = lerp2(r, .95, np.maximum(low, g1 * .5)); b = np.zeros(c.shape[:2])
        calm = A.av != 'Male_Adult_18'; hk = hands * (.35 if calm else 1)
        for c0, rr, sd, dr in (blood[:2] if calm else blood): b = np.maximum(b, splash(P, np.array(c0), rr * (.5 if calm else 1), sd, dr * (.5 if calm else 1)) * (.62 if calm else 1))
        b = np.maximum(b, mist(P, seed + 4, mistk * (.3 if calm else 1), 1.2) * .95 * (H < .5)); sk = ss(.4, .7, H); b2 = sk * ss(.66 - hk * .32, .92 - hk * .32, fbm(q * 24 + seed, 4)) * .9; c1, r1, n1 = gore_on(c, r, n, b * (1 - sk)); c2, r2, _ = gore_on(c, r, n, np.maximum(b * sk, b2), 0.); return lerp(c1, c2, sk), lerp2(r1, r2, sk), n1
    return f


# ================= МАРК =================
def bag_(A, g):
    """оливковая сумка через плечо: ремень по телу, корпус на левом бедре"""
    J = A.J; body = A.ms['body']; hipL = J[BI['thigh_l']] + np.array([.150, .02, -.03]); bag = rbox([0, 0, 0], (.050, .120, .160), .30, 22, mat='bag'); flap = rbox([.022, .030, 0], (.042, .096, .167), .26, 22, mat='bag'); poc = rbox([.050, -.045, 0], (.018, .055, .105), .3, 16, mat='bag')
    R = rotz(-7) @ roty(-8); ms = []
    for i, m in enumerate((bag, flap, poc)):
        sag = 1 + .10 * np.sin(m.v[:, 2] * 18 + i); m.v = m.v * np.stack([sag, np.ones(len(sag)), np.ones(len(sag))], 1); m.v = m.v + ((fbm(m.v * 20 + i * 5, 4) - .5) * .022)[:, None] * m.normals(); m.v = m.v @ R.T + hipL; m.w = rigid(len(m.v), 'pelvis') * .75 + rigid(len(m.v), 'thigh_l') * .25; ms.append(m)
    a = J[BI['clav_r']] * .30 + J[BI['upperarm_r']] * .70 + np.array([.03, .05, 0]); b0 = hipL + [-.02, .10, 0]; ax = nz(a - b0); zf = np.array([0, 0, 1.]); pn = nz(np.cross(ax, zf)); c0 = (a + b0) / 2; TH = np.linspace(0, 2 * np.pi, 96, endpoint=False); v = body.v[used(body)]; w = body.w[used(body)]
    dd = v - c0; near = (np.abs(dd @ pn) < .03) & (w[:, [BI[f'{b}_{s}'] for b in ('forearm', 'hand', 'calf') for s in 'lr']].sum(1) < .1) & ((dd @ ax) > -np.linalg.norm(a - b0) * .5 - .04); dd = dd[near]; u = np.stack([dd @ ax, dd @ zf], 1); hr = np.array([max((u @ [np.cos(t), np.sin(t)]).max(), .05) for t in TH]); pts = []
    for t in TH: cs = np.cos(t - TH); pts.append(min((hr / np.where(cs > .05, cs, np.nan))[cs > .05]) + .004)
    pts = np.array(pts); pts = (np.roll(pts, 1) + pts * 2 + np.roll(pts, -1)) / 4; line = np.array([c0 + ax * np.cos(t) * p + zf * np.sin(t) * p for t, p in zip(TH, pts)]); on = np.array([ax * np.cos(t) + zf * np.sin(t) for t in TH]); wd = .023
    ribs = np.stack([line - pn * wd - on * .003, line - pn * wd + on * .0025, line + pn * wd + on * .0025, line + pn * wd - on * .003, line - pn * wd - on * .003]); st = gridmesh(ribs, (0, 0), (8, 1), None, 'strap', True); st.w = near_w(st.v, body); ms.append(st)
    n = 1024; P, N = bake(flap, n); q = np.nan_to_num(P); yy, xx = np.mgrid[0:n, 0:n] / n; wv = .5 + .5 * np.sin(xx * 2 * np.pi * 170 + yy * 2 * np.pi * 90); col = np.array([.120, .125, .070]) * (.60 + .75 * fbm(q * 26, 5))[..., None] * (.75 + .5 * wv)[..., None]; e = ss(.55, .75, fbm(q * 9 + 4, 4)); col = lerp(col, np.array([.20, .19, .13]), e * .5); sti = np.exp(-((np.abs(yy - .5) - .30) / .002) ** 2) * (np.sin(xx * 900) > -.2); col = lerp(col, np.array([.30, .28, .17]), sti * .6)
    b = np.maximum(splash(P, hipL + [.05, .07, -.08], .055, 4, .1), mist(P, 9, .8)); r = np.full((n, n), .92); nn = height_nrm(wv * .35 + fbm(q * 26, 5) * 2.5 - sti, 2.); col, r, _ = gore_on(col, r, nn, b); g.material('bag', tex=to8(col), nrm=nn, orm=orm(r), rough=1, metal=1); g.material('strap', (.040, .042, .024, 1), rough=.95, double=True); return ms


def hero(out, anims):
    A = Person('Male_Adult_18'); g = GLB(); s = A.bone('spine3'); pr = back_print()
    def tint(c, q, N, H):
        x, y = q[..., 0], q[..., 1]; bk = (N[..., 2] < -.2) & (np.abs(x) < .150); u = (-x + .150) / .30; v = (s[1] + .115 - y) / (.30 * 1.35); ok = bk & (u > 0) & (u < 1) & (v > 0) & (v < 1); ph, pw = pr.shape; ink = np.where(ok, pr[np.clip((v * ph).astype(int), 0, ph - 1), np.clip((u * pw).astype(int), 0, pw - 1)], 0); c = lerp(c, np.array([.030, .030, .034]) * (.6 + .8 * lum(c) / .3)[..., None], ink * .88)
        lea = np.array([.024, .023, .024]) * (.6 + .9 * fbm(q * 120, 3))[..., None]; return lerp(c, lea, ss(.45, .6, H))   # чёрные перчатки
    bl = [(s + [.15, .06, -.13], .085, 1, .22), (s + [-.17, .05, -.11], .070, 2, .14), (s + [.02, .10, -.15], .045, 5, .18), (A.bone('forearm_r', [0, -.02, -.02]), .055, 3, 0), (A.bone('hand_r', [0, .06, 0]), .06, 6, 0), (A.bone('forearm_l', [0, -.06, 0]), .045, 8, 0), (s + [-.06, -.10, .12], .075, 9, .2), (s + [.09, .02, .12], .05, 12, .14), (A.bone('calf_r', [0, .18, .08]), .06, 14, .1)]
    dress(A, g, 'body', cloth_paint(A, bl, tint, .35, 2, .25), det=.30); dress(A, g, 'head', face_paint(A, [((.045, .085, .11), .022, 3, .07), ((-.02, .13, -.10), .05, 7, .1), ((.03, .0, .11), .014, 5, .04)], (1, 1, 1), .15, 2), lo=.30, hi=.80)
    finish('hero', A, g, {'body': list(A.ms.values()) + bag_(A, g)}, out, anims, gore=False); return A


# ================= ОХОТНИКИ =================
def orderly(out, anims):   # хирург в резиновом фартуке
    A = Person('Medical_Male_05', 1.045, 1.05); g = GLB(); s = A.bone('spine3'); pv = A.J[0]
    def rubber(c, q, N, H):
        l = lum(c); blue = ss(.10, .30, c[..., 2] - c[..., 0]); gr = ss(.04, .16, c[..., 1] - np.maximum(c[..., 0], c[..., 2])); c = lerp(c, np.array([.40, .37, .28]) * (l / max(float(l[blue > .5].mean()) if (blue > .5).any() else .3, .05))[..., None], blue); return lerp(c, np.array([.16, .20, .17]) * (l / max(float(l[gr > .5].mean()) if (gr > .5).any() else .3, .05))[..., None], gr)
    bl = [(s + [.04, -.02, .16], .16, 3, .5), (s + [-.09, -.22, .16], .13, 6, .45), (pv + [.10, -.05, .15], .15, 9, .4), (pv + [-.10, -.25, .15], .10, 11, .3), (A.bone('forearm_r'), .09, 2, 0), (A.bone('forearm_l'), .08, 5, 0), (A.bone('hand_r'), .12, 7, 0), (A.bone('hand_l'), .12, 8, 0), (s + [.12, .1, -.12], .07, 13, .2)]
    dress(A, g, 'body', cloth_paint(A, bl, rubber, .8, 5, .95, mistk=.9), det=.15, lo=.25); hd = A.bone('head')
    def cap_(c, r, q, f, N): c = rubber(c, q, N, 0); return c, r
    dress(A, g, 'head', face_paint(A, [((.05, .10, .10), .03, 4, .08), ((-.03, .17, .06), .05, 6, .10)], (.92, .90, .84), .5, 5, mask=cap_), lo=.35, hi=.85)
    dress(A, g, 'protection', cloth_paint(A, bl + [(hd + [.0, .02, .12], .055, 12, .10), (hd + [-.04, .15, .05], .05, 15, .1)], rubber, .7, 6, .5, mistk=.9), lo=.35)
    finish('orderly', A, g, list(A.ms.values()), out, anims); return A
def orderly2(out, anims):  # санитар в робе и маске
    A = Person('Medical_Male_04', 1.03, 1.04); g = GLB(); s = A.bone('spine3'); pv = A.J[0]; hd = A.bone('head')
    def robe(c, q, N, H): l = lum(c); gr = ss(.04, .16, c[..., 1] - np.maximum(c[..., 0], c[..., 2])); return lerp(c, np.array([.34, .40, .37]) * (l / max(float(l[gr > .5].mean()) if (gr > .5).any() else .3, .05))[..., None], gr)
    bl = [(s + [-.05, .0, .13], .14, 21, .4), (s + [.08, -.24, .13], .10, 22, .3), (pv + [-.09, -.10, .12], .12, 23, .3), (A.bone('hand_r'), .12, 24, 0), (A.bone('forearm_l'), .07, 25, 0), (s + [-.1, .0, -.12], .09, 26, .2)]
    dress(A, g, 'body', cloth_paint(A, bl, robe, .85, 15, .9, mistk=.9), det=.25); dress(A, g, 'head', face_paint(A, [((-.04, .09, .10), .04, 27, .1)], (.86, .84, .80), .6, 15, mask=lambda c, r, q, f, N: (robe(c, q, N, 0), r)), lo=.35, hi=.85); dress(A, g, 'protection', cloth_paint(A, [(hd + [.02, .01, .12], .05, 28, .1)], robe, .8, 16, .5), lo=.4)
    finish('orderly2', A, g, list(A.ms.values()), out, anims); return A
def hunter(out, anims):    # бородач в куртке
    A = Person('Gardener_Male_01', 1.01, 1.03); g = GLB(); s = A.bone('spine3'); pv = A.J[0]
    def t(c, q, N, H): y = ss(.12, .3, c[..., 0] - c[..., 2]) * (q[..., 1] < .42); return lerp(c * [.80, .80, .78], np.array([.045, .042, .038]) * (.6 + lum(c))[..., None], y)
    bl = [(s + [.06, .0, .13], .12, 31, .4), (s + [-.10, -.2, .13], .10, 32, .3), (A.bone('hand_l', [0, .05, 0]), .09, 33, 0), (A.bone('hand_r', [0, .05, 0]), .11, 34, 0), (pv + [.1, -.2, .1], .09, 35, .2), (s + [0, .05, -.13], .08, 36, .2)]
    dress(A, g, 'body', cloth_paint(A, bl, t, .75, 25, .9, mistk=.8), det=.25); dress(A, g, 'head', face_paint(A, [((0, .005, .11), .045, 37, .10), ((.05, .12, .06), .035, 38, .12), ((-.05, .06, .09), .025, 39, .06)], (.90, .84, .80), .55, 25), lo=.32, hi=.85)
    if 'opacity' in A.ms: dress(A, g, 'opacity')
    finish('hunter', A, g, list(A.ms.values()), out, anims); return A
def hunter2(out, anims):   # боец в балаклаве
    A = Person('Police_Male_02', 1.02, 1.02); g = GLB(); s = A.bone('spine3')
    def t(c, q, N, H): y = ss(.10, .22, c[..., 0] - c[..., 2]) * (H < .4) * (q[..., 1] < A.bone('neck')[1] + .02); l = lum(c); w = ss(.35, .6, l) * (H < .4); return lerp(c, np.full(3, .035), np.maximum(y, w))
    bl = [(s + [-.05, .02, .16], .11, 41, .3), (A.bone('hand_r'), .12, 42, 0), (A.bone('hand_l'), .10, 43, 0), (A.J[0] + [.1, -.1, .12], .10, 44, .2)]
    dress(A, g, 'body', cloth_paint(A, bl, t, .55, 35, .9, mistk=.9), lo=.30); dress(A, g, 'head', face_paint(A, [((.0, .02, .12), .05, 45, .08)], (.90, .86, .82), .4, 35), lo=.30, hi=.85)
    for k in A.ms:
        if k not in ('body', 'head'): dress(A, g, k, (lambda c, r, n, P, N: gore_on(lerp(c, np.full(3, .035), ss(.10, .22, c[..., 0] - c[..., 2])), r, n, mist(P, 46, .2) * .6)) if k != 'opacity' else None, lo=.25, hi=.8)
    finish('hunter2', A, g, list(A.ms.values()), out, anims); return A
def runner(out, anims):    # лысый в жилете
    A = Person('Business_Male_04', .985, .95); g = GLB(); s = A.bone('spine3'); pv = A.J[0]
    def ash(c, r, q, f, N):   # глазницы и рот вымазаны сажей
        w = fbm(q * 60, 4) - .5; bk = np.zeros(w.shape)
        for sg in (-1, 1): bk = np.maximum(bk, 1 - ss(.65, 1.35, np.hypot((f[..., 0] - sg * .033) / .034, (f[..., 1] - .104) / .025) + w * 1.1))
        bk = np.maximum(bk, (1 - ss(.5, 1.3, np.hypot(f[..., 0] / .050, (f[..., 1] - .022) / .012) + w * 1.2))); fr = ss(.03, .06, f[..., 2]); return lerp(c, c * [.12, .10, .10], bk * fr * .92), lerp2(r, .7, bk * fr)
    bl = [(s + [0, .06, .12], .15, 51, .5), (s + [.08, -.2, .12], .11, 52, .4), (A.bone('forearm_r'), .09, 53, 0), (A.bone('forearm_l'), .10, 54, 0), (pv + [-.1, -.2, .1], .09, 55, .2)]
    dress(A, g, 'body', cloth_paint(A, bl, None, .85, 45, .97, mistk=1.), det=.25); dress(A, g, 'head', face_paint(A, [((0, .01, .11), .055, 56, .14), ((-.03, .20, .03), .05, 57, .16)], (.98, .93, .90), .5, 45, mask=ash), lo=.28, hi=.8)
    finish('runner', A, g, list(A.ms.values()), out, anims); return A
def runner2(out, anims):   # рабочий в каске
    A = Person('Construction_Male_04', .99, .97); g = GLB(); s = A.bone('spine3'); pv = A.J[0]
    def t(c, q, N, H): l = lum(c); b = ss(.08, .25, c[..., 2] - c[..., 0]); return lerp(c * [.80, .76, .68], np.array([.13, .15, .17]) * (l / max(float(l[b > .5].mean()), .05))[..., None], b)
    bl = [(s + [.03, .05, .12], .13, 61, .4), (pv + [.05, .1, .12], .12, 62, .3), (A.bone('forearm_r'), .08, 63, 0), (A.bone('hand_l'), .1, 64, 0)]
    dress(A, g, 'body', cloth_paint(A, bl, t, .95, 55, .9, mistk=.9), det=.25); dress(A, g, 'head', face_paint(A, [((.02, .03, .11), .05, 65, .1), ((-.04, .10, .09), .03, 66, .1)], (.86, .80, .76), .7, 55), lo=.32, hi=.85)
    for k in A.ms:
        if k not in ('body', 'head'): dress(A, g, k, lambda c, r, n, P, N: gore_on(lerp(c, np.array([.30, .22, .07]) * (.4 + lum(c))[..., None], .75) * (.5 + .6 * fbm(np.nan_to_num(P) * 14, 4))[..., None], r, n, mist(P, 67, .2) * .6), lo=.25)
    finish('runner2', A, g, list(A.ms.values()), out, anims); return A


# ================= РЕЖИССЁР =================
def director(out, anims):   # костюм и телевизор вместо головы
    from ph_glb import load
    A = Person('Business_Male_03', 1.10, 1.08); g = GLB(); s = A.bone('spine3'); hd = A.bone('head'); pv = A.J[0]
    bl = [(s + [.06, -.05, .15], .10, 71, .4), (pv + [-.08, .0, .13], .07, 72, .3), (A.bone('hand_r') + [0, -.06, 0], .055, 73, 0), (A.bone('hand_l') + [0, -.07, 0], .04, 74, 0), (s + [.0, .14, .10], .07, 76, .3), (s + [0, .10, -.12], .07, 77, .3)]
    dress(A, g, 'body', cloth_paint(A, bl, None, .45, 65, .97, mistk=.7), det=.2, lo=.25); dress(A, g, 'head', face_paint(A, [((0, -.02, .05), .12, 78, .1), ((0, -.02, -.05), .12, 79, .1)], (.8, .76, .72), .5, 65))
    h = A.ms['head']; cut = A.bone('head')[1] + .012; ok = h.v[:, 1] < cut; h.keep(ok[h.f].all(1)); ms = [A.ms['body'], h]
    c = hd + np.array([0, .115, .03]); k = 1.0; tv = []; L, j, d = load('Television_01'); im = lambda t: np.asarray(Image.open(os.path.join(d, 'textures', os.path.basename(j['images'][j['textures'][t['index']]['source']]['uri']))).convert('RGB')).astype(np.float32) / 255; m = j['materials'][0]; p = m['pbrMetallicRoughness']; col, nn, rr = im(p['baseColorTexture']), im(m['normalTexture']), im(p['metallicRoughnessTexture'])
    for _, _, v, n, uv, f in L:
        q = Mesh((v - [0, .23, 0]) * k + c, [], np.stack([uv[:, 0], 1 - uv[:, 1]], 1), [], rigid(len(v), 'head'), 'tvbox'); q.f = q.ft = f; q._n = n; tv.append(q)
    P, N = bake(tv[0], col.shape[0]); b = np.maximum(mist(P, 81, 1., 1.4), splash(P, c + [.16, .22, .10], .10, 82, .25)); b = np.maximum(b, splash(P, c + [-.1, -.22, .1], .16, 83)); c2, r2, _ = gore_on(col, rr[..., 1], None, b, 0.); g.material('tvbox', tex=to8(c2), nrm=to8(nn), orm=to8(np.stack([rr[..., 0], r2, rr[..., 2] * (1 - b)], -1)), rough=1, metal=1)
    old = tvhead(g, c); by = {m.mat: m for m in old}; scr = by['screen']; sc = scr.v; lo, hi = sc.min(0), sc.max(0); tgt = c + np.array([-.060, -.002, .212]); scr.v = (sc - (lo + hi) / 2) * [.375 / (hi[0] - lo[0]), .285 / (hi[1] - lo[1]), .5] + tgt; scr._n = None
    # мясо и провода у шеи
    t = np.linspace(0, 2 * np.pi, 32, endpoint=False); nk = A.bone('neck'); top = c[1] - .225; rows = [np.stack([np.sin(t) * r * (1 + .10 * np.sin(t * 5 + i)), np.full(32, y), np.cos(t) * r * (1 + .10 * np.sin(t * 7 + i * 2)) + z], -1) for i, (y, r, z) in enumerate(((top, .125, c[2]), (top - .012, .108, c[2] - .01), (cut + .012, .084, hd[2] + .01), (cut - .012, .080, hd[2] + .005), (cut - .05, .072, hd[2])))]
    m = gridmesh(np.array(rows), (.52, .02), (.98, .48), None, 'gore', True, False); m.v[:, 0] += hd[0]; m.w = rigid(len(m.v), 'head'); fl = [m]; rng = np.random.default_rng(4)
    for i in range(12):
        a = rng.uniform(0, 2 * np.pi); p0 = np.array([np.sin(a) * .13, top + .005, c[2] + np.cos(a) * .11]); p3 = np.array([np.sin(a + .5) * .085, nk[1] - .01, hd[2] + np.cos(a + .5) * .085]); p1 = p0 + [np.sin(a) * .05, -.05, np.cos(a) * .05]; p2 = p3 + [np.sin(a) * .06, .05, np.cos(a) * .06]; u = np.linspace(0, 1, 14)[:, None]; Lc = (1 - u) ** 3 * p0 + 3 * u * (1 - u) ** 2 * p1 + 3 * u * u * (1 - u) * p2 + u ** 3 * p3; tt = np.linspace(0, 2 * np.pi, 8, endpoint=False); w = gridmesh(np.array([[l + np.array([np.cos(v), 0, np.sin(v)]) * .0055 for v in tt] for l in Lc]), mat=('wire1', 'wire2')[i % 2], close=True); w.w = rigid(len(w.v), 'head'); fl.append(w)
    for m in fl:
        if ((m.v - m.v.mean(0)) * m.normals()).sum() < 0: m.f = m.f[:, ::-1]; m.ft = m.ft[:, ::-1]
    A.H = 1.98; finish('director', A, g, {'body': ms, 'tv': tv + fl, 'screen': [scr]}, out, anims, gore=False); return A


VAR = {'orderly2': 'orderly', 'hunter2': 'hunter', 'runner2': 'runner'}
if __name__ == '__main__':
    import anims
    out = sys.argv[1]; os.makedirs(out, exist_ok=True)
    for n in sys.argv[2:] or ['hero', 'orderly', 'orderly2', 'hunter', 'hunter2', 'runner', 'runner2', 'director']: globals()[n](out, anims.make(VAR.get(n, n)))
