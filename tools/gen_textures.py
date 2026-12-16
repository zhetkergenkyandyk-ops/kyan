#!/usr/bin/env python3
"""Процедурные PBR-текстуры для игры «Ловкость рук» (без сторонних ассетов, лицензия — ваша).
Запуск: python3 tools/gen_textures.py  → game/textures/*.png
Для каждого материала: *_albedo.png, *_normal.png, *_orm.png (R — затенение, G — шероховатость, B — металл)."""
import os, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'game', 'textures')
os.makedirs(OUT, exist_ok=True)
N = 1024
rng = np.random.default_rng(1977)


def value_noise(n, cells, seed):
    r = np.random.default_rng(seed)
    g = r.random((cells + 1, cells + 1))
    g[-1, :] = g[0, :]
    g[:, -1] = g[:, 0]          # бесшовно
    x = np.linspace(0, cells, n, endpoint=False)
    xi = x.astype(int); xf = x - xi
    xf = xf * xf * (3 - 2 * xf)
    a = g[np.ix_(xi, xi)]; b = g[np.ix_(xi, xi + 1)]; c = g[np.ix_(xi + 1, xi)]; d = g[np.ix_(xi + 1, xi + 1)]
    u = xf[None, :]; v = xf[:, None]
    return (a * (1 - u) + b * u) * (1 - v) + (c * (1 - u) + d * u) * v


def fbm(n, base, octaves, seed, gain=0.5):
    s = np.zeros((n, n)); amp = 1.0; tot = 0
    for o in range(octaves):
        s += value_noise(n, base * 2 ** o, seed + o * 31) * amp
        tot += amp; amp *= gain
    return s / tot


def save(name, arr, mode='RGB'):
    arr = np.clip(arr, 0, 1)
    Image.fromarray((arr * 255).astype(np.uint8), mode).save(os.path.join(OUT, name), optimize=True)
    print('  ', name)


def normal_from_height(h, strength):
    dx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * strength
    dy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * strength
    nz = np.ones_like(h)
    l = np.sqrt(dx * dx + dy * dy + nz * nz)
    return np.stack([(-dx / l) * 0.5 + 0.5, (dy / l) * 0.5 + 0.5, nz / l * 0.5 + 0.5], -1)


def orm(ao, rough, metal):
    return np.stack([ao, rough, metal], -1)


def marble():
    print('мрамор')
    t = fbm(N, 4, 6, 11)
    yy, xx = np.mgrid[0:N, 0:N] / N
    w = np.sin((xx * 3 + yy * 1.5 + t * 4.5) * np.pi * 2)
    vein = np.exp(-np.abs(w) * 14) * 0.85 + np.exp(-np.abs(np.sin((xx * 7 - yy * 2 + t * 6) * np.pi)) * 30) * 0.35
    base = 0.88 + fbm(N, 8, 5, 21) * 0.1
    col = np.stack([base, base * 0.985, base * 0.965], -1)
    veinc = np.array([0.42, 0.40, 0.38])
    col = col * (1 - vein[..., None] * 0.65) + veinc * vein[..., None] * 0.65 * 0.4
    # швы плит 2×2 на текстуре
    seam = np.zeros((N, N)); s = N // 2
    for k in (0, s):
        seam[k:k + 2, :] = 1; seam[:, k:k + 2] = 1
    col = col * (1 - seam[..., None] * 0.35)
    save('marble_albedo.png', col)
    save('marble_normal.png', normal_from_height(-seam * 1.0 + vein * 0.05, 3))
    save('marble_orm.png', orm(1 - seam * 0.5, 0.12 + vein * 0.15 + fbm(N, 16, 3, 5) * 0.06, np.zeros((N, N))))


