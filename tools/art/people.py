"""Люди из деталей: каждая деталь — свой .glb на общем скелете с общими анимациями,
плюс слои для фотографий (резюме и список команды).
  python people.py [--only part1,part2] [--no-models] [--no-photos]

Игра собирает человека из деталей и красит каждую своим цветом (albedo_color),
фотография складывается из тех же деталей, поэтому всегда совпадает с человеком.
Координаты Blender: персонаж смотрит в -Y (в движке это +Z).
"""
import math
import os
import random
import sys

import bpy  # noqa: F401
import bmesh
from mathutils import Matrix, Quaternion, Vector

import lib

OUT = os.path.join(lib.GAME, 'models', 'people')
PHOTO = os.path.join(lib.GAME, 'ui', 'face')
TEX = os.path.join(lib.GAME, 'tex')

HEAD_C = Vector((0, 0, 1.19))
HEAD_R = (0.150, 0.142, 0.163)


# ====================================================================== скелет
BONES = [('root', None, (0, 0, 0)), ('hips', 'root', (0, 0, 0.60)), ('spine', 'hips', (0, 0, 0.69)),
         ('chest', 'spine', (0, 0, 0.82)), ('neck', 'chest', (0, 0, 1.005)), ('head', 'neck', (0, 0, 1.06))]
for s, n in ((1, 'L'), (-1, 'R')):
    BONES += [(f'arm.{n}', 'chest', (s * 0.158, 0, 0.962)), (f'fore.{n}', f'arm.{n}', (s * 0.200, 0, 0.765)),
              (f'hand.{n}', f'fore.{n}', (s * 0.222, 0, 0.585)), (f'prop.{n}', f'hand.{n}', (s * 0.224, -0.01, 0.55)),
              (f'thigh.{n}', 'hips', (s * 0.070, 0, 0.585)), (f'shin.{n}', f'thigh.{n}', (s * 0.086, 0, 0.335)),
              (f'foot.{n}', f'shin.{n}', (s * 0.090, 0, 0.075))]


def make_armature():
    arm = bpy.data.armatures.new('rig')
    ob = bpy.data.objects.new('rig', arm)
    bpy.context.scene.collection.objects.link(ob)
    bpy.context.view_layer.objects.active = ob
    ob.select_set(True)
    bpy.ops.object.mode_set(mode='EDIT')
    made = {}
    for name, parent, head in BONES:
        b = arm.edit_bones.new(name)
        b.head = Vector(head)
        b.tail = Vector(head) + Vector((0, 0, 0.05))   # все кости смотрят вверх — оси совпадают с мировыми
        if parent:
            b.parent = made[parent]
        made[name] = b
    bpy.ops.object.mode_set(mode='OBJECT')
    return ob


# ====================================================================== позы
def D(a):
    return math.radians(a)


def sit_base(p, drop=0.13, lean=0.0):
    p['loc'] = {'hips': (0, 0, -drop)}
    for n in 'LR':
        p[f'thigh.{n}'] = (-86, 0, 0)
        p[f'shin.{n}'] = (84, 0, 0)
        p[f'foot.{n}'] = (2, 0, 0)
    p['spine'] = (lean, 0, 0)


def pose(clip, t):
    """t от 0 до 1 — фаза клипа. Углы в градусах вокруг мировых осей: X<0 — рука или нога вперёд."""
    w = 2 * math.pi * t
    s, c = math.sin, math.cos
    p = {'arm.L': (0, -4, 0), 'arm.R': (0, 4, 0), 'fore.L': (-8, 0, 0), 'fore.R': (-8, 0, 0)}
    props = {}
    if clip == 'idle':
        p['chest'] = (1.2 * s(w), 0, 0)
        p['head'] = (1.5 * s(w + 1), 0, 5 * s(w))
        p['arm.L'] = (2 * s(w), -5 - s(w), 0)
        p['arm.R'] = (2 * s(w), 5 + s(w), 0)
        p['loc'] = {'chest': (0, 0, 0.003 * s(w))}
    elif clip == 'walk':
        a = s(w)
        for n, k in (('L', 1), ('R', -1)):
            p[f'thigh.{n}'] = (-30 * a * k, 0, 0)
            p[f'shin.{n}'] = (8 + 46 * max(0.0, c(w) * k), 0, 0)
            p[f'foot.{n}'] = (8 * a * k, 0, 0)
            p[f'arm.{n}'] = (28 * a * k, -5 * k, 0)
            p[f'fore.{n}'] = (-20 - 14 * max(0.0, -a * k), 0, 0)
        p['loc'] = {'hips': (0, 0, -0.012 + 0.018 * abs(c(w)))}
        p['hips'] = (0, 0, 5 * a)
        p['chest'] = (4, 0, -9 * a)
        p['head'] = (-2, 0, 4 * a)
    elif clip == 'type':
        sit_base(p, lean=5)
        p['head'] = (8 + 1.5 * s(w), 0, 3 * s(w / 1))
        for n, k in (('L', 1), ('R', -1)):
            p[f'arm.{n}'] = (-30, -3 * k, 0)
            p[f'fore.{n}'] = (-62 + 3.5 * s(w * 4 + k * 2), 0, 6 * k)
            p[f'hand.{n}'] = (7 * s(w * 6 + k * 1.7), 0, 0)
    elif clip == 'write':
        sit_base(p, lean=11)
        p['head'] = (16 + 2 * s(w), 6, -4)
        p['arm.L'] = (-34, -8, 0)
        p['fore.L'] = (-58, 0, -18)
        p['arm.R'] = (-36 + 2.5 * s(w * 3), 6, 3 * c(w * 3))
        p['fore.R'] = (-58 + 4 * s(w * 6), 0, 16 + 7 * c(w * 3))
    elif clip == 'phone':
        sit_base(p, lean=0)
        p['head'] = (3 + 4 * max(0.0, s(w * 2)), -10, 6 * s(w))
        p['arm.R'] = (-82, 24, -32)
        p['fore.R'] = (-134, -10, -2)
        p['arm.L'] = (-28 - 5 * s(w), -8, 0)
        p['fore.L'] = (-58 - 14 * max(0.0, s(w * 2)), 0, -10)
        props['R'] = 'phone'
    elif clip == 'present':
        p['head'] = (-4, 0, 8 * s(w))
        p['chest'] = (0, 0, 7 * s(w))
        p['arm.R'] = (-78 + 12 * s(w), 14 + 10 * s(w * 2), 0)
        p['fore.R'] = (-26 - 14 * s(w * 2), 0, 0)
        p['arm.L'] = (-12, -8, 0)
        p['fore.L'] = (-62, 0, -26)
    elif clip in ('drink', 'eat'):
        up = max(0.0, min(1.0, (s(w - 1.2) + 0.35) * 1.4))
        p['head'] = (-10 * up, 0, 6 * s(w) * (1 - up))
        p['arm.R'] = (-14 - 52 * up, 8 + 15 * up, 22 * up)
        p['fore.R'] = (-72 - 22 * up, -6 * up, 10 * up)
        props['R'] = 'cup' if clip == 'drink' else 'bun'
    elif clip in ('sit', 'relax', 'talk', 'happy', 'sad', 'sleep'):
        sit_base(p, drop=0.13 if clip != 'relax' else 0.17, lean=-3 if clip == 'relax' else 1)
        for n, k in (('L', 1), ('R', -1)):
            p[f'arm.{n}'] = (-20, -6 * k, 0)
            p[f'fore.{n}'] = (-50, 0, 24 * k)
        p['head'] = (2 * s(w), 0, 4 * s(w))
        p['chest'] = (1.0 * s(w), 0, 0)
        if clip == 'relax':
            p['arm.L'] = (-8, -20, 0)
            p['arm.R'] = (-8, 20, 0)
            p['head'] = (-6 + 2 * s(w), 3 * s(w), 10 * s(w))
        elif clip == 'talk':
            p['head'] = (-3 + 6 * s(w * 3), 4 * s(w), 9 * s(w))
            p['arm.R'] = (-36 - 14 * s(w * 2), 14 + 8 * s(w), 0)
            p['fore.R'] = (-74 - 22 * s(w * 3), 0, -6)
            p['arm.L'] = (-24 - 8 * c(w * 2), -10, 0)
            p['fore.L'] = (-60 - 12 * c(w * 3), 0, 14)
        elif clip == 'happy':
            up = abs(s(w * 2))
            p['head'] = (-10, 0, 8 * s(w * 2))
            for n, k in (('L', 1), ('R', -1)):
                p[f'arm.{n}'] = (-120 - 12 * up, -30 * k, 0)
                p[f'fore.{n}'] = (-40 - 30 * up, 0, 0)
            p['loc'] = {'hips': (0, 0, -0.13), 'chest': (0, 0, 0.018 * up)}
        elif clip == 'sad':
            p['spine'] = (12, 0, 0)
            p['chest'] = (8, 0, 0)
            p['head'] = (24 + 2 * s(w), 0, 3 * s(w))
            for n, k in (('L', 1), ('R', -1)):
                p[f'arm.{n}'] = (-12, -3 * k, 0)
                p[f'fore.{n}'] = (-38, 0, 14 * k)
        elif clip == 'sleep':
            p['spine'] = (6, 0, 0)
            p['chest'] = (4 + 2 * s(w), 0, 0)
            p['head'] = (30 + 3 * s(w), 12, 0)
    elif clip == 'play':
        a = s(w * 3)
        p['loc'] = {'hips': (0.02 * s(w * 2), 0, -0.02 + 0.012 * abs(a))}
        p['spine'] = (8, 0, 0)
        p['head'] = (6, 0, 7 * s(w))
        p['arm.R'] = (-44 - 22 * a, 10, 0)
        p['fore.R'] = (-46 - 20 * s(w * 3 + 1), 0, 10 * a)
        p['arm.L'] = (-34 - 10 * c(w * 4), -12, 0)
        p['fore.L'] = (-64, 0, 0)
        for n, k in (('L', 1), ('R', -1)):
            p[f'thigh.{n}'] = (-8, -5 * k, 0)
            p[f'shin.{n}'] = (14, 0, 0)
    elif clip == 'cheer':
        up = abs(s(w * 2))
        p['loc'] = {'hips': (0, 0, 0.07 * up)}
        p['head'] = (-10, 0, 0)
        for n, k in (('L', 1), ('R', -1)):
            p[f'arm.{n}'] = (-155, -24 * k, 0)
            p[f'fore.{n}'] = (-22 - 20 * up, 0, 0)
    return p, props


