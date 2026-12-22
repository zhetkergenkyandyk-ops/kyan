#!/usr/bin/env python3
"""portraits.py — портреты персонажей карьеры: рисованные бюсты в цвете (лицо, глаза, волосы, одежда, приметы),
объём — по форме каждого слоя (ключевой свет слева-спереди, контровой цвета персонажа справа), тени слоёв друг на друга,
тонкий контур как у иллюстрации. Рисуется в 2× и уменьшается. Выход: game/tex/ui/portrait_<id>.png (512×512)."""
import os, math
from PIL import Image, ImageDraw, ImageFilter
import numpy as np
from scipy.ndimage import distance_transform_edt, gaussian_filter

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'game', 'tex', 'ui'); os.makedirs(OUT, exist_ok=True)
S = 1024; K = S / 512

class Pic:
    def __init__(self, col):
        self.col = np.array(col, np.float32)
        yy, xx = np.mgrid[0:S, 0:S] / S; self.yy, self.xx = yy, xx
        c = self.col
        # фон: градиент цвета персонажа, диагональные полосы, свет из-за спины
        bg = np.stack([np.full((S, S), 0.07), np.full((S, S), 0.075), np.full((S, S), 0.09)], -1)
        bg = bg + c * (0.10 + 0.28 * (1 - yy[..., None]) * xx[..., None])
        stripes = ((xx * 6 + yy * 3) % 1.0 < 0.5).astype(np.float32)
        bg = bg * (1 + 0.06 * stripes[..., None])
        glow = np.exp(-(((xx - 0.5) ** 2) * 2.2 + ((yy - 0.42) ** 2) * 2.6) / 0.08)
        self.img = bg + glow[..., None] * c * 0.35
        self.lines = Image.new('L', (S, S), 0); self.ld = ImageDraw.Draw(self.lines)
        self.cover = np.zeros((S, S), np.float32)

    def mask(self, fn):
        m = Image.new('L', (S, S), 0); fn(ImageDraw.Draw(m)); return np.asarray(m, np.float32) / 255

    def layer(self, fn, base, bulge=1.0, R=60, gloss=0.0, rim=1.0, shadow=True, outline=True, pattern=None):
        m = self.mask(fn)
        if m.max() <= 0: return m
        if shadow:   # тень слоя на то, что под ним
            sh = np.asarray(Image.fromarray((m * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(9 * K)), np.float32) / 255
            sh = np.roll(np.roll(sh, int(7 * K), 0), int(5 * K), 1)
            self.img = self.img * (1 - 0.35 * (sh * (1 - m))[..., None] * np.clip(self.cover, 0, 1)[..., None])
        d = distance_transform_edt(m > 0.5)
        hgt = np.sqrt(np.clip(d / (R * K), 0, 1)) * bulge * R * K * 0.8
        hgt = gaussian_filter(hgt.astype(np.float32), 2 * K)
        gy, gx = np.gradient(hgt)
        n = np.stack([-gx, -gy, np.ones_like(gx)], -1); n /= np.linalg.norm(n, axis=-1, keepdims=True)
        key = np.clip(n @ np.array([-0.45, -0.55, 0.7], np.float32), 0, 1)
        fill = np.clip(n @ np.array([0.3, 0.1, 0.95], np.float32), 0, 1)
        rl = np.clip(n @ np.array([0.92, -0.25, 0.1], np.float32), 0, 1) ** 2.5
        b = np.array(base, np.float32)
        if pattern is not None: b = b[None, None, :] * pattern[..., None]
        c = b * (0.22 + 0.78 * key[..., None] + 0.18 * fill[..., None]) + self.col * rl[..., None] * 0.75 * rim
        if gloss: c = c + (key ** 18)[..., None] * gloss
        self.img = self.img * (1 - m[..., None]) + c * m[..., None]
        self.cover = np.maximum(self.cover, m)
        if outline:
            e = np.asarray(Image.fromarray((m * 255).astype(np.uint8)).filter(ImageFilter.FIND_EDGES), np.float32) / 255
            e = np.asarray(Image.fromarray((np.clip(e * 2, 0, 1) * 255).astype(np.uint8)).filter(ImageFilter.MaxFilter(3)), np.float32) / 255
            self.img = self.img * (1 - 0.55 * e[..., None])
        return m

    def paint(self, fn, color, a=1.0, blur=0.0):   # плоская краска поверх (зрачки, губы, блики)
        m = self.mask(fn)
        if blur: m = np.asarray(Image.fromarray((m * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(blur * K)), np.float32) / 255
        self.img = self.img * (1 - a * m[..., None]) + np.array(color, np.float32) * a * m[..., None]

    def line(self, pts, w=3, a=255):
        self.ld.line([(x * K, y * K) for x, y in pts], fill=a, width=int(w * K), joint='curve')

    def save(self, cid):
        ln = np.asarray(self.lines.filter(ImageFilter.GaussianBlur(0.6 * K)), np.float32) / 255
        img = self.img * (1 - 0.75 * ln[..., None])
        vig = 1 - 0.35 * (((self.xx - 0.5) ** 2 + (self.yy - 0.5) ** 2) * 2)
        img = np.clip(img * vig[..., None], 0, 1) ** (1 / 1.05)
        Image.fromarray((img * 255).astype(np.uint8)).crop((90, 96, 934, 940)).resize((512, 512), Image.LANCZOS).save(os.path.join(OUT, 'portrait_%s.png' % cid))

def E(box): return lambda d: d.ellipse([v * K for v in box], fill=255)
def P(pts): return lambda d: d.polygon([(x * K, y * K) for x, y in pts], fill=255)
def R(box, r=0): return lambda d: d.rounded_rectangle([v * K for v in box], radius=r * K, fill=255)
def U(*fs):
    def f(d):
        for g in fs: g(d)
    return f

def face(p, skin, dx=0, s=1.0, eye=(0.35, 0.25, 0.15), brow=(0.25, 0.18, 0.12), lips=(0.62, 0.32, 0.3), ears=True, mood=0, browk=None):
    if browk is None: browk = mood
    """лицо в координатах 512: центр (256+dx, 230), масштаб s"""
    T = lambda x, y: (256 + dx + (x - 256) * s, 512 - (512 - y) * s)
    def t(pts): return [T(x, y) for x, y in pts]
    def tb(b): a = T(b[0], b[1]); c = T(b[2], b[3]); return (a[0], a[1], c[0], c[1])
    p.layer(R(tb((214, 300, 298, 392)), 20 * s), [c * 0.82 for c in skin], R=40)                     # шея
    if ears: p.layer(U(E(tb((162, 214, 192, 270))), E(tb((320, 214, 350, 270)))), skin, R=20)        # уши
    p.layer(P(t([(176, 190), (180, 270), (205, 318), (240, 338), (272, 338), (307, 318), (332, 270), (336, 190), (320, 130), (256, 112), (192, 130)])), skin, R=90, bulge=1.1)
    # глаза
    for ex in (222, 290):
        p.paint(E(tb((ex - 17, 222, ex + 17, 240))), (0.94, 0.93, 0.9))
        p.paint(E(tb((ex - 8, 222, ex + 8, 240))), eye)
        p.paint(E(tb((ex - 4, 226, ex + 4, 236))), (0.03, 0.03, 0.03))
        p.paint(E(tb((ex - 1, 225, ex + 3, 229))), (1, 1, 1))
        a, b = T(ex - 18, 222), T(ex + 18, 222); p.line([a, (a[0] + (b[0] - a[0]) / 2, a[1] - 5 * s), b], 3 * s)   # верхнее веко
    # брови
    for sx in (-1, 1):
        x0 = 256 + sx * 14; x1 = 256 + sx * 54
        y0 = 208 + browk * 6; y1 = 200 - browk * 2
        p.paint(P(t([(x0, y0), (x1, y1), (x1, y1 + 6), (x0, y0 + 8)])), brow)
    # нос: тень сбоку и ноздри
    p.paint(P(t([(262, 236), (270, 280), (258, 286), (252, 282)])), [c * 0.72 for c in skin], 0.7, blur=2)
    p.line([T(246, 284), T(256, 290), T(268, 284)], 2.5 * s, 170)
    # рот
    w = 26 if mood >= 0 else 22
    p.paint(P(t([(256 - w, 306), (256, 302), (256 + w, 306), (256, 314)])), lips)
    p.line([T(256 - w, 306), T(256, 309 + mood * 2), T(256 + w, 306 - mood * 3)], 2.5 * s, 200)
    return T

def bg_bust(p, color, pattern=None, dx=0, s=1.0, gloss=0.0):
    T = lambda x, y: (256 + dx + (x - 256) * s, 512 - (512 - y) * s)
    p.layer(P([T(x, y) for x, y in [(50, 512), (70, 418), (128, 376), (200, 356), (312, 356), (384, 376), (442, 418), (462, 512)]]), color, R=110, pattern=pattern, gloss=gloss)
    return T

def mentor():
    p = Pic((1.0, 0.68, 0.32)); skin = (0.86, 0.64, 0.5)
    plaid = ((np.floor(p.xx * 22) + np.floor(p.yy * 22)) % 2 * 0.25 + 0.75).astype(np.float32)
    bg_bust(p, (0.62, 0.16, 0.12), pattern=plaid)                                                    # клетчатая рубашка
    p.layer(U(P([(130, 512), (120, 430), (186, 396), (206, 512)]), P([(382, 512), (392, 430), (326, 396), (306, 512)]), R((150, 456, 362, 512), 6)), (0.2, 0.32, 0.52), R=40)   # комбинезон
    for x in (166, 346): p.paint(E((x - 8, 440, x + 8, 456)), (0.85, 0.75, 0.4))                   # пуговицы лямок
    face(p, skin, brow=(0.9, 0.9, 0.88), eye=(0.3, 0.4, 0.5), mood=1, browk=-1)
    p.layer(P([(188, 268), (324, 268), (330, 312), (300, 360), (256, 376), (212, 360), (182, 312)]), (0.86, 0.86, 0.84), R=40)   # борода
    p.layer(P([(222, 292), (256, 286), (290, 292), (296, 304), (256, 298), (216, 304)]), (0.92, 0.92, 0.9), R=10)   # усы
    p.paint(P([(236, 312), (276, 312), (266, 322), (246, 322)]), (0.45, 0.22, 0.2))
    p.layer(U(E((166, 104, 350, 184)), P([(166, 162), (352, 150), (380, 180), (170, 188)])), (0.36, 0.33, 0.3), R=50,
            pattern=(0.85 + 0.15 * np.sin(p.yy * 300)).astype(np.float32))                           # кепка-восьмиклинка
    for y in (170, 182): p.line([(196, y + 6), (230, y + 10)], 2, 120); p.line([(282, y + 10), (316, y + 6)], 2, 120)   # морщины
    p.save('mentor')

def shnur():
    p = Pic((0.45, 0.9, 0.45)); skin = (0.9, 0.72, 0.58)
    p.layer(P([(40, 512), (66, 400), (140, 352), (372, 352), (446, 400), (472, 512)]), (0.16, 0.42, 0.22), R=120)     # толстовка
    p.layer(P([(126, 512), (132, 300), (176, 166), (256, 126), (336, 166), (380, 300), (386, 512), (330, 512), (330, 300), (300, 200), (256, 180), (212, 200), (182, 300), (182, 512)]), (0.13, 0.36, 0.18), R=40)   # капюшон
    face(p, skin, eye=(0.35, 0.25, 0.12), brow=(0.18, 0.12, 0.08), mood=-1)
    p.layer(U(E((182, 116, 330, 196)), R((136, 158, 200, 180), 8)), (0.08, 0.08, 0.09), R=40, gloss=0.25)             # кепка козырьком назад
    p.paint(P([(196, 300), (226, 296), (232, 330), (210, 330)]), (0.25, 0.17, 0.1), 0.4, blur=4)                        # щетина
    p.paint(P([(286, 296), (316, 300), (302, 330), (280, 330)]), (0.25, 0.17, 0.1), 0.4, blur=4)
    p.layer(U(R((236, 380, 250, 470), 4), R((272, 380, 286, 470), 4)), (0.9, 0.9, 0.88), R=6)                         # шнурки
    p.layer(P([(200, 400), (256, 440), (312, 400), (316, 410), (256, 452), (196, 410)]), (0.85, 0.72, 0.3), R=6, gloss=0.6)   # цепь
    p.save('shnur')

def fox():
    p = Pic((1.0, 0.45, 0.2)); skin = (0.95, 0.78, 0.66); hair = (0.78, 0.28, 0.08)
    p.layer(P([(300, 170), (420, 230), (444, 380), (400, 440), (384, 300), (330, 220)]), hair, R=50)                  # хвост
    p.layer(E((152, 100, 360, 300)), hair, R=90)                                                                       # волосы сзади
    p.layer(P([(50, 512), (70, 418), (128, 376), (200, 356), (312, 356), (384, 376), (442, 418), (462, 512)]), (0.07, 0.07, 0.08), R=110, gloss=0.4)   # кожанка
    p.layer(U(P([(150, 400), (202, 338), (232, 400), (214, 512), (150, 512)]), P([(362, 400), (310, 338), (280, 400), (298, 512), (362, 512)])), (0.1, 0.1, 0.11), R=40, gloss=0.5)
    p.paint(U(P([(160, 450), (220, 430), (220, 442), (160, 462)]), P([(352, 450), (292, 430), (292, 442), (352, 462)])), (1.0, 0.45, 0.15))   # оранжевые полосы
    face(p, skin, eye=(0.25, 0.5, 0.3), brow=(0.5, 0.18, 0.06), lips=(0.75, 0.16, 0.14), mood=1, browk=0)
    for ex in (222, 290): p.line([(ex - 20, 222), (ex + 20, 220), (ex + 26, 214)], 4, 255)                            # стрелки
    p.layer(P([(176, 200), (190, 130), (256, 104), (330, 126), (342, 200), (320, 160), (270, 140), (220, 150), (186, 200)]), hair, R=30)   # чёлка
    p.paint(P([(246, 400), (266, 400), (262, 512), (250, 512)]), (0.7, 0.7, 0.72))                                    # молния
    p.save('fox')

def prof():
    p = Pic((0.35, 0.7, 1.0)); skin = (0.88, 0.7, 0.58)
    bg_bust(p, (0.1, 0.1, 0.12))
    p.layer(R((200, 338, 312, 392), 16), (0.13, 0.13, 0.15), R=20)                                                     # ворот водолазки
    face(p, skin, eye=(0.3, 0.4, 0.55), brow=(0.4, 0.38, 0.36), mood=0)
    p.layer(P([(232, 318), (280, 318), (274, 346), (238, 346)]), (0.5, 0.48, 0.45), R=10)                             # бородка
    p.layer(U(E((168, 108, 344, 200)), P([(174, 190), (168, 150), (196, 116), (300, 112), (340, 150), (342, 196), (326, 156), (250, 140), (200, 160)])), (0.55, 0.54, 0.52), R=50)   # седые волосы с пробором
    p.line([(232, 118), (220, 150)], 3, 200)
    for ex in (222, 290):                                                                                               # очки
        p.ld.rounded_rectangle([(ex - 28) * K, 214 * K, (ex + 28) * K, 248 * K], radius=10 * K, outline=255, width=int(5 * K))
    p.line([(250, 228), (262, 228)], 5); p.line([(194, 226), (170, 220)], 4); p.line([(318, 226), (342, 220)], 4)
    p.paint(U(R((198, 216, 214, 226), 3), R((266, 216, 282, 226), 3)), (1, 1, 1), 0.5)                                 # блик на стёклах
    p.save('prof')

def wolf():
    p = Pic((0.72, 0.5, 1.0)); skin = (0.92, 0.75, 0.62); hair = (0.88, 0.74, 0.4)
    for dx, s in ((-96, 0.8), (96, 0.8)):
        T = bg_bust(p, (0.36, 0.2, 0.55), dx=dx, s=s, gloss=0.2)
        p.paint(P([T(236, 380), T(276, 380), T(276, 512), T(236, 512)]), (0.95, 0.95, 0.95))                          # полоса комбинезона
        p.paint(P([T(150, 440), T(200, 400), T(200, 420), T(150, 460)]), (0.95, 0.95, 0.95))
        Tf = face(p, skin, dx=dx, s=s, eye=(0.25, 0.4, 0.6), brow=(0.6, 0.48, 0.25), mood=-1)
        p.layer(P([Tf(x, y) for x, y in [(176, 196), (184, 126), (256, 104), (328, 126), (336, 196), (320, 150), (256, 136), (192, 150)]]), hair, R=30)   # короткая стрижка
    p.save('wolf')

def baron():
    p = Pic((1.0, 0.25, 0.22)); skin = (0.84, 0.66, 0.54)
    bg_bust(p, (0.94, 0.94, 0.92))                                                                                      # рубашка
    p.layer(P([(242, 372), (270, 372), (264, 400), (278, 500), (256, 512), (234, 500), (248, 400)]), (0.62, 0.06, 0.07), R=14, gloss=0.4)   # галстук
    p.layer(U(P([(40, 512), (64, 412), (128, 372), (200, 356), (256, 440), (226, 512)]), P([(472, 512), (448, 412), (384, 372), (312, 356), (256, 440), (286, 512)])), (0.08, 0.08, 0.1), R=60, gloss=0.25)   # пиджак
    p.layer(U(P([(200, 356), (256, 440), (236, 470), (176, 380)]), P([(312, 356), (256, 440), (276, 470), (336, 380)])), (0.12, 0.12, 0.14), R=20, gloss=0.4)   # лацканы
    face(p, skin, eye=(0.2, 0.15, 0.1), brow=(0.1, 0.08, 0.07), lips=(0.55, 0.3, 0.28), mood=-1)
    p.layer(R((188, 214, 324, 250), 10), (0.04, 0.04, 0.05), R=12, gloss=1.2)                                           # тёмные очки
    p.paint(R((200, 218, 236, 226), 3), (0.6, 0.62, 0.7), 0.5)
    p.layer(U(E((164, 98, 348, 196)), P([(170, 196), (172, 140), (256, 92), (340, 140), (342, 196), (322, 150), (256, 128), (190, 150)])), (0.07, 0.065, 0.06), R=40, gloss=0.5)   # зачёс назад
    p.paint(U(P([(172, 150), (186, 140), (188, 196), (174, 196)]), P([(340, 150), (326, 140), (324, 196), (338, 196)])), (0.55, 0.55, 0.55), 0.8)   # седые виски
    p.paint(P([(226, 296), (256, 290), (286, 296), (286, 300), (256, 296), (226, 300)]), (0.08, 0.07, 0.06))           # тонкие усы
    p.save('baron')

if __name__ == '__main__':
    for fn in (mentor, shnur, fox, prof, wolf, baron): fn(); print('портрет', fn.__name__)
    ks = ['mentor', 'shnur', 'fox', 'prof', 'wolf', 'baron']
    ims = [Image.open(os.path.join(OUT, 'portrait_%s.png' % k)).resize((256, 256)) for k in ks]
    sheet = Image.new('RGB', (256 * len(ims), 256))
    for i, im in enumerate(ims): sheet.paste(im, (256 * i, 0))
    sheet.save(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'shots', 'portraits_sheet.png'))
