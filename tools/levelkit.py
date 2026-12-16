"""Набор для сборки уровней Quanta (.tscn) из кода: дома с проёмами, окопы, мешки с песком,
техника, бойцы, игрок с оружием и интерфейс нагрудной камеры."""
import math, random

PI = math.pi


def fmt(v):
    if isinstance(v, bool): return 'true' if v else 'false'
    if isinstance(v, int): return str(v)
    if isinstance(v, float): return repr(round(v, 5))
    if isinstance(v, str): return '"' + v.replace('\\', '\\\\').replace('"', '\\"').replace('\n', '\\n') + '"'
    if isinstance(v, V3): return 'Vector3(%s, %s, %s)' % (fmt(float(v.x)), fmt(float(v.y)), fmt(float(v.z)))
    if isinstance(v, V2): return 'Vector2(%s, %s)' % (fmt(float(v.x)), fmt(float(v.y)))
    if isinstance(v, Col): return 'Color(%s, %s, %s, %s)' % tuple(fmt(float(c)) for c in (v.r, v.g, v.b, v.a))
    if isinstance(v, list): return '[' + ', '.join(fmt(x) for x in v) + ']'
    raise TypeError(v)


class V3:
    def __init__(s, x=0, y=0, z=0): s.x, s.y, s.z = x, y, z
    def __add__(s, o): return V3(s.x + o.x, s.y + o.y, s.z + o.z)
    def __sub__(s, o): return V3(s.x - o.x, s.y - o.y, s.z - o.z)
    def __mul__(s, k): return V3(s.x * k, s.y * k, s.z * k)
    def len(s): return math.sqrt(s.x * s.x + s.y * s.y + s.z * s.z)
    def norm(s): l = s.len() or 1; return V3(s.x / l, s.y / l, s.z / l)


class V2:
    def __init__(s, x=0, y=0): s.x, s.y = x, y


class Col:
    def __init__(s, r, g, b, a=1.0): s.r, s.g, s.b, s.a = r, g, b, a


def v(x, y=None, z=None):
    if y is None: return x if isinstance(x, V3) else V3(*x)
    return V3(x, y, z)


def rot_y(p, a):
    c, s = math.cos(a), math.sin(a)
    return V3(c * p.x + s * p.z, p.y, -s * p.x + c * p.z)


def euler_from_y(d):
    """Поворот (YXZ), переводящий ось +Y объекта в направление d."""
    d = d.norm()
    p = math.acos(max(-1, min(1, d.y)))
    y = math.atan2(d.x, d.z)
    return V3(p, y, 0)


# ---------------- материалы ----------------
def mat(tex=None, tile=1.0, color=None, rough=0.9, metal=0.0, nscale=1.0, **extra):
    """tile — метров на один повтор текстуры (трипланарно, в мировых осях)."""
    m = {}
    if tex:
        m.update(albedo_texture='res://tex/%s.png' % tex, normal_texture='res://tex/%s_n.png' % tex,
                 uv1_triplanar=True, uv1_scale=V3(1 / tile, 1 / tile, 1 / tile), normal_scale=float(nscale))
    if color: m['albedo_color'] = Col(*color)
    m['roughness'] = float(rough); m['metallic'] = float(metal)
    m.update(extra)
    return m


M = {
    'concrete': mat('concrete', 2.0), 'plaster': mat('plaster', 2.5), 'brick': mat('brick', 2.2),
    'planks': mat('planks', 1.6, rough=.85), 'mud': mat('mud', 3.0), 'rust': mat('rust', 1.5, rough=.75, metal=.3),
    'roof': mat('roof', 2.0, rough=.6, metal=.4), 'burlap': mat('burlap', .6), 'asphalt': mat('asphalt', 4.0),
    'wallpaper': mat('wallpaper', 1.5), 'canvas': mat('canvas', .8), 'canvas_dark': mat('canvas', .8, color=(.55, .55, .6)),
    'wood_dark': mat('planks', 1.6, color=(.55, .45, .4)), 'metal_dark': mat(color=(.05, .05, .055), rough=.45, metal=.75),
    'tire': mat(color=(.03, .03, .03), rough=.95), 'glass': {'albedo_color': Col(.35, .4, .4, .35), 'transparency': 2, 'roughness': .05},
    'paint_green': mat('rust', 2.0, color=(.55, .65, .5), rough=.7, metal=.3), 'soot': mat('concrete', 2.0, color=(.12, .11, .1)),
    'ground_dark': mat('mud', 3.0, color=(.7, .7, .7)), 'white_paint': mat('plaster', 2.0, color=(1.1, 1.1, 1.05)),
}


MESH = {'BoxMesh': 1, 'SphereMesh': 2, 'CapsuleMesh': 3, 'CylinderMesh': 4, 'PlaneMesh': 5, 'PrismMesh': 6, 'TorusMesh': 7,
        'QuadMesh': 8, 'StairsMesh': 11, 'TubeMesh': 12, 'ArchMesh': 13, 'HemisphereMesh': 14}


