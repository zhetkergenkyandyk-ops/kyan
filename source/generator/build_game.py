# Сборка игрового проекта: сцены машин, каталог (Lua), шоурум меню, сцена гонки, project.quanta
import os, math, sys, json, math, shutil
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from qscene import N, C, save, model

GEN = os.path.dirname(os.path.abspath(__file__))
GAME = os.environ.get('GAME', '/tmp/claude-0/s/276993531840/scratchpad/game')

# Машины: id, имя, класс, цена, мощность (л.с.), масса, привод, сцепление шин, прижим, макс. скорость (км/ч), окраска, описание
CARS = [
    dict(id='komar', src='komar', name='Комар 965', cls='D', price=0, hp=95, mass=780, drive='RWD', grip=1.5, down=0.4, vmax=168, paint=False,
         desc='Ржавая легенда двора: мотор сзади, характер — спереди. Начни с него.', sound='i4'),
    dict(id='scatto', src='punto', name='Scatto GT', cls='D', price=9000, hp=133, mass=1060, drive='FWD', grip=1.55, down=0.4, vmax=200, paint=True,
         desc='Горячий хэтчбек рубежа веков: лёгкий, цепкий, с турбиной и передним приводом.', sound='i4t', color=(0.55, 0.04, 0.03)),
    dict(id='trophy', src='trophy', name='Трофи 4x4', cls='D', price=18000, hp=285, mass=2000, drive='AWD', grip=1.65, down=0.2, vmax=178, paint=True,
         desc='Рамный внедорожник без дверей: полный привод, огромные шины и непробиваемая подвеска.', sound='v6', color=(0.1, 0.105, 0.11)),
    dict(id='ostwind30', src='e30', name='Ostwind 30', cls='C', price=35000, hp=238, mass=1200, drive='RWD', grip=1.75, down=0.5, vmax=241, paint=True,
         desc='Омологационный седан конца 80-х: короткий руль, высокие обороты и вечный занос.', sound='i4', color=(0.04, 0.13, 0.4)),
    dict(id='kaminari32', src='r32', name='Kaminari R', cls='C', price=48000, hp=280, mass=1430, drive='AWD', grip=1.8, down=0.5, vmax=250, paint=True,
         desc='Японская легенда начала 90-х: рядная шестёрка с двумя турбинами и умный полный привод.', sound='v6', color=(0.2, 0.21, 0.23)),
    dict(id='meridian', src='sedan', name='Meridian S', cls='C', price=62000, hp=300, mass=1650, drive='RWD', grip=1.75, down=0.5, vmax=250, paint=True,
         desc='Большой спортивный седан: тихий салон, мягкая подвеска и V6 под капотом.', sound='v6', color=(0.12, 0.14, 0.16)),
    dict(id='rotor7', src='fd', name='Rotor 7', cls='B', price=80000, hp=280, mass=1280, drive='RWD', grip=1.9, down=0.8, vmax=258, paint=True,
         desc='Лёгкое японское купе с роторным мотором и двумя турбинами, рождено для дрифта.', sound='i4t', color=(0.75, 0.52, 0.03)),
    dict(id='ostwind36', src='e36', name='Ostwind 36', cls='B', price=95000, hp=321, mass=1460, drive='RWD', grip=1.95, down=0.7, vmax=262, paint=True,
         desc='Купе 90-х с рядной шестёркой: широкие арки, кованые диски, стабильный и быстрый.', sound='v6', color=(0.6, 0.61, 0.62)),
    dict(id='kaminari34', src='r34', name='Kaminari GT-X', cls='B', price=105000, hp=330, mass=1560, drive='AWD', grip=2.0, down=0.8, vmax=270, paint=True,
         desc='Последнее поколение японского «Годзиллы»: полный привод, турбо-шестёрка и цифровая точность.', sound='v6', color=(0.05, 0.15, 0.45)),
    dict(id='ritter', src='p930', name='Ritter Turbo', cls='B', price=115000, hp=300, mass=1335, drive='RWD', grip=1.9, down=0.6, vmax=260, paint=True,
         desc='Классическое купе 70-х с мотором сзади и турбиной: широкие задние арки и коварный занос.', sound='v6', color=(0.5, 0.5, 0.48)),
    dict(id='aurora', src='coupe', name='Aurora RS', cls='B', price=135000, hp=420, mass=1450, drive='RWD', grip=2.05, down=1.0, vmax=285, paint=False,
         desc='Современное спорт-купе: аэрообвес, диффузор и V8 с переднего ряда.', sound='v8'),
    dict(id='kaze', src='kaze', name='Kaze GT300', cls='A', price=175000, hp=530, mass=1240, drive='RWD', grip=2.2, down=2.1, vmax=292, paint=True,
         desc='Кузовной гоночный GT с огромным антикрылом и турбо-шестёркой.', sound='i4t', color=(0.78, 0.78, 0.76)),
    dict(id='rosso59', src='f599', name='Rosso 59 GT', cls='A', price=240000, hp=670, mass=1605, drive='RWD', grip=2.2, down=1.3, vmax=335, paint=True,
         desc='Большой переднемоторный гран-туризмо с атмосферной V12: мощный, тяжёлый и удивительно точный.', sound='v8', color=(0.36, 0.37, 0.39)),
    dict(id='strada', src='gt', name='Strada GT', cls='A', price=260000, hp=620, mass=1420, drive='RWD', grip=2.25, down=1.9, vmax=318, paint=True,
         desc='Суперкар V8 с открытым верхом.', sound='v8', color=(0.42, 0.03, 0.03)),
    dict(id='vento', src='vento', name='Vento GT3', cls='A', price=310000, hp=585, mass=1250, drive='RWD', grip=2.4, down=2.4, vmax=300, paint=True,
         desc='Заводской болид класса GT3: каркас, антикрыло, диффузор и атмосферная десятка.', sound='v8', color=(0.62, 0.2, 0.03)),
    dict(id='goblin', src='goblin', name='Goblin V12', cls='S', price=340000, hp=760, mass=1350, drive='RWD', grip=2.3, down=1.7, vmax=340, paint=False,
         desc='Вымышленный суперкар с двенадцатью цилиндрами: агрессивные линии и чистая скорость.', sound='v8'),
    dict(id='rosso40', src='f40', name='Rosso 40', cls='A', price=220000, hp=478, mass=1100, drive='RWD', grip=2.2, down=1.4, vmax=324, paint=True,
         desc='Суперкар конца 80-х: кевларовый кузов, огромное крыло и два турбонаддува без поблажек.', sound='v8', color=(0.5, 0.02, 0.02)),
    dict(id='fulmine', src='fulmine', name='Fulmine Ibrida', cls='S', price=380000, hp=960, mass=1300, drive='RWD', grip=2.35, down=1.6, vmax=345, paint=True,
         desc='Гибридный гиперкар с открытым верхом: двенадцать цилиндров плюс электромотор.', sound='v8', color=(0.42, 0.03, 0.03)),
    dict(id='toro', src='cent', name='Toro 770', cls='S', price=400000, hp=770, mass=1520, drive='AWD', grip=2.35, down=1.8, vmax=350, paint=False,
         desc='Карбоновый гиперкар с атмосферным V12 и полным приводом — сделан тиражом в сорок штук.', sound='v8'),
    dict(id='formula', src='formula', name='Formula 89', cls='S', price=450000, hp=700, mass=640, drive='RWD', grip=2.7, down=3.2, vmax=330, paint=True,
         desc='Болид с открытыми колёсами: прижимная сила и бешеная тяга. Вершина гаража.', sound='v8', color=(0.5, 0.04, 0.03)),
]

