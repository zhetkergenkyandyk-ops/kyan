#!/usr/bin/env python3
"""portraits.py — портреты персонажей карьеры: тёмные силуэты в контровом свете своего цвета, у каждого свои приметы.
Рисуется в 4× и уменьшается (гладкие края). Выход: game/tex/ui/portrait_<id>.png (512×512)."""
import os, math
from PIL import Image, ImageDraw, ImageFilter, ImageChops
import numpy as np

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'game', 'tex', 'ui'); os.makedirs(OUT, exist_ok=True)
S = 2048; K = S / 512

def E(d, box, fill): d.ellipse([v * K for v in box], fill=fill)
def P(d, pts, fill): d.polygon([(x * K, y * K) for x, y in pts], fill=fill)
def R(d, box, fill, r=0): d.rounded_rectangle([v * K for v in box], radius=r * K, fill=fill)

def bust(d, f):
    """силуэт: плечи, шея, голова (255 — силуэт)"""
    P(d, [(60, 512), (78, 420), (130, 382), (200, 362), (312, 362), (382, 382), (434, 420), (452, 512)], f)   # плечи
    R(d, (214, 300, 298, 380), f, 20)   # шея
    E(d, (170, 120, 342, 330), f)       # голова
    E(d, (160, 210, 186, 262), f); E(d, (326, 210, 352, 262), f)   # уши

def mentor(d, f, cut):   # Матвей: кепка-восьмиклинка, седая борода, комбинезон
    bust(d, f)
    E(d, (160, 108, 352, 190), f); P(d, [(170, 160), (350, 150), (372, 178), (176, 186)], f)   # кепка с козырьком
    P(d, [(186, 250), (326, 250), (318, 330), (256, 352), (194, 330)], f)   # борода
    R(d, (150, 420, 190, 512), cut, 6); R(d, (322, 420, 362, 512), cut, 6)   # лямки комбинезона (вырез — видна подсветка)

def street(d, f, cut):   # Шнур: капюшон, кепка назад
    bust(d, f)
    P(d, [(120, 512), (130, 300), (180, 180), (256, 140), (332, 180), (382, 300), (392, 512)], f)   # капюшон
    E(d, (186, 112, 330, 190), f); R(d, (150, 150, 200, 172), f, 8)   # кепка, козырёк назад-влево
    P(d, [(236, 380), (276, 380), (268, 470), (244, 470)], cut)   # шнурки капюшона
    P(d, [(280, 380), (296, 380), (300, 460), (286, 460)], cut)

def fox(d, f, cut):   # Лиса: длинные волосы, хвост, высокий воротник куртки
    bust(d, f)
    E(d, (158, 104, 354, 260), f)   # объём волос
    P(d, [(330, 170), (420, 230), (440, 360), (400, 420), (380, 300), (340, 230)], f)   # хвост
    P(d, [(150, 400), (200, 340), (230, 400), (210, 512), (150, 512)], f); P(d, [(362, 400), (312, 340), (282, 400), (302, 512), (362, 512)], f)
    P(d, [(246, 400), (266, 400), (262, 512), (250, 512)], cut)   # молния куртки

def prof(d, f, cut):   # Профессор: очки, аккуратный пробор, водолазка
    bust(d, f)
    E(d, (166, 112, 346, 214), f); P(d, [(190, 130), (300, 116), (330, 150), (260, 140)], f)
    R(d, (188, 222, 248, 256), cut, 10); R(d, (264, 222, 324, 256), cut, 10)   # очки (просвет)
    R(d, (194, 228, 242, 250), f, 8); R(d, (270, 228, 318, 250), f, 8)
    R(d, (204, 344, 308, 392), f, 14)   # ворот водолазки

def twins(d, f, cut):   # Вольф: двое в гоночных комбинезонах
    def one(dx, s):
        def T(x, y): return (256 + (x - 256) * s + dx, 512 - (512 - y) * s)
        P(d, [T(60, 512), T(78, 420), T(130, 382), T(200, 362), T(312, 362), T(382, 382), T(434, 420), T(452, 512)], f)
        x0, y0 = T(214, 300); x1, y1 = T(298, 380); R(d, (x0, y0, x1, y1), f, 16)
        x0, y0 = T(170, 120); x1, y1 = T(342, 330); E(d, (x0, y0, x1, y1), f)
        x0, y0 = T(176, 108); x1, y1 = T(336, 200); E(d, (x0, y0, x1, y1), f)   # короткая стрижка
        a, b = T(238, 400), T(274, 512); P(d, [a, (b[0], a[1]), b, (a[0], b[1])], cut)   # полоса комбинезона
    one(-92, 0.82); one(92, 0.82)

