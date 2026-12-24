"""Вскрытое тело (органы и рёбра — BodyParts3D, CC BY 4.0) и анатомическое пособие. python3 corpse.py <папка models>"""
import sys, json
import numpy as np
from chars import *
from motion import Rig, pose, BASE, eul
from geo import Geo, FLAT
import gore_tex, tex as TT
SRC_ = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'assets_src')


def anat():
    b = open(SRC_ + '/anat.bin', 'rb').read(); return {m['name']: (np.frombuffer(b, '<f4', m['v'][1], m['v'][0]).reshape(-1, 3).astype(float), np.frombuffer(b, '<u4', m['i'][1], m['i'][0]).reshape(-1, 3).astype(int)) for m in json.load(open(SRC_ + '/anat.json'))}
def solid(v, f, mat, uvs=7.):
    m = Mesh(v, [], np.zeros((1, 2)), [], np.zeros((len(v), len(BONES))), mat); m.f = f; m.ft = f; m.uv = np.stack([v[:, 0] * uvs + v[:, 2] * uvs * .7, v[:, 1] * uvs + v[:, 2] * uvs * .5], 1); return m
def organ_tex(n=512):
    t = TT.T(n); vein = 1 - ss(0, .03, np.abs(t.f(5, 5, 4, 3, .2) - .5)); w = t.f(4, 4, 5, 1, .1); b = ss(.55, .78, t.f(3, 3, 5, 9, .15)) * .8; c = np.ones((n, n, 3)) * (.72 + .45 * w)[..., None]; c = lerp(c, np.array([.75, .30, .32]), vein * .6); c = lerp(c, np.array([.45, .05, .05]), b * .8); return to8(c), gore_tex.nrm(w * 1.5 + vein * .5 + t.f(40, 40, 3, 5) * .3, 3.)
def mats(g):
    c, n = organ_tex()
    for k, col, r in (('lung', (.50, .26, .24), .28), ('heart', (.40, .055, .045), .16), ('liver', (.23, .045, .03), .12), ('gall', (.14, .20, .05), .1), ('stomach', (.62, .36, .29), .18), ('spleen', (.24, .04, .06), .15), ('colon', (.60, .36, .27), .18), ('gut', (.72, .42, .35), .14), ('trachea', (.70, .52, .45), .25), ('bone', (.74, .68, .54), .38), ('muscle', (.46, .085, .065), .30)): g.material(k, color=(*[x ** 1.7 for x in col], 1), tex=c, nrm=n, rough=r)


