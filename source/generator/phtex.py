# Фототекстуры Poly Haven (CC0) → форматы игры: слои ландшафта, дорожное полотно с разметкой, бетон, контейнеры
import os, sys, numpy as np
from PIL import Image
SRC = '/tmp/claude-0/s/276993531840/scratchpad/dl/ph4k/'   # оригиналы Poly Haven 4K (CC0)
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'out/tex/')

def load(n, m, size=None, mode='RGB'):
    im = Image.open(SRC + '%s_%s_4k.jpg' % (n, m)).convert(mode)
    if size and im.size[0] != size: im = im.resize((size, size), Image.LANCZOS)
    return np.asarray(im).astype(np.float32) / 255

def pick(base):   # готовая карта: PNG (новые, без потерь) или JPEG (старые сгенерированные)
    return base + '.png' if os.path.exists(base + '.png') else base + '.jpg'

def save(a, path, q=90):
    a = np.clip(a * 255 + 0.5, 0, 255).astype(np.uint8)
    im = Image.fromarray(a); im.save(path, quality=q) if path.endswith('.jpg') else im.save(path, optimize=False, compress_level=6)

TERRAIN = {'t_grass': 'sparse_grass', 't_grass2': 'rocky_terrain_02', 't_rock': 'rock_face_03', 't_alprock': 'aerial_rocks_02', 't_redrock': 'cliff_side',
           't_sand': 'sand_01', 't_beach': 'coast_sand_01', 't_gravel': 'rocky_trail', 't_gravel2': 'gravel_floor', 't_dirt': 'forest_ground_04',
           't_snow': 'snow_02', 't_grass_autumn': 'forest_floor', 't_forestfloor': 'dry_decay_leaves', 't_grass_dry': 'withered_grass', 't_concrete': 'brushed_concrete'}

def terrain_layers(size=4096):
    for name, src in TERRAIN.items():
        d = load(src, 'diff', size); h = load(src, 'disp', size, 'L')
        h = (h - h.min()) / max(1e-4, h.max() - h.min())
        rgba = np.concatenate([d, h[..., None]], 2)
        save(rgba, OUT + name + '.png'); save(load(src, 'nor_gl', size), OUT + name + '_n.png')   # без потерь
        print(name)

def tile(a, nx, ny, cell):
    im = Image.fromarray(np.clip(a * 255 + .5, 0, 255).astype(np.uint8)).resize((cell, cell), Image.LANCZOS)
    t = np.asarray(im).astype(np.float32) / 255
    return np.tile(t, (ny, nx, 1) if t.ndim == 3 else (ny, nx))

