# Логотип VELOXA: жирные наклонные буквы с градиентом, тёмный контур, толстая белая обводка, тень,
# плашка RACING; значок (буква V в щите) для окна и exe. Шрифт — Russo One (OFL).
import os, sys, numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter
from scipy import ndimage

GEN = os.path.dirname(os.path.abspath(__file__))
FONT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(GEN, '..', 'dl', 'RussoOne-Regular.ttf')
OUT = sys.argv[2] if len(sys.argv) > 2 else os.path.join(GEN, 'out', 'logo')
os.makedirs(OUT, exist_ok=True)

def text_mask(text, size, track=0.0):
    f = ImageFont.truetype(FONT, size)
    w = sum(f.getbbox(ch)[2] for ch in text) + int(track * size * (len(text) - 1)) + size
    im = Image.new('L', (w, int(size * 1.5)), 0); d = ImageDraw.Draw(im); x = size // 2
    for ch in text: d.text((x, size * 0.15), ch, font=f, fill=255); x += f.getbbox(ch)[2] + int(track * size)
    return im.crop(im.getbbox())

def shear(im, k=0.22):
    w, h = im.size; pad = int(h * k) + 2
    return im.transform((w + pad, h), Image.AFFINE, (1, k, -pad, 0, 1, 0), Image.BICUBIC)

def dilate(a, r):   # круглое расширение маски на r пикселей (по расстоянию)
    d = ndimage.distance_transform_edt(a < 128)
    return np.clip((r + 0.5 - d) * 255, 0, 255).astype(np.uint8)

def grad(h, w, top, bot, mid=None):
    t = np.linspace(0, 1, h)[:, None, None]
    top, bot = np.array(top, float), np.array(bot, float)
    g = top + (bot - top) * t
    if mid is not None:   # «полоса горизонта» — блик хрома по середине
        m = np.array(mid, float); band = np.exp(-((t - 0.52) / 0.06) ** 2); g = g * (1 - band) + m * band
    return np.broadcast_to(g, (h, w, 3))

def layer(alpha, rgb):
    h, w = alpha.shape; out = np.zeros((h, w, 4), np.uint8)
    out[..., :3] = rgb if np.ndim(rgb) == 3 else np.array(rgb, np.uint8)
    out[..., 3] = alpha; return Image.fromarray(out, 'RGBA')

