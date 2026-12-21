# Процедурные бесшовные PBR-текстуры (numpy): шум, ячейки, карты нормалей
import numpy as np, os, io
from PIL import Image, ImageDraw, ImageFont, ImageFilter
from scipy.spatial import cKDTree

RNG = np.random.default_rng(12345)
FONT = None
for f in ['/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf', '/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf']:
    if os.path.exists(f): FONT = f; break

def vnoise(n, f, seed):
    r = np.random.default_rng(seed); g = r.random((f, f))
    x = np.arange(n) * f / n; x0 = np.floor(x).astype(int); t = x - x0; t = t * t * (3 - 2 * t); x1 = (x0 + 1) % f; x0 %= f
    a = g[x0][:, x0] * (1 - t)[None, :] + g[x0][:, x1] * t[None, :]
    b = g[x1][:, x0] * (1 - t)[None, :] + g[x1][:, x1] * t[None, :]
    return a * (1 - t)[:, None] + b * t[:, None]

def fbm(n, f0, oct, seed, gain=0.5):
    s = np.zeros((n, n)); amp = 1; tot = 0; f = f0
    for o in range(oct):
        if f > n: break
        s += vnoise(n, f, seed + o * 101) * amp; tot += amp; amp *= gain; f *= 2
    return s / tot

def ridged(n, f0, oct, seed):
    s = np.zeros((n, n)); amp = 1; tot = 0; f = f0
    for o in range(oct):
        if f > n: break
        v = 1 - np.abs(vnoise(n, f, seed + o * 77) * 2 - 1); s += v * v * amp; tot += amp; amp *= .5; f *= 2
    return s / tot

def cells(n, count, seed, jitter_scale=1.0):
    """Ячейки Вороного (бесшовные): F1, F2 (в долях размера), id ячейки"""
    r = np.random.default_rng(seed); pts = r.random((count, 2))
    tiles = np.concatenate([pts + [dx, dy] for dx in (-1, 0, 1) for dy in (-1, 0, 1)])
    ids = np.tile(np.arange(count), 9)
    tree = cKDTree(tiles)
    yy, xx = np.mgrid[0:n, 0:n] / n
    q = np.stack([xx.ravel(), yy.ravel()], 1)
    d, i = tree.query(q, k=2)
    return d[:, 0].reshape(n, n), d[:, 1].reshape(n, n), ids[i[:, 0]].reshape(n, n)

def blur(a, r):
    if r <= 0: return a
    im = Image.fromarray(np.clip(a * 65535, 0, 65535).astype(np.uint16).astype(np.int32).astype(np.float32)) if False else None
    # бесшовное размытие: свёртка через FFT с гауссом
    n0, n1 = a.shape; ky = np.fft.fftfreq(n0)[:, None]; kx = np.fft.fftfreq(n1)[None, :]
    g = np.exp(-2 * (np.pi * r) ** 2 * (kx ** 2 + ky ** 2))
    return np.real(np.fft.ifft2(np.fft.fft2(a) * g))

def normal_from_height(h, strength):
    dx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * strength
    dy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * strength
    nz = np.ones_like(h); l = np.sqrt(dx * dx + dy * dy + 1)
    nrm = np.stack([-dx / l, dy / l, nz / l], -1)   # OpenGL-стиль (Y вверх)
    return ((nrm * .5 + .5) * 255).clip(0, 255).astype(np.uint8)

def to8(a): return (np.clip(a, 0, 1) * 255 + .5).astype(np.uint8)

def save_rgb(path, rgb, q=92):
    im = Image.fromarray(to8(rgb) if rgb.dtype != np.uint8 else rgb, 'RGB')
    if path.endswith('.png'): im.save(path, optimize=True)
    else: im.save(path, quality=q, subsampling=0)
def save_rgba(path, rgb, a):
    arr = np.dstack([to8(rgb) if rgb.dtype != np.uint8 else rgb, to8(a)]); Image.fromarray(arr, 'RGBA').save(path, optimize=True)
def orm(ao, rough, metal): return np.dstack([ao, rough, metal])

def lerp(a, b, t): t = np.asarray(t)[..., None] if np.ndim(t) == 2 else t; return a + (np.asarray(b) - a) * t
def col(c): return np.asarray(c, float)

