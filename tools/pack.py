"""Упаковывает папку игры в .pck формата QuantaEngine: python3 tools/pack.py <куда.pck>"""
import struct, sys
from pathlib import Path

GAME = Path(__file__).resolve().parent.parent / 'game'


def main(out):
    files = sorted(p for p in GAME.rglob('*') if p.is_file() and '.quanta' not in p.parts[len(GAME.parts):-1])
    with open(out, 'wb') as f:
        f.write(b'QPCK' + struct.pack('<I', len(files)))
        for p in files:
            name = p.relative_to(GAME).as_posix().encode()
            data = p.read_bytes()
            f.write(struct.pack('<I', len(name)) + name + struct.pack('<Q', len(data)) + data)
    print(len(files), 'файлов,', round(Path(out).stat().st_size / 1e6, 1), 'МБ')


if __name__ == '__main__':
    main(sys.argv[1])
