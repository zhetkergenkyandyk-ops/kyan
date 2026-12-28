"""Зверята из закруглённых кубиков: каждая деталь — свой .glb на общем скелете с общими анимациями,
плюс слои для фотографий (резюме и список команды). Пишет и scripts/species.lua.
  python animals.py [--only part1,part2] [--no-models] [--no-photos]

Голова зверя со своими ушами, мордочкой, лапами и хвостом раскрашена в самой модели.
Одежду, глаза, очки и прочее игра добавляет отдельными деталями, одежду красит (albedo_color).
Фотография складывается из тех же деталей, поэтому всегда совпадает со зверем.
Координаты Blender: персонаж смотрит в -Y (в движке это +Z).
"""
import math
import os
import sys

import bpy  # noqa: F401
import bmesh
from mathutils import Matrix, Quaternion, Vector

import lib

OUT = os.path.join(lib.GAME, 'models', 'animals')
PHOTO = os.path.join(lib.GAME, 'ui', 'face')
TEX = os.path.join(lib.GAME, 'tex')

HC = Vector((0, 0, 1.195))                 # центр головы
HH = Vector((0.190, 0.165, 0.170))         # половины размеров головы
HR = 0.070                                 # радиус скругления головы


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
        p['arm.R'] = (-67, 36, -38)
        p['fore.R'] = (-135, -25, -7)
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
        p['arm.R'] = (-14 - 46 * up, 8 + 19 * up, 17 * up)
        p['fore.R'] = (-72 - 11 * up, -3 * up, 7 * up)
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
                p[f'arm.{n}'] = (-105 - 12 * up, -55 * k, 0)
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
            p[f'arm.{n}'] = (-140, -50 * k, 0)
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


# ====================================================================== формы
def cyl_uv(o, su=10.0, sv=10.0):
    """UV вокруг тела — для полосок и клетки на рубашке."""
    me = o.data
    uv = me.uv_layers.get('UVMap') or me.uv_layers.new(name='UVMap')
    for poly in me.polygons:
        us = []
        for li in poly.loop_indices:
            co = me.vertices[me.loops[li].vertex_index].co
            cx = 0.0 if abs(co.x) < 0.158 or co.z > 0.95 else math.copysign(0.20, co.x)
            us.append(math.atan2(co.x - cx, -co.y) / (2 * math.pi))
        if max(us) - min(us) > 0.5:
            us = [u + 1 if u < 0 else u for u in us]
        for li, u in zip(poly.loop_indices, us):
            co = me.vertices[me.loops[li].vertex_index].co
            uv.data[li].uv = (u * su, co.z * sv)


_parts = []


def reg(o, weight):
    _parts.append((o, weight))
    return o


def M(name, color='#ffffff', rough=0.8, **k):
    return lib.mat(name, color, rough=rough, **k)


def TINT():
    """Белый материал: цвет задаст игра."""
    return M('tint', '#f4f4f4')


def C(color, rough=0.82):
    return M('c' + color[1:] + str(int(rough * 100)), color, rough=rough)


def _axis(h, r, k=4):
    """Отсчёты по оси: частые на скруглении, редкие на плоской части."""
    c = [h - r + r * math.tan(math.radians(45 * i / k)) for i in range(k + 1)]
    flat = h - r
    mid = [-flat + 2 * flat * i / 4 for i in range(1, 4)] if flat > 0.004 else []
    return [-v for v in reversed(c)] + mid + c


def rbox(center, half, r, mat_, weight, name='box', rot=None):
    """Закруглённый кубик: настоящий прямоугольный блок со скруглёнными рёбрами."""
    hx, hy, hz = half
    r = min(r, hx * 0.999, hy * 0.999, hz * 0.999)
    ax = [_axis(h, r) for h in (hx, hy, hz)]
    inner = Vector((hx - r, hy - r, hz - r))
    bm = bmesh.new()
    seen = {}

    def vert(p):
        q = Vector((max(-inner.x, min(inner.x, p.x)), max(-inner.y, min(inner.y, p.y)), max(-inner.z, min(inner.z, p.z))))
        d = p - q
        out = q + d.normalized() * r if d.length > 1e-9 else p
        key = (round(out.x, 5), round(out.y, 5), round(out.z, 5))
        if key not in seen:
            seen[key] = bm.verts.new(out)
        return seen[key]
    for a in range(3):
        u, v = (a + 1) % 3, (a + 2) % 3
        for side in (-1, 1):
            for i in range(len(ax[u]) - 1):
                for j in range(len(ax[v]) - 1):
                    quad = []
                    for di, dj in ((0, 0), (1, 0), (1, 1), (0, 1)):
                        p = Vector((0, 0, 0))
                        p[a] = side * (hx, hy, hz)[a]
                        p[u] = ax[u][i + di]
                        p[v] = ax[v][j + dj]
                        quad.append(vert(p))
                    if side < 0:
                        quad.reverse()
                    uniq = list(dict.fromkeys(quad))
                    if len(uniq) > 2 and not bm.faces.get(uniq):
                        bm.faces.new(uniq)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    if rot:
        bmesh.ops.transform(bm, matrix=rot, verts=bm.verts)
    bmesh.ops.translate(bm, vec=Vector(center), verts=bm.verts)
    return reg(lib.obj_from_bm(bm, name, mat_, sharp=80), weight)


