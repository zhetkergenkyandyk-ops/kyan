"""Набор движений персонажей. Правая рука — отрицательный X, вперёд — +Z. Жертва в парных казнях стоит на D метров впереди."""
import json, os
import numpy as np
from motion import *
D = .60
K = dict   # короткая запись позы


def loops(rig, table):
    out = []
    for name, src, a, b, kw in table:
        R, X, dt, sp, e = loop(rig, src, a, b, **kw); SPEED[name] = sp; Q, X = pack(rig, R, X); out.append((name, np.arange(len(Q)) * dt, Q, X)); print(f'  {name}: {len(Q) * dt:.2f} c, {sp:.2f} м/с, шов {e:.3f}', flush=True)
    return out
SPEED = {}; ROOT = {}
KMO = os.environ.get('KIMODO', '/tmp/claude-0/s/801366856958/scratchpad/km/out')
def lift(rig, R, X):
    """тело не уходит под пол: голова, спина, таз, локти и кисти со своим радиусом"""
    r = {'head': .17, 'neck': .10, 'spine3': .16, 'spine2': .16, 'pelvis': .15, 'forearm_l': .06, 'forearm_r': .06, 'hand_l': .05, 'hand_r': .05, 'calf_l': .07, 'calf_r': .07}; up = []
    for g, x in zip(R, X): P = rig.globals(g, x); h = P[BI['head']] + g[BI['head']] @ [0, .09, .02]; up.append(max([r['head'] - .04 - h[1]] + [v - P[BI[k]][1] for k, v in r.items()] + [0]))
    up = np.array(up); m = np.array([up[max(i - 2, 0):i + 3].max() for i in range(len(up))]); m = np.convolve(np.pad(m, 2, 'edge'), np.ones(5) / 5, 'valid'); X = X.copy(); X[:, 1] += np.maximum(m, up); return X
def trav(rig, name, src, a, b, curl=.5, land=.12, kick=None, over=False):
    """движение с перемещением (перемахнуть, подкат, перекат): вперёд — отдельной кривой ROOT, в клипе остаётся только тело и высота"""
    R, X, dt = retarget(rig, src, a, b, FPS, curl); d = X[-1] - X[0]; R, X = face(R, X, -np.arctan2(d[0], d[2])); X = ground(rig, R, X, 12); f = footmin(rig, R, X); X[:, 1] += np.maximum(-f, 0) * .8; X = lift(rig, R, X); f = footmin(rig, R, X)
    z = np.maximum.accumulate(X[:, 2] - X[0, 2]); z = np.convolve(np.pad(z, 2, 'edge'), np.ones(5) / 5, 'valid'); z -= z[0]; X[:, 2] -= X[0, 2] + z; X[:, 0] = 0
    ROOT[name] = dict(dt=dt, z=[round(float(v), 3) for v in z], top=round(float(np.sort(f)[-4:].min()), 3), **({'kick': kick} if kick else {})); print(f'  {name}: {len(R) * dt:.2f} c, {z[-1]:.2f} м, просвет {ROOT[name]["top"]:.2f}', flush=True)
    Q, X = pack(rig, R, X); return (name, np.arange(len(Q)) * dt, Q, X)
def act(rig, name, src, a, b, curl=.9, ends=None, keep=True):
    """удар, боль, смерть на месте: ends — авторская стойка (H), к которой подводятся начало и конец"""
    R, X, dt = retarget(rig, src, a, b, FPS, curl); R, X = face(R, X, -heading(R[:4])); X = ground(rig, R, X, 10); X[:, [0, 2]] -= X[0, [0, 2]]; f = footmin(rig, R, X); X[:, 1] += np.maximum(-f, 0); X = lift(rig, R, X)
    if ends is not None:   # плавный вход из стойки и выход в неё
        k, H, tail = ends; g, x = pose(rig, {**BASE, **k}, H); q0 = m2q(g); Q = cont(m2q(R)); n = len(Q); t = np.arange(n) * dt; w = np.clip(1 - t / .14, 0, 1)
        if tail: w = np.maximum(w, np.clip(1 - (t[-1] - t) / .22, 0, 1)); X[:, [0, 2]] *= (np.clip((t[-1] - t) / .35, 0, 1))[:, None]
        w = (w * w * (3 - 2 * w))[:, None, None]; s = np.sign((Q * q0[None]).sum(-1))[..., None]; Q = Q * (1 - w) + q0[None] * s * w; Q /= np.linalg.norm(Q, axis=-1, keepdims=True); R = q2m(Q); w = w[:, 0]; X[:, 1:2] = X[:, 1:2] * (1 - w) + x[1] * w
    Q, X = pack(rig, R, X); return (name, np.arange(len(Q)) * dt, Q, X)
def keyroot(rig, H, name, keys, zk, top=0., kick=None):
    """авторское движение с перемещением: zk — [(t, метры вперёд)]"""
    c = key(rig, H, name, keys); t = c[1]; z = np.interp(t, *zip(*zk)); z = np.convolve(np.pad(z, 3, 'edge'), np.ones(7) / 7, 'valid'); z -= z[0]
    ROOT[name] = dict(dt=float(t[1] - t[0]), z=[round(float(v), 3) for v in z], top=top, **({'kick': kick} if kick else {})); return c
def km(name): return os.path.exists(f'{KMO}/{name}/root_positions.f32')
def meta(name): d = KMO + '/../meta'; os.makedirs(d, exist_ok=True); json.dump({'speed': SPEED, 'root': ROOT}, open(f'{d}/{name}.json', 'w'))
def mocap(rig, name, src, a, b, curl=.5, center=True, yaw=None):
    R, X, dt = retarget(rig, src, a, b, FPS, curl); y = heading(R[:3]) if yaw is None else yaw; R, X = face(R, X, -y); X = ground(rig, R, X, 5); X[:, [0, 2]] -= X[0, [0, 2]] if center else 0
    f = footmin(rig, R, X)   # таз не проваливается
    Q, X = pack(rig, R, X); return (name, np.arange(len(Q)) * dt, Q, X)
def key(rig, H, name, keys, **k): R, X, dt = clip(rig, H, keys, **k); Q, X = pack(rig, R, X); return (name, np.arange(len(Q)) * dt, Q, X)