CARS.sort(key=lambda c: ('DCBAS'.index(c['cls']), c['price']))   # в автосалоне — по классу и цене

# подвеска по типу машины: частота пружин (Гц), ход (м), амортизатор сжатие/отбой, стабилизаторы перед/зад, высота центра масс
SUSP = {
    'road':    dict(hz=1.75, rest=0.18, bump=0.32, reb=0.58, arb=(0.55, 0.30), com=-0.18),
    'sport':   dict(hz=2.1,  rest=0.15, bump=0.34, reb=0.62, arb=(0.65, 0.40), com=-0.20),
    'race':    dict(hz=2.9,  rest=0.11, bump=0.38, reb=0.68, arb=(0.80, 0.55), com=-0.22),
    'formula': dict(hz=3.6,  rest=0.07, bump=0.42, reb=0.72, arb=(0.90, 0.70), com=-0.12),
    'offroad': dict(hz=1.35, rest=0.30, bump=0.30, reb=0.55, arb=(0.35, 0.20), com=-0.30),
}
SUSP_KIND = {'komar': 'road', 'scatto': 'sport', 'trophy': 'offroad', 'ostwind30': 'sport', 'kaminari32': 'sport', 'rosso59': 'sport', 'meridian': 'road',
             'rotor7': 'sport', 'ostwind36': 'sport', 'kaminari34': 'sport', 'ritter': 'sport', 'aurora': 'sport', 'kaze': 'race', 'strada': 'sport',
             'vento': 'race', 'rosso40': 'race', 'goblin': 'race', 'fulmine': 'race', 'toro': 'race', 'formula': 'formula'}

