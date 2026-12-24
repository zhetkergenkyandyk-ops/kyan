"""Быстрая замена движений в готовых GLB без перерисовки текстур. reanim.py <папка из> <папка в> [имена]"""
import json, os, struct, sys
import numpy as np
from types import SimpleNamespace as NS
from mh import GLB, BONES
import anims
SRC = {'hero': ('Male_Adult_18',), 'orderly': ('Medical_Male_05', 1.045, 1.05), 'orderly2': ('Medical_Male_04', 1.03, 1.04), 'hunter': ('Gardener_Male_01', 1.01, 1.03), 'hunter2': ('Police_Male_02', 1.02, 1.02), 'runner': ('Business_Male_04', .985, .95), 'runner2': ('Construction_Male_04', .99, .97), 'director': None}
def height(n):
    d = anims.KMO + '/../meta'; os.makedirs(d, exist_ok=True); p = f'{d}/H_{n}'
    if not os.path.exists(p):
        from people import Person
        open(p, 'w').write(str(1.98 if SRC[n] is None else float(Person(*SRC[n]).H)))
    return float(open(p).read())
def run(src, dst, n):
    b = open(f'{src}/{n}.glb', 'rb').read(); l = struct.unpack('<I', b[12:16])[0]; j = json.loads(b[20:20 + l]); B = b[28 + l:]
    va = lambda a: np.frombuffer(B, '<f4', j['accessors'][a]['count'] * 16, j['bufferViews'][j['accessors'][a]['bufferView']]['byteOffset']).reshape(-1, 4, 4)
    J = -va(j['skins'][0]['inverseBindMatrices'])[:len(BONES), 3, :3].astype(float); drop = {x for a in j['animations'] for s in a['samplers'] for x in (s['input'], s['output'])}; dv = {j['accessors'][a]['bufferView'] for a in drop}
    g = GLB(); g.j = {**{k: [] for k in g.j if isinstance(g.j[k], list)}, **j}; g.j['animations'] = []; mv = {}; vs = []
    for i, v in enumerate(j['bufferViews']):
        if i in dv: continue
        while len(g.b) % 4: g.b.append(0)
        o = v.get('byteOffset', 0); mv[i] = len(vs); vs.append({**v, 'byteOffset': len(g.b)}); g.b += B[o:o + v['byteLength']]
    g.j['bufferViews'] = vs; ma = {}; ac = []
    for i, a in enumerate(j['accessors']):
        if i in drop: continue
        ma[i] = len(ac); ac.append({**a, 'bufferView': mv[a['bufferView']]})
    g.j['accessors'] = ac
    for m in g.j['meshes']:
        for p in m['primitives']:
            p['attributes'] = {k: ma[v] for k, v in p['attributes'].items()}
            if 'indices' in p: p['indices'] = ma[p['indices']]
    for m in g.j['images']:
        if 'bufferView' in m: m['bufferView'] = mv[m['bufferView']]
    s = g.j['skins'][0]; s['inverseBindMatrices'] = ma[s['inverseBindMatrices']]; g.ids = s['joints']
    for a in anims.make({'orderly2': 'orderly', 'hunter2': 'hunter', 'runner2': 'runner'}.get(n, n))(NS(J=J, H=height(n))): g.anim(*a)
    g.save(f'{dst}/{n}.glb'); print(n, len(b) >> 20, 'МБ,', len(g.j['animations']), 'движений')
if __name__ == '__main__':
    os.makedirs(sys.argv[2], exist_ok=True)
    for n in sys.argv[3:] or SRC: run(sys.argv[1], sys.argv[2], n)
