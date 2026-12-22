import json, struct, sys, os
src, dst = sys.argv[1], sys.argv[2]
j = json.load(open(src)); d = os.path.dirname(src)
binb = open(os.path.join(d, j['buffers'][0]['uri']), 'rb').read()
for k in ('images', 'textures', 'samplers'): j.pop(k, None)
for m in j.get('materials', []):
    pbr = m.get('pbrMetallicRoughness', {})
    for t in ('baseColorTexture', 'metallicRoughnessTexture'): pbr.pop(t, None)
    for t in ('normalTexture', 'occlusionTexture', 'emissiveTexture'): m.pop(t, None)
    for e in list(m.get('extensions', {})):
        if e not in ('KHR_materials_clearcoat', 'KHR_materials_emissive_strength'): m['extensions'].pop(e)
    for e in m.get('extensions', {}).values():
        for k in [k for k in e if k.endswith('Texture')]: e.pop(k)
j['buffers'][0].pop('uri'); j['buffers'][0]['byteLength'] = len(binb)
js = json.dumps(j, separators=(',', ':')).encode(); js += b' ' * (-len(js) % 4); binb += b'\0' * (-len(binb) % 4)
open(dst, 'wb').write(b'glTF' + struct.pack('<II', 2, 28 + len(js) + len(binb)) + struct.pack('<I', len(js)) + b'JSON' + js + struct.pack('<I', len(binb)) + b'BIN\0' + binb)
