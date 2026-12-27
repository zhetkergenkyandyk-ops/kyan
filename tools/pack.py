"""Собирает игру в пак Quanta и (по желанию) вшивает его в плеер.

    python3 tools/pack.py Quanta.exe MikoJungle.exe   # готовый exe с игрой внутри
    python3 tools/pack.py - game.pck                  # только пак

Формат (core/util.cpp, writePack): «QPCK», u32 число файлов,
[u32 длина имени, имя, u64 размер, байты]…; у встроенного пака в конце
u64 смещение и «QPCKEND!».
"""
import os
import struct
import sys

GAME = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'game')


def files():
    for root, dirs, names in os.walk(GAME):
        dirs[:] = sorted(d for d in dirs if not d.startswith('.'))
        for n in sorted(names):
            if not n.startswith('.'):
                full = os.path.join(root, n)
                yield os.path.relpath(full, GAME).replace(os.sep, '/'), full


def main(player, out):
    items = list(files())
    with open(out, 'wb') as f:
        if player != '-':
            with open(player, 'rb') as p:
                f.write(p.read())
        start = f.tell()
        f.write(b'QPCK' + struct.pack('<I', len(items)))
        for rel, full in items:
            name = rel.encode()
            with open(full, 'rb') as src:
                data = src.read()
            f.write(struct.pack('<I', len(name)) + name + struct.pack('<Q', len(data)) + data)
        if player != '-':
            f.write(struct.pack('<Q', start) + b'QPCKEND!')
    os.chmod(out, 0o755)
    print(f'{out}: {len(items)} файлов, {os.path.getsize(out) / 1e6:.1f} МБ')


if __name__ == '__main__':
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2])
