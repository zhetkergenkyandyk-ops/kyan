# Нашивки карьеры (как вышитые шевроны): форма по типу заезда, поле — цвет главы, вышитый рисунок трассы, кант гладью,
# пунктир строчки, лента с названием. По заездам из game/scripts/career.lua → game/tex/patches/<id>.png (PNG без потерь).
import os, re, math, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter

GAME = os.environ.get('GAME', '/tmp/claude-0/s/276993531840/scratchpad/game')
FONT = '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'
S = 512   # рисуем вдвое крупнее, потом уменьшаем
CH_COL = [(0.16, 0.42, 0.2), (0.42, 0.14, 0.5), (0.12, 0.3, 0.55), (0.55, 0.12, 0.1), (0.1, 0.1, 0.12)]
MEDAL = [(0.98, 0.76, 0.26), (0.86, 0.88, 0.92), (0.86, 0.5, 0.24)]
CH_ACC = [(0.62, 0.95, 0.5), (1.0, 0.55, 0.25), (0.45, 0.8, 1.0), (1.0, 0.85, 0.3), (1.0, 0.3, 0.25)]

def shape(kind):
    im = Image.new('L', (S, S), 0); d = ImageDraw.Draw(im); c = S / 2; R = S * 0.46
    if kind == 'race': d.ellipse([c - R, c - R, c + R, c + R], fill=255)
    elif kind == 'sprint': d.polygon([(c + R * math.cos(a), c + R * math.sin(a)) for a in [math.pi / 6 + k * math.pi / 3 for k in range(6)]], fill=255)
    elif kind == 'duel':
        d.polygon([(c - R * 0.86, c - R * 0.9), (c + R * 0.86, c - R * 0.9), (c + R * 0.86, c + R * 0.38), (c, c + R), (c - R * 0.86, c + R * 0.38)], fill=255)
        d.ellipse([c - R * 0.86, c - R * 0.55, c + R * 0.86, c + R * 0.75], fill=255)
    else:   # босс: звезда-медаль с зубцами
        pts = []
        for k in range(32):
            a = k / 32 * 2 * math.pi - math.pi / 2; r = R * (1.0 if k % 2 == 0 else 0.88); pts.append((c + r * math.cos(a), c + r * math.sin(a)))
        d.polygon(pts, fill=255)
    return np.asarray(im, float) / 255

