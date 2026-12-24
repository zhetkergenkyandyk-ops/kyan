"""Движения: CMU mocap (BVH) → скелет игры + авторские удары и казни (ключевые позы + обратная кинематика)."""
import os, numpy as np
from mh import BONES, BI, PI
BVH = os.environ.get('BVH_DIR', '/tmp/claude-0/s/801366856958/scratchpad/bvh')
FPS = 24


def rot(ax, a):
    a = np.asarray(a, float); c, s = np.cos(a), np.sin(a); o, z = np.ones_like(a), np.zeros_like(a)
    m = {'x': [o, z, z, z, c, -s, z, s, c], 'y': [c, z, s, z, o, z, -s, z, c], 'z': [c, -s, z, s, c, z, z, z, o]}[ax]
    return np.stack(m, -1).reshape(a.shape + (3, 3))
def eul(x, y, z): return rot('y', np.radians(y)) @ rot('x', np.radians(x)) @ rot('z', np.radians(z))
def nz(v): v = np.asarray(v, float); return v / max(np.linalg.norm(v), 1e-9)
def align(a, b):
    a, b = nz(a), nz(b); v = np.cross(a, b); c = a @ b
    if c < -.9999: v = nz(np.cross(a, [1, 0, .1])); return 2 * np.outer(v, v) - np.eye(3)
    K = np.array([[0, -v[2], v[1]], [v[2], 0, -v[0]], [-v[1], v[0], 0]]); return np.eye(3) + K + K @ K / (1 + c)
def frame(f, g): f = nz(f); g = nz(np.asarray(g) - f * (f @ g)); return np.stack([f, g, np.cross(f, g)], 1)
def axang(ax, a): return align([1, 0, 0], [1, 0, 0]) if abs(a) < 1e-9 else _aa(nz(ax), a)
def _aa(k, a): K = np.array([[0, -k[2], k[1]], [k[2], 0, -k[0]], [-k[1], k[0], 0]]); return np.eye(3) + np.sin(a) * K + (1 - np.cos(a)) * K @ K


def m2q(M):
    m = M.reshape(-1, 3, 3); q = np.zeros((len(m), 4)); t = np.trace(m, axis1=1, axis2=2)
    c = np.stack([m[:, 0, 0], m[:, 1, 1], m[:, 2, 2], t], 1).argmax(1)
    for i in range(3):
        j, k = (i + 1) % 3, (i + 2) % 3; s = c == i; r = m[s]; q[s, i] = 1 + r[:, i, i] - r[:, j, j] - r[:, k, k]; q[s, j] = r[:, j, i] + r[:, i, j]; q[s, k] = r[:, k, i] + r[:, i, k]; q[s, 3] = r[:, k, j] - r[:, j, k]
    s = c == 3; r = m[s]; q[s, 3] = 1 + t[s]; q[s, 0] = r[:, 2, 1] - r[:, 1, 2]; q[s, 1] = r[:, 0, 2] - r[:, 2, 0]; q[s, 2] = r[:, 1, 0] - r[:, 0, 1]
    return (q / np.linalg.norm(q, axis=1, keepdims=True)).reshape(M.shape[:-2] + (4,))
def q2m(q):
    x, y, z, w = np.moveaxis(q, -1, 0); return np.stack([1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w), 2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w), 2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)], -1).reshape(q.shape[:-1] + (3, 3))
def cont(q):
    for i in range(1, len(q)): s = (q[i] * q[i - 1]).sum(-1) < 0; q[i][s] *= -1
    return q