# ---------------- опорные позы ----------------
ST = K(py=-.05, prx=6, sx=10, hx=-10, fr=(-.13, 0, -.12, 25), fl=(.12, 0, .16, -8), frp=0, flp=0, kr=(-.3, 0, 1), kl=(.12, 0, 1), rx=-.27, ry=1.05, rz=.22, rg=(.1, .8, .6), rc=1., lx=.24, ly=1.08, lz=.30, lg=(0, .9, .4), lc=.6, rp=(-.8, -.5, -.6), lp=(.8, -.5, -.6))
LOW = {**ST, **K(py=-.34, prx=22, sx=22, hx=-32, fr=(-.16, 0, -.28, 20), frp=28, fl=(.15, 0, .24, -10), rx=-.30, ry=.78, rz=.30, rg=(.2, .5, .8), lx=.28, ly=.80, lz=.38)}
KNEEL = K(py=-.45, prx=4, sx=12, hx=10, fr=(-.13, 0, -.44, 0), fl=(.13, 0, -.44, 0), frp=62, flp=62, kr=(-.1, -.5, 1), kl=(.1, -.5, 1))
PRONE = K(px=0, py=-.86, pz=.52, prx=84, pry=6, sx=-4, sy=-8, sz=4, hx=-6, hy=62, fr=(-.20, .04, -.42, 25), fl=(.16, .04, -.44, -30), frp=70, flp=70, kr=(-.3, -1, .1), kl=(.3, -1, .1), rx=-.44, ry=.05, rz=.92, lx=.34, ly=.05, lz=.60, rp=(-1, .0, -.3), lp=(1, .0, -.3), rg=(0, 0, 0), lg=(0, 0, 0), rc=.6, lc=.5)
SUPINE = K(px=0, py=-.86, pz=-.42, prx=-86, sx=4, hx=-6, hy=-38, fr=(-.24, .02, .46, -35), fl=(.18, .02, .42, 30), frp=-60, flp=-60, kr=(-.5, 1, .1), kl=(.4, 1, .1), rx=-.62, ry=.05, rz=-.70, lx=.50, ly=.05, lz=-.98, rp=(-1, .1, .2), lp=(1, .1, .2), rg=(0, 0, 0), lg=(0, 0, 0), rc=.6, lc=.6)
GRAB = K(lx=.02, ly=1.60, lz=D + .10, lg=(-1, .1, 0), lc=.55, lp=(.9, -.3, .1), py=-.03, pz=.14, prx=4, sx=6, hx=4, fr=(-.16, 0, -.16, 20), fl=(.13, 0, .30, -5), kl=(.12, 0, 1), kr=(-.25, 0, 1))
CLAW = K(rx=-.10, ry=1.56, rz=.17, lx=.10, ly=1.52, lz=.19, rp=(-1, .1, .3), lp=(1, .1, .3), rc=.8, lc=.8, rg=(0, 0, 0), lg=(0, 0, 0))


def swing(up, hit, t0, t1, t2, extra0=None, extra1=None): return [(t0, {**up, **(extra0 or {})}, 'i'), (t1, {**hit, **(extra1 or {})}, 'o')]


