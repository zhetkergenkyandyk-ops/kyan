# Сборка моделей локаций в game/models/lm_*.glb (в 3 процесса): python3 lm_build.py [имена…]; сводка — lm_info.json
import sys, json, os, traceback, time
os.environ['OMP_NUM_THREADS'] = '1'
from multiprocessing import Pool
import lm_models as L
E = 13.0   # полуширина проёма сооружений над дорогой (под самую широкую трассу с обочиной)
D = {}
def d(n, f, *a, **k): D[n] = (f, a, k)
for v in range(5): d('med%d' % v, 'med_house', v)
for v in range(3): d('chalet%d' % v, 'chalet', v); d('tent%d' % v, 'tent', v); d('hoodoo%d' % v, 'hoodoo', v); d('ice%d' % v, 'ice_spikes', v); d('boat%d' % v, 'boat', v); d('guard%d' % v, 'lifeguard', v); d('gondola%d' % v, 'gondola', v); d('marquee%d' % v, 'marquee', v)
for v in range(2): d('cabin%d' % v, 'cabin', v); d('barn%d' % v, 'barn', v); d('mesa%d' % v, 'mesa', v); d('wagon%d' % v, 'wagon', v); d('ruin%d' % v, 'ruin_wall', v); d('totem%d' % v, 'totem', v)
for v in range(6): d('west%d' % v, 'west', v); d('nsign%d' % v, 'neon_sign', v)
for v in range(4): d('umb%d' % v, 'umbrella', v); d('balloon%d' % v, 'balloon', v); d('neon%d' % v, 'neon_gate', E, v)
for v in range(5): d('flag%d' % v, 'flagpole', v)
for s in ('alp', 'med', 'autumn'): d('church_' + s, 'church', s)
for n in ('farmhouse silo hay fence windmill mill_rotor castle pyramid obelisk maya torch water_tower windpump pump_rotor loco watchtower logpile pylon lighthouse pier radar turbine turbine_rotor ferris ferris_wheel tank cargo_ship pagoda cable_tram flamingo').split(): d(n, n)
d('column', 'column'); d('sruin0', 'ruin_wall', 0, True); d('sruin1', 'ruin_wall', 1, True); d('column_b', 'column', .55); d('tower', 'tower')
for n in 'castle_gate pylon_gate jungle_gate covered_mod covered_end snowshed_mod gantry paifang deco_gate'.split(): d(n, n, E)
d('trestle', 'trestle'); d('truss', 'truss'); d('deck_rail', 'trestle', False); d('cable', 'cable'); d('mono_beam', 'mono_beam'); d('mono_portal', 'mono_portal', E); d('mono_car', 'mono_car'); d('mono_head', 'mono_car', 1); d('mono_tail', 'mono_car', -1)
d('bridge_stone', 'stone_bridge', E, 3, 11); d('bridge_sand', 'stone_bridge', E, 2, 11, (.5, .3, .17), 'sand'); d('bridge_brick', 'stone_bridge', E, 3, 11, (.24, .08, .05), 'brick')
d('timber_park', 'timber_gate', E, 'ЗАПОВЕДНИК'); d('timber_mill', 'timber_gate', E, 'ЛЕСОПИЛКА')
for i in range(3): d('arch%d' % i, 'rock_arch', E, 'redrock', ((.42, .15, .065), (.47, .2, .09), (.38, .125, .06))[i], i + 1, (3.8, 5.2, 3.4)[i], (13, 17, 13)[i]); d('icearch%d' % i, 'rock_arch', E, 'rock', None, i + 5, (3, 4.2, 3.4)[i], (13, 15, 12)[i], True)
d('coastarch', 'rock_arch', E, 'rock', (.36, .32, .26), 9, 5, 14)
for i, t in enumerate(('VELOXA', 'APEX TYRES', 'НОРД ОЙЛ', 'TURBO COLA')): d('gpbridge%d' % i, 'gp_bridge', E + 1, t, ((.02, .05, .16), (.35, .02, .02), (.02, .16, .1), (.3, .12, .01))[i])
def one(n):
    f, a, k = D[n]; t = time.time()
    try: r = getattr(L, f)(*a, **k).save(n); r['t'] = round(time.time() - t, 1); return r
    except Exception: return dict(id=n, err=traceback.format_exc()[-500:])
if __name__ == '__main__':
    ns = sys.argv[1:] or list(D); p = os.path.join(L.HERE, 'lm_info.json'); info = json.load(open(p)) if os.path.exists(p) else {}
    with Pool(3) as po:
        for r in po.imap_unordered(one, ns, 1):
            if 'err' in r: print('ОШИБКА', r['id'], r['err'])
            else: info[r['id']] = r
    json.dump(info, open(p, 'w')); print(len(ns), 'моделей; треугольников', sum(info['lm_' + n]['tris'] for n in ns if 'lm_' + n in info), 'МБ', sum(os.path.getsize(os.path.join(L.GAME, 'models', 'lm_%s.glb' % n)) for n in ns if 'lm_' + n in info) >> 20)
    big = sorted(((info['lm_' + n]['tris'], n) for n in ns if 'lm_' + n in info), reverse=True)[:14]; print(big)
