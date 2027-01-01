#!/usr/bin/env python3
"""python3 tools/build_fish.py <папка игры> — косяк рыбы: серебристые рыбки кольцом, одна модель. Игра вращает её вокруг середины."""
import math
import os
import sys

import numpy as np
from PIL import Image, ImageFilter

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from build_models import glb  # noqa: E402
from build_props import join, norm, webp  # noqa: E402


def fish(bend):
    """Рыбка длиной 1 носом к −Z: тело из колец, хвост и плавники — пластинки с двух сторон. bend — изгиб хвоста."""
    t = np.array([0, .03, .09, .18, .30, .44, .58, .72, .84, .92]); h = np.array([.004, .045, .085, .118, .135, .128, .102, .066, .036, .026]); w = np.array([.003, .03, .052, .066, .070, .062, .046, .028, .014, .008])
    side = lambda q: bend * np.maximum(q - .25, 0) ** 2; n = 10; th = np.linspace(0, 2 * math.pi, n + 1); k = len(t)
    P = np.stack([np.sin(th)[None] * w[:, None] + side(t)[:, None], np.cos(th)[None] * h[:, None], np.broadcast_to((t - .5)[:, None], (k, n + 1))], -1)
    N = norm(np.stack([np.sin(th)[None] / w[:, None], np.cos(th)[None] / h[:, None], np.broadcast_to(-np.gradient(h, t)[:, None] * 6, (k, n + 1))], -1))
    U = np.stack([np.broadcast_to(t[:, None], (k, n + 1)), np.broadcast_to(.5 - np.cos(th)[None] * .48, (k, n + 1)) * .8], -1)
    I = np.array([x for i in range(k - 1) for j in range(n) for x in (i * (n + 1) + j, (i + 1) * (n + 1) + j, i * (n + 1) + j + 1, i * (n + 1) + j + 1, (i + 1) * (n + 1) + j, (i + 1) * (n + 1) + j + 1)]).reshape(-1, 3)
    P, N, U = P.reshape(-1, 3), N.reshape(-1, 3), U.reshape(-1, 2)
    f = np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]]); bad = (f * N[I].mean(1)).sum(1) < 0; I[bad] = I[bad][:, ::-1]; L = [(P, N, U, I)]
    def fin(pts):                                                                       # плоский плавник: y и доля длины
        p = np.array([[side(np.array(a)), b, a - .5] for b, a in pts]); uv = np.array([[a % 1, .9] for _, a in pts]); i = np.array([[0, j, j + 1] for j in range(1, len(pts) - 1)])
        for s in (1, -1): L.append((p + [s * .001, 0, 0], np.tile([s * 1., .25, 0], (len(p), 1)), uv, i if s > 0 else i[:, ::-1]))
    fin([(0, .90), (.15, 1.06), (.05, 1.0), (-.05, 1.0), (-.15, 1.06)]); fin([(.13, .36), (.20, .44), (.10, .60)]); fin([(-.10, .62), (-.15, .70), (-.05, .78)])
    return join(L)


def skin():
    W, H = 512, 256; y, x = np.mgrid[0:H, 0:W]; v = y / H / .8; u = x / W; rng = np.random.default_rng(4); back, mid, belly = np.array([52, 74, 78.]), np.array([150, 172, 178.]), np.array([232, 236, 232.])
    k = np.clip((v - .30) / .18, 0, 1)[..., None]; q = np.clip((v - .52) / .25, 0, 1)[..., None]; a = back * (1 - k) + mid * k; a = a * (1 - q) + belly * q
    s = .5 + .5 * np.cos(u * 2 * math.pi * 46 + (np.floor(v * 30) % 2) * math.pi) * np.cos(v * 2 * math.pi * 15); a = a * (.86 + .24 * s[..., None]); a += rng.normal(0, 5, (H, W, 1)); a = np.where((abs(v - .47) < .012)[..., None], a * .7, a)
    a = np.where((u > .15)[..., None] & (u < .162)[..., None], a * .6, a); d = np.hypot((u - .07) * 2, v - .44); a = np.where((d < .05)[..., None], [225, 205, 120], a); a = np.where((d < .03)[..., None], [8, 8, 10], a)
    a = np.where((y > H * .84)[..., None], np.array([120, 132, 128.]) * (.8 + .3 * np.sin(u * 160)[..., None] ** 2), a); return Image.fromarray(np.clip(a, 0, 255).astype("u1")).filter(ImageFilter.GaussianBlur(.6))


def main():
    out = os.path.join(sys.argv[1], "assets", "life", "shoal.glb"); rng = np.random.default_rng(8); L = []
    for i in range(44):
        a = rng.uniform(0, 2 * math.pi); r = rng.uniform(1.5, 3.9); y = rng.normal(0, .62) * (1 - abs(r - 2.7) * .25); s = rng.uniform(.52, .86); P, N, U, I = fish(rng.choice([-1, 1]) * rng.uniform(.05, .28)); yaw = a + math.pi / 2 + rng.normal(0, .10)
        R = np.array([[math.cos(yaw), 0, math.sin(yaw)], [0, 1, 0], [-math.sin(yaw), 0, math.cos(yaw)]]); L.append((P @ R.T * s + [math.sin(a) * r, y, math.cos(a) * r], N @ R.T, U, I))
    glb(out, [[0, *join(L)]], [{"name": "fish", "pbrMetallicRoughness": {"baseColorTexture": {"index": 0}, "metallicFactor": .35, "roughnessFactor": .32}}], [webp(skin(), 88)])
    print("косяк:", sum(len(x[3]) for x in L), "треугольников,", round(os.path.getsize(out) / 1e3), "КБ")


if __name__ == "__main__":
    main()