def arm_(m): return m.w[:, [BI[f'{b}_{s}'] for b in ('upperarm', 'forearm', 'hand') for s in 'lr'] + [BI[f'f{k}{x}_{s}'] for k in '12345' for x in 'ab' for s in 'lr']].sum(1) > .3
def opened(out):
    import people; people.CLEAN = False; from people import Person, dress, splash, mist, gore_on; B = Person('Sports_Male_01'); B.m = B.ms['body']; rig = Rig(B.J); H = B.H / 1.8; g = GLB(); mats(g); gore_mat(g); A = anat(); J = B.J
    P = {**BASE, **dict(rx=-.42, ry=.86, rz=-.02, lx=.40, ly=.88, lz=.04, hx=-14, hy=22, jaw=7, fr=(-.13, 0, 0, 22), fl=(.13, 0, 0, -22), rg=(0, 0, 1), lg=(0, 0, 1))}; G, root = pose(rig, P, H); JP = rig.globals(G, root)
    def skinned(m): off = JP - np.einsum('nij,nj->ni', G, J); R = np.einsum('vb,bij->vij', m.w, G); t = m.w @ off; n = m.N(); m = m.copy(); m.v = np.einsum('vij,vj->vi', R, m.v) + t; m._n = np.einsum('vij,vj->vi', R, n); return m
    # разрез: знаковая функция эллипса на передней стороне
    body = B.m.copy().freeze(); body = skinned(body); v = body.v; n = body._n; top, bot = J[BI['neck']][1] - .075, J[0][1] + .115; cy = (top + bot) / 2; hh = (top - bot) / 2; u = (v[:, 1] - cy) / hh; wob = (fbm(v * [30, 30, 0] + 2, 3) - .5) * .03; hw = np.interp(u, [-1, -.7, -.2, .3, .75, 1], [.004, .075, .112, .110, .07, .004]) + wob; sd = hw - np.abs(v[:, 0]); front = n[:, 2] > .02; tw = v[:, 1]; arm = body.w[:, [BI[f'{b}_{s}'] for b in ('upperarm', 'forearm', 'hand') for s in 'lr']].sum(1) > .3
    sd = np.where(front & ~arm & (np.abs(u) < 1.05), sd, -.03 - np.abs(sd)); hole, rest, ring = body.split(sd); rest.kind = 'body'; ring = ring[ring[:, 2] > 0]; rn = np.array([[0, 0, 1.]] * len(ring)); a = np.arctan2(ring[:, 0], ring[:, 1] - cy); o = np.argsort(a); ring = ring[o]; keep = [0]
    for i in range(1, len(ring)):
        if np.linalg.norm(ring[i] - ring[keep[-1]]) > .006: keep.append(i)
    ring = ring[keep]; K = len(ring); c = np.array([0, cy, 0]); outw = ring - c; outw[:, 2] = 0; outw /= np.linalg.norm(outw, axis=1, keepdims=True); outw[:, 1] *= .35; f1 = fbm(ring * 40, 3) - .5; k = (np.abs(outw[:, 0]) * (.9 + .8 * f1))[:, None]
    rows = [ring + outw * .001, ring + [0, 0, .006] - outw * .002, ring + [0, 0, .014] + outw * .010 * k, ring + [0, 0, .018] + outw * .026 * k, ring + [0, 0, .012] + outw * .045 * k, ring + [0, 0, .004] + outw * .056 * k]
    flap = gridmesh(np.array(rows), mat='gore', close=True); q = [.99, .97, .90, .82, .72, .60]; flap.uv = np.array([[.25 + .245 * r * np.cos(t), 1 - (.25 - .245 * r * np.sin(t))] for r in q for t in np.linspace(0, 2 * np.pi, K + 1)]); inner = [ring + outw * .001 + [0, 0, .004], ring - outw * .004 - [0, 0, .006], ring - outw * .003 - [0, 0, .018], ring + outw * .010 - [0, 0, .035]]; wall = gridmesh(np.array(inner), mat='gore', close=True); q = [.96, .86, .70, .50]; wall.uv = np.array([[.25 + .245 * r * np.cos(t), 1 - (.25 - .245 * r * np.sin(t))] for r in q for t in np.linspace(0, 2 * np.pi, K + 1)])
    # полость: вывернутая внутренняя поверхность торса
    tw_ = rest.w[:, [BI['spine1'], BI['spine2'], BI['spine3'], BI['pelvis']]].sum(1); cav = rest.copy(); cav.keep((tw_[cav.f] > .7).all(1)); cav.v = cav.v - cav._n * .012; cav.f = cav.f[:, ::-1]; cav.ft = cav.f; cav._n = -cav._n; cav.uv = .52 + .46 * ((cav.v[:, [0, 1]] * 3) % 1); cav.uv[:, 1] = 1 - cav.uv[:, 1]; cav.uv = np.clip(np.stack([.75 + (cav.v[:, 0]) * .9, .25 + (cav.v[:, 1] - cy) * .9], 1), .51, .99) * [1, 0] + np.clip(np.stack([cav.v[:, 0] * 0, .25 + (cav.v[:, 1] - cy) * .7], 1), .01, .49) * [0, 1]; cav.mat = 'gore'
    # подгонка скелета BodyParts3D к телу по тазу и шее
    y0, y1 = .885, 1.475; Y0, Y1 = J[0][1], J[BI['neck']][1] + .035; sy = (Y1 - Y0) / (y1 - y0); sx = sy * 1.02; zc = J[BI['spine2']][2] + .045
    fit = lambda p: np.stack([p[:, 0] * sx, Y0 + (p[:, 1] - y0) * sy, (p[:, 2] - .012) * sx * .92 + zc - .02], 1); ms = [rest, flap, wall, cav]
    for k_, (vv, ff) in A.items():
        if k_ == 'muscle': continue
        p = fit(vv)
        if k_ == 'bone':   # только грудная клетка, без грудины и хрящей; края рёбер разведены
            ok = (vv[:, 1] > 1.10) & (vv[:, 1] < 1.44) & (np.abs(vv[:, 0]) < .15); mid = (np.abs(vv[:, 0]) < .062) & (vv[:, 2] > .02); ff = ff[(ok & ~mid)[ff].all(1)]; sp = ss(.0, .09, vv[:, 2]); p[:, 0] += np.sign(p[:, 0]) * .012 * sp; p[:, 2] += .004 * sp
        elif k_ == 'gut': p[:, 2] += .012
        p[:, 2] = np.minimum(p[:, 2], np.interp(p[:, 1], [bot, cy, top], [.135, .15, .12]) + zc * 0 + .02); p = p + (fbm(p * 60, 2)[:, None] - .5) * .002; ms.append(solid(p, ff, k_))
    # петля кишечника через край
    t = np.linspace(0, 1, 90); pr = np.stack([.03 + .30 * t + .035 * np.sin(t * 26), cy - .20 + .05 * np.sin(t * 19) - .03 * t, .165 - 1.6 * np.maximum(t - .45, 0) ** 1.6 * .28 + .018 * np.cos(t * 23)], 1); gg = Geo(); gg.tube('gut', pr, .0125 + .0022 * np.sin(np.arange(90) * 1.7), 10); d = gg.p['gut']; q = Mesh(np.concatenate(d[0]), [], np.zeros((1, 2)), [], np.zeros((len(np.concatenate(d[0])), len(BONES))), 'gut'); q.f = q.ft = np.concatenate(d[3]); q.uv = np.concatenate(d[2]) * 7; q._n = np.concatenate(d[1]); ms.append(q)
    SV = B.ms['body']; pale = lambda c: lerp(c, lum(c)[..., None] * np.array([1.02, 1.0, .93]), .62) * [.90, .92, .92]
    def ps(c, r, n, P, N):
        q = np.nan_to_num(P); c = pale(c); lv = ss(.45, .68, fbm(q * 9, 5)) * ss(.05, -.06, q[..., 2]); c = lerp(c, c * [.72, .45, .54], lv * .8); vn = (1 - ss(0, .016, np.abs(fbm(q * 14, 4) - .5))) * .30; c = lerp(c, c * [.58, .66, .78], vn); d = np.hypot(q[..., 0], (q[..., 1] - cy) * .55); b = np.maximum(ss(.27, .10, d + (fbm(q * 14, 4) - .5) * .20) * (N[..., 2] > -.3), mist(P, 6, 1., 1.3) * ss(.6, .2, d)); return gore_on(c, r, n, b, 0.)
    dress(B, g, 'body', ps, lo=.3, hi=.8); dress(B, g, 'head', lambda c, r, n, P, N: gore_on(pale(c) * (1 - .3 * ss(.45, .7, fbm(np.nan_to_num(P) * 24, 4)))[..., None], r, n, np.maximum(mist(P, 8, .9), splash(P, J[BI['head']] + [.02, .02, .10], .03, 9, .05)), 0.), lo=.3, hi=.8); ms += [skinned(B.ms['head'])]
    if 'opacity' in B.ms: dress(B, g, 'opacity'); ms.append(skinned(B.ms['opacity']))
    # лежит: лицом вверх, голова к −Z; простыня на бёдрах
    L = np.array([[1, 0, 0], [0, 0, 1.], [0, -1, 0]]); back = v[(np.abs(v[:, 0]) < .1) & (v[:, 1] > 1.0) & (v[:, 1] < 1.4), 2].min(); mid = B.H * .52
    for m in ms: nn_ = m.N(); m.v = (m.v - [0, mid, back]) @ L.T; m._n = nn_ @ L.T
    X, Z = np.meshgrid(np.linspace(-.27, .27, 34), np.linspace(-.02, .52, 34)); uu = np.unique(rest.f); uu = uu[~arm_(rest)[uu]]; body_v = rest.v[uu]; Y = np.zeros(X.shape)
    for i in range(X.shape[0]):
        for j in range(X.shape[1]): dd = np.hypot(body_v[:, 0] - X[i, j], body_v[:, 2] - Z[i, j] ); near = body_v[dd < .035, 1]; Y[i, j] = max(near.max() if len(near) else 0, 0)
    for _ in range(4): p_ = np.pad(Y, 1, mode='edge'); Y = np.maximum(Y * .5 + .125 * (p_[2:, 1:-1] + p_[:-2, 1:-1] + p_[1:-1, 2:] + p_[1:-1, :-2]), Y - .01)
    Y += .012 + .010 * (fbm(np.stack([X * 14, Z * 14, X * 0], -1), 3) - .3); q = gridmesh(np.stack([X, Y, Z], -1), mat='sheet'); q.uv = np.stack([X.ravel() * .9 + .3, Z.ravel() * .9 + .62], 1); fn = q.normals()[:, 1].mean(); 
    if fn < 0: q.f = q.f[:, ::-1]; q.ft = q.ft[:, ::-1]
    q._n = q.normals(); ms.append(q); g.material('sheet', tex='uri:../tex/sheet_c.jpg', nrm='uri:../tex/sheet_n.jpg', orm='uri:../tex/sheet_r.jpg', rough=1, metal=1, double=True); g.mesh('corpse', ms); g.save(f'{out}/corpse.glb'); print('corpse', sum(len(m.f) for m in ms))