CLIPS = {'idle': 3.0, 'walk': 0.75, 'type': 2.0, 'write': 2.4, 'phone': 3.2, 'present': 3.0, 'drink': 3.0, 'eat': 2.2,
         'sit': 3.0, 'relax': 4.0, 'talk': 2.4, 'happy': 1.6, 'sad': 3.0, 'sleep': 3.6, 'play': 1.8, 'cheer': 1.2}


def animate(rig):
    fps = 24
    bpy.context.scene.render.fps = fps
    ad = rig.animation_data_create()
    rest = {b.name: b.matrix_local.to_3x3() for b in rig.data.bones}
    for clip, dur in CLIPS.items():
        action = bpy.data.actions.new(clip)
        ad.action = action
        n = int(round(dur * fps))
        step = 1 if clip == 'walk' else 3
        for f in list(range(0, n, step)) + [n]:
            p, props = pose(clip, (f % n) / n)
            loc = p.get('loc', {})
            for pb in rig.pose.bones:
                name = pb.name
                pb.rotation_mode = 'QUATERNION'
                e = p.get(name, (0, 0, 0))
                q = Quaternion((0, 0, 1), D(e[2])) @ Quaternion((0, 1, 0), D(e[1])) @ Quaternion((1, 0, 0), D(e[0]))
                M = rest[name]
                pb.rotation_quaternion = (M.inverted() @ q.to_matrix() @ M).to_quaternion()
                pb.keyframe_insert('rotation_quaternion', frame=f + 1)
                pb.location = M.inverted() @ Vector(loc.get(name, (0, 0, 0)))
                pb.keyframe_insert('location', frame=f + 1)
                if name.startswith('prop'):
                    on = props.get(name[-1]) is not None
                    pb.scale = (1, 1, 1) if on else (0.001, 0.001, 0.001)
                    pb.keyframe_insert('scale', frame=f + 1)
        ad.action = None
        track = ad.nla_tracks.new()
        track.name = clip
        track.strips.new(clip, 1, action)
        track.mute = True
    for pb in rig.pose.bones:
        pb.rotation_quaternion = (1, 0, 0, 0)
        pb.location = (0, 0, 0)
        pb.scale = (1, 1, 1)


# ====================================================================== веса
def smooth(a, b, x):
    t = min(1.0, max(0.0, (x - a) / (b - a)))
    return t * t * (3 - 2 * t)


def mix(a, b, t):
    return {k: v for k, v in ((a, 1 - t), (b, t)) if v > 0.001}


def w_torso(co):
    z = co.z
    if z < 0.66:
        w = {'hips': 1.0}
    elif z < 0.75:
        w = mix('hips', 'spine', smooth(0.66, 0.75, z))
    elif z < 0.86:
        w = mix('spine', 'chest', smooth(0.75, 0.86, z))
    else:
        w = {'chest': 1.0}
    side = smooth(0.12, 0.175, abs(co.x)) * smooth(0.87, 0.93, z) * 0.55
    if side > 0:
        w = {k: v * (1 - side) for k, v in w.items()}
        w['arm.L' if co.x > 0 else 'arm.R'] = side
    return w


def w_arm(co):
    n = 'L' if co.x > 0 else 'R'
    z = co.z
    if z > 0.925:
        return mix(f'arm.{n}', 'chest', smooth(0.925, 0.99, z) * 0.6)
    if z > 0.80:
        return {f'arm.{n}': 1.0}
    if z > 0.73:
        return mix(f'fore.{n}', f'arm.{n}', smooth(0.73, 0.80, z))
    if z > 0.60:
        return {f'fore.{n}': 1.0}
    return mix(f'hand.{n}', f'fore.{n}', smooth(0.572, 0.60, z))


def w_leg(co):
    n = 'L' if co.x > 0 else 'R'
    z = co.z
    if z > 0.55:
        return mix(f'thigh.{n}', 'hips', smooth(0.55, 0.61, z))
    if z > 0.38:
        return {f'thigh.{n}': 1.0}
    if z > 0.29:
        return mix(f'shin.{n}', f'thigh.{n}', smooth(0.29, 0.38, z))
    return {f'shin.{n}': 1.0}


