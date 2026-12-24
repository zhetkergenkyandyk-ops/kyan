"""Точки ран на поверхности тел (поза привязки) → game/scripts/wounds.lua. spots.py ../game"""
import glob, json, os, struct, sys
import numpy as np
# имя: (сустав, смещение изнутри, направление наружу)
S = {'throat': ('neck', (0, .055, .0), (0, .05, 1)), 'neck_r': ('neck', (0, .05, .0), (-1, .0, .15)), 'neck_l': ('neck', (0, .05, 0), (1, 0, .15)), 'nape': ('neck', (0, .06, 0), (0, 0, -1)),
     'stump': ('neck', (0, .0, 0), (0, 0, 1)), 'stump_b': ('neck', (0, .0, 0), (0, 0, -1)), 'crown': ('head', (0, .12, 0), (.1, 1, -.35)), 'temple_r': ('head', (0, .11, .02), (-1, 0, .1)), 'temple_l': ('head', (0, .11, .02), (1, 0, .1)), 'occiput': ('head', (0, .11, 0), (0, .15, -1)), 'brow': ('head', (.02, .13, 0), (.1, .1, 1)), 'mouth': ('head', (0, .03, 0), (0, 0, 1)),
     'chest': ('spine3', (-.05, .02, 0), (0, 0, 1)), 'chest_l': ('spine3', (.07, -.03, 0), (0, 0, 1)), 'belly': ('spine1', (.04, .05, 0), (0, 0, 1)), 'belly_r': ('spine1', (-.07, .02, 0), (0, 0, 1)),
     'back_r': ('spine2', (-.08, .02, 0), (0, 0, -1)), 'back_l': ('spine2', (.07, .06, 0), (0, 0, -1)), 'kidney': ('spine1', (-.09, .03, 0), (0, 0, -1)), 'spine': ('spine3', (0, 0, 0), (0, 0, -1)),
     'sho_r': ('upperarm_r', (.03, .0, 0), (-.25, 1, 0)), 'sho_l': ('upperarm_l', (-.03, .0, 0), (.25, 1, 0)), 'arm_r': ('upperarm_r', (.02, -.03, 0), (0, 0, 1)), 'arm_l': ('upperarm_l', (-.02, -.03, 0), (0, 0, 1)), 'thigh': ('calf_r', (0, .10, 0), (-.2, 0, 1)), 'hand': ('hand_r', (0, 0, 0), (0, 1, 0)), 'cuff': ('forearm_r', (0, 0, 0), (0, 0, 1))}
def rd(p):
    b = open(p, 'rb').read(); n = struct.unpack('<I', b[12:16])[0]; j = json.loads(b[20:20 + n]); o = 28 + n
    def acc(i): a = j['accessors'][i]; v = j['bufferViews'][a['bufferView']]; t = {'SCALAR': 1, 'VEC3': 3, 'MAT4': 16}[a['type']]; dt = {5126: '<f4', 5125: '<u4', 5123: '<u2'}[a['componentType']]; return np.frombuffer(b, dt, a['count'] * t, o + v.get('byteOffset', 0) + a.get('byteOffset', 0)).reshape(-1, t)
    sk = j['skins'][0]; M = acc(sk['inverseBindMatrices']).reshape(-1, 4, 4); J = {j['nodes'][q]['name']: -M[i][3, :3] for i, q in enumerate(sk['joints'])}
    V = np.concatenate([acc(p['attributes']['POSITION']) for nd in j['nodes'] if 'mesh' in nd and not nd['name'].startswith('cap') for p in j['meshes'][nd['mesh']]['primitives']]); return J, V
o = ['-- создано tools/spots.py: точки ран на телах (метры, поза привязки)', 'return {']
for p in sorted(glob.glob(sys.argv[1] + '/models/*.glb')):
    k = os.path.basename(p)[:-4]
    if k == 'corpse' or k.endswith(('_head', '_arm_r', '_arm_l')): continue
    if b'"skins"' not in open(p, 'rb').read(200000): continue
    J, V = rd(p); r = []
    for s, (b, of, d) in S.items():
        c = J[b] + of; d = np.array(d, float); d /= np.linalg.norm(d); q = V - c; t = q @ d; e = np.linalg.norm(q - t[:, None] * d, axis=1); ok = (t > 0) & (t < (.11 if b == 'neck' else .16 if b == 'head' else .22)) & (e < .025); w = V[ok][np.argmax(t[ok])] if ok.any() else c + d * .07; r.append(f'{s} = {{ {w[0]:.3f}, {w[1]:.3f}, {w[2]:.3f} }}')
        if not ok.any(): print(k, 'мимо', s)
    o.append(f'  {k} = {{ ' + ', '.join(r) + ' },')
open(sys.argv[1] + '/scripts/wounds.lua', 'w').write('\n'.join(o) + '\n}\n')
