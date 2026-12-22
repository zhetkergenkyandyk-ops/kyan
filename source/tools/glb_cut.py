# Удалить из glb треугольники, чьи UV попадают в прямоугольники текстуры (буквы и эмблемы, сделанные геометрией).
# glb_cut.py file.glb image_name x0,y0,x1,y1[:...] (в долях текстуры, v сверху вниз как в glTF)
import sys, json, struct, numpy as np
def main(fn, img, rects):
    b = open(fn, 'rb').read(); jl = struct.unpack('<I', b[12:16])[0]; J = json.loads(b[20:20 + jl])
    off = 20 + jl; bl = struct.unpack('<I', b[off:off + 4])[0]; BIN = bytearray(b[off + 8:off + 8 + bl])
    src = lambda t: t['source'] if 'source' in t else list(t.get('extensions', {}).values())[0]['source']
    tex_ok = {ti for ti, t in enumerate(J['textures']) if img in J['images'][src(t)].get('uri', J['images'][src(t)].get('name', ''))}
    def acc(i):
        A = J['accessors'][i]; V = J['bufferViews'][A['bufferView']]; dt = {5126: np.float32, 5125: np.uint32, 5123: np.uint16, 5121: np.uint8}[A['componentType']]
        nc = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4}[A['type']]; o = V.get('byteOffset', 0) + A.get('byteOffset', 0)
        st = V.get('byteStride', 0) or np.dtype(dt).itemsize * nc
        es = np.dtype(dt).itemsize * nc; buf = np.frombuffer(bytes(BIN), np.uint8)
        raw = buf[(o + np.arange(A['count'])[:, None] * st + np.arange(es)[None, :])]
        return raw.copy().view(dt).reshape(A['count'], nc)
    cut = 0
    for me in J['meshes']:
        for p in me['primitives']:
            m = J['materials'][p.get('material', 0)]; t = m.get('pbrMetallicRoughness', {}).get('baseColorTexture', {}).get('index')
            if t not in tex_ok: continue
            I = acc(p['indices']).reshape(-1, 3); UV = acc(p['attributes']['TEXCOORD_0'])
            c = UV[I].mean(axis=1); keep = np.ones(len(I), bool)
            for x0, y0, x1, y1 in rects: keep &= ~((c[:, 0] >= x0) & (c[:, 0] <= x1) & (c[:, 1] >= y0) & (c[:, 1] <= y1))
            cut += int((~keep).sum())
            NI = I[keep].astype(np.uint32).reshape(-1)
            while len(BIN) % 4: BIN.append(0)
            vo = len(BIN); BIN += NI.tobytes()
            J['bufferViews'].append({'buffer': 0, 'byteOffset': vo, 'byteLength': NI.nbytes, 'target': 34963})
            J['accessors'].append({'bufferView': len(J['bufferViews']) - 1, 'componentType': 5125, 'count': int(NI.size), 'type': 'SCALAR'})
            p['indices'] = len(J['accessors']) - 1
    while len(BIN) % 4: BIN.append(0)
    J['buffers'][0]['byteLength'] = len(BIN)
    js = json.dumps(J, separators=(',', ':')).encode();  js += b' ' * ((4 - len(js) % 4) % 4)
    out = struct.pack('<III', 0x46546C67, 2, 12 + 8 + len(js) + 8 + len(BIN)) + struct.pack('<II', len(js), 0x4E4F534A) + js + struct.pack('<II', len(BIN), 0x004E4942) + bytes(BIN)
    open(fn, 'wb').write(out); print(fn, 'удалено треугольников', cut)
if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2], [tuple(float(v) for v in r.split(',')) for r in sys.argv[3].split(':')])
