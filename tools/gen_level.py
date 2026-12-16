#!/usr/bin/env python3
"""Генератор уровня «Башня Гелиос, 52-й этаж» для Quanta Engine.
Пишет game/scenes/mission1.tscn (геометрия, мебель, свет, город за окнами) и game/scripts/level_data.lua
(комнаты, зоны доступа, двери, навигационный граф, места для толпы, маршруты охраны, камеры, точки взаимодействия).
Сцена после генерации открывается и правится в редакторе Quanta как обычная."""
import math, os, random, heapq
from collections import defaultdict

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GAME = os.path.join(ROOT, 'game')
random.seed(52)

# ------------------------------------------------------------------ план этажа
# (id, название, x0, z0, x1, z1, зона, высота потолка, пол, стены)
# зоны: public — для всех; vip — VIP; staff — персонал; security — охрана; lab — лаборатория; vault — хранилище
ROOMS = [
    ('terrace', 'Небесная терраса', -60, -40, 20, -24, 'public', 6.0, 'parquet', 'panel'),
    ('vip', 'VIP-зал', -60, -24, -36, 0, 'vip', 4.6, 'carpet', 'panel'),
    ('lobby', 'Лобби', -60, 0, -36, 40, 'public', 7.0, 'marble', 'marble'),
    ('hall', 'Бальный зал', -36, -24, 20, 24, 'public', 10.0, 'parquet', 'panel'),
    ('gallery', 'Галерея', -36, 24, 20, 40, 'public', 5.0, 'marble', 'marble'),
    ('corridor', 'Служебный коридор', 20, -24, 30, 24, 'staff', 4.0, 'concrete', 'concrete'),
    ('server', 'Серверная', 30, -24, 60, -12, 'lab', 4.0, 'concrete', 'metal'),
    ('security', 'Пост охраны', 30, -12, 60, 4, 'security', 4.0, 'concrete', 'concrete'),
    ('kitchen', 'Кухня', 30, 4, 60, 24, 'staff', 4.2, 'tiles', 'tiles'),
    ('service', 'Хозблок', 20, 24, 44, 40, 'staff', 4.0, 'concrete', 'concrete'),
    ('lockers', 'Раздевалка персонала', 44, 24, 60, 40, 'staff', 4.0, 'tiles', 'tiles'),
    ('lab', 'Лаборатория R&D', 20, -40, 48, -24, 'lab', 5.0, 'tiles', 'metal'),
    ('vault', 'Хранилище', 48, -40, 60, -24, 'vault', 5.0, 'metal', 'metal'),
    ('backstage', 'За сценой', 4, -24, 14, -17, 'staff', 10.0, 'concrete', 'concrete'),
]
# двери: (x, z, ширина, тип, id) — центр на границе комнат. Тип: open, locked (замок), glass (стекло)
DOORS = [
    (-36, 10, 6, 'open', 'lobby_hall'), (-36, 32, 6, 'open', 'lobby_gallery'), (-48, 0, 3, 'open', 'lobby_vip'),
    (-48, -24, 3, 'open', 'vip_terrace'), (-36, -12, 3, 'open', 'vip_hall'),
    (-20, -24, 6, 'open', 'hall_terrace_w'), (-2, -24, 3, 'open', 'hall_terrace_e'),
    (-20, 24, 6, 'open', 'hall_gallery_w'), (2, 24, 6, 'open', 'hall_gallery_e'),
    (20, -4, 2, 'open', 'hall_corridor_n'), (20, 14, 2, 'open', 'hall_corridor_s'),
    (20, 32, 2, 'open', 'gallery_service'),
    (8, -17, 2, 'open', 'hall_backstage'),
    (30, -18, 2, 'open', 'corridor_server'), (30, -4, 2, 'open', 'corridor_security'), (30, 14, 2, 'open', 'corridor_kitchen'),
    (25, 24, 2, 'open', 'corridor_service'), (40, 24, 2, 'open', 'kitchen_service'), (44, 32, 2, 'open', 'service_lockers'),
    (25, -24, 3, 'open', 'corridor_lab'), (48, -32, 3, 'locked', 'vault'), (20, -32, 2, 'locked', 'lab_glass'), (-56, -40, 2, 'locked', 'balcony'),
]
STAGE = (-20, -24, 4, -16)        # сцена: x0, z0, x1, z1 (высота 0.9)
STAGE_H = 0.9
WALL_T = 0.3
DOOR_H = 2.7

# ------------------------------------------------------------------ сцена
class Scene:
    def __init__(self):
        self.lines = ['[quanta_scene format=1]', '']
        self.names = defaultdict(int)

    @staticmethod
    def v(x):
        if isinstance(x, bool): return 'true' if x else 'false'
        if isinstance(x, int): return str(x)
        if isinstance(x, float): return repr(round(x, 5))
        if isinstance(x, str): return '"' + x.replace('\\', '\\\\').replace('"', '\\"') + '"'
        if isinstance(x, tuple):
            if len(x) == 3: return 'Vector3(%s, %s, %s)' % tuple(repr(round(float(a), 5)) for a in x)
            if len(x) == 2: return 'Vector2(%s, %s)' % tuple(repr(round(float(a), 5)) for a in x)
        if isinstance(x, list) and len(x) in (3, 4):
            c = list(x) + [1.0] * (4 - len(x))
            return 'Color(%s, %s, %s, %s)' % tuple(repr(round(float(a), 4)) for a in c)
        raise ValueError(x)

    def node(self, name, typ, parent=None, props=None, groups=None, script=None):
        key = (parent or '', name)
        self.names[key] += 1
        if self.names[key] > 1: name = '%s%d' % (name, self.names[key])
        h = '[node name=%s type=%s' % (self.v(name), self.v(typ))
        if parent is not None: h += ' parent=%s' % self.v(parent)
        self.lines.append(h + ']')
        for k, val in (props or {}).items(): self.lines.append('%s = %s' % (k, self.v(val)))
        if script: self.lines.append('script = %s' % self.v(script))
        if groups: self.lines.append('groups = [%s]' % ', '.join(self.v(g) for g in groups))
        self.lines.append('')
        return name if parent in (None,) else (name if parent == '.' else parent + '/' + name)

    def text(self): return '\n'.join(self.lines) + '\n'


S = Scene()
TEX = 'res://textures/'
def pbr(name, tile, **kw):
    d = {'albedo_texture': TEX + name + '_albedo.png', 'normal_texture': TEX + name + '_normal.png', 'orm_texture': TEX + name + '_orm.png',
         'roughness': 1.0, 'metallic': 1.0, 'uv1_triplanar': True, 'uv1_scale': (1.0 / tile, 1.0 / tile, 1.0)}
    d.update(kw); return d
MAT = {
    'marble': pbr('marble', 4.0),
    'parquet': pbr('parquet', 3.0),
    'carpet': pbr('carpet', 3.0),
    'panel': pbr('panel', 3.0),
    'tiles': pbr('tiles', 2.4),
    'concrete': pbr('concrete', 4.0),
    'metal': pbr('metal', 2.0),
    'white': {'albedo_color': [0.92, 0.92, 0.9], 'roughness': 0.5},
    'cloth': {'albedo_color': [0.95, 0.94, 0.9], 'roughness': 0.9},
    'black': {'albedo_color': [0.04, 0.04, 0.045], 'roughness': 0.35},
    'gold': {'albedo_color': [0.95, 0.72, 0.36], 'metallic': 1.0, 'roughness': 0.22},
    'chrome': {'albedo_color': [0.9, 0.9, 0.92], 'metallic': 1.0, 'roughness': 0.08},
    'steel': pbr('metal', 1.5),
    'leather': {'albedo_color': [0.18, 0.06, 0.05], 'roughness': 0.45},
    'velvet': {'albedo_color': [0.35, 0.03, 0.08], 'roughness': 0.85},
    'ceiling': {'albedo_color': [0.06, 0.055, 0.06], 'roughness': 0.8},
    'glass': {'albedo_color': [0.75, 0.85, 0.95, 0.18], 'transparency': 2, 'roughness': 0.03, 'refraction': 0.05, 'cast_shadow': False},
    'darkglass': {'albedo_color': [0.1, 0.12, 0.15, 0.55], 'transparency': 2, 'roughness': 0.05, 'cast_shadow': False},
    'plant': {'albedo_color': [0.12, 0.3, 0.1], 'roughness': 0.7},
    'wood': pbr('parquet', 1.5),
    'green': {'albedo_color': [0.05, 0.3, 0.15], 'roughness': 0.9},
}
def glow(c, e): return {'albedo_color': [c[0], c[1], c[2]], 'emission': [c[0], c[1], c[2]], 'emission_energy': e, 'roughness': 0.4}
def unlit(tex, scale=(1.0, 1.0)): return {'albedo_texture': TEX + tex, 'shading_mode': 0, 'uv1_scale': (scale[0], scale[1], 1.0), 'cast_shadow': False}