def road(kind, src, W=13.0, L=12.0, N=4096, bright=1.0, wet=False, lines='line', tint=(1, 1, 1), desat=0.0):
    """Полотно: u (0..1) поперёк ширины W, v вдоль L метров. Плитка фото ~3 м."""
    nx = max(1, round(W / 3.0)); ny = max(1, round(L / 3.0)); cell = N // ny
    A = tile(load(src, 'diff'), nx, ny, cell); Nm = tile(load(src, 'nor_gl'), nx, ny, cell); R = tile(load(src, 'arm'), nx, ny, cell)
    A = A[:N, :]; Nm = Nm[:N, :]; R = R[:N, :]
    # к квадратному N×N по ширине
    def sq(x): return np.asarray(Image.fromarray(np.clip(x * 255 + .5, 0, 255).astype(np.uint8)).resize((N, N), Image.LANCZOS)).astype(np.float32) / 255
    A, Nm, R = sq(A) * bright * np.array(tint), sq(Nm), sq(R)
    if desat: g = A.mean(2, keepdims=True); A = A * (1 - desat) + g * desat
    u = (np.arange(N) + .5) / N * W; v = (np.arange(N) + .5) / N * L
    U, V = np.meshgrid(u, v)
    rng = np.random.default_rng(7)
    wear = np.asarray(Image.fromarray((rng.random((N // 8, N // 8)) * 255).astype(np.uint8)).resize((N, N), Image.BICUBIC)).astype(np.float32) / 255
    paint = np.zeros((N, N), np.float32); yellow = np.zeros((N, N), np.float32)
    def band(c, w): return np.clip(1 - np.abs(U - c) / (w / 2), 0, 1) ** 0.2 * (np.abs(U - c) < w / 2)
    if lines in ('line', 'city', 'snow', 'desert'):
        paint += band(0.35, 0.15) + band(W - 0.35, 0.15)
        dash = ((V % 12.0) < 4.0).astype(np.float32)
        if lines == 'city':
            for k in (W / 3, 2 * W / 3): paint += band(k, 0.12) * dash
        elif lines == 'desert':
            yellow += band(W / 2 - 0.12, 0.1) + band(W / 2 + 0.12, 0.1)
        else: paint += band(W / 2, 0.15) * dash
    elif lines == 'circuit':
        paint += band(0.3, 0.25) + band(W - 0.3, 0.25)
    # --- настоящая неоднородность асфальта (до разметки): шероховатость от рельефа щебня, накатанные колеи,
    #     заливка трещин битумом, заплатки; без неё асфальт выглядит ровным серым пластиком
    from scipy.ndimage import gaussian_filter
    Hh = sq(tile(load(src, 'disp', mode='L')[..., None].repeat(3, 2), nx, ny, cell)[:N, :])[..., 0]
    hp = Hh - gaussian_filter(Hh, 6); hp /= max(1e-4, hp.std())                     # выступы щебня (+) и впадины связки (−)
    def wrapnoise(cells_u, cells_v, seed, sm):   # шум, бесшовный вдоль полотна (по v)
        r = np.random.default_rng(seed).random((cells_v, cells_u)).astype(np.float32)
        r = gaussian_filter(r, sm, mode='wrap'); r = (r - r.min()) / max(1e-6, r.max() - r.min())
        return np.asarray(Image.fromarray((r * 255).astype(np.uint8)).resize((N, N), Image.BICUBIC)).astype(np.float32) / 255
    low = wrapnoise(64, 64, 11, 3.0); mid = wrapnoise(256, 256, 12, 2.0)
    rough = 0.80 - np.clip(hp, -2.5, 2.5) * 0.06 + (low - 0.5) * 0.12 + (mid - 0.5) * 0.06
    alb_k = 1.0 + np.clip(hp, -2.5, 2.5) * 0.06 + (low - 0.5) * 0.12
    flat = np.zeros((N, N), np.float32)
    # колеи: накатанные шинами полосы — темнее (резина) и глаже
    lanes = {'line': [W / 4, 3 * W / 4], 'snow': [W / 4, 3 * W / 4], 'desert': [W / 4, 3 * W / 4], 'city': [W / 6, W / 2, 5 * W / 6], 'circuit': [W * 0.35, W * 0.65]}[lines]
    trk = np.zeros((N, N), np.float32)
    for lc in lanes:
        for o in (-0.82, 0.82):
            trk += np.exp(-((U - lc - o) / (0.42 if lines != 'circuit' else 0.9)) ** 2)
    trk = np.clip(trk, 0, 1) * (0.55 + 0.45 * mid)
    tk = {'circuit': 0.9, 'city': 0.7}.get(lines, 0.7)
    alb_k *= 1 - 0.24 * tk * trk; rough -= 0.16 * tk * trk; flat += 0.3 * trk
    # заливка трещин битумом: чёрные глянцевые извилистые полосы (бесшовно по v)
    seal = np.zeros((N, N), np.float32); rr = np.random.default_rng(31 + len(kind))
    ppm = N / L   # пикселей на метр вдоль
    for _ in range(int(W * L / 9)):
        x, y = rr.uniform(0.3, W - 0.3), rr.uniform(0, L); ang = rr.uniform(0, np.pi); n = int(rr.integers(40, 160))
        for _k in range(n):
            ang += rr.normal(0, 0.18); x += np.cos(ang) * 0.025; y += np.sin(ang) * 0.025
            if x < 0.2 or x > W - 0.2: break
            px, py = int(x / W * N), int((y % L) * ppm) % N; rad = int(rr.integers(2, 4))
            seal[max(0, py - rad):py + rad, max(0, px - rad):px + rad] = 1.0
            if py - rad < 0: seal[N + py - rad:, max(0, px - rad):px + rad] = 1.0
    seal = gaussian_filter(seal, 1.2, mode='wrap'); seal = np.clip(seal * 1.6, 0, 1)
    alb_k = alb_k * (1 - 0.6 * seal); rough = rough * (1 - seal) + 0.42 * seal; flat += 0.8 * seal
    # заплатки: прямоугольники свежего (темнее, глаже) асфальта
    for _ in range({'circuit': 0, 'city': 4}.get(lines, 2)):
        x0, y0 = rr.uniform(0.5, W - 3), rr.uniform(0, L); w_, h_ = rr.uniform(1.0, 2.6), rr.uniform(1.2, 4.0)
        m_ = ((U > x0) & (U < x0 + w_) & (((V - y0) % L) < h_)).astype(np.float32); m_ = gaussian_filter(m_, 5)
        alb_k *= 1 - 0.11 * m_; rough -= 0.06 * m_
    if lines == 'city':   # капли масла по центрам полос
        oil = np.zeros((N, N), np.float32)
        for _ in range(60):
            lc = lanes[int(rr.integers(len(lanes)))] + rr.normal(0, 0.25); y = rr.uniform(0, L)
            oil += np.exp(-(((U - lc) / rr.uniform(0.08, 0.3)) ** 2 + (((V - y + L / 2) % L - L / 2) / rr.uniform(0.1, 0.5)) ** 2))
        oil = np.clip(oil, 0, 1); alb_k *= 1 - 0.35 * oil; rough = rough * (1 - oil) + 0.3 * oil
    A = A * alb_k[..., None]
    Nm = Nm * (1 - flat[..., None].clip(0, 1)) + np.array([0.5, 0.5, 1.0]) * flat[..., None].clip(0, 1)
    R[..., 1] = np.clip(rough, 0.25, 0.98)
    R[..., 0] = np.clip(R[..., 0] * (1 - np.clip(-hp, 0, 3) * 0.06), 0.55, 1)       # впадины темнее (затенение)
    paint = np.clip(paint, 0, 1) * np.clip(0.55 + wear * 0.6, 0, 1); yellow = np.clip(yellow, 0, 1) * np.clip(0.55 + wear * 0.6, 0, 1)
    if lines == 'snow': paint *= 0.45
    pc = np.array([0.82, 0.82, 0.78]); yc = np.array([0.85, 0.62, 0.08])
    A = A * (1 - paint[..., None]) + pc * paint[..., None]
    A = A * (1 - yellow[..., None]) + yc * yellow[..., None]
    m = np.maximum(paint, yellow)[..., None]
    Nm = Nm * (1 - m * 0.7) + np.array([0.5, 0.5, 1.0]) * m * 0.7
    R[..., 1] = R[..., 1] * (1 - m[..., 0]) + 0.55 * m[..., 0]
    if wet:   # лужи и мокрый блеск
        pud = np.asarray(Image.fromarray((rng.random((N // 256, N // 256)) * 255).astype(np.uint8)).resize((N, N), Image.BICUBIC)).astype(np.float32) / 255
        pud = np.clip((pud - 0.68) * 4, 0, 1) * 0.8
        R[..., 1] = np.clip(R[..., 1] * 0.6, 0.3, 1) * (1 - pud) + 0.08 * pud
        Nm = Nm * 0.45 + np.array([0.5, 0.5, 1.0]) * 0.55
        A = A * (1 - 0.2 * pud[..., None]); Nm = Nm * (1 - pud[..., None]) + np.array([0.5, 0.5, 1.0]) * pud[..., None]
    R[..., 2] = 0
    save(A, OUT + 'road_%s_albedo.png' % kind); save(Nm, OUT + 'road_%s_normal.png' % kind)   # без потерь
    save(R, OUT + 'road_%s_orm.png' % kind)
    print('road', kind)

def enrich(name, k_hp=0.25, k_low=0.14, shift=0.0, rust=False, metal=None, rlo=0.08, rhi=0.98):
    """Живая шероховатость: от светлоты альбедо (грязь, потёртости) и крупных пятен — вместо ровного «пластика"""
    from scipy.ndimage import gaussian_filter
    src = OUT + name + '_orm_src.png'; dst = OUT + name + '_orm.png'
    if not os.path.exists(src): Image.open(OUT + name + '_orm_src.jpg' if os.path.exists(OUT + name + '_orm_src.jpg') else pick(OUT + name + '_orm')).save(src)   # исходная (ещё не «оживлённая») карта
    o = np.asarray(Image.open(src).convert('RGB')).astype(np.float32) / 255
    a = np.asarray(Image.open(pick(OUT + name + '_albedo')).convert('RGB').resize(o.shape[1::-1])).astype(np.float32) / 255
    L = a.mean(2); hp = L - gaussian_filter(L, 12); hp /= max(1e-4, hp.std())
    n = o.shape[0]; rng = np.random.default_rng(abs(hash(name)) % 9999)
    low = gaussian_filter(rng.random((n // 16, n // 16)).astype(np.float32), 2, mode='wrap'); low = (low - low.min()) / max(1e-6, low.max() - low.min())
    low = np.asarray(Image.fromarray((low * 255).astype(np.uint8)).resize((n, n), Image.BICUBIC)).astype(np.float32) / 255
    r = o[..., 1] + shift - np.clip(hp, -3, 3) * k_hp * 0.25 + (low - 0.5) * k_low * 2
    if rust:   # рыжие (ржавые) места — шершавые и не металл
        rs = np.clip((a[..., 0] - a[..., 2]) * 4 - 0.4, 0, 1) * np.clip(1 - np.abs(a[..., 0] - 0.45) * 2, 0, 1)
        r = r * (1 - rs) + 0.92 * rs
        if metal is not None: o[..., 2] = metal * (1 - rs)
    elif metal is not None: o[..., 2] = metal
    o[..., 1] = np.clip(r, rlo, rhi)
    o[..., 0] = np.clip(o[..., 0] * (1 - np.clip(-hp, 0, 3) * 0.05), 0.4, 1)
    save(o, dst); print('enrich', name, 'rough %.2f±%.2f' % (o[..., 1].mean(), o[..., 1].std()))

def material(name, src, size=2048, tint=(1, 1, 1), hue=None):
    d = load(src, 'diff', size) * np.array(tint)
    if hue is not None:   # сдвиг оттенка (контейнеры)
        from colorsys import rgb_to_hsv
        im = Image.fromarray(np.clip(d * 255, 0, 255).astype(np.uint8)).convert('HSV'); hsv = np.asarray(im).astype(np.int32)
        hsv[..., 0] = (hsv[..., 0] + int(hue[0] * 255)) % 256; hsv[..., 1] = np.clip(hsv[..., 1] * hue[1], 0, 255); hsv[..., 2] = np.clip(hsv[..., 2] * hue[2], 0, 255)
        d = np.asarray(Image.fromarray(hsv.astype(np.uint8), 'HSV').convert('RGB')).astype(np.float32) / 255
    save(d, OUT + name + '_albedo.png'); save(load(src, 'nor_gl', size), OUT + name + '_normal.png')
    a = load(src, 'arm', size); save(a, OUT + name + '_orm.png'); print(name)
    if os.path.exists(OUT + name + '_orm_src.png'): os.remove(OUT + name + '_orm_src.png')

if __name__ == '__main__':
    what = sys.argv[1:] or ['terrain', 'road', 'mat', 'enrich']
    if 'terrain' in what: terrain_layers()
    if 'road' in what:
        road('line', 'asphalt_04', W=12, bright=0.62, desat=0.8)
        road('circuit', 'asphalt_track', W=15, bright=2.0, lines='circuit', desat=0.85)
        road('city', 'asphalt_04', W=14, bright=0.5, wet=True, lines='city', desat=0.7)
        road('desert', 'asphalt_04', W=13, bright=0.75, lines='desert', tint=(1.0, 0.95, 0.88))
        road('snow', 'asphalt_snow', W=12, bright=1.0, lines='snow')
    if 'mat' in what:
        material('barrier', 'concrete_wall_008'); material('concrete', 'rough_concrete', tint=(0.85, 0.85, 0.85))
        material('shoulder', 'brushed_concrete')
        hues = [(0, 1, 1), (0.67, 1.1, 0.9), (0.27, 1.1, 0.9), (0.75, 1.3, 1.1), (0.0, 0.05, 1.1), (0.57, 0.9, 0.6)]
        for k, h in enumerate(hues): material('container%d' % k, 'container_side', 2048, hue=h)
        material('corrugated', 'corrugated_iron_02', 2048)
    if 'enrich' in what:
        enrich('barrier', shift=-0.04); enrich('concrete', shift=-0.02); enrich('wall_dark', shift=-0.06)
        enrich('shoulder'); enrich('curb', shift=-0.12); enrich('curb_blue', shift=-0.12)
        enrich('galv', k_hp=0.4, k_low=0.18, shift=-0.05, rlo=0.18, rhi=0.75)
        enrich('corrugated', k_low=0.16, shift=-0.05, metal=0.85, rust=True)
        for k in range(6): enrich('container%d' % k, k_hp=0.35, k_low=0.18, shift=-0.12, rust=True)
