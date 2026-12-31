#!/usr/bin/env python3
"""python3 tools/build_props.py <кэш> <папка игры> — гнёзда из прутьев, яйца, перья: модели, которых нет в открытых наборах."""
import io
import math
import os
import sys

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from build_models import glb  # noqa: E402


def norm(v):
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)


def tube(pts, rad, n=6, vs=1.):
    pts = np.asarray(pts, float); d = norm(np.gradient(pts, axis=0)); a = norm(np.cross(d, [.13, 1, .29])); b = np.cross(d, a); th = np.linspace(0, 2 * math.pi, n + 1)
    N = np.cos(th)[None, :, None] * a[:, None] + np.sin(th)[None, :, None] * b[:, None]; P = pts[:, None] + N * np.asarray(rad)[:, None, None]
    s = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(pts, axis=0), axis=1))]); U = np.stack(np.broadcast_arrays(th[None] / (2 * math.pi), s[:, None] * vs), -1)
    I = [x for i in range(len(pts) - 1) for j in range(n) for x in (i * (n + 1) + j, i * (n + 1) + j + 1, (i + 1) * (n + 1) + j, i * (n + 1) + j + 1, (i + 1) * (n + 1) + j + 1, (i + 1) * (n + 1) + j)]
    P, N, U, I = P.reshape(-1, 3), N.reshape(-1, 3), U.reshape(-1, 2), np.array(I).reshape(-1, 3)
    f = np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]]); bad = (f * N[I[:, 0]]).sum(1) < 0; I[bad] = I[bad][:, ::-1]
    return P, N, U, I


def join(L):
    o, I = 0, []
    for x in L:
        I.append(x[3] + o); o += len(x[0])
    return [np.concatenate([x[k] for x in L]) for k in range(3)] + [np.concatenate(I)]


def nest(R, H, count, seed, r0=.05):
    """Чаша из переплетённых прутьев: радиус R, высота борта H."""
    rng = np.random.default_rng(seed); L = []
    for i in range(count):
        q = rng.random(); lay = q ** .8                              # 0 — дно, 1 — борт
        th = rng.uniform(0, 2 * math.pi); ln = rng.uniform(.5, 1.5) / (0.45 + lay); k = 9; t = np.linspace(-ln / 2, ln / 2, k)
        rr = R * (.35 + .65 * lay ** .6) + rng.normal(0, .045 * R); y = H * lay ** 1.5 + rng.normal(0, .05 * H); tilt = rng.normal(0, .22)
        a = th + t; r = rr * (1 + .05 * np.sin(t * 5 + rng.uniform(0, 6)))
        P = np.stack([np.cos(a) * r, y + tilt * t * R * .35 + .02 * R * np.sin(t * 9 + i), np.sin(a) * r], -1)
        if rng.random() < .16:                                       # торчащие концы
            P[-3:] += norm(P[-3:] * [1, 0, 1]) * np.array([.05, .16, .30])[:, None] * R * rng.uniform(.4, 1) + [0, .06 * R, 0]
        w = r0 * rng.uniform(.5, 1.3) * (1 - .55 * np.linspace(0, 1, k) ** 2); L.append(tube(P, w, 5, .6))
    return join(L)


def lining(R, H, seed):
    th, q = np.meshgrid(np.linspace(0, 2 * math.pi, 40), np.linspace(0, 1, 10)); r = R * .93 * (.02 + .98 * q ** .75); y = .05 * H + H * .82 * q ** 2.4
    P = np.stack([np.cos(th) * r, y, np.sin(th) * r], -1); N = np.zeros_like(P); N[..., 1] = 1; N = norm(N - P * [.5, 0, .5] / R * (q[..., None] ** 2)); U = np.stack([P[..., 0], P[..., 2]], -1) / R * 1.6
    I = [x for i in range(9) for j in range(39) for x in (i * 40 + j, (i + 1) * 40 + j, i * 40 + j + 1, i * 40 + j + 1, (i + 1) * 40 + j, (i + 1) * 40 + j + 1)]
    P, N, I = P.reshape(-1, 3), N.reshape(-1, 3), np.array(I).reshape(-1, 3); f = np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]]); bad = f[:, 1] < 0; I[bad] = I[bad][:, ::-1]
    return P, N, U.reshape(-1, 2), I


