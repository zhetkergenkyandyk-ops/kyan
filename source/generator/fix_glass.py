# У исходной модели хэтчбека стёкла «разбиты» текстурой прозрачности — в игре это читается как дефект.
# Делаем стёкла целыми: ровная тонировка вместо текстуры. python3 fix_glass.py game
import sys, os, json, struct
p = os.path.join(sys.argv[1], 'cars', 'scatto', 'body.glb')
d = open(p, 'rb').read(); n = struct.unpack('<I', d[12:16])[0]; j = json.loads(d[20:20 + n]); rest = d[20 + n:]
for m in j['materials']:
    if m.get('name') == 'gt_windows':
        m.clear(); m.update({'name': 'gt_windows', 'alphaMode': 'BLEND', 'doubleSided': True,
                             'pbrMetallicRoughness': {'baseColorFactor': [0.015, 0.022, 0.028, 0.55], 'metallicFactor': 0.0, 'roughnessFactor': 0.04}})
js = json.dumps(j, separators=(',', ':')).encode(); js += b' ' * (-len(js) % 4)
open(p, 'wb').write(struct.pack('<III', 0x46546C67, 2, 20 + len(js) + len(rest)) + struct.pack('<II', len(js), 0x4E4F534A) + js + rest)
