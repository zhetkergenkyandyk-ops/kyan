"""Генерирует game/assets/monsters/*.glb.  python3 tools/make_monsters.py [id ...]"""
import sys, time
from multiprocessing import Pool
from pathlib import Path

ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT))
from monsters_def import M
from monsterkit.build import build

OUT = ROOT.parent / 'game' / 'assets' / 'monsters'


def one(i):
    spec, style = M[i]
    t = time.time()
    try:
        info = build(spec, str(OUT / (i + '.glb')), style)
    except Exception as e:
        import traceback
        traceback.print_exc()
        return i, 'ОШИБКА %r' % e
    size = (OUT / (i + '.glb')).stat().st_size / 1e6
    return i, '%d треуг., %.2f м, %.1f МБ, %.0f с' % (info['tris'], info['height'], size, time.time() - t)


if __name__ == '__main__':
    OUT.mkdir(parents=True, exist_ok=True)
    ids = sys.argv[1:] or list(M)
    bad = []
    with Pool(min(4, len(ids))) as pool:
        for i, msg in pool.imap_unordered(one, ids):
            print(i, msg, flush=True)
            if msg.startswith('ОШИБКА'):
                bad.append(i)
    print('не удалось:', bad)