def car_scene(c):
    src = os.path.join(GEN, 'cars', c['src']); dst = os.path.join(GAME, 'cars', c['id'])
    if os.path.exists(dst): shutil.rmtree(dst)
    shutil.copytree(src, dst)
    meta = json.load(open(os.path.join(dst, 'meta.json')))
    res = 'res://cars/%s/' % c['id']
    W = meta['wheels']; r = sum(w['radius'] for w in W.values()) / 4
    track = max(abs(w['pos'][0]) for w in W.values()) * 2
    L = meta['length']; H = meta['height']
    sp = SUSP[c.get('susp', SUSP_KIND.get(c['id'], 'sport'))]
    car = N('Car', 'VehicleBody3D', mass=float(c['mass']), center_of_mass=(0.0, sp['com'], 0.05), angular_damp=0.6, linear_damp=0.0, can_sleep=False,
            continuous_cd=True, friction=0.3, bounce=0.05, groups=['car'], script='res://scripts/car.lua')
    bottom = 0.16 + r * 0.25; top = H * 0.82
    car('Shape', 'CollisionShape3D', shape=0, size=(track + 0.15, top - bottom, L * 0.94), position=(0.0, (top + bottom) / 2, 0.0))
    car.add(model('Body', res + 'body.glb'))
    if os.path.exists(os.path.join(dst, 'paint.glb')):
        pp = dict(albedo_color=C(*c['color']), metallic=0.4, roughness=0.3, clearcoat=1.0) if c['paint'] else {}
        car.add(model('Paint', res + 'paint.glb', **pp))
    for k, w in W.items():
        trac = c['drive'] == 'AWD' or (c['drive'] == 'FWD' and k[0] == 'f') or (c['drive'] == 'RWD' and k[0] == 'r')
        # колесо в покое ниже на статическую просадку пружины: под весом машины оно встаёт ровно в арку, как в модели
        hz_k = sp['hz'] * (1.0 if k[0] == 'f' else 1.06); sag = 9.81 / (2 * math.pi * hz_k) ** 2
        wpos = (w['pos'][0], w['pos'][1] - sag, w['pos'][2])
        wn = car('W_' + k, 'VehicleWheel3D', position=wpos, wheel_radius=float(r), use_as_steering=k[0] == 'f', use_as_traction=trac,
                 suspension_rest_length=sp['rest'], suspension_hz=hz_k, suspension_damping=sp['bump'], suspension_damping_rebound=sp['reb'],
                 antiroll=sp['arb'][0 if k[0] == 'f' else 1], friction_slip=float(c['grip']) * (1.06 if k[0] == 'r' else 0.97), lateral_grip=1.0, rolling_resistance=0.015,
                 tire_peak_slip=float(c.get('peak', 8.0)), tire_load_sensitivity=0.16, roll_influence=0.42)
        wn.add(model('M', res + 'wheel_%s.glb' % k))
    car('Engine', 'AudioStreamPlayer3D', stream='res://audio/engine_%s.wav' % c['sound'], loop=True, autoplay=True, unit_size=5.0, max_distance=150.0, volume_db=-4.0)
    car('Skid', 'AudioStreamPlayer3D', stream='res://audio/skid.wav', loop=True, autoplay=True, unit_size=4.0, max_distance=80.0, volume_db=-80.0)
    car('Hit', 'AudioStreamPlayer3D', stream='res://audio/hit.wav', unit_size=5.0, max_distance=80.0, volume_db=-2.0)
    for s in (-1, 1):
        car('Head%d' % (s > 0), 'SpotLight3D', position=(s * track * 0.33, 0.62, -L / 2 + 0.25), rotation=(-0.06, 0.0, 0.0), light_energy=0.0,
            light_color=C(1.0, 0.95, 0.85), spot_range=70.0, spot_angle=28.0, spot_angle_attenuation=0.6, light_size=0.05, shadow_enabled=False)
    car('Smoke', 'GPUParticles3D', position=(0.0, 0.25, W['rl']['pos'][2]), emitting=False, amount=220, lifetime=1.3, emission_shape=2, emission_box=(track, 0.12, 0.3),
        direction=(0.0, 1.0, 0.4), spread=0.5, initial_velocity_min=0.6, initial_velocity_max=1.5, gravity=(0.0, 0.35, 0.0), damping=1.6, turbulence=0.8,
        turbulence_size=1.5, draw_mode=1, scale_start=0.3, scale_end=1.5, color_start=C(0.82, 0.82, 0.82, 0.2), color_end=C(0.8, 0.8, 0.8, 0.0), emission_energy=0.0)
    save(car, os.path.join(dst, 'car.tscn'))
    return dict(meta=meta, r=r, track=track)

