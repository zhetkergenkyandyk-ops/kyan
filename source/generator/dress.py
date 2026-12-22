# Наполнение трасс сканированными моделями Poly Haven (CC0): камни, скалы, пни, кусты, отбойники, бочки, покрышки, корабль.
# Замысел каждой локации — в ЛОКАЦИИ.md. Модели лежат в game/models (общие для всех трасс), в сцене — ссылки на них.
import os, json, math, shutil
import numpy as np
from track import sample_h
from props import clear_of_road
from qscene import N, model

HERE = os.path.dirname(os.path.abspath(__file__))
INFO = {}
for l in open(os.path.join(HERE, 'phm_info.jsonl'), encoding='utf-8'):
    l = l.strip()
    if l.startswith('{'): d = json.loads(l); INFO[d['id']] = d

# мелкие предметы не рисуются в карты теней: контактного затенения им хватает, а кадр заметно дешевле
NO_SHADOW = {'fern_02', 'calathea_orbifolia_01', 'anthurium_botany_01', 'dry_branches_medium_01', 'namaqualand_rocks_01', 'shrub_02', 'shrub_04', 'industrial_pastic_container', 'propane_tank', 'old_tyre', 'root_cluster_01', 'potted_plant_02'}

def use_model(gamedir, mid):
    dst = os.path.join(gamedir, 'models', mid + '.glb'); src = os.path.join(HERE, 'phm', mid + '.glb')
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    if not os.path.exists(dst) or os.path.getsize(dst) != os.path.getsize(src): shutil.copyfile(src, dst)
    return 'res://models/%s.glb' % mid

def yaw_of(ax):   # поворот вокруг Y, при котором локальная X смотрит вдоль ax=(x, z)
    return float(math.atan2(-ax[1], ax[0]))