def bvh(name):
    names, par, off, st = [], [], [], []; end = False; lines = open(f'{BVH}/{name}.bvh').read().split('\n')
    for li, l in enumerate(lines):
        p = l.split()
        if not p: continue
        if p[0] in ('ROOT', 'JOINT'): names.append(p[1]); par.append(st[-1] if st else -1); off.append([0, 0, 0]); st.append(len(names) - 1); end = False
        elif p[0] == 'End': st.append(-9)
        elif p[0] == 'OFFSET' and st[-1] != -9: off[st[-1]] = [float(x) for x in p[1:]]
        elif p[0] == '}': st.pop()
        elif p[0] == 'MOTION': break
    n = int(lines[li + 1].split()[1]); dt = float(lines[li + 2].split()[2]); D = np.array([[float(x) for x in l.split()] for l in lines[li + 3:li + 3 + n]])
    G = np.zeros((n, len(names), 3, 3)); pos = np.zeros((n, len(names), 3)); off = np.array(off)
    for i in range(len(names)):
        a = np.radians(D[:, 3 + 3 * i:6 + 3 * i]); L = rot('z', a[:, 0]) @ rot('y', a[:, 1]) @ rot('x', a[:, 2])
        if par[i] < 0: G[:, i] = L; pos[:, i] = D[:, :3]
        else: G[:, i] = G[:, par[i]] @ L; pos[:, i] = pos[:, par[i]] + np.einsum('nij,j->ni', G[:, par[i]], off[i])
    return dict(zip(names, range(len(names)))), G, pos, dt


SRC = {'pelvis': 'Hips', 'spine1': 'LowerBack', 'spine2': 'Spine', 'spine3': 'Spine1', 'neck': 'Neck1', 'head': 'Head'}
for s, U in (('l', 'Left'), ('r', 'Right')):
    SRC.update({f'clav_{s}': U + 'Shoulder', f'upperarm_{s}': U + 'Arm', f'forearm_{s}': U + 'ForeArm', f'hand_{s}': U + 'Hand', f'thigh_{s}': U + 'UpLeg', f'calf_{s}': U + 'Leg', f'foot_{s}': U + 'Foot', f'toe_{s}': U + 'ToeBase'})


class Rig:
    def __init__(s, J):
        s.J = J; s.off = np.array([J[i] - (J[PI[i]] if PI[i] >= 0 else 0) for i in range(len(BONES))])
        s.len = {}
        for d in 'lr':
            p = lambda b: J[BI[b + '_' + d]]
            s.len[d] = (np.linalg.norm(p('forearm') - p('upperarm')), np.linalg.norm(p('hand') - p('forearm')), np.linalg.norm(p('calf') - p('thigh')), np.linalg.norm(p('foot') - p('calf')))
        s.hand = {}
        for d in 'lr':
            p = lambda b: J[BI[b + '_' + d]]
            f0 = nz(p('f3a') - p('hand')); g0 = nz(p('f2a') - p('f5a')); g0 = nz(g0 - f0 * (g0 @ f0)); pn = np.cross(f0, g0)
            inw = np.array([-np.sign(J[BI['hand_' + d]][0]), -1, 0.])
            if pn @ inw < 0: pn = -pn
            s.hand[d] = (f0, g0, pn)   # пальцы, хват (мизинец→указательный), ладонь
    def globals(s, G, root):
        """G: кости×3×3 глобальные повороты → позиции"""
        P = np.zeros((len(BONES), 3))
        for i in range(len(BONES)): P[i] = root if PI[i] < 0 else P[PI[i]] + G[PI[i]] @ s.off[i]
        return P
    def fingers(s, G, d, curl, spread=0.):
        f0, g0, pn = s.hand[d]; H = G[BI['hand_' + d]]; ax = np.cross(f0, pn)
        for k in '12345':
            c = curl if np.isscalar(curl) else curl[int(k) - 1]
            if k == '1': a1, a2 = c * .35, c * .8; R1 = _aa(nz(g0 * .6 + ax * .9), a1); R2 = _aa(nz(g0 * .5 + ax), a2)
            else: a1, a2 = c * 1.25, c * 1.5; R1 = _aa(nz(ax), a1); R2 = _aa(nz(ax), a2)
            G[BI[f'f{k}a_{d}']] = H @ R1; G[BI[f'f{k}b_{d}']] = H @ R1 @ R2
    def local(s, G): return np.array([G[i] if PI[i] < 0 else G[PI[i]].T @ G[i] for i in range(len(BONES))])


