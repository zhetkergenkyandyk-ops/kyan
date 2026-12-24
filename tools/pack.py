#!/usr/bin/env python3
"""Игра одним файлом: копия движка (Quanta.exe или quanta), к которой дописан пак проекта.
   python3 pack.py путь/к/Quanta.exe KotBarista.exe"""
import os, sys, shutil, struct
if len(sys.argv) != 3: sys.exit(__doc__)
exe, out = sys.argv[1:]
game = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'game')
files = []
for root, dirs, names in os.walk(game):
    dirs[:] = sorted(d for d in dirs if d not in ('.quanta', 'export'))
    files += [os.path.relpath(os.path.join(root, n), game).replace(os.sep, '/') for n in sorted(names) if n != 'README.md']
shutil.copy(exe, out)
with open(out, 'ab') as f:
    f.seek(0, 2); start = f.tell()
    f.write(b'QPCK' + struct.pack('<I', len(files)))
    for rel in files:
        data = open(os.path.join(game, rel), 'rb').read(); name = rel.encode()
        f.write(struct.pack('<I', len(name)) + name + struct.pack('<Q', len(data)) + data)
    f.write(struct.pack('<Q', start) + b'QPCKEND!')
os.chmod(out, 0o755)
print(out, len(files), 'файлов,', os.path.getsize(out) // (1 << 20), 'МБ')