def icon(track, boss):
    im = Image.new('L', (S, S), 0); d = ImageDraw.Draw(im); c = S / 2; y0 = S * 0.43
    def tri(cx, cy, w, h): d.polygon([(cx - w / 2, cy + h / 2), (cx + w / 2, cy + h / 2), (cx, cy - h / 2)], fill=255)
    if boss:
        d.polygon([(c - 110, y0 + 40), (c + 110, y0 + 40), (c + 120, y0 - 60), (c + 60, y0 - 10), (c, y0 - 85), (c - 60, y0 - 10), (c - 120, y0 - 60)], fill=255)
        d.rectangle([c - 110, y0 + 52, c + 110, y0 + 74], fill=255)
        for x in (-120, 0, 120): d.ellipse([c + x - 14, y0 - (85 if x == 0 else 60) - 26, c + x + 14, y0 - (85 if x == 0 else 60) + 2], fill=255)
    elif track in ('alpine', 'pines'):
        tri(c - 50, y0 + 10, 190, 150); tri(c + 60, y0 + 25, 160, 120)
        if track == 'pines':
            for x in (-120, 110): tri(c + x, y0 + 40, 50, 110)
    elif track == 'frozen':
        for k in range(6):
            a = k * math.pi / 3; x1, y1 = c + 110 * math.cos(a), y0 + 110 * math.sin(a)
            d.line([(c, y0), (x1, y1)], fill=255, width=20)
            for f in (0.55, 0.8):
                xm, ym = c + 110 * f * math.cos(a), y0 + 110 * f * math.sin(a)
                for s in (-1, 1): d.line([(xm, ym), (xm + 34 * math.cos(a + s * 0.8), ym + 34 * math.sin(a + s * 0.8))], fill=255, width=14)
    elif track == 'autumn':
        pts = []
        for k in range(40):
            t = k / 40 * 2 * math.pi; r = 100 * (0.55 + 0.45 * abs(math.sin(2.5 * t))) * (1 - 0.3 * math.sin(t))
            pts.append((c + r * math.sin(t), y0 - r * math.cos(t)))
        d.polygon(pts, fill=255); d.line([(c, y0 + 40), (c, y0 + 130)], fill=255, width=16)
    elif track in ('coast', 'lakes'):
        for k in range(3):
            yy = y0 - 40 + k * 50
            d.line([(c - 130 + x, yy + 22 * math.sin(x / 26)) for x in range(0, 261, 6)], fill=255, width=20, joint='curve')
        if track == 'lakes': d.ellipse([c + 50, y0 - 140, c + 120, y0 - 70], fill=255)
    elif track in ('canyon', 'dunes'):
        d.ellipse([c - 60, y0 - 110, c + 60, y0 + 10], fill=255)
        for k in range(12):
            a = k * math.pi / 6; d.line([(c + 75 * math.cos(a), y0 - 50 + 75 * math.sin(a)), (c + 100 * math.cos(a), y0 - 50 + 100 * math.sin(a))], fill=255, width=12)
        d.polygon([(c - 150, y0 + 110), (c - 70, y0 + 40), (c, y0 + 80), (c + 80, y0 + 30), (c + 150, y0 + 110)], fill=255)
    elif track == 'neon':
        for x, h in ((-130, 120), (-85, 200), (-35, 150), (15, 240), (65, 170), (110, 130)):
            d.rectangle([c + x, y0 + 110 - h, c + x + 40, y0 + 110], fill=255)
    elif track == 'port':
        d.line([(c, y0 - 120), (c, y0 + 110)], fill=255, width=26); d.ellipse([c - 30, y0 - 160, c + 30, y0 - 100], outline=255, width=18)
        d.line([(c - 70, y0 - 70), (c + 70, y0 - 70)], fill=255, width=20)
        d.arc([c - 120, y0 - 20, c + 120, y0 + 140], 10, 170, fill=255, width=24)
    elif track == 'gp':
        for i in range(4):
            for j in range(3):
                if (i + j) % 2 == 0: d.rectangle([c - 100 + i * 50, y0 - 90 + j * 50, c - 50 + i * 50, y0 - 40 + j * 50], fill=255)
        d.rectangle([c - 112, y0 - 90, c - 98, y0 + 130], fill=255)
        d.rectangle([c - 100, y0 - 90, c + 100, y0 + 60], outline=255, width=8)
    elif track in ('jungle', 'miami'):
        d.line([(c + 30 - 50 * (t / 10) ** 2, y0 + 130 - t * 20) for t in range(11)], fill=255, width=28, joint='curve')
        top = np.array((c - 20.0, y0 - 70.0))
        for a, L, bend in ((-170, 150, 0.9), (-140, 130, 0.6), (-100, 110, 0.3), (-60, 120, -0.3), (-25, 140, -0.6), (5, 150, -0.9), (-80, 70, 0.0)):
            a = math.radians(a); pts_l, pts_r = [], []
            for k in range(13):
                t = k / 12; ang = a + bend * t * 0.9 * (1 if math.cos(a) < 0 else 1)
                px = top[0] + L * t * math.cos(a); py = top[1] + L * t * math.sin(a) + 70 * t * t
                w = 26 * math.sin(math.pi * min(t * 1.1, 1)) ** 0.7
                nx, ny = -math.sin(a), math.cos(a)
                pts_l.append((px + nx * w, py + ny * w)); pts_r.append((px - nx * w, py - ny * w))
            d.polygon(pts_l + pts_r[::-1], fill=255)
        if track == 'miami': d.ellipse([c + 60, y0 - 150, c + 140, y0 - 70], fill=255)
    elif track == 'sf':
        for x in (-80, 80):
            d.rectangle([c + x - 14, y0 - 130, c + x + 14, y0 + 100], fill=255)
            d.rectangle([c + x - 26, y0 - 100, c + x + 26, y0 - 88], fill=255)
        d.rectangle([c - 150, y0 + 30, c + 150, y0 + 48], fill=255)
        d.arc([c - 80, y0 - 260, c + 80, y0 + 60], 20, 160, fill=255, width=10)
        d.line([(c - 80, y0 - 130), (c - 150, y0 + 30)], fill=255, width=10); d.line([(c + 80, y0 - 130), (c + 150, y0 + 30)], fill=255, width=10)
    else:
        d.ellipse([c - 80, y0 - 80, c + 80, y0 + 80], fill=255)
    return np.asarray(im, float) / 255

def ribbon(text, y=0.7):
    im = Image.new('L', (S, S), 0); d = ImageDraw.Draw(im); c = S / 2; y = S * y
    d.polygon([(c - 200, y - 34), (c + 200, y - 34), (c + 212, y + 34), (c - 212, y + 34)], fill=255)
    tx = Image.new('L', (S, S), 0); dt = ImageDraw.Draw(tx)
    fs = 44
    while fs > 18:
        f = ImageFont.truetype(FONT, fs); bb = dt.textbbox((0, 0), text, font=f)
        if bb[2] - bb[0] <= 340: break
        fs -= 2
    dt.text((c - (bb[2] - bb[0]) / 2 - bb[0], y - (bb[3] - bb[1]) / 2 - bb[1]), text, font=f, fill=255)
    return np.asarray(im, float) / 255, np.asarray(tx, float) / 255

