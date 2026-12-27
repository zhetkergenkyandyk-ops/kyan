#!/usr/bin/env python3
"""Скачивает CC0-ассеты Poly Haven (polyhaven.com, лицензия CC0) и готовит их для игры:
текстуры PBR 1k → game/assets/tex, модели → game/assets/props/*.glb (упрощённые, с уменьшенными текстурами).
Запуск: python3 tools/fetch_assets.py [папка_кэша]"""
import io, json, os, struct, sys, urllib.request
import numpy as np
from PIL import Image
import meshoptimizer

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CACHE = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, '.cache')
TEXDIR = os.path.join(ROOT, 'game', 'assets', 'tex'); PROPDIR = os.path.join(ROOT, 'game', 'assets', 'props')

TEXTURES = """wood_floor worn_planks brown_planks_03 concrete_floor_worn_001 cracked_concrete_wall decrepit_wallpaper dirty_carpet
floor_tiles_06 worn_tile_floor painted_plaster_wall rough_plaster_broken red_brick_03 church_bricks_02 medieval_blocks_06 rusty_metal_02
corrugated_iron brown_mud_leaves_01 forrest_ground_01 brown_mud_03 snow_02 asphalt_02 cobblestone_floor_04 rock_wall_10 rock_face_03
sand_01 green_metal_rust marble_01 white_bricks""".split()

# имя: (треугольников не больше, сторона текстуры)
MODELS = {
 'old_bed_frame': (9000, 512), 'wheelchair_01': (9000, 512), 'SchoolDesk_01': (4200, 512), 'SchoolChair_01': (4000, 512),
 'standing_chalkboard_01': (2400, 512), 'WoodenTable_01': (1000, 512), 'WoodenChair_01': (3500, 512), 'GothicBed_01': (7000, 512),
 'GothicCabinet_01': (6000, 512), 'painted_wooden_cabinet': (2300, 512), 'wooden_bookshelf_worn': (6000, 512), 'sofa_02': (2800, 512),
 'ArmChair_01': (4000, 512), 'Rockingchair_01': (5000, 512), 'vintage_grandfather_clock_01': (6000, 512), 'Chandelier_01': (6000, 512),
 'ornate_mirror_01': (4000, 512), 'Television_01': (2000, 512), 'metal_office_desk': (4000, 512), 'steel_frame_shelves_01': (3000, 512),
 'metal_trash_can': (3000, 512), 'Barrel_01': (2000, 512), 'barrel_stove': (4000, 512), 'wooden_crate_01': (2500, 512),
 'old_military_crate': (3000, 512), 'cardboard_box_01': (1500, 512), 'trashbag': (2500, 512), 'old_tyre': (2000, 512),
 'hanging_industrial_lamp': (2500, 256), 'industrial_wall_lamp': (2000, 256), 'street_lamp_01': (4000, 512), 'vintage_oil_lamp': (3000, 512),
 'medical_box': (1500, 256), 'vintage_suitcase': (3000, 512), 'street_rat': (3000, 512), 'tree_stump_01': (4000, 512),
 'dead_tree_trunk': (7000, 512), 'rock_moss_set_01': (8000, 512), 'boulder_01': (5000, 512), 'marble_bust_01': (5000, 512),
 'gothic_statue': (8000, 768), 'large_iron_gate': (8000, 512), 'large_castle_door': (5000, 512), 'lifebuoy': (2000, 256),
 'covered_car': (8000, 768), 'korean_public_payphone_01': (5000, 512), 'rubber_duck_toy': (2000, 256), 'dirty_football': (1500, 256),
 'wooden_bucket_01': (2000, 256), 'brass_candleholders': (4000, 256), 'wooden_candlestick': (1500, 256), 'stone_fire_pit': (3000, 512),
 'painted_wooden_bench': (700, 512), 'horse_statue_01': (5000, 512), 'wine_barrel_01': (3000, 512), 'chemistry_set': (7000, 512),
 'vintage_telephone_wall_clock': (4000, 512),
 # предметы в руках (вид от первого лица) — подробнее
 'Camera_01': (14000, 1024), 'service_pistol': (10000, 768), 'hatchet': (4000, 512), 'machete': (3000, 512),
 'ornate_medieval_mace': (6000, 512), 'antique_katana_01': (5000, 512), 'crowbar_01': (2300, 512), 'vintage_lighter': (3300, 512),
 'metal_jerrycan': (4000, 512), 'bolt_action_rifle_7_62': (8000, 512),
}

