"""Процедурные материалы: шум, кожа, ткань, кровь, трещины — вычисляются по 3D-точкам (без швов)."""
import numpy as np

_rng = np.random.RandomState(7)
_PERM = _rng.permutation(256)
_PERM = np.concatenate([_PERM, _PERM])
_VAL = _rng.rand(256)


def vnoise(p):
    """value noise, p (N,3) → [0,1]"""
    i = np.floor(p).astype(np.int64); f = p - i
    f = f * f * (3 - 2 * f); i &= 255
    def h(dx, dy, dz):
        return _VAL[_PERM[_PERM[_PERM[(i[:, 0] + dx) & 255] + ((i[:, 1] + dy) & 255)] + ((i[:, 2] + dz) & 255)]]
    x0 = h(0, 0, 0) * (1 - f[:, 0]) + h(1, 0, 0) * f[:, 0]
    x1 = h(0, 1, 0) * (1 - f[:, 0]) + h(1, 1, 0) * f[:, 0]
    x2 = h(0, 0, 1) * (1 - f[:, 0]) + h(1, 0, 1) * f[:, 0]
    x3 = h(0, 1, 1) * (1 - f[:, 0]) + h(1, 1, 1) * f[:, 0]
    y0 = x0 * (1 - f[:, 1]) + x1 * f[:, 1]
    y1 = x2 * (1 - f[:, 1]) + x3 * f[:, 1]
    return y0 * (1 - f[:, 2]) + y1 * f[:, 2]


def fbm(p, octaves=4):
    s = 0; a = 0.5; t = 0
    for o in range(octaves):
        s = s + a * vnoise(p * (2 ** o) + o * 17.3); t += a; a *= 0.5
    return s / t


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a + 1e-12), 0, 1)
    return t * t * (3 - 2 * t)


def mix(a, b, t):
    return a + (b - a) * t[:, None]


def col(c):
    return np.array(c, float) / 255.0