def lua_val(v):
    if isinstance(v, bool): return 'true' if v else 'false'
    if isinstance(v, (int, float)): return repr(round(v, 4)) if isinstance(v, float) else str(v)
    if isinstance(v, str): return json.dumps(v, ensure_ascii=False)
    if isinstance(v, (list, tuple)): return '{' + ', '.join(lua_val(x) for x in v) + '}'
    if isinstance(v, dict): return '{' + ', '.join('%s = %s' % (k, lua_val(x)) for k, x in v.items()) + '}'
    raise ValueError(v)

def catalog(tracks):
    out = ['-- Каталог машин и трасс (создан build_game.py)', 'local C = {}', 'C.cars = {']
    for c in CARS:
        d = {k: c[k] for k in ('id', 'name', 'cls', 'price', 'hp', 'mass', 'drive', 'grip', 'down', 'vmax', 'paint', 'desc')}
        d['color'] = list(c.get('color', (1, 1, 1)))
        out.append('  ' + lua_val(d) + ',')
    out.append('}'); out.append('C.tracks = {')
    for t in tracks: out.append('  ' + lua_val(t) + ',')
    out.append('}')
    out.append('-- заводские автомобильные краски (альбедо sRGB): насыщенные, но не «игрушечные» — под лаком их делают глубокими отражения')
    out.append('C.paints = {{0.42, 0.03, 0.03}, {0.62, 0.2, 0.03}, {0.7, 0.52, 0.05}, {0.04, 0.16, 0.07}, {0.03, 0.08, 0.3}, {0.12, 0.28, 0.45},')
    out.append('            {0.2, 0.035, 0.06}, {0.012, 0.012, 0.014}, {0.1, 0.105, 0.11}, {0.5, 0.51, 0.52}, {0.78, 0.78, 0.76}, {0.3, 0.2, 0.1}}')
    out.append('-- соперники: как на дороге — больше чёрных, серых, белых и серебристых')
    out.append('C.bot_paints = {8, 8, 9, 9, 10, 10, 11, 11, 1, 1, 5, 5, 6, 4, 7, 2, 3, 12}')
    out.append('C.car_by_id = {}; for i, c in ipairs(C.cars) do C.car_by_id[c.id] = c; c.index = i end')
    out.append('C.track_by_id = {}; for i, t in ipairs(C.tracks) do C.track_by_id[t.id] = t; t.index = i end')
    out.append('return C')
    open(os.path.join(GAME, 'scripts', 'catalog.lua'), 'w', encoding='utf-8').write('\n'.join(out))

TRACK_META = {   # описание, время суток, сложность
    'alpine': ('Серпантин среди елей и снежных вершин.', 'День', 2), 'canyon': ('Скоростная дорога через красные столовые горы.', 'Закат', 1),
    'neon': ('Ночные улицы мегаполиса, мокрый асфальт, неон.', 'Ночь', 3), 'gp': ('Кольцевая трасса с трибунами и поребриками.', 'День', 2),
    'coast': ('Дорога вдоль моря, пляжи и скалы.', 'Утро', 1), 'autumn': ('Узкая дорога сквозь золотой лес, туман.', 'День', 3),
    'frozen': ('Скользкая трасса вокруг замёрзшего озера.', 'День', 3), 'port': ('Контейнерный терминал на закате.', 'Закат', 2),
    'pines': ('Горная дорога через густой сосновый лес, утренняя дымка.', 'Утро', 2),
    'dunes': ('Широкое шоссе среди песков: длинные дуги на огромной скорости.', 'Полдень', 1),
    'lakes': ('Холмы вокруг озера, вечернее солнце над водой.', 'Вечер', 2),
    'jungle': ('Узкая дорога сквозь тропический лес: пальмы, руины храма, влажная дымка и гребни-трамплины.', 'День', 3),
    'sf': ('Крутые улицы на холмах: прыжки с перекрёстков, викторианские дома, трамвайные рельсы и красный мост над заливом.', 'День', 3),
    'miami': ('Бульвар вдоль пляжа: пальмы, пастельные отели ар-деко и розовый закат над океаном.', 'Закат', 1)}