def retarget(rig, name, a=0, b=None, fps=FPS, curl=.45):
    if name.startswith('km:'): from kimodo_rt import retarget_km; return retarget_km(rig, name[3:], a, b, fps, curl)
    ix, G, pos, dt = bvh(name); st = max(1, round(1 / fps / dt)); T = G[0]; J = rig.J; n0 = 1 + int(a / dt); n1 = len(G) if b is None else 1 + int(b / dt)
    fr = np.arange(n0, min(n1, len(G)), st); tp = pos[0]
    leg = np.linalg.norm(tp[ix['LeftLeg']] - tp[ix['LeftUpLeg']]) + np.linalg.norm(tp[ix['LeftFoot']] - tp[ix['LeftLeg']]); k = (rig.len['l'][2] + rig.len['l'][3]) / leg
    A = {}
    for d, U in (('l', 'Left'), ('r', 'Right')):
        p = lambda b: J[BI[b + '_' + d]]; q = lambda b: tp[ix[U + b]]
        for b, c, x, y in (('upperarm', 'forearm', 'Arm', 'ForeArm'), ('forearm', 'hand', 'ForeArm', 'Hand'), ('thigh', 'calf', 'UpLeg', 'Leg'), ('calf', 'foot', 'Leg', 'Foot')):
            A[f'{b}_{d}'] = align(p(c) - p(b), q(y) - q(x))
        f0, g0, pn = rig.hand[d]; A[f'hand_{d}'] = frame([1 if d == 'l' else -1, 0, 0], [0, 0, 1]) @ frame(f0, g0).T   # Т-поза: ладони вниз, большой палец вперёд
    R, X = [], []
    for f in fr:
        g = np.tile(np.eye(3), (len(BONES), 1, 1))
        for i, bn in enumerate(BONES):
            if bn in SRC:
                g[i] = G[f, ix[SRC[bn]]] @ T[ix[SRC[bn]]].T
                if bn in A: g[i] = g[i] @ A[bn]
            elif PI[i] >= 0: g[i] = g[PI[i]]
        for d in 'lr': rig.fingers(g, d, curl)
        R.append(g); X.append((pos[f, ix['Hips']]) * k)
    R = np.array(R); X = np.array(X)
    # бёдра CMU стоят ниже корня: переносим по середине тазобедренных
    return R, X, st * dt


def footmin(rig, R, X):
    m = []
    for g, x in zip(R, X):
        P = rig.globals(g, x); lo = 9
        for d in 'lr':
            fo, to = BI[f'foot_{d}'], BI[f'toe_{d}']; J = rig.J
            for bi, o in ((fo, np.array([0, -J[fo][1], -.055])), (to, np.array([0, -J[to][1], 0])), (to, np.array([0, -J[to][1], .07]))): lo = min(lo, (P[bi] + g[bi] @ o)[1])
        m.append(lo)
    return np.array(m)


def ground(rig, R, X, q=30): X = X.copy(); X[:, 1] -= np.percentile(footmin(rig, R, X), q); return X
def face(R, X, yaw):
    r = rot('y', yaw); return np.einsum('ij,nbjk->nbik', r, R), X @ r.T


def heading(R): f = R[:, 0] @ np.array([0, 0, 1.]); f = f.mean(0); return np.arctan2(f[0], f[2])


def loop(rig, name, a=0, b=None, tmin=.7, tmax=1.6, curl=.45, travel=True, vmin=.35):
    """цикл ходьбы: лучший период, без поступательного движения; возвращает кадры и скорость"""
    R, X, dt = retarget(rig, name, a, b, 30, curl); n = len(R); best = None
    f = np.array([[(rig.globals(g, x) - x)[[BI[j] for j in ('foot_l', 'foot_r', 'hand_l', 'hand_r', 'head', 'calf_l', 'calf_r')]].ravel()] for g, x in zip(face_each(R), X * 0)])[:, 0]
    v = np.gradient(f, axis=0) / dt * .08
    for i in range(0, n - int(tmin / dt)):
        for L in range(int(tmin / dt), min(int(tmax / dt), n - i - 1)):
            if travel and np.hypot(*(X[i + L] - X[i])[[0, 2]]) < vmin * L * dt: continue
            e = ((f[i] - f[i + L]) ** 2).sum() + ((v[i] - v[i + L]) ** 2).sum() + .00002 * L
            if best is None or e < best[0]: best = (e, i, L)
    e, i, L = best; R = R[i:i + L + 1].copy(); X = X[i:i + L + 1].copy(); d = X[-1] - X[0]; sp = np.hypot(d[0], d[2]) / (L * dt)
    yaw = -np.arctan2(d[0], d[2]) if travel else -heading(R); R, X = face(R, X, yaw)
    t = np.linspace(0, 1, L + 1)[:, None]; X = X - (X[-1] - X[0]) * t; X[:, [0, 2]] -= X[:, [0, 2]].mean(0)
    # замыкание: разница последнего и первого кадра размазывается по циклу
    Q = cont(m2q(R)); d0 = Q[0] * np.sign((Q[0] * Q[-1]).sum(-1))[:, None] - Q[-1]; Q = Q + d0[None] * t[:, :, None]; Q /= np.linalg.norm(Q, axis=-1, keepdims=True); R = q2m(Q)
    return R, ground(rig, R, X), dt, sp, e
