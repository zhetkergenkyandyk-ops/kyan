"""Текстуры пола, дерева и экранов: всё рисуется кодом, без чужих картинок.
  python textures.py"""
import os
import random

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

from lib import GAME, ROOT

OUT = os.path.join(GAME, 'tex')                       # нужны игре
SRC = os.path.join(ROOT, 'tools', 'art', '_tex')      # нужны только при сборке моделей
rng = np.random.default_rng(7)
random.seed(7)


def rgb(h):
    return np.array([int(h[i:i + 2], 16) for i in (1, 3, 5)], dtype=np.float32)


def noise(size, cells, amp):
    """Мягкий шум, бесшовный по краям."""
    small = rng.random((cells, cells)).astype(np.float32)
    small = np.pad(small, 2, mode='wrap')
    img = Image.fromarray((small * 255).astype(np.uint8))
    k = size // cells
    big = img.resize(((cells + 4) * k, (cells + 4) * k), Image.BICUBIC)
    a = np.asarray(big, dtype=np.float32)[2 * k:2 * k + size, 2 * k:2 * k + size] / 255.0
    return (a - 0.5) * amp


def grain(size, base, dark, horizontal=True, seed=0):
    """Древесные волокна."""
    r = np.random.default_rng(seed)
    y = np.linspace(0, 1, size, endpoint=False)
    x = np.linspace(0, 1, size, endpoint=False)
    X, Y = np.meshgrid(x, y)
    if not horizontal:
        X, Y = Y, X
    warp = np.sin(2 * np.pi * (X + r.random())) * 0.012 + np.sin(2 * np.pi * (3 * X + r.random())) * 0.004
    lines = np.zeros_like(X)
    for f, a in ((9, 0.5), (23, 0.32), (61, 0.18)):
        lines += a * np.sin(2 * np.pi * (f * (Y + warp) + r.random()))
    t = np.clip(lines * 0.55 + 0.45, 0, 1)[..., None]
    img = rgb(base) * (1 - t * 0.45) + rgb(dark) * (t * 0.45)
    img += noise(size, 64, 9)[..., None]
    return np.clip(img, 0, 255)


def save(a, name, d=OUT):
    os.makedirs(d, exist_ok=True)
    Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)).save(os.path.join(d, name), optimize=True)