def w_skirt(co):
    """Юбка тянется за бёдрами целиком: по бокам — за своим, посередине — за обоими."""
    t = 1 - smooth(0.50, 0.63, co.z)
    k = max(-0.5, min(0.5, co.x / 0.12))
    w = {'hips': 1 - t, 'thigh.L': t * (0.5 + k), 'thigh.R': t * (0.5 - k)}
    return {n: v for n, v in w.items() if v > 0.001}


def bone(name):
    return lambda co: {name: 1.0}


# ====================================================================== детали
_parts = []


def reg(o, weight):
    _parts.append((o, weight))
    return o


def M(name, color='#ffffff', rough=0.75, **k):
    return lib.mat(name, color, rough=rough, **k)


def TINT():
    """Белый материал: цвет задаст игра."""
    return M('tint', '#f4f4f4')


def superring(rx, ry, z, n=28, e=2.4, cx=0.0, cy=0.0, front=1.0):
    pts = []
    for i in range(n):
        a = 2 * math.pi * i / n
        c, s = math.cos(a), math.sin(a)
        x = rx * math.copysign(abs(c) ** (2 / e), c)
        y = ry * math.copysign(abs(s) ** (2 / e), s)
        if y < 0:
            y *= front
        pts.append((cx + x, cy + y, z))
    return pts


TORSO_M = [(0.605, .112, .082, 1.0), (0.66, .108, .078, 1.0), (0.74, .114, .083, 1.02), (0.83, .136, .092, 1.04),
           (0.905, .152, .094, 1.02), (0.955, .150, .088, 1.0), (0.99, .122, .074, 1.0), (1.012, .082, .060, 1.0), (1.026, .052, .048, 1.0)]
TORSO_F = [(0.605, .116, .084, 1.0), (0.665, .094, .070, 1.0), (0.74, .096, .072, 1.04), (0.835, .120, .090, 1.22),
           (0.895, .130, .088, 1.14), (0.95, .130, .082, 1.0), (0.988, .108, .070, 1.0), (1.012, .074, .056, 1.0), (1.026, .048, .046, 1.0)]


def torso_at(sex, z):
    t = TORSO_M if sex == 'm' else TORSO_F
    for a, b in zip(t, t[1:]):
        if a[0] <= z <= b[0]:
            k = (z - a[0]) / (b[0] - a[0])
            return [a[i] + (b[i] - a[i]) * k for i in range(1, 4)]
    return list(t[0 if z < t[0][0] else -1][1:])


def torso_front(sex, z):
    rx, ry, fr = torso_at(sex, z)
    return -ry * fr


def cyl_uv(o, su=10.0, sv=10.0):
    """UV вокруг тела — для полосок и клетки на рубашке."""
    me = o.data
    uv = me.uv_layers.get('UVMap') or me.uv_layers.new(name='UVMap')
    for poly in me.polygons:
        us = []
        for li in poly.loop_indices:
            co = me.vertices[me.loops[li].vertex_index].co
            cx = 0.0 if abs(co.x) < 0.135 or co.z > 0.95 else math.copysign(0.19, co.x)
            us.append(math.atan2(co.x - cx, -co.y) / (2 * math.pi))
        if max(us) - min(us) > 0.5:
            us = [u + 1 if u < 0 else u for u in us]
        for li, u in zip(poly.loop_indices, us):
            co = me.vertices[me.loops[li].vertex_index].co
            uv.data[li].uv = (u * su, co.z * sv)


def p_torso(sex, mat_, grow=0.0, z0=0.605, z1=1.026, open_v=0.0):
    t = TORSO_M if sex == 'm' else TORSO_F
    zs = sorted(set([z0, z1] + [r[0] for r in t if z0 < r[0] < z1] + [z0 + (z1 - z0) * i / 12 for i in range(13)]))
    n = 40
    rings = []
    for z in zs:
        rx, ry, fr = torso_at(sex, z)
        ring = superring(rx + grow, ry + grow, z, n, 2.4, front=fr)
        rings.append(ring)
    if not open_v:
        return reg(lib.loft('torso', rings, mat_, sharp=60), w_torso)
    # пиджак и жилет: разрез спереди, расширяющийся кверху
    bm = bmesh.new()
    vs = [[bm.verts.new(p) for p in r] for r in rings]
    for k, (a, b) in enumerate(zip(vs, vs[1:])):
        z = (zs[k] + zs[k + 1]) / 2
        gap = 0.010 + open_v * max(0.0, (z - 0.72)) * 0.24
        for i in range(n):
            j = (i + 1) % n
            quad = (a[i], a[j], b[j], b[i])
            mx = sum(v.co.x for v in quad) / 4
            my = sum(v.co.y for v in quad) / 4
            if my < 0 and abs(mx) < gap:
                continue
            bm.faces.new(quad)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return reg(lib.obj_from_bm(bm, 'coat', mat_, sharp=60), w_torso)


def limb(path, radii, mat_, weight, seg=14, sub=5):
    pts, rs = [], []
    for i in range(len(path) - 1):
        for k in range(sub):
            t = k / sub
            pts.append(Vector(path[i]).lerp(Vector(path[i + 1]), t))
            rs.append(radii[i] + (radii[i + 1] - radii[i]) * t)
    pts.append(Vector(path[-1]))
    rs.append(radii[-1])
    return reg(lib.tube('limb', pts, rs, mat_, seg=seg), weight)


def p_sleeves(mat_, sex, short=False, grow=0.0):
    k = 0.92 if sex == 'f' else 1.0
    for s in (1, -1):
        path = [(s * 0.098 * k, 0, 0.945), (s * 0.160 * k, 0, 0.940), (s * 0.188, 0, 0.855), (s * 0.200, 0, 0.765)]
        radii = [0.030 * k + grow, 0.047 * k + grow, 0.042 * k + grow, 0.039 * k + grow]
        if short:
            path = path[:3] + [(s * 0.192, 0, 0.82)]
            radii = radii[:3] + [0.046 * k + grow]
        else:
            path += [(s * 0.211, 0, 0.675), (s * 0.221, 0, 0.598)]
            radii += [0.035 * k + grow, 0.030 * k + grow]
        limb(path, radii, mat_, w_arm)


def p_hands(mat_):
    for s in (1, -1):
        n = 'L' if s > 0 else 'R'
        limb([(s * 0.221, 0, 0.602), (s * 0.225, -0.003, 0.565), (s * 0.226, -0.004, 0.535), (s * 0.227, -0.004, 0.512)],
             [0.023, 0.031, 0.029, 0.014], mat_, w_arm, seg=12, sub=3)
        limb([(s * 0.212, -0.018, 0.572), (s * 0.204, -0.038, 0.548), (s * 0.204, -0.042, 0.532)], [0.012, 0.011, 0.008], mat_,
             bone(f'hand.{n}'), seg=8, sub=3)


def p_neck(mat_):
    limb([(0, 0.004, 0.975), (0, 0.002, 1.035), (0, 0, 1.09)], [0.047, 0.043, 0.045], mat_,
         lambda co: mix('neck', 'chest', 1 - smooth(0.98, 1.04, co.z)), seg=18)


