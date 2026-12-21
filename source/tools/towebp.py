#!/usr/bin/env python3
"""towebp.py файлы.png… — копия в WebP без потерь (пиксели те же, файл на ~25–30% меньше PNG); проверка побайтового совпадения"""
import sys, os, numpy as np
from PIL import Image
from concurrent.futures import ProcessPoolExecutor
def conv(p):
    q = p[:-4] + '.webp'
    if os.path.exists(q) and os.path.getmtime(q) >= os.path.getmtime(p): return q, 'have'
    im = Image.open(p); im.load()
    im.save(q + '.tmp', 'WEBP', lossless=True, quality=100, method=5, exact=True)
    a = np.asarray(im.convert(im.mode)); b = np.asarray(Image.open(q + '.tmp').convert(im.mode))
    if a.shape != b.shape or not np.array_equal(a, b): os.remove(q + '.tmp'); return q, 'MISMATCH'
    os.replace(q + '.tmp', q); return q, '%d→%d MB' % (os.path.getsize(p) >> 20, os.path.getsize(q) >> 20)
if __name__ == '__main__':
    with ProcessPoolExecutor(min(8, os.cpu_count())) as ex:
        for q, r in ex.map(conv, sys.argv[1:]): print(os.path.basename(q), r, flush=True)