# ---------------------------------------------------------------- асфальт и дорожная разметка
def asphalt(n, seed, base=(0.11, 0.11, 0.115), wet=False):
    d1, d2, cid = cells(n, int(n * n / 90), seed)          # мелкий щебень
    stone = np.clip((d2 - d1) * n / 3, 0, 1)                # края камешков
    cv = np.random.default_rng(seed + 1).random(cid.max() + 1)[cid]
    h = stone * (0.6 + 0.4 * cv) + fbm(n, 8, 6, seed + 2) * 0.6
    tone = fbm(n, 4, 6, seed + 3); spots = np.clip((fbm(n, 6, 5, seed + 4) - .62) * 5, 0, 1)
    v = col(base)[None, None] * (0.75 + 0.5 * tone[..., None]) * (0.8 + 0.45 * (cv[..., None] * stone[..., None]))
    v = v * (1 - 0.35 * spots[..., None])                   # тёмные пятна (масло, заплатки)
    light = np.clip((cv - .93) * 14, 0, 1) * stone           # светлые камешки
    v = v + light[..., None] * 0.12
    rough = 0.82 - 0.18 * spots - 0.1 * stone * cv
    if wet: rough = np.clip(rough * 0.35 + 0.02 * fbm(n, 16, 4, seed + 9), 0.04, 1); v = v * 0.72
    return v, h, rough

def road_texture(out, n=2048, kind='line', seed=1, wet=False, base=(0.11, 0.11, 0.115)):
    """Покрытие дороги: u — поперёк (0..1 = вся ширина), v — вдоль (1 повтор = длина плитки)."""
    v, h, rough = asphalt(n, seed, base, wet)
    u = (np.arange(n) + .5) / n; vv = (np.arange(n) + .5) / n
    U, V = np.meshgrid(u, vv)
    # колея: тёмные отполированные полосы
    for c in (0.28, 0.72) if kind == 'line' else (0.3, 0.5, 0.7):
        g = np.exp(-((U - c) / 0.07) ** 2); v = v * (1 - 0.18 * g[..., None]); rough = rough - 0.12 * g
    paint = np.zeros((n, n)); wear = fbm(n, 32, 4, seed + 20)
    def stripe(c, w, dash=None):
        m = (np.abs(U - c) < w / 2).astype(float)
        if dash: m *= ((V * dash[0]) % 1 < dash[1])
        return m
    if kind == 'line':
        paint = np.maximum(paint, stripe(0.035, 0.012)); paint = np.maximum(paint, stripe(0.965, 0.012))
        paint = np.maximum(paint, stripe(0.5, 0.012, (1, 0.5)))
    elif kind == 'circuit':
        paint = np.maximum(paint, stripe(0.012, 0.012)); paint = np.maximum(paint, stripe(0.988, 0.012))
    elif kind == 'city':
        paint = np.maximum(paint, stripe(0.03, 0.01)); paint = np.maximum(paint, stripe(0.97, 0.01))
        paint = np.maximum(paint, stripe(0.495, 0.007)); paint = np.maximum(paint, stripe(0.505, 0.007))
    paint = blur(paint, 0.6) * np.clip(0.55 + wear * 0.8, 0, 1)
    pcol = col((0.86, 0.85, 0.8)) if kind != 'city' else col((0.85, 0.78, 0.45))
    v = v * (1 - paint[..., None]) + pcol * paint[..., None]
    rough = rough * (1 - paint) + 0.55 * paint
    h = h + paint * 0.4
    save_rgb(out + '_albedo.jpg', np.clip(v, 0, 1)); save_rgb(out + '_normal.jpg', normal_from_height(h, 3.0))
    save_rgb(out + '_orm.jpg', orm(np.clip(0.75 + 0.25 * h / h.max(), 0, 1), np.clip(rough, 0.03, 1), np.zeros_like(h)))

def generic(out, n, albedo, h, rough, metal=None, nstr=2.0, ao=None):
    save_rgb(out + '_albedo.jpg', np.clip(albedo, 0, 1)); save_rgb(out + '_normal.jpg', normal_from_height(h, nstr))
    if ao is None: ao = np.clip(0.7 + 0.3 * (h - h.min()) / (np.ptp(h) + 1e-6), 0, 1)
    save_rgb(out + '_orm.jpg', orm(ao, np.clip(rough, 0.02, 1), metal if metal is not None else np.zeros_like(h)))

