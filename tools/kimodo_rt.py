"""Движения NVIDIA Kimodo (SOMA, 30 суставов, Т-поза) → скелет игры."""
import os, re, sys
import numpy as np
from motion import *
KM = os.environ.get('KIMODO', '/tmp/claude-0/s/801366856958/scratchpad/km/out')
NM = 'Hips Spine1 Spine2 Chest Neck1 Neck2 Head Jaw LeftEye RightEye LeftShoulder LeftArm LeftForeArm LeftHand LeftHandThumbEnd LeftHandMiddleEnd RightShoulder RightArm RightForeArm RightHand RightHandThumbEnd RightHandMiddleEnd LeftLeg LeftShin LeftFoot LeftToeBase RightLeg RightShin RightFoot RightToeBase'.split()
PA = [-1, 0, 1, 2, 3, 4, 5, 6, 6, 6, 3, 10, 11, 12, 13, 13, 3, 16, 17, 18, 19, 19, 0, 22, 23, 24, 0, 26, 27, 28]
IX = {n: i for i, n in enumerate(NM)}
MAP = {'pelvis': 'Hips', 'spine1': 'Spine1', 'spine2': 'Spine2', 'spine3': 'Chest', 'neck': 'Neck1', 'head': 'Head'}
for s, U in (('l', 'Left'), ('r', 'Right')): MAP.update({f'clav_{s}': U + 'Shoulder', f'upperarm_{s}': U + 'Arm', f'forearm_{s}': U + 'ForeArm', f'hand_{s}': U + 'Hand', f'thigh_{s}': U + 'Leg', f'calf_{s}': U + 'Shin', f'foot_{s}': U + 'Foot', f'toe_{s}': U + 'ToeBase'})
RD = {'Arm': (1, 0, 0), 'ForeArm': (1, 0, 0), 'Leg': (0, -.432, -.008), 'Shin': (0, -.4215, -.0348)}   # направления костей в Т-позе (левая сторона)


def q2m(q):
    x, y, z, w = np.moveaxis(q / np.linalg.norm(q, axis=-1, keepdims=True), -1, 0)
    return np.stack([1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w), 2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w), 2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)], -1).reshape(q.shape[:-1] + (3, 3))
def load(name):
    d = f'{KM}/{name}'; X = np.fromfile(d + '/root_positions.f32', '<f4').reshape(-1, 3).astype(float); L = q2m(np.fromfile(d + '/local_rotations_xyzw.f32', '<f4').reshape(len(X), 30, 4).astype(float)); G = L.copy()
    for j in range(1, 30): G[:, j] = G[:, PA[j]] @ L[:, j]
    return G, X
def retarget_km(rig, name, a=0, b=None, fps=30, curl=.45, mirror=False):
    G, X = load(name); J = rig.J; A = {}
    if mirror:
        M = np.diag([-1., 1, 1]); sw = [IX[n.replace('Left', '#').replace('Right', 'Left').replace('#', 'Right')] for n in NM]; G = M @ G[:, sw] @ M; X = X * [-1, 1, 1]
    for s in 'lr':
        sg = 1 if s == 'l' else -1
        for bn, c, k in (('upperarm', 'forearm', 'Arm'), ('forearm', 'hand', 'ForeArm'), ('thigh', 'calf', 'Leg'), ('calf', 'foot', 'Shin')): A[f'{bn}_{s}'] = align(J[BI[f'{c}_{s}']] - J[BI[f'{bn}_{s}']], np.array(RD[k], float) * [sg if k in ('Arm', 'ForeArm') else 1, 1, 1])
        f0, g0, pn = rig.hand[s]; A[f'hand_{s}'] = frame([sg, 0, 0], [0, 0, 1]) @ frame(f0, g0).T
    k = (rig.len['l'][2] + rig.len['l'][3]) / .8556; n0 = int(a * 30); n1 = len(X) if b is None else min(int(b * 30) + 1, len(X)); R = []
    for f in range(n0, n1):
        g = np.tile(np.eye(3), (len(BONES), 1, 1))
        for i, bn in enumerate(BONES):
            if bn in MAP: g[i] = G[f, IX[MAP[bn]]] @ A.get(bn, np.eye(3))
            elif PI[i] >= 0: g[i] = g[PI[i]]
        for s in 'lr': rig.fingers(g, s, curl)
        R.append(g)
    return np.array(R), X[n0:n1] * k, 1 / 30


def sheet(names, out, n=16):
    """раскадровка: вид сбоку (по ходу) для выбора отрезков"""
    from PIL import Image, ImageDraw
    OF = np.array(eval(open('/home/user/localai-org/kimodo.cpp/src/skeleton.hpp').read().split('soma30_offsets{{')[1].split('}};')[0].replace('{', '(').replace('}', ')').replace('F', '').join('[]'))); W = 100; im = Image.new('RGB', (W * n + 130, 150 * len(names)), 'white'); d = ImageDraw.Draw(im)
    for r, nm in enumerate(names):
        G, X = load(nm); P = np.zeros((len(X), 30, 3)); P[:, 0] = X
        for j in range(1, 30): P[:, j] = P[:, PA[j]] + np.einsum('nij,j->ni', G[:, PA[j]], OF[j])
        D = X[-1] - X[0]; u = D * [1, 0, 1]; u = u / np.linalg.norm(u) if np.linalg.norm(u) > .8 else np.array([0, 0, 1.]); y0 = r * 150 + 135; d.text((4, r * 150 + 5), f'{nm}\n{len(X) / 30:.1f}c\n{np.linalg.norm(D):.1f}m', 'black')
        for c, f in enumerate(np.linspace(0, len(X) - 1, n).astype(int)):
            q = P[f]; h = (q - X[f]) @ u; x = 130 + W * c + 45 + h * 62; y = y0 - q[:, 1] * 62; d.text((130 + W * c + 2, r * 150 + 2), f'{f / 30:.1f} z{(X[f] - X[0]) @ u:.1f}', 'gray'); d.line((130 + W * c, y0, 130 + W * c + W - 6, y0), 'silver')
            for j in range(1, 30):
                if j in (7, 8, 9): continue
                d.line((x[PA[j]], y[PA[j]], x[j], y[j]), 'red' if 'Right' in NM[j] else 'blue' if 'Left' in NM[j] else 'black', 2)
    im.save(out)
if __name__ == '__main__': sheet(sys.argv[2:], sys.argv[1])