def get(url, path):
    if os.path.exists(path) and os.path.getsize(path) > 0: return path
    os.makedirs(os.path.dirname(path), exist_ok=True)
    req = urllib.request.Request(url, headers={'User-Agent': 'asset-fetch/1.0'})
    for attempt in range(4):
        try:
            with urllib.request.urlopen(req, timeout=120) as r: data = r.read()
            break
        except Exception:
            if attempt == 3: raise
    open(path, 'wb').write(data); return path

def files(aid):
    p = get('https://api.polyhaven.com/files/' + aid, os.path.join(CACHE, 'meta', aid + '.json'))
    return json.load(open(p))

def textures():
    os.makedirs(TEXDIR, exist_ok=True)
    for name in TEXTURES:
        out = {k: os.path.join(TEXDIR, f'{name}_{k}.jpg') for k in ('c', 'n', 'orm')}
        if all(os.path.exists(p) for p in out.values()): continue
        d = files(name)
        dk = next(k for k in ('Diffuse', 'diff', 'col', 'col_01', 'col_1', 'color') if k in d) if any(k in d for k in ('Diffuse', 'diff', 'col', 'col_01', 'col_1', 'color')) else next(k for k in d if k.lower().startswith(('col', 'dif')))
        for key, src, q in (('c', dk, 86), ('n', 'nor_gl', 88), ('orm', 'arm', 82)):
            u = d[src]['1k']['jpg']['url']
            p = get(u, os.path.join(CACHE, 'tex', os.path.basename(u)))
            im = Image.open(p).convert('RGB')
            if key != 'c': im = im.resize((768, 768), Image.LANCZOS)
            im.save(out[key], quality=q)
        print('текстура', name)

CT = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
NC = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4, 'MAT4': 16}

def accessor(g, bins, i):
    a = g['accessors'][i]; bv = g['bufferViews'][a['bufferView']]
    dt = CT[a['componentType']]; n = NC[a['type']]; esize = dt().itemsize * n
    stride = bv.get('byteStride', 0) or esize
    off = bv.get('byteOffset', 0) + a.get('byteOffset', 0); buf = bins[bv['buffer']]
    raw = np.frombuffer(buf, np.uint8, offset=off, count=stride * (a['count'] - 1) + esize)
    if stride != esize:
        idx = (np.arange(a['count'])[:, None] * stride + np.arange(esize)[None, :]).ravel(); raw = raw[idx]
    arr = np.frombuffer(raw.tobytes(), dt).reshape(a['count'], n)
    return arr

class Glb:
    def __init__(self):
        self.bin = bytearray(); self.views = []; self.acc = []
    def view(self, data, target=None):
        while len(self.bin) % 4: self.bin.append(0)
        v = {'buffer': 0, 'byteOffset': len(self.bin), 'byteLength': len(data)}
        if target: v['target'] = target
        self.bin += data; self.views.append(v); return len(self.views) - 1
    def accessor(self, arr, type_, ctype, target=None, minmax=False):
        a = {'bufferView': self.view(arr.tobytes(), target), 'componentType': ctype, 'count': len(arr), 'type': type_}
        if minmax: a['min'] = arr.min(0).tolist(); a['max'] = arr.max(0).tolist()
        self.acc.append(a); return len(self.acc) - 1
    def write(self, path, js):
        while len(self.bin) % 4: self.bin.append(0)
        js = dict(js, asset={'version': '2.0'}, accessors=self.acc, bufferViews=self.views, buffers=[{'byteLength': len(self.bin)}])
        j = json.dumps(js, separators=(',', ':')).encode()
        while len(j) % 4: j += b' '
        with open(path, 'wb') as f:
            f.write(struct.pack('<III', 0x46546C67, 2, 12 + 8 + len(j) + 8 + len(self.bin)))
            f.write(struct.pack('<II', len(j), 0x4E4F534A)); f.write(j)
            f.write(struct.pack('<II', len(self.bin), 0x004E4942)); f.write(self.bin)

