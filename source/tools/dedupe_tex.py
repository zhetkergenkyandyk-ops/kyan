# одинаковые по содержимому текстуры машины — один файл (имя из исходной папки), неиспользуемые удаляются
import os, sys, hashlib, json
sys.path.insert(0, 'gen'); from glb_webp import read, write
for d in sys.argv[1:]:
    orig = os.path.join('interior/cars_orig', os.path.basename(d.rstrip('/')), 'tex'); tex = os.path.join(d, 'tex')
    if not os.path.isdir(tex): continue
    h = lambda p: hashlib.sha1(open(p, 'rb').read()).hexdigest()
    name = {}
    for f in sorted(os.listdir(orig)): name[h(os.path.join(orig, f))] = 'tex/' + f
    for f in sorted(os.listdir(tex)): name.setdefault(h(os.path.join(tex, f)), 'tex/' + f)
    used = set()
    for g in os.listdir(d):
        if not g.endswith('.glb'): continue
        j, b = read(os.path.join(d, g)); ch = False
        for im in j.get('images', []):
            if 'uri' not in im: continue
            new = name[h(os.path.join(d, im['uri']))]
            if not os.path.exists(os.path.join(d, new)): open(os.path.join(d, new), 'wb').write(open(os.path.join(orig, new[4:]), 'rb').read())
            if new != im['uri']: im['uri'] = new; ch = True
            used.add(new)
        if ch: write(os.path.join(d, g), j, b)
    for f in os.listdir(tex):
        if 'tex/' + f not in used: os.remove(os.path.join(tex, f))
