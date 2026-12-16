#!/usr/bin/env python3
"""Сборка «Ловкость рук» для Windows и репак по частям.

1. Все файлы игры (game/, кроме служебной .quanta/) упаковываются в пак QPCK.
2. Пак дописывается в конец Quanta.exe (формат движка: пак + u64 смещение + «QPCKEND!») —
   получается один самостоятельный LovkostRuk.exe, который сразу запускает игру.
3. Папка релиза сжимается 7-Zip в многотомный архив (части по --part МБ).

Пример:  python3 tools/build_repack.py --engine /путь/Quanta.exe --part 20
"""
import argparse, os, shutil, struct, subprocess, sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..'))
GAME = os.path.join(ROOT, 'game')


def game_files():
    out = []
    for d, dirs, files in os.walk(GAME):
        dirs[:] = sorted(x for x in dirs if not x.startswith('.'))
        for f in sorted(files):
            if f.startswith('.') or f.endswith(('.import', '.tmp')): continue
            p = os.path.join(d, f)
            out.append(os.path.relpath(p, GAME).replace(os.sep, '/'))
    return out


def write_pack(fh, files):
    start = fh.tell()
    fh.write(b'QPCK'); fh.write(struct.pack('<I', len(files)))
    for rel in files:
        data = open(os.path.join(GAME, rel), 'rb').read()
        name = rel.encode('utf-8')
        fh.write(struct.pack('<I', len(name))); fh.write(name)
        fh.write(struct.pack('<Q', len(data))); fh.write(data)
    return start


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--engine', required=True, help='Quanta.exe (Windows x64) из архива движка')
    ap.add_argument('--out', default=os.path.join(ROOT, 'repack'))
    ap.add_argument('--part', type=int, default=20, help='размер части архива, МБ')
    ap.add_argument('--linux', help='дополнительно собрать Linux-версию из этого бинарника quanta (для проверки)')
    a = ap.parse_args()

    files = game_files()
    total = sum(os.path.getsize(os.path.join(GAME, f)) for f in files)
    print(f'файлов игры: {len(files)}, {total / 1048576:.1f} МБ')

    stage = os.path.join(a.out, 'build', 'LovkostRuk')
    shutil.rmtree(os.path.join(a.out, 'build'), ignore_errors=True)
    os.makedirs(stage)
    exe = os.path.join(stage, 'LovkostRuk.exe')
    shutil.copyfile(a.engine, exe)
    with open(exe, 'r+b') as fh:
        fh.seek(0, 2)
        start = write_pack(fh, files)
        fh.write(struct.pack('<Q', start)); fh.write(b'QPCKEND!')
    print(f'LovkostRuk.exe: {os.path.getsize(exe) / 1048576:.1f} МБ (пак с {start} байта)')
    shutil.copyfile(os.path.join(ROOT, 'game', 'README.md'), os.path.join(stage, 'ПРОЧТИ.md'))

    if a.linux:
        lin = os.path.join(a.out, 'build', 'lovkost_ruk_linux')
        shutil.copyfile(a.linux, lin)
        with open(lin, 'r+b') as fh:
            fh.seek(0, 2); s = write_pack(fh, files); fh.write(struct.pack('<Q', s)); fh.write(b'QPCKEND!')
        os.chmod(lin, 0o755)
        print('Linux-сборка для проверки:', lin)

    # многотомный архив
    for f in os.listdir(a.out):
        if f.startswith('LovkostRuk.7z'): os.remove(os.path.join(a.out, f))
    arc = os.path.join(a.out, 'LovkostRuk.7z')
    subprocess.check_call(['7z', 'a', '-t7z', '-mx=9', '-m0=lzma2', '-md=64m', f'-v{a.part}m', arc, 'LovkostRuk'],
                          cwd=os.path.join(a.out, 'build'), stdout=subprocess.DEVNULL)
    parts = sorted(f for f in os.listdir(a.out) if f.startswith('LovkostRuk.7z'))
    for p in parts: print(' ', p, f'{os.path.getsize(os.path.join(a.out, p)) / 1048576:.1f} МБ')
    # контрольные суммы
    import hashlib
    with open(os.path.join(a.out, 'SHA256SUMS.txt'), 'w') as fh:
        for p in parts:
            fh.write(hashlib.sha256(open(os.path.join(a.out, p), 'rb').read()).hexdigest() + '  ' + p + '\n')
    print('готово:', len(parts), 'частей')


if __name__ == '__main__':
    main()