def executions():
    """{имя: (кадры палача, кадры жертвы, события)}"""
    E = {}; V = {**BASE, **K(sx=4)}; n = 1.56
    # --- нож ---
    A = [(0, ST), (.22, {**GRAB, **K(rx=-.36, ry=1.62, rz=.30, rg=(.35, .1, 1), sy=-14)}, 'i'), (.42, K(rx=-.15, ry=1.55, rz=D - .06, rg=(.8, .1, .5), sy=10), 'l'), (.80, K(rx=-.14, ry=1.53, rz=D - .05, rg=(.9, -.3, .3), hx=10), 'i'), (.98, K(rx=-.42, ry=1.45, rz=.36, rg=(.2, .3, 1), sy=-20, lx=.05, lz=D), 'o'), (1.30, K(lx=.12, ly=1.40, lz=D + .06, pz=.05), 's'), (1.9, {**ST, **K(hx=8)}), (2.3, ST)]
    B = [(0, V), (.22, {**CLAW, **K(prx=-5, sx=-10, hx=-22)}, 'l'), (.44, K(hx=-28, hz=14, sx=-16, py=-.03, jaw=16)), (.80, K(hz=22, rx=-.16, ry=1.60)), (1.0, K(hx=-6, sx=4, py=-.10, prx=6)), (1.35, {**KNEEL, **K(rx=-.08, ry=1.12, rz=.14, lx=.10, ly=1.08, lz=.14, hx=22)}, 'i'), (1.75, K(prx=22, sx=26), 'i'), (2.25, PRONE)]
    E['knife1'] = (A, B, [(.42, 'stab'), (.80, 'stab'), (.98, 'slash'), (2.2, 'thud')])
    stab = lambda t, y, x=-.13: [(t - .16, K(rx=-.34, ry=y + .02, rz=.10, rg=(.1, -.05, 1), sy=-22, pz=.08), 'i'), (t, K(rx=x, ry=y, rz=D - .12, rg=(.15, .05, 1), sy=14, pz=.18), 's')]
    A = [(0, ST), (.30, {**GRAB, **K(rx=-.34, ry=1.12, rz=.12, rg=(.1, 0, 1), sy=-20)}, 'i')] + stab(.55, 1.14) + stab(.92, 1.20) + stab(1.24, 1.10) + [(1.60, K(rx=.06, ry=1.50, rz=D + .20, rg=(1, .2, -.1), rp=(-1, .2, .3), sy=16, ly=1.66, lz=D + .02), 's'), (1.80, K(rx=.10, ry=1.50, rz=D + .15), 'h'), (2.12, K(rx=-.34, ry=1.56, rz=D + .02, rg=(.6, .3, .7), sy=-22), 'o'), (2.7, K(lx=.08, lz=D - .05, ly=1.55, rx=-.32, ry=1.2, rz=.3)), (3.0, K(lx=.18, ly=1.35, lz=D + .08)), (3.6, ST)]
    B = [(0, V), (.30, {**CLAW, **K(prx=-6, sx=-12, hx=-24)}, 'l'), (.55, K(sx=-26, pz=.05, hx=-26, jaw=18), 'o'), (.75, K(sx=-12, pz=0)), (.92, K(sx=-28, pz=.05, py=-.04), 'o'), (1.1, K(sx=-14, pz=0)), (1.24, K(sx=-28, pz=.05, py=-.08), 'o'), (1.75, K(hx=-44, sx=-18, py=-.08, rx=-.22, ry=1.25, rz=.22, lx=.10, ly=1.44, lz=.24)), (2.12, K(hx=-52, hz=-10), 'o'), (2.7, {**KNEEL, **K(prx=-6, sx=-10, hx=-40, rx=-.06, ry=1.08, rz=.13, lx=.06, ly=1.06, lz=.14)}, 'i'), (3.05, K(prx=16, sx=20, hx=10), 'i'), (3.55, PRONE)]
    E['knife2'] = (A, B, [(.55, 'stab'), (.92, 'stab'), (1.24, 'stab'), (2.0, 'slash'), (2.1, 'spray'), (3.5, 'thud')])
    LK = K(py=-.26, prx=18, sx=16, hx=12, fr=(-.18, 0, -.22, 20), frp=20, fl=(.17, 0, .24, -8), pz=.10)
    saw = []
    for i in range(6): saw += [(1.55 + i * .3, K(rx=.10 if i % 2 == 0 else -.26, ry=1.09 + .01 * (i % 3), rz=D + .15 - .03 * i, rg=(1, .1, .1), rp=(-1, .3, .2), sy=16 if i % 2 == 0 else -16), 's')]
    A = [(0, ST), (.25, {**GRAB, **K(rx=.06, ry=1.52, rz=D + .20, rg=(1, .2, 0), rp=(-1, .2, .3), sy=14)}, 'i'), (.50, K(rx=-.34, ry=1.55, rz=D, rg=(.6, .3, .7), sy=-20), 'o'), (1.20, {**LK, **K(lx=.02, ly=1.26, lz=D + .02, lg=(-1, 0, .2), rx=-.28, ry=1.12, rz=D - .05, rg=(1, .1, .3))})] + saw + [(3.55, K(rx=-.36, ry=1.0, rz=.30, rg=(.2, .5, .8), lx=.10, ly=1.34, lz=D - .10, sy=-10), 'o'), (4.2, {**ST, **K(lx=.20, ly=1.52, lz=.46, lg=(-1, 0, .1), hx=-2, hy=16, lp=(1, -.4, 0), rx=-.3, ry=.95)}), (4.9, K(hx=2, ly=1.50)), (5.15, K(lx=.34, ly=1.12, lz=.36), 'i'), (5.5, ST)]
    B = [(0, V), (.25, {**CLAW, **K(prx=-6, sx=-12, hx=-30, jaw=14)}, 'l'), (.50, K(hx=-46, sx=-16), 'o'), (1.15, {**KNEEL, **K(prx=-4, sx=-8, hx=-38, rx=-.09, ry=1.06, rz=.18, lx=.09, ly=1.04, lz=.20)}, 'i')] + [(1.6 + i * .3, K(hz=6 * (-1) ** i, sy=5 * (-1) ** i, rx=-.10 - .03 * i, ry=1.06 - .10 * i, rz=.2)) for i in range(6)] + [(3.5, K(rx=-.27, ry=.45, rz=.05, lx=.26, ly=.44, lz=.05, hx=-30, hz=0)), (3.75, K(prx=2, sx=4)), (4.35, K(prx=18, sx=22), 'i'), (4.95, PRONE)]
    E['knife3'] = (A, B, [(.42, 'slash'), (.5, 'spray'), (1.6, 'saw'), (1.9, 'saw'), (2.2, 'saw'), (2.5, 'saw'), (2.8, 'saw'), (3.1, 'saw'), (3.45, 'cut:head:hold'), (4.85, 'thud'), (5.1, 'release')])
    # --- труба ---
    TW = K(lg=(0, 0, 0), lc=1.); UP = K(rx=-.20, ry=1.86, rz=-.10, rg=(.1, .4, -1), lx=.06, ly=1.70, lz=.02, lc=1., rp=(-1, .2, 0), lp=(1, 0, .2), sx=-12, hx=2, pz=-.04, py=0, prx=0); DN = lambda y, z: K(rx=-.05, ry=y, rz=z, rg=(.08, .15, 1), lx=.05, ly=y - .10, lz=z - .12, lg=(0, .1, 1), sx=26, prx=14, pz=.14, py=-.08, hx=0)
    A = [(0, ST), (.38, UP, 'i'), (.52, DN(1.62, .40), 'o'), (.85, K(sx=20)), (1.3, UP, 'i'), (1.45, {**DN(1.12, .42), **K(py=-.18)}, 'o'), (1.8, K()), (2.3, ST)]
    B = [(0, V), (.50, K(), 'l'), (.58, K(hx=34, sx=22, py=-.06, rx=-.3, ry=1.1, rz=.2, lx=.32, ly=1.15, lz=.2, jaw=12), 'o'), (1.05, {**KNEEL, **K(sx=18, hx=16, rx=-.20, ry=1.18, rz=.16, lx=.14, ly=1.20, lz=.16)}, 'i'), (1.43, K()), (1.50, K(hx=44, sx=34, prx=14), 'o'), (2.05, PRONE)]
    E['pipe1'] = (A, B, [(.52, 'crack'), (1.45, 'crack'), (2.0, 'thud')])
    SIDE = K(rx=-.62, ry=.92, rz=-.05, rg=(-1, .2, -.3), sy=-38, pry=-12, lx=-.2, ly=1.0, lz=.18, rp=(-.6, -.2, -1)); LOWHIT = K(rx=-.02, ry=.62, rz=.42, rg=(.9, 0, .5), sy=30, pry=14, sx=26, prx=14, py=-.16, lx=.24, ly=.90, lz=.1)
    A = [(0, ST), (.34, SIDE, 'i'), (.50, LOWHIT, 'o'), (.75, K()), (1.15, UP, 'i'), (1.28, {**DN(1.16, .42), **K(py=-.16)}, 'o'), (1.55, K()), (1.95, {**UP, **K(py=.0, ry=1.92)}, 'i'), (2.08, {**DN(1.10, .44), **K(py=-.2)}, 'o'), (2.7, K()), (3.3, ST)]
    B = [(0, V), (.48, K(), 'l'), (.62, K(py=-.18, prx=-14, sx=-14, hx=-20, rx=-.42, ry=1.2, rz=.24, lx=.42, ly=1.2, lz=.24, jaw=20), 'o'), (.90, {**KNEEL, **K(hx=-14, sx=-4, rx=-.30, ry=.75, rz=.25, lx=.30, ly=.78, lz=.22)}, 'i'), (1.27, K()), (1.34, K(hx=30, sx=26, hz=12), 'o'), (1.8, K(sx=14, hx=16, hz=20, rx=-.24, ry=.62, lx=.12, ly=1.12, lz=.18)), (2.07, K()), (2.14, K(hx=50, sx=38, prx=18), 'o'), (2.65, PRONE)]
    E['pipe2'] = (A, B, [(.50, 'crack'), (1.28, 'crack'), (2.08, 'crack'), (2.1, 'spray'), (2.6, 'thud')])
    CH = K(rx=-.27, ry=1.52, rz=D + .13, rg=(1, 0, 0), lx=.27, ly=1.52, lz=D + .13, lg=(-1, 0, 0), rp=(-1, -.2, -.2), lp=(1, -.2, -.2), rc=1.1, lc=1.1, pz=.18, prx=-4, sx=0, hx=6, hy=18); fl = lambda t, y=.30: [(t - .34, {**UP, **K(ry=1.78, py=-.06)}, 'i'), (t, K(rx=-.04, ry=y, rz=.60, rg=(.05, -.25, 1), lx=.05, ly=y + .10, lz=.50, sx=50, prx=38, py=-.30, pz=.10, hx=-16, frp=24), 'o'), (t + .12, K())]
    A = [(0, ST), (.30, CH, 'i'), (.70, K(ry=1.56, ly=1.56, rz=D + .05, lz=D + .05, prx=-12, sx=-10), 's'), (1.1, K(pry=8, px=.05)), (1.5, K(pry=-8, px=-.05)), (1.9, K(pry=0, px=0, ry=1.42, ly=1.42, py=-.08)), (2.2, K(rz=D + .22, lz=D + .20, prx=16, sx=10, ry=1.15, ly=1.1), 's')] + fl(2.95) + fl(3.55) + fl(4.1, .24) + [(4.7, K()), (5.3, ST)]
    B = [(0, V), (.30, {**CLAW, **K(hx=-14)}, 'l'), (.70, K(prx=-10, sx=-18, hx=-26, jaw=20, py=-.02)), (1.1, K(pry=9, px=.04, fr=(-.18, .12, .1, 10), rx=-.15)), (1.5, K(pry=-9, px=-.04, fr=(-.16, 0, .05, 10), fl=(.2, .14, .16, -10))), (1.9, {**KNEEL, **K(pry=0, px=0, prx=-4, hx=-20, sx=-10)}), (2.45, {**PRONE, **K(hx=-24, hy=10)}, 'i'), (2.94, K(rx=-.36, ry=.06, rz=1.0, hx=-20)), (3.0, K(hx=6, hy=20, sx=2), 'o'), (3.3, K(hx=-4)), (3.54, K()), (3.6, K(hx=8), 'o'), (4.2, K(hy=40))]
    E['pipe3'] = (A, B, [(.5, 'gurgle'), (1.3, 'gurgle'), (2.4, 'thud'), (2.95, 'crack'), (3.0, 'spray'), (3.55, 'crack'), (3.6, 'spray'), (4.1, 'smash')])
    # --- топор ---
    DG = K(rx=-.46, ry=1.80, rz=-.02, rg=(-.5, .7, -.6), lx=-.18, ly=1.66, lz=.10, lc=1., sy=-30, sx=-6, rp=(-1, .1, -.3), lp=(.4, -.6, .6)); HK = lambda x, y, z: K(rx=x, ry=y, rz=z, rg=(.55, .0, .85), lx=x + .10, ly=y - .13, lz=z - .14, lg=(.5, 0, .8), sy=18, sx=16, prx=8, pz=.12, py=-.07)
    A = [(0, ST), (.42, DG, 'i'), (.56, HK(-.22, 1.58, .36), 'o'), (1.0, K()), (1.12, K(fl=(.10, .0, .20, -5), rz=.30), 'i'), (1.30, K(rx=-.40, ry=1.40, rz=.10, lx=-.2, ly=1.3, lz=.1, sy=-16, sx=4), 'o'), (2.0, ST), (2.3, ST)]
    B = [(0, V), (.55, K(), 'l'), (.62, K(hz=26, sz=-16, sx=14, py=-.12, rx=-.32, ry=1.0, rz=.2, lx=-.06, ly=1.46, lz=.22, jaw=22), 'o'), (1.05, {**KNEEL, **K(sz=-12, hz=26)}, 'i'), (1.25, K(prx=-6, sx=-4)), (1.8, PRONE)]
    E['axe1'] = (A, B, [(.56, 'chop'), (.6, 'spray'), (1.2, 'slash'), (1.75, 'thud')])
    A = [(0, ST), (.42, {**DG, **K(ry=1.86)}, 'i'), (.56, {**HK(-.34, 1.22, .40), **K(rg=(.2, -.2, 1))}, 'o'), (.95, K()), (1.45, DG, 'i'), (1.60, HK(-.18, 1.50, .38), 'o'), (2.15, K()), (2.4, K(rx=-.44, ry=1.35, rz=.08, lx=-.2, ly=1.25, lz=.1, sy=-16, sx=4), 'o'), (3.3, ST)]
    B = [(0, V), (.55, K(rx=-.34, ry=1.0, rz=.08), 'l'), (.66, K(sz=14, sy=-24, sx=18, py=-.10, hz=-10, hx=-10, jaw=26, lx=-.20, ly=1.30, lz=.20, rx=-.4, ry=1.1, rz=.3), 'o'), (1.1, K(sx=30, sy=-34, hx=-20, py=-.14)), (1.58, K(sx=20, sy=-10)), (1.66, K(sx=26, hz=28, sz=-14, py=-.22), 'o'), (2.1, {**KNEEL, **K(sz=-10, sx=14)}, 'i'), (2.4, K(prx=-6, sx=0)), (3.0, PRONE)]
    E['axe2'] = (A, B, [(.56, 'cut:arm_r'), (.6, 'spray'), (1.60, 'chop'), (1.65, 'spray'), (2.35, 'slash'), (2.95, 'thud')])
    WIDE = K(rx=-.60, ry=1.30, rz=-.12, rg=(-.9, .2, -.5), lx=-.34, ly=1.22, lz=.02, lc=1., sy=-46, pry=-16, sx=4, rp=(-.6, .1, -1), lp=(.2, -.8, .5), py=-.10); WH = K(rx=.02, ry=1.14, rz=.56, rg=(.7, 0, .8), lx=.14, ly=1.06, lz=.44, lg=(.7, 0, .7), sy=26, pry=12, sx=14, prx=10, py=-.18, pz=.10); WE = K(rx=.38, ry=1.16, rz=.36, rg=(1, .1, .1), lx=.40, ly=1.05, lz=.24, sy=50, pry=22)
    A = E['axe2'][0][:4] + [(1.35, {**DG, **K(rx=-.20, ry=1.88, rg=(.4, .6, -.7), sy=10)}, 'i'), (1.50, {**HK(.24, 1.22, .40), **K(rg=(.0, -.2, 1), sy=26)}, 'o'), (2.0, K()), (2.75, WIDE), (3.05, K(sy=-52), 'h'), (3.18, WH, 'l'), (3.32, WE, 'o'), (3.9, K()), (4.8, ST)]
    B = [(0, V), (.55, K(rx=-.34, ry=1.0, rz=.08), 'l'), (.66, K(sz=14, sy=-22, sx=16, py=-.10, hx=-14, jaw=26, lx=-.20, ly=1.30, lz=.20, rx=-.4, ry=1.1, rz=.3), 'o'), (1.0, K(sx=22, sy=-10, lx=.34, ly=1.0, lz=.10)), (1.49, K()), (1.60, K(sz=-14, sy=16, sx=10, hx=-28, lx=.4, ly=1.1, lz=.3), 'o'), (2.05, {**KNEEL, **K(sz=0, sy=0, sx=6, hx=-16, rx=-.32, ry=.72, rz=.1, lx=.32, ly=.72, lz=.1)}, 'i'), (2.6, K(sx=10, hx=8, hz=6)), (3.15, K(hx=-6, hz=0)), (3.28, K(sy=10, sz=-4), 'o'), (3.9, K(prx=0, sx=0)), (4.5, PRONE)]
    E['axe3'] = (A, B, [(.56, 'cut:arm_r'), (.6, 'spray'), (1.50, 'cut:arm_l'), (1.55, 'spray'), (2.0, 'knees'), (3.18, 'cut:head'), (3.2, 'fountain'), (4.45, 'thud')])
    # --- кабель ---
    W0 = K(rx=-.24, ry=1.72, rz=.30, rg=(0, 1, 0), lx=.24, ly=1.72, lz=.30, lg=(0, 1, 0), rc=1.1, lc=1.1, rp=(-1, 0, 0), lp=(1, 0, 0)); W1 = K(rx=-.15, ry=1.55, rz=.34, lx=.15, ly=1.55, lz=.34, prx=-10, sx=-8, hx=8, hy=14, py=-.05, pz=.04, rp=(-1, .0, -.4), lp=(1, .0, -.4), rg=(-.2, 1, 0), lg=(.2, 1, 0))
    st = lambda a, b: [(a + i * .3, K(pry=7 * (-1) ** i, px=.04 * (-1) ** i, sx=-10 - 3 * (i % 2))) for i in range(int((b - a) / .3))]
    sv = lambda a, b: [(a + i * .3, K(pry=8 * (-1) ** i, px=.04 * (-1) ** i, fr=(-.17, .10 * (i % 2), .10 * (i % 2), 10), fl=(.17, .10 * ((i + 1) % 2), .08, -10), rx=-.10 - .05 * (i % 2), ry=1.56 + .05 * (i % 2))) for i in range(int((b - a) / .3))]
    CV = {**CLAW, **K(prx=-10, sx=-16, hx=-14, jaw=20)}
    A = [(0, ST), (.22, W0, 's'), (.36, K(rz=D + .12, lz=D + .12, ry=1.66, ly=1.66), 's'), (.52, W1, 'o')] + st(.8, 2.0) + [(2.2, K(py=-.18, ry=1.30, ly=1.30, pry=0, px=0)), (2.7, K(py=-.3, ry=1.0, ly=1.0, prx=10, sx=12)), (3.2, ST)]
    B = [(0, V), (.40, K(), 'l'), (.55, CV, 'o')] + sv(.8, 2.0) + [(2.2, {**KNEEL, **K(pry=0, px=0, sx=-4, hx=16, prx=-8, rx=-.26, ry=.7, rz=.12, lx=.26, ly=.72, lz=.12)}), (2.7, K(prx=8, sx=20, hx=34), 'i'), (3.2, PRONE)]
    E['wire1'] = (A, B, [(.55, 'gurgle'), (1.4, 'gurgle'), (2.2, 'knees'), (3.15, 'thud')])
    A = A[:4] + st(.8, 1.8) + [(2.0, K(pry=0, px=0, fl=(.05, .75, .40, 0), kl=(.1, .4, 1), prx=-22, sx=-14, pz=-.12, rz=.16, lz=.16, ry=1.46, ly=1.46), 's'), (2.7, K(rz=.10, lz=.10)), (3.0, {**GRAB, **K(lx=.12, ly=1.62, lz=D - .02, rx=-.14, ry=1.62, rz=D, rg=(0, 0, 1), fl=(.12, 0, .22, -5), sx=2, hy=0)}, 's'), (3.2, K(sy=-24)), (3.32, K(sy=34, rx=.10, lx=-.10, rz=D + .04), 'o'), (3.7, K()), (4.2, ST)]
    B = B[:3] + sv(.8, 1.8) + [(2.0, K(pry=0, px=0, sx=-34, prx=6, hx=-26, pz=.08, fr=(-.13, 0, .1, 10), fl=(.13, 0, .06, -10), rx=-.3, ry=1.5, rz=.2)), (2.9, K(sx=-20, pz=0, rx=-.28, ry=1.0, rz=.1, lx=.2, ly=1.3)), (3.2, K(hy=-14)), (3.32, K(hy=82, hz=22, sy=10), 'o'), (3.7, {**KNEEL, **K(sx=16, rx=-.25, ry=.5, rz=.06, lx=.25, ly=.5, lz=.06)}, 'i'), (4.2, PRONE)]
    E['wire2'] = (A, B, [(.55, 'gurgle'), (1.4, 'gurgle'), (2.0, 'crack'), (3.32, 'crack'), (4.15, 'thud')])
    A = A[:4] + st(.8, 1.7) + [(1.9, K(pry=0, px=0, py=-.16, ry=1.18, ly=1.18, prx=6, sx=6, fl=(.12, 0, .30, -5)))] + [(2.2 + i * .28, K(rz=.34 - .05 * i + .09 * (-1) ** i, lz=.34 - .05 * i - .09 * (-1) ** i, sy=12 * (-1) ** i, sx=4 - 4 * i)) for i in range(5)] + [(3.6, K(rz=-.10, lz=-.10, sx=-20, prx=-14, sy=0, pz=-.10, fr=(-.16, 0, -.36, 20)), 'o'), (4.2, K(sx=-4)), (5.0, ST)]
    B = B[:3] + sv(.8, 1.7) + [(1.9, {**KNEEL, **K(pry=0, px=0, sx=-10, hx=-20, rx=-.10, ry=1.10, rz=.14, lx=.10, ly=1.10, lz=.14)})] + [(2.2 + i * .28, K(sy=8 * (-1) ** i, hz=8 * (-1) ** i, ry=1.08 - .14 * i, ly=1.08 - .12 * i, rx=-.1 - .04 * i, lx=.1 + .04 * i)) for i in range(5)] + [(3.55, K(hx=-30, sx=-12)), (3.75, K(sx=4, sy=0), 'o'), (4.2, K(sx=6)), (4.75, PRONE)]
    E['wire3'] = (A, B, [(.55, 'gurgle'), (1.2, 'gurgle'), (1.9, 'knees'), (2.2, 'saw'), (2.5, 'saw'), (2.8, 'spray'), (3.1, 'saw'), (3.55, 'cut:head'), (3.6, 'fountain'), (4.7, 'thud')])
    # --- голые руки ---
    HD = K(rx=-.13, ry=1.62, rz=D + .02, rg=(0, .2, 1), lx=.13, ly=1.58, lz=D + .02, lg=(0, .2, 1), rp=(-1, -.2, 0), lp=(1, -.2, 0), rc=.6, lc=.6, sx=4, hx=4)
    A = [(0, ST), (.30, HD, 's'), (.62, K(sy=-22, pry=-6)), (.76, K(sy=36, pry=10, rx=.12, lx=-.12, rz=D + .06, lz=D - .02), 'o'), (1.05, K()), (1.7, ST)]
    B = [(0, V), (.32, {**CLAW, **K(prx=-4, sx=-6, hx=-6)}, 'l'), (.62, K(hy=-16)), (.76, K(hy=84, hz=20, sy=12), 'o'), (1.15, {**KNEEL, **K(sx=16, rx=-.25, ry=.5, rz=.06, lx=.25, ly=.5, lz=.06)}, 'i'), (1.65, PRONE)]
    E['fists1'] = (A, B, [(.30, 'gurgle'), (.77, 'crack'), (1.6, 'thud')])
    KN = K(ry=1.08, ly=1.06, rz=D - .12, lz=D - .12); KH = K(fr=(-.06, .78, .46, 0), kr=(-.1, .6, 1), frp=30, sx=22, prx=-8, ry=1.16, ly=1.14, rz=.40, lz=.40, hx=10)
    A = [(0, ST), (.24, K(fr=(-.06, .55, .52, 0), frp=-20, prx=-12, kr=(-.2, 1, .4)), 'o'), (.45, {**ST, **HD, **K(ry=1.30, ly=1.28)}, 's'), (.85, KN), (1.10, K(rz=D, lz=D)), (1.26, KH, 'o'), (1.50, {**ST, **HD, **KN}), (1.80, K(rz=D, lz=D)), (1.94, KH, 'o'), (2.3, {**ST, **K(ry=1.15, ly=1.12, rz=.42, lz=.40)}), (3.0, ST)]
    B = [(0, V), (.24, K(), 'l'), (.55, {**KNEEL, **K(hx=-24, sx=-12, rx=-.30, ry=.9, rz=.2, lx=.30, ly=.9, lz=.2, jaw=20)}, 'o'), (1.10, K(sx=8, hx=0)), (1.27, K(hx=-44, sx=-16), 'o'), (1.60, K(hx=-6, sx=6)), (1.94, K()), (2.02, K(hx=-52, sx=-22, hz=16), 'o'), (2.75, {**PRONE, **K(hy=30)})]
    E['fists2'] = (A, B, [(.25, 'crack'), (1.27, 'crack'), (1.95, 'crack'), (1.97, 'spray'), (2.7, 'thud')])
    GD = K(rx=-.15, ry=1.52, rz=D + .06, rg=(.3, 0, 1), lx=.15, ly=1.52, lz=D + .06, lg=(-.3, 0, 1), rp=(-1, -.2, 0), lp=(1, -.2, 0), rc=1., lc=1.); ST1 = lambda t, h: [(t - .30, {**ST, **K(fr=(-.05, .74, .52, 0), kr=(-.1, 1, .7), frp=0, prx=-12, sx=16, hx=26, rx=-.42, ry=1.25, rz=.05, lx=.45, ly=1.25, lz=.1)}, 'i'), (t, K(fr=(-.05, .10, .80, 0), prx=8, sx=22, py=-.12), 'o'), (t + .15, K())]
    A = [(0, ST), (.28, GD, 's'), (.6, K(sx=-10, prx=-8, rz=D - .06, lz=D - .06, ry=1.58, ly=1.58)), (1.0, K(pry=9)), (1.4, K(pry=-9)), (1.8, K(pry=8)), (2.1, {**ST, **GD, **K(ry=1.0, ly=1.0, sx=22, py=-.12)}, 's'), (2.45, {**ST, **K(hx=22)})] + ST1(3.0, 0) + ST1(3.65, 0) + [(4.3, ST)]
    B = [(0, V), (.32, {**CLAW, **K(prx=-8, sx=-14, hx=-18, jaw=22)}, 'l'), (1.0, K(pry=9, fr=(-.18, .12, .1, 10))), (1.4, K(pry=-9, fr=(-.16, 0, .05, 10), fl=(.2, .14, .16, -10))), (1.8, K(pry=8)), (2.1, {**KNEEL, **K(pry=0, hx=10, sx=8, rx=-.28, ry=.6, rz=.12, lx=.28, ly=.6, lz=.12)}), (2.55, PRONE, 'i'), (3.0, K()), (3.06, K(hx=8, hy=24), 'o'), (3.4, K(hx=0)), (3.65, K()), (3.72, K(hx=10, hy=36), 'o'), (4.0, K())]
    E['fists3'] = (A, B, [(.5, 'gurgle'), (1.3, 'gurgle'), (2.5, 'thud'), (3.0, 'crack'), (3.02, 'spray'), (3.65, 'smash')])
    # --- пистолет ---
    AIM = K(rx=-.06, ry=1.52, rz=.58, rg=(0, 1, .05), lx=.02, ly=1.46, lz=.54, lg=(0, 1, 0), lc=1., rp=(-.7, -.8, 0), lp=(.8, -.7, 0), prx=2, sx=6, hx=-4, sy=6)
    A = [(0, ST), (.35, {**AIM, **K(rz=.30, ry=1.60, lz=.28, pz=.02)}, 's'), (.70, K(), 'l'), (.76, K(rz=.24, ry=1.68, rg=(0, .8, -.5), sx=0), 'o'), (1.1, K(rz=.30, ry=1.60, rg=(0, 1, .05))), (1.8, ST)]
    B = [(0, V), (.35, K(sx=-4, hx=6)), (.71, K(), 'l'), (.78, K(hx=36, sx=18, py=-.05), 'o'), (1.15, {**KNEEL, **K(hx=30, sx=26, rx=-.26, ry=.6, rz=.1, lx=.26, ly=.6, lz=.1)}, 'i'), (1.6, PRONE)]
    E['pistol1'] = (A, B, [(.71, 'shot'), (.72, 'smash'), (1.55, 'thud')])
    return E