def head_points(shape, grow=0.0):
    rx, ry, rz = HEAD_R

    def pt(phi, th):
        """phi — от макушки, th — вокруг (0 — лицо)."""
        x = math.sin(phi) * math.sin(th)
        y = -math.sin(phi) * math.cos(th)
        z = math.cos(phi)
        jaw = max(0.0, -z)
        kx = 1.0
        if shape == 0:
            kx = 1 - 0.14 * jaw ** 2
        elif shape == 1:
            kx = 1 - 0.26 * jaw ** 1.6
        else:
            kx = 1 - 0.02 * jaw + 0.05 * math.sin(math.pi * min(1.0, jaw * 1.3))
        kz = 1.0
        if shape == 1 and z < 0:
            kz = 1.07
        if shape == 2 and z < -0.75:
            z = -0.75 - (-(z) - 0.75) * 0.45
        return Vector((x * (rx + grow) * kx, y * (ry + grow), z * (rz + grow) * kz)) + HEAD_C
    return pt


def surf(x, z, off=0.0):
    """Точка на лице: по x и высоте z найти y передней поверхности головы."""
    rx, ry, rz = HEAD_R
    q = 1 - (x / rx) ** 2 - ((z - HEAD_C.z) / rz) ** 2
    return Vector((x, -ry * math.sqrt(max(0.02, q)) - off, z))


def p_head(shape, mat_):
    pt = head_points(shape)
    n, m = 40, 24
    rings = [[pt(math.pi * j / m, 2 * math.pi * i / n) for i in range(n)] for j in range(1, m)]
    reg(lib.loft('head', rings, mat_, sharp=180), bone('head'))
    for s in (1, -1):
        e = lib.ellipsoid('ear', (0.020, 0.032, 0.040), HEAD_C + Vector((s * 0.147, 0.008, -0.012)), mat_, 12, 8)
        reg(e, bone('head'))
    reg(lib.ellipsoid('nose', (0.019, 0.018, 0.021), surf(0, 1.150, 0.003), mat_, 12, 8), bone('head'))


def on_face(name, x, z, rx, rz, mat_, off=0.002, depth=0.008, tilt=0.0):
    p = surf(x, z, off)
    n = Vector((p.x / HEAD_R[0] ** 2, p.y / HEAD_R[1] ** 2, (p.z - HEAD_C.z) / HEAD_R[2] ** 2)).normalized()
    o = lib.ellipsoid(name, (rx, depth, rz), p, mat_, 14, 10)
    o.rotation_mode = 'QUATERNION'
    o.rotation_quaternion = Vector((0, -1, 0)).rotation_difference(n) @ Quaternion((0, 1, 0), tilt)
    return reg(o, bone('head'))


def arc(x0, z, half, sag, r, mat_, off=0.004, n=9):
    pts = []
    for i in range(n):
        u = i / (n - 1) * 2 - 1
        pts.append(surf(x0 + u * half, z + sag * (u * u - 0.5), off))
    return reg(lib.tube('arc', pts, [r * (0.6 + 0.4 * (1 - abs(i / (n - 1) * 2 - 1))) for i in range(n)], mat_, seg=6), bone('head'))


def p_face(kind):
    dark = M('eye', '#2a2024', rough=0.25)
    white = M('eyew', '#f6f4f0', rough=0.3)
    lip = M('lip', '#8a3f42', rough=0.5)
    blush = M('blush', '#e58a80', rough=0.9)
    teeth = M('teeth', '#f4efe8', rough=0.4)
    iris = [None, '#4a6f8a', None, '#5a7a4a', '#6a4630', None][kind]
    for s in (1, -1):
        x = s * 0.053
        if kind == 2:       # смеющиеся глаза дугами
            arc(x, 1.190, 0.023, -0.016, 0.0048, dark)
            continue
        if iris:
            on_face('ew', x, 1.190, 0.024, 0.027, white, 0.0, 0.007)
            on_face('ir', x - s * 0.001, 1.188, 0.0155, 0.018, M('iris' + iris[1:], iris, rough=0.25), 0.005, 0.005)
            on_face('pu', x - s * 0.001, 1.188, 0.008, 0.01, dark, 0.009, 0.004)
        else:
            on_face('eye', x, 1.188, 0.0165, 0.022, dark, 0.001, 0.008)
        on_face('hl', x + 0.005, 1.197, 0.0048, 0.0058, white, 0.0115 if iris else 0.0085, 0.003)
        if kind in (3, 4):
            arc(x, 1.214 if kind == 3 else 1.207, 0.025, -0.011, 0.0038, dark, 0.009)
        if kind == 3:
            reg(lib.tube('lash', [surf(x + s * 0.02, 1.208, 0.008), surf(x + s * 0.034, 1.217, 0.006)], [0.0035, 0.001], dark, seg=5), bone('head'))
    for s in (1, -1):
        on_face('bl', s * 0.088, 1.140, 0.022, 0.012, blush, -0.0055, 0.008)
    if kind in (0, 3):
        arc(0, 1.108, 0.031, 0.022, 0.0047, lip)
    elif kind in (1, 2):       # широкая улыбка
        pts = [surf(u * 0.036, 1.118, 0.003) for u in (-1, -0.5, 0, 0.5, 1)]
        low = [surf(u * 0.034, 1.118 - 0.026 * (1 - u * u), 0.003) for u in (1, 0.5, 0, -0.5, -1)]
        poly = pts + low[1:-1]
        bm = bmesh.new()
        front = [bm.verts.new(p + Vector((0, -0.002, 0))) for p in poly]
        bm.faces.new(front)
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        if bm.faces[:][0].normal.y > 0:
            bmesh.ops.reverse_faces(bm, faces=bm.faces)
        reg(lib.obj_from_bm(bm, 'mouth', lip, smooth=False), bone('head'))
        arc(0, 1.112, 0.026, 0.004, 0.0046, teeth, 0.007)
    elif kind == 4:
        arc(0.008, 1.105, 0.024, 0.008, 0.0046, lip)
    else:
        arc(0, 1.106, 0.020, 0.004, 0.0048, lip)


def p_brows(kind, mat_):
    for s in (1, -1):
        x = s * 0.054
        if kind == 0:
            arc(x, 1.236, 0.026, -0.008, 0.0055, mat_, 0.005)
        elif kind == 1:
            arc(x, 1.240, 0.027, -0.018, 0.0045, mat_, 0.005)
        else:
            pts = [surf(x - s * 0.028, 1.227, 0.005), surf(x, 1.236, 0.006), surf(x + s * 0.028, 1.239, 0.005)]
            reg(lib.tube('brow', pts, [0.0085, 0.0082, 0.004], mat_, seg=7), bone('head'))


def hair_cap(mat_, line, thick, shape=0, n=48, m=14, bump=None, name='hair'):
    """Шапка волос по поверхности головы. line(th) — нижняя граница (высота в долях радиуса), thick(phi, th) — толщина."""
    base = head_points(shape)

    def at(phi, th, t):
        p = base(phi, th)
        nrm = (p - HEAD_C).normalized()
        d = thick(phi, th, t)
        if bump:
            d += bump(phi, th)
        return p + nrm * d
    rings = [[at(0.001 + 0.004, 2 * math.pi * i / n, 0) for i in range(n)]]
    for j in range(1, m + 1):
        t = j / m
        ring = []
        for i in range(n):
            th = 2 * math.pi * i / n
            lim = math.acos(max(-0.98, min(0.98, line(th))))
            ring.append(at(lim * t, th, t))
        rings.append(ring)
    edge = []
    for i in range(n):
        th = 2 * math.pi * i / n
        lim = math.acos(max(-0.98, min(0.98, line(th))))
        p = base(lim * 0.985, th)
        edge.append(p + (p - HEAD_C).normalized() * 0.001)
    rings.append(edge)
    return reg(lib.loft(name, rings, mat_, cap=(True, False), sharp=75), bone('head'))


