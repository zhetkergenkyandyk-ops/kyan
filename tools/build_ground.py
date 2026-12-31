#!/usr/bin/env python3
"""python3 -I tools/build_ground.py <кэш> <куда> — слои земли: цвет + высота в альфе (для смешивания слоёв) и карта нормалей."""
import multiprocessing as mp
import os
import sys

import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter

USED = "aerial_rocks_02 aerial_grass_rock rock_face_03 sandy_gravel_02 snow_02 forrest_ground_01 rock_pitted_mossy brown_mud_leaves_01 leafy_grass cliff_side coast_sand_rocks_02 aerial_beach_01 withered_grass red_sand red_laterite_soil_stones forest_leaves_02 mossy_rock rocky_trail".split()


def one(a):
    t, src, out = a
    d = os.path.join(src, "textures", t); S = 1536
    c = Image.open(os.path.join(d, "Diffuse.jpg")).convert("RGB").resize((S, S), Image.LANCZOS)
    a = np.asarray(c).astype(float) / 255                      # убрать крупные пятна: иначе повтор плитки виден с высоты птичьего полёта
    low = np.stack([gaussian_filter(a[..., i], S / 22, mode="wrap") for i in range(3)], -1); mean = a.mean((0, 1))
    a = np.clip(a * (mean / np.maximum(low, .02)) ** .88, 0, 1); c = Image.fromarray((a * 255 + .5).astype("u1"))
    h = np.asarray(Image.open(next(os.path.join(d, f) for f in sorted(os.listdir(d)) if f.startswith("Displacement"))).resize((S, S), Image.LANCZOS)).astype(float)
    h = h[..., 0] if h.ndim == 3 else h
    lo, hi = np.percentile(h, (1, 99)); h = np.clip((h - lo) / max(hi - lo, 1e-6), 0, 1)
    im = Image.fromarray(np.dstack([np.asarray(c), (h * 254 + 1).astype("u1")]), "RGBA"); im.save(os.path.join(out, t + ".png"), optimize=True)      # движок читает отдельные картинки только PNG/JPEG
    n = Image.open(os.path.join(d, "nor_gl.jpg")).convert("RGB").resize((1024, 1024), Image.LANCZOS); n.save(os.path.join(out, t + "_n.jpg"), quality=88)
    return t


if __name__ == "__main__":
    src, out = sys.argv[1:3]; os.makedirs(out, exist_ok=True)
    with mp.Pool(4) as p:
        print(len(p.map(one, [(t, src, out) for t in USED])), "слоёв")
