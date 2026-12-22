#!/usr/bin/env python3
"""Склеивает exe движка и папку игры в один файл: exe + пак «QPCZ» + u64 смещение + «QPCKEND!».
Без потерь: картинки (WebP/PNG/JPG) кладутся как есть, байт в байт. Геометрия, сцены и звук сжимаются zlib
(распаковка при загрузке даёт исходные байты); одинаковые файлы хранятся один раз.
Оглавление: «QPCZ», u32 n, [u32 длина имени, имя, u8 способ (0 — как есть, 1 — zlib), u64 смещение от начала данных,
u64 размер, u64 размер после распаковки]…, затем данные."""
import os, struct, sys, shutil, hashlib, zlib, tempfile
exe, game, out = sys.argv[1:4]
exclude = set(sys.argv[4].split(',')) if len(sys.argv) > 4 else set()   # пути относительно папки игры
STORE = {'.webp', '.png', '.jpg', '.jpeg', '.ogg', '.mp3', '.terrain'}   # уже сжаты — как есть
files = []
for root, dirs, fs in os.walk(game, followlinks=True):
    dirs.sort()
    for f in sorted(fs):
        if f.startswith('.'): continue
        p = os.path.join(root, f); rel = os.path.relpath(p, game).replace(os.sep, '/')
        if rel not in exclude: files.append(rel)
blobs = {}; toc = []; raw_total = 0
tmp = tempfile.NamedTemporaryFile(delete=False, dir=os.path.dirname(os.path.abspath(out)) or '.', suffix='.pckdata')
pos = 0
for rel in files:
    data = open(os.path.join(game, rel), 'rb').read(); raw_total += len(data)
    h = hashlib.sha256(data).digest()
    if h in blobs: toc.append((rel,) + blobs[h]); continue
    method, stored = 0, data
    if os.path.splitext(rel)[1].lower() not in STORE and len(data) > 4096:
        z = zlib.compress(data, 9)
        if len(z) < len(data) * 0.97:
            assert zlib.decompress(z) == data
            method, stored = 1, z
    tmp.write(stored); ent = (method, pos, len(stored), len(data)); blobs[h] = ent; toc.append((rel,) + ent); pos += len(stored)
tmp.close()
shutil.copyfile(exe, out)
with open(out, 'ab') as o:
    start = o.tell(); o.write(b'QPCZ'); o.write(struct.pack('<I', len(toc)))
    for rel, method, off, size, raw in toc:
        nm = rel.encode('utf-8'); o.write(struct.pack('<I', len(nm))); o.write(nm); o.write(struct.pack('<BQQQ', method, off, size, raw))
    with open(tmp.name, 'rb') as f: shutil.copyfileobj(f, o, 16 << 20)
    o.write(struct.pack('<Q', start)); o.write(b'QPCKEND!')
os.remove(tmp.name)
print(out, len(files), 'files', len(blobs), 'unique', round(raw_total / 2**20), 'MiB ->', round(os.path.getsize(out) / 2**20), 'MiB')