def hairline(front, side, back):
    def line(th):
        f = math.cos(th)
        if f >= 0:
            k = smooth(0.25, 0.85, f)
            return side + (front - side) * k
        k = smooth(0.1, 0.8, -f)
        return side + (back - side) * k
    return line


def clumps(mat_, pts, r, seed):
    rnd = random.Random(seed)
    for p in pts:
        k = rnd.uniform(0.85, 1.2)
        reg(lib.ellipsoid('curl', (r * k, r * k, r * k), p, mat_, 10, 7), bone('head'))


HAIRS = ('crop', 'side', 'buzz', 'quiff', 'curly', 'bob', 'long', 'bun', 'ponytail', 'pigtails', 'afro', 'messy', 'sweep', 'wavy')


def p_hair(kind, mat_):
    flat = lambda d: (lambda phi, th, t: d * (1 - 0.45 * smooth(0.82, 1.0, t)))
    if kind == 'crop':
        hair_cap(mat_, hairline(0.56, 0.12, -0.42), flat(0.015))
    elif kind == 'buzz':
        hair_cap(mat_, hairline(0.62, 0.18, -0.45), flat(0.005))
    elif kind == 'side':
        line = lambda th: hairline(0.55, 0.08, -0.45)(th) - 0.16 * smooth(0.0, 0.9, math.sin(th)) * max(0.0, math.cos(th))
        hair_cap(mat_, line, lambda phi, th, t: 0.016 + 0.022 * max(0.0, math.cos(th - 0.5)) * math.sin(min(phi * 1.7, math.pi)))
    elif kind == 'quiff':
        hair_cap(mat_, hairline(0.64, 0.12, -0.42),
                 lambda phi, th, t: 0.012 + 0.06 * max(0.0, math.cos(th)) ** 3 * max(0.0, math.sin(min(phi * 2.1, math.pi))))
    elif kind == 'sweep':
        line = lambda th: hairline(0.60, 0.1, -0.5)(th)
        hair_cap(mat_, line, lambda phi, th, t: 0.02 + 0.018 * math.sin(th * 5 + phi * 6) * 0.4 + 0.02 * max(0.0, -math.sin(th)) * (1 - t))
    elif kind == 'curly':
        hair_cap(mat_, hairline(0.55, 0.02, -0.5), flat(0.02))
        base = head_points(0, 0.028)
        pts = []
        for j in range(6):
            phi = 0.18 + j * 0.3
            k = max(3, int(16 * math.sin(phi)))
            for i in range(k):
                th = 2 * math.pi * (i + 0.5 * (j % 2)) / k
                p = base(phi, th)
                if (p.z - HEAD_C.z) / HEAD_R[2] > hairline(0.55, 0.05, -0.45)(th) + 0.05:
                    pts.append(p)
        clumps(mat_, pts, 0.034, 3)
    elif kind == 'afro':
        hair_cap(mat_, hairline(0.58, 0.02, -0.42),
                 lambda phi, th, t: (0.075 - 0.05 * smooth(0.7, 1.0, t)),
                 bump=lambda phi, th: 0.006 * math.sin(phi * 17) * math.sin(th * 13))
    elif kind == 'messy':
        rnd = random.Random(5)
        hair_cap(mat_, hairline(0.54, 0.05, -0.45), flat(0.02), bump=lambda phi, th: 0.008 * math.sin(th * 7 + phi * 3) * math.sin(phi * 9))
        for i in range(22):
            th = rnd.uniform(-math.pi, math.pi)
            phi = rnd.uniform(0.15, 0.85)
            p = head_points(0, 0.018)(phi, th)
            tip = p + (p - HEAD_C).normalized() * 0.045 + Vector((rnd.uniform(-.02, .02), rnd.uniform(-.02, .02), 0.005))
            reg(lib.tube('spike', [p - (p - HEAD_C).normalized() * 0.015, tip], [0.022, 0.002], mat_, seg=6), bone('head'))
    elif kind == 'bob':
        hair_cap(mat_, hairline(0.40, -0.80, -0.82), lambda phi, th, t: 0.022 + 0.022 * smooth(0.55, 0.95, t) * (1 - smooth(-0.1, 0.5, math.cos(th))))
    elif kind in ('long', 'wavy'):
        hair_cap(mat_, hairline(0.52, -0.55, -0.7), lambda phi, th, t: 0.022)
        wav = kind == 'wavy'
        n = 22
        rings = []
        for j in range(12):
            t = j / 11
            z = 1.17 - 0.27 * t
            outer, inner = [], []
            for i in range(n):
                a = math.radians(-105 + 210 * i / (n - 1))   # вокруг затылка
                r = 0.162 - 0.02 * t + (0.012 * math.sin(t * 11 + a * 4) if wav else 0)
                outer.append((math.sin(a) * r * 1.02, math.cos(a) * r * 0.9 + 0.01, z))
                inner.append((math.sin(a) * (r - 0.035), math.cos(a) * (r - 0.05) + 0.01, z))
            rings.append(outer + list(reversed(inner)))
        reg(lib.loft('curtain', rings, mat_, sharp=75), lambda co: mix('head', 'chest', 1 - smooth(0.98, 1.10, co.z)))
    elif kind == 'bun':
        hair_cap(mat_, hairline(0.55, 0.06, -0.55), flat(0.016))
        reg(lib.ellipsoid('bun', (0.07, 0.065, 0.062), HEAD_C + Vector((0, 0.075, 0.165)), mat_, 20, 14), bone('head'))
    elif kind == 'ponytail':
        hair_cap(mat_, hairline(0.54, 0.05, -0.45), flat(0.018))
        pts = [HEAD_C + Vector(v) for v in ((0, 0.11, 0.09), (0, 0.19, 0.07), (0, 0.215, -0.04), (0, 0.19, -0.16), (0, 0.175, -0.22))]
        reg(lib.tube('tail', pts, [0.035, 0.052, 0.046, 0.028, 0.006], mat_, seg=14), bone('head'))
        reg(lib.ellipsoid('tie', (0.04, 0.03, 0.04), HEAD_C + Vector((0, 0.14, 0.085)), mat_, 12, 8), bone('head'))
    elif kind == 'pigtails':
        hair_cap(mat_, hairline(0.45, -0.05, -0.45), flat(0.018))
        for s in (1, -1):
            pts = [HEAD_C + Vector(v) for v in ((s * 0.13, 0.05, 0.03), (s * 0.205, 0.06, 0.0), (s * 0.215, 0.05, -0.1), (s * 0.19, 0.04, -0.18))]
            reg(lib.tube('pig', pts, [0.03, 0.05, 0.036, 0.008], mat_, seg=12), bone('head'))


