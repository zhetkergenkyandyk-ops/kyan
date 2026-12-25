#!/usr/bin/env python3
"""Веб-версия для iPhone (и любого браузера).
   python3 web.py путь/к/build-web выходная_папка
build-web — движок, собранный Emscripten (index.js, index.wasm). Нужен Pillow.
Модели в вебе облегчаются (без нормалей — свет и так запечён), крупные текстуры уменьшаются,
пак сжимается gzip и режется на части."""
import os, sys, io, json, gzip, struct, shutil, hashlib
from PIL import Image

LIMIT = {'assets/cat/': 768, 'assets/room/': 1024}   # наибольшая сторона текстуры
PART = 32 << 20

def slim_glb(data):
    if data[:4] != b'glTF': return data
    jl = struct.unpack_from('<I', data, 12)[0]
    j = json.loads(data[20:20 + jl]); off = 20 + jl
    bl = struct.unpack_from('<I', data, off)[0]; blob = data[off + 8:off + 8 + bl]
    for m in j.get('meshes', []):
        for p in m['primitives']:
            p['attributes'].pop('NORMAL', None); p['attributes'].pop('TANGENT', None)
    used = []
    def acc(i):
        if i not in used: used.append(i)
        return used.index(i)
    for m in j.get('meshes', []):
        for p in m['primitives']:
            p['attributes'] = {k: acc(v) for k, v in p['attributes'].items()}
            if 'indices' in p: p['indices'] = acc(p['indices'])
            if 'targets' in p: p['targets'] = [{k: acc(v) for k, v in t.items() if k == 'POSITION'} for t in p['targets']]
    for s in j.get('skins', []):
        if 'inverseBindMatrices' in s: s['inverseBindMatrices'] = acc(s['inverseBindMatrices'])
    for a in j.get('animations', []):
        for s in a['samplers']: s['input'] = acc(s['input']); s['output'] = acc(s['output'])
    accessors = [j['accessors'][i] for i in used]
    views, out = [], bytearray()
    def view(i):
        v = dict(j['bufferViews'][i]); start = v.get('byteOffset', 0)
        while len(out) % 4: out.append(0)
        v['byteOffset'] = len(out); out.extend(blob[start:start + v['byteLength']])
        views.append(v); return len(views) - 1
    seen = {}
    for a in accessors:
        assert 'sparse' not in a
        i = a['bufferView']
        if i not in seen: seen[i] = view(i)
        a['bufferView'] = seen[i]
    for im in j.get('images', []):
        if 'bufferView' in im: im['bufferView'] = view(im['bufferView'])
    j['accessors'] = accessors; j['bufferViews'] = views
    while len(out) % 4: out.append(0)
    j['buffers'] = [{'byteLength': len(out)}]
    js = json.dumps(j, separators=(',', ':')).encode(); js += b' ' * (-len(js) % 4)
    total = 12 + 8 + len(js) + 8 + len(out)
    return (struct.pack('<4sII', b'glTF', 2, total) + struct.pack('<I4s', len(js), b'JSON') + js
            + struct.pack('<I4s', len(out), b'BIN\0') + bytes(out))

def slim_image(rel, data):
    for prefix, side in LIMIT.items():
        if rel.startswith(prefix):
            im = Image.open(io.BytesIO(data))
            if max(im.size) <= side: return data
            k = side / max(im.size)
            im = im.resize((round(im.width * k), round(im.height * k)), Image.LANCZOS)
            b = io.BytesIO()
            if rel.endswith('.jpg'): im.save(b, 'JPEG', quality=88)
            else: im.save(b, 'PNG', optimize=True)
            return b.getvalue()
    return data

def main():
    if len(sys.argv) != 3: sys.exit(__doc__)
    build, out = sys.argv[1:]
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    game, web = os.path.join(root, 'game'), os.path.join(root, 'web')
    files = []
    for d, dirs, names in os.walk(game):
        dirs[:] = sorted(x for x in dirs if x not in ('.quanta', 'export'))
        files += [os.path.relpath(os.path.join(d, n), game).replace(os.sep, '/') for n in sorted(names) if n != 'README.md']
    pak = io.BytesIO(); pak.write(b'QPCK' + struct.pack('<I', len(files)))
    for rel in files:
        data = open(os.path.join(game, rel), 'rb').read()
        if rel.endswith('.glb'): data = slim_glb(data)
        elif rel.endswith(('.jpg', '.png')): data = slim_image(rel, data)
        name = rel.encode()
        pak.write(struct.pack('<I', len(name)) + name + struct.pack('<Q', len(data)) + data)
    pak = pak.getvalue()
    packed = gzip.compress(pak, 9, mtime=0)
    os.makedirs(out, exist_ok=True)
    for f in os.listdir(out):
        if f.startswith('game.pck'): os.remove(os.path.join(out, f))
    parts = []
    for i in range(0, len(packed), PART):
        parts.append('game.pck.%d' % len(parts))
        open(os.path.join(out, parts[-1]), 'wb').write(packed[i:i + PART])
    code = b''
    for n in ('index.js', 'index.wasm'):
        shutil.copy(os.path.join(build, n), os.path.join(out, n)); code += open(os.path.join(build, n), 'rb').read()
    ver = hashlib.sha1(packed + code).hexdigest()[:10]
    for n in ('index.html', 'sw.js', 'manifest.webmanifest'):
        s = open(os.path.join(web, n), encoding='utf-8').read()
        s = s.replace('@VER@', ver).replace('@PARTS@', json.dumps(parts)).replace('@SIZE@', str(len(packed))).replace('@RAW@', str(len(pak)))
        open(os.path.join(out, n), 'w', encoding='utf-8').write(s)
    icon = Image.open(os.path.join(game, 'icon.png')).convert('RGB')
    for side in (180, 512): icon.resize((side, side), Image.LANCZOS).save(os.path.join(out, 'icon-%d.png' % side))
    open(os.path.join(out, '.nojekyll'), 'w').close()
    print('пак %d МБ → сжато %d МБ, частей %d, версия %s' % (len(pak) >> 20, len(packed) >> 20, len(parts), ver))

if __name__ == '__main__':
    main()
