#!/usr/bin/env python3
"""ph4k.py outdir id... — оригиналы Poly Haven 4K (CC0): diff, nor_gl, disp, arm (jpg)"""
import sys, os, json, urllib.request, concurrent.futures as cf
o = urllib.request.build_opener(); o.addheaders = [('User-Agent', 'Mozilla/5.0 (texture-fetch)')]; urllib.request.install_opener(o)
out = sys.argv[1]; ids = sys.argv[2:]
MAP = {'diff': 'Diffuse', 'nor_gl': 'nor_gl', 'disp': 'Displacement', 'arm': 'arm'}
jobs = []
for i in ids:
    d = json.load(urllib.request.urlopen('https://api.polyhaven.com/files/' + i))
    for k, key in MAP.items():
        if key in d and '4k' in d[key]: jobs.append((d[key]['4k']['jpg']['url'], os.path.join(out, '%s_%s_4k.jpg' % (i, k)), d[key]['4k']['jpg']['size']))
def get(j):
    url, p, sz = j
    if os.path.exists(p) and os.path.getsize(p) == sz: return p, 'have'
    for t in range(4):
        try: urllib.request.urlretrieve(url, p + '.part'); os.replace(p + '.part', p); return p, 'ok'
        except Exception as e: err = e
    return p, 'FAIL %s' % err
with cf.ThreadPoolExecutor(6) as ex:
    for p, r in ex.map(get, jobs): print(r, os.path.basename(p), flush=True)