class Scene:
    def __init__(s, root_name='Сцена', script=None):
        s.nodes = []; s.names = {}
        s.root = root_name
        props = {'script': script} if script else {}
        s.nodes.append((root_name, 'Node3D', None, props))
        s.counter = 0

    def add(s, typ, name, parent='.', **props):
        if isinstance(props.get('mesh'), str): props['mesh'] = MESH[props['mesh']]
        if props.get('mesh') in (2, 3, 4, 14) and 'radial_segments' not in props:
            props['radial_segments'] = 16; props['rings'] = 8
        if props.get('mesh') in (5, 8) and 'size' in props:
            sz = props.pop('size'); props['plane_size'] = V2(sz.x, sz.y)
        key = (parent, name)
        if key in s.names:
            s.names[key] += 1; name = '%s%d' % (name, s.names[key])
        else: s.names[key] = 0
        s.nodes.append((name, typ, parent, props))
        return name if parent == '.' else parent + '/' + name

    def save(s, path):
        out = ['[quanta_scene format=1]', '']
        for name, typ, parent, props in s.nodes:
            if parent is None: out.append('[node name="%s" type="%s"]' % (name, typ))
            else: out.append('[node name="%s" type="%s" parent="%s"]' % (name, typ, parent))
            for k, val in props.items():
                if val is None: continue
                out.append('%s = %s' % (k, fmt(val)))
            out.append('')
        open(path, 'w', encoding='utf-8').write('\n'.join(out))
        print('  %s — %d объектов' % (path, len(s.nodes)))

    # ---------- геометрия ----------
    def mesh(s, parent, pos, size, m, rot=V3(), name='Сетка', shape='BoxMesh', shadow=True, **kw):
        props = dict(mesh=shape, position=v(pos), rotation=v(rot))
        if shape in ('BoxMesh', 'PrismMesh', 'QuadMesh', 'PlaneMesh'): props['size'] = v(size)
        props.update(m); props.update(kw)
        if not shadow: props['cast_shadow'] = False
        return s.add('MeshInstance3D', name, parent, **props)

    def box(s, pos, size, m, rot=V3(), parent='.', collide=True, name='Блок', groups=None, script=None, shadow=True, **extra):
        pos, size, rot = v(pos), v(size), v(rot)
        if not collide:
            return s.mesh(parent, pos, size, m, rot, name, shadow=shadow)
        b = s.add('StaticBody3D', name, parent, position=pos, rotation=rot, groups=groups, script=script, **extra)
        s.mesh(b, V3(), size, m, shadow=shadow)
        s.add('CollisionShape3D', 'Форма', b, size=size)
        return b

    def cyl(s, pos, r, h, m, rot=V3(), parent='.', collide=True, name='Цилиндр', groups=None, segs=20):
        pos, rot = v(pos), v(rot)
        if not collide:
            return s.add('MeshInstance3D', name, parent, mesh='CylinderMesh', top_radius=float(r), bottom_radius=float(r), height=float(h),
                         radial_segments=segs, position=pos, rotation=rot, **m)
        b = s.add('StaticBody3D', name, parent, position=pos, rotation=rot, groups=groups)
        s.add('MeshInstance3D', 'Сетка', b, mesh='CylinderMesh', top_radius=float(r), bottom_radius=float(r), height=float(h), radial_segments=segs, **m)
        s.add('CollisionShape3D', 'Форма', b, shape=3, radius=float(r), height=float(h))
        return b

    def limb(s, parent, a, b, r, m, name='Рука'):
        a, b = v(a), v(b); d = b - a
        return s.add('MeshInstance3D', name, parent, mesh='CapsuleMesh', radius=float(r), height=float(d.len() + 2 * r),
                     position=(a + b) * .5, rotation=euler_from_y(d), **m)

    def rock(s, pos, size, seed=1, m=None, parent='.', collide=False, rot=V3()):
        props = dict(mesh=10, rock_seed=seed, rock_detail=4, position=v(pos), scale=v(size), rotation=v(rot))
        props.update(m or mat('concrete', 2.0, color=(.6, .58, .55)))
        if collide:
            b = s.add('StaticBody3D', 'Камень', parent, position=v(pos), rotation=v(rot))
            props['position'] = V3(); s.add('MeshInstance3D', 'Сетка', b, **props)
            s.add('CollisionShape3D', 'Форма', b, shape=1, radius=float(min(size.x, size.z) * .45) if isinstance(size, V3) else .5, position=V3())
            return b
        return s.add('MeshInstance3D', 'Камень', parent, **props)

    # ---------- окружение ----------
    def environment(s, preset='dawn'):
        P = dict(background_mode=2, sky_type=1, turbidity=3.0, tonemap_mode=4, tonemap_exposure=1.0, auto_exposure=True,
                 ssao_enabled=True, ssao_intensity=1.4, ssr_enabled=True, glow_enabled=True, glow_intensity=.8,
                 fog_enabled=True, fog_density=.012, fog_light_color=Col(.62, .64, .66), fog_sun_scatter=.4, fog_height=4.0, fog_height_density=.25,
                 volumetric_fog_enabled=True, volumetric_fog_density=.018, volumetric_fog_anisotropy=.6, volumetric_fog_length=90.0, volumetric_fog_intensity=1.0,
                 adjustment_enabled=True, adjustment_brightness=1.0, adjustment_contrast=1.08, adjustment_saturation=.78,
                 vignette=.75, chromatic_aberration=.55, film_grain=.32, motion_blur=.55, sharpen=.55, contact_shadows=True,
                 ssil_enabled=True, clouds_enabled=True, clouds_coverage=.62, clouds_density=.6, clouds_shadows=True,
                 wind_strength=.6, ray_tracing=2)
        if preset == 'night':
            P.update(fog_density=.02, fog_light_color=Col(.2, .22, .28), volumetric_fog_density=.03, clouds_coverage=.85, tonemap_exposure=1.4)
        if preset == 'grey':
            P.update(fog_density=.016, clouds_coverage=.92, clouds_density=.8, adjustment_saturation=.7, fog_light_color=Col(.55, .57, .6))
        if preset == 'smoke':
            P.update(fog_density=.02, fog_light_color=Col(.6, .52, .44), clouds_coverage=.8, volumetric_fog_density=.03, adjustment_saturation=.72)
        if preset == 'menu':
            P.update(motion_blur=0.0, chromatic_aberration=.35, film_grain=.25)
        s.add('WorldEnvironment', 'Окружение', **P)

    def sun(s, elev_deg=8, az_deg=-40, energy=2.2, color=(1, .82, .62)):
        s.add('DirectionalLight3D', 'Солнце', rotation=V3(-math.radians(elev_deg), math.radians(az_deg), 0),
              light_energy=float(energy), light_color=Col(*color), shadow_enabled=True, shadow_soft=True, shadow_virtual=True,
              directional_shadow_max_distance=160.0)

    def terrain(s, size=512, gen=5, height=2.0, seed=7):
        s.add('Terrain3D', 'Земля', generator=gen, size=float(size), resolution=513, height=float(height), seed=seed, collision=True,
              layer1_tint=Col(.62, .58, .42), layer1_roughness=.95, layer2_tint=Col(.5, .45, .38), layer3_tint=Col(.55, .48, .38),
              layer4_tint=Col(.6, .58, .5), normal_strength=1.2)

    def grass(s, pos, size, density=40, dry=.55, h=.45, lod=55, seed=1):
        s.add('Grass3D', 'Трава', position=v(pos), size=V2(*size), density=float(density), lod_distance=float(lod), blade_height=float(h),
              dry_amount=float(dry), color_base=Col(.22, .26, .12), color_tip=Col(.5, .52, .28), dry_color=Col(.62, .55, .36), flowers=0.0, seed=seed)

    def trees(s, pos, count, radius, kind=2, season=1, height=13, seed=1, density=.35):
        s.add('Tree3D', 'Деревья', position=v(pos), tree_type=kind, season=season, count=count, area_radius=float(radius), height=float(height),
              seed=seed, leaf_density=float(density), size_random=.35)

    def tree_line(s, a, b, step=7, width=4, kind=2, season=1, seed=1, density=.35, height=13):
        a, b = v(a), v(b); d = b - a; n = max(1, int(d.len() / step))
        r = random.Random(seed)
        for i in range(n + 1):
            p = a + d * (i / n) + V3(r.uniform(-width, width), 0, r.uniform(-width, width))
            s.add('Tree3D', 'Дерево', position=p, tree_type=kind if r.random() > .25 else r.choice([0, 1, 2]), season=season, count=1,
                  seed=r.randint(1, 9999), height=float(height * r.uniform(.7, 1.15)), leaf_density=float(density * r.uniform(.6, 1.2)))

    # ---------- постройки ----------
    def wall(s, parent, a, b, h, thick, m, openings=(), base_y=0.0, name='Стена', inner=None):
        """Стена от a до b (в плане, XZ) с проёмами: [(от_начала, ширина, низ, верх)]."""
        a, b = v(a), v(b); d = b - a; L = d.len(); u = d.norm()
        yaw = math.atan2(-u.z, u.x)
        ops = sorted(openings)
        segs = []; x = 0.0
        for (o, w, lo, hi) in ops:
            if o > x: segs.append((x, o, 0, h))
            if lo > 0: segs.append((o, o + w, 0, lo))
            if hi < h: segs.append((o, o + w, hi, h))
            x = o + w
        if x < L: segs.append((x, L, 0, h))
        for (x0, x1, y0, y1) in segs:
            if x1 - x0 < .01 or y1 - y0 < .01: continue
            c = a + u * ((x0 + x1) / 2)
            s.box(V3(c.x, base_y + (y0 + y1) / 2, c.z), V3(x1 - x0, y1 - y0, thick), m, V3(0, yaw, 0), parent, name=name)
            if inner:   # внутренняя отделка (обои) тонкой плёнкой
                nrm = V3(-u.z, 0, u.x)
                ci = c + nrm * (thick / 2 + .006)
                s.mesh(parent, V3(ci.x, base_y + (y0 + y1) / 2, ci.z), V3(x1 - x0, y1 - y0, .01), inner, V3(0, yaw, 0), 'Отделка')

    def house(s, pos, w, d, yaw=0.0, h=2.8, mat_out='plaster', mat_in='wallpaper', doors=None, windows=None, roof=True, ruined=0.0,
              interior=True, seed=1, name='Дом', glass=False, groups=None):
        """Одноэтажный дом. doors/windows — {'s': [смещения], 'n': ..., 'e': ..., 'w': ...} по сторонам (юг = +Z)."""
        r = random.Random(seed)
        p = s.add('Node3D', name, position=v(pos), rotation=V3(0, yaw, 0), groups=groups)
        t = .25
        doors = doors or {'s': [w / 2 - .5]}
        windows = windows or {'s': [.8, w - 2.0], 'n': [w / 2 - .6], 'e': [d / 2 - .6], 'w': [d / 2 - .6]}
        sides = {'s': (V3(-w / 2, 0, d / 2), V3(w / 2, 0, d / 2)), 'n': (V3(w / 2, 0, -d / 2), V3(-w / 2, 0, -d / 2)),
                 'e': (V3(w / 2, 0, d / 2), V3(w / 2, 0, -d / 2)), 'w': (V3(-w / 2, 0, -d / 2), V3(-w / 2, 0, d / 2))}
        inner = M.get(mat_in) if interior else None
        for k, (a, b) in sides.items():
            ops = [(o, 1.0, 0, 2.1) for o in doors.get(k, [])] + [(o, 1.2, .9, 2.0) for o in windows.get(k, [])]
            hh = h
            if ruined > 0 and r.random() < ruined:   # обрушенный угол стены
                ln = (b - a).len(); cut = r.uniform(.3, .7) * ln
                s.wall(p, a, a + (b - a).norm() * cut, h, t, M[mat_out], [o for o in ops if o[0] + o[1] <= cut], inner=inner)
                s.wall(p, a + (b - a).norm() * cut, b, h * r.uniform(.3, .6), t, M[mat_out],
                       [(o[0] - cut, o[1], o[2], min(o[3], h * .3)) for o in ops if o[0] >= cut and o[2] < h * .3], inner=inner)
                for i in range(4):
                    s.rock(V3(r.uniform(-w / 2, w / 2), .15, r.uniform(-d / 2, d / 2)) if False else a + (b - a).norm() * (cut + r.uniform(0, 2)) + V3(r.uniform(-1, 1), .2, r.uniform(-1, 1)),
                           V3(r.uniform(.4, .9), r.uniform(.25, .5), r.uniform(.4, .9)), r.randint(1, 999), M[mat_out], p)
            else:
                s.wall(p, a, b, hh, t, M[mat_out], ops, inner=inner)
            if glass:
                for o in windows.get(k, []):
                    u = (b - a).norm(); c = a + u * (o + .6)
                    s.box(V3(c.x, 1.45, c.z), V3(1.2, 1.1, .02), M['glass'], V3(0, math.atan2(-u.z, u.x), 0), p, collide=False, name='Стекло')
        # фундамент и пол
        s.box(V3(0, -.15, 0), V3(w + .5, .5, d + .5), M['concrete'], parent=p, name='Фундамент')
        s.box(V3(0, .11, 0), V3(w - .5, .04, d - .5), M['planks'], parent=p, name='Пол', groups=['wood'])
        if roof:
            if ruined < .5:
                s.box(V3(0, h + .05, 0), V3(w, .12, d), M['planks'], parent=p, name='Потолок')
                ang = .55; rh = (d / 2 + .4) / math.cos(ang)
                for sg in (-1, 1):
                    s.box(V3(0, h + .2 + math.tan(ang) * (d / 4 + .2), sg * (d / 4 + .2)), V3(w + .8, .06, rh), M['roof'], V3(sg * ang, 0, 0), p, name='Скат', collide=False)
                # фронтоны
                for sx in (-1, 1):
                    s.add('MeshInstance3D', 'Фронтон', p, mesh='PrismMesh', size=V3(d, math.tan(ang) * d / 2, .2),
                          position=V3(sx * (w / 2 - .1), h + math.tan(ang) * d / 4 + .1, 0), rotation=V3(0, PI / 2, 0), **M[mat_out])
            else:
                # обгоревшие балки
                for i in range(3):
                    s.box(V3(r.uniform(-w / 3, w / 3), h - .1, r.uniform(-d / 3, d / 3)), V3(w * .9, .16, .16), M['soot'], V3(0, r.uniform(-.3, .3), r.uniform(-.15, .15)), p, collide=False, name='Балка')
        if interior:
            s.furnish(p, w, d, h, r)
        return p

    def furnish(s, p, w, d, h, r):
        """Мебель: стол, стулья, шкаф, кровать — простые формы с текстурами."""
        tx, tz = r.uniform(-w / 4, w / 4), r.uniform(-d / 4, d / 4)
        s.box(V3(tx, .85, tz), V3(1.3, .06, .8), M['wood_dark'], V3(0, r.uniform(-.3, .3), 0), p, name='Стол')
        for (ox, oz) in ((-.55, -.3), (.55, .3), (-.55, .3), (.55, -.3)):
            s.box(V3(tx + ox, .43, tz + oz), V3(.06, .8, .06), M['wood_dark'], parent=p, collide=False, name='Ножка')
        if r.random() < .7:   # опрокинутый стул
            s.box(V3(tx + 1.0, .25, tz + .2), V3(.45, .05, .45), M['wood_dark'], V3(1.3, r.uniform(0, 3), 0), p, name='Стул')
        s.box(V3(w / 2 - .5, 1.0, -d / 2 + .7), V3(.55, 2.0, 1.1), M['wood_dark'], parent=p, name='Шкаф')
        s.box(V3(-w / 2 + 1.1, .35, -d / 2 + .8), V3(1.9, .45, .95), M['canvas_dark'], parent=p, name='Кровать')
        for i in range(r.randint(2, 5)):   # мусор на полу
            s.box(V3(r.uniform(-w / 2 + .5, w / 2 - .5), .16, r.uniform(-d / 2 + .5, d / 2 - .5)), V3(r.uniform(.1, .4), .04, r.uniform(.1, .3)),
                  M[r.choice(['planks', 'canvas', 'plaster', 'wallpaper'])], V3(0, r.uniform(0, 3), 0), p, collide=False, name='Мусор')

    def fence(s, a, b, h=1.6, gap=None, seed=1):
        a, b = v(a), v(b); d = b - a; L = d.len(); u = d.norm(); yaw = math.atan2(-u.z, u.x)
        r = random.Random(seed); n = int(L / 2.2)
        p = s.add('Node3D', 'Забор')
        for i in range(n + 1):
            c = a + u * (L * i / max(n, 1))
            s.box(V3(c.x, h / 2, c.z), V3(.1, h, .1), M['wood_dark'], V3(r.uniform(-.06, .06), 0, r.uniform(-.06, .06)), p, collide=False, name='Столб')
        for i in range(int(L / .14)):
            x = i * .14
            if gap and gap[0] <= x <= gap[1]: continue
            if r.random() < .12: continue
            c = a + u * x
            hh = h * r.uniform(.8, 1.0)
            s.box(V3(c.x, hh / 2 + .05, c.z), V3(.12, hh, .025), M['planks'], V3(0, yaw, r.uniform(-.04, .04)), p, collide=False, name='Доска')
        # общий коллайдер забора (без щели)
        segs = [(0, gap[0]), (gap[1], L)] if gap else [(0, L)]
        for x0, x1 in segs:
            if x1 - x0 < .1: continue
            c = a + u * ((x0 + x1) / 2)
            b2 = s.add('StaticBody3D', 'ЗаборКол', p, position=V3(c.x, h / 2, c.z), rotation=V3(0, yaw, 0), groups=['wood'])
            s.add('CollisionShape3D', 'Форма', b2, size=V3(x1 - x0, h, .12))

    def sandbags(s, a, b, rows=3, seed=1, parent='.'):
        """Стенка из мешков с песком вперевязку, один общий коллайдер."""
        a, b = v(a), v(b); d = b - a; L = d.len(); u = d.norm(); yaw = math.atan2(-u.z, u.x)
        r = random.Random(seed)
        p = s.add('Node3D', 'Мешки', parent)
        bw, bh = .56, .17
        for row in range(rows):
            off = (row % 2) * bw / 2
            n = int((L - off) / bw)
            for i in range(n):
                c = a + u * (off + bw * (i + .5))
                s.add('MeshInstance3D', 'Мешок', p, mesh='CapsuleMesh', radius=.12, height=.58, radial_segments=10, rings=3,
                      position=V3(c.x + r.uniform(-.02, .02), bh * (row + .5) + .02, c.z + r.uniform(-.03, .03)),
                      rotation=V3(0, yaw + r.uniform(-.08, .08), PI / 2 + r.uniform(-.06, .06)), scale=V3(1, 1, .72), **M['burlap'])
        c = (a + b) * .5
        b2 = s.add('StaticBody3D', 'МешкиКол', p, position=V3(c.x, rows * bh / 2, c.z), rotation=V3(0, yaw, 0))
        s.add('CollisionShape3D', 'Форма', b2, size=V3(L, rows * bh + .04, .34))

    def trench(s, pts, width=1.4, h=1.25, seed=1, sand_every=2):
        """Окоп-«насыпь» вдоль ломаной: земляные брустверы по обе стороны, мешки сверху, настил из досок."""
        r = random.Random(seed)
        for i in range(len(pts) - 1):
            a, b = v(pts[i]), v(pts[i + 1]); d = b - a; L = d.len(); u = d.norm(); yaw = math.atan2(-u.z, u.x)
            nrm = V3(-u.z, 0, u.x)
            for sg in (-1, 1):
                c = (a + b) * .5 + nrm * (sg * (width / 2 + .45))
                s.box(V3(c.x, h / 2 - .05, c.z), V3(L + 1.0, h, .9), M['mud'], V3(0, yaw, sg * -.08), name='Бруствер')
                if (i + (sg > 0)) % sand_every == 0:
                    s.sandbags(a + nrm * (sg * (width / 2 + .3)) + V3(0, h - .05, 0) + u * .3, b + nrm * (sg * (width / 2 + .3)) + V3(0, h - .05, 0) - u * .3, 2, r.randint(1, 999))
            c = (a + b) * .5
            s.box(V3(c.x, .05, c.z), V3(L + .4, .06, width), M['planks'], V3(0, yaw, 0), name='Настил', groups=['wood'])

    def fix_sandbag_heights(s):
        pass

    def car(s, pos, yaw=0.0, burnt=True, kind='uaz', seed=1):
        """Разбитый внедорожник/грузовик: корпус, кабина, колёса, стёкла."""
        r = random.Random(seed)
        m = M['soot'] if burnt else M['paint_green']
        p = s.add('StaticBody3D', 'Машина', position=v(pos), rotation=V3(r.uniform(-.04, .04), yaw, r.uniform(-.06, .06)), groups=['metal'])
        L, W = (4.1, 1.85) if kind == 'uaz' else (6.5, 2.4)
        s.mesh(p, V3(0, .75, 0), V3(L, .7, W), m, name='Корпус')
        s.mesh(p, V3(-L * .12 if kind == 'uaz' else L * .3, 1.45, 0), V3(L * .55 if kind == 'uaz' else 1.8, .75, W * .95), m, name='Кабина')
        if kind != 'uaz':
            s.mesh(p, V3(-L * .2, 1.4, 0), V3(L * .55, .9, W), M['canvas'] if not burnt else M['soot'], name='Кузов')
        s.mesh(p, V3(L / 2 - .05, .75, 0), V3(.1, .45, W * .8), M['metal_dark'], name='Решётка')
        for (x, z) in ((L * .33, W / 2), (L * .33, -W / 2), (-L * .33, W / 2), (-L * .33, -W / 2)):
            s.add('MeshInstance3D', 'Колесо', p, mesh='CylinderMesh', top_radius=.42, bottom_radius=.42, height=.3, radial_segments=18,
                  position=V3(x, .42, z), rotation=V3(PI / 2, 0, 0), **(M['soot'] if burnt and r.random() < .5 else M['tire']))
        s.add('CollisionShape3D', 'Форма', p, size=V3(L, 1.6, W), position=V3(0, .8, 0))
        if burnt:
            s.add('GPUParticles3D', 'Дым', p, position=V3(0, 1.8, 0), amount=60, lifetime=7.0, draw_mode=1, direction=V3(0, 1, 0), spread=12.0,
                  initial_velocity_min=.6, initial_velocity_max=1.4, gravity=V3(.3, .25, 0), scale_start=.8, scale_end=4.5, turbulence=.4,
                  color_start=Col(.12, .11, .1, .65), color_end=Col(.25, .24, .23, 0), emitting=True)
        return p

    def apc(s, pos, yaw=0.0, burnt=True, seed=2):
        """Подбитая БМП/БТР: корпус-клин, башенка, катки/колёса."""
        r = random.Random(seed)
        m = M['soot'] if burnt else M['paint_green']
        p = s.add('StaticBody3D', 'Броня', position=v(pos), rotation=V3(0, yaw, r.uniform(-.05, .05)), groups=['metal'])
        s.mesh(p, V3(0, 1.0, 0), V3(6.6, 1.1, 3.0), m, name='Корпус')
        s.mesh(p, V3(3.0, 1.2, 0), V3(1.2, .8, 2.9), m, V3(0, 0, -.45), name='Нос')
        s.add('MeshInstance3D', 'Башня', p, mesh='CylinderMesh', top_radius=.8, bottom_radius=1.0, height=.55, position=V3(.4, 1.85, 0), rotation=V3(0, 0, 0), **m)
        s.add('MeshInstance3D', 'Пушка', p, mesh='CylinderMesh', top_radius=.06, bottom_radius=.06, height=2.4, position=V3(1.9, 1.9, 0), rotation=V3(0, 0, PI / 2 - .08), **M['metal_dark'])
        for i in range(6):
            for z in (-1.35, 1.35):
                s.add('MeshInstance3D', 'Каток', p, mesh='CylinderMesh', top_radius=.38, bottom_radius=.38, height=.3, position=V3(-2.5 + i, .42, z),
                      rotation=V3(PI / 2, 0, 0), **M['metal_dark'])
        s.add('CollisionShape3D', 'Форма', p, size=V3(6.8, 2.0, 3.1), position=V3(0, 1.0, 0))
        if burnt:
            s.add('GPUParticles3D', 'Дым', p, position=V3(.4, 2.2, 0), amount=80, lifetime=8.0, draw_mode=1, direction=V3(0, 1, 0), spread=10.0,
                  initial_velocity_min=.8, initial_velocity_max=1.6, gravity=V3(.4, .3, 0), scale_start=1.0, scale_end=6.0, turbulence=.5,
                  color_start=Col(.08, .08, .08, .7), color_end=Col(.22, .22, .22, 0), emitting=True)
        return p

    def fire(s, pos, size=1.0, parent='.'):
        p = s.add('Node3D', 'Огонь', parent, position=v(pos))
        s.add('GPUParticles3D', 'Пламя', p, amount=int(140 * size), lifetime=.9, draw_mode=0, direction=V3(0, 1, 0), spread=15.0,
              initial_velocity_min=.5, initial_velocity_max=1.6 * size, gravity=V3(0, 1.5, 0), scale_start=.35 * size, scale_end=.06,
              emission_shape=1, emission_radius=.35 * size, turbulence=.8, color_start=Col(1, .55, .2, 1), color_end=Col(.8, .15, .03, 0), emission_energy=4.0, emitting=True)
        l = s.add('OmniLight3D', 'Свет', p, position=V3(0, .6, 0), light_color=Col(1, .55, .25), light_energy=float(3 * size), omni_range=float(7 * size), shadow_enabled=False)
        s.add('LightFlicker3D', 'Мерцание', l)
        return p

    def crater(s, pos, r=2.0, seed=1):
        rr = random.Random(seed)
        s.add('MeshInstance3D', 'Воронка', mesh='CylinderMesh', top_radius=float(r), bottom_radius=float(r * .8), height=.04,
              position=v(pos) + V3(0, .02, 0), **M['ground_dark'], cast_shadow=False)
        for i in range(7):
            a = rr.uniform(0, 2 * PI)
            s.rock(v(pos) + V3(math.cos(a) * r, .1, math.sin(a) * r), V3(rr.uniform(.4, .9), rr.uniform(.15, .35), rr.uniform(.4, .9)), rr.randint(1, 999), M['mud'])

    def hedgehog(s, pos, seed=1):
        r = random.Random(seed); p = s.add('StaticBody3D', 'Ёж', position=v(pos), rotation=V3(0, r.uniform(0, 3), 0), groups=['metal'])
        for rot in (V3(.6, 0, .0), V3(-.6, 0, 0), V3(0, 0, PI / 2 + .1)):
            s.mesh(p, V3(0, .7, 0), V3(.14, 1.9, .14), M['rust'], rot, 'Балка')
        s.add('CollisionShape3D', 'Форма', p, size=V3(1.3, 1.4, 1.3), position=V3(0, .7, 0))

    def crate(s, pos, yaw=0.0, kind='ammo', script=None, prompt=None, item_id='', parent='.'):
        props = {}
        if script: props = dict(script='res://scripts/item.lua', prompt=prompt or 'Взять', kind=kind, id=item_id)
        b = s.add('StaticBody3D', 'Ящик', parent, position=v(pos), rotation=V3(0, yaw, 0), **props)
        if kind == 'ammo':
            s.mesh(b, V3(0, .2, 0), V3(.85, .4, .45), mat('planks', .8, color=(.55, .62, .45)), name='Корпус')
            s.mesh(b, V3(0, .41, 0), V3(.87, .03, .47), M['metal_dark'], name='Крышка')
            s.add('CollisionShape3D', 'Форма', b, size=V3(.85, .42, .45), position=V3(0, .21, 0))
        elif kind == 'bandage':
            s.mesh(b, V3(0, .12, 0), V3(.4, .24, .25), mat(color=(.8, .78, .72), rough=.7), name='Аптечка')
            s.mesh(b, V3(0, .12, .126), V3(.12, .04, .005), mat(color=(.7, .05, .05)), name='Крест1')
            s.mesh(b, V3(0, .12, .126), V3(.04, .12, .005), mat(color=(.7, .05, .05)), name='Крест2')
            s.add('CollisionShape3D', 'Форма', b, size=V3(.4, .24, .25), position=V3(0, .12, 0))
        else:   # планшет / документы
            s.mesh(b, V3(0, .01, 0), V3(.26, .015, .18), M['metal_dark'], name='Планшет')
            s.mesh(b, V3(0, .019, 0), V3(.23, .002, .15), mat(color=(.05, .15, .2), emission=Col(.1, .3, .4), emission_energy=1.5), name='Экран')
            s.add('CollisionShape3D', 'Форма', b, size=V3(.4, .3, .4), position=V3(0, .1, 0))
        return b

    def barrel(s, pos, seed=1):
        r = random.Random(seed)
        return s.cyl(v(pos) + V3(0, .45, 0), .3, .9, M['rust'] if r.random() < .5 else M['paint_green'], V3(0, r.uniform(0, 3), 0), groups=['metal'], name='Бочка')

    def power_line(s, a, b, n=4, h=8.0):
        a, b = v(a), v(b)
        pts = [a + (b - a) * (i / (n - 1)) for i in range(n)]
        for i, p in enumerate(pts):
            tilt = .12 if i == 1 else 0
            s.cyl(p + V3(0, h / 2, 0), .13, h, M['wood_dark'], V3(tilt, 0, 0), name='Опора')
            s.box(p + V3(0, h - .5, 0), V3(1.8, .12, .12), M['wood_dark'], V3(0, math.atan2(-(b - a).z, (b - a).x) + PI / 2, 0), collide=False, name='Траверса')
        for i in range(n - 1):
            p, q = pts[i] + V3(0, h - .45, 0), pts[i + 1] + V3(0, h - .45, 0)
            mid = (p + q) * .5 + V3(0, -.6, 0)
            for (x, y) in ((p, mid), (mid, q)):
                s.limb('.', x, y, .008, M['metal_dark'], 'Провод')

    def dead_body(s, pos, yaw=0.0, side=1, team='ally', seed=1):
        """Погибший: манекен лежит на земле, со снаряжением."""
        r = random.Random(seed)
        p = s.add('Node3D', 'Погибший', position=v(pos), rotation=V3(0, yaw, 0))
        b = s.add('Humanoid3D', 'Тело', p, animation=1, face_motion=False, animation_speed=0.0, rotation=V3(side * 1.52, 0, r.uniform(-.2, .2)),
                  position=V3(0, .02, 0), **uniform(team))
        s.gear(b, team, seed)
        return p

    # ---------- бойцы ----------
    def gear(s, body, team, seed=1, rifle=True):
        r = random.Random(seed)
        vest = M['canvas'] if team == 'ally' else mat('canvas', .8, color=(.42, .42, .48))
        helm = mat('canvas', .5, color=(.75, .8, .7) if team == 'ally' else (.25, .25, .27), rough=.8)
        s.add('MeshInstance3D', 'Каска', body, mesh='HemisphereMesh', radius=.148, position=V3(0, 1.585, .005), rotation=V3(-.12, 0, 0), **helm)
        s.add('MeshInstance3D', 'Козырёк', body, mesh='CylinderMesh', top_radius=.155, bottom_radius=.158, height=.03, position=V3(0, 1.59, .01), **helm)
        s.mesh(body, V3(0, 1.21, 0), V3(.4, .36, .27), vest, name='Бронежилет')
        for x in (-.11, 0, .11):
            s.mesh(body, V3(x, 1.11, -.155), V3(.09, .11, .05), vest, name='Подсумок')
        if team == 'ally' or r.random() < .4:
            s.mesh(body, V3(0, 1.22, .2), V3(.3, .4, .15), M['canvas'] if team == 'ally' else vest, name='Рюкзак')
        if team == 'ally':   # жёлтая лента на руке
            s.add('MeshInstance3D', 'Лента', body, mesh='CylinderMesh', top_radius=.065, bottom_radius=.065, height=.06, position=V3(-.215, 1.33, 0),
                  **mat(color=(.9, .75, .1), rough=.8))
        else:
            s.add('MeshInstance3D', 'Лента', body, mesh='CylinderMesh', top_radius=.065, bottom_radius=.065, height=.06, position=V3(-.215, 1.33, 0),
                  **mat(color=(.15, .3, .8), rough=.8))
        if rifle:
            g = s.add('Node3D', 'Автомат', body, position=V3(.02, 1.06, -.2), rotation=V3(0, 0, .62))
            s.mesh(g, V3(0, 0, 0), V3(.52, .07, .05), M['metal_dark'], name='Ствольная')
            s.mesh(g, V3(-.38, .01, 0), V3(.26, .045, .045), mat(color=(.18, .11, .06), rough=.6), name='Цевьё')
            s.mesh(g, V3(.36, -.02, 0), V3(.24, .07, .04), M['metal_dark'], name='Приклад')
            s.mesh(g, V3(-.05, -.1, 0), V3(.06, .16, .035), mat(color=(.2, .1, .05), rough=.6), V3(0, 0, .3), name='Магазин')

    def soldier(s, pos, yaw=0.0, team='enemy', name='Боец', script=None, seed=1, groups=None, **exports):
        """Боец: CharacterBody3D + капсула + манекен со скелетом + снаряжение."""
        sc = script or ('res://scripts/enemy.lua' if team == 'enemy' else 'res://scripts/ally.lua')
        g = list(groups or []) + (['enemy'] if team == 'enemy' else ['ally', 'friendly'])
        b = s.add('CharacterBody3D', name, position=v(pos), rotation=V3(0, yaw, 0), script=sc, groups=g, **exports)
        s.add('CollisionShape3D', 'Shape', b, shape=2, radius=.32, height=1.8, position=V3(0, .9, 0))
        body = s.add('Humanoid3D', 'Body', b, face_motion=False, **uniform(team, seed))
        s.gear(body, team, seed)
        return b

    # ---------- игрок с нагрудной камерой ----------
    def player(s, pos, yaw=0.0):
        p = s.add('CharacterBody3D', 'Player', position=v(pos), rotation=V3(0, yaw, 0), script='res://scripts/player.lua', floor_snap_length=.3, push_force=.6, groups=['player', 'friendly'])
        s.add('CollisionShape3D', 'Shape', p, shape=2, radius=.33, height=1.75, position=V3(0, .875, 0))
        neck = s.add('Node3D', 'Neck', p, position=V3(0, 1.36, 0))
        cam = s.add('Camera3D', 'Cam', neck, current=True, fov=84.0, near=.02, far=1500.0, position=V3(0, 0, .03))
        s.add('SpotLight3D', 'Torch', cam, position=V3(.12, -.12, 0), spot_range=35.0, spot_angle=24.0, light_energy=7.0, light_size=.02,
              light_color=Col(1, .96, .88), shadow_enabled=True, visible=False)
        rig = s.add('Node3D', 'Rig', cam, position=V3(.17, -.235, -.06))
        s.rifle(rig)
        return p

    def rifle(s, rig):
        """Автомат от первого лица (вдоль −Z), с коллиматором и руками в перчатках."""
        mt = dict(albedo_color=Col(.045, .045, .05), metallic=.75, roughness=.42, cast_shadow=False)
        poly = dict(albedo_color=Col(.06, .055, .05), metallic=0.0, roughness=.7, cast_shadow=False)
        wood = dict(albedo_texture='res://tex/planks.png', uv1_triplanar=True, uv1_scale=V3(4, 4, 4), albedo_color=Col(.75, .45, .3), roughness=.55, cast_shadow=False)
        B = lambda name, pos, size, m, rot=V3(): s.add('MeshInstance3D', name, rig, mesh='BoxMesh', size=size, position=pos, rotation=rot, **m)
        C = lambda name, pos, r, h, m, rot=V3(PI / 2, 0, 0): s.add('MeshInstance3D', name, rig, mesh='CylinderMesh', top_radius=r, bottom_radius=r, height=h,
                                                                   radial_segments=16, position=pos, rotation=rot, **m)
        B('Ствольная коробка', V3(0, 0, -.13), V3(.052, .072, .33), mt)
        B('Крышка', V3(0, .041, -.12), V3(.046, .02, .30), mt)
        B('Планка', V3(0, .056, -.17), V3(.024, .01, .16), mt)
        B('Целик', V3(0, .055, -.29), V3(.03, .022, .03), mt)
        B('Цевьё низ', V3(0, -.004, -.39), V3(.06, .055, .2), wood)
        B('Цевьё верх', V3(0, .043, -.385), V3(.044, .032, .19), wood)
        C('Ствол', V3(0, .012, -.62), .011, .33, mt)
        B('Газовый блок', V3(0, .03, -.715), V3(.028, .03, .035), mt)
        B('Мушка', V3(0, .055, -.722), V3(.01, .045, .01), mt)
        C('ДТК', V3(0, .012, -.805), .017, .08, mt)
        B('Магазин 1', V3(0, -.075, -.205), V3(.028, .09, .07), poly, V3(.12, 0, 0))
        B('Магазин 2', V3(0, -.155, -.19), V3(.028, .09, .068), poly, V3(.32, 0, 0))
        B('Магазин 3', V3(0, -.228, -.155), V3(.028, .085, .066), poly, V3(.52, 0, 0))
        B('Рукоять', V3(0, -.075, -.025), V3(.034, .11, .045), poly, V3(-.35, 0, 0))
        B('Скоба', V3(0, -.045, -.07), V3(.012, .01, .07), mt)
        B('Приклад', V3(0, -.015, .14), V3(.04, .07, .24), poly, V3(.1, 0, 0))
        # коллиматор: открытая рамка, красная точка по центру (линия прицеливания y = 0.092)
        B('Коллиматор база', V3(0, .068, -.19), V3(.034, .012, .06), mt)
        for sx in (-1, 1): B('Коллиматор бок', V3(sx * .0185, .092, -.19), V3(.004, .036, .055), mt)
        B('Коллиматор верх', V3(0, .112, -.19), V3(.041, .004, .055), mt)
        s.add('MeshInstance3D', 'Точка', rig, mesh='SphereMesh', radius=.0012, height=.0024, position=V3(0, .092, -.215),
              albedo_color=Col(1, .1, .05), emission=Col(1, .1, .05), emission_energy=12.0, shading_mode=0, cast_shadow=False)
        # руки
        sleeve = dict(albedo_texture='res://tex/canvas.png', uv1_triplanar=True, uv1_scale=V3(3, 3, 3), roughness=.9, cast_shadow=False)
        glove = dict(albedo_color=Col(.08, .08, .07), roughness=.8, cast_shadow=False)
        s.limb(rig, V3(0, -.08, -.01), V3(.11, -.22, .2), .043, sleeve, 'Правое предплечье')
        B('Правая кисть', V3(.004, -.07, -.03), V3(.06, .09, .1), glove, V3(-.3, 0, 0))
        s.limb(rig, V3(-.01, -.02, -.41), V3(-.2, -.24, -.1), .045, sleeve, 'Левое предплечье')
        B('Левая кисть', V3(-.012, -.015, -.41), V3(.07, .07, .11), glove, V3(0, 0, .3))
        s.add('Marker3D', 'Muzzle', rig, position=V3(0, .012, -.85))
        s.add('OmniLight3D', 'FlashLight', rig, position=V3(0, .03, -.9), light_color=Col(1, .7, .35), light_energy=0.0, omni_range=7.0, shadow_enabled=False)
        s.add('MeshInstance3D', 'FlashMesh', rig, mesh='SphereMesh', radius=.05, height=.1, position=V3(0, .012, -.9), scale=V3(1, 1, 2.2),
              albedo_color=Col(1, .65, .25), emission=Col(1, .6, .2), emission_energy=30.0, shading_mode=0, cast_shadow=False, visible=False)

    # ---------- интерфейс нагрудной камеры ----------
    def hud(s):
        h = s.add('Control', 'HUD', anchor=9, script='res://scripts/hud.lua', groups=['hud'])
        lab = lambda name, anchor, pos, size, txt, fs, al=0, col=(1, 1, 1, 1), **kw: s.add(
            'Label', name, h, anchor=anchor, position=V2(*pos), size=V2(*size), text=txt, font_size=fs, horizontal_alignment=al,
            font_color=Col(*col), outline=True, **kw)
        s.add('ColorRect', 'Hurt', h, anchor=9, color=Col(.45, 0, 0, 0))
        s.add('Panel', 'RecDot', h, anchor=2, position=V2(-468, 26), size=V2(16, 16), color=Col(.9, .08, .05, 1), corner_radius=8, border_width=0)
        lab('RecLabel', 2, (-410, 19), (60, 30), 'REC', 22, 0, (1, 1, 1, .95))
        lab('RecTime', 2, (-24, 50), (620, 30), '', 19, 2, (1, 1, 1, .9))
        lab('Objective', 0, (28, 26), (760, 60), '', 19, 0, (1, 1, 1, .8), autowrap=True)
        lab('Subs', 7, (0, -70), (1300, 80), '', 25, 1, (1, 1, 1, 1), autowrap=True)
        lab('Hint', 7, (0, -170), (900, 40), '', 21, 1, (1, .92, .6, 1))
        lab('Ammo', 8, (-30, -26), (400, 36), '', 22, 2, (1, 1, 1, .9))
        s.add('ColorRect', 'Dot', h, anchor=4, position=V2(0, 0), size=V2(3, 3), color=Col(1, 1, 1, .55))
        s.add('ColorRect', 'Fade', h, anchor=9, color=Col(0, 0, 0, 1))
        lab('Title', 4, (0, -30), (1400, 70), '', 46, 1, (1, 1, 1, 1))
        lab('TitleSub', 4, (0, 40), (1400, 40), '', 23, 1, (.85, .85, .85, 1))
        d = s.add('Control', 'Dead', h, anchor=9)
        s.add('Label', 'Text', d, anchor=4, position=V2(0, 0), size=V2(1200, 80), text='СИГНАЛ ПОТЕРЯН', font_size=52, horizontal_alignment=1,
              font_color=Col(.9, .9, .9, 1), outline=True)
        s.add('Label', 'Sub', d, anchor=4, position=V2(0, 60), size=V2(1200, 40), text='запись прервана · возврат к контрольной точке', font_size=22,
              horizontal_alignment=1, font_color=Col(.7, .7, .7, 1), outline=True)
        pz = s.add('Panel', 'Pause', h, anchor=4, position=V2(0, 0), size=V2(560, 500), color=Col(.05, .06, .07, .92), border_color=Col(.8, .2, .15, .8),
                   border_width=2, corner_radius=4)
        s.add('Label', 'Head', pz, anchor=1, position=V2(0, 24), size=V2(500, 50), text='ЗАПИСЬ ПРИОСТАНОВЛЕНА', font_size=30, horizontal_alignment=1, font_color=Col(1, 1, 1, 1))
        btn = lambda name, y, txt: s.add('Button', name, pz, anchor=1, position=V2(0, y), size=V2(400, 46), text=txt, font_size=21,
                                         color_normal=Col(.12, .13, .15, 1), color_hover=Col(.55, .12, .08, 1), color_pressed=Col(.35, .08, .05, 1),
                                         border_color=Col(.5, .5, .5, .6), border_width=1, corner_radius=3, font_color=Col(1, 1, 1, 1))
        btn('Resume', 90, 'Продолжить')
        btn('Checkpoint', 145, 'С контрольной точки')
        btn('Restart', 200, 'Начать главу заново')
        btn('Menu', 255, 'Выйти в меню')
        s.add('Label', 'SensLabel', pz, anchor=1, position=V2(0, 320), size=V2(400, 30), text='Чувствительность мыши', font_size=18, horizontal_alignment=1, font_color=Col(.9, .9, .9, 1))
        s.add('Slider', 'Sens', pz, anchor=1, position=V2(0, 355), size=V2(400, 26), min_value=.2, max_value=3.0, step=.05, value=1.0, fill_color=Col(.8, .2, .15, 1))
        s.add('CheckBox', 'Cross', pz, anchor=1, position=V2(0, 400), size=V2(400, 30), text='Точка в центре экрана', font_size=18, button_pressed=True)
        s.add('Label', 'Keys', pz, anchor=7, position=V2(0, -14), size=V2(540, 40),
              text='WASD · Shift бег · C присед · Q/E наклон · ПКМ прицел · R перезарядка · B режим огня · H бинт · F действие · T фонарь',
              font_size=13, horizontal_alignment=1, font_color=Col(.7, .7, .7, 1), autowrap=True)
        return h