def p_beard(kind, mat_):
    if kind in ('full', 'goatee'):
        base = head_points(0)
        n, m = 28, 8
        rings = []
        half = math.radians(98 if kind == 'full' else 34)
        for j in range(m + 1):
            t = j / m
            outer, inner = [], []
            for i in range(n):
                u = i / (n - 1) * 2 - 1
                th = u * half
                top = (-0.28 - 0.0 * u + 0.30 * abs(u) ** 3) if kind == 'full' else -0.60
                top_phi = math.acos(top)
                phi = top_phi + (math.pi * 0.975 - top_phi) * t
                p = base(phi, th)
                nrm = (p - HEAD_C).normalized()
                d = 0.014 * math.sin(math.pi * min(0.95, 0.15 + t * 0.8)) + 0.004
                d *= 1 - 0.6 * abs(u) ** 4
                outer.append(p + nrm * d)
                inner.append(p - nrm * 0.004)
            rings.append(outer + list(reversed(inner)))
        reg(lib.loft('beard', rings, mat_, sharp=70), bone('head'))
    if kind in ('mustache', 'full', 'goatee'):
        for s in (1, -1):
            pts = [surf(0, 1.130, 0.008), surf(s * 0.026, 1.130, 0.012), surf(s * 0.05, 1.118, 0.005)]
            reg(lib.tube('must', pts, [0.008, 0.011, 0.003], mat_, seg=8), bone('head'))


GLASSES = ('round', 'square', 'half')


def p_glasses(kind):
    frame = M('frame_' + kind, {'round': '#2b2d33', 'square': '#5a2f2a', 'half': '#9aa0ab'}[kind], rough=0.3, metal=0.4)
    for s in (1, -1):
        c = surf(s * 0.053, 1.188, 0.019)
        pts = []
        for i in range(25):
            a = 2 * math.pi * i / 24
            ca, sa = math.cos(a), math.sin(a)
            if kind == 'square':
                x = 0.036 * math.copysign(abs(ca) ** 0.45, ca)
                z = 0.027 * math.copysign(abs(sa) ** 0.45, sa)
            elif kind == 'half':
                x, z = 0.036 * ca, 0.022 * sa if sa < 0 else 0.008 * sa
            else:
                x, z = 0.033 * ca, 0.033 * sa
            pts.append(c + Vector((x, 0.006 * (x / 0.036) ** 2 * (1 if x * s > 0 else 0.3), z)))
        reg(lib.tube('rim', pts, 0.0042, frame, seg=6, cap=False), bone('head'))
        reg(lib.tube('temple', [c + Vector((s * 0.034, 0.004, 0.006)), Vector((s * 0.150, -0.06, 1.200)), Vector((s * 0.157, 0.012, 1.188))],
                     0.0036, frame, seg=6), bone('head'))
    reg(lib.tube('bridge', [surf(-0.02, 1.192, 0.022), surf(0, 1.198, 0.028), surf(0.02, 1.192, 0.022)], 0.0036, frame, seg=6), bone('head'))


def p_headphones():
    dark = M('hp', '#2c2f36', rough=0.4)
    pad = M('hppad', '#c7615a', rough=0.8)
    pts = [HEAD_C + Vector((0.175 * math.cos(a), 0.01, 0.19 * math.sin(a))) for a in [math.pi * i / 16 for i in range(17)]]
    reg(lib.tube('band', pts, 0.012, dark, seg=8), bone('head'))
    for s in (1, -1):
        reg(lib.ellipsoid('cup', (0.030, 0.050, 0.058), HEAD_C + Vector((s * 0.170, 0.008, -0.008)), dark, 16, 10), bone('head'))
        reg(lib.ellipsoid('pad', (0.012, 0.042, 0.050), HEAD_C + Vector((s * 0.150, 0.008, -0.008)), pad, 16, 10), bone('head'))


def p_collar(sex, mat_):
    """Воротник, планка с пуговицами и манжеты."""
    band = [(0.0545 * math.cos(a), 0.0505 * math.sin(a) + 0.002, 0) for a in [2 * math.pi * i / 28 for i in range(28)]]
    reg(lib.loft('band', [[(x, y, 1.012) for x, y, _ in band], [(x * 0.95, y * 0.95, 1.040) for x, y, _ in band]], mat_, cap=(False, False)),
        bone('chest'))
    fy = lambda z: torso_front(sex, z)
    for s in (1, -1):
        pts = [(s * 0.004, -0.052, 1.030), (s * 0.050, -0.046, 1.022), (s * 0.070, fy(0.975) - 0.010, 0.972),
               (s * 0.030, fy(0.958) - 0.010, 0.953)]
        bm = bmesh.new()
        a = [bm.verts.new(p) for p in pts]
        b = [bm.verts.new((p[0], p[1] + 0.008, p[2] - 0.001)) for p in pts]
        bm.faces.new(a)
        bm.faces.new(list(reversed(b)))
        for i in range(4):
            j = (i + 1) % 4
            bm.faces.new((a[i], b[i], b[j], a[j]))
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        reg(lib.obj_from_bm(bm, 'flap', mat_, smooth=False), w_torso)
    zs = [0.64 + i * 0.03 for i in range(11)]
    rings = [[(-0.012, fy(z) - 0.0025, z), (0.012, fy(z) - 0.0025, z), (0.012, fy(z) + 0.004, z), (-0.012, fy(z) + 0.004, z)] for z in zs]
    reg(lib.loft('placket', rings, mat_, sharp=30), w_torso)
    btn = M('button', '#cfc9bd', rough=0.3)
    for z in (0.69, 0.755, 0.82, 0.885):
        reg(lib.ellipsoid('btn', (0.0065, 0.004, 0.0065), (0, fy(z) - 0.0065, z), btn, 8, 6), w_torso)


def p_cuffs(mat_, sex):
    k = 0.92 if sex == 'f' else 1.0
    for s in (1, -1):
        limb([(s * 0.2195, 0, 0.622), (s * 0.2215, 0, 0.596)], [0.0345 * k, 0.0335 * k], mat_, w_arm, sub=2)


def p_tie(sex, mat_):
    fy = lambda z: torso_front(sex, z)
    reg(lib.ellipsoid('knot', (0.017, 0.012, 0.018), (0, -0.075, 0.985), mat_, 10, 8), w_torso)
    prof = [(0.975, 0.010), (0.95, 0.015), (0.90, 0.021), (0.84, 0.026), (0.78, 0.030), (0.72, 0.033), (0.685, 0.022), (0.665, 0.002)]
    rings = []
    for z, w in prof:
        y = fy(z) - 0.011
        rings.append([(-w, y, z), (0, y - 0.005, z), (w, y, z), (0, y + 0.006, z)])
    reg(lib.loft('tie', rings, mat_, sharp=40), w_torso)


def p_bowtie(sex, mat_):
    y = -0.074
    for s in (1, -1):
        reg(lib.loft('bow', [[(s * 0.008, y, 0.984), (s * 0.008, y - 0.012, 0.992), (s * 0.008, y, 1.0), (s * 0.008, y + 0.008, 0.992)],
                             [(s * 0.052, y - 0.004, 0.966), (s * 0.052, y - 0.012, 0.992), (s * 0.052, y - 0.004, 1.018),
                              (s * 0.052, y + 0.008, 0.992)]], mat_, sharp=40), bone('chest'))
    reg(lib.ellipsoid('knot', (0.012, 0.012, 0.014), (0, y - 0.008, 0.992), mat_, 10, 8), bone('chest'))


