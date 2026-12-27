#!/usr/bin/env python3
"""Собирает игру в один exe — так же, как «Экспорт» в редакторе Quanta: копия движка + пак проекта в конце.
  python3 tools/pack_game.py <Quanta.exe с патчем engine-patch/save.patch> <результат.exe> [папка проекта]"""
import os, shutil, struct, sys

def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    engine, out = sys.argv[1], sys.argv[2]
    root = sys.argv[3] if len(sys.argv) > 3 else os.path.join(os.path.dirname(__file__), '..', 'game')
    files = []
    for d, dirs, names in os.walk(root):
        dirs[:] = sorted(x for x in dirs if not x.startswith('.') and x != 'export')
        files += [os.path.relpath(os.path.join(d, n), root).replace(os.sep, '/') for n in sorted(names) if not n.endswith('.md')]
    shutil.copyfile(engine, out)
    start = os.path.getsize(out)
    with open(out, 'ab') as f:
        f.write(b'QPCK' + struct.pack('<I', len(files)))
        for rel in files:
            with open(os.path.join(root, rel), 'rb') as src:
                data = src.read()
            name = rel.encode('utf-8')
            f.write(struct.pack('<I', len(name)) + name + struct.pack('<Q', len(data)) + data)
        f.write(struct.pack('<Q', start) + b'QPCKEND!')
    os.chmod(out, 0o755)
    print(f'{out}: {len(files)} файлов игры, {os.path.getsize(out) // 1024} КБ')

main()