class Dresser:
    def __init__(self, T, R, root, rng, gamedir):
        self.T, self.R, self.root, self.rng, self.game = T, R, root, rng, gamedir
        self.line = R['line']; self.h = R['h']; self.size = R['size']
        self.edge = T['width'] / 2 + T.get('runoff', 6)   # край зоны вылета (там стоят отбойники)
        self.grp = root('Dress', 'Node3D'); self.k = 0; self.placed = []
        self.occ = T.get('_occ')

    def ground(self, p, rad):   # самая низкая точка под пятном — чтобы не висело на склоне
        a = np.linspace(0, 2 * math.pi, 7)[:-1]
        xs = np.r_[p[0], p[0] + np.cos(a) * rad]; zs = np.r_[p[1], p[1] + np.sin(a) * rad]
        return float(np.min(sample_h(self.h, self.size, xs, zs)))

    def put(self, mid, p, scale, yaw, y=None, sink=0.12, collide=False, tilt=(0.0, 0.0), name=None):
        inf = INFO[mid]; sx, sy, sz = inf['size']; mn = inf['min']; rad = max(sx, sz) * 0.5 * scale
        if y is None: y = self.ground(p, rad * 0.6) - mn[1] * scale - sink * sy * scale
        res = use_model(self.game, mid); self.k += 1; nm = name or ('%s_%d' % (mid, self.k))
        kw = dict(position=(float(p[0]), float(y), float(p[1])), rotation=(float(tilt[0]), float(yaw), float(tilt[1])), scale=(float(scale),) * 3)
        if mid in NO_SHADOW: kw['cast_shadow'] = False
        if collide:
            sc = kw.pop('scale'); sh = {'cast_shadow': kw.pop('cast_shadow')} if 'cast_shadow' in kw else {}; b = self.grp(nm, 'StaticBody3D', **kw); b.add(model('M', res, scale=sc, **sh))   # тело без масштаба: коллайдер уже в метрах
            cx = (mn[0] + sx / 2) * scale; cz = (mn[2] + sz / 2) * scale; cy = (mn[1] + sy / 2) * scale
            b('S', 'CollisionShape3D', shape=0, size=(sx * 0.82 * scale, sy * 0.9 * scale, sz * 0.82 * scale), position=(cx, cy, cz))
        else:
            self.grp.add(model(nm, res, **kw))
        self.placed.append((p, rad)); return nm

    def free_spot(self, p, rad, min_edge, use_occ=True):
        if abs(p[0]) > self.size / 2 - 60 or abs(p[1]) > self.size / 2 - 60: return False
        if not clear_of_road(self.line, np.array([p]), self.edge + min_edge + rad * 0.75): return False
        if self.occ is not None and use_occ:   # у самой дороги построек нет — ряды вдоль неё занятость не проверяют
            ij = self.occ._rc([p + np.array([dx, dz]) * rad for dx in (-1, 0, 1) for dz in (-1, 0, 1)])
            if not self.occ.free(ij): return False
        for q, r in self.placed[-400:]:
            if (q[0] - p[0]) ** 2 + (q[1] - p[1]) ** 2 < (0.7 * (r + rad)) ** 2: return False
        return True

    def scatter(self, mids, count, dist, scale, sink=0.12, col_within=25.0, min_edge=0.8, below=None, tries=12):
        """count копий вдоль трассы: dist — от края зоны вылета (м), scale — множитель размера скана"""
        line, rng = self.line, self.rng; n = 0
        for _ in range(count * tries):
            if n >= count: break
            mid = mids[int(rng.integers(len(mids)))]; inf = INFO[mid]
            s = float(rng.uniform(*scale)); rad = max(inf['size'][0], inf['size'][2]) * 0.5 * s
            i = int(rng.integers(line.n)); side = rng.choice([-1, 1]); d = self.edge + float(rng.uniform(*dist)) + rad * 0.6
            p = line.xz[i] + line.r2[i] * side * d
            if not self.free_spot(p, rad, min_edge): continue
            if below is not None and float(sample_h(self.h, self.size, p[0], p[1])) > below: continue
            if inf['size'][1] * s > 4.0:   # крупная скала — не на острый гребень/край обрыва (иначе «висит» над упрощённым вдали рельефом)
                a = np.linspace(0, 2 * math.pi, 9)[:-1]; hs = sample_h(self.h, self.size, p[0] + np.cos(a) * rad * 0.8, p[1] + np.sin(a) * rad * 0.8)
                if float(hs.max() - hs.min()) > inf['size'][1] * s * 0.6: continue
            self.put(mid, p, s, float(rng.uniform(0, 2 * math.pi)), sink=sink, collide=d - self.edge < col_within and inf['size'][1] * s > 0.7)
            n += 1
        return n

    def along(self, mid, every, off, side=(-1, 1), scale=1.0, jitter=0.0, skip=0.0, face=False):
        """Ряд вдоль дороги (отбойники, шкафы): каждые every м, на расстоянии off от края зоны вылета"""
        line, rng = self.line, self.rng; step = max(1, int(every / line.ds)); n = 0
        for i in range(0, line.n, step):
            for sd in side:
                if rng.random() < skip: continue
                p = line.xz[i] + line.r2[i] * sd * (self.edge + off + rng.uniform(0, jitter))
                inf = INFO[mid]; rad = max(inf['size'][0], inf['size'][2]) * 0.5 * scale
                if not self.free_spot(p, 0.0, off * 0.6, use_occ=False): continue
                t = line.t2[i]; yaw = yaw_of(t)
                if face: yaw = yaw_of(line.r2[i] * -sd)   # лицом к дороге
                self.put(mid, p, scale, yaw + (math.pi if sd < 0 and not face else 0.0), sink=0.0); n += 1
        return n

    def along_m(self, mids, every, off, side=(-1, 1), scale=(1.0, 1.0)):
        """Аллея: разные модели (пальмы) каждые every м по обе стороны, случайный поворот и размер"""
        line, rng = self.line, self.rng; step = max(1, int(every / line.ds)); n = 0
        for i in range(0, line.n, step):
            for sd in side:
                mid = mids[int(rng.integers(len(mids)))]
                p = line.xz[i] + line.r2[i] * sd * (self.edge + off)
                if not self.free_spot(p, 0.0, off * 0.6, use_occ=False): continue
                self.put(mid, p, float(rng.uniform(*scale)), float(rng.uniform(0, 6.28)), sink=0.02); n += 1
        return n

    def tyre_walls(self, n_corners=8, length=26.0, stack=4):
        """Стенки из старых покрышек снаружи самых крутых поворотов (перед отбойником)"""
        line = self.line; c = np.abs(line.curv); order = np.argsort(-c); used = []; walls = 0
        inf = INFO['old_tyre']; tyre_d = inf['size'][0]; tyre_h = inf['size'][2]
        for i in order:
            if walls >= n_corners: break
            if any(min(abs(i - u), line.n - abs(i - u)) * line.ds < 120 for u in used): continue
            used.append(i); walls += 1
            side = -1 if line.curv[i] > 0 else 1   # снаружи поворота
            m = int(length / line.ds / 2)
            for j in range(i - m, i + m, max(1, int(0.62 / line.ds))):
                jj = j % line.n; base = line.xz[jj] + line.r2[jj] * side * (self.edge - 0.55)
                for row in (0, 1):
                    p = base + line.r2[jj] * side * row * 0.6
                    g = float(sample_h(self.h, self.size, p[0], p[1]))
                    for s in range(stack - row):
                        self.put('old_tyre', p, 1.0, float(self.rng.uniform(0, 6.28)), y=g + tyre_h * 0.5 + s * tyre_h * 0.98, tilt=(math.pi / 2, 0.0), name='Tyre%d' % self.k)
        return walls

    def shore(self, mid, count, level=0.0, band=(-2.0, 1.5), dist=(15, 700), scale=(0.7, 1.1), y=-0.6):
        """Прибрежные скалы вдоль кромки воды (точки, где рельеф пересекает уровень моря)"""
        line, rng = self.line, self.rng; n = 0
        for _ in range(count * 60):
            if n >= count: break
            i = int(rng.integers(line.n)); side = rng.choice([-1, 1]); d = self.edge + float(rng.uniform(*dist))
            p = line.xz[i] + line.r2[i] * side * d; g = float(sample_h(self.h, self.size, p[0], p[1]))
            if not (band[0] < g - level < band[1]): continue
            s = float(rng.uniform(*scale)); rad = max(INFO[mid]['size'][0], INFO[mid]['size'][2]) * 0.5 * s
            if not self.free_spot(p, rad * 0.6, 6.0): continue
            # длинной стороной вдоль берега: поперёк уклона
            e = 4.0; gx = float(sample_h(self.h, self.size, p[0] + e, p[1]) - sample_h(self.h, self.size, p[0] - e, p[1]))
            gz = float(sample_h(self.h, self.size, p[0], p[1] + e) - sample_h(self.h, self.size, p[0], p[1] - e))
            yaw = yaw_of((-gz, gx)) if abs(gx) + abs(gz) > 1e-3 else float(rng.uniform(0, 6.28))
            self.put(mid, p, s, yaw, y=level + y); n += 1
        return n

    def ship(self, mid, level=0.0, dist=(30, 450), depth=-2.0):
        """Корабль у причала: на воде, бортом вдоль берега"""
        line, rng = self.line, self.rng
        for _ in range(4000):
            i = int(rng.integers(line.n)); side = rng.choice([-1, 1]); d = self.edge + float(rng.uniform(*dist))
            p = line.xz[i] + line.r2[i] * side * d
            inf = INFO[mid]; L = max(inf['size'][0], inf['size'][2])
            pts = [p + line.t2[i] * u for u in (-L * 0.6, 0, L * 0.6)] + [p + line.r2[i] * side * u for u in (-8, 8)]
            if any(float(sample_h(self.h, self.size, q[0], q[1])) > depth for q in pts): continue
            if not self.free_spot(p, L * 0.5, 20.0): continue
            self.put(mid, p, 1.0, yaw_of(line.t2[i]), y=level + 0.35, name='Ship'); return True
        return False

    def clusters(self, mids, n_clusters, per=(3, 7), dist=(4, 30), spread=2.2, scale=(0.95, 1.05)):
        """Кучки мелочи (бочки, ящики, баллоны) — как их оставляют люди"""
        line, rng = self.line, self.rng; done = 0
        for _ in range(n_clusters * 20):
            if done >= n_clusters: break
            i = int(rng.integers(line.n)); side = rng.choice([-1, 1]); d = self.edge + float(rng.uniform(*dist))
            c = line.xz[i] + line.r2[i] * side * d
            if not self.free_spot(c, spread * 1.5, 2.0): continue
            k = int(rng.integers(per[0], per[1] + 1)); pts = []
            for _ in range(k * 6):
                if len(pts) >= k: break
                mid = mids[int(rng.integers(len(mids)))]; inf = INFO[mid]; r = max(inf['size'][0], inf['size'][2]) * 0.5
                q = c + rng.normal(0, spread * 0.5, 2)
                if any(np.hypot(*(q - o)) < r + ro + 0.05 for o, ro in pts): continue
                pts.append((q, r)); self.put(mid, q, float(rng.uniform(*scale)), float(rng.uniform(0, 6.28)), sink=0.0)
            self.placed.append((c, spread * 1.5)); done += 1
        return done