def p_jacket(sex, mat_):
    p_torso(sex, mat_, grow=0.011, z0=0.575, z1=1.015, open_v=0.6)
    p_sleeves(mat_, sex, grow=0.0085)
    fy = lambda z: torso_front(sex, z)
    for s in (1, -1):    # лацканы
        pts = [(s * 0.052, -0.060, 1.010), (s * 0.090, fy(0.95) - 0.016, 0.955), (s * 0.052, fy(0.87) - 0.018, 0.868),
               (s * 0.014, fy(0.755) - 0.016, 0.760), (s * 0.040, fy(0.90) - 0.020, 0.915)]
        bm = bmesh.new()
        a = [bm.verts.new(p) for p in pts]
        b = [bm.verts.new((p[0], p[1] + 0.008, p[2])) for p in pts]
        bm.faces.new(a)
        bm.faces.new(list(reversed(b)))
        for i in range(len(pts)):
            j = (i + 1) % len(pts)
            bm.faces.new((a[i], b[i], b[j], a[j]))
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        reg(lib.obj_from_bm(bm, 'lapel', mat_, smooth=False), w_torso)


def p_vest(sex, mat_):
    p_torso(sex, mat_, grow=0.007, z0=0.615, z1=0.995, open_v=0.45)


def pelvis_ring(z, rx, ry):
    return superring(rx, ry, z, 40, 2.3)


def p_pants(sex, mat_):
    w = 1.04 if sex == 'f' else 1.0
    rings = [pelvis_ring(z, rx * w, ry) for z, rx, ry in ((0.515, .055, .045), (0.545, .105, .075), (0.59, .116, .086), (0.628, .112, .082))]
    if sex == 'f':
        rings[-1] = pelvis_ring(0.64, .105, .078)
    reg(lib.loft('pelvis', rings, mat_, sharp=60), lambda co: {'hips': 1.0})
    for s in (1, -1):
        path = [(s * 0.058, 0, 0.60), (s * 0.068, 0, 0.53), (s * 0.080, 0, 0.42), (s * 0.086, 0, 0.335), (s * 0.089, 0, 0.21), (s * 0.090, 0, 0.078)]
        radii = [0.060, 0.063, 0.052, 0.045, 0.040, 0.036]
        if sex == 'f':
            radii = [0.062, 0.060, 0.047, 0.039, 0.034, 0.030]
        limb(path, radii, mat_, w_leg, seg=16)


def p_skirt(mat_):
    rings = [pelvis_ring(z, rx, ry) for z, rx, ry in ((0.648, .100, .075), (0.60, .122, .092), (0.53, .134, .103), (0.46, .142, .110),
                                                       (0.405, .148, .116))]
    rings += [pelvis_ring(0.408, .132, .100)]
    reg(lib.loft('skirt', rings, mat_, cap=(True, True), sharp=50), w_skirt)


def p_legs(mat_):
    for s in (1, -1):
        limb([(s * 0.070, 0, 0.56), (s * 0.082, 0, 0.42), (s * 0.086, 0, 0.335), (s * 0.089, -0.0, 0.22), (s * 0.090, 0, 0.07)],
             [0.047, 0.040, 0.033, 0.032, 0.022], mat_, w_leg, seg=14)


def p_shoes(mat_):
    for s in (1, -1):
        n = 'L' if s > 0 else 'R'
        x = s * 0.090
        rings = []
        for y, w, h in ((0.052, .022, .050), (0.040, .040, .074), (0.008, .044, .088), (-0.028, .046, .066), (-0.072, .048, .052),
                        (-0.103, .040, .042), (-0.118, .020, .028)):
            ring = []
            for i in range(20):
                a = 2 * math.pi * i / 20
                c, sn = math.cos(a), math.sin(a)
                rx = w * math.copysign(abs(c) ** 0.8, c)
                rz = h / 2 * math.copysign(abs(sn) ** 0.7, sn)
                ring.append((x + rx, y, h / 2 + rz + 0.004))
            rings.append(ring)
        reg(lib.loft('shoe', rings, mat_, sharp=55), bone(f'foot.{n}'))
        sole = [[(x + w * math.cos(a), y - 0.02 + d * math.sin(a), z) for a in [2 * math.pi * i / 24 for i in range(24)]]
                for z, w, d, y in ((0.0, .048, .087, -0.012), (0.016, .049, .089, -0.012))]
        reg(lib.loft('sole', sole, M('sole', '#3a3230', rough=0.7)), bone(f'foot.{n}'))


def p_belt(sex):
    leather = M('leather', '#3a2b25', rough=0.45)
    w = 1.04 if sex == 'f' else 1.0
    reg(lib.loft('belt', [superring(.1145 * w, .0845, 0.600, 40, 2.3), superring(.1145 * w, .0845, 0.632, 40, 2.3)], leather, cap=(False, False)),
        lambda co: {'hips': 1.0})
    reg(lib.box('buckle', (0.034, 0.01, 0.028), (0, -0.0875, 0.616), M('buckle', '#c9a95c', rough=0.25, metal=0.9), 0.004),
        lambda co: {'hips': 1.0})


def p_phone():
    reg(lib.box('handset', (0.035, 0.035, 0.14), (-0.194, -0.01, 0.555), M('pblack', '#202228', rough=0.4), 0.014,
                rot=(math.radians(20), 0, 0)), bone('prop.R'))


def p_cup():
    cer = M('pcup', '#e9e4da', rough=0.25)
    coffee = M('pcoffee', '#4a2f22', rough=0.3)
    x = -0.224
    reg(lib.cyl('cup', 0.028, 0.07, (x + 0.02, -0.045, 0.545), cer, seg=16), bone('prop.R'))
    reg(lib.cyl('liquid', 0.023, 0.004, (x + 0.02, -0.045, 0.578), coffee, seg=16, bevel=0), bone('prop.R'))


def p_bun():
    bread = M('bread', '#c98a45', rough=0.8)
    reg(lib.ellipsoid('bread', (0.04, 0.035, 0.028), (-0.204, -0.045, 0.545), bread, 14, 10), bone('prop.R'))
    reg(lib.ellipsoid('filling', (0.042, 0.037, 0.007), (-0.204, -0.045, 0.543), M('salad', '#6f9a4a', rough=0.7), 14, 8), bone('prop.R'))


