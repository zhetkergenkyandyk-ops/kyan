"""Кровавые пятна и следы (game/assets/fx) и габариты реквизита (game/data/props.lua)."""
import json, struct
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw
from scipy.ndimage import gaussian_filter

GAME = Path(__file__).resolve().parent.parent / 'game'
FX = GAME / 'assets' / 'fx'


def fbm(rng, n, base):
    out = np.zeros((n, n))
    a = 1.0
    for o in range(4):
        s = base * 2 ** o
        g = rng.rand(s, s).astype(np.float32)
        out += a * np.asarray(Image.fromarray(g).resize((n, n), Image.BICUBIC)); a *= 0.5
    return out / 1.875


def splat(seed, n=512, pool=False, drips=False):
    rng = np.random.RandomState(seed)
    y, x = np.mgrid[0:n, 0:n] / n - 0.5
    warp = fbm(rng, n, 6) - 0.5
    m = np.zeros((n, n))
    if drips:
        for i in range(14):
            cx = rng.uniform(-0.3, 0.3); top = rng.uniform(-0.3, -0.1); ln = rng.uniform(0.1, 0.55); w = rng.uniform(0.006, 0.02)
            inside = (np.abs(x - cx - warp * 0.02) < w * (1 - 0.4 * (y - top) / ln)) & (y > top) & (y < top + ln)
            m = np.maximum(m, inside.astype(float))
            m = np.maximum(m, ((x - cx) ** 2 + (y - top - ln) ** 2 < (w * 1.2) ** 2).astype(float))
        m = np.maximum(m, (np.hypot(x * 0.8, (y + 0.24) * 2.2) + warp * 0.35 < 0.18).astype(float))
    else:
        R = 0.3 if pool else 0.17
        m = (np.hypot(x, y) + warp * (0.25 if pool else 0.42) < R).astype(float)
        for i in range(30 if pool else 150):
            a = rng.uniform(0, 6.283); d = rng.uniform(R * 0.7, 0.47); r = rng.uniform(0.003, 0.028) * (1.2 - d * 1.6)
            cx, cy = np.cos(a) * d, np.sin(a) * d
            u = (x - cx) * np.cos(a) + (y - cy) * np.sin(a); v = -(x - cx) * np.sin(a) + (y - cy) * np.cos(a)
            m = np.maximum(m, ((u / 2.2) ** 2 + v ** 2 < max(r, 0.002) ** 2).astype(float))
    m = gaussian_filter(m, 1.2)
    tone = fbm(rng, n, 10)
    col = np.zeros((n, n, 4))
    col[..., 0] = 0.20 + 0.20 * tone; col[..., 1] = 0.008; col[..., 2] = 0.006
    col[..., 3] = np.clip(m * (0.78 + 0.3 * tone), 0, 1)
    return Image.fromarray((np.clip(col, 0, 1) * 255).astype(np.uint8), 'RGBA')


def star(name, fill, outline):
    im = Image.new('RGBA', (128, 128), (0, 0, 0, 0))
    pts = []
    for i in range(10):
        a = -np.pi / 2 + i * np.pi / 5; r = 60 if i % 2 == 0 else 26
        pts.append((64 + r * np.cos(a), 68 + r * np.sin(a)))
    ImageDraw.Draw(im).polygon(pts, fill=fill, outline=outline, width=6)
    im.resize((64, 64), Image.LANCZOS).save(FX / name)


def prune(src, dst, keep):
    """Копия GLB, в сцене которой остаются только узлы с нужными именами (в наборе Poly Haven лежат варианты рядом)."""
    data = src.read_bytes()
    n = struct.unpack_from('<I', data, 12)[0]
    js = json.loads(data[20:20 + n])
    scene = js['scenes'][js.get('scene', 0)]
    scene['nodes'] = [i for i in scene['nodes'] if js['nodes'][i].get('name') in keep]
    for nd in js['nodes']:   # движок рисует все узлы с сеткой, даже вне сцены
        if nd.get('name') not in keep:
            nd.pop('mesh', None)
    body = json.dumps(js, separators=(',', ':')).encode()
    body += b' ' * (-len(body) % 4)
    rest = data[20 + n:]
    dst.write_bytes(struct.pack('<III', 0x46546C67, 2, 20 + len(body) + len(rest)) + struct.pack('<II', len(body), 0x4E4F534A) + body + rest)


def bbox(path):
    with open(path, 'rb') as f:
        f.read(12); n, _ = struct.unpack('<II', f.read(8)); js = json.loads(f.read(n))
    nodes = js['nodes']
    lo = np.full(3, 1e9); hi = np.full(3, -1e9)

    def local(nd):
        if 'matrix' in nd:
            return np.array(nd['matrix'], float).reshape(4, 4).T
        M = np.eye(4)
        x, y, z, w = nd.get('rotation', (0, 0, 0, 1))
        R = np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                      [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                      [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])
        M[:3, :3] = R * np.array(nd.get('scale', (1, 1, 1))); M[:3, 3] = nd.get('translation', (0, 0, 0))
        return M

    def walk(i, P):
        nonlocal lo, hi
        nd = nodes[i]; M = P @ local(nd)
        if 'mesh' in nd:
            for p in js['meshes'][nd['mesh']]['primitives']:
                a = js['accessors'][p['attributes']['POSITION']]
                for cx in (a['min'][0], a['max'][0]):
                    for cy in (a['min'][1], a['max'][1]):
                        for cz in (a['min'][2], a['max'][2]):
                            q = (M @ np.array([cx, cy, cz, 1]))[:3]
                            lo = np.minimum(lo, q); hi = np.maximum(hi, q)
        for c in nd.get('children', []):
            walk(c, M)

    for r in js['scenes'][js.get('scene', 0)]['nodes']:
        walk(r, np.eye(4))
    return lo, hi


def main():
    FX.mkdir(parents=True, exist_ok=True)
    for i in range(4):
        splat(i + 1).save(FX / ('blood%d.png' % (i + 1)))
    splat(9, pool=True).save(FX / 'pool.png')
    splat(12, drips=True).save(FX / 'drips.png')
    star('star_on.png', (230, 160, 20, 255), (120, 70, 0, 255))
    star('star_off.png', (120, 110, 100, 70), (120, 100, 80, 200))
    props = GAME / 'assets' / 'props'
    prune(props / 'service_pistol.glb', props / 'pistol.glb',
          {'service_pistol_' + n for n in ('pistol_a', 'slide_a', 'hammer_a', 'trigger_a')})
    lines = ['-- габариты реквизита (создано tools/make_fx.py): {minx,miny,minz, maxx,maxy,maxz}', 'return {']
    for d in ('props', 'models'):
        for p in sorted((GAME / 'assets' / d).glob('*.glb')):
            lo, hi = bbox(p)
            lines.append('  ["%s"] = {%s},' % (p.stem, ','.join('%.3f' % v for v in (*lo, *hi))))
    lines.append('}')
    (GAME / 'data' / 'props.lua').write_text('\n'.join(lines) + '\n')
    print(len(lines) - 3, 'моделей')


if __name__ == '__main__':
    main()