def egg(c, s, tilt, yaw):
    th, ph = np.meshgrid(np.linspace(0, 2 * math.pi, 28), np.linspace(0, math.pi, 20)); k = 1 - .16 * np.cos(ph)
    P = np.stack([np.sin(ph) * np.cos(th) * .74 * k, np.cos(ph), np.sin(ph) * np.sin(th) * .74 * k], -1).reshape(-1, 3); N = norm(P / [.74 ** 2, 1, .74 ** 2])
    a, b = math.cos(tilt), math.sin(tilt); R = np.array([[1, 0, 0], [0, a, -b], [0, b, a]]); a, b = math.cos(yaw), math.sin(yaw); R = np.array([[a, 0, b], [0, 1, 0], [-b, 0, a]]) @ R
    I = [x for i in range(19) for j in range(27) for x in (i * 28 + j, i * 28 + j + 1, (i + 1) * 28 + j, i * 28 + j + 1, (i + 1) * 28 + j + 1, (i + 1) * 28 + j)]
    return P @ R.T * s + c, N @ R.T, np.stack([th / (2 * math.pi), ph / math.pi], -1).reshape(-1, 2), np.array(I).reshape(-1, 3)


def webp(im, q=88):
    b = io.BytesIO(); im.save(b, "WEBP", quality=q); return b.getvalue(), "image/webp"


def main():
    cache, game = sys.argv[1:3]; out = os.path.join(game, "assets", "props"); os.makedirs(out, exist_ok=True)
    T = lambda n, k, s=1024: Image.open(os.path.join(cache, "textures", n, k + ".jpg")).convert("RGB").resize((s, s), Image.LANCZOS)
    img = [webp(T("bark_brown_02", "Diffuse", 512)), webp(T("bark_brown_02", "nor_gl", 512), 90), webp(T("withered_grass", "Diffuse", 512)), webp(T("withered_grass", "nor_gl", 512), 90)]
    mat = lambda n, a, b, r, dbl=False: {"name": n, "pbrMetallicRoughness": {"baseColorTexture": {"index": a}, "metallicFactor": 0., "roughnessFactor": r}, "normalTexture": {"index": b}, "doubleSided": dbl}
    for name, R, H, cnt, r0 in (("nest_big", 9., 3.6, 1500, .15), ("nest_small", 2.6, 1.15, 420, .055)):
        glb(os.path.join(out, name + ".glb"), [[0, *nest(R, H, cnt, 3, r0)], [1, *lining(R, H, 4)]], [mat("twigs_bark", 0, 1, .95), mat("lining", 2, 3, 1., True)], img)
    # яйца: крапчатая скорлупа
    rng = np.random.default_rng(2)
    for name, base, spot in (("eggs_dawn", (238, 222, 190), (150, 92, 40)), ("eggs_dusk", (150, 196, 204), (40, 66, 86))):
        S = 512; a = np.ones((S, S, 3)) * np.array(base, float); y, x = np.mgrid[0:S, 0:S]
        for _ in range(420):
            cx, cy = rng.uniform(0, S), rng.uniform(0, S); r = rng.gamma(1.6, 3.2); k = np.clip(1.4 - np.hypot(np.minimum(abs(x - cx), S - abs(x - cx)) * max(math.sin(cy / S * math.pi), .1), y - cy) / r, 0, 1)[..., None] * rng.uniform(.4, .95); a = a * (1 - k) + np.array(spot) * k
        eg = [webp(Image.fromarray(a.astype("u1")), 90)]
        glb(os.path.join(out, name + ".glb"), [[0, *join([egg(np.array([math.cos(q) * 2.3, 1.75, math.sin(q) * 2.3]), 2.05, .45 + .1 * i, q + 1.2) for i, q in enumerate((.3, 2.4, 4.5))])]], [{"name": "shell", "pbrMetallicRoughness": {"baseColorTexture": {"index": 0}, "metallicFactor": 0., "roughnessFactor": .42}}], eg)
        glb(os.path.join(out, name.replace("eggs", "egg") + ".glb"), [[0, *egg(np.array([0, .95, 0]), .95, .12, 0)]], [{"name": "shell", "pbrMetallicRoughness": {"baseColorTexture": {"index": 0}, "metallicFactor": 0., "roughnessFactor": .42}}], eg)
    print({f: round(os.path.getsize(os.path.join(out, f)) / 1e6, 2) for f in sorted(os.listdir(out))})


if __name__ == "__main__":
    main()