# ====================================================================== перечень деталей
def part_list():
    """имя -> (функция, слой фотографии или None, красится ли)."""
    out = {}
    for sh in range(3):
        out[f'head{sh}'] = (lambda sh=sh: (p_head(sh, TINT()), p_neck(TINT()), p_hands(TINT())), 'head', True)
    for i in range(6):
        out[f'face{i}'] = (lambda i=i: p_face(i), 'face', False)
    for i in range(3):
        out[f'brows{i}'] = (lambda i=i: p_brows(i, TINT()), 'brows', True)
    for h in HAIRS:
        out[f'hair_{h}'] = (lambda h=h: p_hair(h, TINT()), 'hair', True)
    for b in ('full', 'goatee', 'mustache'):
        out[f'beard_{b}'] = (lambda b=b: p_beard(b, TINT()), 'beard', True)
    for g in GLASSES:
        out[f'glasses_{g}'] = (lambda g=g: p_glasses(g), 'glasses', False)
    out['headphones'] = (p_headphones, None, False)
    for sex in 'mf':
        out[f'shirt_{sex}'] = (lambda sex=sex: (cyl_uv(p_torso(sex, TINT())), [cyl_uv(o) for o in sleeves_of(sex, False)]), 'shirt', True)
        out[f'tee_{sex}'] = (lambda sex=sex: (cyl_uv(p_torso(sex, TINT())), [cyl_uv(o) for o in sleeves_of(sex, True)]), 'shirt', True)
        out[f'arms_{sex}'] = (lambda sex=sex: bare_arms(sex), None, True)
        out[f'collar_{sex}'] = (lambda sex=sex: p_collar(sex, TINT()), 'collar', True)
        out[f'cuffs_{sex}'] = (lambda sex=sex: p_cuffs(TINT(), sex), None, True)
        out[f'tie_{sex}'] = (lambda sex=sex: p_tie(sex, TINT()), 'tie', True)
        out[f'bowtie_{sex}'] = (lambda sex=sex: p_bowtie(sex, TINT()), 'tie', True)
        out[f'jacket_{sex}'] = (lambda sex=sex: p_jacket(sex, TINT()), 'jacket', True)
        out[f'vest_{sex}'] = (lambda sex=sex: p_vest(sex, TINT()), 'jacket', True)
        out[f'pants_{sex}'] = (lambda sex=sex: p_pants(sex, TINT()), None, True)
        out[f'belt_{sex}'] = (lambda sex=sex: p_belt(sex), None, False)
    out['skirt'] = (lambda: p_skirt(TINT()), None, True)
    out['legs'] = (lambda: p_legs(TINT()), None, True)
    out['shoes'] = (lambda: p_shoes(TINT()), None, True)
    out['prop_phone'] = (p_phone, None, False)
    out['prop_cup'] = (p_cup, None, False)
    out['prop_bun'] = (p_bun, None, False)
    return out


def sleeves_of(sex, short):
    n = len(_parts)
    p_sleeves(TINT(), sex, short)
    return [o for o, _ in _parts[n:]]


def bare_arms(sex):
    k = 0.9 if sex == 'f' else 1.0
    for s in (1, -1):
        limb([(s * 0.190, 0, 0.84), (s * 0.200, 0, 0.765), (s * 0.211, 0, 0.675), (s * 0.221, 0, 0.595)],
             [0.035 * k, 0.033 * k, 0.029 * k, 0.022 * k], TINT(), w_arm)


# ====================================================================== сборка и экспорт
def bind(rig):
    """Склеить детали в одну сетку, назначить веса, привязать к скелету."""
    bpy.context.view_layer.update()
    for o, weight in _parts:
        o.data.transform(o.matrix_world)
        o.matrix_world = Matrix.Identity(4)
        for name, _, _ in BONES:
            o.vertex_groups.new(name=name)
        for v in o.data.vertices:
            for name, w in weight(v.co).items():
                o.vertex_groups[name].add([v.index], w, 'REPLACE')
    bpy.ops.object.select_all(action='DESELECT')
    for o, _ in _parts:
        o.select_set(True)
    body = _parts[0][0]
    bpy.context.view_layer.objects.active = body
    if len(_parts) > 1:
        bpy.ops.object.join()
    body = bpy.context.view_layer.objects.active
    if body.data.uv_layers:
        body.data.uv_layers.active_index = 0
    body.parent = rig
    mod = body.modifiers.new('rig', 'ARMATURE')
    mod.object = rig
    return body


def build_model(name, fn):
    lib.reset()
    _parts.clear()
    fn()
    rig = make_armature()
    bind(rig)
    animate(rig)
    os.makedirs(OUT, exist_ok=True)
    bpy.ops.export_scene.gltf(filepath=os.path.join(OUT, name + '.glb'), export_format='GLB', export_yup=True,
                              export_animations=True, export_animation_mode='NLA_TRACKS', export_force_sampling=True,
                              export_apply=False, export_cameras=False, export_lights=False, export_def_bones=False,
                              export_optimize_animation_size=True, export_optimize_animation_keep_anim_armature=False)


# ---------------- фотографии ----------------
def photo_setup():
    lib.setup_render(128, 144, 16)
    sun = bpy.data.objects['sun'].data
    sun.energy = 1.7
    sun.angle = 0.9
    bpy.context.scene.world.node_tree.nodes['Background'].inputs['Strength'].default_value = 0.62
    lib.camera((0, 0, 1.135), 0.49, yaw=12, pitch=6)


def stripes(o_list, file):
    for o in o_list:
        m = lib.mat('pat_' + file, '#ffffff', rough=0.75, tex=os.path.join(TEX, file))
        o.data.materials[0] = m


def photo(name, layer, parts):
    """Слой фотографии: деталь, а всё, что перед ней, вырезается (holdout)."""
    lib.reset()
    holds = {'head': [], 'shirt': ['head0'], 'collar': ['head0'], 'tie': ['head0'], 'jacket': ['head0'], 'face': ['head0'],
             'brows': ['head0'], 'beard': ['head0'], 'glasses': ['head0'], 'hair': ['head0', 'shirt_m']}[layer]
    _parts.clear()
    parts[name][0]()
    mine = [o for o, _ in _parts]
    others = []
    for h in holds:
        _parts.clear()
        parts[h][0]()
        others += [o for o, _ in _parts]
    for o in others:
        o.is_holdout = True
    variants = [('', None)]
    if layer == 'shirt':
        variants += [('_stripes', 'pat_stripes.png'), ('_check', 'pat_check.png'), ('_dots', 'pat_dots.png')]
    photo_setup()
    for suffix, tex in variants:
        if tex:
            stripes([o for o in mine if o.name in o.name], tex)
        lib.render(os.path.join(PHOTO, name + suffix + '.png'))


def patterns():
    import numpy as np
    from PIL import Image
    os.makedirs(TEX, exist_ok=True)
    n = 64
    a = np.full((n, n), 255, np.uint8)
    a[:, :12] = 168
    a[:, 32:36] = 200
    Image.fromarray(a).convert('RGB').save(os.path.join(TEX, 'pat_stripes.png'))
    b = np.full((n, n), 255.0)
    b[:, :20] *= 0.76
    b[:20, :] *= 0.76
    b[:, 40:43] *= 0.82
    b[40:43, :] *= 0.82
    Image.fromarray(b.astype(np.uint8)).convert('RGB').save(os.path.join(TEX, 'pat_check.png'))
    y, x = np.mgrid[0:n, 0:n]
    c = np.full((n, n), 255, np.uint8)
    for cx, cy in ((16, 16), (48, 48)):
        c[(x - cx) ** 2 + (y - cy) ** 2 < 49] = 165
    Image.fromarray(c).convert('RGB').save(os.path.join(TEX, 'pat_dots.png'))


def main():
    args = sys.argv[1:]
    only = args[args.index('--only') + 1].split(',') if '--only' in args else None
    patterns()
    parts = part_list()
    for name, (fn, layer, tint) in parts.items():
        if only and name not in only:
            continue
        if '--no-models' not in args:
            build_model(name, fn)
        if layer and '--no-photos' not in args:
            photo(name, layer, parts)
        print('готово:', name, flush=True)


if __name__ == '__main__':
    main()