def tracks_info():
    res = []
    order = ['gp', 'coast', 'canyon', 'alpine', 'autumn', 'neon', 'frozen', 'port', 'pines', 'dunes', 'lakes', 'jungle', 'sf', 'miami']
    for tid in order:
        p = os.path.join(GAME, 'tracks', tid, 'info.json')
        if not os.path.exists(p): continue
        i = json.load(open(p)); m = json.load(open(os.path.join(GAME, 'tracks', tid, 'map.json')))
        d, tod, diff = TRACK_META[tid]
        res.append(dict(id=tid, name=i['name'], length=i['length'], desc=d, tod=tod, diff=diff, night=tid in ('neon', 'port'), map_lo=m['lo'], map_scale=m['scale'], map_off=m['off'], map_size=m['size']))
    return res

def showroom():
    """Шоурум для меню: тёмная студия, глянцевый пол, мягкий свет, поворотный стол"""
    root = N('Menu', 'Node3D', script='res://scripts/menu.lua')
    root('Env', 'WorldEnvironment', background_mode=2, sky_type=0, sky_top_color=C(0.03, 0.028, 0.026), sky_horizon_color=C(0.86, 0.88, 0.92),
         ground_horizon_color=C(0.06, 0.045, 0.035), ground_bottom_color=C(0.01, 0.009, 0.008), sky_curve=0.06, ambient_light_source=2, ambient_light_color=C(0.36, 0.3, 0.24),
         ambient_light_energy=0.55, tonemap_mode=4, tonemap_exposure=1.2, ssr_enabled=True, ssao_enabled=True, glow_enabled=True, glow_intensity=0.6, vignette=0.3, chromatic_aberration=0.0,
         ssil_enabled=True, gi_method=0, fog_enabled=False,
         contact_shadows=True, sharpen=0.5)
    # пол — полированный бетон гаража (текстура Poly Haven, без пережатия)
    root('Floor', 'MeshInstance3D', mesh=5, plane_size=(80.0, 80.0), albedo_texture='res://tex/m/concrete_albedo.webp', normal_texture='res://tex/m/concrete_normal.webp',
         uv1_scale=(10.0, 10.0, 1.0), normal_scale=0.12, albedo_color=C(0.3, 0.295, 0.29), roughness=0.45, metallic=0.0)
    # стенд: широкое основание, подиум со скошенной кромкой, тонкая светлая полоса по краю — спокойно, без пестроты
    root('Base', 'MeshInstance3D', mesh=4, top_radius=3.55, bottom_radius=3.7, height=0.14, position=(0.0, 0.07, 0.0), albedo_color=C(0.05, 0.05, 0.055), metallic=0.2, roughness=0.5)
    root('BaseLine', 'MeshInstance3D', mesh=7, inner_radius=3.55, outer_radius=3.59, position=(0.0, 0.142, 0.0), albedo_color=C(1, 1, 1), emission=C(0.85, 0.88, 0.95), emission_energy=0.6)
    root('Plinth', 'MeshInstance3D', mesh=4, top_radius=2.95, bottom_radius=3.12, height=0.2, position=(0.0, 0.24, 0.0), albedo_color=C(0.1, 0.1, 0.105), metallic=0.75, roughness=0.22)
    root('Disc', 'MeshInstance3D', mesh=4, top_radius=2.86, bottom_radius=2.86, height=0.02, position=(0.0, 0.35, 0.0), albedo_color=C(0.06, 0.06, 0.065), metallic=0.3, roughness=0.3)
    root('Ring', 'MeshInstance3D', mesh=7, inner_radius=2.87, outer_radius=2.93, position=(0.0, 0.345, 0.0), albedo_color=C(1, 1, 1), emission=C(1.0, 0.93, 0.82), emission_energy=1.1)
    root('Turntable', 'Node3D', position=(0.0, 0.36, 0.0))
    # контровой свет сзади-сверху: обрисовывает силуэт машины
    for s in (-1, 1):
        root('Rim%d' % (s > 0), 'SpotLight3D', position=(s * 4.5, 4.2, -6.5), rotation=(-0.55, s * -0.55 + 3.14159, 0.0), light_energy=26.0, light_color=C(0.85, 0.9, 1.0),
             spot_range=18.0, spot_angle=32.0, spot_angle_attenuation=0.8, light_size=0.4, shadow_enabled=False)
    # студийный свет: панели сверху и по бокам
    root('Key', 'RectLight3D', position=(0.0, 6.0, 0.0), rotation=(-1.5708, 0.0, 0.0), area_width=6.0, area_height=3.0, light_energy=17.0, light_color=C(1.0, 0.92, 0.8), area_range=20.0, shadow_enabled=True)
    root('KeyPanel', 'MeshInstance3D', mesh=1, size=(6.0, 0.05, 3.0), position=(0.0, 6.05, 0.0), albedo_color=C(1, 1, 1), emission=C(1.0, 0.95, 0.88), emission_energy=1.4, cast_shadow=False)
    for s in (-1, 1):
        root('Side%d' % (s > 0), 'RectLight3D', position=(s * 7.0, 2.2, 0.0), rotation=(0.0, s * 1.5708, 0.0), area_width=5.0, area_height=1.2, light_energy=6.0,
             light_color=C(0.8, 0.86, 1.0) if s < 0 else C(1.0, 0.86, 0.7), area_range=16.0)
        if s < 0: continue   # левая панель попадала в кадр за названием машины — свет остаётся, светящейся пластины нет
        root('SidePanel%d' % (s > 0), 'MeshInstance3D', mesh=1, size=(0.05, 1.2, 5.0), position=(s * 7.05, 2.2, 0.0), albedo_color=C(1, 1, 1),
             emission=C(0.8, 0.86, 1.0) if s < 0 else C(1.0, 0.86, 0.7), emission_energy=0.45, cast_shadow=False)
    # заполняющий свет со стороны камеры: перед и бока машины не тонут в черноте
    root('Fill', 'RectLight3D', position=(7.5, 3.2, 8.5), rotation=(-0.3, 0.72, 0.0), area_width=4.0, area_height=2.0, light_energy=5.0, light_color=C(1.0, 0.95, 0.9), area_range=22.0)
    for k in range(1, 7):   # светящиеся полосы на дальней стене
        x = (k - 3) * 3.0
        root('Strip%d' % k, 'MeshInstance3D', mesh=1, size=(0.06, 5.0, 0.06), position=(x, 2.5, -14.0), albedo_color=C(1, 1, 1), emission=C(0.92, 0.94, 1.0), emission_energy=1.6 if k % 3 else 2.4)
    # потолок: небо окружения — это «софтбоксы» для отражений в лаке, а видно его не должно быть
    root('Ceiling', 'MeshInstance3D', mesh=1, size=(80.0, 0.2, 80.0), position=(0.0, 9.5, 0.0), albedo_color=C(0.02, 0.02, 0.022), roughness=0.9, cast_shadow=False)
    # дальняя стена гаража: панели из профнастила (текстура контейнера), бетонный цоколь, светящийся логотип
    root('Wall', 'MeshInstance3D', mesh=1, size=(44.0, 12.0, 0.4), position=(0.0, 6.0, -14.4), albedo_texture='res://tex/m/container3_albedo.webp',
         normal_texture='res://tex/m/container3_normal.webp', uv1_triplanar=True, uv1_scale=(0.16, 0.16, 0.16), albedo_color=C(0.62, 0.65, 0.7), roughness=0.6, metallic=0.0)
    root('WallBase', 'MeshInstance3D', mesh=1, size=(44.0, 1.2, 0.6), position=(0.0, 0.6, -14.1), albedo_texture='res://tex/m/concrete_albedo.webp', uv1_triplanar=True,
         uv1_scale=(0.3, 0.3, 0.3), albedo_color=C(0.5, 0.5, 0.5), roughness=0.8)
    root('Logo', 'MeshInstance3D', mesh=8, plane_size=(7.6, 2.34), position=(-12.4, 4.1, -14.15), albedo_texture='res://tex/logo.png', transparency=1, shading_mode=0, cast_shadow=False)
    root('LogoLight', 'RectLight3D', position=(-12.4, 4.1, -13.2), rotation=(0.0, 0.0, 0.0), area_width=7.0, area_height=2.0, light_energy=3.0, light_color=C(1.0, 0.6, 0.25), area_range=9.0)
    for k in range(5):   # промышленные лампы под потолком над гаражом
        x = -18.0 + k * 6.0
        root('Lamp%d' % k, 'MeshInstance3D', mesh=1, size=(2.4, 0.08, 0.3), position=(x, 7.6, -8.0), albedo_color=C(1, 1, 1), emission=C(1.0, 0.92, 0.78), emission_energy=2.2, cast_shadow=False)
        root('LampL%d' % k, 'OmniLight3D', position=(x, 7.2, -8.0), light_energy=16.0, light_color=C(1.0, 0.86, 0.68), omni_range=14.0, shadow_enabled=False)
    root('LampW', 'OmniLight3D', position=(-17.0, 6.0, 2.0), light_energy=16.0, light_color=C(1.0, 0.86, 0.68), omni_range=14.0, shadow_enabled=False)
    # гараж: стопки покрышек, бочки, ящики, бетонные блоки, электрошкаф, конусы — как в настоящей мастерской
    def prop(nm, mid, pos, rot=0.0, sc=1.0, flat=False):
        r = (1.5708, rot, 0.0) if flat else (0.0, rot, 0.0)
        root(nm, 'MeshInstance3D', mesh=9, mesh_file='res://models/%s.glb' % mid, position=pos, rotation=r, scale=(sc, sc, sc))
    for si, (x, z, n) in enumerate(((-13.5, -12.6, 6), (-12.6, -12.9, 4), (-14.4, -11.9, 5), (-3.2, -13.2, 5), (-2.4, -12.4, 3))):
        for h in range(n): prop('Tyre%d_%d' % (si, h), 'old_tyre', (x, 0.105 + h * 0.2, z), rot=h * 0.7, sc=1.3, flat=True)
    for i, (x, z, m) in enumerate(((-17.6, -12.9, 'Barrel_01'), (-16.9, -13.0, 'Barrel_02'), (-17.3, -12.2, 'barrel_03'), (-6.2, -13.1, 'Barrel_01'))):
        prop('Barrel%d' % i, m, (x, 0.0, z), rot=i * 1.3, sc=1.15)
    for i, (x, z, y) in enumerate(((-8.8, -13.0, 0.0), (-8.0, -13.1, 0.0), (-8.4, -13.0, 0.56))):
        prop('Crate%d' % i, 'wooden_crate_01', (x, y, z), rot=0.1 * i, sc=1.6)
    prop('Box0', 'cardboard_box_01', (-7.0, 0.0, -12.4), rot=0.4, sc=1.8); prop('Box1', 'cardboard_box_01', (-7.1, 0.62, -12.5), rot=0.9, sc=1.6)
    for i, x in enumerate((-21.0, -19.4)): prop('Jersey%d' % i, 'concrete_road_barrier', (x, 0.0, -11.0 + i * 0.1), rot=1.5708, sc=1.0)
    prop('Utility', 'utility_box_01', (-10.4, 0.0, -13.8), rot=0.0, sc=1.2)
    prop('Propane', 'propane_tank', (-9.6, 0.0, -13.6), rot=0.3, sc=1.2)
    prop('Cont', 'industrial_pastic_container', (-15.8, 0.0, -13.2), rot=0.2, sc=1.6)
    for i, (x, z) in enumerate(((-4.6, -9.6), (-5.4, -10.4), (-3.8, -10.8))): prop('Cone%d' % i, 'cone', (x, 0.0, z), rot=i, sc=1.0)
    # места для машин по бокам (машины ставит меню: соседи по автосалону)
    root('Bay0', 'Node3D', position=(-7.0, 0.0, -1.6), rotation=(0.0, -2.2, 0.0))
    root('Bay1', 'Node3D', position=(-3.0, 0.0, -8.6), rotation=(0.0, 2.6, 0.0))
    for i, (x, z) in enumerate(((-7.0, -1.6), (-3.0, -8.6))):
        root('BaySpot%d' % i, 'SpotLight3D', position=(x, 6.5, z), rotation=(-1.5708, 0.0, 0.0), light_energy=14.0, light_color=C(1.0, 0.9, 0.78),
             spot_range=10.0, spot_angle=38.0, spot_angle_attenuation=0.9, light_size=0.3, shadow_enabled=True)
    # боковые и задняя стены: без них сбоку видно светлый горизонт неба — он слепил за интерфейсом
    for nm, pos, sz in (('WallL', (-22.0, 6.0, 0.0), (0.4, 12.0, 60.0)), ('WallR', (22.0, 6.0, 0.0), (0.4, 12.0, 60.0)), ('WallB', (0.0, 6.0, 24.0), (60.0, 12.0, 0.4))):
        if nm == 'WallL': root(nm, 'MeshInstance3D', mesh=1, size=sz, position=pos, albedo_texture='res://tex/m/container3_albedo.webp', normal_texture='res://tex/m/container3_normal.webp',
                               uv1_triplanar=True, uv1_scale=(0.16, 0.16, 0.16), albedo_color=C(0.62, 0.65, 0.7), roughness=0.6)   # в кадре слева — та же обшивка, что сзади
        else: root(nm, 'MeshInstance3D', mesh=1, size=sz, position=pos, albedo_color=C(0.035, 0.035, 0.04), roughness=0.6)
    root('Cam', 'Camera3D', current=True, position=(5.2, 1.6, 6.2), fov=40.0, far=200.0)
    root('Music', 'AudioStreamPlayer', stream='res://audio/menu_music.wav', loop=True, autoplay=True, volume_db=-8.0)
    root('Click', 'AudioStreamPlayer', stream='res://audio/click.wav', volume_db=-6.0)
    root('Cash', 'AudioStreamPlayer', stream='res://audio/cash.wav', volume_db=-4.0)
    save(root, os.path.join(GAME, 'scenes', 'menu.tscn'))