def material(kind, base, P, seed):
    """возвращает (цвет N×3, шероховатость N, металличность N, высота N, свечение N×3)"""
    n = len(P); Q = P + seed * 3.17
    C = np.tile(col(base), (n, 1)); R = np.full(n, 0.6); M = np.zeros(n); H = np.zeros(n); E = np.zeros((n, 3))
    big = fbm(Q * 4.0); mid = fbm(Q * 13.0); fine = vnoise(Q * 90.0); pore = vnoise(Q * 230.0)
    if kind in ('skin', 'rot', 'raw', 'wet', 'frost'):
        C = C * (0.78 + 0.45 * big)[:, None]
        C = mix(C, C * col((235, 150, 140)), smooth(0.52, 0.75, mid))           # пятна покраснений
        C = mix(C, C * col((150, 150, 185)), smooth(0.55, 0.72, fbm(Q * 7 + 9)))  # синюшность
        vein = 1 - np.abs(fbm(Q * 9.0 + fbm(Q * 5) [:, None] * 2.0) * 2 - 1)
        vm = smooth(0.93, 0.99, vein)
        C = mix(C, C * col((110, 90, 150)), vm * 0.75)
        H = vm * 0.55 + pore * 0.35 + fine * 0.3 + mid * 1.4
        R = 0.52 + 0.2 * fine
        if kind == 'rot':
            m = smooth(0.5, 0.64, fbm(Q * 6 + 31)); C = mix(C, col((74, 82, 45)) * (0.6 + mid)[:, None], m)
            holes = smooth(0.64, 0.7, fbm(Q * 15 + 5)); C = mix(C, np.tile(col((60, 12, 10)), (n, 1)), holes); R = R - holes * 0.3; H = H - holes * 2.5
        if kind == 'raw':   # без кожи: мышечные волокна
            fib = vnoise(np.stack([Q[:, 0] * 90, Q[:, 1] * 9, Q[:, 2] * 90], 1))
            C = mix(np.tile(col((128, 22, 18)), (n, 1)), np.tile(col((196, 110, 92)), (n, 1)), smooth(0.45, 0.8, fib))
            C *= (0.6 + 0.8 * mid)[:, None]; R = np.full(n, 0.22) + fine * 0.15; H = fib * 2.2
        if kind == 'wet':
            R = 0.16 + 0.2 * mid; C *= 0.8
        if kind == 'frost':
            fr = smooth(0.45, 0.7, fbm(Q * 22 + 2)); C = mix(C, np.tile(col((215, 232, 245)), (n, 1)), fr); R = 0.25 + fr * 0.3
    elif kind in ('cloth', 'sack', 'wrap'):
        weave = (np.sin(Q[:, 0] * 900) * np.sin(Q[:, 1] * 900) + np.sin(Q[:, 2] * 900) * 0.6) * 0.25
        wr = fbm(np.stack([Q[:, 0] * 14, Q[:, 1] * 5, Q[:, 2] * 14], 1))
        C = C * (0.62 + 0.7 * wr)[:, None] * (1 + 0.1 * weave)[:, None]
        dirt = smooth(0.48, 0.72, fbm(Q * 6 + 11)); C = mix(C, C * col((120, 92, 66)), dirt)
        R = np.full(n, 0.88); H = weave * 0.6 + wr * 3.0
        if kind == 'wrap':   # бинты
            band = np.abs(((Q[:, 1] * 17 + Q[:, 0] * 4 + fbm(Q * 8) * 2) % 1.0) - 0.5)
            gap = smooth(0.4, 0.48, band); C = mix(C, C * 0.25, gap); H = H - gap * 2.5 + wr
    elif kind == 'porcelain':
        C = C * (0.92 + 0.14 * big)[:, None]; R = np.full(n, 0.12)
        cr = 1 - np.abs(fbm(Q * 7 + fbm(Q * 3)[:, None] * 3) * 2 - 1); c = smooth(0.965, 0.992, cr)
        C = mix(C, np.tile(col((38, 24, 20)), (n, 1)), c); H = -c * 2.5
    elif kind == 'stone':
        C = C * (0.55 + 0.9 * fbm(Q * 8))[:, None]; C = mix(C, C * col((120, 150, 90)), smooth(0.55, 0.75, fbm(Q * 5 + 4)))
        R = np.full(n, 0.93); H = fbm(Q * 28) * 5 + fine
    elif kind == 'bark':
        g = vnoise(np.stack([Q[:, 0] * 45 + mid * 6, Q[:, 1] * 7, Q[:, 2] * 45], 1))
        C = C * (0.35 + 1.2 * g)[:, None]; R = np.full(n, 0.9); H = g * 5
    elif kind == 'burnt':
        C = np.tile(col((26, 20, 18)), (n, 1)) * (0.5 + 1.2 * mid)[:, None]
        cr = 1 - np.abs(fbm(Q * 8 + fbm(Q * 4)[:, None] * 2) * 2 - 1); c = smooth(0.94, 0.99, cr)
        E = np.outer(c, col((255, 96, 18))); C = mix(C, np.tile(col((255, 120, 30)), (n, 1)), c); R = np.full(n, 0.8); H = -c * 3 + mid * 3
    elif kind == 'void':
        C = np.tile(col(base), (n, 1)) * (0.4 + big)[:, None]; R = np.full(n, 0.35)
        sw = smooth(0.66, 0.85, fbm(Q * 6 + fbm(Q * 3)[:, None] * 4)); E = np.outer(sw * 0.55, col((110, 50, 190))); H = mid * 2
    elif kind == 'metal':
        rust = smooth(0.45, 0.68, fbm(Q * 12 + 3))
        C = mix(C * (0.75 + 0.5 * big)[:, None], np.tile(col((96, 46, 22)), (n, 1)), rust); R = 0.3 + 0.5 * rust; M = 0.95 - 0.75 * rust; H = rust * 1.5 + fine * 0.3
    elif kind == 'fur':
        g = vnoise(np.stack([Q[:, 0] * 160, Q[:, 1] * 22, Q[:, 2] * 160], 1))
        C = C * (0.4 + 1.1 * g)[:, None] * (0.7 + 0.6 * big)[:, None]; R = np.full(n, 0.85); H = g * 3
    else:
        C = C * (0.85 + 0.3 * big)[:, None]; H = fine
    return C, R, M, H, E


def blood(P, C, R, H, centers, radii, seed, amount=1.0):
    """брызги и потёки крови от точек centers"""
    if not len(centers):
        return C, R, H
    n = len(P); m = np.zeros(n)
    warp = fbm(P * 26 + seed) - 0.5
    drip = vnoise(np.stack([P[:, 0] * 70, P[:, 1] * 2.5, P[:, 2] * 70], 1) + seed)
    spk = vnoise(P * 75 + seed * 2)
    for c, r in zip(centers, radii):
        d = P - c
        dist = np.linalg.norm(d, axis=1)
        m = np.maximum(m, smooth(0.0, -0.02, dist - r * (1 + 1.6 * warp)))
        m = np.maximum(m, smooth(r * 2.6, r * 1.4, dist) * smooth(0.74, 0.8, spk))    # капли вокруг
        dh = np.hypot(d[:, 0], d[:, 2])
        down = (d[:, 1] < 0) & (d[:, 1] > -r * 9) & (dh < r * 1.2)
        m = np.maximum(m, down * smooth(0.6, 0.7, drip) * smooth(-r * 9, -r * 2, d[:, 1]))
    m = m * amount
    shade = (0.55 + 0.9 * fbm(P * 18 + 5))[:, None]
    bc = col((96, 4, 4)) * shade
    C = mix(C, bc, np.clip(m, 0, 1))
    R = R + (0.14 - R) * m
    H = H + m * 0.8
    return C, R, H