def uniform(team, seed=1):
    r = random.Random(seed)
    if team == 'ally':
        return dict(shirt_color=Col(.26 + r.uniform(-.03, .03), .29, .17), pants_color=Col(.24, .26, .16), skin_color=Col(.86, .68, .55),
                    shoes_color=Col(.08, .07, .06), hair_color=Col(.15, .12, .08))
    return dict(shirt_color=Col(.2 + r.uniform(-.03, .03), .2, .19), pants_color=Col(.17, .17, .17), skin_color=Col(.1, .1, .1),
                shoes_color=Col(.05, .05, .05), hair_color=Col(.05, .05, .05))


def project_file(path, main='res://scenes/menu.tscn', name='ЗАПИСЬ 0417'):
    open(path, 'w', encoding='utf-8').write('''; Проект Quanta Engine
[application]
config/name = "%s"
run/main_scene = "%s"

[display]
window/width = 1920
window/height = 1080
window/fullscreen = true
window/frame_limit = -2
debug/poly_counter = false

[physics]
gravity = 9.8
gravity_direction = Vector3(0.0, -1.0, 0.0)
interpolation = true
ticks_per_second = 60
max_steps_per_frame = 6

[rendering]
clear_color = Color(0.0, 0.0, 0.0, 1.0)
render_scale = 1.0
quality = 4

[input]
ui_accept = ["Enter", "KpEnter", "Space"]
ui_cancel = ["Escape"]
move_left = ["A", "Left"]
move_right = ["D", "Right"]
move_forward = ["W", "Up"]
move_back = ["S", "Down"]
jump = ["Space"]
sprint = ["Shift"]
crouch = ["C", "Ctrl"]
interact = ["F"]
fire = ["Mouse Left"]
aim = ["Mouse Right"]
reload = ["R"]
lean_left = ["Q"]
lean_right = ["E"]
flashlight = ["T"]
heal = ["H"]
firemode = ["B"]
ammo_check = ["X"]
pause = ["Escape", "P"]
skip = ["Enter", "Space"]
''' % (name, main))
