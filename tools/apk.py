#!/usr/bin/env python3
"""Сборка лёгкого APK.
   python3 apk.py путь/к/редактору/quanta выход.apk
Копирует игру во временную папку, облегчает там модели (без нормалей — свет уже запечён)
и крупные текстуры, потом экспортирует редактором. Исходные файлы игры не меняются.
Рядом с редактором должны лежать android/arm64-v8a/libquanta.so. Без экрана запускается через xvfb-run.
Ключ подписи редактор берёт из $XDG_CONFIG_HOME/quanta — с тем же ключом новая версия ставится поверх старой."""
import io, os, sys, shutil, subprocess, tempfile
from PIL import Image
from web import slim_glb

# (начало пути, наибольшая сторона текстуры, качество JPEG)
RULES = [('assets/cat/tb_', 512, 86), ('assets/cat/b_', 640, 86), ('assets/cat/', 768, 86), ('assets/room/', 1280, 84)]

def slim_image(rel, data):
    for prefix, side, q in RULES:
        if rel.startswith(prefix) and rel.endswith('.jpg'):
            im = Image.open(io.BytesIO(data))
            if max(im.size) > side:
                k = side / max(im.size)
                im = im.resize((round(im.width * k), round(im.height * k)), Image.LANCZOS)
            b = io.BytesIO(); im.save(b, 'JPEG', quality=q, optimize=True)
            return b.getvalue() if b.tell() < len(data) else data
    return data

def main():
    if len(sys.argv) != 3: sys.exit(__doc__)
    editor, out = map(os.path.abspath, sys.argv[1:])
    game = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'game')
    with tempfile.TemporaryDirectory() as tmp:
        proj = os.path.join(tmp, 'game')
        shutil.copytree(game, proj, ignore=shutil.ignore_patterns('README.md', 'export'))
        before = after = 0
        for d, _, names in os.walk(os.path.join(proj, 'assets')):
            for n in names:
                path = os.path.join(d, n); rel = os.path.relpath(path, proj).replace(os.sep, '/')
                data = open(path, 'rb').read(); before += len(data)
                if n.endswith('.glb'): data = slim_glb(data); open(path, 'wb').write(data)
                elif n.endswith('.jpg'): data = slim_image(rel, data); open(path, 'wb').write(data)
                after += len(data)
        print('ассеты: %d МБ → %d МБ' % (before >> 20, after >> 20))
        cmd = [editor, '--path', proj, '--cmds', 'apk:' + out, '--shot', os.path.join(tmp, 'ed.png'), '--frames', '30']
        if not os.environ.get('DISPLAY') and shutil.which('xvfb-run'): cmd = ['xvfb-run', '-a'] + cmd
        if os.path.exists(out): os.remove(out)
        subprocess.run(cmd, timeout=900, check=False)
    if not os.path.exists(out): sys.exit('APK не собран')
    print('APK: %d МБ' % (os.path.getsize(out) >> 20))

if __name__ == '__main__':
    main()
