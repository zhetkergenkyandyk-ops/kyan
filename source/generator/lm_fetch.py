# Материалы и модели Poly Haven (CC0) для построек: python3 lm_fetch.py info|tex|models
import sys, os, json, urllib.request
H = os.path.dirname(os.path.abspath(__file__)); UA = {'User-Agent': 'asset-fetch/1.0'}
TEX = ['wood_planks_grey', 'wood_trunk_wall', 'clay_roof_tiles_02', 'grey_roof_tiles_02', 'medieval_blocks_02', 'sandstone_blocks_05',
       'painted_plaster_wall', 'corrugated_iron_02', 'red_brick_03', 'rusty_metal_02']
MODELS = ['modular_fort_01', 'large_castle_door', 'large_iron_gate', 'modular_wooden_pier', 'ship_pinnace', 'dutch_ship_medium', 'cannon_01', 'covered_car',
          'wine_barrel_01', 'wooden_barrels_01', 'wooden_picnic_table', 'stone_fire_pit', 'modular_electricity_poles', 'street_lamp_02', 'horse_statue_01',
          'lion_head', 'gothic_statue', 'bull_head', 'coastal_cliff_01', 'coastal_cliff_02', 'modular_industrial_pipes_01', 'overhead_crane', 'ocean_buoy',
          'lateral_sea_marker', 'flood_lights', 'jacaranda_tree', 'island_tree_01', 'island_tree_02', 'fir_tree_01', 'pine_tree_01', 'tree_small_02', 'marble_bust_01',
          'coffeecart', 'CoffeeCart_01', 'outdoor_table_chair_set_01', 'portable_generator', 'metal_trash_can', 'modular_chainlink_fence', 'carved_wooden_elephant',
          'concrete_cat_statue', 'Lantern_01', 'wooden_lantern_01', 'treasure_chest', 'namaqualand_boulders_01', 'rock_face_02', 'moon_rock_01', 'bronze_whale_statue', 'lifebuoy']
def get(u): return urllib.request.urlopen(urllib.request.Request(u, headers=UA), timeout=120).read()
def files(a):
    p = os.path.join(H, 'lmraw', a + '.files.json')
    if not os.path.exists(p): open(p, 'wb').write(get('https://api.polyhaven.com/files/' + a))
    return json.load(open(p))
if __name__ == '__main__':
    m = sys.argv[1]
    if m == 'info':
        for a in MODELS:
            try: f = files(a)
            except Exception as e: print(a, e); continue
            for r in ('2k', '1k'):
                g = f.get('gltf', {}).get(r, {}).get('gltf')
                if g: inc = g.get('include', {}); print(a, r, 'bin', sum(v['size'] for k, v in inc.items() if k.endswith('.bin')) >> 10, 'tex', sum(v['size'] for k, v in inc.items() if not k.endswith('.bin')) >> 10, 'КБ', len(inc))
    if m == 'tex':
        for a in TEX:
            f = files(a); tot = 0
            for src, dst in (('Diffuse', 'albedo'), ('nor_gl', 'normal'), ('arm', 'orm')):
                e = f[src]['2k']['jpg']; p = os.path.join(H, 'lmtex', 'lm_%s_%s.jpg' % (a, dst))
                if not os.path.exists(p): open(p, 'wb').write(get(e['url']))
                tot += os.path.getsize(p)
            print(a, tot >> 10, 'КБ')
    if m == 'models':
        for a in sys.argv[2:]:
            res, a = (a.split(':') + ['2k'])[1], a.split(':')[0]
            g = files(a)['gltf'][res]['gltf']; d = os.path.join(H, 'lmraw', a); os.makedirs(d, exist_ok=True); open(os.path.join(d, a + '.gltf'), 'wb').write(get(g['url']))
            for k, v in g['include'].items():
                assert '..' not in k; p = os.path.join(d, k); os.makedirs(os.path.dirname(p), exist_ok=True)
                if not os.path.exists(p): open(p, 'wb').write(get(v['url']))
            print(a, 'ok')