def blur(a, r): return np.asarray(Image.fromarray((a * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(r)), float) / 255

def make(ev, chap, out, medal):
    kind = 'boss' if ev['type'] == 'boss' else ev['type']
    sh = shape(kind)
    inner = blur(sh, 9) > 0.98   # кант: полоса у края
    border = np.clip(sh - inner, 0, 1)
    ic = icon(ev['track'], kind == 'boss')
    if kind == 'duel':   # щит: рисунок мельче и выше, лента над остриём
        im = Image.fromarray((ic * 255).astype(np.uint8)).resize((int(S * 0.8), int(S * 0.8)), Image.LANCZOS); big = Image.new('L', (S, S), 0)
        big.paste(im, (int(S * 0.1), int(S * 0.04))); ic = np.asarray(big, float) / 255
    ic = ic * inner
    rb, tx = ribbon(ev['title'].upper(), 0.62 if kind == 'duel' else 0.7); rb = rb * inner; tx = tx * rb
    yy, xx = np.mgrid[0:S, 0:S].astype(float); rng = np.random.default_rng(abs(hash(ev['id'])) % 2 ** 32)
    nz = blur(rng.random((S, S)), 1.2)
    field = np.array(CH_COL[chap]); acc = np.array(CH_ACC[chap]); cream = np.array((0.95, 0.92, 0.84))
    twill = 0.92 + 0.08 * np.sin((xx + yy) * 1.6)                        # саржа ткани
    stitch_v = 0.86 + 0.14 * np.sin(yy * 2.4 + nz * 3)                   # гладь рисунка — горизонтальные стежки
    ang = np.arctan2(yy - S / 2, xx - S / 2); stitch_b = 0.82 + 0.18 * np.sin(ang * 260)   # кант — радиальные стежки
    col = field[None, None, :] * (twill * (0.9 + 0.2 * nz))[..., None]
    gold = np.array(MEDAL[medal])
    col = col * (1 - border[..., None]) + (gold * 0.9)[None, None, :] * (stitch_b * border)[..., None] * 1.0 + col * 0
    col = col * (1 - rb[..., None]) + (field * 0.45)[None, None, :] * rb[..., None] * stitch_v[..., None]
    col = col * (1 - ic[..., None]) + acc[None, None, :] * (stitch_v * ic)[..., None]
    col = col * (1 - tx[..., None]) + cream[None, None, :] * tx[..., None]
    # пунктир строчки по внутреннему контуру
    ring = (blur(sh, 16) > 0.98).astype(float); ring = np.clip(blur(inner.astype(float), 1) - blur(ring, 1), 0, 1)
    ring = (ring > 0.35) & (ring < 0.75)
    dash = (np.sin(ang * 120) > 0.1) if kind in ('race', 'boss') else (np.sin((xx + yy) * 0.35) > 0)
    st = (ring & dash).astype(float)
    col = col * (1 - st[..., None] * 0.9) + gold[None, None, :] * st[..., None] * 0.9
    # объём: высота (кант и рисунок выпуклые) → свет сверху-слева
    hgt = blur(sh, 3) * 0.5 + blur(border, 2) * 0.9 + blur(ic, 2) * 0.7 + blur(rb, 2) * 0.4 + blur(tx, 1) * 0.3
    gy, gx = np.gradient(hgt * 12)
    light = np.clip(1.0 + (-gx * 0.7 - gy * 0.7) * 0.6, 0.55, 1.4)
    col = np.clip(col * light[..., None], 0, 1)
    # тень под нашивкой
    shadow = blur(sh, 8) * 0.55; shadow = np.roll(np.roll(shadow, 6, 0), 4, 1)
    a = np.clip(sh + shadow * (1 - sh), 0, 1)
    rgb = col * sh[..., None] / np.maximum(a, 1e-3)[..., None]
    img = np.dstack([np.clip(rgb, 0, 1), a])
    Image.fromarray((img * 255 + 0.5).astype(np.uint8), 'RGBA').resize((256, 256), Image.LANCZOS).save(out, optimize=True)

def events():
    src = open(os.path.join(GAME, 'scripts', 'career.lua'), encoding='utf-8').read()
    out = []; chap = -1
    for line in src.splitlines():
        if re.match(r'\s*\{ id = "\w+", name = ', line): chap += 1
        m = re.search(r'\{id = "(\w+)", type = "(\w+)", track = "(\w+)".*?title = "([^"]+)"', line)
        if m: out.append((dict(id=m.group(1), type=m.group(2), track=m.group(3), title=m.group(4).replace('Босс: ', '').replace('Финал: ', '')), chap))
    return out

if __name__ == '__main__':
    d = os.path.join(GAME, 'tex', 'patches'); os.makedirs(d, exist_ok=True)
    for f in os.listdir(d): os.remove(os.path.join(d, f))
    evs = events()
    for ev, ch in evs:
        for m in range(3): make(ev, ch, os.path.join(d, '%s_%d.png' % (ev['id'], m + 1)), m)
    print('нашивок', len(evs))