def sign(parent, name, pos, w, h, tex, facing, energy=1.0):
    th = 0.04
    if facing in ('+x', '-x'): size = (th, h, w); sx = (-1.0 if facing == '+x' else 1.0) / w
    else: size = (w, h, th); sx = (1.0 if facing == '+z' else -1.0) / w
    p = {'position': pos, 'mesh': 1, 'size': size, 'albedo_texture': TEX + tex, 'shading_mode': 0, 'uv1_triplanar': True,
         'uv1_scale': (sx, -1.0 / h, 1.0), 'uv1_offset': (0.5, 0.5, 0.0), 'cast_shadow': False, 'albedo_color': [energy, energy, energy]}
    return S.node(name, 'MeshInstance3D', parent, p)

ROOT_NAME = 'Миссия'
S.node(ROOT_NAME, 'Node3D', None, {}, script='res://scripts/game.lua')
for grp in ['Окружение', 'Стены', 'Полы', 'Мебель', 'Свет', 'Город', 'Вывески', 'Двери', 'Лазеры', 'Люди', 'Эффекты']:
    S.node(grp, 'Node3D', '.')

def mesh(parent, name, pos, size, mat, mesh_kind=1, rot=None, extra=None, groups=None):
    p = {'position': pos, 'mesh': mesh_kind}
    if mesh_kind in (1,) and size is not None: p['size'] = size
    if rot: p['rotation'] = rot
    p.update(MAT[mat] if isinstance(mat, str) else mat)
    if extra: p.update(extra)
    return S.node(name, 'MeshInstance3D', parent, p, groups=groups)

def solid(parent, name, pos, size, mat, rot=None, groups=None, mesh_kind=1, mextra=None, shape_size=None):
    """Статичное тело с коробкой столкновений и видимой сеткой."""
    b = S.node(name, 'StaticBody3D', parent, {'position': pos, **({'rotation': rot} if rot else {})}, groups=groups)
    S.node('Форма', 'CollisionShape3D', b, {'shape': 0, 'size': shape_size or size})
    mp = {'mesh': mesh_kind}
    if mesh_kind == 1: mp['size'] = size
    mp.update(MAT[mat] if isinstance(mat, str) else mat)
    if mextra: mp.update(mextra)
    S.node('Вид', 'MeshInstance3D', b, mp)
    return b

def cyl(parent, name, pos, r, h, mat, collide=True, extra=None):
    p = {'mesh': 4, 'top_radius': r, 'bottom_radius': r, 'height': h, 'radial_segments': 32}
    p.update(MAT[mat] if isinstance(mat, str) else mat)
    if extra: p.update(extra)
    if collide:
        b = S.node(name, 'StaticBody3D', parent, {'position': pos})
        S.node('Форма', 'CollisionShape3D', b, {'shape': 3, 'radius': r, 'height': h})
        S.node('Вид', 'MeshInstance3D', b, p)
        return b
    p['position'] = pos
    return S.node(name, 'MeshInstance3D', parent, p)

# ------------------------------------------------------------------ сетка комнат (1 м) и стены
X0, X1, Z0, Z1 = -60, 60, -40, 40
def room_at(x, z):
    """Комната клетки [x, x+1)×[z, z+1); позже в списке — важнее (за сценой внутри зала)."""
    r = None
    for i, R in enumerate(ROOMS):
        if R[2] <= x < R[4] and R[3] <= z < R[5]: r = i
    return r

ROOMIDX = {R[0]: i for i, R in enumerate(ROOMS)}
grid = {}
for x in range(X0, X1):
    for z in range(Z0, Z1): grid[(x, z)] = room_at(x, z)

def door_at(axis, line, t):
    """Есть ли дверь в точке t на линии границы (axis 'x' — граница x=line, t — z)."""
    for d in DOORS:
        dx, dz, w = d[0], d[1], d[2]
        if axis == 'x' and dx == line and dz - w / 2 <= t + 0.5 <= dz + w / 2: return d
        if axis == 'z' and dz == line and dx - w / 2 <= t + 0.5 <= dx + w / 2: return d
    return None

# собираем рёбра границ: ключ (axis, line, a, b) → отрезки
edges = defaultdict(list)   # (axis, line, roomA, roomB, doorId|None) → [t...]
for x in range(X0, X1 + 1):
    for z in range(Z0, Z1):
        a = grid.get((x - 1, z)); b = grid.get((x, z))
        if a != b:
            d = door_at('x', x, z)
            edges[('x', x, a, b, d[4] if d else None)].append(z)
for z in range(Z0, Z1 + 1):
    for x in range(X0, X1):
        a = grid.get((x, z - 1)); b = grid.get((x, z))
        if a != b:
            d = door_at('z', z, x)
            edges[('z', z, a, b, d[4] if d else None)].append(x)

def runs(ts):
    ts = sorted(ts); out = []; s = ts[0]; p = ts[0]
    for t in ts[1:]:
        if t != p + 1: out.append((s, p + 1)); s = t
        p = t
    out.append((s, p + 1)); return out

GLASS_BODIES = []
WALL_COUNT = 0
def exterior_glass(axis, line, inside_room):
    """Внешняя стена с видом на город: север (терраса, лаборатория), запад террасы и VIP."""
    rid = ROOMS[inside_room][0]
    if axis == 'z' and line == Z0 and rid in ('terrace', 'lab'): return True
    if axis == 'x' and line == X0 and rid in ('terrace', 'vip'): return True
    if axis == 'x' and line == X1 and rid in ('lab',): return True
    return False

def interior_glass(a, b):
    ids = {ROOMS[a][0] if a is not None else None, ROOMS[b][0] if b is not None else None}
    return ids == {'lab', 'corridor'} or ids == {'lab', 'terrace'} or ids == {'hall', 'terrace'}