def ecorche(out):
    """стоячее пособие: мышцы + скелет на штанге"""
    g = GLB(); mats(g); A = anat(); ms = []
    for k in ('muscle', 'bone', 'trachea'): v, f = A[k]; ms.append(solid(v + [0, .06, 0], f, k, 9.))
    m = ms[0]; hips = (np.abs(m.v[:, 0]) < .19) & (m.v[:, 1] > .78) & (m.v[:, 1] < 1.0); a = np.linspace(0, 2 * np.pi, 48, endpoint=False); rows = []
    allv = np.concatenate([x.v for x in ms])
    for y in np.linspace(1.03, .70, 9): sl = allv[(np.abs(allv[:, 1] - y) < .03) & (np.abs(allv[:, 0]) < .165)]; t = np.arctan2(sl[:, 0], sl[:, 2]); r = np.hypot(sl[:, 0], sl[:, 2]); rr = np.array([max((r[np.cos(t - b) > .95] * np.cos(t[np.cos(t - b) > .95] - b)).max() if (np.cos(t - b) > .95).any() else .1, .09) for b in a]) + .012 + .006 * np.sin(a * 9 + y * 20); rows.append(np.stack([np.sin(a) * rr, np.full(48, y), np.cos(a) * rr], -1))
    q = gridmesh(np.array(rows), (0, 0), (2, .5), None, 'sheet', True, True); ms.append(q); g.material('sheet', tex='uri:../tex/sheet_c.jpg', nrm='uri:../tex/sheet_n.jpg', orm='uri:../tex/sheet_r.jpg', rough=1, metal=1, double=True); G2 = Geo(); G2.lathe('steel', [(0, 0), (.28, 0), (.28, .03), (.03, .05), (0, .05)][::-1][::-1], 28); G2.cyl('steel', (0, .03, -.13), (0, 1.35, -.13), .014, 10)
    d = G2.p['steel']; s = Mesh(np.concatenate(d[0]), [], np.zeros((1, 2)), [], np.zeros((len(np.concatenate(d[0])), len(BONES))), 'steel'); s.f = s.ft = np.concatenate(d[3]); s.uv = np.concatenate(d[2]); s._n = np.concatenate(d[1]); ms.append(s); g.material('steel', tex='uri:../tex/steel_c.jpg', nrm='uri:../tex/steel_n.jpg', orm='uri:../tex/steel_r.jpg', rough=1, metal=1); g.mesh('ecorche', ms); g.save(f'{out}/ecorche.glb'); print('ecorche', sum(len(m.f) for m in ms))
