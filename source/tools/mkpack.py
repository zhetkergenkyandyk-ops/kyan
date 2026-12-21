#!/usr/bin/env python3
"""Склеивает exe движка и папку игры в один файл: exe + пак «QPCK» + u64 смещение + «QPCKEND!».
Файлы кладутся как есть, без пересжатия."""
import os, struct, sys, shutil
exe, game, out = sys.argv[1:4]
exclude = set(sys.argv[4].split(',')) if len(sys.argv) > 4 else set()   # пути относительно папки игры
files = []
for root, dirs, fs in os.walk(game):
    dirs.sort()
    for f in sorted(fs):
        if f.startswith('.'): continue
        p = os.path.join(root, f); rel = os.path.relpath(p, game).replace(os.sep, '/')
        if rel not in exclude: files.append(rel)
shutil.copyfile(exe, out)
with open(out, 'ab') as o:
    start = o.tell(); o.write(b'QPCK'); o.write(struct.pack('<I', len(files)))
    for rel in files:
        nm = rel.encode('utf-8'); sz = os.path.getsize(os.path.join(game, rel))
        o.write(struct.pack('<I', len(nm))); o.write(nm); o.write(struct.pack('<Q', sz))
        with open(os.path.join(game, rel), 'rb') as f: shutil.copyfileobj(f, o, 16 << 20)
    o.write(struct.pack('<Q', start)); o.write(b'QPCKEND!')
print(out, len(files), 'files', round(os.path.getsize(out) / 2**20), 'MiB')
