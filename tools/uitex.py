"""Текстуры интерфейса. python3 uitex.py <папка ui>"""
import sys, os
import numpy as np
from PIL import Image, ImageFilter
from mh import fbm, ss
d = sys.argv[1]; os.makedirs(d, exist_ok=True); W, H = 960, 540
y, x = np.mgrid[0:H, 0:W]; u, v = x / W * 2 - 1, y / H * 2 - 1; P = np.stack([x / 60., y / 60., x * 0], -1); n = fbm(P, 5); n2 = fbm(P * 3 + 9, 4)
r = np.sqrt((u * .92) ** 2 + v ** 2); a = ss(.72, 1.15, r + (n - .5) * .8); spots = ss(.66, .70, n2) * ss(.45, 1.0, r); a = np.clip(a + spots * .8, 0, 1); c = np.stack([.30 * (.5 + n), .012 + 0 * n, .012 + 0 * n], -1)
Image.fromarray((np.concatenate([np.clip(c, 0, 1), a[..., None]], -1) * 255).astype(np.uint8), 'RGBA').save(f'{d}/blood.png')
a = ss(.55, 1.35, r); Image.fromarray((np.stack([0 * a, 0 * a, .02 + 0 * a, a], -1) * 255).astype(np.uint8), 'RGBA').save(f'{d}/vign.png')
ln = (y % 3 == 0) * .30; g = np.random.default_rng(1); band = ss(.10, 0, np.abs(v - .62)) * (g.random((H, 1)) > .4) * .22; ns = g.random((H, W)) * .10; a = np.clip(ln + band + ns, 0, 1); col = (band + ns * .5) / np.maximum(a, 1e-3); Image.fromarray((np.stack([col, col, col * 1.05, a], -1).clip(0, 1) * 255).astype(np.uint8), 'RGBA').save(f'{d}/scan.png')
