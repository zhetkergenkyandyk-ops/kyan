#!/usr/bin/env python3
"""phmodel.py outdir res id... — модели Poly Haven (CC0) в glTF с текстурами (как есть, без пережатия)"""
import sys, os, json, urllib.request, concurrent.futures as cf
o = urllib.request.build_opener(); o.addheaders = [('User-Agent', 'Mozilla/5.0 (texture-fetch)')]; urllib.request.install_opener(o)
out, res = sys.argv[1], sys.argv[2]; jobs = []
for i in sys.argv[3:]:
    d = json.load(urllib.request.urlopen('https://api.polyhaven.com/files/' + i)); g = d['gltf'][res]['gltf']; base = os.path.join(out, i)
    jobs.append((g['url'], os.path.join(base, os.path.basename(g['url'])), g['size']))
    for rel, v in g.get('include', {}).items(): jobs.append((v['url'], os.path.join(base, rel), v['size']))
def get(j):
    url, p, sz = j; os.makedirs(os.path.dirname(p), exist_ok=True)
    if os.path.exists(p) and os.path.getsize(p) == sz: return 'have'
    for t in range(4):
        try: urllib.request.urlretrieve(url, p + '.part'); os.replace(p + '.part', p); return 'ok'
        except Exception as e: err = e
    return 'FAIL %s %s' % (p, err)
with cf.ThreadPoolExecutor(8) as ex: r = list(ex.map(get, jobs))
print({k: r.count(k) for k in set(r)})
