#!/usr/bin/env python3
"""Процедурные бесшовные PBR-текстуры для «ЗАПИСЬ 0417»: альбедо + карта нормалей.
Запуск: python3 tools/gen_textures.py game/tex
Все текстуры тайлятся (шум считается на торе через FFT), размер 1024×1024."""
import os, sys
import numpy as np
from PIL import Image

N = 1024
OUT = sys.argv[1] if len(sys.argv) > 1 else 'game/tex'
os.makedirs(OUT, exist_ok=True)
rng = np.random.default_rng(417)


def fbm(n=N, beta=2.0, seed=None, lo=2):
    """Бесшовный фрактальный шум со спектром 1/f^beta (через FFT — сам тайлится)."""
    r = np.random.default_rng(seed) if seed is not None else rng
    fx = np.fft.fftfreq(n) * n
    f = np.sqrt(fx[None, :] ** 2 + fx[:, None] ** 2)
    f[0, 0] = 1
    amp = 1 / f ** (beta / 2)
    amp[f < lo] = 0
    ph = r.uniform(0, 2 * np.pi, (n, n))
    z = np.real(np.fft.ifft2(amp * np.exp(1j * ph)))
    z -= z.min(); z /= z.max() + 1e-9
    return z


def white(n=N, seed=None):
    r = np.random.default_rng(seed) if seed is not None else rng
    return r.random((n, n))


def blur(a, k=3):
    """Бесшовное размытие (циклическое) — для мягких краёв."""
    out = a.copy()
    for _ in range(k):
        out = (out + np.roll(out, 1, 0) + np.roll(out, -1, 0) + np.roll(out, 1, 1) + np.roll(out, -1, 1)) / 5
    return out


def normal_from_height(h, strength=4.0):
    dx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * strength
    dy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * strength
    nz = np.ones_like(h)
    L = np.sqrt(dx * dx + dy * dy + nz * nz)
    n = np.stack([-dx / L, dy / L, nz / L], -1)   # OpenGL (+Y вверх), как в glTF
    return ((n * .5 + .5) * 255).clip(0, 255).astype(np.uint8)


def save(name, albedo, height, nstrength=4.0):
    a = (np.clip(albedo, 0, 1) ** (1 / 2.2) * 255).astype(np.uint8)   # линейный цвет → sRGB
    Image.fromarray(a, 'RGB').save(os.path.join(OUT, name + '.png'), optimize=True)
    Image.fromarray(normal_from_height(height, nstrength), 'RGB').save(os.path.join(OUT, name + '_n.png'), optimize=True)
    print('  ', name)


def tint(g, c0, c1):
    c0 = np.array(c0)[None, None]; c1 = np.array(c1)[None, None]
    return c0 + (c1 - c0) * g[..., None]


def grime(seed):
    """Грязь, подтёки и пятна — общий слой старения."""
    big = fbm(beta=2.6, seed=seed)
    streak = blur(np.abs(np.sin(np.linspace(0, 40 * np.pi, N)))[None, :] * fbm(beta=1.6, seed=seed + 1), 2)
    streak = streak * np.linspace(.4, 1.0, N)[:, None]
    return np.clip(big * .7 + streak * .5, 0, 1)


# ---------- бетон ----------
def concrete():
    base = fbm(beta=2.2, seed=1)
    fine = fbm(beta=1.0, seed=2)
    pores = (white(seed=3) > .985).astype(float); pores = blur(pores, 1)
    g = grime(4)
    h = base * .5 + fine * .35 - pores * .8
    col = tint(base * .6 + fine * .4, (.28, .28, .27), (.47, .46, .44))
    col *= (1 - .35 * g)[..., None]
    col *= (1 - .6 * pores)[..., None]
    save('concrete', col, h, 3)