def curb(out, n=512, seed=3, c1=(0.75, 0.06, 0.05), c2=(0.92, 0.92, 0.9)):
    """Поребрик: полосы вдоль v (1 повтор = 2 полосы)"""
    V = np.mgrid[0:n, 0:n][0] / n
    s = ((V * 2) % 1 < .5).astype(float); s = blur(s, 0.8)
    dirt = fbm(n, 8, 5, seed); scuff = np.clip((fbm(n, 16, 4, seed + 1) - .55) * 3, 0, 1)
    a = lerp(col(c1)[None, None] * np.ones((n, n, 3)), col(c2), s) * (0.85 + 0.25 * dirt[..., None])
    a = a * (1 - 0.45 * scuff[..., None]) + col((0.05, 0.05, 0.05)) * 0.45 * scuff[..., None]
    h = fbm(n, 32, 4, seed + 2) * 0.3 + (1 - np.abs(((V * 2) % 1) * 2 - 1)) * 0.0
    generic(out, n, a, h, 0.55 + 0.25 * dirt + 0.2 * scuff, nstr=2)

def concrete(out, n=1024, seed=5, tint=(0.62, 0.61, 0.58), stripes=None, rough=0.85):
    t = fbm(n, 4, 7, seed); pores = np.clip((fbm(n, 64, 3, seed + 1) - 0.6) * 4, 0, 1)
    stain = np.clip((fbm(n, 3, 5, seed + 2) - 0.55) * 2.5, 0, 1)
    V = np.mgrid[0:n, 0:n][0] / n
    streak = np.clip(vnoise(n, 48, seed + 7)[0][None, :] * (V ** 2) * 0.35, 0, 1)[..., None]
    a = col(tint) * (0.82 + 0.3 * t[..., None]) * (1 - 0.25 * pores[..., None]) * (1 - 0.22 * stain[..., None]) * (1 - streak)
    if stripes:   # полосы краски по высоте: [(v0, v1, цвет)]
        for v0, v1, c in stripes:
            m = ((V >= v0) & (V < v1)).astype(float)
            a = a * (1 - m[..., None]) + col(c) * (0.85 + 0.2 * t[..., None]) * m[..., None]
    h = t * 0.5 - pores * 0.4
    generic(out, n, a, h, rough - 0.1 * stain, nstr=2.5)

def metal_galv(out, n=512, seed=7):
    t = fbm(n, 6, 6, seed); sp = np.clip((fbm(n, 32, 4, seed + 1) - .5) * 3, 0, 1)
    a = col((0.62, 0.64, 0.66)) * (0.8 + 0.3 * t[..., None]) * (1 - 0.2 * sp[..., None])
    generic(out, n, a, t * 0.2, 0.35 + 0.25 * sp, metal=np.full((n, n), 0.9), nstr=1)

def corrugated(out, n=512, color=(0.6, 0.2, 0.1), seed=9, ribs=16):
    """Гофрированный металл (контейнеры, ангары): рёбра вдоль v"""
    U = np.mgrid[0:n, 0:n][1] / n; rib = (np.sin(U * ribs * 2 * np.pi) * .5 + .5)
    rust = np.clip((fbm(n, 6, 6, seed) - .58) * 3, 0, 1); dirt = fbm(n, 4, 5, seed + 1)
    a = col(color) * (0.8 + 0.3 * dirt[..., None]) * (0.85 + 0.15 * rib[..., None])
    a = a * (1 - rust[..., None]) + col((0.35, 0.17, 0.08)) * (0.7 + 0.5 * dirt[..., None]) * rust[..., None]
    generic(out, n, a, rib * 1.0 + dirt * 0.1, 0.45 + 0.4 * rust, metal=np.clip(0.6 - rust, 0, 1), nstr=3)