for key, ts in sorted(edges.items(), key=lambda kv: str(kv[0])):
    axis, line, a, b, door = key
    for (t0, t1) in runs(ts):
        length = t1 - t0; mid = (t0 + t1) / 2
        ha = ROOMS[a][7] if a is not None else 0; hb = ROOMS[b][7] if b is not None else 0
        H = max(ha, hb)
        inside = b if a is None else a if b is None else None
        is_ext = inside is not None
        glass = (is_ext and exterior_glass(axis, line, inside)) or (not is_ext and interior_glass(a, b))
        y0 = 0.0
        if door is not None:
            dkind = [d for d in DOORS if d[4] == door][0][3]
            y0 = DOOR_H
            if H - y0 < 0.05: continue
        h = H - y0
        WALL_COUNT += 1
        nm = 'Стена%d' % WALL_COUNT
        if axis == 'x': pos = (line, y0 + h / 2, mid); size = (WALL_T, h, length)
        else: pos = (mid, y0 + h / 2, line); size = (length, h, WALL_T)
        if glass and door is None:
            # стеклянная стена: стекло + рама; стекло прозрачно для взгляда (исключается из лучей зрения)
            b_ = S.node(nm, 'StaticBody3D', 'Стены', {'position': pos}, groups=['glass'])
            S.node('Форма', 'CollisionShape3D', b_, {'shape': 0, 'size': size})
            gsize = (0.04, h, length) if axis == 'x' else (length, h, 0.04)
            S.node('Стекло', 'MeshInstance3D', b_, {'mesh': 1, 'size': gsize, **MAT['glass']})
            # стойки рамы через 3 м
            n = max(1, int(length // 3))
            for i in range(n + 1):
                t = -length / 2 + i * length / n
                mp = (0, 0, t) if axis == 'x' else (t, 0, 0)
                S.node('Стойка', 'MeshInstance3D', b_, {'position': mp, 'mesh': 1, 'size': (0.12, h, 0.12), **MAT['black']})
            for yy in (-h / 2 + 0.05, h / 2 - 0.05):
                S.node('Рама', 'MeshInstance3D', b_, {'position': (0, yy, 0), 'mesh': 1, 'size': (0.14, 0.1, length) if axis == 'x' else (length, 0.1, 0.14), **MAT['black']})
            GLASS_BODIES.append(nm)
            continue
        b_ = S.node(nm, 'StaticBody3D', 'Стены', {'position': pos})
        S.node('Форма', 'CollisionShape3D', b_, {'shape': 0, 'size': size})
        # облицовка с каждой стороны своим материалом
        for side, rr in ((-1, a), (1, b)):
            if rr is None: continue
            hh = min(ROOMS[rr][7], H) - y0
            if hh <= 0.02: continue
            wm = ROOMS[rr][9]
            off = side * WALL_T / 4
            if axis == 'x': mp = (off, -h / 2 + hh / 2, 0); ms = (WALL_T / 2, hh, length)
            else: mp = (0, -h / 2 + hh / 2, off); ms = (length, hh, WALL_T / 2)
            S.node('Облицовка', 'MeshInstance3D', b_, {'position': mp, 'mesh': 1, 'size': ms, **MAT[wm]})
        if is_ext and door is None:
            pass

# ------------------------------------------------------------------ полы и потолки
S.node('Пол', 'StaticBody3D', 'Полы', {'position': (0.0, -0.25, 0.0)})
S.node('Форма', 'CollisionShape3D', 'Полы/Пол', {'shape': 0, 'size': (130.0, 0.5, 100.0)})
for R in ROOMS:
    rid, name, x0, z0, x1, z1, zone, h, fl, wl = R
    cx, cz, sx, sz = (x0 + x1) / 2, (z0 + z1) / 2, x1 - x0, z1 - z0
    if rid == 'hall':
        mesh('Полы', 'Пол_' + rid, (cx, -0.05, cz), (sx, 0.1, sz), fl)
    else:
        mesh('Полы', 'Пол_' + rid, (cx, -0.05 + (0.002 if rid == 'backstage' else 0), cz), (sx, 0.1, sz), fl)
    mesh('Полы', 'Потолок_' + rid, (cx, h + 0.15, cz), (sx, 0.3, sz), 'ceiling', extra={'cast_shadow': True})
# балкон для люльки мойщиков окон (снаружи у северо-западного угла)
solid('Полы', 'Балкон', (-56.0, -0.15, -42.5), (8.0, 0.3, 5.0), 'concrete')
for xx in (-60.0, -52.0):
    solid('Полы', 'ПерилаБалкона', (xx, 0.55, -42.5), (0.08, 1.1, 5.0), 'glass', groups=['glass'])
solid('Полы', 'ПерилаБалконаС', (-56.0, 0.55, -45.0), (8.0, 1.1, 0.08), 'glass', groups=['glass'])
GLASS_BODIES += ['ПерилаБалкона', 'ПерилаБалкона2', 'ПерилаБалконаС']

# ------------------------------------------------------------------ окружение (ночь)
S.node('Окружение', 'WorldEnvironment', 'Окружение', {
    'background_mode': 1, 'background_color': [0.012, 0.018, 0.04], 'ambient_light_source': 2, 'ambient_light_color': [0.22, 0.24, 0.32], 'ambient_light_energy': 0.35,
    'tonemap_mode': 5, 'tonemap_exposure': 1.15, 'auto_exposure': True, 'ssr_enabled': True, 'ssao_enabled': True, 'ssao_intensity': 1.6,
    'glow_enabled': True, 'glow_intensity': 0.9, 'glow_hdr_threshold': 1.2,
    'volumetric_fog_enabled': True, 'volumetric_fog_density': 0.005, 'volumetric_fog_anisotropy': 0.55, 'volumetric_fog_length': 64,
    'ssil_enabled': True, 'gi_method': 0, 'ray_tracing': 2, 'rt_distance': 60, 'contact_shadows': True,
    'vignette': 0.35, 'chromatic_aberration': 0.12, 'film_grain': 0.04, 'sharpen': 0.3,
    'adjustment_enabled': True, 'adjustment_contrast': 1.06, 'adjustment_saturation': 1.08})
# лунный свет (слабое «солнце» для теней от окон)
S.node('Луна', 'DirectionalLight3D', 'Окружение', {'rotation': (-0.6, 0.9, 0.0), 'light_color': [0.55, 0.65, 1.0], 'light_energy': 0.25, 'shadow_enabled': True})

# ------------------------------------------------------------------ ночной город
def city():
    random.seed(7)
    k = 0
    for ring, (rmin, rmax, n) in enumerate([(90, 200, 46), (200, 420, 60), (420, 800, 70)]):
        for i in range(n):
            a = random.uniform(0, math.tau)
            r = random.uniform(rmin, rmax)
            x, z = math.cos(a) * r, math.sin(a) * r * 0.9
            w, d = random.uniform(18, 46), random.uniform(18, 46)
            top = random.uniform(-60, 90) if ring == 0 else random.uniform(-40, 160)
            bottom = -260.0; h = top - bottom
            k += 1
            mesh('Город', 'Башня%d' % k, (x, bottom + h / 2, z), (w, h, d), {**unlit('city_windows.png', (1 / 8.0, 1 / 11.0)), 'uv1_triplanar': True, 'albedo_color': [random.uniform(.7, 1.0)] * 3})
            if random.random() < 0.35:
                mesh('Город', 'Огонь%d' % k, (x, top + 1.5, z), (1.2, 3.0, 1.2), glow([1.0, 0.1, 0.08], 12))
    # улицы далеко внизу
    mesh('Город', 'Земля', (0.0, -262.0, 0.0), (2400.0, 2.0, 2400.0), {'albedo_color': [0.01, 0.012, 0.016], 'roughness': 0.9})
    for i in range(-10, 11):
        mesh('Город', 'УлицаX%d' % i, (i * 110.0, -260.8, 0.0), (5.0, 0.2, 2200.0), glow([1.0, 0.62, 0.25], 4))
        mesh('Город', 'УлицаZ%d' % i, (0.0, -260.8, i * 110.0), (2200.0, 0.2, 5.0), glow([1.0, 0.62, 0.25], 4))
    # фасад нашей башни снаружи (ниже и выше этажа)
    mesh('Город', 'ФасадНиз', (0.0, -131.0, 0.0), (121.0, 260.0, 81.0), {**unlit('city_windows.png', (1 / 6.0, 1 / 9.0)), 'uv1_triplanar': True})
    mesh('Город', 'ФасадВерх', (0.0, 61.5, 0.0), (121.0, 100.0, 81.0), {**unlit('city_windows.png', (1 / 6.0, 1 / 9.0)), 'uv1_triplanar': True, 'albedo_color': [0.7, 0.7, 0.7]})
city()

# ------------------------------------------------------------------ сетка занятости для навигации (0.5 м)
CELL = 0.5
occ = set()
def block_rect(x0, z0, x1, z1, pad=0.45):
    i0 = math.floor((x0 - pad) / CELL); i1 = math.ceil((x1 + pad) / CELL)
    j0 = math.floor((z0 - pad) / CELL); j1 = math.ceil((z1 + pad) / CELL)
    for i in range(i0, i1):
        for j in range(j0, j1): occ.add((i, j))
def block_circle(cx, cz, r, pad=0.45):
    block_rect(cx - r, cz - r, cx + r, cz + r, pad)

# стены в сетке: граница между клетками разных комнат, кроме дверей
for key, ts in edges.items():
    axis, line, a, b, door = key
    if door is not None:
        dk = [d for d in DOORS if d[4] == door][0][3]
        if dk == 'open': continue
    for t in ts:
        if axis == 'x': block_rect(line - 0.15, t, line + 0.15, t + 1)
        else: block_rect(t, line - 0.15, t + 1, line + 0.15)

FURN = []   # (x0,z0,x1,z1) для проверки
def furn_box(parent, name, cx, cz, sx, sz, h, mat, y=0.0, rot=None, groups=None, block=True, mextra=None):
    solid(parent, name, (cx, y + h / 2, cz), (sx, h, sz), mat, rot=rot, groups=groups, mextra=mextra)
    if block: block_rect(cx - sx / 2, cz - sz / 2, cx + sx / 2, cz + sz / 2)

# ------------------------------------------------------------------ мебель и детали по комнатам
SPOTS = defaultdict(list)       # место → [(x, z, yaw_target_x, yaw_target_z, kind)]
LIGHTS = 0
def omni(parent, pos, color, energy, rng, shadow=False, size=0.15):
    global LIGHTS; LIGHTS += 1
    S.node('Лампа%d' % LIGHTS, 'OmniLight3D', parent, {'position': pos, 'light_color': color, 'light_energy': energy, 'omni_range': rng, 'shadow_enabled': shadow, 'light_size': size})
def spot(parent, pos, rot, color, energy, rng, angle, shadow=True):
    global LIGHTS; LIGHTS += 1
    return S.node('Прожектор%d' % LIGHTS, 'SpotLight3D', parent, {'position': pos, 'rotation': rot, 'light_color': color, 'light_energy': energy, 'spot_range': rng, 'spot_angle': angle, 'shadow_enabled': shadow})
def rect(parent, pos, rot, color, energy, w, h, rng=10.0):
    global LIGHTS; LIGHTS += 1
    S.node('Панель%d' % LIGHTS, 'RectLight3D', parent, {'position': pos, 'rotation': rot, 'light_color': color, 'light_energy': energy, 'area_width': w, 'area_height': h, 'area_range': rng})

def chandelier(cx, cz, y):
    n = S.node('Люстра', 'Node3D', 'Свет', {'position': (cx, y, cz)})
    S.node('Стержень', 'MeshInstance3D', n, {'position': (0.0, 1.0, 0.0), 'mesh': 4, 'top_radius': 0.03, 'bottom_radius': 0.03, 'height': 2.0, **MAT['gold']})
    S.node('Обод', 'MeshInstance3D', n, {'mesh': 7, 'inner_radius': 1.25, 'outer_radius': 1.4, **MAT['gold']})
    S.node('Обод2', 'MeshInstance3D', n, {'position': (0.0, -0.6, 0.0), 'mesh': 7, 'inner_radius': 0.7, 'outer_radius': 0.8, **MAT['gold']})
    for i in range(16):
        a = i / 16 * math.tau
        for (rr, yy) in ((1.32, -0.25), (0.75, -0.85)):
            if rr < 1 and i % 2: continue
            S.node('Хрусталь', 'MeshInstance3D', n, {'position': (math.cos(a) * rr, yy, math.sin(a) * rr), 'mesh': 2, 'radius': 0.07, 'height': 0.28,
                                                    **glow([1.0, 0.86, 0.62], 6)})
    omni(n, (0.0, -0.6, 0.0), [1.0, 0.84, 0.62], 60.0, 22.0, shadow=False, size=0.8)

# --- бальный зал
hall = ROOMS[ROOMIDX['hall']]
# сцена
sx0, sz0, sx1, sz1 = STAGE
furn_box('Мебель', 'Сцена', (sx0 + sx1) / 2, (sz0 + sz1) / 2, sx1 - sx0, sz1 - sz0, STAGE_H, 'black', groups=['stage'])
mesh('Мебель', 'КрайСцены', ((sx0 + sx1) / 2, STAGE_H - 0.02, sz1 - 0.02), (sx1 - sx0, 0.05, 0.06), glow([0.3, 0.75, 1.0], 8))
# пандусы на сцену по бокам (видно ступени, ходим по пандусу)
for side, xx in (('Л', sx0 - 1.4), ('П', sx1 + 1.4)):
    ang = math.atan2(STAGE_H, 2.8)
    b = S.node('Пандус' + side, 'StaticBody3D', 'Мебель', {'position': (xx, STAGE_H / 2 - 0.05, sz1 - 2.0), 'rotation': (0.0, 0.0, ang if side == 'Л' else -ang)})
    S.node('Форма', 'CollisionShape3D', b, {'shape': 0, 'size': (math.hypot(2.8, STAGE_H), 0.1, 2.4)})
    S.node('Ступени', 'MeshInstance3D', 'Мебель', {'position': (xx, 0.0, sz1 - 2.0), 'rotation': (0.0, math.pi / 2 if side == 'Л' else -math.pi / 2, 0.0), 'mesh': 11, 'size': (2.4, STAGE_H, 2.8), 'steps': 5, **MAT['black']})
    block_rect(xx - 1.4, sz1 - 3.2, xx + 1.4, sz1 - 0.8, 0.2)
# экран
sign('Мебель', 'Экран', ((sx0 + sx1) / 2, 5.6, sz0 + 0.35), 16.0, 8.0, 'screen_oko.png', '+z')
mesh('Мебель', 'РамкаЭкрана', ((sx0 + sx1) / 2, 5.6, sz0 + 0.28), (16.6, 8.6, 0.08), 'black')
rect('Свет', ((sx0 + sx1) / 2, 5.6, sz0 + 0.6), (0.0, 0.0, 0.0), [0.35, 0.7, 1.0], 25.0, 16.0, 8.0, 28.0)
# кафедра
furn_box('Мебель', 'Кафедра', -8.0, -18.5, 1.2, 0.7, 1.15, 'wood', y=STAGE_H)
mesh('Мебель', 'ЛоготипКафедры', (-8.0, STAGE_H + 0.7, -18.13), (0.9, 0.3, 0.02), glow([0.2, 0.7, 1.0], 6))
# прожекторы на сцену
SPOTS_STAGE = []
for i, xx in enumerate((-17.0, -11.0, -5.0, 1.0)):
    SPOTS_STAGE.append(spot('Свет', (xx, 9.2, -10.0), (-1.0, 0.0, 0.0), [1.0, 0.9, 0.8] if i % 2 == 0 else [0.6, 0.75, 1.0], 140.0, 18.0, 24.0))
# колонны
for xx in (-30.0, -12.0, 6.0):
    for zz in (-10.0, 8.0):
        cyl('Мебель', 'Колонна', (xx, 5.0, zz), 0.55, 10.0, 'marble')
        mesh('Мебель', 'Капитель', (xx, 9.7, zz), (1.5, 0.3, 1.5), 'gold')
        mesh('Мебель', 'База', (xx, 0.15, zz), (1.4, 0.3, 1.4), 'gold')
        block_circle(xx, zz, 0.75)
        omni('Свет', (xx, 3.0, zz + 0.9), [1.0, 0.7, 0.4], 6.0, 6.0)
# люстры
for (cx, cz) in [(-24.0, -4.0), (-8.0, -4.0), (8.0, -4.0), (-24.0, 14.0), (-8.0, 14.0), (8.0, 14.0)]:
    chandelier(cx, cz, 7.2)
# танцпол
mesh('Мебель', 'Танцпол', (-8.0, 0.012, 4.0), (12.0, 0.02, 10.0), {**MAT['marble'], 'albedo_color': [0.2, 0.2, 0.24], 'metallic': 1.0})
for i in range(6):
    for j in range(5):
        c = [[1.0, 0.25, 0.6], [0.2, 0.6, 1.0], [0.9, 0.7, 0.2]][(i + j) % 3]
        mesh('Мебель', 'Плитка', (-13.0 + i * 2.0, 0.025, -0.0 + j * 2.0), (1.85, 0.01, 1.85), glow(c, 1.6), groups=['dancefloor'])
for i in range(6):
    SPOTS['dance'].append((random.uniform(-13, -3), random.uniform(0, 8), None, None, 'dance'))
# столы (круглые) с местами
tables = []
for (cx, cz) in [(-30.0, 0.0), (-30.0, 14.0), (-24.0, 20.0), (-16.0, 18.0), (0.0, 18.0), (8.0, 20.0), (14.0, 14.0), (14.0, 0.0), (0.0, 6.0), (2.0, -6.0),
                 (-22.0, -12.0), (-30.0, -14.0), (12.0, -10.0), (-18.0, 4.0), (-24.0, 6.0), (8.0, 8.0)]:
    cyl('Мебель', 'Стол', (cx, 0.53, cz), 0.65, 1.06, 'cloth')
    mesh('Мебель', 'Свеча', (cx, 1.12, cz), (0.06, 0.12, 0.06), glow([1.0, 0.6, 0.2], 10))
    mesh('Мебель', 'Цветы', (cx, 1.2, cz), (0.3, 0.2, 0.3), {'mesh': 2, 'radius': 0.16, 'height': 0.25, 'albedo_color': [0.9, 0.2, 0.3], 'roughness': 0.8})
    block_circle(cx, cz, 0.65)
    tables.append((cx, cz))
    for k in range(4):
        a = k / 4 * math.tau + random.uniform(-0.3, 0.3)
        SPOTS['hall'].append((cx + math.cos(a) * 1.25, cz + math.sin(a) * 1.25, cx, cz, 'table'))
# бары
for (bx, bz, ry) in [(-34.2, 6.0, 0.0), (18.2, 6.0, 0.0)]:
    furn_box('Мебель', 'Барная стойка', bx + (1.2 if bx < 0 else -1.2), bz, 1.2, 12.0, 1.1, 'wood')
    mesh('Мебель', 'Столешница', (bx + (1.2 if bx < 0 else -1.2), 1.13, bz), (1.4, 0.06, 12.2), 'marble')
    mesh('Мебель', 'Подсветка', (bx + (1.85 if bx < 0 else -1.85), 0.1, bz), (0.04, 0.04, 12.0), glow([1.0, 0.65, 0.3], 6))
    mesh('Мебель', 'Полки', (bx - (0.0 if bx < 0 else 0.0), 2.0, bz), (0.4, 2.4, 10.0), 'black')
    for i in range(30):
        mesh('Мебель', 'Бутылка', (bx + (0.15 if bx < 0 else -0.15), 1.25 + (i % 3) * 0.75, bz - 4.5 + (i // 3) * 1.0 + random.uniform(-.2, .2)),
             None, {'mesh': 4, 'top_radius': 0.035, 'bottom_radius': 0.045, 'height': 0.32, **glow([random.choice([0.2, 0.9, 0.5]), random.choice([0.5, 0.7, 0.3]), random.choice([0.2, 0.9, 0.6])], 2.5)})
    for i in range(6):
        SPOTS['bar'].append((bx + (2.8 if bx < 0 else -2.8), bz - 5 + i * 2.0, bx, bz - 5 + i * 2.0, 'bar'))
    SPOTS['bartender'].append((bx + (0.5 if bx < 0 else -0.5), bz - 2.0, bx + 3, bz - 2, 'bartender'))
    SPOTS['bartender'].append((bx + (0.5 if bx < 0 else -0.5), bz + 3.0, bx + 3, bz + 3, 'bartender'))
    rect('Свет', (bx + (1.2 if bx < 0 else -1.2), 3.2, bz), (-math.pi / 2, 0.0, 0.0), [1.0, 0.72, 0.45], 8.0, 1.2, 11.0)
# свободные точки зала для групп
for i in range(26):
    for _ in range(50):
        x = random.uniform(-33, 17); z = random.uniform(-14, 22)
        if (int(x / CELL), int(z / CELL)) not in occ: break
    SPOTS['hall_group'].append((x, z, None, None, 'group'))
# места зрителей у сцены
for i in range(40):
    x = random.uniform(-19, 3); z = random.uniform(-13.5, -5)
    SPOTS['stage_watch'].append((x, z, (sx0 + sx1) / 2 + random.uniform(-4, 4), -20.0, 'watch'))

# --- лобби
lob = ROOMS[ROOMIDX['lobby']]
sign('Вывески', 'Гелиос', (-59.8, 5.2, 20.0), 6.0, 1.5, 'sign_helios.png', '+x')
for i, zz in enumerate((12.0, 17.0, 23.0, 28.0)):   # лифты
    mesh('Мебель', 'Лифт', (-59.82, 1.4, zz), (0.06, 2.8, 2.2), 'chrome')
    mesh('Мебель', 'ЛифтРамка', (-59.85, 1.5, zz), (0.04, 3.0, 2.6), 'gold')
    mesh('Мебель', 'ЛифтИндикатор', (-59.78, 3.2, zz), (0.03, 0.18, 0.6), glow([1.0, 0.7, 0.3], 5))
sign('Вывески', 'ВыходЛифт', (-59.7, 3.7, 20.0), 2.0, 0.4, 'sign_exit.png', '+x')
furn_box('Мебель', 'Ресепшн', -44.0, 24.0, 1.2, 7.0, 1.15, 'marble')
mesh('Мебель', 'РесепшнСвет', (-43.35, 0.6, 24.0), (0.03, 0.05, 7.0), glow([1.0, 0.7, 0.35], 6))
SPOTS['reception'].append((-45.2, 22.0, -40, 22, 'staff'))
SPOTS['reception'].append((-45.2, 26.0, -40, 26, 'staff'))
# рамки металлодетекторов у входа в зал
for zz in (8.0, 12.0):
    for xx in (-38.4, -37.4):
        pass
for k, zz in enumerate((7.8, 10.0, 12.2)):
    furn_box('Мебель', 'Рамка', -38.5, zz - 0.95, 0.3, 0.15, 2.3, 'steel', block=True)
    furn_box('Мебель', 'Рамка', -38.5, zz + 0.95, 0.3, 0.15, 2.3, 'steel', block=True)
    mesh('Мебель', 'РамкаВерх', (-38.5, 2.35, zz), (0.3, 0.15, 2.05), 'steel')
    mesh('Мебель', 'РамкаЛампа', (-38.35, 2.2, zz), (0.04, 0.06, 0.3), glow([0.2, 1.0, 0.4], 6))
# фонтан
cyl('Мебель', 'Фонтан', (-48.0, 0.35, 12.0), 3.0, 0.7, 'marble')
mesh('Мебель', 'Вода', (-48.0, 0.68, 12.0), None, {'mesh': 4, 'top_radius': 2.8, 'bottom_radius': 2.8, 'height': 0.05, 'albedo_color': [0.2, 0.4, 0.5, 0.6], 'transparency': 2, 'water': True, 'roughness': 0.05})
cyl('Мебель', 'ФонтанСтела', (-48.0, 1.6, 12.0), 0.3, 2.5, 'gold', collide=False)
block_circle(-48.0, 12.0, 3.0)
for (cx, cz) in [(-52.0, 33.0), (-44.0, 35.0), (-52.0, 4.0)]:
    furn_box('Мебель', 'Диван', cx, cz, 3.0, 1.0, 0.75, 'leather')
    SPOTS['lobby'].append((cx, cz - 1.4, cx, cz, 'sofa'))
for (cx, cz) in [(-58.0, 2.0), (-58.0, 38.0), (-38.0, 38.0), (-38.0, 2.5)]:
    cyl('Мебель', 'Кашпо', (cx, 0.45, cz), 0.5, 0.9, 'black')
    mesh('Мебель', 'Растение', (cx, 1.6, cz), None, {'mesh': 2, 'radius': 0.8, 'height': 1.8, **MAT['plant']})
    block_circle(cx, cz, 0.5)
for i in range(10):
    SPOTS['lobby'].append((random.uniform(-56, -40), random.uniform(3, 38), None, None, 'group'))
for (cx, cz) in [(-54.0, 8.0), (-54.0, 30.0), (-42.0, 8.0), (-42.0, 32.0)]:
    rect('Свет', (cx, 6.85, cz), (-math.pi / 2, 0.0, 0.0), [1.0, 0.86, 0.7], 10.0, 3.0, 3.0, 14.0)
    mesh('Свет', 'Плафон', (cx, 6.95, cz), (3.0, 0.05, 3.0), glow([1.0, 0.9, 0.75], 3))

# --- галерея
for i, xx in enumerate(range(-30, 18, 8)):
    # картины на южной стене (светящиеся рамы) и скульптуры
    c = [[0.8, 0.3, 0.2], [0.2, 0.4, 0.8], [0.9, 0.8, 0.3], [0.3, 0.7, 0.5], [0.7, 0.3, 0.7], [0.9, 0.5, 0.2]][i % 6]
    mesh('Мебель', 'Картина', (xx + 0.0, 2.4, 39.8), (3.2, 2.2, 0.06), glow(c, 0.6))
    mesh('Мебель', 'Рама', (xx + 0.0, 2.4, 39.84), (3.5, 2.5, 0.05), 'gold')
    spot('Свет', (xx, 4.7, 37.5), (-0.9, 0.0, 0.0), [1.0, 0.92, 0.8], 20.0, 6.0, 30.0, shadow=False)
    SPOTS['gallery'].append((xx + random.uniform(-1, 1), 37.0, xx, 40, 'art'))
for xx in (-26.0, -12.0, 4.0, 14.0):
    furn_box('Мебель', 'Постамент', xx, 31.0, 1.0, 1.0, 1.1, 'marble')
    mesh('Мебель', 'Скульптура', (xx, 1.75, 31.0), None, {'mesh': 7, 'inner_radius': 0.25, 'outer_radius': 0.55, 'rotation': (1.2, xx, 0.3), **MAT['chrome']})
    SPOTS['gallery'].append((xx + 1.6, 31.0, xx, 31, 'art'))
    SPOTS['gallery'].append((xx - 1.6, 31.5, xx, 31, 'art'))
for xx in range(-32, 20, 10):
    rect('Свет', (xx, 4.9, 32.0), (-math.pi / 2, 0.0, 0.0), [1.0, 0.9, 0.8], 4.0, 6.0, 1.0, 9.0)

# --- терраса
for xx in range(-56, 18, 9):
    furn_box('Мебель', 'Лаунж', xx, -37.0, 2.8, 1.0, 0.6, 'velvet')
    furn_box('Мебель', 'СтоликТерр', xx, -35.4, 1.0, 0.8, 0.5, 'black')
    SPOTS['terrace'].append((xx - 0.8, -36.0, xx, -40, 'window'))
    SPOTS['terrace'].append((xx + 1.5, -33.8, xx, -40, 'window'))
for xx in range(-52, 18, 12):
    cyl('Мебель', 'ВысокийСтол', (xx, 0.55, -29.0), 0.35, 1.1, 'chrome')
    block_circle(xx, -29.0, 0.35)
    for k in range(3):
        a = k / 3 * math.tau
        SPOTS['terrace'].append((xx + math.cos(a) * 0.9, -29.0 + math.sin(a) * 0.9, xx, -29, 'table'))
for xx in range(-56, 18, 8):
    rect('Свет', (xx, 5.9, -30.0), (-math.pi / 2, 0.0, 0.0), [0.75, 0.82, 1.0], 3.0, 4.0, 0.5, 8.0)
# дверь на балкон (замок: ключ техобслуживания) — проём в северном стекле делается створкой
DOOR_NODES = {}

# --- VIP
for (cx, cz) in [(-56.0, -20.0), (-56.0, -12.0), (-44.0, -20.0), (-44.0, -6.0)]:
    furn_box('Мебель', 'VIPДиван', cx, cz, 3.2, 1.1, 0.8, 'velvet')
    furn_box('Мебель', 'VIPСтолик', cx, cz + 1.6, 1.2, 0.8, 0.45, 'gold')
    SPOTS['vip'].append((cx - 1.0, cz + 0.9, cx, cz + 1.6, 'sofa'))
    SPOTS['vip'].append((cx + 1.0, cz + 2.6, cx, cz + 1.6, 'table'))
furn_box('Мебель', 'Бильярд', -50.0, -4.0, 2.6, 1.5, 0.85, 'green')
SPOTS['vip'].append((-50.0, -2.4, -50, -4, 'table'))
SPOTS['vip'].append((-52.0, -4.0, -50, -4, 'table'))
sign('Вывески', 'VIPЗнак', (-48.0, 3.2, 0.2), 3.0, 0.55, 'sign_vip.png', '+z')
for (cx, cz) in [(-54.0, -16.0), (-42.0, -16.0), (-48.0, -6.0)]:
    omni('Свет', (cx, 4.0, cz), [1.0, 0.45, 0.6], 14.0, 10.0)

# --- коридор (служебный)
for zz in range(-20, 22, 8):
    rect('Свет', (25.0, 3.9, zz), (-math.pi / 2, 0.0, 0.0), [0.85, 0.95, 1.0], 6.0, 1.2, 3.0, 8.0)
sign('Вывески', 'Персонал1', (19.8, 3.2, 14.0), 2.2, 0.4, 'sign_staff.png', '-x')
sign('Вывески', 'Персонал2', (19.8, 3.2, -4.0), 2.2, 0.4, 'sign_staff.png', '-x')
sign('Вывески', 'Персонал3', (19.8, 3.2, 32.0), 2.2, 0.4, 'sign_staff.png', '-x')
sign('Вывески', 'Лаборатория', (25.0, 3.4, -23.8), 3.4, 0.45, 'sign_lab.png', '+z')
sign('Вывески', 'Охрана', (29.8, 3.0, -4.0), 2.0, 0.4, 'sign_security.png', '-x')
for zz in (-12.0, 4.0):
    furn_box('Мебель', 'Ящики', 28.6, zz, 1.4, 1.6, 1.2, 'wood')

# --- серверная
for i, xx in enumerate(range(34, 58, 4)):
    for zz in (-21.0, -15.5):
        furn_box('Мебель', 'Стойка', xx, zz, 1.0, 3.0, 2.2, 'black')
        for k in range(6):
            mesh('Мебель', 'Индикатор', (xx + 0.51, 0.3 + k * 0.33, zz + random.uniform(-1.2, 1.2)), (0.02, 0.04, 0.3), glow(random.choice([[0.2, 1.0, 0.4], [0.2, 0.6, 1.0], [1.0, 0.3, 0.2]]), 8))
furn_box('Мебель', 'Щиток', 59.6, -13.5, 0.3, 1.6, 2.0, 'steel', groups=['fusebox'])
mesh('Мебель', 'ЩитокЛампа', (59.4, 1.9, -13.5), (0.04, 0.1, 0.3), glow([1.0, 0.2, 0.1], 8))
furn_box('Мебель', 'Стеллаж', 32.0, -12.8, 2.0, 0.6, 1.8, 'steel')
for zz in (-21.0, -15.0):
    omni('Свет', (46.0, 3.6, zz), [0.5, 0.75, 1.0], 8.0, 10.0)
    omni('Свет', (38.0, 3.6, zz), [0.5, 0.75, 1.0], 8.0, 10.0)

# --- пост охраны
furn_box('Мебель', 'ПультОхраны', 45.0, -10.4, 10.0, 1.2, 0.9, 'black', groups=['terminal'])
for i in range(8):
    mesh('Мебель', 'Монитор', (41.0 + i * 1.15, 1.6, -11.0), (1.0, 0.62, 0.05), glow([0.35, 0.6, 0.9], 2.5))
SPOTS['security_desk'].append((45.0, -9.0, 45, -11, 'desk'))
SPOTS['security_desk'].append((41.0, -9.0, 41, -11, 'desk'))
furn_box('Мебель', 'ШкафчикиОхраны', 59.4, -2.0, 0.8, 6.0, 2.1, 'steel', groups=['sec_locker'])
furn_box('Мебель', 'СтолОхраны', 40.0, -2.0, 2.4, 1.2, 0.8, 'wood')
for (cx, cz) in [(36.0, -4.0), (46.0, -4.0), (54.0, -4.0)]:
    rect('Свет', (cx, 3.9, cz), (-math.pi / 2, 0.0, 0.0), [0.9, 0.95, 1.0], 5.0, 2.0, 1.0, 9.0)

# --- кухня
for (cx, cz, sx, sz) in [(38.0, 10.0, 6.0, 1.2), (38.0, 17.0, 6.0, 1.2), (50.0, 10.0, 6.0, 1.2), (50.0, 17.0, 6.0, 1.2)]:
    furn_box('Мебель', 'Стол кухни', cx, cz, sx, sz, 0.92, 'steel')
    SPOTS['kitchen'].append((cx, cz - 1.2, cx, cz, 'cook'))
    SPOTS['kitchen'].append((cx + 2, cz + 1.2, cx + 2, cz, 'cook'))
furn_box('Мебель', 'Плиты', 59.4, 14.0, 1.0, 10.0, 0.95, 'black')
for k in range(5):
    mesh('Мебель', 'Огонь', (59.2, 0.98, 10.0 + k * 2), (0.4, 0.02, 0.4), glow([0.3, 0.5, 1.0], 10))
furn_box('Мебель', 'Холодильник', 58.9, 22.0, 2.0, 1.8, 2.4, 'chrome')
for (cx, cz) in [(38.0, 13.5), (50.0, 13.5)]:
    rect('Свет', (cx, 4.1, cz), (-math.pi / 2, 0.0, 0.0), [1.0, 0.98, 0.92], 8.0, 4.0, 1.2, 9.0)
SPOTS['waiter_pickup'].append((33.0, 12.0, 38, 10, 'pickup'))
SPOTS['waiter_pickup'].append((33.0, 18.0, 38, 17, 'pickup'))

# --- хозблок и раздевалка
for (cx, cz) in [(30.0, 38.0), (32.0, 38.0), (24.0, 37.8), (42.0, 27.0)]:
    furn_box('Мебель', 'Коробки', cx, cz, 1.4, 1.2, 1.0 + random.random() * 0.6, 'wood')
mesh('Мебель', 'СлужебныйЛифт', (36.0, 1.4, 39.82), (2.4, 2.8, 0.06), 'steel')
mesh('Мебель', 'СлужЛифтЛампа', (36.0, 3.0, 39.78), (0.6, 0.15, 0.03), glow([1.0, 0.7, 0.2], 6))
sign('Вывески', 'ВыходСлуж', (36.0, 3.5, 39.7), 2.0, 0.4, 'sign_exit.png', '-z')
for (cx, cz) in [(26.0, 32.0), (38.0, 32.0)]:
    rect('Свет', (cx, 3.9, cz), (-math.pi / 2, 0.0, 0.0), [1.0, 0.92, 0.75], 4.0, 1.2, 1.2, 8.0)
for i in range(6):
    furn_box('Мебель', 'Шкафчики', 47.0 + i * 2.2, 39.5, 2.0, 0.6, 2.1, 'steel', groups=['locker'] if i == 3 else None)
furn_box('Мебель', 'Скамья', 52.0, 33.0, 8.0, 0.5, 0.45, 'wood')
rect('Свет', (52.0, 3.9, 32.0), (-math.pi / 2, 0.0, 0.0), [1.0, 0.97, 0.9], 6.0, 3.0, 1.2, 9.0)
SPOTS['lockers'].append((50.0, 35.5, 50, 39, 'locker'))

# --- за сценой
furn_box('Мебель', 'Проектор', 12.5, -22.0, 1.4, 2.0, 1.3, 'black', groups=['projector'])
mesh('Мебель', 'ПроекторЛампа', (11.75, 1.0, -22.0), (0.03, 0.3, 1.2), glow([0.3, 0.8, 1.0], 8))
furn_box('Мебель', 'Кофры', 6.0, -22.5, 2.0, 1.0, 1.0, 'black')
omni('Свет', (9.0, 3.0, -20.0), [1.0, 0.55, 0.3], 6.0, 8.0)

# --- лаборатория
for (cx, cz) in [(26.0, -36.0), (34.0, -36.0), (26.0, -29.0), (34.0, -29.0), (42.0, -29.0)]:
    furn_box('Мебель', 'Лабстол', cx, cz, 4.0, 1.4, 0.95, 'white')
    mesh('Мебель', 'Голограмма', (cx, 1.4, cz), None, {'mesh': 2, 'radius': 0.25, 'height': 0.5, **glow([0.2, 0.8, 1.0], 5), 'transparency': 2, 'albedo_color': [0.2, 0.8, 1.0, 0.4]})
    SPOTS['lab'].append((cx, cz + 1.3, cx, cz, 'bench'))
    SPOTS['lab'].append((cx + 1.5, cz - 1.3, cx, cz, 'bench'))
furn_box('Мебель', 'Капсула', 43.0, -37.0, 2.0, 2.0, 2.2, 'darkglass')
for (cx, cz) in [(28.0, -32.5), (40.0, -32.5)]:
    rect('Свет', (cx, 4.9, cz), (-math.pi / 2, 0.0, 0.0), [0.85, 0.95, 1.0], 9.0, 6.0, 1.0, 10.0)

# --- хранилище
furn_box('Мебель', 'Пьедестал', 56.0, -32.0, 1.0, 1.0, 1.1, 'black', groups=['pedestal'])
mesh('Мебель', 'КолпакЧипа', (56.0, 1.45, -32.0), None, {'mesh': 2, 'radius': 0.3, 'height': 0.6, **MAT['glass']})
mesh('Мебель', 'Чип', (56.0, 1.16, -32.0), (0.12, 0.02, 0.12), glow([0.2, 0.8, 1.0], 12), groups=['chip'])
spot('Свет', (56.0, 4.8, -32.0), (-math.pi / 2, 0.0, 0.0), [0.5, 0.8, 1.0], 40.0, 8.0, 30.0)
omni('Свет', (52.0, 4.0, -36.0), [0.4, 0.6, 1.0], 6.0, 10.0)
omni('Свет', (52.0, 4.0, -28.0), [0.4, 0.6, 1.0], 6.0, 10.0)
LASERS = []
for i, zz in enumerate((-37.5, -35.0, -29.0, -26.5)):
    for k, yy in enumerate((0.35, 1.0)):
        nm = S.node('Лазер', 'MeshInstance3D', 'Лазеры', {'position': (54.0, yy + (0.3 if i % 2 else 0.0), zz), 'mesh': 1, 'size': (11.6, 0.025, 0.025), **glow([1.0, 0.05, 0.05], 30), 'cast_shadow': False}, groups=['laser'])
        LASERS.append((49.0, zz, 59.6, zz, yy + (0.3 if i % 2 else 0.0)))
for i, xx in enumerate((50.5, 53.0)):
    S.node('Лазер', 'MeshInstance3D', 'Лазеры', {'position': (xx, 0.7, -32.0), 'mesh': 1, 'size': (0.025, 0.025, 14.0), **glow([1.0, 0.05, 0.05], 30), 'cast_shadow': False}, groups=['laser'])
    LASERS.append((xx, -39.0, xx, -25.0, 0.7))

# ------------------------------------------------------------------ двери-створки (замки)
def door_leaf(did, kind, x, z, w, axis):
    nm = S.node('Дверь_' + did, 'StaticBody3D', 'Двери', {'position': (float(x), DOOR_H / 2, float(z))}, groups=['door'])
    size = (0.12, DOOR_H, w) if axis == 'x' else (w, DOOR_H, 0.12)
    S.node('Форма', 'CollisionShape3D', nm, {'shape': 0, 'size': size})
    mat = MAT['glass'] if kind == 'glass' else MAT['steel']
    S.node('Створка', 'MeshInstance3D', nm, {'mesh': 1, 'size': size, **mat})
    lamp = (0.1, 0.4, w / 2 + 0.2) if axis == 'x' else (w / 2 + 0.2, 0.4, 0.1)
    S.node('Замок', 'MeshInstance3D', nm, {'position': lamp, 'mesh': 1, 'size': (0.06, 0.14, 0.1), **glow([1.0, 0.15, 0.1], 10)})
    DOOR_NODES[did] = nm
door_leaf('vault', 'steel', 48, -32, 3, 'x')
door_leaf('lab_glass', 'glass', 20, -32, 2, 'x')
# дверь на балкон: проём в северном стекле террасы
door_leaf('balcony', 'glass', -56, -40, 2, 'z')
# в стеклянной стене на месте створки балкона нужен проём — стекло рисуется поверх, но столкновение двери закрывает проход;
# стеклянная стена террасы по z=-40 сплошная — делаем проход: дырявим занятость, коллайдер стены заменяется двумя кусками ниже

# ------------------------------------------------------------------ навигация
def free(x, z): return (math.floor(x / CELL), math.floor(z / CELL)) not in occ
def seg_clear(a, b):
    d = math.hypot(b[0] - a[0], b[1] - a[1]); n = max(2, int(d / 0.2))
    for i in range(n + 1):
        t = i / n
        if not free(a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t): return False
    return True
def room_of(x, z):
    r = grid.get((math.floor(x), math.floor(z)))
    return ROOMS[r][0] if r is not None else None

NODES = []   # (x, z, room)
def add_node(x, z):
    NODES.append((round(x, 2), round(z, 2), room_of(x, z))); return len(NODES) - 1
for R in ROOMS:
    rid, _, x0, z0, x1, z1 = R[:6]
    step = 3.0 if rid not in ('corridor',) else 2.5
    nx = max(1, int((x1 - x0) / step)); nz = max(1, int((z1 - z0) / step))
    for i in range(nx):
        for j in range(nz):
            x = x0 + (i + 0.5) * (x1 - x0) / nx; z = z0 + (j + 0.5) * (z1 - z0) / nz
            if room_of(x, z) != rid: continue
            if free(x, z): add_node(x, z)
            else:
                for _ in range(12):
                    xx = x + random.uniform(-1.2, 1.2); zz = z + random.uniform(-1.2, 1.2)
                    if room_of(xx, zz) == rid and free(xx, zz): add_node(xx, zz); break
DOOR_NODE = {}
for d in DOORS:
    x, z, w, kind, did = d
    vert = any(e[0] == 'x' and e[1] == x and e[4] == did for e in edges)
    if vert: pa, pb = (x - 1.0, z + 0.0), (x + 1.0, z + 0.0)
    else: pa, pb = (x, z - 1.0), (x, z + 1.0)
    ia = add_node(*pa); ib = add_node(*pb)
    DOOR_NODE[did] = (ia, ib, kind)
ADJ = defaultdict(list)
for i, a in enumerate(NODES):
    for j in range(i + 1, len(NODES)):
        b = NODES[j]
        if a[2] != b[2] or a[2] is None: continue
        d = math.hypot(a[0] - b[0], a[1] - b[1])
        if d > 7.6: continue
        if seg_clear(a[:2], b[:2]): ADJ[i].append((j, None)); ADJ[j].append((i, None))
for did, (ia, ib, kind) in DOOR_NODE.items():
    lock = did if kind != 'open' else None
    ADJ[ia].append((ib, lock)); ADJ[ib].append((ia, lock))
# связность: компоненты без замков
def comp():
    seen = {}; c = 0
    for s in range(len(NODES)):
        if s in seen: continue
        st = [s]; seen[s] = c
        while st:
            u = st.pop()
            for v, lk in ADJ[u]:
                if v not in seen: seen[v] = c; st.append(v)
        c += 1
    return seen, c
seen, ncomp = comp()
sizes = defaultdict(int)
for k, v in seen.items(): sizes[v] += 1
main = max(sizes, key=sizes.get)
orph = [i for i in range(len(NODES)) if seen[i] != main]
print('узлов навигации:', len(NODES), 'компонент:', ncomp, 'отдельных узлов:', len(orph))
for i in orph:   # подшить отдельные узлы к ближайшему узлу той же комнаты (без проверки отрезка — это редкие края)
    best = None
    for j in range(len(NODES)):
        if seen[j] == main and NODES[j][2] == NODES[i][2]:
            d = math.hypot(NODES[i][0] - NODES[j][0], NODES[i][1] - NODES[j][1])
            if best is None or d < best[0]: best = (d, j)
    if best and best[0] < 9: ADJ[i].append((best[1], None)); ADJ[best[1]].append((i, None))

# ------------------------------------------------------------------ охрана, камеры, NPC
# маршруты охраны: список точек (x, z); пост — одна точка и куда смотреть
GUARDS = [
    # лобби: пост у металлодетекторов и патруль
    dict(id='g_lobby1', post=(-39.5, 7.0), look=(-48, 8)), dict(id='g_lobby2', post=(-39.5, 13.2), look=(-48, 13)),
    dict(id='g_lobby3', route=[(-56, 6), (-40, 5), (-40, 36), (-56, 36)]),
    dict(id='g_vipdoor', post=(-46.0, 1.4), look=(-48, 6)),
    dict(id='g_vipin', post=(-38.0, -10.0), look=(-33, -12)),
    dict(id='g_vip2', route=[(-56, -2), (-40, -2), (-40, -22), (-56, -22)]),
    # зал
    dict(id='g_hall1', route=[(-33, -12), (-33, 20), (-20, 21), (-20, -12)]),
    dict(id='g_hall2', route=[(17, -14), (17, 21), (4, 21), (4, -12)]),
    dict(id='g_hall3', route=[(-28, 21), (12, 21), (12, 2), (-28, 2)]),
    dict(id='g_stageL', post=(-21.5, -15.0), look=(-10, -6)),
    dict(id='g_stageR', post=(5.0, -15.0), look=(-10, -6)),
    dict(id='g_backstage', post=(8.0, -15.4), look=(8, -8)),
    # терраса и галерея
    dict(id='g_terr1', route=[(-56, -31), (16, -31)]),
    dict(id='g_terr2', route=[(16, -27), (-30, -27), (-30, -38), (16, -38)]),
    dict(id='g_gallery', route=[(-33, 28), (17, 28), (17, 36), (-33, 36)]),
    # служебная часть
    dict(id='g_labdoor1', post=(23.4, -22.2), look=(25, -10)), dict(id='g_labdoor2', post=(27.0, -22.2), look=(25, -10)),
    dict(id='g_corr', route=[(25, -20), (25, 22)]),
    dict(id='g_sec1', post=(45.0, -9.0), look=(45, -12), desk=True),
    dict(id='g_sec2', route=[(33, -4), (57, -4), (57, 2), (33, 2)]),
    dict(id='g_server', route=[(33, -18), (57, -18), (57, -13), (33, -13)]),
    dict(id='g_lab1', route=[(22, -26), (46, -26), (46, -38), (22, -38)]),
    dict(id='g_lab2', route=[(30, -32.5), (46, -32.5)]),
    dict(id='g_vault', post=(46.5, -30.0), look=(40, -30)),
    dict(id='g_service', route=[(22, 26), (42, 26), (42, 37), (22, 37)]),
    # начальник охраны (носит ключ-карту лаборатории)
    dict(id='vale', name='Маркус Вейл', boss=True, route=[(-46, -12), (-38, -12), (-28, -8), (-10, -2), (10, -2), (18, -4), (25, -4), (35, -4), (45, -6), (35, -4), (25, -4), (18, -4), (0, 10), (-20, 10), (-38, -12)], wait=6),
]
CAMERAS = [
    dict(pos=(29.6, 3.6, -23.6), yaw=math.radians(-135), sweep=50), dict(pos=(20.4, 3.6, 23.6), yaw=math.radians(-45), sweep=40),
    dict(pos=(47.6, 4.6, -39.6), yaw=math.radians(225), sweep=40), dict(pos=(20.4, 4.6, -39.6), yaw=math.radians(-45), sweep=45),
    dict(pos=(59.6, 4.6, -24.4), yaw=math.radians(135), sweep=35), dict(pos=(30.4, 3.6, -11.6), yaw=math.radians(-45), sweep=50),
    dict(pos=(59.6, 3.6, -23.6), yaw=math.radians(135), sweep=40), dict(pos=(43.6, 3.6, 24.4), yaw=math.radians(135), sweep=40),
    dict(pos=(-36.4, 4.2, -23.6), yaw=math.radians(-45), sweep=45), dict(pos=(13.6, 6.0, -17.4), yaw=math.radians(-135), sweep=30),
]
# точки взаимодействия: id → (x, z, y, радиус)
INTERACT = dict(
    vault_door=(47.0, -32.0, 1.2), lab_glass=(19.0, -32.0, 1.2), balcony=(-56.0, -39.0, 1.2),
    pedestal=(55.0, -32.0, 1.1), fusebox=(59.0, -13.5, 1.2), terminal=(45.0, -9.6, 1.0), sec_locker=(58.6, -2.0, 1.2),
    locker=(53.6, 38.8, 1.2), projector=(11.5, -22.0, 1.2), maint_shelf=(32.0, -12.2, 1.0),
    exit_main=(-58.6, 20.0, 1.2), exit_service=(36.0, 38.8, 1.2), exit_cradle=(-56.0, -43.5, 1.2),
)
PLAYER_START = (-55.5, 20.0)

# ------------------------------------------------------------------ запись
os.makedirs(os.path.join(GAME, 'scenes'), exist_ok=True)
os.makedirs(os.path.join(GAME, 'scripts'), exist_ok=True)
S.node('Старт', 'Marker3D', '.', {'position': (PLAYER_START[0], 0.1, PLAYER_START[1])})
with open(os.path.join(GAME, 'scenes', 'mission1.tscn'), 'w', encoding='utf-8') as f: f.write(S.text())

def lua(v, ind=0):
    if v is None: return 'nil'
    if isinstance(v, bool): return 'true' if v else 'false'
    if isinstance(v, (int, float)): return repr(round(v, 3)) if isinstance(v, float) else str(v)
    if isinstance(v, str): return '"' + v.replace('"', '\\"') + '"'
    if isinstance(v, (list, tuple)): return '{' + ', '.join(lua(x) for x in v) + '}'
    if isinstance(v, dict): return '{' + ', '.join('%s = %s' % (k, lua(x)) for k, x in v.items()) + '}'
    raise ValueError(v)
out = ['-- создано tools/gen_level.py — не править вручную (правьте генератор и запустите его снова)', 'local D = {}']
out.append('D.rooms = {' + ', '.join('{id=%s, name=%s, x0=%d, z0=%d, x1=%d, z1=%d, zone=%s, h=%s}' % (lua(r[0]), lua(r[1]), r[2], r[3], r[4], r[5], lua(r[6]), lua(r[7])) for r in ROOMS) + '}')
out.append('D.nodes = {' + ', '.join('{%s, %s, %s}' % (lua(n[0]), lua(n[1]), lua(n[2])) for n in NODES) + '}')
adj = []
for i in range(len(NODES)):
    adj.append('{' + ', '.join('{%d, %s}' % (j + 1, lua(lk)) for j, lk in ADJ[i]) + '}')
out.append('D.adj = {' + ',\n'.join(adj) + '}')
out.append('D.doors = {' + ', '.join('%s = {x=%s, z=%s, w=%s, kind=%s, a=%d, b=%d, node=%s}' % (d[4], d[0], d[1], d[2], lua(d[3]), DOOR_NODE[d[4]][0] + 1, DOOR_NODE[d[4]][1] + 1, lua(DOOR_NODES.get(d[4]))) for d in DOORS) + '}')
out.append('D.door_nodes = ' + lua(DOOR_NODES))
out.append('D.spots = {')
for k, lst in SPOTS.items():
    out.append('  %s = {%s},' % (k, ', '.join('{%s, %s, %s, %s, %s}' % (lua(round(s[0], 2)), lua(round(s[1], 2)), lua(s[2]), lua(s[3]), lua(s[4])) for s in lst)))
out.append('}')
out.append('D.guards = ' + lua(GUARDS))
out.append('D.cameras = ' + lua([dict(x=c['pos'][0], y=c['pos'][1], z=c['pos'][2], yaw=c['yaw'], sweep=math.radians(c['sweep'])) for c in CAMERAS]))
out.append('D.interact = ' + lua({k: dict(x=v[0], z=v[1], r=v[2]) for k, v in INTERACT.items()}))
out.append('D.lasers = ' + lua([dict(x0=l[0], z0=l[1], x1=l[2], z1=l[3], y=l[4]) for l in LASERS]))
out.append('D.glass = ' + lua(GLASS_BODIES))
out.append('D.start = ' + lua(dict(x=PLAYER_START[0], z=PLAYER_START[1])))
out.append('D.stage = ' + lua(dict(x0=STAGE[0], z0=STAGE[1], x1=STAGE[2], z1=STAGE[3], h=STAGE_H)))
out.append('return D')
with open(os.path.join(GAME, 'scripts', 'level_data.lua'), 'w', encoding='utf-8') as f: f.write('\n'.join(out) + '\n')
print('стен:', WALL_COUNT, 'стеклянных:', len(GLASS_BODIES), 'ламп:', LIGHTS, 'строк сцены:', len(S.lines))
