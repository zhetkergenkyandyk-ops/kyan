"""Сборка игры: python3 export.py <exe или бинарник quanta> <выход: папка> [имя]. Кладёт движок и пакет ресурсов рядом."""
import sys, os, struct, shutil
exe, out = sys.argv[1:3]; name = sys.argv[3] if len(sys.argv) > 3 else 'Efir0444'; G = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'game'); os.makedirs(out, exist_ok=True); fs = []
for d, dd, f in os.walk(G):
    dd[:] = [x for x in dd if not x.startswith('.')]
    for x in f:
        if x != '_test.lua' and not x.startswith('.'): p = os.path.join(d, x); fs.append((os.path.relpath(p, G).replace(os.sep, '/'), p))
fs.sort(); ext = os.path.splitext(exe)[1]
with open(f'{out}/{name}.pck', 'wb') as o:
    o.write(b'QPCK' + struct.pack('<I', len(fs)))
    for r, p in fs: b = open(p, 'rb').read(); r = r.encode(); o.write(struct.pack('<I', len(r)) + r + struct.pack('<Q', len(b)) + b)
shutil.copy(exe, f'{out}/{name}{ext}'); os.chmod(f'{out}/{name}{ext}', 0o755); print(len(fs), 'файлов', os.path.getsize(f'{out}/{name}.pck') >> 20, 'МБ')