def baron(d, f, cut):   # Барон: зачёсанные назад волосы, тёмные очки, пиджак и галстук
    bust(d, f)
    E(d, (164, 100, 348, 200), f); P(d, [(170, 150), (256, 96), (344, 150), (340, 180), (176, 180)], f)
    R(d, (184, 220, 328, 254), cut, 8); R(d, (190, 224, 250, 250), f, 8); R(d, (262, 224, 322, 250), f, 8)   # очки (тонкий блик)
    P(d, [(196, 362), (256, 440), (230, 512), (150, 512), (150, 410)], cut); P(d, [(316, 362), (256, 440), (282, 512), (362, 512), (362, 410)], cut)   # лацканы
    P(d, [(196, 362), (256, 440), (230, 512), (150, 512), (150, 410)], f)
    P(d, [(316, 362), (256, 440), (282, 512), (362, 512), (362, 410)], f)
    P(d, [(242, 372), (270, 372), (264, 400), (276, 500), (256, 512), (236, 500), (248, 400)], cut)   # галстук — светлая щель

CHARS = {
    'mentor': (mentor, (1.0, 0.68, 0.32)),
    'shnur': (street, (0.45, 0.9, 0.45)),
    'fox': (fox, (1.0, 0.45, 0.2)),
    'prof': (prof, (0.35, 0.7, 1.0)),
    'wolf': (twins, (0.72, 0.5, 1.0)),
    'baron': (baron, (1.0, 0.25, 0.22)),
}

def render(cid, fn, col):
    m = Image.new('L', (S, S), 0); d = ImageDraw.Draw(m)
    cut = Image.new('L', (S, S), 0); dc = ImageDraw.Draw(cut)
    fn(d, 255, 0)            # силуэт
    fn(dc, 0, 255)           # прорези (детали, где виден свет)
    mask = np.asarray(m).astype(np.float32) / 255
    slit = np.asarray(cut).astype(np.float32) / 255 * mask
    # фон: тёмный графит с мягким пятном цвета персонажа справа сверху
    yy, xx = np.mgrid[0:S, 0:S] / S
    c = np.array(col, np.float32)
    glow = np.exp(-(((xx - 0.72) ** 2) + ((yy - 0.3) ** 2)) / 0.09)
    bg = np.stack([np.full((S, S), 0.05), np.full((S, S), 0.055), np.full((S, S), 0.07)], -1) * (1.15 - 0.4 * yy[..., None])
    bg = bg + glow[..., None] * c * 0.33
    # контровой свет: край силуэта (разность маски и её сдвинутой влево-вниз копии)
    blur = np.asarray(Image.fromarray((mask * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(10 * K / 4))).astype(np.float32) / 255
    shift = np.roll(np.roll(blur, int(-14 * K), 1), int(10 * K), 0)
    rim = np.clip(mask - shift, 0, 1) ** 0.8
    body = np.array([0.025, 0.027, 0.032], np.float32)
    fig = body[None, None] * (1 + 0.6 * (1 - yy[..., None])) + rim[..., None] * c * 1.25 + slit[..., None] * c * 0.55
    img = bg * (1 - mask[..., None]) + fig * mask[..., None]
    # виньетка и лёгкое зерно — без пестроты
    vig = 1 - 0.45 * (((xx - 0.5) ** 2 + (yy - 0.5) ** 2) * 2)
    img = img * vig[..., None]
    img = np.clip(img, 0, 1) ** (1 / 1.1)
    out = Image.fromarray((img * 255).astype(np.uint8)).resize((512, 512), Image.LANCZOS)
    out.save(os.path.join(OUT, 'portrait_%s.png' % cid))

if __name__ == '__main__':
    for k, (fn, col) in CHARS.items(): render(k, fn, col); print('портрет', k)
    ims = [Image.open(os.path.join(OUT, 'portrait_%s.png' % k)).resize((256, 256)) for k in CHARS]
    sheet = Image.new('RGB', (256 * len(ims), 256))
    for i, im in enumerate(ims): sheet.paste(im, (256 * i, 0))
    sheet.save(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'out', 'portraits_sheet.jpg'), quality=90)