def face_each(R):
    out = []
    for g in R: y = np.arctan2(*(g[0] @ [0, 0, 1.])[[0, 2]]); out.append(rot('y', -y) @ g)
    return np.array(out)


# ---------------- авторские позы ----------------
BASE = dict(px=0., py=0., pz=0., prx=0., pry=0., prz=0.,          # таз: сдвиг, поворот
            sx=0., sy=0., sz=0., hx=0., hy=0., hz=0., jaw=0.,     # позвоночник (сумма по трём), голова, челюсть
            rx=-.26, ry=.88, rz=.12, lx=.26, ly=.88, lz=.12,       # кисти: в осях тела (y от пола), м при росте 1.8
            rg=(0, 0, 0), lg=(0, 0, 0),                            # направление хвата (0 — естественное)
            rp=(-.6, -.3, -.8), lp=(.6, -.3, -.8),                 # локти
            fr=(-.12, 0., 0., 8.), fl=(.12, 0., 0., -8.),          # стопы: x, y, z, разворот
            frp=0., flp=0., kr=(-.15, 0, 1), kl=(.15, 0, 1), rc=.55, lc=.5, spc=0., cr=0., cl=0.)


def pose(rig, k, H):
    """k — параметры, H — рост/1.8. Все точки — в мире персонажа (лицом к +Z)"""
    g = np.tile(np.eye(3), (len(BONES), 1, 1)); J = rig.J; pel = J[0] * [0, 1, 1] + np.array([k['px'], k['py'], k['pz']]) * H
    g[0] = eul(k['prx'], k['pry'], k['prz']); sp = eul(k['sx'] / 3, k['sy'] / 3, k['sz'] / 3)
    g[1] = g[0] @ sp; g[2] = g[1] @ sp; g[3] = g[2] @ sp; g[BI['neck']] = g[3] @ eul(k['hx'] * .4, k['hy'] * .4, k['hz'] * .4); g[BI['head']] = g[BI['neck']] @ eul(k['hx'] * .6, k['hy'] * .6, k['hz'] * .6); g[BI['jaw']] = g[BI['head']] @ eul(k['jaw'], 0, 0)
    P = rig.globals(g, pel)
    for d in 'lr':
        sg = 1 if d == 'l' else -1; tgt = np.array([k[d + 'x'], k[d + 'y'], k[d + 'z']]) * H; c, u, f, h = (BI[x + '_' + d] for x in ('clav', 'upperarm', 'forearm', 'hand'))
        g[c] = g[3] @ rot('z', np.radians(sg * k['c' + d])); P = rig.globals(g, pel); l1, l2 = rig.len[d][:2]
        # плечо тянется за рукой
        dv = tgt - P[u]; reach = np.linalg.norm(dv); up = nz(dv)[1]
        if up > .2: g[c] = g[3] @ rot('z', np.radians(sg * (k['c' + d] + 28 * (up - .2)))); P = rig.globals(g, pel); dv = tgt - P[u]; reach = np.linalg.norm(dv)
        a1, a2 = ik(dv, l1, l2, k[d + 'p']); g[u] = align(J[f] - J[u], a1); f0, g0, pn = rig.hand[d]
        # предплечье: без лишнего кручения — от плеча
        g[f] = align(g[u] @ (J[h] - J[f]), a2) @ g[u]; w = np.asarray(k[d + 'g'], float)
        if np.linalg.norm(w) > .05:
            fd = nz(a2); cg = nz(w - fd * (fd @ w) * .75); fd = nz(fd - cg * (fd @ cg)); g[h] = frame(fd, cg) @ frame(f0, g0).T
            # половину кручения кисти отдаём предплечью
            tw = g[f].T @ g[h]; q = m2q(tw[None])[0]; ax = nz(J[h] - J[f]); pr = q[:3] @ ax; an = 2 * np.arctan2(pr, q[3]); an = (an + np.pi) % (2 * np.pi) - np.pi; g[f] = g[f] @ _aa(ax, an * .55)
        else: g[h] = g[f]
        rig.fingers(g, d, k[d + 'c'])
        ft = np.array(k['f' + d][:3]) * H; t, ca, fo, to = (BI[x + '_' + d] for x in ('thigh', 'calf', 'foot', 'toe')); pit = k['f' + d + 'p']
        g[fo] = eul(pit, k['f' + d][3], 0); g[to] = eul(min(pit, 0) if pit < 0 else pit * .15, k['f' + d][3], 0)
        ball = ft + np.array([0, J[to][1], 0]) + eul(0, k['f' + d][3], 0) @ np.array([0, 0, .1]); ank = ball - g[fo] @ (J[to] - J[fo]) if pit > 0 else ft + [0, J[fo][1], 0]
        a1, a2 = ik(ank - P[t], *rig.len[d][2:], k['k' + d]); g[t] = align(J[ca] - J[t], a1); g[ca] = align(g[t] @ (J[fo] - J[ca]), a2) @ g[t]
        # колено смотрит вперёд
        kd = nz(np.asarray(k['k' + d], float)); 
        for b, ax in ((t, a1), (ca, a2)):
            fw = g[b] @ [0, 0, 1.]; fw = nz(fw - ax * (fw @ ax)); w2 = kd - ax * (kd @ ax)
            if np.linalg.norm(w2) > .15: w2 = nz(w2); an = np.arctan2(np.cross(fw, w2) @ ax, fw @ w2); g[b] = _aa(nz(ax), an) @ g[b]
    return g, pel


