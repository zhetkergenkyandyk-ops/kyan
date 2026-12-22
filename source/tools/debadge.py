# Убрать надписи и эмблемы производителей с текстур машины: кольца (боковина шины, центр колпака) — медиана по углу
# на каждом радиусе (рельеф кольца остаётся, буквы исчезают); прямоугольники — заливка цветом соседней поверхности.
# Сохраняет без потерь: .webp — WebP lossless, .jpg/.png — PNG (движок узнаёт формат по содержимому).
import sys, io, numpy as np
from PIL import Image

def load(p): return np.asarray(Image.open(p).convert('RGB'), np.float32)

def save(p, a):
    im = Image.fromarray(np.clip(a + 0.5, 0, 255).astype(np.uint8))
    if p.endswith('.webp'): im.save(p, 'WEBP', lossless=True, quality=100, method=6)
    else:
        b = io.BytesIO(); im.save(b, 'PNG', optimize=True); open(p, 'wb').write(b.getvalue())

def ring_median(a, cx, cy, r0, r1, normal=False):
    H, W, _ = a.shape; yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
    dx, dy = xx - cx, yy - cy; r = np.sqrt(dx * dx + dy * dy); th = np.arctan2(dy, dx)
    out = a.copy(); ri = np.round(r).astype(int)
    best = None
    for sg in ((1, -1) if normal else (1,)):
        res = a.copy(); var = 0.0
        if normal:
            v = a / 127.5 - 1; c, s = np.cos(th), np.sin(th) * sg
            nr = v[..., 0] * c + v[..., 1] * s; nt = -v[..., 0] * s + v[..., 1] * c
        for k in range(int(r0), int(r1) + 1):
            m = ri == k
            if not m.any(): continue
            if normal:
                mr, mt, mz = np.median(nr[m]), np.median(nt[m]), np.median(v[..., 2][m])
                var += float(np.var(nr[m]))
                cc, ss = c[m], s[m]
                x = mr * cc - mt * ss; y = mr * ss + mt * cc
                res[m] = (np.stack([x, y, np.full_like(x, mz)], -1) + 1) * 127.5
            else: res[m] = np.median(a[m], axis=0)
        if best is None or var < best[0]: best = (var, res)
    out = best[1]
    # мягкий переход на краях кольца
    w = np.clip(np.minimum(r - r0 + 2, r1 + 2 - r) / 3.0, 0, 1)[..., None]
    return a * (1 - w) + out * w

def fill_rect(a, x0, y0, x1, y1, src):
    sx0, sy0, sx1, sy1 = src; patch = a[sy0:sy1, sx0:sx1]
    col = np.median(patch.reshape(-1, 3), axis=0)
    rng = np.random.default_rng(1); n = (rng.random((y1 - y0, x1 - x0, 1)) - 0.5) * 6
    a[y0:y1, x0:x1] = col + n
    return a

if __name__ == '__main__':
    print('использование: из скрипта сборки')
