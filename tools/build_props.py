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
    """Чаша из переплетённых прутьев: радиус R, высота борта H. Внутри — плотная подложка, чтобы между прутьями не было просветов."""
    rng = np.random.default_rng(seed); L = [shell(R, H)]
    for i in range(count):
        q = rng.random(); lay = q ** .75                             # 0 — дно, 1 — борт
        out = i % 5 < 3; th = rng.uniform(0, 2 * math.pi); ln = rng.uniform(.55, 1.5) / (0.45 + lay); k = 6 if out else 5; t = np.linspace(-ln / 2, ln / 2, k)
        rr = R * (.35 + .65 * lay ** .6) * (1.03 if out else .93) + rng.normal(0, .035 * R); y = H * lay ** 1.5 + rng.normal(0, .05 * H); tilt = rng.normal(0, .24)
        a = th + t; r = rr * (1 + .05 * np.sin(t * 5 + rng.uniform(0, 6))); bow = rng.uniform(-.03, .05) * R
        P = np.stack([np.cos(a) * r, y + tilt * t * R * .35 + .02 * R * np.sin(t * 9 + i), np.sin(a) * r], -1); P[:, 1] += bow * (1 - (2 * np.linspace(0, 1, k) - 1) ** 2)
        if rng.random() < .22:                                       # торчащие концы
            P[-2:] += norm(P[-2:] * [1, 0, 1]) * np.array([.08, .26])[:, None] * R * rng.uniform(.4, 1.1) + np.array([.02, .09])[:, None] * R * [0, 1, 0]
        w = r0 * rng.uniform(.35, 1.) ** 1.4 * 1.45 * (1 - .6 * np.linspace(0, 1, k) ** 2); L.append(tube(P, w, 4 if w[0] < r0 * .8 else 5, .6))
    return join(L)


def shell(R, H):
    """Подложка из прутьев: наружная стенка чаши."""
    th, q = np.meshgrid(np.linspace(0, 2 * math.pi, 37), np.linspace(0, 1, 8)); r = R * (.33 + .65 * q ** .6) * .97; y = H * q ** 1.5 * .96 - .04 * H * (1 - q)
    P = np.stack([np.cos(th) * r, y, np.sin(th) * r], -1).reshape(-1, 3); N = norm(P * [1, 0, 1] / R + [0, -.25, 0]); U = np.stack([q * H * 1.3 / max(R * .2, .5), th * R * .35], -1).reshape(-1, 2)
    I = np.array([x for i in range(7) for j in range(36) for x in (i * 37 + j, i * 37 + j + 1, (i + 1) * 37 + j, i * 37 + j + 1, (i + 1) * 37 + j + 1, (i + 1) * 37 + j)]).reshape(-1, 3); f = np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]]); bad = (f * N[I[:, 0]]).sum(1) < 0; I[bad] = I[bad][:, ::-1]
    return P, N, U, I


def straw(R, H, count, seed, r0):
    """Сухая трава, свисающая через борт и торчащая из стенок."""
    rng = np.random.default_rng(seed); L = []
    for _ in range(count):
        th = rng.uniform(0, 2 * math.pi); lay = rng.uniform(.45, 1.) ** .6; r = R * (.35 + .65 * lay ** .6) * rng.uniform(.9, 1.04); d = np.array([math.cos(th), 0, math.sin(th)]); s = np.array([-d[2], 0, d[0]]) * rng.normal(0, .8); k = np.linspace(0, 1, 5); ln = (.35 + R * .035) * rng.uniform(.6, 1.5)
        P = d * r + [0, H * lay ** 1.5, 0] + (d * rng.uniform(.3, 1.) + s)[None] * (k * ln)[:, None] + np.stack([k * 0, (k * .5 - k ** 2 * 1.1) * ln, k * 0], -1); L.append(tube(P, r0 * (1 - .8 * k) * rng.uniform(.6, 1.2), 3, 1.))
    return join(L)


def noise2(a, b, seed):
    """Плавный шум, замкнутый по углу a."""
    rng = np.random.default_rng(seed); o = 0.
    for k in range(1, 7):
        o = o + np.sin(a * k + rng.uniform(0, 6.28) + np.sin(b * rng.uniform(.5, 1.6) + rng.uniform(0, 6.28)) * 1.4) * rng.uniform(.4, 1.) / k ** .7
    return o * .32