def ik(v, l1, l2, pole):
    d = min(np.linalg.norm(v), (l1 + l2) * .9985); u = nz(v); d = max(d, abs(l1 - l2) + .02); p = np.asarray(pole, float); p = p - u * (u @ p); p = nz(p) if np.linalg.norm(p) > 1e-4 else nz(np.cross(u, [1, 0, 0]))
    c = np.clip((l1 * l1 + d * d - l2 * l2) / (2 * l1 * d), -1, 1); s = np.sqrt(1 - c * c); a = u * c + p * s; e = a * l1; return a, nz(u * d - e)


EASE = {'s': lambda x: x * x * (3 - 2 * x), 'i': lambda x: x ** 2.4, 'o': lambda x: 1 - (1 - x) ** 2.4, 'l': lambda x: x, 'h': lambda x: x ** 4}


def clip(rig, H, keys, fps=FPS, breathe=0.):
    """keys: [(t, {параметры}, ease)] — параметры наследуются от предыдущего ключа"""
    full = []; cur = dict(BASE)
    for t, p, *e in keys: cur = {**cur, **p}; full.append((t, {q: np.asarray(v, float) for q, v in cur.items()}, e[0] if e else 's'))
    T = np.arange(0, full[-1][0] + 1e-6, 1 / fps); R, X = [], []
    for t in T:
        i = max(0, sum(1 for f in full if f[0] <= t) - 1)
        if i >= len(full) - 1: k = full[-1][1]
        else: a, b = full[i], full[i + 1]; x = EASE[b[2]]((t - a[0]) / (b[0] - a[0])); k = {q: a[1][q] * (1 - x) + b[1][q] * x for q in a[1]}
        if breathe: k = dict(k); w = np.sin(t * 2 * np.pi / breathe); k['sx'] = k['sx'] - w * 1.6; k['cr'] = k['cr'] + w; k['cl'] = k['cl'] + w
        k = {q: (float(v) if v.ndim == 0 else v) for q, v in ((q, np.asarray(v)) for q, v in k.items())}
        g, x = pose(rig, k, H); R.append(g); X.append(x)
    return np.array(R), np.array(X), 1 / fps


def pack(rig, R, X):
    """глобальные повороты → локальные кватернионы"""
    L = np.array([rig.local(g) for g in R]); return cont(m2q(L)), X
