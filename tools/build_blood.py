#!/usr/bin/env python3
"""python3 tools/build_blood.py <папка игры> — картинки крови: пятна на землю (цвет, рельеф, блеск), капли и брызги для частиц, брызги на «стекле» экрана."""
import os
import sys

import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter, map_coordinates, zoom


def fbm(n, f, oct_, rng):
    r = np.zeros((n, n)); a = 1.
    for _ in range(oct_):
        g = rng.standard_normal((f + 3, f + 3)); r += a * zoom(g, n / f, order=3)[:n, :n]; a *= .5; f *= 2
    return r / np.abs(r).max()


def drop(T, x, y, r, ang=0., k=1., tail=0., h=1.):
    """Капля: эллипс, вытянутый в k раз вдоль ang; tail — хвостик назад."""
    n = len(T); R = r * k * (1 + tail) + 2; x0, x1, y0, y1 = max(0, int(x - R)), min(n, int(x + R) + 1), max(0, int(y - R)), min(n, int(y + R) + 1)
    if x0 >= x1 or y0 >= y1:
        return
    Y, X = np.mgrid[y0:y1, x0:x1]; u = (X - x) * np.cos(ang) + (Y - y) * np.sin(ang); v = -(X - x) * np.sin(ang) + (Y - y) * np.cos(ang)
    w = np.where(u < 0, 1 / (1 + tail), 1.); q = (u * w / (r * k)) ** 2 + (v / (r * (np.where(u < 0, np.clip(1 + u / (r * k * (1 + tail)), 0, 1) ** .7, 1) + 1e-3))) ** 2
    t = T[y0:y1, x0:x1]; np.maximum(t, np.sqrt(np.clip(1 - q, 0, 1)) * h, out=t)


def splat(n, rng, core=.17, sats=130, rays=20, side=None):
    T = np.zeros((n, n)); c = n / 2; th = np.linspace(0, 2 * np.pi, 720); w = sum(rng.normal(0, .32 / k ** .75) * np.cos(k * th + rng.uniform(0, 6.28)) for k in range(1, 15))
    Y, X = np.mgrid[:n, :n]; a = np.arctan2(Y - c, X - c) % (2 * np.pi); d = np.hypot(X - c, Y - c); R = np.interp(a, th, np.clip(1 + w * .55, .45, 1.9)) * core * n
    if core:
        T = np.maximum(T, np.clip(1 - d / R, 0, 1) ** .45)
    A = lambda: rng.uniform(0, 6.283) if side is None else rng.normal(side, .42)
    for _ in range(rays):          # выбросы: дорожка сужается и кончается каплей
        t = A(); r0 = core * n * .7; L = r0 + n * rng.uniform(.04, .27) * (1 if side is None else 1.35); b = rng.uniform(.004, .013) * n
        for s in np.linspace(0, 1, 46):
            q = r0 + (L - r0) * s; drop(T, c + np.cos(t) * q, c + np.sin(t) * q, b * (1 - s * .75), t, 1.6, 0, .55 * (1 - s * .5))
        drop(T, c + np.cos(t) * L, c + np.sin(t) * L, b * rng.uniform(.9, 1.7), t, rng.uniform(1, 1.8), .5, .8)
    for _ in range(sats):          # брызги: дальше — мельче
        t = A(); q = n * (core * .9 + abs(rng.normal(0, .16)) * (1 if side is None else 1.25)); r = n * rng.uniform(.0018, .012) * (1.2 - min(q / n, .5) * 1.6) * (2.2 if rng.random() < .07 else 1); x, y = c + np.cos(t) * q, c + np.sin(t) * q
        if 6 < x < n - 6 and 6 < y < n - 6 and r > .7:
            drop(T, x, y, r, t, rng.uniform(1, 2.4), rng.uniform(0, 1.5), .75)
    dx, dy = fbm(n, 9, 4, rng) * n * .012, fbm(n, 9, 4, rng) * n * .012; T = map_coordinates(T, [Y + dy, X + dx], order=1)        # живой край
    return T * np.clip((n / 2 - np.maximum(np.abs(X - c), np.abs(Y - c))) / (n * .03), 0, 1)


def colour(T, rng):
    n = len(T); S = gaussian_filter(T, n * .0018); thick = np.clip(gaussian_filter(T, n * .010) * 1.35, 0, 1); al = np.clip((S - .10) / .16, 0, 1); al = al * al * (3 - 2 * al); rim = np.clip(1 - np.abs(S - .34) / .2, 0, 1)
    C = np.array([.50, .012, .010]) * (1 - thick[..., None]) + np.array([.150, .0015, .004]) * thick[..., None]; C *= (1 + .16 * fbm(n, 24, 4, rng))[..., None] * (1 - .28 * rim)[..., None]
    lin = np.clip(C, 0, 1); s = np.where(lin < .0031308, lin * 12.92, 1.055 * lin ** (1 / 2.4) - .055); return np.dstack([s, al * (.80 + .20 * thick)]), S, al