ROCKS = ['rock_moss_set_01', 'rock_moss_set_02']
PALMS = ['palm_0', 'palm_1', 'palm_2', 'palm_3']
NAMA = ['namaqualand_boulder_02', 'namaqualand_boulder_03', 'namaqualand_boulder_05']

def dress(T, R, root, rng, gamedir):
    D = Dresser(T, R, root, np.random.default_rng(T['seed'] + 777), gamedir); tid = T['id']; c = {}
    if tid == 'alpine':
        c['cliffs'] = D.scatter(['mountainside'], 40, (25, 260), (3, 8), sink=0.2)
        c['moss'] = D.scatter(ROCKS, 120, (1, 30), (1.2, 2.6))
        c['boulder'] = D.scatter(['boulder_01'], 260, (0.5, 50), (1.5, 4.5))
        c['scree'] = D.scatter(['rock_07'], 140, (4, 110), (14, 30)) + D.scatter(['rock_09'], 110, (4, 110), (30, 60))
        c['wood'] = D.scatter(['tree_stump_01'], 90, (2, 40), (1.2, 2.0)) + D.scatter(['dead_tree_trunk_02'], 70, (2, 45), (1.2, 2.0))
    elif tid == 'canyon':
        c['cliffs'] = D.scatter(['namaqualand_cliff_01'], 70, (15, 250), (2.5, 6), sink=0.15) + D.scatter(['namaqualand_cliff_02'], 50, (25, 300), (2.5, 5), sink=0.15)
        c['boulders'] = D.scatter(NAMA, 500, (0.5, 70), (1.5, 5.0))
        c['stones'] = D.scatter(['namaqualand_rocks_01'], 300, (0.3, 25), (1.5, 3.5), sink=0.02)
        c['quiver'] = D.scatter(['quiver_tree_01', 'quiver_tree_02'], 260, (3, 110), (2.0, 3.2), sink=0.03)
        c['dead'] = D.scatter(['dead_quiver_trunk'], 90, (3, 90), (2.0, 3.0), sink=0.03)
        c['branches'] = D.scatter(['dry_branches_medium_01'], 260, (0.3, 35), (1.2, 2.2), sink=0.0)
    elif tid == 'neon':
        c['jersey'] = D.along('concrete_road_barrier', 22, 1.2, skip=0.35)
        c['boxes'] = D.along('utility_box_01', 60, 3.0, skip=0.3, face=True)
    elif tid == 'gp':
        c['tyres'] = D.tyre_walls(10, 30, 4)
        c['jersey'] = D.along('concrete_road_barrier', 45, 2.5, skip=0.4)
        c['boxes'] = D.along('utility_box_01', 120, 4.0, skip=0.4, face=True)
        c['moss'] = D.scatter(ROCKS, 40, (15, 80), (1.2, 2.2))
    elif tid == 'coast':
        c['shore'] = D.shore('coast_rocks_01', 26)
        c['moss'] = D.scatter(ROCKS, 90, (1, 40), (1.2, 2.4)) + D.scatter(['boulder_01'], 140, (0.5, 50), (1.5, 4.0))
        c['shrubs'] = D.scatter(['shrub_01', 'shrub_02', 'shrub_04'], 500, (0.5, 40), (1.2, 2.4), sink=0.02)
    elif tid == 'autumn':
        c['rocks'] = D.scatter(ROCKS, 100, (1, 40), (1.2, 2.4)) + D.scatter(['boulder_01'], 90, (0.5, 40), (1.5, 3.5))
        c['wood'] = D.scatter(['tree_stump_01'], 130, (1, 40), (1.3, 2.2)) + D.scatter(['dead_tree_trunk_02'], 100, (2, 45), (1.2, 2.0))
        c['shrubs'] = D.scatter(['shrub_02'], 160, (0.5, 30), (1.2, 2.2), sink=0.02)
        c['fern'] = D.scatter(['fern_02'], 700, (0.3, 30), (1.8, 3.2), sink=0.0)
    elif tid == 'frozen':
        c['cliffs'] = D.scatter(['mountainside'], 30, (30, 280), (3, 8), sink=0.25)
        c['boulder'] = D.scatter(['boulder_01'], 260, (0.5, 60), (1.5, 4.5), sink=0.2)
        c['moss'] = D.scatter(ROCKS, 80, (1, 40), (1.2, 2.4), sink=0.2)
        c['scree'] = D.scatter(['rock_09'], 110, (4, 120), (30, 60), sink=0.2) + D.scatter(['rock_07'], 80, (4, 120), (14, 30), sink=0.2)
        c['wood'] = D.scatter(['dead_tree_trunk_02'], 80, (2, 45), (1.2, 2.0), sink=0.2)
    elif tid == 'port':
        c['ship'] = D.ship('dutch_ship_large_01')
        c['barrels'] = D.clusters(['Barrel_01', 'Barrel_02', 'barrel_03'], 90, (3, 8))
        c['crates'] = D.clusters(['industrial_pastic_container'], 50, (2, 6), spread=1.6)
        c['gas'] = D.clusters(['propane_tank'], 35, (2, 5), spread=1.0)
        c['jersey'] = D.along('concrete_road_barrier', 30, 1.5, skip=0.5)
        c['boxes'] = D.along('utility_box_01', 80, 3.5, skip=0.4, face=True)
    elif tid == 'pines':
        c['cliffs'] = D.scatter(['mountainside'], 24, (30, 260), (3, 7), sink=0.2)
        c['moss'] = D.scatter(ROCKS, 140, (1, 35), (1.2, 2.6))
        c['boulder'] = D.scatter(['boulder_01'], 160, (0.5, 50), (1.5, 4.0))
        c['wood'] = D.scatter(['tree_stump_01'], 150, (1, 40), (1.2, 2.0)) + D.scatter(['dead_tree_trunk_02'], 110, (2, 45), (1.2, 2.0))
        c['fern'] = D.scatter(['fern_02'], 600, (0.3, 30), (1.8, 3.0), sink=0.0)
    elif tid == 'dunes':
        c['boulders'] = D.scatter(NAMA, 160, (2, 90), (1.5, 4.0), sink=0.1)
        c['branches'] = D.scatter(['dry_branches_medium_01'], 220, (0.3, 40), (1.2, 2.2), sink=0.0)
        c['dead'] = D.scatter(['dead_quiver_trunk'], 50, (5, 90), (2.0, 3.0), sink=0.03)
        c['jersey'] = D.along('concrete_road_barrier', 12, 1.5, skip=0.6)
    elif tid == 'lakes':
        c['moss'] = D.scatter(ROCKS, 110, (1, 40), (1.2, 2.4)) + D.scatter(['boulder_01'], 120, (0.5, 45), (1.5, 3.8))
        c['shrubs'] = D.scatter(['shrub_01', 'shrub_02', 'shrub_04'], 420, (0.5, 40), (1.2, 2.4), sink=0.02)
        c['wood'] = D.scatter(['tree_stump_01'], 60, (2, 40), (1.2, 2.0))
    elif tid == 'jungle':
        c['palms_road'] = D.along_m(PALMS, 26, 3.0, scale=(0.85, 1.3))
        c['palms'] = D.scatter(PALMS, 380, (2, 70), (0.9, 1.35), sink=0.02, col_within=0)
        c['plants'] = D.scatter(['pachira_a', 'pachira_d'], 420, (0.5, 30), (2.0, 3.4), sink=0.0, col_within=0)
        c['leafy'] = D.scatter(['calathea_orbifolia_01', 'anthurium_botany_01'], 800, (0.2, 22), (2.0, 3.4), sink=0.0, col_within=0)
        c['fern'] = D.scatter(['fern_02'], 1000, (0.2, 35), (2.4, 4.2), sink=0.0, col_within=0)
        c['roots'] = D.scatter(['root_cluster_01'], 120, (1, 30), (1.5, 2.6), sink=0.05)
        c['rocks'] = D.scatter(['rock_face_01'], 50, (2, 60), (1.5, 3.0), sink=0.1) + D.scatter(ROCKS, 90, (1, 40), (1.2, 2.4))
        c['wood'] = D.scatter(['dead_tree_trunk_02'], 60, (2, 40), (1.2, 2.0))
    elif tid == 'sf':
        c['hydrant'] = D.along('hydrant', 70, 0.6, skip=0.3, scale=1.1)
        c['bins'] = D.along('trash_can', 55, 0.9, skip=0.4)
        c['planters'] = D.along('planter_box_01', 45, 0.8, skip=0.5, scale=1.8)
        c['benches'] = D.along('modular_street_seating', 90, 1.4, skip=0.5, face=True)
        c['boxes'] = D.along('utility_box_01', 80, 1.2, skip=0.5, face=True)
        c['jersey'] = D.along('concrete_road_barrier_02', 30, 0.2, skip=0.6)
        c['crates'] = D.clusters(['wooden_crate_01', 'cardboard_box_01', 'plastic_crate_01'], 30, (2, 6), dist=(1, 6), spread=1.2, scale=(1.4, 1.8))
    elif tid == 'miami':
        c['palms'] = D.along_m(PALMS, 22, 1.2, scale=(0.9, 1.25))
        c['palms2'] = D.scatter(PALMS, 260, (8, 120), (0.9, 1.4), sink=0.02, col_within=0)
        c['bins'] = D.along('trash_can', 60, 0.9, skip=0.5)
        c['benches'] = D.along('modular_street_seating', 70, 1.4, skip=0.5, face=True)
        c['planters'] = D.along('potted_plant_02', 40, 0.8, skip=0.5, scale=2.2)
        c['lamps'] = D.along('street_lamp_01', 50, 0.5, skip=0.2, face=True, scale=1.3)
        c['rocks'] = D.shore('coast_rocks_01', 8)
    print('  наполнение', tid, c, 'объектов', D.k)
    return c