def rrect(rx, ry, r, z, n=64, cx=0.0, cy=0.0, gap=0.0):
    """Кольцо — прямоугольник со скруглёнными углами, точки равномерно по периметру.
    gap > 0 — незамкнутое кольцо с разрезом спереди шириной 2 * gap."""
    r = min(r, rx * 0.99, ry * 0.99)
    ix, iy = rx - r, ry - r
    arc_ = math.pi / 2 * r
    segs = [('l', (rx, 0), (rx, iy)), ('a', (ix, iy), 0), ('l', (ix, ry), (-ix, ry)), ('a', (-ix, iy), 90),
            ('l', (-rx, iy), (-rx, -iy)), ('a', (-ix, -iy), 180), ('l', (-ix, -ry), (ix, -ry)), ('a', (ix, -iy), 270),
            ('l', (rx, -iy), (rx, 0))]
    lens = [arc_ if s[0] == 'a' else math.dist(s[1], s[2]) for s in segs]
    total = sum(lens)
    pts = []
    # перед фигуры (x = 0, y = -ry) — на расстоянии front по периметру
    front = sum(lens[:7]) - ix
    for i in range(n):
        d = (front + gap + (total - 2 * gap) * i / (n - 1)) % total if gap else total * i / n
        for s, length in zip(segs, lens):
            if d <= length or s is segs[-1]:
                k = d / length if length > 1e-9 else 0.0
                if s[0] == 'a':
                    a = math.radians(s[2] + 90 * k)
                    x, y = s[1][0] + r * math.cos(a), s[1][1] + r * math.sin(a)
                else:
                    x = s[1][0] + (s[2][0] - s[1][0]) * k
                    y = s[1][1] + (s[2][1] - s[1][1]) * k
                pts.append((cx + x, cy + y, z))
                break
            d -= length
    return pts


def stube(path, halves, mat_, weight, sub=5, n=20, name='limb'):
    """Лапа или хвост квадратного сечения со скруглёнными гранями и концами."""
    pts, rs = [], []
    for i in range(len(path) - 1):
        for k in range(sub):
            t = k / sub
            pts.append(Vector(path[i]).lerp(Vector(path[i + 1]), t))
            rs.append(halves[i] + (halves[i + 1] - halves[i]) * t)
    pts.append(Vector(path[-1]))
    rs.append(halves[-1])
    d0 = (pts[1] - pts[0]).normalized()
    d1 = (pts[-1] - pts[-2]).normalized()
    pts = [pts[0] - d0 * rs[0] * 0.55, pts[0] - d0 * rs[0] * 0.25] + pts + [pts[-1] + d1 * rs[-1] * 0.25, pts[-1] + d1 * rs[-1] * 0.55]
    rs = [rs[0] * 0.55, rs[0] * 0.88] + rs + [rs[-1] * 0.88, rs[-1] * 0.55]
    rings, prev_u = [], None
    for i, p in enumerate(pts):
        d = (pts[min(i + 1, len(pts) - 1)] - pts[max(i - 1, 0)]).normalized()
        ref = prev_u if prev_u is not None else Vector((1, 0, 0))
        u = ref - d * ref.dot(d)
        if u.length < 1e-4:
            u = d.orthogonal()
        u.normalize()
        prev_u = u
        v = d.cross(u).normalized()
        ring = []
        for k in range(n):
            a = 2 * math.pi * (k + 0.5) / n
            c, s = math.cos(a), math.sin(a)
            x = rs[i] * math.copysign(abs(c) ** 0.55, c)
            y = rs[i] * math.copysign(abs(s) ** 0.55, s)
            ring.append(p + u * x + v * y)
        rings.append(ring)
    return reg(lib.loft(name, rings, mat_, sharp=70), weight)


def surf(x, z, off=0.0):
    """Точка на передней стороне головы по x и высоте z."""
    dx = max(0.0, abs(x) - (HH.x - HR))
    dz = max(0.0, abs(z - HC.z) - (HH.z - HR))
    return Vector((x, -(HH.y - HR + math.sqrt(max(0.0004, HR * HR - dx * dx - dz * dz))) - off, z))