# ---------- штукатурка (облупленная, с кирпичом под ней) ----------
def plaster():
    base = fbm(beta=2.0, seed=10)
    chip = fbm(beta=2.8, seed=11)
    holes = chip > .72
    brickH, brickC = brick_pattern(seed=12)
    fine = fbm(beta=1.1, seed=13)
    g = grime(14)
    col = tint(base * .5 + fine * .5, (.55, .53, .48), (.72, .70, .64))
    col *= (1 - .4 * g)[..., None]
    col = np.where(holes[..., None], brickC * .85, col)
    edge = blur(holes.astype(float), 2); edge = np.clip(edge * (1 - holes) * 3, 0, 1)
    col *= (1 - .35 * edge)[..., None]
    h = np.where(holes, brickH * .4, .6 + fine * .15)
    save('plaster', col, blur(h, 1), 5)


def brick_pattern(seed=20, rows=16, cols=8):
    y, x = np.mgrid[0:N, 0:N] / N
    row = np.floor(y * rows)
    xo = x * cols + (row % 2) * .5
    bx = xo - np.floor(xo); by = y * rows - row
    mortar = (bx < .045) | (bx > .955) | (by < .08) | (by > .92)
    r = np.random.default_rng(seed)
    idx = (row * 97 + np.floor(xo)).astype(int) % 4096
    pal = r.random(4096)
    var = pal[idx]
    fine = fbm(beta=1.2, seed=seed + 1)
    brick = tint(var * .6 + fine * .4, (.36, .13, .08), (.58, .27, .17))
    mort = tint(fine, (.42, .40, .36), (.55, .53, .49))
    col = np.where(mortar[..., None], mort, brick)
    h = np.where(mortar, .2 + fine * .1, .8 + fine * .2 - (by - .5) ** 2 * .3)
    return h, col


def brick():
    h, col = brick_pattern(21)
    g = grime(22); soot = fbm(beta=2.4, seed=23) ** 2
    col *= (1 - .3 * g - .5 * soot)[..., None]
    save('brick', col, blur(h, 1), 6)


# ---------- доски ----------
def planks():
    y, x = np.mgrid[0:N, 0:N] / N
    nb = 6
    board = np.floor(x * nb)
    bx = x * nb - board
    r = np.random.default_rng(30)
    off = r.random(64)[board.astype(int) % 64]
    tone = r.random(64)[board.astype(int) % 64]
    ring = np.sin((y * 3 + off * 10 + fbm(beta=2.0, seed=31) * .4) * 60 + bx * 3) * .5 + .5
    fib = fbm(beta=1.0, seed=32)
    seam = (bx < .02) | (bx > .98)
    endcut = np.abs(((y + off) * 1.0) % 1.0 - .5) < .004
    g = grime(33)
    col = tint(ring * .35 + fib * .35 + tone * .3, (.20, .13, .07), (.45, .33, .20))
    col *= (1 - .35 * g)[..., None]
    col = np.where((seam | endcut)[..., None], col * .25, col)
    h = .6 + ring * .1 + fib * .2 - (seam | endcut) * .5
    save('planks', col, blur(h, 1), 4)


# ---------- грязь / земля (окоп) ----------
def mud():
    base = fbm(beta=2.3, seed=40)
    mid = fbm(beta=1.6, seed=41)
    stones = blur((white(seed=42) > .993).astype(float), 3) * 3
    stones = np.clip(stones, 0, 1)
    wet = fbm(beta=2.8, seed=43) > .62
    h = base * .5 + mid * .4 + stones * .5
    col = tint(mid * .6 + base * .4, (.09, .07, .05), (.26, .20, .14))
    col = np.where(wet[..., None], col * .55, col)
    col = col * (1 - stones[..., None]) + stones[..., None] * tint(mid, (.25, .24, .22), (.40, .38, .35))
    save('mud', col, h, 6)


# ---------- ржавый металл ----------
def rust():
    base = fbm(beta=2.0, seed=50)
    pit = fbm(beta=1.0, seed=51)
    rustm = fbm(beta=2.4, seed=52)
    paint = rustm < .55
    col_paint = tint(base, (.18, .22, .16), (.27, .31, .22))
    col_rust = tint(pit * .5 + base * .5, (.22, .09, .03), (.50, .24, .09))
    col = np.where(paint[..., None], col_paint, col_rust)
    h = np.where(paint, .7 + base * .05, .5 + pit * .3)
    save('rust', col, blur(h, 1), 5)