def tower(H=10.5, seed=7):
    """Старое сухое дерево: комель с корнями, наплывы и борозды на стволе, сучья, на которых лежит гнездо."""
    rng = np.random.default_rng(seed); nr, na = 30, 41; v, th = np.meshgrid(np.linspace(0, 1, nr), np.linspace(0, 2 * math.pi, na), indexing="ij"); y = H * v - 1.2 * (1 - v) ** 3
    R = 1.02 - .52 * v ** .7 + .34 * np.exp(-((v - .97) / .09) ** 2) * .6 + .95 * np.exp(-v * 11); lob = .5 + .5 * np.cos(th * 5 + .8 * np.sin(v * 3)); R = R * (1 + .55 * np.exp(-v * 7.5) * (lob ** 1.6 - .35)) + .13 * noise2(th, v * 7, 3) * (1 - .3 * v) + .065 * np.sin(th * 7 + v * 9 + 1.5 * np.sin(v * 8)) * (.6 + .4 * np.sin(v * 17))
    for c, a0, s in ((.33, 1.2, .10), (.52, 4.0, .12), (.70, 2.6, .09), (.22, 5.2, .08)):
        da = np.angle(np.exp(1j * (th - a0))); R = R + s * np.exp(-(da / .42) ** 2 - ((v - c) / .035) ** 2)                        # наплывы на месте обломанных сучьев
    cx, cz = .62 * np.sin(v * 3.14), .40 * np.sin(v * 6.28); P = np.stack([cx + np.cos(th) * R, y, cz + np.sin(th) * R], -1); du, dv = np.gradient(P, axis=1), np.gradient(P, axis=0); du[:, 0] = du[:, -1] = (P[:, 1] - P[:, -2]) / 2; N = norm(np.cross(dv, du)); N *= np.sign((N * np.stack([np.cos(th), th * 0, np.sin(th)], -1)).sum(-1, keepdims=True) + 1e-9)
    U = np.stack([th / (2 * math.pi) * 3, y * .42], -1); I = np.array([x for i in range(nr - 1) for j in range(na - 1) for x in (i * na + j, i * na + j + 1, (i + 1) * na + j, i * na + j + 1, (i + 1) * na + j + 1, (i + 1) * na + j)]).reshape(-1, 3); P, N, U = P.reshape(-1, 3), N.reshape(-1, 3), U.reshape(-1, 2); f = np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]]); bad = (f * N[I[:, 0]]).sum(1) < 0; I[bad] = I[bad][:, ::-1]; L = [(P, N, U, I)]
    for i in range(6):                                               # корни расползаются по земле
        a = i * 2 * math.pi / 5 + rng.normal(0, .18) + .16; t = np.linspace(0, 1, 9); r = .75 + t * rng.uniform(1.9, 2.9); a = a + np.cumsum(rng.normal(0, .07, 9)); L.append(tube(np.stack([np.cos(a) * r, .85 * (1 - t) ** 2.2 - .12 - .45 * t ** 2 + .07 * np.sin(t * 9 + i), np.sin(a) * r], -1), .36 * (1 - t) ** .7 + .05, 7, .5))
    for i in range(7):                                               # чаша из сучьев под гнездо
        a = i * 2 * math.pi / 7 + rng.normal(0, .12); t = np.linspace(0, 1, 8); r = .35 + 2.15 * t ** .9 * rng.uniform(.88, 1.08); a = a + np.cumsum(rng.normal(0, .05, 8)); L.append(tube(np.stack([np.cos(a) * r, H - 1.9 + 2.35 * t ** 1.25 * rng.uniform(.9, 1.1) + .05 * np.sin(t * 11 + i), np.sin(a) * r], -1), .27 * (1 - .78 * t), 7, .7))
        if i % 2 == 0:
            p = L[-1][0][-16:].mean(0); d = norm(np.array([p[0], .9, p[2]]) + rng.normal(0, .35, 3)); L.append(tube(p - d * .3 + d * np.linspace(0, 1.5, 5)[:, None], .09 * (1 - .8 * np.linspace(0, 1, 5)), 5, 1.))
    for h, a, ln in ((.50, .6, 1.7), (.34, 3.7, 1.1), (.66, 2.2, 1.35), (.42, 5.3, .8)):   # сухие обломанные сучья на стволе
        t = np.linspace(0, 1, 7); d = np.array([math.cos(a), .45, math.sin(a)]); q = d * (.35 + t[:, None] * ln) + [0, H * h, 0]; q[:, 1] += .25 * t ** 2; q[:, [0, 2]] += .09 * np.sin(t[:, None] * 7 + [0, 2]); L.append(tube(q, .17 * (1 - .62 * t), 6, .8))
        L.append(tube(q[4] + norm(d * [1, 2, 1] + rng.normal(0, .5, 3)) * np.linspace(0, .6, 4)[:, None], .06 * (1 - .7 * np.linspace(0, 1, 4)), 4, 1.))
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
    for name, R, H, cnt, r0 in (("nest_big", 9., 3.6, 760, .17), ("nest_small", 2.6, 1.15, 250, .062)):
        glb(os.path.join(out, name + ".glb"), [[0, *nest(R, H, cnt, 3, r0)], [1, *join([lining(R, H, 4), straw(R, H, 240 if R > 5 else 80, 5, .030 if R > 5 else .017)])]], [mat("twigs_bark", 0, 1, .95), mat("lining", 2, 3, 1., True)], img)
    big = [webp(T("bark_brown_02", "Diffuse", 1024), 90), webp(T("bark_brown_02", "nor_gl", 1024), 90)]; m = mat("old_bark", 0, 1, .93); m["normalTexture"]["scale"] = 1.5
    glb(os.path.join(out, "tower_tree.glb"), [[0, *tower()]], [m], big)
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