def model(name, maxtris, texside):
    out = os.path.join(PROPDIR, name + '.glb')
    if os.path.exists(out): return
    d = files(name)['gltf']['1k']['gltf']
    base = os.path.join(CACHE, 'models', name)
    gp = get(d['url'], os.path.join(base, name + '.gltf'))
    for rel, info in d['include'].items():
        if '..' in rel or rel.startswith('/'): raise ValueError(rel)
        get(info['url'], os.path.join(base, rel))
    g = json.load(open(gp))
    bins = [open(os.path.join(base, b['uri']), 'rb').read() for b in g['buffers']]
    total = 0
    for m in g['meshes']:
        for p in m['primitives']:
            total += g['accessors'][p['indices']]['count'] // 3
    ratio = min(1.0, maxtris / max(total, 1))
    w = Glb(); meshes = []
    for m in g['meshes']:
        prims = []
        for p in m['primitives']:
            pos = accessor(g, bins, p['attributes']['POSITION']).astype(np.float32)
            nrm = accessor(g, bins, p['attributes']['NORMAL']).astype(np.float32)
            uv = accessor(g, bins, p['attributes']['TEXCOORD_0']).astype(np.float32) if 'TEXCOORD_0' in p['attributes'] else np.zeros((len(pos), 2), np.float32)
            idx = accessor(g, bins, p['indices']).astype(np.uint32).ravel()
            if ratio < 0.98 and len(idx) > 600:
                target = max(300, int(len(idx) * ratio) // 3 * 3)
                dst = np.zeros_like(idx)
                cnt = meshoptimizer.simplify(dst, idx, pos, target_index_count=target, target_error=0.06)
                dst = dst[:cnt]
                if len(dst) > target * 1.8:   # модель из множества кусков — добираем «грубым» упрощением
                    d2 = np.zeros_like(idx); c2 = meshoptimizer.simplify_sloppy(d2, idx, pos, target_index_count=target, target_error=0.02)
                    if c2 > target * 0.4: dst = d2[:c2]
                idx = dst
            used, inv = np.unique(idx, return_inverse=True)
            pos, nrm, uv, idx = pos[used], nrm[used], uv[used], inv.astype(np.uint32)
            attr = {'POSITION': w.accessor(pos, 'VEC3', 5126, 34962, True), 'NORMAL': w.accessor(nrm, 'VEC3', 5126, 34962),
                    'TEXCOORD_0': w.accessor(uv, 'VEC2', 5126, 34962)}
            q = {'attributes': attr, 'indices': w.accessor(idx.reshape(-1, 1), 'SCALAR', 5125, 34963)}
            if 'material' in p: q['material'] = p['material']
            prims.append(q)
        meshes.append({'primitives': prims})
    images = []
    normal_images = set()
    for mt in g.get('materials', []):
        if 'normalTexture' in mt: normal_images.add(g['textures'][mt['normalTexture']['index']]['source'])
    for i, im in enumerate(g.get('images', [])):
        pim = Image.open(os.path.join(base, im['uri']))
        alpha = pim.mode in ('RGBA', 'LA') and np.asarray(pim.getchannel('A')).min() < 250
        side = min(texside, max(pim.size))
        pim = pim.convert('RGBA' if alpha else 'RGB').resize((side, side), Image.LANCZOS)
        b = io.BytesIO()
        if alpha: pim.save(b, 'PNG', optimize=True); mime = 'image/png'
        else: pim.save(b, 'JPEG', quality=90 if i in normal_images else 84); mime = 'image/jpeg'
        images.append({'bufferView': w.view(b.getvalue()), 'mimeType': mime})
    js = {'scene': g.get('scene', 0), 'scenes': g['scenes'], 'nodes': g['nodes'], 'meshes': meshes}
    for k in ('materials', 'textures', 'samplers'):
        if k in g: js[k] = g[k]
    if images: js['images'] = images
    w.write(out, js)
    print('модель', name, total, '→', int(total * ratio), f'{os.path.getsize(out) // 1024} КБ')

if __name__ == '__main__':
    os.makedirs(PROPDIR, exist_ok=True)
    textures()
    bad = []
    from concurrent.futures import ThreadPoolExecutor
    def one(kv):
        try: model(kv[0], *kv[1])
        except Exception as e: bad.append((kv[0], repr(e)))
    with ThreadPoolExecutor(4) as ex: list(ex.map(one, MODELS.items()))
    print('не удалось:', bad)
