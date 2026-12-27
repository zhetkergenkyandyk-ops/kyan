"""Бесшовная текстура лавы: тёмная корка с раскалёнными трещинами."""
import os

import numpy as np
from PIL import Image

N = 512
rng = np.random.default_rng(11)
y, x = np.mgrid[0:N, 0:N] / N


def noise(cells):
    g = rng.random((cells, cells))
    fx, fy = x * cells, y * cells
    ix, iy = fx.astype(int), fy.astype(int)
    tx, ty = fx - ix, fy - iy
    tx, ty = tx * tx * (3 - 2 * tx), ty * ty * (3 - 2 * ty)
    a, b = g[iy % cells, ix % cells], g[iy % cells, (ix + 1) % cells]
    c, d = g[(iy + 1) % cells, ix % cells], g[(iy + 1) % cells, (ix + 1) % cells]
    return (a * (1 - tx) + b * tx) * (1 - ty) + (c * (1 - tx) + d * tx) * ty


warp_x = x + (noise(8) - 0.5) * 0.09 + (noise(24) - 0.5) * 0.03
warp_y = y + (noise(8) - 0.5) * 0.09 + (noise(24) - 0.5) * 0.03
pts = rng.random((46, 2))
d1 = np.full((N, N), 9.0)
d2 = np.full((N, N), 9.0)
for px, py in pts:
    dx = np.abs(warp_x - px) % 1
    dy = np.abs(warp_y - py) % 1
    d = np.hypot(np.minimum(dx, 1 - dx), np.minimum(dy, 1 - dy))
    d2 = np.where(d < d1, d1, np.minimum(d2, d))
    d1 = np.minimum(d1, d)
crack = np.exp(-(d2 - d1) / 0.018)
glow = np.clip(crack + 0.22 * np.exp(-(d2 - d1) / 0.07) + (noise(6) - 0.62) * 0.8, 0, 1)
crust = 0.5 + noise(64) * 0.5
stops = np.array([0.0, 0.25, 0.55, 0.8, 1.0])
cols = np.array([[46, 12, 10], [110, 22, 8], [225, 70, 6], [255, 150, 20], [255, 236, 130]])
img = np.stack([np.interp(glow, stops, cols[:, i]) for i in range(3)], -1)
img *= np.where(glow[..., None] < 0.3, 0.6 + 0.4 * crust[..., None], 1)
out = os.path.join(os.path.dirname(__file__), '..', 'game', 'assets', 'tex', 'lava.jpg')
Image.fromarray(np.clip(img, 0, 255).astype(np.uint8)).save(out, quality=90)