def make(name):
    def f(B):
        rig = Rig(B.J); H = B.H / 1.8; out = []; ex = executions()
        if name == 'hero':
            out += loops(rig, [('walk', '35_01', 0, None, {}), ('run', '35_17', 0, None, K(tmin=.5, tmax=.9, curl=.8, vmin=2.)), ('sneak', '77_14', 0, 12, K(tmin=.8, tmax=2.2)), ('idle', '40_10', 0, 14, K(tmin=2.5, tmax=4.5, travel=False))])
            out.append(key(rig, H, 'crouch', [(0, LOW), (3.2, LOW)], breathe=3.2)); out.append(key(rig, H, 'ready', [(0, ST), (2.4, ST)], breathe=2.4))
            HW = {**ST, **K(py=-.04, prx=-3, sx=-4, hx=2, hy=38, rx=-.30, ry=.98, rz=-.02, lx=.32, ly=1.0, lz=-.06, rg=(0, 0, 0), lg=(0, 0, 0), fr=(-.15, 0, .06, 20), fl=(.15, 0, .08, -20))}; out.append(key(rig, H, 'hide', [(0, HW), (1.6, K(hy=-30)), (3.2, HW)], breathe=1.6))
            out.append(key(rig, H, 'stab', [(0, ST), (.14, K(rx=-.36, ry=1.25, rz=-.02, rg=(.1, .1, 1), sy=-26), 'i'), (.27, K(rx=-.06, ry=1.36, rz=.66, rg=(.1, .1, 1), sy=26, sx=16, pz=.16, py=-.09, fl=(.12, 0, .34, -5)), 'o'), (.42, K()), (.68, ST)]))
            out.append(key(rig, H, 'slash', [(0, ST), (.16, K(rx=.22, ry=1.58, rz=.22, rg=(.8, .6, .2), rp=(-1, .2, .4), sy=24), 'i'), (.32, K(rx=-.52, ry=1.18, rz=.42, rg=(-.6, .3, .8), sy=-28, sx=14, pz=.10, fl=(.12, 0, .28, -5)), 'o'), (.46, K()), (.72, ST)]))
            UP2 = K(rx=-.34, ry=1.80, rz=-.10, rg=(-.2, .4, -1), lx=-.06, ly=1.62, lz=.08, lc=1., sy=-20, sx=-8, rp=(-1, .2, -.2)); out.append(key(rig, H, 'swing', [(0, ST), (.26, UP2, 'i'), (.42, K(rx=.02, ry=1.18, rz=.56, rg=(.4, .1, 1), lx=.12, ly=1.08, lz=.42, sy=24, sx=26, prx=12, pz=.16, py=-.11, fl=(.12, 0, .34, -5)), 'o'), (.60, K()), (.95, ST)]))
            out.append(key(rig, H, 'jab', [(0, ST), (.10, K(sy=14, lz=.10, lx=.24, ly=1.30), 'i'), (.20, K(lx=.02, ly=1.52, lz=.68, sy=-28, pry=-8, sx=8, pz=.12, fl=(.10, 0, .32, -5), rx=-.16, ry=1.42, rz=.16), 'o'), (.32, K()), (.55, ST)]))
            out.append(key(rig, H, 'hook', [(0, ST), (.16, K(rx=-.50, ry=1.32, rz=-.05, sy=-38, pry=-10, rp=(-1, .4, -.4), py=-.05), 'i'), (.29, K(rx=.10, ry=1.50, rz=.56, rp=(-1, .5, .3), sy=38, pry=14, sx=10, pz=.14, fr=(-.12, .03, -.12, 25), frp=25, fl=(.12, 0, .26, -5), lx=.18, ly=1.42, lz=.12), 'o'), (.44, K()), (.72, ST)]))
            out.append(key(rig, H, 'parry', [(0, ST), (.07, K(lx=.02, ly=1.62, lz=.34, lp=(1, -.3, .4), rx=-.08, ry=1.50, rz=.30, rg=(.8, .6, .1), sy=-14, sx=-6, prx=-4, py=-.06, hx=10), 'o'), (.30, K()), (.40, K(lx=.42, ly=1.42, lz=.44, rx=-.36, ry=1.30, rz=.10, sy=26, pz=.06), 'o'), (.62, ST)]))
            out.append(key(rig, H, 'throw', [(0, ST), (.22, K(rx=-.36, ry=1.72, rz=-.22, sy=-30, sx=-8, rg=(0, .5, -1)), 'i'), (.36, K(rx=-.10, ry=1.62, rz=.60, sy=24, sx=14, rg=(0, .3, 1)), 'o'), (.8, ST)]))
            AIM = K(rx=-.10, ry=1.50, rz=.58, rg=(0, 1, .02), lx=-.02, ly=1.44, lz=.53, lg=(0, 1, 0), lc=1., rp=(-.7, -.8, 0), lp=(.8, -.7, 0), prx=2, sx=6, hx=-6, sy=6); out.append(key(rig, H, 'aim', [(0, {**ST, **AIM}), (2.4, K())], breathe=2.4)); out.append(key(rig, H, 'shoot', [(0, {**ST, **AIM}), (.05, K(rz=.50, ry=1.56, rg=(0, 1, -.35), lz=.46, sx=0), 'o'), (.28, AIM)]))
            out.append(key(rig, H, 'hurt', [(0, ST), (.08, K(sx=-14, hx=-16, sy=16, pz=-.10, py=-.08, rx=-.42, ry=1.15), 'o'), (.45, ST)])); out.append(key(rig, H, 'grab', [(0, ST), (.3, K(rx=-.14, ry=.95, rz=.5, sx=22, prx=14)), (.7, ST)])); out.append(key(rig, H, 'inject', [(0, ST), (.4, K(rx=.16, ry=1.18, rz=.30, rg=(1, -.2, 0), lx=.26, ly=1.10, lz=.32, hx=16)), (.9, K(rx=.18, ry=1.16)), (1.3, ST)]))
            out.append(key(rig, H, 'death', [(0, ST), (.12, K(sx=-18, hx=-24, py=-.08, pz=-.08), 'o'), (.6, {**KNEEL, **K(sx=16, hx=18, rx=-.06, ry=.85, rz=.18, lx=.08, ly=.85, lz=.18)}, 'i'), (1.0, K(prx=12, sx=22)), (1.5, PRONE)]))
            out.append(key(rig, H, 'lift', [(0, {**LOW, **K(py=-.2)}), (.5, {**LOW, **K(rx=-.2, ry=.62, rz=.45, lx=.2, ly=.62, lz=.45, py=-.40, sx=34)}), (1.4, {**ST, **K(rx=-.2, ry=1.5, rz=.4, lx=.2, ly=1.5, lz=.4)})]))
            for k, (a, b, e) in ex.items(): out.append(key(rig, H, 'exec_' + k, a))
        else:
            wk = {'orderly': ('17_08', 0, None, K(tmin=.9, tmax=1.6)), 'hunter': ('07_04', 0, None, K(tmin=.9, tmax=1.6)), 'runner': ('91_16', 0, None, K(tmin=.8, tmax=1.8)), 'director': ('17_08', 0, None, K(tmin=.9, tmax=1.6))}[name]
            rn = {'orderly': '16_35', 'hunter': '35_17', 'runner': '09_01', 'director': '35_17'}[name]
            out += loops(rig, [('walk', *wk), ('run', rn, 0, 12 if rn == '77_10' else None, K(tmin=.45, tmax=1.1, curl=.9, vmin=2.)), ('idle', '77_01' if name != 'runner' else '40_10', 0, 14, K(tmin=2.5, tmax=4.5, travel=False))]); out.append(mocap(rig, 'search', '77_04', 1, 6.5)); FS = {**ST, **K(ry=1.18, ly=1.2, lc=1.)}; out.append(key(rig, H, 'ready', [(0, FS), (2, FS)], breathe=2.))
            U = K(rx=-.36, ry=1.86, rz=-.08, rg=(-.2, .5, -1), sy=-28, sx=-10, rp=(-1, .2, -.2), pz=-.06); out.append(key(rig, H, 'attack1', [(0, FS), (.42, U, 'h'), (.58, K(rx=.05, ry=1.10, rz=.62, rg=(.3, -.1, 1), sy=28, sx=30, prx=14, pz=.20, py=-.12, fl=(.12, 0, .42, -5), ly=1.0, lx=.4, lz=-.05), 'o'), (.85, K()), (1.25, FS)]))
            out.append(key(rig, H, 'attack2', [(0, FS), (.36, K(rx=-.66, ry=1.36, rz=-.10, rg=(-1, .3, -.2), sy=-42, pry=-14, rp=(-.6, .1, -1)), 'i'), (.52, K(rx=.30, ry=1.34, rz=.46, rg=(1, .1, .5), sy=40, pry=16, sx=12, pz=.18, py=-.08, fl=(.12, 0, .38, -5)), 'o'), (.75, K()), (1.1, FS)]))
            out.append(key(rig, H, 'hurt', [(0, FS), (.07, K(sx=-18, hx=-22, sy=20, pz=-.12, py=-.07, rx=-.46, ry=1.2, lx=.4, ly=1.3), 'o'), (.5, FS)])); out.append(key(rig, H, 'stagger', [(0, FS), (.10, K(sx=26, hx=24, sy=-14, py=-.14, pz=-.10, rx=-.14, ry=1.5, rz=.2, lx=.12, ly=1.5, lz=.2), 'o'), (.9, K(sx=30, sy=10, px=.05)), (1.6, FS)]))
            out.append(key(rig, H, 'death1', [(0, FS), (.10, K(sx=-24, hx=-30, pz=-.14, py=-.06, rx=-.5, ry=1.4, lx=.5, ly=1.45), 'o'), (.35, K(prx=-24, py=-.24, pz=-.30, fl=(.14, .06, .34, -5)), 'i'), (.75, SUPINE, 'o'), (.85, K(py=-.84), 's'), (1.0, SUPINE)])); out.append(key(rig, H, 'death2', [(0, FS), (.10, K(sx=22, hx=24, py=-.08), 'o'), (.5, {**KNEEL, **K(sx=20, hx=24, rx=-.1, ry=.95, rz=.18, lx=.1, ly=.92, lz=.18)}, 'i'), (.9, K(prx=14, sx=26)), (1.35, PRONE)]))
            out.append(key(rig, H, 'corpse', [(0, PRONE), (.1, PRONE)])); out.append(key(rig, H, 'corpse2', [(0, SUPINE), (.1, SUPINE)])); SIT = {**PRONE, **K(py=-.84, pz=0, prx=-14, pry=0, sx=16, sy=0, sz=8, hx=24, hy=14, hz=10, fr=(-.24, 0, .78, 25), fl=(.20, 0, .82, -25), frp=-10, flp=-10, kr=(-.3, 1, .2), kl=(.3, 1, .2), rx=-.42, ry=.05, rz=.10, lx=.36, ly=.06, lz=.22)}; out.append(key(rig, H, 'sit', [(0, SIT), (.1, SIT)])); HNG = {**BASE, **K(py=.05, hx=34, hz=12, sx=6, rx=-.20, ry=.86, rz=.04, lx=.20, ly=.86, lz=.04, fr=(-.09, .03, 0, 15), fl=(.09, .03, 0, -15), frp=50, flp=50)}; out.append(key(rig, H, 'hang', [(0, HNG), (1.7, K(prz=1.5, pry=4)), (3.4, HNG)]))
            if name == 'director': out.append(key(rig, H, 'bow', [(0, ST), (.8, K(prx=26, sx=30, hx=10, rx=.06, ry=1.02, rz=.34, lx=.62, ly=1.2, lz=-.1)), (1.6, K()), (2.4, ST)])); out.append(key(rig, H, 'kneel', [(0, FS), (.4, {**KNEEL, **K(sx=14, hx=14, rx=-.3, ry=.7, rz=.15, lx=.12, ly=1.0, lz=.2)}), (3., K(sx=18))]))
            for k, (a, b, e) in ex.items(): out.append(key(rig, H, 'die_' + k, b))
        from kimodo_set import apply; out = apply(name, rig, H, out); meta(name)
        return out
    return f


def data_lua(path):
    o = ['-- создано tools/anims.py: события парных казней и скорости ходьбы', 'return {', f'  D = {D},', '  exec = {']
    for k, (a, b, e) in executions().items(): o.append(f"    {k} = {{ len = {a[-1][0]}, ev = {{ " + ', '.join(f"{{{t}, '{n}'}}" for t, n in e) + ' } },')
    o.append('  },'); S = {}; Z = {}
    for n in ('hero', 'orderly', 'hunter', 'runner', 'director'): m = json.load(open(f'{KMO}/../meta/{n}.json')); S[n] = m['speed']; Z.update(m['root'])
    o.append('  speed = { ' + ', '.join(f'{n} = {{ ' + ', '.join(f'{k} = {v:.3f}' for k, v in s.items() if k != 'idle') + ' }' for n, s in S.items()) + ' },'); o.append('  root = {')
    for k, r in Z.items(): o.append(f"    {k} = {{ dt = {r['dt']:.5f}, top = {r['top']}, " + (f"kick = {r['kick']}, " if 'kick' in r else '') + 'z = { ' + ', '.join(str(v) for v in r['z']) + ' } },')
    open(path, 'w').write('\n'.join(o + ['  },', '}']) + '\n')