def parquet():
    print('паркет')
    col = np.zeros((N, N, 3)); h = np.zeros((N, N)); rough = np.zeros((N, N))
    pw, pl = N // 8, N // 2   # доска 1/8 ширины, 1/2 длины
    grain = fbm(N, 6, 5, 31)
    yy, xx = np.mgrid[0:N, 0:N]
    for i in range(8):
        off = (i % 2) * pl // 2 + rng.integers(0, pl // 3)
        for j in range(-1, 3):
            y0 = j * pl + off
            tone = rng.uniform(0.75, 1.15)
            m = (xx >= i * pw) & (xx < (i + 1) * pw) & (yy >= y0) & (yy < y0 + pl)
            g = np.sin((xx * 0.02 + grain * 18 + rng.uniform(0, 6)) * 3) * 0.5 + 0.5
            c = np.stack([0.34 + g * 0.08, 0.20 + g * 0.05, 0.11 + g * 0.03], -1) * tone
            col[m] = c[m]
            rough[m] = 0.38 + g[m] * 0.1
    gap = ((xx % pw) < 2) | (((yy - ((xx // pw) % 2) * pl // 2) % pl) < 2)
    col[gap] *= 0.35; h = -gap.astype(float)
    save('parquet_albedo.png', col)
    save('parquet_normal.png', normal_from_height(h + grain * 0.2, 2))
    save('parquet_orm.png', orm(1 - gap * 0.6, rough + gap * 0.4, np.zeros((N, N))))


def carpet():
    print('ковёр')
    yy, xx = np.mgrid[0:N, 0:N] / N * np.pi * 2
    pat = (np.sin(xx * 4) * np.sin(yy * 4) + np.sin((xx + yy) * 8) * 0.5)
    orn = np.clip(np.abs(np.sin(xx * 8 + np.sin(yy * 4) * 2)) - 0.85, 0, 1) * 6
    fib = fbm(N, 64, 3, 41) * 0.25 + rng.random((N, N)) * 0.08
    base = np.stack([0.32, 0.035, 0.05], -1) * np.ones((N, N, 1))
    gold = np.array([0.55, 0.38, 0.12])
    m = np.clip(orn + (pat > 1.1) * 0.8, 0, 1)[..., None]
    col = base * (1 - m) + gold * m
    col *= (0.85 + fib[..., None])
    save('carpet_albedo.png', col)
    save('carpet_normal.png', normal_from_height(fib + m[..., 0] * 0.3, 4))
    save('carpet_orm.png', orm(np.ones((N, N)) * 0.95, np.ones((N, N)) * 0.95, np.zeros((N, N))))


def wall_panel():
    print('стеновые панели')
    grain = fbm(N, 5, 5, 51)
    yy, xx = np.mgrid[0:N, 0:N]
    g = np.sin((yy * 0.015 + grain * 25)) * 0.5 + 0.5
    col = np.stack([0.16 + g * 0.05, 0.09 + g * 0.03, 0.05 + g * 0.02], -1)
    p = N // 2
    fx = np.minimum(xx % p, p - 1 - xx % p); fy = np.minimum(yy % p, p - 1 - yy % p)
    f = np.minimum(fx, fy)
    groove = (f < 6).astype(float)
    bevel = np.clip((f - 6) / 18, 0, 1)
    col *= (0.6 + 0.4 * bevel[..., None]) * (1 - groove[..., None] * 0.5)
    # латунная полоса
    brass = ((yy % p) > p * 0.47) & ((yy % p) < p * 0.5)
    col[brass] = [0.75, 0.55, 0.25]
    save('panel_albedo.png', col)
    save('panel_normal.png', normal_from_height(bevel * 1.5 - groove + brass * 0.4, 3))
    save('panel_orm.png', orm(1 - groove * 0.5, np.where(brass, 0.25, 0.45), brass.astype(float)))


def tiles():
    print('плитка')
    yy, xx = np.mgrid[0:N, 0:N]; t = N // 8
    grout = ((xx % t) < 4) | ((yy % t) < 4)
    var = fbm(N, 8, 3, 61) * 0.06
    col = np.stack([0.86 + var, 0.87 + var, 0.86 + var], -1)
    col[grout] = [0.45, 0.45, 0.43]
    save('tiles_albedo.png', col)
    save('tiles_normal.png', normal_from_height(-grout.astype(float), 2))
    save('tiles_orm.png', orm(1 - grout * 0.4, np.where(grout, 0.9, 0.18), np.zeros((N, N))))


def concrete():
    print('бетон')
    f = fbm(N, 6, 7, 71)
    pits = (rng.random((N, N)) > 0.997).astype(float)
    pits = np.array(Image.fromarray((pits * 255).astype(np.uint8)).filter(ImageFilter.MaxFilter(3))) / 255
    c = 0.42 + f * 0.18 - pits * 0.15
    col = np.stack([c, c * 0.99, c * 0.97], -1)
    save('concrete_albedo.png', col)
    save('concrete_normal.png', normal_from_height(f * 2 - pits, 2))
    save('concrete_orm.png', orm(1 - pits * 0.5, 0.8 + f * 0.15, np.zeros((N, N))))


def metal():
    print('шлифованный металл')
    streak = np.repeat(rng.random((1, N)), N, 0) * 0.5 + fbm(N, 4, 3, 81) * 0.5
    streak = np.array(Image.fromarray((streak * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(0.8))) / 255
    c = 0.62 + streak * 0.12
    save('metal_albedo.png', np.stack([c, c, c * 1.02], -1))
    save('metal_normal.png', normal_from_height(streak * 0.5, 2))
    save('metal_orm.png', orm(np.ones((N, N)), 0.28 + streak * 0.12, np.ones((N, N))))


def city():
    print('ночной город (окна)')
    W, H = 512, 1024
    img = np.zeros((H, W, 3)) + np.array([0.025, 0.03, 0.045])
    cw, ch = 16, 22
    for y in range(0, H, ch):
        rowlit = rng.random() < 0.85
        for x in range(0, W, cw):
            r = rng.random()
            if rowlit and r < 0.42:
                warm = rng.random() < 0.7
                c = np.array([1.0, 0.78, 0.45]) if warm else np.array([0.65, 0.82, 1.0])
                c = c * rng.uniform(0.45, 1.0)
            else:
                c = np.array([0.04, 0.05, 0.07]) * rng.uniform(0.6, 1.4)
            img[y + 4:y + ch - 4, x + 3:x + cw - 3] = c
    save('city_windows.png', img)


def font(sz, bold=True):
    p = '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf' if bold else '/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'
    return ImageFont.truetype(p, sz)


def screens():
    print('экраны и вывески')
    # главный экран презентации
    W, H = 2048, 1024
    im = Image.new('RGB', (W, H), (4, 8, 18)); d = ImageDraw.Draw(im)
    for r in range(420, 0, -6):
        k = 1 - r / 420
        d.ellipse([W // 2 - r, H // 2 - 40 - r * 0.62, W // 2 + r, H // 2 - 40 + r * 0.62], outline=(int(20 + 80 * k), int(60 + 150 * k), int(120 + 135 * k)), width=3)
    d.ellipse([W // 2 - 110, H // 2 - 150, W // 2 + 110, H // 2 + 70], fill=(40, 200, 255))
    d.ellipse([W // 2 - 50, H // 2 - 90, W // 2 + 50, H // 2 + 10], fill=(2, 6, 14))
    f = font(150); t = 'ОКО'
    w = d.textlength(t, font=f); d.text(((W - w) / 2, H - 330), t, font=f, fill=(230, 245, 255))
    f2 = font(54, False); t2 = 'ГЕЛИОС ДИНАМИКС  ·  ВИДЕТЬ ВСЁ'
    w = d.textlength(t2, font=f2); d.text(((W - w) / 2, H - 150), t2, font=f2, fill=(110, 190, 240))
    im.save(os.path.join(OUT, 'screen_oko.png')); print('   screen_oko.png')
    # вывеска лобби
    im = Image.new('RGB', (1024, 256), (6, 6, 8)); d = ImageDraw.Draw(im)
    f = font(120); t = 'ГЕЛИОС'; w = d.textlength(t, font=f); d.text(((1024 - w) / 2, 50), t, font=f, fill=(255, 200, 110))
    im.save(os.path.join(OUT, 'sign_helios.png')); print('   sign_helios.png')
    # знаки зон
    for name, txt, col in [('sign_staff', 'ТОЛЬКО ПЕРСОНАЛ', (255, 190, 60)), ('sign_security', 'ОХРАНА', (255, 80, 70)),
                           ('sign_lab', 'ЛАБОРАТОРИЯ · ДОСТУП 4', (90, 200, 255)), ('sign_vip', 'VIP-ЗАЛ', (230, 190, 255)),
                           ('sign_exit', 'ВЫХОД', (80, 255, 120))]:
        im = Image.new('RGB', (1024, 192), (10, 10, 12)); d = ImageDraw.Draw(im)
        f = font(84); w = d.textlength(txt, font=f)
        if w > 960: f = font(int(84 * 960 / w)); w = d.textlength(txt, font=f)
        d.text(((1024 - w) / 2, 46), txt, font=f, fill=col)
        im.save(os.path.join(OUT, name + '.png')); print('  ', name + '.png')
    # игральная карта (метательная)
    im = Image.new('RGBA', (256, 360), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    d.rounded_rectangle([4, 4, 252, 356], 22, fill=(245, 242, 235, 255), outline=(30, 30, 30, 255), width=4)
    f = font(150); d.text((62, 90), 'A', font=f, fill=(20, 20, 26, 255))
    d.text((18, 12), '♠', font=font(52), fill=(20, 20, 26, 255))
    im.save(os.path.join(OUT, 'card_ace.png')); print('   card_ace.png')


if __name__ == '__main__':
    marble(); parquet(); carpet(); wall_panel(); tiles(); concrete(); metal(); city(); screens()
    print('готово:', OUT)
