#!/usr/bin/env python3
"""glb_extern.py папка_машины… — картинки из GLB машины выносятся в общую папку tex/ рядом (по содержимому, без дублей).
Колёса машины — 4 файла с одними и теми же текстурами: раньше каждая лежала 4–5 раз, теперь один раз
(и на видеокарте тоже одна — движок узнаёт файл по пути). PNG при этом сохраняется как WebP без потерь
(пиксели проверяются побайтово), JPEG и WebP копируются как есть — качество не меняется."""
import sys, os, io, json, hashlib
import numpy as np
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from glb_webp import read, write

def lossless_webp(raw):
    src = Image.open(io.BytesIO(raw)); src.load()
    mode = src.mode if src.mode in ('RGB', 'RGBA', 'L', 'LA') else ('RGBA' if 'A' in src.getbands() or 'transparency' in src.info else 'RGB')
    a = np.asarray(src.convert(mode))
    o = io.BytesIO(); src.convert('RGBA' if mode in ('RGBA', 'LA') else 'RGB').save(o, 'WEBP', lossless=True, quality=100, method=5, exact=True); w = o.getvalue()
    back = np.asarray(Image.open(io.BytesIO(w)).convert(mode))
    if back.shape != a.shape or not np.array_equal(back, a): raise RuntimeError('WebP не совпал с PNG')
    return w if len(w) < len(raw) else None

def remap(o, m):
    if isinstance(o, dict):
        for k, v in list(o.items()):
            if k == 'bufferView' and isinstance(v, int): o[k] = m[v]
            else: remap(v, m)
    elif isinstance(o, list):
        for v in o: remap(v, m)

def process(cardir):
    texdir = os.path.join(cardir, 'tex'); os.makedirs(texdir, exist_ok=True); cache = {}; before = after = 0
    for f in sorted(os.listdir(cardir)):
        if not f.endswith('.glb'): continue
        p = os.path.join(cardir, f); before += os.path.getsize(p)
        j, bin_ = read(p); bvs = j.get('bufferViews', []); drop = set()
        for im in j.get('images', []):
            if 'bufferView' not in im: continue
            bv = bvs[im['bufferView']]; raw = bin_[bv.get('byteOffset', 0):bv.get('byteOffset', 0) + bv['byteLength']]
            h = hashlib.sha1(raw).hexdigest()
            if h not in cache:
                mt = im.get('mimeType', '')
                if raw[:8] == b'\x89PNG\r\n\x1a\n':
                    w = lossless_webp(raw); data, ext = (w, 'webp') if w else (raw, 'png')
                elif raw[:4] == b'RIFF': data, ext = raw, 'webp'
                else: data, ext = raw, 'jpg'
                name = 'tex/%s.%s' % (h[:16], ext); open(os.path.join(cardir, name), 'wb').write(data); cache[h] = name
            drop.add(im.pop('bufferView')); im['uri'] = cache[h]
            im['mimeType'] = {'webp': 'image/webp', 'png': 'image/png', 'jpg': 'image/jpeg'}[cache[h].rsplit('.', 1)[1]]
        if not drop: continue
        keep = [k for k in range(len(bvs)) if k not in drop]; m = {k: i for i, k in enumerate(keep)}
        out = bytearray(); nb = []
        for k in keep:
            bv = bvs[k]; data = bin_[bv.get('byteOffset', 0):bv.get('byteOffset', 0) + bv['byteLength']]
            out += b'\0' * (-len(out) % 16); bv['byteOffset'] = len(out); out += data; nb.append(bv)
        j['bufferViews'] = nb; remap({kk: vv for kk, vv in j.items() if kk != 'bufferViews'}, m)
        j['buffers'][0]['byteLength'] = len(out)
        webp = {i for i, im in enumerate(j['images']) if im.get('mimeType') == 'image/webp'}
        for t in j.get('textures', []):
            if t.get('source') in webp: t.setdefault('extensions', {})['EXT_texture_webp'] = {'source': t.pop('source')}
        if webp:
            for key in ('extensionsUsed', 'extensionsRequired'):
                l = j.setdefault(key, [])
                if 'EXT_texture_webp' not in l: l.append('EXT_texture_webp')
        write(p, j, bytes(out))
    for f in os.listdir(cardir):
        if f.endswith('.glb'): after += os.path.getsize(os.path.join(cardir, f))
    after += sum(os.path.getsize(os.path.join(texdir, f)) for f in os.listdir(texdir))
    if not os.listdir(texdir): os.rmdir(texdir)
    print(cardir, '%.1f → %.1f МБ' % (before / 1e6, after / 1e6), flush=True)

if __name__ == '__main__':
    for d in sys.argv[1:]: process(d)
