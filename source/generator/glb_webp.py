#!/usr/bin/env python3
"""glb_webp.py файлы.glb… — PNG внутри GLB → WebP без потерь (EXT_texture_webp).
Пиксели те же (проверяется побайтово), файл меньше. Остальные буферы переписываются как есть."""
import sys, os, io, json, struct
import numpy as np
from PIL import Image
from concurrent.futures import ProcessPoolExecutor

def read(p):
    b = open(p, 'rb').read(); assert b[:4] == b'glTF'
    jl = struct.unpack('<I', b[12:16])[0]; j = json.loads(b[20:20 + jl])
    off = 20 + jl; bin_ = b''
    if off < len(b): bl = struct.unpack('<I', b[off:off + 4])[0]; bin_ = b[off + 8:off + 8 + bl]
    return j, bin_

def write(p, j, bin_):
    js = json.dumps(j, separators=(',', ':')).encode(); js += b' ' * (-len(js) % 4); bin_ += b'\0' * (-len(bin_) % 4)
    out = b'glTF' + struct.pack('<II', 2, 12 + 8 + len(js) + 8 + len(bin_)) + struct.pack('<I', len(js)) + b'JSON' + js + struct.pack('<I', len(bin_)) + b'BIN\0' + bin_
    open(p + '.tmp', 'wb').write(out); os.replace(p + '.tmp', p)

def conv(p):
    j, bin_ = read(p); bvs = j.get('bufferViews', []); before = os.path.getsize(p)
    newdata = {}
    for ii, im in enumerate(j.get('images', [])):
        if im.get('mimeType') != 'image/png' or 'bufferView' not in im: continue
        bv = bvs[im['bufferView']]; raw = bin_[bv.get('byteOffset', 0):bv.get('byteOffset', 0) + bv['byteLength']]
        src = Image.open(io.BytesIO(raw)); src.load()
        mode = src.mode if src.mode in ('RGB', 'RGBA', 'L', 'LA') else ('RGBA' if 'A' in src.getbands() or 'transparency' in src.info else 'RGB')
        a = np.asarray(src.convert(mode))
        save = src.convert('RGBA' if mode in ('RGBA', 'LA') else 'RGB')
        o = io.BytesIO(); save.save(o, 'WEBP', lossless=True, quality=100, method=5, exact=True); w = o.getvalue()
        back = np.asarray(Image.open(io.BytesIO(w)).convert(mode))
        if back.shape != a.shape or not np.array_equal(back, a): return p, 'MISMATCH image %d' % ii
        if len(w) >= len(raw): continue
        newdata[im['bufferView']] = w; im['mimeType'] = 'image/webp'
    if not newdata: return p, 'нет PNG'
    # пересобрать BIN: все bufferView по порядку, с выравниванием 4 (для 16 — на всякий случай)
    out = bytearray()
    for k, bv in enumerate(bvs):
        data = newdata.get(k) or bin_[bv.get('byteOffset', 0):bv.get('byteOffset', 0) + bv['byteLength']]
        out += b'\0' * (-len(out) % 16); bv['byteOffset'] = len(out); bv['byteLength'] = len(data); out += data
    j['buffers'][0]['byteLength'] = len(out)
    # текстуры с WebP-картинкой: source → EXT_texture_webp
    webp = {i for i, im in enumerate(j['images']) if im.get('mimeType') == 'image/webp'}
    for t in j.get('textures', []):
        if t.get('source') in webp:
            t.setdefault('extensions', {})['EXT_texture_webp'] = {'source': t.pop('source')}
    for key in ('extensionsUsed', 'extensionsRequired'):
        l = j.setdefault(key, []);
        if 'EXT_texture_webp' not in l: l.append('EXT_texture_webp')
    write(p, j, bytes(out))
    return p, '%.1f → %.1f МБ' % (before / 1e6, os.path.getsize(p) / 1e6)

if __name__ == '__main__':
    with ProcessPoolExecutor(4) as ex:
        for p, r in ex.map(conv, sys.argv[1:]): print(p, r, flush=True)