def race_scene():
    root = N('Race', 'Node3D', script='res://scripts/race.lua')
    root('Cam', 'Camera3D', current=True, fov=68.0, near=0.1, far=12000.0, script='res://scripts/chase_cam.lua')
    root('Beep', 'AudioStreamPlayer', stream='res://audio/beep.wav', volume_db=-4.0)
    root('BeepGo', 'AudioStreamPlayer', stream='res://audio/beep_go.wav', volume_db=-2.0)
    root('Music', 'AudioStreamPlayer', stream='res://audio/race_music.wav', loop=True, autoplay=False, volume_db=-14.0)
    save(root, os.path.join(GAME, 'scenes', 'race.tscn'))

PROJECT = '''; Veloxa Racing — гоночная игра

[application]
config/name = "Veloxa Racing"
run/main_scene = "res://scenes/menu.tscn"

[display]
window/width = 1920
window/height = 1080
window/fullscreen = false
window/frame_limit = -1
debug/poly_counter = false

[time]
time_scale = 1.0
max_frame_delta = 0.1

[physics]
gravity = 9.8
gravity_direction = Vector3(0.0, -1.0, 0.0)
interpolation = true
ticks_per_second = 120
max_steps_per_frame = 8
solver/substeps = 4
solver/iterations = 1
solver/relax_iterations = 1
solver/contact_hz = 30.0
solver/contact_damping = 10.0
solver/max_push_velocity = 3.0
solver/restitution_threshold = 1.0
solver/speculative_margin = 0.02
solver/joint_hz = 60.0
solver/joint_damping = 2.0
solver/joint_warm_start = true
solver/max_linear_velocity = 1000.0
sleep/enabled = true
sleep/time = 0.5
sleep/linear_threshold = 0.06
sleep/angular_threshold = 0.08

[rendering]
clear_color = Color(0.02, 0.02, 0.03, 1.0)
render_scale = 1.0
quality = 3

[autoload]
G = "res://scripts/global.lua"

[input]
ui_accept = ["Enter", "KpEnter", "Pad A"]
ui_cancel = ["Escape", "Pad B"]
ui_left = ["Left", "Pad Left"]
ui_right = ["Right", "Pad Right"]
ui_up = ["Up", "Pad Up"]
ui_down = ["Down", "Pad Down"]
accelerate = ["W", "Up", "Pad RT"]
brake = ["S", "Down", "Pad LT"]
steer_left = ["A", "Left", "Pad LX-"]
steer_right = ["D", "Right", "Pad LX+"]
handbrake = ["Space", "Pad A"]
camera = ["C", "Pad Y"]
free_cam = ["F", "Pad RStick"]
cam_left = ["J", "Pad RX-"]
cam_right = ["L", "Pad RX+"]
cam_up = ["I", "Pad RY-"]
cam_down = ["K", "Pad RY+"]
look_back = ["Q", "Pad RB"]
reset = ["R", "Pad X"]
pause = ["Escape", "Pad Start"]
'''

if __name__ == '__main__':
    os.makedirs(os.path.join(GAME, 'scenes'), exist_ok=True); os.makedirs(os.path.join(GAME, 'scripts'), exist_ok=True)
    for c in CARS: info = car_scene(c); print(c['id'], 'r=%.3f track=%.2f' % (info['r'], info['track']))
    catalog(tracks_info()); showroom(); race_scene()
    if '--project' in sys.argv: open(os.path.join(GAME, 'project.quanta'), 'w', encoding='utf-8').write(PROJECT)
    print('ok')
