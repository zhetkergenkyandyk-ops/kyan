import sys, json, urllib.request, concurrent.futures as cf
o = urllib.request.build_opener(); o.addheaders = [('User-Agent', 'Mozilla/5.0 (texture-fetch)')]; urllib.request.install_opener(o)
res = sys.argv[1]
def f(i):
    d = json.load(urllib.request.urlopen('https://api.polyhaven.com/files/' + i))
    g = d['gltf'][res]['gltf']; tot = g['size'] + sum(v['size'] for v in g.get('include', {}).values())
    return i, tot
with cf.ThreadPoolExecutor(8) as ex:
    S = 0
    for i, t in ex.map(f, sys.argv[2:]): S += t; print('%-32s %6.1f MB' % (i, t / 2**20))
    print('TOTAL %.0f MB' % (S / 2**20))