def parquet(name, tones, gap, size=512, plank_w=64):
    img = np.zeros((size, size, 3), np.float32)
    rows = size // plank_w
    for r in range(rows):
        off = (r * 173) % size
        cuts = [off, (off + size // 2 + (r % 3) * 37) % size]
        cuts.sort()
        segs = [(cuts[0], cuts[1]), (cuts[1], cuts[0] + size)]
        for k, (a, b) in enumerate(segs):
            base = tones[(r * 3 + k * 2 + r // 2) % len(tones)]
            g = grain(size, base, gap, True, seed=r * 10 + k)
            xs = np.arange(a, b) % size
            img[r * plank_w:(r + 1) * plank_w, xs] = g[r * plank_w:(r + 1) * plank_w, xs]
            img[r * plank_w:(r + 1) * plank_w, a % size] = rgb(gap)
        img[r * plank_w] = rgb(gap)
        img[r * plank_w + 1] = img[r * plank_w + 1] * 1.07
    save(img, name)


def carpet(name, base, size=512):
    img = np.ones((size, size, 3), np.float32) * rgb(base)
    img += noise(size, 256, 34)[..., None]
    img += noise(size, 32, 10)[..., None]
    half = size // 2
    shade = np.zeros((size, size), np.float32)
    shade[:half, :half] = 4
    shade[half:, half:] = 4
    img += shade[..., None]
    img[::half] *= 0.93
    img[:, ::half] *= 0.93
    save(img, name)


def tiles(name, base, grout, size=512, n=4):
    img = np.zeros((size, size, 3), np.float32)
    k = size // n
    for i in range(n):
        for j in range(n):
            tone = rgb(base) + rng.uniform(-6, 6)
            img[i * k:(i + 1) * k, j * k:(j + 1) * k] = tone
    img += noise(size, 16, 12)[..., None]
    for i in range(n):
        img[i * k:i * k + 3] = rgb(grout)
        img[:, i * k:i * k + 3] = rgb(grout)
    save(img, name)


def concrete(name, base, size=512):
    img = np.ones((size, size, 3), np.float32) * rgb(base)
    img += noise(size, 8, 22)[..., None] + noise(size, 32, 12)[..., None] + noise(size, 256, 10)[..., None]
    save(img, name)


def screen(name, kind, w=256, h=160):
    bg = {'code': '#1d2330', 'sheet': '#e9edf2', 'design': '#d9dde4', 'chart': '#1f2b3a',
          'game': '#141a2e', 'call': '#20323a', 'mail': '#eef0f3'}[kind]
    im = Image.new('RGB', (w, h), bg)
    d = ImageDraw.Draw(im)
    pal = ['#7fb2ff', '#8fd19e', '#f2c572', '#e58f8f', '#c3a6ff']
    d.rectangle((0, 0, w, 12), fill='#3a4356')
    for i, c in enumerate(('#e58f8f', '#f2c572', '#8fd19e')):
        d.ellipse((5 + i * 10, 3, 11 + i * 10, 9), fill=c)
    if kind == 'code':
        y = 20
        while y < h - 6:
            x = 10 + 12 * random.choice((0, 1, 1, 2))
            for _ in range(random.randint(1, 3)):
                ln = random.randint(16, 60)
                d.rectangle((x, y, min(x + ln, w - 8), y + 4), fill=random.choice(pal))
                x += ln + 6
            y += 10
    elif kind == 'sheet':
        for y in range(18, h, 13):
            d.line((0, y, w, y), fill='#c3cad4')
        for x in range(0, w, 43):
            d.line((x, 18, x, h), fill='#c3cad4')
        d.rectangle((0, 18, w, 31), fill='#8fb6a0')
        for _ in range(40):
            x, y = random.randrange(1, 6) * 43 + 6, random.randrange(2, 11) * 13 + 7
            d.rectangle((x, y, x + random.randint(8, 30), y + 3), fill='#5d6776')
    elif kind == 'design':
        d.rectangle((0, 12, 34, h), fill='#3a4356')
        for i in range(6):
            d.rounded_rectangle((8, 20 + i * 20, 26, 36 + i * 20), 4, fill=pal[i % 5])
        d.rectangle((52, 26, w - 16, h - 14), fill='#ffffff')
        d.ellipse((70, 44, 130, 104), fill='#f2a07b')
        d.rounded_rectangle((140, 52, 222, 120), 10, fill='#7f9fd1')
        d.polygon([(80, 134), (120, 84), (160, 134)], fill='#8fd19e')
    elif kind == 'chart':
        for i in range(9):
            bh = 20 + i * 9 + random.randint(-10, 14)
            d.rectangle((14 + i * 26, h - 12 - bh, 32 + i * 26, h - 12), fill=pal[i % 2])
        pts = [(14 + i * 30, 90 - i * 7 + random.randint(-9, 9)) for i in range(9)]
        d.line(pts, fill='#f2c572', width=3)
    elif kind == 'game':
        d.rectangle((0, h - 34, w, h), fill='#3f6b4a')
        for i in range(14):
            d.rectangle((random.randrange(w), random.randrange(16, h - 40), 2, 2) if False else
                        (i * 19 + 5, 20 + (i * 37) % 60, i * 19 + 8, 23 + (i * 37) % 60), fill='#ffffff')
        d.rectangle((40, h - 66, 66, h - 34), fill='#f2a07b')
        d.ellipse((160, h - 60, 188, h - 34), fill='#e5d36f')
        d.rectangle((96, h - 82, 150, h - 72), fill='#8a6a4a')
    elif kind == 'call':
        d.ellipse((96, 30, 160, 94), fill='#8fb6c9')
        d.ellipse((112, 44, 144, 76), fill='#3a4356')
        d.rounded_rectangle((60, 108, 196, 120), 4, fill='#c9d6dd')
        d.ellipse((84, 128, 108, 152), fill='#8fd19e')
        d.ellipse((148, 128, 172, 152), fill='#e58f8f')
    else:
        d.rectangle((0, 12, 70, h), fill='#cfd5de')
        for i in range(7):
            y = 22 + i * 19
            d.rectangle((8, y, 58, y + 5), fill='#7a8494')
            d.rectangle((82, y, 82 + random.randint(80, 150), y + 5), fill='#8d97a7')
    os.makedirs(SRC, exist_ok=True)
    im.save(os.path.join(SRC, name), optimize=True)


def whiteboard():
    im = Image.new('RGB', (384, 224), '#f3f4f2')
    d = ImageDraw.Draw(im)
    for box, c in (((24, 30, 104, 78), '#3f6fb5'), ((150, 30, 230, 78), '#4f8a5b'), ((276, 30, 356, 78), '#b5593f')):
        d.rounded_rectangle(box, 8, outline=c, width=4)
    for a, b in (((106, 54), (146, 54)), ((232, 54), (272, 54))):
        d.line((*a, *b), fill='#333a46', width=3)
        d.polygon([(b[0], b[1]), (b[0] - 9, b[1] - 6), (b[0] - 9, b[1] + 6)], fill='#333a46')
    for i in range(5):
        d.line((30, 108 + i * 20, 30 + random.randint(90, 170), 108 + i * 20), fill='#4a5262', width=3)
    d.line([(230, 196), (260, 160), (288, 172), (318, 128), (356, 104)], fill='#b5593f', width=4)
    d.line((230, 200, 360, 200), fill='#333a46', width=2)
    im.save(os.path.join(SRC, 'whiteboard.png'), optimize=True)


def art(name, colors, seed):
    r = random.Random(seed)
    im = Image.new('RGB', (192, 144), colors[0])
    d = ImageDraw.Draw(im)
    for i in range(6):
        c = colors[1 + i % (len(colors) - 1)]
        x, y, s = r.randrange(0, 160), r.randrange(0, 120), r.randrange(24, 70)
        (d.ellipse if i % 2 else d.rectangle)((x, y, x + s, y + s), fill=c)
    im.filter(ImageFilter.SMOOTH).save(os.path.join(SRC, name), optimize=True)


def main():
    parquet('floor_oak.png', ['#b99168', '#c29b72', '#ae875f', '#bd956a'], '#6e5238')
    parquet('floor_walnut.png', ['#7a5740', '#836049', '#6f4f3a', '#7e5b44'], '#3f2c20')
    carpet('floor_carpet_grey.png', '#8b8e93')
    carpet('floor_carpet_blue.png', '#66798f')
    carpet('floor_carpet_green.png', '#71846f')
    tiles('floor_tile.png', '#d6d3cc', '#a9a59d')
    concrete('floor_concrete.png', '#a2a19d')
    save(grain(256, '#c39a70', '#7a5535', True, 3), 'oak.png', SRC)
    save(grain(256, '#8a6248', '#4a3122', True, 4), 'walnut.png', SRC)
    for k in ('code', 'sheet', 'design', 'chart', 'game', 'call', 'mail'):
        screen(f'screen_{k}.png', k)
    whiteboard()
    art('art1.png', ['#e8e0d2', '#c7775a', '#3f5d78', '#d8b45f', '#6f8a6a'], 1)
    art('art2.png', ['#243447', '#7ea3b8', '#e2c27d', '#b35f5f', '#dfe3e6'], 2)
    print('текстуры готовы')


if __name__ == '__main__':
    main()