def patch(cx, cz, a, b, mat_, off=0.0015, e=2.0, n=28, tilt=0.0):
    """Пятно на мордочке: лежит по поверхности головы."""
    bm = bmesh.new()

    def pt(k, i):
        t = 2 * math.pi * i / n
        c, s = math.cos(t), math.sin(t)
        u = a * k * math.copysign(abs(c) ** (2 / e), c)
        v = b * k * math.copysign(abs(s) ** (2 / e), s)
        ct, st = math.cos(tilt), math.sin(tilt)
        return surf(cx + u * ct - v * st, cz + u * st + v * ct, off)
    mid = bm.verts.new(surf(cx, cz, off))
    rings = [[bm.verts.new(pt(k, i)) for i in range(n)] for k in (0.35, 0.65, 0.85, 1.0)]
    for i in range(n):
        j = (i + 1) % n
        bm.faces.new((mid, rings[0][i], rings[0][j]))
        for r0, r1 in zip(rings, rings[1:]):
            bm.faces.new((r0[i], r1[i], r1[j], r0[j]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    if bm.faces[:][0].normal.y > 0:
        bmesh.ops.reverse_faces(bm, faces=bm.faces)
    return reg(lib.obj_from_bm(bm, 'patch', mat_, sharp=180), bone('head'))


def line(pts, r, mat_, weight=None, seg=6, name='line'):
    n = len(pts)
    radii = r if isinstance(r, list) else [r * (0.7 + 0.3 * (1 - abs(i / max(1, n - 1) * 2 - 1))) for i in range(n)]
    return reg(lib.tube(name, pts, radii, mat_, seg=seg), weight or bone('head'))


def arc(x0, z, half, sag, r, mat_, off=0.004, n=9):
    pts = []
    for i in range(n):
        u = i / (n - 1) * 2 - 1
        pts.append(surf(x0 + u * half, z + sag * (u * u - 0.5), off))
    return line(pts, r, mat_)


def blob(center, radii, mat_, weight=None, seg=14, rings=10, rot=(0, 0, 0)):
    return reg(lib.ellipsoid('blob', radii, center, mat_, seg, rings, rot=rot), weight or bone('head'))


# ====================================================================== виды
# fur — шерсть, light — мордочка и живот, dark — уши/пятна
SPECIES = [
    ('cat',     'Котик',     [('#f2a65a', '#fff0dc', '#d9813a'), ('#a3aab8', '#eef0f4', '#7c8496')]),
    ('bunny',   'Зайка',     [('#efe8e4', '#ffffff', '#ffc4d0'), ('#c9a585', '#f4e6d8', '#f0b4b4')]),
    ('bear',    'Мишка',     [('#a9744f', '#e8c9a8', '#8a5a3a'), ('#dfbf93', '#f7ead4', '#c39a6a')]),
    ('frog',    'Лягушонок', [('#7ccf6b', '#e3f7b6', '#56a84a'), ('#62c2aa', '#d8f5e8', '#3f9c88')]),
    ('panda',   'Панда',     [('#f4f3ef', '#ffffff', '#3b3b47'), ('#efe2cf', '#fbf5ea', '#7a5844')]),
    ('fox',     'Лисёнок',   [('#ee7b3d', '#fff3e6', '#7a3b25'), ('#dfe5ee', '#ffffff', '#8f9bb0')]),
    ('penguin', 'Пингвин',   [('#44506e', '#ffffff', '#2f3850'), ('#6b819c', '#ffffff', '#4f627c')]),
    ('hamster', 'Хомячок',   [('#f3c583', '#fff4de', '#e09a68'), ('#cbc2b8', '#f8f5f0', '#a69b90')]),
    ('dog',     'Щенок',     [('#d9a86c', '#f8e4c5', '#8a5a36'), ('#f1ebe2', '#ffffff', '#6e5446')]),
    ('chick',   'Цыплёнок',  [('#ffdc4f', '#fff1a8', '#f0b429'), ('#ffc277', '#ffe6c4', '#e89a48')]),
    ('koala',   'Коала',     [('#a8b0bd', '#e4e8ee', '#88909f'), ('#b9a797', '#ece2d8', '#998676')]),
    ('pig',     'Поросёнок', [('#ffb1bd', '#ffd5db', '#f0879a'), ('#f6c3a6', '#fde1d0', '#e59c7c')]),
]
INK = '#2a2028'


def ears_pointy(outer, inner, h=0.115, w=0.062, x=0.108):
    for s in (1, -1):
        for mat_, k, y0, th in ((outer, 1.0, 0.0, 0.030), (inner, 0.58, -0.028, 0.008)):
            rings = []
            for t, sc in ((0.0, 1.0), (0.3, 0.86), (0.55, 0.66), (0.78, 0.42), (0.92, 0.24), (1.0, 0.08)):
                z = HC.z + HH.z - 0.028 + t * h * k + (0.018 if k < 1 else 0)
                cx = s * (x + t * 0.020)
                rings.append(rrect(w * k * sc, th * (0.4 + 0.6 * sc), th * 0.8 * sc, z, 24, cx, y0))
            reg(lib.loft('ear', rings, mat_, sharp=60), bone('head'))


def ears_round(outer, inner, x=0.135, z=1.362, r=0.056, deep=0.030):
    for s in (1, -1):
        rbox((s * x, 0.005, z), (r, deep, r), r * 0.62, outer, bone('head'), 'ear')
        if inner:
            blob((s * x, -deep + 0.004, z), (r * 0.64, 0.008, r * 0.64), inner)


def muzzle(mat_, w=0.064, h=0.040, z=1.132, depth=0.024):
    rbox((0, -HH.y - depth * 0.35, z), (w, depth, h), 0.022, mat_, bone('head'), 'muzzle')
    return -HH.y - depth * 0.35 - depth


def smile(y, z, w=0.022, mat_=None):
    mat_ = mat_ or C(INK, 0.5)
    for s in (1, -1):
        pts = [Vector((s * w * u, y - 0.002, z - 0.010 * math.sin(math.pi * u))) for u in (0, 0.25, 0.5, 0.75, 1)]
        line(pts, 0.0036, mat_)


def whiskers(y, z=1.135):
    m = C('#f2eee8', 0.5)
    for s in (1, -1):
        for dz, up in ((0.012, 0.018), (-0.010, -0.008)):
            line([Vector((s * 0.052, y + 0.012, z + dz)), Vector((s * 0.135, -HH.y - 0.020, z + dz + up * 0.5)),
                  Vector((s * 0.215, -HH.y + 0.010, z + dz + up))], [0.0028, 0.0022, 0.0008], m)


def p_species(kind, v):
    fur_c, light_c, dark_c = [sp for sp in SPECIES if sp[0] == kind][0][2][v]
    fur, light, dark = C(fur_c), C(light_c), C(dark_c)
    pink, ink = C('#f08ea0', 0.6), C(INK, 0.45)
    head, hb = bone('head'), bone('hips')
    rbox(HC, HH, HR, fur, head, 'head')
    for s in (1, -1):     # лапы
        n = 'L' if s > 0 else 'R'
        paw = dark if kind in ('panda', 'penguin') else fur
        rbox((s * 0.227, -0.006, 0.548), (0.040, 0.044, 0.048), 0.028, paw, w_arm, 'paw')

    def tail(path, halves, mat_):
        stube(path, halves, mat_, hb, name='tail')

    if kind == 'cat':
        ears_pointy(fur, pink)
        y = muzzle(light, 0.060, 0.034, 1.128, 0.020)
        rbox((0, y + 0.002, 1.150), (0.016, 0.009, 0.010), 0.008, pink, head, 'nose')
        smile(y, 1.133)
        whiskers(y)
        for x in (-0.05, 0.0, 0.05):
            patch(x, 1.318 - abs(x) * 0.15, 0.010, 0.030, dark, 0.002)
        tail([(0, 0.09, 0.65), (0, 0.19, 0.66), (0, 0.245, 0.76), (0, 0.225, 0.87)], [0.028, 0.030, 0.028, 0.024], fur)
    elif kind == 'bunny':
        for s in (1, -1):
            tilt = Matrix.Rotation(s * 0.13, 4, 'Y')
            rbox((s * 0.082, 0.012, 1.445), (0.044, 0.028, 0.118), 0.028, fur, head, 'ear', rot=tilt)
            rbox((s * 0.084, -0.016, 1.448), (0.022, 0.007, 0.082), 0.007, C('#ffb6c4'), head, 'earin', rot=tilt)
        y = muzzle(light, 0.058, 0.034, 1.128, 0.020)
        rbox((0, y + 0.002, 1.150), (0.015, 0.009, 0.010), 0.008, pink, head, 'nose')
        smile(y, 1.134, 0.020)
        for s in (1, -1):
            rbox((s * 0.011, y - 0.001, 1.103), (0.010, 0.006, 0.015), 0.004, C('#ffffff', 0.3), head, 'tooth')
        whiskers(y)
        rbox((0, 0.135, 0.67), (0.052, 0.045, 0.052), 0.040, light, hb, 'tail')
    elif kind == 'bear':
        ears_round(fur, light)
        y = muzzle(light, 0.072, 0.048, 1.128)
        rbox((0, y + 0.002, 1.152), (0.028, 0.012, 0.018), 0.012, ink, head, 'nose')
        smile(y, 1.118)
        rbox((0, 0.12, 0.64), (0.036, 0.032, 0.036), 0.028, fur, hb, 'tail')
    elif kind == 'frog':
        for s in (1, -1):
            rbox((s * 0.100, -0.045, 1.362), (0.062, 0.058, 0.050), 0.040, fur, head, 'bump')
            blob((s * 0.100, -0.104, 1.366), (0.030, 0.008, 0.030), C('#ffffff', 0.3))
            blob((s * 0.100, -0.111, 1.366), (0.015, 0.006, 0.015), ink)
        patch(0, 1.075, 0.130, 0.045, light, 0.002, 3.0)
        arc(0, 1.125, 0.100, 0.040, 0.0052, C('#2f5a2a', 0.5), 0.005, 13)
        for s in (1, -1):
            blob(surf(s * 0.022, 1.165, 0.004), (0.005, 0.004, 0.005), C('#2f5a2a', 0.5))
    elif kind == 'panda':
        ears_round(dark, None, 0.138, 1.362, 0.058)
        for s in (1, -1):
            patch(s * 0.090, 1.205, 0.056, 0.064, dark, 0.0015, 2.0, tilt=s * 0.45)
            blob(surf(s * 0.082, 1.215, 0.001), (0.035, 0.006, 0.042), C('#ffffff', 0.4))
        y = muzzle(light, 0.052, 0.030, 1.122, 0.018)
        rbox((0, y + 0.002, 1.140), (0.020, 0.010, 0.012), 0.009, ink, head, 'nose')
        smile(y, 1.118, 0.018)
        rbox((0, 0.12, 0.64), (0.038, 0.032, 0.038), 0.030, dark, hb, 'tail')
    elif kind == 'fox':
        ears_pointy(fur, light, 0.140, 0.072, 0.112)
        for s in (1, -1):     # тёмные кончики ушей
            blob((s * 0.128, 0.0, 1.462), (0.017, 0.014, 0.022), dark)
        for s in (1, -1):
            patch(s * 0.095, 1.105, 0.085, 0.062, light, 0.002, 2.4, tilt=s * 0.25)
        y = muzzle(light, 0.050, 0.034, 1.126, 0.034)
        rbox((0, y + 0.004, 1.146), (0.020, 0.012, 0.014), 0.010, ink, head, 'nose')
        smile(y, 1.118, 0.018)
        tail([(0, 0.09, 0.65), (0, 0.19, 0.64), (0, 0.27, 0.71), (0, 0.29, 0.81)], [0.032, 0.062, 0.062, 0.030], fur)
        rbox((0, 0.292, 0.828), (0.034, 0.034, 0.036), 0.028, light, hb, 'tip')
    elif kind == 'penguin':
        patch(0, 1.175, 0.150, 0.118, light, 0.0015, 2.6)
        orange = C('#ffae34', 0.5)
        rbox((0, -HH.y - 0.020, 1.137), (0.040, 0.030, 0.018), 0.016, orange, head, 'beak')
        rbox((0, -HH.y - 0.012, 1.112), (0.028, 0.022, 0.010), 0.009, C('#e8901f', 0.5), head, 'beak2')
        for x in (-0.018, 0.012):
            line([Vector((x, -0.02, 1.36)), Vector((x + 0.014, -0.045, 1.392)), Vector((x + 0.034, -0.050, 1.400))],
                 [0.012, 0.008, 0.002], fur)
        tail([(0, 0.10, 0.66), (0, 0.175, 0.60)], [0.036, 0.012], dark)
    elif kind == 'hamster':
        ears_round(fur, pink, 0.130, 1.358, 0.046, 0.024)
        for s in (1, -1):
            rbox((s * 0.115, -HH.y + 0.028, 1.110), (0.066, 0.040, 0.050), 0.038, light, head, 'cheek')
        y = muzzle(light, 0.040, 0.030, 1.128, 0.022)
        rbox((0, y + 0.002, 1.147), (0.013, 0.008, 0.009), 0.007, pink, head, 'nose')
        smile(y, 1.130, 0.016)
        rbox((0, y + 0.001, 1.104), (0.012, 0.005, 0.011), 0.004, C('#ffffff', 0.3), head, 'tooth')
        patch(0, 1.320, 0.030, 0.045, dark, 0.002)
        rbox((0, 0.115, 0.63), (0.026, 0.024, 0.026), 0.020, fur, hb, 'tail')
    elif kind == 'dog':
        for s in (1, -1):
            tilt = Matrix.Rotation(-s * 0.16, 4, 'Y')
            rbox((s * 0.205, 0.008, 1.262), (0.032, 0.062, 0.098), 0.030, dark, head, 'ear', rot=tilt)
        patch(-0.085, 1.232, 0.056, 0.062, dark, 0.0012)
        blob(surf(-0.082, 1.215, 0.0008), (0.031, 0.005, 0.038), C('#ffffff', 0.4))
        y = muzzle(light, 0.072, 0.046, 1.126, 0.032)
        rbox((0, y + 0.004, 1.152), (0.028, 0.014, 0.018), 0.012, ink, head, 'nose')
        smile(y, 1.118, 0.024)
        rbox((0.004, y - 0.001, 1.094), (0.017, 0.007, 0.018), 0.007, pink, head, 'tongue')
        tail([(0, 0.09, 0.66), (0, 0.17, 0.71), (0, 0.19, 0.81)], [0.028, 0.024, 0.016], fur)
    elif kind == 'chick':
        orange = C('#ff9a2e', 0.5)
        rbox((0, -HH.y - 0.018, 1.143), (0.038, 0.030, 0.016), 0.014, orange, head, 'beak')
        rbox((0, -HH.y - 0.010, 1.118), (0.028, 0.022, 0.011), 0.010, C('#e8781a', 0.5), head, 'beak2')
        for x, lean, h in ((-0.040, -0.04, 0.055), (0.0, 0.01, 0.085), (0.042, 0.05, 0.062)):
            line([Vector((x, 0, 1.355)), Vector((x + lean * 0.3, -0.005, 1.365 + h * 0.65)), Vector((x + lean, -0.01, 1.365 + h))],
                 [0.020, 0.013, 0.003], fur)
        rbox((0, 0.125, 0.66), (0.040, 0.040, 0.030), 0.026, fur, hb, 'tail')
    elif kind == 'koala':
        ears_round(fur, light, 0.188, 1.325, 0.078, 0.034)
        y = muzzle(light, 0.050, 0.030, 1.108, 0.016)
        rbox((0, -HH.y - 0.020, 1.150), (0.036, 0.026, 0.048), 0.028, C('#4a4450', 0.35), head, 'nose')
        smile(y, 1.090, 0.018)
    elif kind == 'pig':
        ears_pointy(fur, dark, 0.090, 0.064, 0.118)
        rbox((0, -HH.y - 0.014, 1.133), (0.058, 0.028, 0.042), 0.026, dark, head, 'snout')
        for s in (1, -1):
            blob((s * 0.021, -HH.y - 0.043, 1.134), (0.009, 0.005, 0.015), C('#a8485c', 0.5))
        smile(-HH.y - 0.004, 1.078, 0.022)
        curl = [(0, 0.095, 0.68), (0.02, 0.15, 0.70), (0.035, 0.17, 0.74), (0.0, 0.165, 0.775), (-0.03, 0.17, 0.745), (-0.005, 0.195, 0.725)]
        tail(curl, [0.016, 0.014, 0.013, 0.012, 0.010, 0.007], fur)


def p_headbox():
    """Только куб головы — им вырезают слои фотографии, которые оказываются за головой."""
    rbox(HC, HH, HR, TINT(), bone('head'), 'headbox')


# ====================================================================== глаза
def p_face(kind):
    ink = C(INK, 0.3)
    white = C('#f9f7f4', 0.3)
    blush = C('#ff8f94', 0.95)
    z = 1.215
    for s in (1, -1):
        x = s * 0.082
        if kind == 2:       # смеющиеся дугами
            arc(x, z + 0.004, 0.027, -0.022, 0.0068, ink, 0.012)
            continue
        if kind == 4:       # спокойные
            blob(surf(x, z - 0.004, 0.006), (0.022, 0.010, 0.022), ink)
            arc(x, z + 0.014, 0.028, -0.006, 0.0062, ink, 0.016)
            blob(surf(x + 0.007, z - 0.006, 0.016), (0.006, 0.003, 0.006), white)
            continue
        if kind == 1:       # с радужкой
            blob(surf(x, z, 0.003), (0.031, 0.009, 0.037), white)
            blob(surf(x - s * 0.002, z - 0.002, 0.010), (0.022, 0.007, 0.027), C('#3f7fa8', 0.3))
            blob(surf(x - s * 0.002, z - 0.003, 0.015), (0.012, 0.005, 0.016), ink)
        else:
            k = 1.15 if kind == 5 else 1.0
            blob(surf(x, z, 0.006), (0.024 * k, 0.010, 0.030 * k), ink)
        blob(surf(x + 0.008, z + 0.011, 0.019), (0.008, 0.003, 0.009), white)
        if kind == 5:
            blob(surf(x - 0.008, z - 0.012, 0.018), (0.0048, 0.003, 0.0048), white)
        if kind == 3:       # ресницы
            for dx, dz in ((0.026, 0.020), (0.014, 0.031)):
                line([surf(x + s * dx * 0.55, z + dz * 0.75, 0.014), surf(x + s * (dx + 0.014), z + dz + 0.008, 0.010)],
                     [0.0048, 0.001], ink)
    for s in (1, -1):
        patch(s * 0.132, 1.150, 0.027, 0.016, blush, 0.0035)


# ====================================================================== аксессуары
def p_bow():
    m = TINT()
    c = Vector((0.092, -0.100, 1.372))
    for s in (1, -1):
        rbox(c + Vector((s * 0.040, 0, s * 0.006)), (0.032, 0.018, 0.028), 0.016, m, bone('head'), 'wing',
             rot=Matrix.Rotation(-s * 0.25, 4, 'Y'))
    rbox(c + Vector((0, -0.006, 0)), (0.015, 0.018, 0.016), 0.012, m, bone('head'), 'knot')


def p_flower():
    c = Vector((-0.118, -0.118, 1.350))
    for i in range(5):
        a = 2 * math.pi * i / 5 + 0.3
        blob(c + Vector((0.026 * math.cos(a), 0, 0.026 * math.sin(a))), (0.021, 0.013, 0.021), TINT())
    blob(c + Vector((0, -0.010, 0)), (0.015, 0.012, 0.015), C('#ffd24a', 0.5))


GLASSES = ('round', 'square', 'half')


def p_glasses(kind):
    frame = M('frame_' + kind, {'round': '#2b2d33', 'square': '#8a3f34', 'half': '#c9a24a'}[kind], rough=0.3, metal=0.3)
    for s in (1, -1):
        cx, cz = s * 0.082, 1.215
        pts = []
        for i in range(29):
            a = 2 * math.pi * i / 28
            ca, sa = math.cos(a), math.sin(a)
            if kind == 'square':
                x, z = 0.052 * math.copysign(abs(ca) ** 0.45, ca), 0.042 * math.copysign(abs(sa) ** 0.45, sa)
            elif kind == 'half':
                x, z = 0.052 * ca, 0.036 * sa if sa < 0 else 0.010 * sa
            else:
                x, z = 0.050 * ca, 0.050 * sa
            pts.append(surf(cx + x, cz + z, 0.030))
        line(pts, [0.0055] * len(pts), frame)
        line([surf(cx + s * 0.049, cz + 0.006, 0.030), Vector((s * 0.194, -0.09, 1.222)), Vector((s * 0.196, 0.02, 1.212))],
             [0.0048] * 3, frame)
    line([surf(-0.033, 1.228, 0.032), surf(0, 1.236, 0.036), surf(0.033, 1.228, 0.032)], [0.0045] * 3, frame)


def p_headphones():
    dark = M('hp', '#2c2f36', rough=0.4)
    pad = M('hppad', '#e0705f', rough=0.8)
    pts = []
    for i in range(21):
        a = math.pi * i / 20
        c, s = math.cos(a), math.sin(a)
        pts.append(HC + Vector((0.208 * math.copysign(abs(c) ** 0.6, c), 0.015, 0.192 * abs(s) ** 0.6)))
    line(pts, [0.013] * len(pts), dark, seg=8)
    for s in (1, -1):
        rbox(HC + Vector((s * 0.212, 0.012, -0.010)), (0.028, 0.056, 0.064), 0.026, dark, bone('head'), 'cup')
        rbox(HC + Vector((s * 0.192, 0.012, -0.010)), (0.012, 0.048, 0.054), 0.011, pad, bone('head'), 'pad')


# ====================================================================== одежда
TORSO = [(0.600, .126, .092), (0.615, .140, .102), (0.66, .143, .105), (0.82, .148, .105), (0.90, .153, .106), (0.955, .150, .101),
         (0.988, .138, .090), (1.010, .112, .073), (1.022, .065, .045)]
ROUND = 0.048


def torso_at(z):
    for a, b in zip(TORSO, TORSO[1:]):
        if a[0] <= z <= b[0]:
            k = (z - a[0]) / (b[0] - a[0])
            return a[1] + (b[1] - a[1]) * k, a[2] + (b[2] - a[2]) * k
    r = TORSO[0 if z < TORSO[0][0] else -1]
    return r[1], r[2]


def torso_front(z):
    return -torso_at(z)[1]


def p_torso(mat_, grow=0.0, z0=0.600, z1=1.022, open_v=0.0):
    zs = sorted(set([z0, z1] + [r[0] for r in TORSO if z0 < r[0] < z1] + [z0 + (z1 - z0) * i / 12 for i in range(13)]))
    n = 72
    rings = []
    for z in zs:
        rx, ry = torso_at(z)
        rings.append(rrect(rx + grow, ry + grow, ROUND, z, n))
    if not open_v:
        return reg(lib.loft('torso', rings, mat_, sharp=60), w_torso)
    # пиджак и жилет: разрез спереди, расширяющийся кверху
    rings = []
    for z in zs:
        rx, ry = torso_at(z)
        gap = 0.012 + open_v * max(0.0, (z - 0.72)) * 0.28
        rings.append(rrect(rx + grow, ry + grow, ROUND, z, n, gap=gap))
    return reg(lib.loft('coat', rings, mat_, cap=(False, False), sharp=60, closed=False), w_torso)


def p_sleeves(mat_, short=False, grow=0.0):
    for s in (1, -1):
        path = [(s * 0.115, 0, 0.940), (s * 0.172, 0, 0.935), (s * 0.190, 0, 0.855), (s * 0.200, 0, 0.765)]
        halves = [0.034 + grow, 0.052 + grow, 0.049 + grow, 0.046 + grow]
        if short:
            path = path[:3] + [(s * 0.193, 0, 0.82)]
            halves = halves[:3] + [0.052 + grow]
        else:
            path += [(s * 0.212, 0, 0.675), (s * 0.222, 0, 0.598)]
            halves += [0.043 + grow, 0.039 + grow]
        stube(path, halves, mat_, w_arm, name='sleeve')


def sleeves_of(short):
    n = len(_parts)
    p_sleeves(TINT(), short)
    return [o for o, _ in _parts[n:]]


def bare_arms():
    for s in (1, -1):
        stube([(s * 0.190, 0, 0.84), (s * 0.200, 0, 0.765), (s * 0.212, 0, 0.675), (s * 0.222, 0, 0.590)],
              [0.043, 0.040, 0.036, 0.032], TINT(), w_arm, name='arm')


def wedge(pts, mat_, weight, thick=0.009):
    bm = bmesh.new()
    a = [bm.verts.new(p) for p in pts]
    b = [bm.verts.new((p[0], p[1] + thick, p[2] - 0.001)) for p in pts]
    bm.faces.new(a)
    bm.faces.new(list(reversed(b)))
    for i in range(len(pts)):
        j = (i + 1) % len(pts)
        bm.faces.new((a[i], b[i], b[j], a[j]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return reg(lib.obj_from_bm(bm, 'flap', mat_, smooth=False), weight)


def p_collar(mat_):
    """Воротник, планка с пуговицами и манжеты."""
    fy = torso_front
    for s in (1, -1):
        wedge([(s * 0.006, fy(1.0) - 0.014, 1.008), (s * 0.078, fy(0.99) - 0.012, 1.000), (s * 0.092, fy(0.95) - 0.012, 0.948),
               (s * 0.036, fy(0.93) - 0.014, 0.928)], mat_, w_torso, 0.012)
    zs = [0.64 + i * 0.031 for i in range(11)]
    rings = [[(-0.015, fy(z) - 0.003, z), (0.015, fy(z) - 0.003, z), (0.015, fy(z) + 0.004, z), (-0.015, fy(z) + 0.004, z)] for z in zs]
    reg(lib.loft('placket', rings, mat_, sharp=30), w_torso)
    btn = C('#cfc9bd', 0.3)
    for z in (0.69, 0.76, 0.83, 0.90):
        reg(lib.ellipsoid('btn', (0.0085, 0.005, 0.0085), (0, fy(z) - 0.0075, z), btn, 8, 6), w_torso)


def p_cuffs(mat_):
    for s in (1, -1):
        stube([(s * 0.2195, 0, 0.624), (s * 0.2215, 0, 0.602)], [0.047, 0.046], mat_, w_arm, sub=2, name='cuff')


def p_tie(mat_):
    fy = torso_front
    rbox((0, fy(0.97) - 0.014, 0.958), (0.024, 0.012, 0.022), 0.010, mat_, w_torso, 'knot')
    prof = [(0.945, 0.013), (0.92, 0.020), (0.86, 0.029), (0.80, 0.036), (0.73, 0.040), (0.69, 0.028), (0.665, 0.003)]
    rings = []
    for z, w in prof:
        y = fy(z) - 0.013
        rings.append([(-w, y, z), (0, y - 0.006, z), (w, y, z), (0, y + 0.007, z)])
    reg(lib.loft('tie', rings, mat_, sharp=40), w_torso)


def p_bowtie(mat_):
    y = torso_front(0.95) - 0.020
    for s in (1, -1):
        reg(lib.loft('bow', [[(s * 0.010, y, 0.942), (s * 0.010, y - 0.014, 0.952), (s * 0.010, y, 0.964), (s * 0.010, y + 0.010, 0.952)],
                             [(s * 0.066, y - 0.004, 0.920), (s * 0.066, y - 0.014, 0.952), (s * 0.066, y - 0.004, 0.988),
                              (s * 0.066, y + 0.010, 0.952)]], mat_, sharp=40), bone('chest'))
    rbox((0, y - 0.010, 0.952), (0.015, 0.012, 0.017), 0.009, mat_, bone('chest'), 'knot')


def p_jacket(mat_):
    p_torso(mat_, grow=0.012, z0=0.578, z1=1.012, open_v=0.6)
    p_sleeves(mat_, grow=0.0085)
    fy = torso_front
    for s in (1, -1):    # лацканы
        wedge([(s * 0.058, fy(1.0) - 0.018, 1.004), (s * 0.108, fy(0.95) - 0.018, 0.950), (s * 0.064, fy(0.87) - 0.020, 0.868),
               (s * 0.018, fy(0.75) - 0.018, 0.755), (s * 0.048, fy(0.90) - 0.022, 0.915)], mat_, w_torso)


def p_vest(mat_):
    p_torso(mat_, grow=0.008, z0=0.615, z1=0.992, open_v=0.45)


def p_pants(mat_):
    rings = [rrect(rx, ry, 0.045, z, 48) for z, rx, ry in ((0.505, .070, .058), (0.535, .128, .092), (0.585, .140, .102), (0.628, .137, .100))]
    reg(lib.loft('pelvis', rings, mat_, sharp=60), lambda co: {'hips': 1.0})
    for s in (1, -1):
        path = [(s * 0.068, 0, 0.60), (s * 0.072, 0, 0.53), (s * 0.082, 0, 0.42), (s * 0.086, 0, 0.335), (s * 0.089, 0, 0.21), (s * 0.090, 0, 0.078)]
        stube(path, [0.064, 0.066, 0.061, 0.057, 0.054, 0.050], mat_, w_leg, name='leg')


def p_skirt(mat_):
    rings = [rrect(rx, ry, 0.055, z, 48) for z, rx, ry in ((0.650, .140, .103), (0.60, .152, .115), (0.53, .165, .126), (0.46, .176, .134),
                                                           (0.405, .183, .140))]
    rings += [rrect(.166, .124, 0.05, 0.408, 48)]
    reg(lib.loft('skirt', rings, mat_, cap=(True, True), sharp=50), w_skirt)


def p_legs(mat_):
    for s in (1, -1):
        stube([(s * 0.072, 0, 0.56), (s * 0.082, 0, 0.42), (s * 0.086, 0, 0.335), (s * 0.089, 0, 0.22), (s * 0.090, 0, 0.07)],
              [0.050, 0.046, 0.042, 0.041, 0.036], mat_, w_leg, name='leg')


def p_shoes(mat_):
    for s in (1, -1):
        n = 'L' if s > 0 else 'R'
        x = s * 0.092
        rbox((x, -0.028, 0.050), (0.060, 0.094, 0.040), 0.032, mat_, bone(f'foot.{n}'), 'shoe')
        rbox((x, -0.028, 0.012), (0.063, 0.097, 0.012), 0.010, C('#3a3230', 0.7), bone(f'foot.{n}'), 'sole')


def p_belt():
    leather = C('#3a2b25', 0.45)
    reg(lib.loft('belt', [rrect(.1425, .1045, .047, 0.598, 56), rrect(.1425, .1045, .047, 0.632, 56)], leather, cap=(False, False)),
        lambda co: {'hips': 1.0})
    reg(lib.box('buckle', (0.042, 0.01, 0.030), (0, -0.108, 0.615), M('buckle', '#c9a95c', rough=0.25, metal=0.9), 0.004),
        lambda co: {'hips': 1.0})


def p_phone():
    reg(lib.box('handset', (0.040, 0.040, 0.15), (-0.194, -0.01, 0.555), M('pblack', '#202228', rough=0.4), 0.016,
                rot=(math.radians(20), 0, 0)), bone('prop.R'))


def p_cup():
    cer = M('pcup', '#e9e4da', rough=0.25)
    coffee = M('pcoffee', '#4a2f22', rough=0.3)
    x = -0.224
    reg(lib.cyl('cup', 0.032, 0.076, (x + 0.02, -0.055, 0.545), cer, seg=16), bone('prop.R'))
    reg(lib.cyl('liquid', 0.027, 0.004, (x + 0.02, -0.055, 0.581), coffee, seg=16, bevel=0), bone('prop.R'))


def p_bun():
    bread = M('bread', '#c98a45', rough=0.8)
    rbox((-0.204, -0.058, 0.545), (0.042, 0.036, 0.028), 0.022, bread, bone('prop.R'), 'bread')
    rbox((-0.204, -0.058, 0.543), (0.045, 0.039, 0.007), 0.006, M('salad', '#6f9a4a', rough=0.7), bone('prop.R'), 'filling')


# ====================================================================== перечень деталей
def part_list():
    """имя -> (функция, слой фотографии или None)."""
    out = {}
    for kind, _, variants in SPECIES:
        for v in range(len(variants)):
            out[f'{kind}{v}'] = (lambda kind=kind, v=v: p_species(kind, v), 'head')
    for i in range(6):
        out[f'face{i}'] = (lambda i=i: p_face(i), 'face')
    out['bow'] = (p_bow, 'acc')
    out['flower'] = (p_flower, 'acc')
    for g in GLASSES:
        out[f'glasses_{g}'] = (lambda g=g: p_glasses(g), 'glasses')
    out['headphones'] = (p_headphones, 'phones')
    out['shirt'] = (lambda: (cyl_uv(p_torso(TINT())), [cyl_uv(o) for o in sleeves_of(False)]), 'shirt')
    out['tee'] = (lambda: (cyl_uv(p_torso(TINT())), [cyl_uv(o) for o in sleeves_of(True)]), 'shirt')
    out['arms'] = (bare_arms, None)
    out['collar'] = (lambda: p_collar(TINT()), 'collar')
    out['cuffs'] = (lambda: p_cuffs(TINT()), None)
    out['tie'] = (lambda: p_tie(TINT()), 'tie')
    out['bowtie'] = (lambda: p_bowtie(TINT()), 'tie')
    out['jacket'] = (lambda: p_jacket(TINT()), 'jacket')
    out['vest'] = (lambda: p_vest(TINT()), 'jacket')
    out['pants'] = (lambda: p_pants(TINT()), None)
    out['belt'] = (p_belt, None)
    out['skirt'] = (lambda: p_skirt(TINT()), None)
    out['legs'] = (lambda: p_legs(TINT()), None)
    out['shoes'] = (lambda: p_shoes(TINT()), None)
    out['prop_phone'] = (p_phone, None)
    out['prop_cup'] = (p_cup, None)
    out['prop_bun'] = (p_bun, None)
    return out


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
    lib.camera((0, 0, 1.205), 0.70, yaw=12, pitch=6)


def stripes(o_list, file):
    for o in o_list:
        m = lib.mat('pat_' + file, '#ffffff', rough=0.75, tex=os.path.join(TEX, file))
        o.data.materials[0] = m


def photo(name, layer, parts):
    """Слой фотографии: деталь, а всё, что перед ней, вырезается (holdout)."""
    lib.reset()
    _parts.clear()
    parts[name][0]()
    mine = [o for o, _ in _parts]
    if layer in ('shirt', 'collar', 'tie', 'jacket', 'face', 'acc', 'glasses', 'phones'):
        _parts.clear()
        p_headbox()
        for o, _ in _parts:
            o.is_holdout = True
    variants = [('', None)]
    if layer == 'shirt':
        variants += [('_stripes', 'pat_stripes.png'), ('_check', 'pat_check.png'), ('_dots', 'pat_dots.png')]
    photo_setup()
    for suffix, tex in variants:
        if tex:
            stripes(mine, tex)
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


def species_lua():
    lines = ['-- создано tools/art/animals.py: виды зверей и цвет шерсти по расцветкам', 'return {']
    for kind, title, variants in SPECIES:
        furs = ', '.join(f'"{v[0]}"' for v in variants)
        lines.append(f'  {{ id = "{kind}", name = "{title}", fur = {{ {furs} }} }},')
    lines.append('}')
    with open(os.path.join(lib.GAME, 'scripts', 'species.lua'), 'w') as f:
        f.write('\n'.join(lines) + '\n')


def main():
    args = sys.argv[1:]
    only = args[args.index('--only') + 1].split(',') if '--only' in args else None
    patterns()
    species_lua()
    parts = part_list()
    for name, (fn, layer) in parts.items():
        if only and name not in only:
            continue
        if '--no-models' not in args:
            build_model(name, fn)
        if layer and '--no-photos' not in args:
            photo(name, layer, parts)
        print('готово:', name, flush=True)


if __name__ == '__main__':
    main()
