# Текстуры новых городов и тропиков (PNG без потерь): викторианские дома (Сан-Франциско), ар-деко (Майами),
# лист и кора пальмы. python3 tex_city.py → out/tex/*.png
import sys, os; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
from tex import fbm, blur, normal_from_height, save_rgb, save_rgba, orm, col
O = 'out/tex/'

def rect(a, x0, y0, x1, y1, v):
    a[max(y0, 0):max(y1, 0), max(x0, 0):max(x1, 0)] = v

def victorian(out, wall, trim, accent, seed, w=512, h=768):
    """Узкий трёхэтажный дом (8 × 12 м): сайдинг, эркер с тремя окнами, белая отделка, карниз с сухариками, гараж внизу"""
    r = np.random.default_rng(seed); t = fbm(1024, 8, 6, seed)[:h, :w]
    a = np.ones((h, w, 3)) * col(wall) * (0.92 + 0.12 * t[..., None]); hh = np.zeros((h, w)); rough = np.full((h, w), 0.7); metal = np.zeros((h, w))
    ys = np.arange(h)[:, None] * np.ones((1, w))
    sid = (ys % 11 < 1.5).astype(float); a *= (1 - sid[..., None] * 0.25); hh -= sid * 0.4          # сайдинг
    TR = col(trim); AC = col(accent); GL = col((0.07, 0.1, 0.13))
    fh = (h - 90) / 3.0
    # карниз с сухариками и кронштейнами
    rect(a, 0, 0, w, 70, TR); rect(hh, 0, 0, w, 70, 1.0)
    for x in range(6, w, 22): rect(a, x, 52, x + 11, 66, AC); rect(hh, x, 52, x + 11, 66, 1.6)
    rect(a, 0, 66, w, 74, AC * 0.8)
    for f in range(3):
        y0 = int(70 + f * fh)
        rect(a, 0, y0 + int(fh) - 8, w, y0 + int(fh), TR); rect(hh, 0, y0 + int(fh) - 8, w, y0 + int(fh), 0.8)   # межэтажный пояс
        if f < 2:
            # эркер: три высоких окна в рамах слева
            bx0, bx1 = 26, 300
            rect(a, bx0 - 10, y0 + 14, bx1 + 10, y0 + int(fh) - 14, TR); rect(hh, bx0 - 10, y0 + 14, bx1 + 10, y0 + int(fh) - 14, 1.2)
            for k in range(3):
                wx0 = bx0 + k * (bx1 - bx0) // 3 + 10; wx1 = wx0 + (bx1 - bx0) // 3 - 20
                rect(a, wx0, y0 + 34, wx1, y0 + int(fh) - 36, GL * (0.8 + 0.5 * r.random())); rect(hh, wx0, y0 + 34, wx1, y0 + int(fh) - 36, -0.5)
                rect(rough, wx0, y0 + 34, wx1, y0 + int(fh) - 36, 0.06); rect(metal, wx0, y0 + 34, wx1, y0 + int(fh) - 36, 0.2)
                mid = (y0 + 34 + y0 + int(fh) - 36) // 2; rect(a, wx0, mid - 3, wx1, mid + 3, TR)
                rect(a, wx0 - 6, y0 + 22, wx1 + 6, y0 + 34, AC)   # фронтончик над окном
            # окно справа
            wx0, wx1 = 350, 470
            rect(a, wx0 - 10, y0 + 24, wx1 + 10, y0 + int(fh) - 20, TR); rect(hh, wx0 - 10, y0 + 24, wx1 + 10, y0 + int(fh) - 20, 1.0)
            rect(a, wx0, y0 + 40, wx1, y0 + int(fh) - 34, GL); rect(rough, wx0, y0 + 40, wx1, y0 + int(fh) - 34, 0.06); rect(hh, wx0, y0 + 40, wx1, y0 + int(fh) - 34, -0.5)
            rect(a, (wx0 + wx1) // 2 - 3, y0 + 40, (wx0 + wx1) // 2 + 3, y0 + int(fh) - 34, TR)
        else:
            # первый этаж: гараж и дверь с лестницей
            rect(a, 30, y0 + 40, 290, y0 + int(fh), TR); rect(a, 42, y0 + 52, 278, y0 + int(fh), col((0.62, 0.6, 0.56)))
            for yy in range(y0 + 60, y0 + int(fh), 18): rect(hh, 42, yy, 278, yy + 3, -0.6)
            rect(a, 340, y0 + 20, 480, y0 + int(fh), TR); rect(a, 360, y0 + 40, 460, y0 + int(fh), AC * 0.7); rect(hh, 360, y0 + 40, 460, y0 + int(fh), -0.8)
            rect(a, 372, y0 + 52, 448, y0 + 120, GL)
    save_rgb(out + '_albedo.png', np.clip(a, 0, 1))
    save_rgb(out + '_normal.png', normal_from_height(blur(hh, 0.8), 2.2)); save_rgb(out + '_orm.png', orm(np.ones_like(rough), rough, metal))

def deco(out, wall, accent, neon, seed, w=512, h=1024, floors=6):
    """Ар-деко (16 × 24 м): пастельная стена, козырьки над окнами, вертикальные рёбра, неоновая полоса под парапетом"""
    r = np.random.default_rng(seed); t = fbm(1024, 6, 6, seed)[:h, :w]
    a = np.ones((h, w, 3)) * col(wall) * (0.93 + 0.1 * t[..., None]); hh = np.zeros((h, w)); rough = np.full((h, w), 0.6); metal = np.zeros((h, w)); e = np.zeros((h, w, 3))
    AC = col(accent); GL = col((0.08, 0.14, 0.17)); NE = col(neon)
    rect(a, 0, 0, w, 120, col(wall) * 1.04); rect(hh, 0, 0, w, 120, 1.2)
    for k in range(3): rect(a, 0, 30 + k * 22, w, 38 + k * 22, AC); rect(hh, 0, 30 + k * 22, w, 38 + k * 22, 1.8)
    rect(a, 0, 104, w, 116, NE * 0.6); rect(e, 0, 104, w, 116, NE * 1.0); rect(rough, 0, 104, w, 116, 0.2)
    rect(a, w // 2 - 26, 0, w // 2 + 26, h - 140, AC); rect(hh, w // 2 - 26, 0, w // 2 + 26, h - 140, 2.0)   # центральное ребро
    fh = (h - 120 - 140) / floors
    for f in range(floors):
        y0 = int(120 + f * fh)
        for side in (0, 1):
            x0 = 30 if side == 0 else w // 2 + 46; x1 = w // 2 - 46 if side == 0 else w - 30
            rect(a, x0, y0 + 26, x1, y0 + int(fh) - 14, GL * (0.8 + 0.6 * r.random())); rect(rough, x0, y0 + 26, x1, y0 + int(fh) - 14, 0.05); rect(metal, x0, y0 + 26, x1, y0 + int(fh) - 14, 0.3)
            rect(hh, x0, y0 + 26, x1, y0 + int(fh) - 14, -0.6)
            for xx in range(x0, x1, 46): rect(a, xx, y0 + 26, xx + 4, y0 + int(fh) - 14, col((0.85, 0.85, 0.82)))
            rect(a, x0 - 8, y0 + 12, x1 + 8, y0 + 24, col(wall) * 1.1); rect(hh, x0 - 8, y0 + 12, x1 + 8, y0 + 24, 2.5)   # козырёк
            if r.random() < 0.3: lc = col((1.0, 0.8, 0.55)) * (0.4 + 0.4 * r.random()); rect(e, x0, y0 + 26, x1, y0 + int(fh) - 14, lc)
    # первый этаж: витрины под навесом
    y0 = h - 140
    rect(a, 0, y0, w, y0 + 18, AC); rect(hh, 0, y0, w, y0 + 18, 2.5)
    rect(a, 20, y0 + 30, w - 20, h - 6, GL); rect(rough, 20, y0 + 30, w - 20, h - 6, 0.05); rect(e, 20, y0 + 30, w - 20, h - 6, col((1.0, 0.85, 0.6)) * 0.35)
    save_rgb(out + '_albedo.png', np.clip(a, 0, 1)); save_rgb(out + '_emit.png', np.clip(e, 0, 1))
    save_rgb(out + '_normal.png', normal_from_height(blur(hh, 0.8), 2.0)); save_rgb(out + '_orm.png', orm(np.ones_like(rough), rough, metal))

def frond(out, w=256, h=1024, seed=3, c0=(0.12, 0.24, 0.03), c1=(0.3, 0.42, 0.06), dry=0.0):
    """Лист пальмы: средняя жилка вдоль v, перистые листочки под углом (альфа — маска)"""
    r = np.random.default_rng(seed)
    yy, xx = np.mgrid[0:h, 0:w].astype(float); u = (xx - w / 2) / (w / 2); v = yy / h
    au = np.abs(u)
    # листочки: полосы под углом, расходятся от жилки
    ph = (v * 42 - au * 5.0)
    stripe = np.abs((ph % 1.0) - 0.5) * 2
    lw = 0.5 + 0.12 * np.sin(v * 31 + r.random() * 6)
    width = np.clip(np.sin(np.clip(v, 0, 1) * np.pi) ** 0.6 * 1.05, 0, 1) * (1 - 0.35 * v)
    leaf = (stripe < lw) & (au < width) & (au > 0.02)
    tipcut = au > width * (0.75 + 0.25 * np.sin(ph * np.pi * 2 + 1.3) ** 2)   # кончики листочков рваные
    a = (leaf & ~tipcut) | (au < 0.035)
    g = 1 - stripe; base = col(c0) + (col(c1) - col(c0)) * (0.5 + 0.5 * g[..., None]) * (0.7 + 0.3 * (1 - au))[..., None]
    if dry > 0:
        d = np.clip((au - (1 - dry)) * 3, 0, 1) + dry * 0.3
        base = base * (1 - d[..., None]) + col((0.48, 0.38, 0.18)) * d[..., None]
    rib = au < 0.035; base[rib] = col((0.55, 0.52, 0.28))
    save_rgba(out + '_albedo.png', np.clip(base, 0, 1), a.astype(float))

def bark_palm(out, w=256, h=512, seed=9):
    yy, xx = np.mgrid[0:h, 0:w].astype(float)
    t = fbm(512, 8, 5, seed)[:h, :w]
    ring = np.abs(((yy / 22.0) + 0.15 * np.sin(xx / w * np.pi * 4)) % 1.0 - 0.5) * 2   # кольца от старых листьев
    hgt = (1 - ring) ** 2 * 0.8 + t * 0.6
    c = col((0.42, 0.36, 0.28)) * (0.6 + 0.5 * hgt[..., None]) + col((0.05, 0.05, 0.03)) * t[..., None]
    save_rgb(out + '_albedo.png', np.clip(c, 0, 1)); save_rgb(out + '_normal.png', normal_from_height(blur(hgt, 1.0), 3.0))

if __name__ == '__main__':
    os.chdir(os.path.dirname(os.path.abspath(__file__)))
    P = [((0.93, 0.78, 0.72), (0.98, 0.97, 0.94), (0.55, 0.2, 0.22)), ((0.72, 0.84, 0.86), (0.98, 0.98, 0.96), (0.2, 0.35, 0.55)),
         ((0.95, 0.88, 0.62), (0.98, 0.97, 0.94), (0.35, 0.5, 0.3)), ((0.78, 0.74, 0.88), (0.98, 0.98, 0.96), (0.45, 0.25, 0.5)),
         ((0.8, 0.9, 0.76), (0.98, 0.97, 0.94), (0.6, 0.35, 0.15)), ((0.96, 0.92, 0.86), (0.35, 0.42, 0.55), (0.75, 0.3, 0.25))]
    for k, (wl, tr, ac) in enumerate(P): victorian(O + 'vict%d' % k, wl, tr, ac, 300 + k)
    D = [((0.98, 0.8, 0.82), (0.98, 0.95, 0.92), (1.0, 0.2, 0.6)), ((0.72, 0.93, 0.88), (0.98, 0.98, 0.96), (0.2, 0.9, 1.0)),
         ((0.99, 0.93, 0.7), (0.98, 0.6, 0.45), (1.0, 0.45, 0.2)), ((0.82, 0.8, 0.98), (0.98, 0.98, 0.98), (0.7, 0.3, 1.0)),
         ((0.97, 0.97, 0.95), (0.3, 0.75, 0.8), (0.2, 1.0, 0.7))]
    for k, (wl, ac, ne) in enumerate(D): deco(O + 'deco%d' % k, wl, ac, ne, 400 + k)
    frond(O + 'frond0'); frond(O + 'frond1', seed=4, c0=(0.08, 0.2, 0.04), c1=(0.2, 0.36, 0.07)); frond(O + 'frond_dry', seed=5, dry=0.8)
    bark_palm(O + 'palmbark')
    print('ok')
