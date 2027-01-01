"""Шум, водная эрозия и запись файлов .terrain движка Quanta."""
import struct
import zlib

import numpy as np

SIZE, N = 1280.0, 1025          # чертёж; мир крупнее — см. K в build.py
CELL = SIZE / (N - 1)


def st(a, b, x):
    t = np.clip((np.asarray(x, float) - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def grid():
    g = (np.arange(N) - (N - 1) / 2) * CELL
    return np.meshgrid(g, g)          # X — по столбцам, Z — по строкам


def _h(i, j, s):
    v = (i.astype(np.uint32) * np.uint32(374761393) + j.astype(np.uint32) * np.uint32(668265263) + np.uint32(s * 974711 & 0xFFFFFFFF))
    v = (v ^ (v >> np.uint32(13))) * np.uint32(1274126177)
    return (v ^ (v >> np.uint32(16))) & np.uint32(1023)


_A = np.arange(1024) / 1024 * 2 * np.pi
_GX, _GY = np.cos(_A), np.sin(_A)


def noise(x, y, s=0):
    """Градиентный шум, примерно −1…1."""
    xi, yi = np.floor(x), np.floor(y)
    fx, fy = x - xi, y - yi
    xi, yi = xi.astype(np.int64), yi.astype(np.int64)
    u, v = fx * fx * fx * (fx * (fx * 6 - 15) + 10), fy * fy * fy * (fy * (fy * 6 - 15) + 10)

    def g(i, j):
        h = _h(xi + i, yi + j, s)
        return _GX[h] * (fx - i) + _GY[h] * (fy - j)
    a, b = g(0, 0), g(1, 0)
    c, d = g(0, 1), g(1, 1)
    return ((a + (b - a) * u) * (1 - v) + (c + (d - c) * u) * v) * 1.5


def fbm(x, y, f, o=6, s=0, gain=.5, lac=2.03):
    a, r, t = 1., 0., 0.
    for k in range(o):
        r = r + a * noise(x * f, y * f, s + k * 17); t += a; a *= gain; f *= lac
    return r / t


def ridged(x, y, f, o=7, s=0, gain=.52, lac=2.05):
    a, r, t, w = 1., 0., 0., 1.
    for k in range(o):
        n = (1 - np.abs(noise(x * f, y * f, s + k * 31))) ** 2
        r = r + a * n * w; w = np.clip(n * 1.6, 0, 1); t += a; a *= gain; f *= lac
    return r / t


def blur(a, n=1):
    for _ in range(n):
        p = np.pad(a, 1, mode="edge")
        a = (p[:-2, 1:-1] + p[2:, 1:-1] + p[1:-1, :-2] + p[1:-1, 2:] + 4 * p[1:-1, 1:-1]) / 8
    return a


def erode(h, drops=300000, steps=48, seed=0, k=.30, mask=None, batch=15000):
    """Капельная эрозия пачками: русла на склонах, наносы в низинах."""
    rng = np.random.default_rng(seed)
    h = h.astype(np.float64).copy(); n = h.shape[0]; mask = np.broadcast_to(1. if mask is None else mask, h.shape)
    for _ in range(max(1, drops // batch)):
        p = rng.random((batch, 2)) * (n - 3) + 1
        d = np.zeros((batch, 2)); v = np.ones(batch); w = np.ones(batch); sed = np.zeros(batch)
        for _s in range(steps):
            i = p.astype(int); f = p - i; q = i[:, 0] * n + i[:, 1]; H = h.ravel()
            a, b, c, e = H[q], H[q + 1], H[q + n], H[q + n + 1]
            gx = (b - a) * (1 - f[:, 0]) + (e - c) * f[:, 0]; gz = (c - a) * (1 - f[:, 1]) + (e - b) * f[:, 1]
            h0 = a * (1 - f[:, 0]) * (1 - f[:, 1]) + b * (1 - f[:, 0]) * f[:, 1] + c * f[:, 0] * (1 - f[:, 1]) + e * f[:, 0] * f[:, 1]
            d = d * .12 - np.stack([gz, gx], 1) * .88
            d /= np.maximum(np.linalg.norm(d, axis=1, keepdims=True), 1e-6)
            p2 = np.clip(p + d, 1, n - 2.001); j = p2.astype(int); g = p2 - j; r = j[:, 0] * n + j[:, 1]
            h1 = H[r] * (1 - g[:, 0]) * (1 - g[:, 1]) + H[r + 1] * (1 - g[:, 0]) * g[:, 1] + H[r + n] * g[:, 0] * (1 - g[:, 1]) + H[r + n + 1] * g[:, 0] * g[:, 1]
            dh = h1 - h0; cap = np.maximum(-dh, .01) * v * w * 5
            dep = np.where(dh > 0, np.minimum(dh, sed), np.where(sed > cap, (sed - cap) * .25, -np.minimum((cap - sed) * k, np.maximum(-dh, 0) * .9)))
            sed -= dep
            dep = np.clip(dep, -.35, .35)
            for off, wt in ((0, (1 - f[:, 0]) * (1 - f[:, 1])), (1, (1 - f[:, 0]) * f[:, 1]), (n, f[:, 0] * (1 - f[:, 1])), (n + 1, f[:, 0] * f[:, 1])):
                np.add.at(H, q + off, dep * wt * mask.ravel()[q] * .35)
            v = np.sqrt(np.maximum(v * v - dh * 1.2, .05)); v = np.minimum(v, 5); w *= .975; p = p2
    return h


def normal_y(h):
    gz, gx = np.gradient(h, CELL)
    return 1 / np.sqrt(1 + gx * gx + gz * gz)


def write_terrain(path, h, W):
    """W — (4, N, N) веса слоёв."""
    n = h.shape[0]; h = h.astype(np.float32); base = float(h.min())
    q = np.round((h.astype(np.float64) - base) * 1024).astype(np.int64)
    p = np.zeros_like(q)
    p[1:, 1:] = q[1:, :-1] + q[:-1, 1:] - q[:-1, :-1]
    p[0, 1:] = q[0, :-1]; p[1:, 0] = q[:-1, 0]
    d = (q - p).astype(np.int32)
    z = ((d.astype(np.int64) << 1) ^ (d.astype(np.int64) >> 31)).astype(np.uint32).ravel()
    planes = [((z >> (8 * k)) & 255).astype(np.uint8) for k in range(4)]
    W = np.maximum(W, 0); W = W / np.maximum(W.sum(0), 1e-6)
    w = np.floor(W * 255).astype(int); w[W.argmax(0), np.arange(n)[:, None], np.arange(n)[None]] += 255 - w.sum(0)
    for k in range(4):
        a = w[k].astype(np.int64)
        e = a.copy(); e[:, 1:] = a[:, 1:] - a[:, :-1]
        planes.append((e & 255).astype(np.uint8).ravel())
    raw = b"".join(x.tobytes() for x in planes)
    c = zlib.compressobj(9, zlib.DEFLATED, -15); zb = c.compress(raw) + c.flush()
    with open(path, "wb") as f:
        f.write(b"QTRN" + struct.pack("<II", 1, n) + struct.pack("<f", SIZE) + struct.pack("<I", 1) + struct.pack("<III", 0, n, 1) + struct.pack("<ffff", 40, SIZE, .5, .5) + struct.pack("<f", base) + struct.pack("<II", len(raw), len(zb)) + zb)