def skeleton_(out):
    g = GLB(); mats(g); v, f = anat()['bone']; m = solid(v, f, 'bone', 9.); g.mesh('skeleton', [m]); g.save(f'{out}/skeleton.glb')
def gibs(out):
    """куски: мозг/мясо/обломки для разбитой головы и культей"""
    g = GLB(); gore_mat(g); rng = np.random.default_rng(3)
    for i in range(4):
        th, ph = np.meshgrid(np.linspace(0, 2 * np.pi, 15), np.linspace(-np.pi / 2, np.pi / 2, 9)); d = np.stack([np.cos(ph) * np.cos(th), np.sin(ph), np.cos(ph) * np.sin(th)], -1); r = .035 * (.6 + .9 * fbm(d * 2.2 + i * 7, 3)); m = gridmesh(d * r[..., None] * rng.uniform(.6, 1.3, 3), (.55, .05), (.95, .45), None, 'gore'); n0 = m.normals()
        if (n0 * m.v).sum() < 0: m.f = m.f[:, ::-1]; m.ft = m.ft[:, ::-1]
        q = GLB(); gore_mat(q); q.mesh('gib', [m]); q.save(f'{out}/gib{i + 1}.glb')
if __name__ == '__main__':
    out = sys.argv[1]
    for f in (opened, ecorche, skeleton_, gibs):
        if len(sys.argv) < 3 or f.__name__ in sys.argv[2:]: f(out)