def logo(W=2400):
    S = 4   # рисуем крупно, потом уменьшаем (гладкие края)
    big = shear(text_mask('VELOXA', 300 * S // 2, track=0.02))
    M = np.asarray(big)
    pad = 60 * S // 2; M = np.pad(M, ((pad, pad * 3), (pad * 2, pad * 2)))
    h, w = M.shape
    inner = dilate(M, 7 * S // 2)    # тёмный контур
    outer = dilate(M, 24 * S // 2)   # толстая белая обводка
    # плашка RACING под словом, наклонная, на ширину слова
    ys, xs = np.nonzero(M > 128); x0, x1, y1 = xs.min(), xs.max(), ys.max()
    bh = int((y1 - ys.min()) * 0.30); by = y1 + int(bh * 0.55); bx0 = x0 + int((x1 - x0) * 0.30); bx1 = x1 - int(bh * 0.1)
    bar = Image.new('L', (w, h), 0); k = 0.22 * bh
    ImageDraw.Draw(bar).polygon([(bx0 + k, by), (bx1 + k, by), (bx1, by + bh), (bx0, by + bh)], fill=255)
    B = np.asarray(bar)
    rt = shear(text_mask('RACING', int(bh * 0.62), track=0.32)); rt = np.asarray(rt)
    R = np.zeros_like(M); ry = by + (bh - rt.shape[0]) // 2; rx = bx0 + ((bx1 - bx0) - rt.shape[1]) // 2 + int(k * 0.5)
    R[ry:ry + rt.shape[0], rx:rx + rt.shape[1]] = rt
    outer = np.maximum(outer, dilate(B, 18 * S // 2)); inner_b = dilate(B, 5 * S // 2)
    # слои снизу вверх: тень, белая обводка, тёмный контур, заливка букв (красно-оранжевый градиент с бликом), плашка, текст плашки
    shadow = Image.fromarray(outer).filter(ImageFilter.GaussianBlur(10 * S // 2)); sh = np.asarray(shadow).astype(float) * 0.55
    img = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    off = (10 * S // 2, 16 * S // 2)
    shl = layer(np.roll(np.roll(sh.astype(np.uint8), off[1], 0), off[0], 1), (5, 8, 16)); img.alpha_composite(shl)
    img.alpha_composite(layer(outer, (255, 255, 255)))
    img.alpha_composite(layer(np.maximum(inner, inner_b), (12, 18, 38)))
    ys2 = np.nonzero(M.max(1) > 0)[0]; t0, t1 = ys2.min(), ys2.max()
    g = np.zeros((h, w, 3)); g[t0:t1 + 1] = grad(t1 - t0 + 1, w, (255, 214, 64), (214, 28, 18), mid=(255, 246, 214))
    img.alpha_composite(layer(M, g.astype(np.uint8)))
    # блик по верхней кромке букв
    edge = np.clip(M.astype(float) - np.roll(M, 10 * S // 2, 0), 0, 255) * 0.45
    img.alpha_composite(layer(edge.astype(np.uint8), (255, 255, 255)))
    gb = np.zeros((h, w, 3)); gb[by:by + bh] = grad(bh, w, (30, 44, 80), (10, 16, 34))
    img.alpha_composite(layer(B, gb.astype(np.uint8)))
    img.alpha_composite(layer(R, (255, 255, 255)))
    img = img.crop(img.getbbox())
    return img.resize((W, int(W * img.size[1] / img.size[0])), Image.LANCZOS)

def icon(N=512):
    S = 4; n = N * S; m = Image.new('L', (n, n), 0); d = ImageDraw.Draw(m)
    # щит со скошенными углами
    c = n * 0.16; pts = [(c, n * 0.06), (n - c, n * 0.06), (n * 0.94, n * 0.06 + c), (n * 0.94, n * 0.62), (n * 0.5, n * 0.94), (n * 0.06, n * 0.62), (n * 0.06, n * 0.06 + c)]
    d.polygon(pts, fill=255); shield = np.asarray(m)
    v = shear(text_mask('V', int(n * 0.62)), 0.18); V = np.zeros((n, n), np.uint8); vv = np.asarray(v)
    y = int(n * 0.47 - vv.shape[0] / 2); x = (n - vv.shape[1]) // 2; V[y:y + vv.shape[0], x:x + vv.shape[1]] = vv
    img = Image.new('RGBA', (n, n), (0, 0, 0, 0))
    img.alpha_composite(layer(dilate(shield, int(n * 0.035)), (255, 255, 255)))
    img.alpha_composite(layer(shield, grad(n, n, (34, 50, 92), (8, 12, 28)).astype(np.uint8)))
    img.alpha_composite(layer(dilate(V, int(n * 0.03)), (255, 255, 255)))
    img.alpha_composite(layer(V, grad(n, n, (255, 214, 64), (214, 28, 18), mid=(255, 246, 214)).astype(np.uint8)))
    return img.resize((N, N), Image.LANCZOS)

if __name__ == '__main__':
    L = logo(); L.save(os.path.join(OUT, 'logo.png'))
    I = icon(512); I.save(os.path.join(OUT, 'icon.png'))
    I.save(os.path.join(OUT, 'icon.ico'), sizes=[(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)])
    prev = Image.new('RGBA', (L.size[0] + 200, L.size[1] + 200), (40, 46, 58, 255)); prev.alpha_composite(L, (100, 100))
    prev.convert('RGB').save(os.path.join(OUT, 'logo_preview.jpg'), quality=92)
    print(L.size, 'ok')