def terrain_layer(out, n, kind, seed, tint=(1, 1, 1)):
    """Слой ландшафта: RGBA (альфа — высота для смешивания) + карта нормалей"""
    if kind == 'grass':
        b = fbm(n, 8, 7, seed); fine = vnoise(n, n // 4, seed + 1); blades = vnoise(n, n // 2, seed + 2)
        a = lerp(col((0.13, 0.2, 0.06))[None, None] * np.ones((n, n, 3)), col((0.32, 0.42, 0.13)), b * 0.8 + fine * 0.3)
        dry = np.clip((fbm(n, 4, 5, seed + 3) - 0.55) * 3, 0, 1); a = lerp(a, col((0.45, 0.4, 0.2)), dry * 0.6)
        a = a * (0.75 + 0.4 * blades[..., None]); h = fine * 0.5 + blades * 0.5
    elif kind == 'rock':
        r = ridged(n, 4, 7, seed); c1, c2, cid = cells(n, 60, seed + 1); cracks = np.clip((c2 - c1) * n / 6, 0, 1)
        b = fbm(n, 16, 5, seed + 2)
        a = col((0.36, 0.34, 0.31)) * (0.6 + 0.6 * r[..., None]) * (0.85 + 0.3 * b[..., None]) * (0.55 + 0.45 * cracks[..., None])
        h = r * 0.7 + cracks * 0.3 + b * 0.2
    elif kind == 'sand':
        rip = np.sin((np.mgrid[0:n, 0:n][0] / n * 24 + fbm(n, 4, 4, seed) * 6) * 2 * np.pi) * .5 + .5
        g = vnoise(n, n // 2, seed + 1); b = fbm(n, 6, 6, seed + 2)
        a = col((0.76, 0.62, 0.42)) * (0.85 + 0.2 * b[..., None]) * (0.9 + 0.15 * g[..., None]); h = rip * 0.6 + g * 0.3
    elif kind == 'gravel':
        c1, c2, cid = cells(n, n * n // 160, seed); st = np.clip((c2 - c1) * n / 2.5, 0, 1); cv = np.random.default_rng(seed).random(cid.max() + 1)[cid]
        a = col((0.45, 0.42, 0.38)) * (0.55 + 0.6 * cv[..., None]) * (0.35 + 0.65 * st[..., None]); h = st * (0.5 + 0.5 * cv)
    elif kind == 'dirt':
        b = fbm(n, 6, 7, seed); p = np.clip((vnoise(n, n // 3, seed + 1) - 0.6) * 4, 0, 1)
        a = col((0.32, 0.24, 0.16)) * (0.7 + 0.5 * b[..., None]) * (1 - 0.3 * p[..., None]); h = b * 0.6 + p * 0.4
    elif kind == 'snow':
        b = fbm(n, 4, 7, seed); sp = vnoise(n, n // 2, seed + 1)
        a = col((0.86, 0.89, 0.94)) * (0.9 + 0.12 * b[..., None]) * (0.96 + 0.06 * sp[..., None]); h = b * 0.8 + sp * 0.2
    elif kind == 'redrock':
        layers = np.sin((np.mgrid[0:n, 0:n][0] / n * 18 + fbm(n, 3, 5, seed) * 4) * 2 * np.pi) * .5 + .5
        r = ridged(n, 6, 6, seed + 1); b = fbm(n, 16, 5, seed + 2)
        a = lerp(col((0.55, 0.26, 0.14))[None, None] * np.ones((n, n, 3)), col((0.72, 0.45, 0.28)), layers * 0.7 + b * 0.3) * (0.65 + 0.45 * r[..., None])
        h = r * 0.6 + layers * 0.3
    elif kind == 'forestfloor':
        b = fbm(n, 8, 7, seed); c1, c2, cid = cells(n, n * n // 600, seed + 1); leaf = np.clip((c2 - c1) * n / 3, 0, 1)
        cv = np.random.default_rng(seed).random(cid.max() + 1)[cid]
        leafc = lerp(col((0.45, 0.2, 0.05))[None, None] * np.ones((n, n, 3)), col((0.7, 0.5, 0.12)), cv)
        a = lerp(col((0.2, 0.14, 0.08))[None, None] * np.ones((n, n, 3)) * (0.7 + 0.5 * b[..., None]), leafc, leaf * 0.85); h = leaf * 0.6 + b * 0.4
    else: raise ValueError(kind)
    a = a * col(tint)
    hn = (h - h.min()) / (np.ptp(h) + 1e-6)
    save_rgba(out + '.png', np.clip(a, 0, 1), hn); save_rgb(out + '_n.jpg', normal_from_height(h, 2.5))

# ---------------------------------------------------------------- надписи и вывески
def text_image(w, h, text, bg, fg, size=None, stripe=None):
    im = Image.new('RGB', (w, h), tuple(int(c * 255) for c in bg)); d = ImageDraw.Draw(im)
    if stripe: d.rectangle([0, h - h // 8, w, h], fill=tuple(int(c * 255) for c in stripe))
    fs = size or int(h * 0.55)
    try: font = ImageFont.truetype(FONT, fs)
    except Exception: font = ImageFont.load_default()
    bb = d.textbbox((0, 0), text, font=font); tw, th = bb[2] - bb[0], bb[3] - bb[1]
    d.text(((w - tw) / 2 - bb[0], (h - th) / 2 - bb[1] - (h // 16 if stripe else 0)), text, font=font, fill=tuple(int(c * 255) for c in fg))
    return np.asarray(im).astype(float) / 255

def save_img(path, arr):
    if arr.dtype != np.uint8: arr = to8(arr)
    im = Image.fromarray(arr); im.save(path, quality=90) if path.endswith('.jpg') else im.save(path, optimize=True)

def checker(out, n=512, cells_n=8):
    y, x = np.mgrid[0:n, 0:n] * cells_n // n; c = ((x + y) % 2).astype(float)
    a = np.dstack([c * 0.9 + 0.04] * 3); save_rgb(out + '_albedo.jpg', a)

def facade(out, w=512, h=1024, seed=11, wall=(0.55, 0.5, 0.45), glass=(0.12, 0.16, 0.2), floors=12, cols=6, lit=0.35, style=0):
    """Фасад: окна по сетке; отдельная маска излучения (окна, где горит свет)"""
    r = np.random.default_rng(seed)
    t = fbm(w if w == h else max(w, h), 4, 6, seed)[:h, :w]
    a = np.ones((h, w, 3)) * col(wall) * (0.85 + 0.3 * t[..., None]); e = np.zeros((h, w, 3)); hh = np.zeros((h, w)); rough = np.full((h, w), 0.85); metal = np.zeros((h, w))
    fh = h / floors; cw = w / cols
    for fy in range(floors):
        for cx in range(cols):
            if style == 1:   # сплошное стекло
                x0, x1 = int(cx * cw + 2), int((cx + 1) * cw - 2); y0, y1 = int(fy * fh + 3), int((fy + 1) * fh - 3)
            else:
                x0, x1 = int(cx * cw + cw * .22), int((cx + 1) * cw - cw * .22); y0, y1 = int(fy * fh + fh * .22), int((fy + 1) * fh - fh * .18)
            g = col(glass) * (0.7 + 0.6 * r.random())
            a[y0:y1, x0:x1] = g; hh[y0:y1, x0:x1] = -1; rough[y0:y1, x0:x1] = 0.08; metal[y0:y1, x0:x1] = 0.3
            if r.random() < lit:
                lc = col([(1.0, 0.82, 0.55), (0.9, 0.95, 1.0), (1.0, 0.7, 0.4), (0.6, 0.85, 1.0)][r.integers(4)]) * (0.5 + 0.5 * r.random())
                e[y0:y1, x0:x1] = lc; a[y0:y1, x0:x1] = lc * 0.6
    save_rgb(out + '_albedo.jpg', np.clip(a, 0, 1)); save_rgb(out + '_emit.jpg', np.clip(e, 0, 1))
    save_rgb(out + '_normal.jpg', normal_from_height(blur(hh, 1.0), 2.0)); save_rgb(out + '_orm.jpg', orm(np.ones_like(rough), rough, metal))

def crowd(out, w=1024, h=256, seed=13):
    r = np.random.default_rng(seed); a = np.zeros((h, w, 3)) + 0.06
    rows = 8; rh = h / rows
    for ry in range(rows):
        x = 0
        while x < w:
            sw = r.integers(8, 14); c = r.random(3) * 0.8 + 0.1; g = c.mean(); c = g + (c - g) * 0.45; y0 = int(ry * rh + r.integers(0, 4)); y1 = int((ry + 1) * rh - 2)
            a[y0 + 6:y1, x:x + sw - 2] = c; a[y0:y0 + 7, x + 2:x + sw - 4] = col((0.85, 0.65, 0.5)) * (0.5 + 0.5 * r.random()); x += sw
    save_rgb(out + '_albedo.jpg', a)