# ---------- кровельный профлист ----------
def roof():
    y, x = np.mgrid[0:N, 0:N] / N
    wave = np.sin(x * 2 * np.pi * 12) * .5 + .5
    rustm = fbm(beta=2.3, seed=60)
    streak = blur(fbm(beta=1.5, seed=61) * np.abs(np.sin(x * 2 * np.pi * 12)), 2)
    col = tint(wave * .3 + .5, (.28, .30, .30), (.50, .52, .52))
    rr = np.clip((rustm - .5) * 3 + streak * .5, 0, 1)
    col = col * (1 - rr[..., None]) + tint(rustm, (.30, .12, .04), (.50, .24, .10)) * rr[..., None]
    save('roof', col, wave * .8 + rustm * .1, 6)


# ---------- мешковина (мешки с песком) ----------
def burlap():
    y, x = np.mgrid[0:N, 0:N]
    w = (np.sin(x * 2 * np.pi / 8) * np.sin(y * 2 * np.pi / 8))
    weave = w * .5 + .5
    base = fbm(beta=2.2, seed=70)
    dirt = fbm(beta=2.6, seed=71)
    col = tint(weave * .3 + base * .7, (.30, .25, .16), (.52, .45, .31))
    col *= (1 - .45 * dirt)[..., None]
    save('burlap', col, weave * .6 + base * .3, 3)


# ---------- асфальт ----------
def asphalt():
    base = fbm(beta=1.2, seed=80)
    big = fbm(beta=2.6, seed=81)
    crack = np.abs(fbm(beta=2.2, seed=82) - .5) < .006
    crack = blur(crack.astype(float), 1) > .15
    col = tint(base * .6 + big * .4, (.07, .07, .07), (.20, .20, .19))
    col = np.where(crack[..., None], col * .3, col)
    save('asphalt', col, base * .6 - crack * .5, 4)


# ---------- обои (комнаты) ----------
def wallpaper():
    y, x = np.mgrid[0:N, 0:N] / N
    pat = (np.sin(x * 2 * np.pi * 16) * np.sin(y * 2 * np.pi * 16) > .6).astype(float)
    stripes = (np.sin(x * 2 * np.pi * 32) > .8).astype(float)
    base = fbm(beta=1.8, seed=90)
    g = grime(91); damp = fbm(beta=2.8, seed=92) ** 3
    col = tint(base, (.42, .40, .30), (.55, .52, .40))
    col = col * (1 - .15 * pat[..., None]) * (1 - .08 * stripes[..., None])
    col *= (1 - .45 * g - .6 * damp)[..., None]
    save('wallpaper', col, base * .2 + pat * .05, 2)


# ---------- камуфляжная ткань (ящики, брезент) ----------
def canvas():
    a = fbm(beta=3.0, seed=100); b = fbm(beta=3.0, seed=101); c = fbm(beta=3.0, seed=102)
    col = np.ones((N, N, 3)) * np.array((.24, .25, .16))
    col = np.where((a > .55)[..., None], np.array((.16, .17, .10)), col)
    col = np.where((b > .62)[..., None], np.array((.33, .30, .20)), col)
    col = np.where((c > .66)[..., None], np.array((.08, .08, .06)), col)
    y, x = np.mgrid[0:N, 0:N]
    weave = (np.sin(x * 2 * np.pi / 4) + np.sin(y * 2 * np.pi / 4)) * .25 + .5
    col *= (.85 + .15 * weave)[..., None]
    save('canvas', col, weave * .5, 2)


if __name__ == '__main__':
    print('Текстуры →', OUT)
    for f in (concrete, plaster, brick, planks, mud, rust, roof, burlap, asphalt, wallpaper, canvas):
        f()