def save(a, p):
    Image.fromarray((np.clip(a, 0, 1) * 255 + .5).astype("u1")).save(p, optimize=True)


def main(out):
    d = os.path.join(out, "assets", "blood"); u = os.path.join(out, "ui"); os.makedirs(d, exist_ok=True); rng = np.random.default_rng(11); n = 512
    kinds = [dict(core=.19, sats=150, rays=22), dict(core=.15, sats=210, rays=30), dict(core=.24, sats=80, rays=12), dict(core=.05, sats=170, rays=9), dict(core=.09, sats=150, rays=16, side=0.), dict(core=.0, sats=60, rays=0), dict(core=.30, sats=46, rays=7)]
    for i, k in enumerate(kinds):
        T = splat(n * 2, rng, **k); C, S, al = colour(T, rng); C = np.dstack([gaussian_filter(C[..., j], .8)[::2, ::2] for j in range(4)]); S = gaussian_filter(np.sqrt(np.clip(S, 0, 1)), 2.6)[::2, ::2]; gy, gx = np.gradient(S * 9); N = np.dstack([-gx, gy, np.ones_like(gx)]); N /= np.linalg.norm(N, axis=2, keepdims=True)
        save(C, f"{d}/splat{i + 1}.png"); Image.fromarray(((N * .5 + .5) * 255).astype("u1")).save(f"{d}/splat{i + 1}_n.jpg", quality=92)
    # частицы: рваная струйка и тонкая взвесь
    m = 256; T = np.zeros((m, m)); drop(T, 118, 128, 30, 0, 1.9, .7)
    for _ in range(26):
        drop(T, rng.uniform(40, 226), 128 + rng.normal(0, 24), rng.uniform(2, 8), 0, rng.uniform(1, 2.6), .5, .8)
    Y, X = np.mgrid[:m, :m]; T = map_coordinates(T, [Y + fbm(m, 7, 4, rng) * 9, X + fbm(m, 7, 4, rng) * 9], order=1); C, _, _ = colour(T, rng); C[..., :3] = np.clip(C[..., :3] * 1.1, 0, 1); save(C[::2, ::2], f"{u}/p_blood.png")
    q = np.clip(1 - np.hypot(X - 128, Y - 128) / 122, 0, 1); a = q ** 1.2 * np.clip(.55 + .75 * fbm(m, 6, 5, rng), 0, 1); save(np.dstack([np.full((m, m), .50), np.full((m, m), .035), np.full((m, m), .035), a * .8])[::2, ::2], f"{u}/p_bloodmist.png")
    # экран: капли по краям, стёкшие вниз
    w, h = 1280, 720; T = np.zeros((w, w))
    for _ in range(300):
        s = rng.integers(4); e = abs(rng.normal(0, .085)); x, y = (e if s == 0 else 1 - e if s == 1 else rng.random()), (e * 1.4 if s == 2 else 1 - e * 1.4 if s == 3 else rng.random()); r = rng.uniform(1.5, 9) * (3.0 if rng.random() < .08 else 1); X0, Y0 = x * w, y * h
        t = np.arctan2(Y0 - h / 2, X0 - w / 2); drop(T, X0, Y0, r, t, rng.uniform(1, 1.7), .3)
        if r > 9:
            L = rng.uniform(20, 120)
            for z in np.linspace(0, 1, 60):
                drop(T, X0 + np.sin(z * 5 + X0) * 1.6, Y0 + z * L, r * (.34 - .16 * z), 0, 1, 0, .6)
            drop(T, X0, Y0 + L, r * .3, 1.57, 1.4, .8, .8)
    Y, X = np.mgrid[:w, :w]; T = map_coordinates(T, [Y + fbm(w, 30, 3, rng) * 5, X + fbm(w, 30, 3, rng) * 5], order=1); C, _, _ = colour(T, rng); C = C[:h]; v = np.clip(np.hypot((X[:h] / w - .5) * 1.7, (Y[:h] / h - .5) * 1.7) - .62, 0, 1) * .75; a = C[..., 3] * .9
    base = np.array([.34, .01, .01]); A = a + v * (1 - a); C[..., :3] = (C[..., :3] * a[..., None] + base * (v * (1 - a))[..., None]) / np.maximum(A, 1e-4)[..., None]; C[..., 3] = A; save(C, f"{u}/blood_screen.png")
    print("готово", sorted(os.listdir(d)))


if __name__ == "__main__":
    main(sys.argv[1])
