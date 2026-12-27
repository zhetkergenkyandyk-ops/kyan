"""Мебель и стены офиса: .glb для игры, картинки для каталога и scripts/geom.lua.
  python furniture.py [--only id1,id2] [--no-icons]

Здесь предмет описан в осях движка: x вправо, y вверх, z к игроку; начало — центр занятых клеток.
Клетки (колонка, ряд): ряд 0 — дальний, последний — передний. use — клетка, где стоит или сидит сотрудник.
"""
import math
import os
import random
import sys

import bpy  # noqa: F401  (должен идти раньше lib)
from mathutils import Vector

import lib
from lib import T

TEX = os.path.join(lib.ROOT, 'tools', 'art', '_tex')
random.seed(11)


def V(x, y, z):
    return Vector((x, -z, y))


# ---------------- материалы ----------------
def M(key):
    t = {
        'oak': dict(color='#ffffff', rough=0.55, tex=os.path.join(TEX, 'oak.png')),
        'walnut': dict(color='#ffffff', rough=0.5, tex=os.path.join(TEX, 'walnut.png')),
        'white': dict(color='#e7e4dc', rough=0.45),
        'cream': dict(color='#d9cfbb', rough=0.7),
        'metal': dict(color='#3b3f47', rough=0.38, metal=0.75),
        'chrome': dict(color='#c2c6cc', rough=0.25, metal=0.9),
        'black': dict(color='#202228', rough=0.45),
        'dark': dict(color='#343842', rough=0.6),
        'grey': dict(color='#8a8e96', rough=0.55),
        'paper': dict(color='#f2efe6', rough=0.9),
        'ceramic': dict(color='#ece7dc', rough=0.25),
        'terra': dict(color='#b4694a', rough=0.8),
        'soil': dict(color='#4a382b', rough=1.0),
        'leaf': dict(color='#4d7a45', rough=0.6),
        'leaf2': dict(color='#6b9a52', rough=0.6),
        'blue': dict(color='#41608a', rough=0.85),
        'teal': dict(color='#3f7a76', rough=0.85),
        'green': dict(color='#5c7356', rough=0.85),
        'red': dict(color='#a2524a', rough=0.75),
        'mustard': dict(color='#bd9443', rough=0.85),
        'plum': dict(color='#6d5577', rough=0.85),
        'card': dict(color='#b58d60', rough=0.95),
        'glass': dict(color='#bfe0ee', rough=0.05, alpha=0.28),
        'water': dict(color='#4f9fc4', rough=0.05, alpha=0.5),
        'led_g': dict(color='#103018', emit='#57e08a', emit_k=2.0),
        'led_b': dict(color='#102038', emit='#5aa9ff', emit_k=2.0),
        'led_o': dict(color='#382810', emit='#ffb45a', emit_k=2.0),
        'lamp': dict(color='#fff3d8', emit='#ffd9a0', emit_k=2.2),
    }[key]
    return lib.mat(key, **t)


def screen_mat(kind):
    name = 'scr_' + kind
    if name in lib._mats:
        return lib._mats[name]
    m = lib.mat(name, '#101318', rough=0.25)
    nt = m.node_tree
    b = nt.nodes['Principled BSDF']
    img = bpy.data.images.load(os.path.join(TEX, f'screen_{kind}.png'), check_existing=True)
    n = nt.nodes.new('ShaderNodeTexImage')
    n.image = img
    nt.links.new(n.outputs['Color'], b.inputs['Emission Color'])
    b.inputs['Emission Strength'].default_value = 0.85
    return m


def pic_mat(name, file):
    return lib.mat(name, '#ffffff', rough=0.55, tex=os.path.join(TEX, file))


# ---------------- простые детали ----------------
def bx(w, h, d, x, y, z, m, bevel=0.012, ry=0.0, rx=0.0, seg=2):
    o = lib.box('b', (w, d, h), V(x, y, z), M(m) if isinstance(m, str) else m, bevel=bevel, seg=seg, rot=(rx, 0, ry))
    return o


def cy(r, h, x, y, z, m, r2=None, seg=18, bevel=0.006):
    return lib.cyl('c', r, h, V(x, y, z), M(m) if isinstance(m, str) else m, seg=seg, r2=r2, bevel=bevel)


def ball(rx, ry, rz, x, y, z, m, seg=14, rings=8):
    return lib.ellipsoid('e', (rx, rz, ry), V(x, y, z), M(m), seg=seg, rings=rings)


def pipe(pts, r, m, seg=8):
    return lib.tube('t', [V(*p) for p in pts], r, M(m), seg=seg)


def quad(w, h, x, y, z, m, ry=0.0):
    """Плоская картинка лицом к +z (после поворота ry), с UV во всю площадь."""
    import bmesh
    bm = bmesh.new()
    vs = [bm.verts.new((sx * w / 2, 0, sz * h / 2)) for sx, sz in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    f = bm.faces.new(vs)
    uv = bm.loops.layers.uv.get('UVMap') or bm.loops.layers.uv.new('UVMap')
    for lp, c in zip(f.loops, ((0, 0), (1, 0), (1, 1), (0, 1))):
        lp[uv].uv = c
    o = lib.obj_from_bm(bm, 'q', m, smooth=False)
    o.location = V(x, y, z)
    o.rotation_euler = (0, 0, ry)
    return o


class at:
    """with at(x, z, ry): детали внутри сдвинуты и повёрнуты вокруг вертикали."""

    def __init__(self, x=0.0, z=0.0, ry=0.0, y=0.0):
        self.g = lib.Group((x, -z, y), ry)

    def __enter__(self):
        self.g.__enter__()

    def __exit__(self, *a):
        self.g.__exit__(*a)


# ---------------- общие предметы ----------------
def chair(fabric='blue', back=True):
    """Офисное кресло в (0,0), сиденье на высоте 0.42, спинка со стороны +z."""
    for i in range(5):
        a = 2 * math.pi * i / 5 + 0.3
        x, z = math.cos(a) * 0.17, math.sin(a) * 0.17
        pipe([(0, 0.085, 0), (x, 0.055, z)], 0.017, 'metal')
        ball(0.028, 0.028, 0.028, x, 0.032, z, 'black', 10, 6)
    cy(0.028, 0.27, 0, 0.22, 0, 'chrome')
    cy(0.05, 0.05, 0, 0.11, 0, 'metal')
    bx(0.34, 0.035, 0.32, 0, 0.358, 0, 'black', 0.015)
    bx(0.36, 0.06, 0.34, 0, 0.392, 0, fabric, 0.028, seg=3)
    if back:
        pipe([(0, 0.37, 0.13), (0, 0.40, 0.2), (0, 0.56, 0.205)], 0.016, 'metal')
        bx(0.32, 0.34, 0.05, 0, 0.68, 0.205, fabric, 0.028, rx=-0.09, seg=3)
    for s in (-1, 1):
        pipe([(s * 0.17, 0.39, 0.08), (s * 0.215, 0.41, 0.08), (s * 0.215, 0.53, 0.07)], 0.012, 'metal', 6)
        bx(0.055, 0.028, 0.2, s * 0.215, 0.545, 0.03, 'black', 0.012)


def desk(w=1.4, d=0.56, top='oak', drawers=True, z=0.0):
    bx(w, 0.04, d, 0, 0.60, z, top, 0.008)
    for s in (-1, 1):
        x = s * (w / 2 - 0.05)
        bx(0.035, 0.56, 0.035, x, 0.30, z - d / 2 + 0.06, 'metal', 0.008)
        bx(0.035, 0.56, 0.035, x, 0.30, z + d / 2 - 0.06, 'metal', 0.008)
        bx(0.045, 0.028, d - 0.06, x, 0.016, z, 'metal', 0.008)
        bx(0.035, 0.03, d - 0.12, x, 0.563, z, 'metal', 0.006)
    bx(w - 0.14, 0.2, 0.018, 0, 0.45, z - d / 2 + 0.07, 'dark', 0.005)
    if drawers:
        x = w / 2 - 0.24
        bx(0.3, 0.36, d - 0.14, x, 0.40, z - 0.01, 'white', 0.012)
        for i in range(3):
            y = 0.515 - i * 0.115
            bx(0.27, 0.105, 0.012, x, y, z - 0.01 + (d - 0.14) / 2, 'white', 0.006)
            bx(0.09, 0.012, 0.012, x, y + 0.028, z + (d - 0.14) / 2 + 0.005, 'chrome', 0.004)


def monitor(x, z, kind='sheet', ry=0.0, w=0.40, h=0.25, y=0.62):
    with at(x, z, ry, y):
        bx(0.16, 0.012, 0.12, 0, 0.006, 0, 'metal', 0.005)
        bx(0.035, 0.13, 0.02, 0, 0.07, -0.015, 'metal', 0.006)
        bx(w, h, 0.022, 0, 0.11 + h / 2, 0, 'black', 0.008)
        quad(w - 0.025, h - 0.025, 0, 0.11 + h / 2, 0.0122, screen_mat(kind))


def keyboard(x, z, y=0.62, ry=0.0):
    with at(x, z, ry, y):
        bx(0.3, 0.018, 0.11, 0, 0.009, 0, 'dark', 0.006)
        for r in range(4):
            for c in range(11):
                bx(0.02, 0.008, 0.018, -0.13 + c * 0.026, 0.021, -0.036 + r * 0.024, 'white' if r else 'grey', 0.002, seg=1)


def mouse(x, z, y=0.62):
    bx(0.09, 0.002, 0.11, x, y + 0.001, z, 'dark', 0.0)
    ball(0.024, 0.016, 0.038, x, y + 0.014, z, 'white')


def mug(x, z, color='red', y=0.62):
    lib.lathe('mug', [(0.0, 0.0), (0.03, 0.0), (0.033, 0.07), (0.028, 0.072), (0.026, 0.012)], V(x, y, z), M(color), seg=16,
              cap=(False, False))
    cy(0.027, 0.004, x, y + 0.058, z, 'soil', bevel=0)
    pipe([(x + 0.031, y + 0.056, z), (x + 0.056, y + 0.05, z), (x + 0.056, y + 0.026, z), (x + 0.031, y + 0.018, z)], 0.006, color, 6)


def papers(x, z, n=6, y=0.62):
    for i in range(n):
        bx(0.17, 0.004, 0.22, x + random.uniform(-0.008, 0.008), y + 0.003 + i * 0.0045, z + random.uniform(-0.008, 0.008),
           'paper', 0.001, ry=random.uniform(-0.12, 0.12), seg=1)
    for k in range(5):
        bx(0.11, 0.001, 0.008, x, y + 0.006 + n * 0.0045, z - 0.06 + k * 0.03, 'grey', 0.0)


def binder(x, z, color, y=0.62, h=0.2):
    bx(0.045, h, 0.16, x, y + h / 2, z, color, 0.008)
    cy(0.012, 0.004, x, y + h * 0.25, z + 0.082, 'chrome', bevel=0)


def phone(x, z, y=0.62, ry=0.0):
    with at(x, z, ry, y):
        bx(0.15, 0.04, 0.17, 0, 0.02, 0, 'black', 0.012)
        bx(0.07, 0.006, 0.09, 0.03, 0.043, 0.02, 'dark', 0.002)
        for r in range(4):
            for c in range(3):
                bx(0.015, 0.008, 0.013, 0.01 + c * 0.02, 0.046, -0.01 + r * 0.02, 'white', 0.002, seg=1)
        bx(0.03, 0.022, 0.17, -0.045, 0.068, 0, 'black', 0.01)
        for s in (-1, 1):
            ball(0.028, 0.022, 0.032, -0.045, 0.06, s * 0.07, 'black')
        pts = []
        for i in range(60):
            t = i / 59
            a = i * 1.55
            pts.append((-0.05 - 0.07 * math.sin(math.pi * t) + 0.011 * math.cos(a), 0.022 + 0.011 * math.sin(a), 0.085 - 0.13 * t))
        pipe(pts, 0.0028, 'black', 5)


def desk_lamp(x, z, color='teal', y=0.62):
    cy(0.06, 0.018, x, y + 0.009, z, color)
    pipe([(x, y + 0.02, z), (x - 0.02, y + 0.2, z - 0.02), (x + 0.07, y + 0.3, z + 0.03)], 0.008, 'chrome', 6)
    cy(0.062, 0.07, x + 0.09, y + 0.28, z + 0.045, color, r2=0.03)
    cy(0.045, 0.012, x + 0.09, y + 0.242, z + 0.045, 'lamp', bevel=0)


def leaf(base, az, elev, length, width, m='leaf', droop=0.5):
    """Один лист: изогнутая пластинка."""
    d = Vector((math.cos(az) * math.cos(elev), math.sin(elev), math.sin(az) * math.cos(elev)))
    side = Vector((-math.sin(az), 0, math.cos(az)))
    up = side.cross(d).normalized()
    if up.y < 0:
        up = -up
    rings = []
    for i in range(6):
        t = i / 5
        c = Vector(base) + d * (length * t) - Vector((0, droop * length * t * t, 0))
        w = width * max(0.06, math.sin(math.pi * (0.12 + 0.86 * t)))
        th = 0.004
        rings.append([V(*(c - side * w)), V(*(c + up * th - up * w * 0.25)), V(*(c + side * w)), V(*(c - up * th - up * w * 0.25))])
    lib.loft('leaf', rings, M(m), sharp=70)


def pot(x, z, r=0.13, h=0.2, color='terra'):
    lib.lathe('pot', [(r * 0.72, 0.0), (r * 0.8, 0.012), (r, h - 0.025), (r * 1.08, h - 0.02), (r * 1.08, h), (r * 0.9, h),
                      (r * 0.88, h - 0.03)], V(x, 0, z), M(color), seg=22, cap=(True, False))
    cy(r * 0.89, 0.01, x, h - 0.035, z, 'soil', bevel=0)


def bush(x, z, y, n, length, width, droop=0.55):
    for i in range(n):
        az = i * 2.39996
        el = 0.25 + 1.1 * ((i % 7) / 7)
        leaf((x, y, z), az, el, length * random.uniform(0.7, 1.15), width, 'leaf' if i % 3 else 'leaf2', droop)


def books(x0, x1, y, z, depth=0.2):
    x = x0
    cols = ['red', 'blue', 'green', 'mustard', 'plum', 'teal', 'cream', 'dark']
    while x < x1:
        w = random.uniform(0.025, 0.055)
        h = random.uniform(0.17, 0.25)
        lean = 0.18 if random.random() < 0.08 else 0
        if x + w > x1:
            break
        o = bx(w * 0.92, h, depth * random.uniform(0.8, 1), x + w / 2, y + h / 2, z, random.choice(cols), 0.004, seg=1)
        o.rotation_euler = (0, lean, 0)
        x += w + (0.03 if lean else 0.002)


# ---------------- рабочие места ----------------
def workstation(extra, fabric='blue', top='oak', w=1.42, drawers=True):
    """Стол в дальнем ряду и кресло перед ним. Центр области 3×2: стол z=-0.22, кресло z=+0.23."""
    with at(0, -0.22):
        desk(w, 0.56, top, drawers)
        extra()
    with at(0, 0.23):
        chair(fabric)


def i_phone():
    def stuff():
        phone(-0.36, 0.06, ry=0.25)
        monitor(0.02, -0.12, 'call')
        keyboard(0.0, 0.1)
        mouse(0.25, 0.11)
        mug(0.45, 0.02, 'teal')
        papers(-0.56, 0.02, 3)
    workstation(stuff, 'teal')


def i_papers():
    def stuff():
        papers(-0.45, 0.03, 16)
        papers(-0.23, -0.1, 9)
        papers(0.02, 0.09, 2)
        binder(0.38, -0.14, 'red')
        binder(0.43, -0.14, 'blue')
        binder(0.48, -0.14, 'mustard', h=0.18)
        desk_lamp(-0.58, -0.16, 'mustard')
        bx(0.05, 0.035, 0.09, 0.24, 0.64, 0.08, 'red', 0.012)
        cy(0.03, 0.09, 0.56, 0.665, 0.08, 'dark')
        for k, c in enumerate(('red', 'blue', 'mustard')):
            pipe([(0.56 + k * 0.012 - 0.012, 0.68, 0.08), (0.56 + k * 0.03 - 0.03, 0.77, 0.07 + k * 0.01)], 0.005, c, 5)
    workstation(stuff, 'mustard')


def i_sales():
    def stuff():
        phone(-0.46, 0.04)
        monitor(-0.08, -0.12, 'chart', ry=0.12)
        keyboard(-0.06, 0.1)
        mouse(0.17, 0.11)
        # кассовый терминал и копилка
        bx(0.2, 0.09, 0.2, 0.44, 0.665, -0.03, 'green', 0.02)
        bx(0.16, 0.09, 0.02, 0.44, 0.755, -0.08, 'black', 0.006, rx=-0.35)
        quad(0.13, 0.06, 0.44, 0.757, -0.066, screen_mat('chart'))
        for r in range(3):
            for c in range(4):
                bx(0.025, 0.012, 0.022, 0.39 + c * 0.033, 0.715, 0.01 + r * 0.03, 'white', 0.003, seg=1)
        for k in range(4):
            cy(0.025, 0.008, 0.6, 0.625 + k * 0.009, 0.14, 'mustard', bevel=0.002)
    workstation(stuff, 'green', 'walnut')


def i_design():
    def stuff():
        monitor(-0.12, -0.14, 'design', ry=0.1, w=0.56, h=0.33)
        keyboard(-0.3, 0.11)
        bx(0.34, 0.012, 0.23, 0.18, 0.627, 0.08, 'black', 0.006)
        quad_tab = bx(0.25, 0.004, 0.17, 0.18, 0.634, 0.08, 'dark', 0.001)
        pipe([(0.28, 0.642, 0.13), (0.38, 0.65, 0.04)], 0.006, 'white', 6)
        for k, c in enumerate(('red', 'mustard', 'teal', 'plum', 'blue', 'green')):
            bx(0.05, 0.003, 0.05, 0.36 + (k % 2) * 0.058, 0.622, -0.14 + (k // 2) * 0.058, c, 0.001, seg=1)
        mug(0.57, 0.05, 'plum')
        desk_lamp(-0.6, -0.14, 'red')
        _ = quad_tab
    workstation(stuff, 'plum', 'white')


def i_dev():
    def stuff():
        monitor(-0.23, -0.12, 'code', ry=0.22, w=0.44, h=0.27)
        monitor(0.23, -0.12, 'code', ry=-0.22, w=0.44, h=0.27)
        keyboard(-0.02, 0.11)
        mouse(0.24, 0.11)
        mug(-0.5, 0.08, 'dark')
        mug(-0.58, -0.02, 'red')
        ball(0.04, 0.045, 0.04, 0.58, 0.665, -0.05, 'mustard')
        ball(0.028, 0.028, 0.028, 0.58, 0.725, -0.05, 'mustard')
        ball(0.02, 0.008, 0.012, 0.58, 0.72, -0.017, 'red')
    workstation(stuff, 'dark', 'walnut', drawers=False)
    bx(0.17, 0.36, 0.34, 0.5, 0.19, -0.22, 'black', 0.012)
    for k in range(3):
        bx(0.09, 0.008, 0.006, 0.5, 0.30 - k * 0.022, -0.046, 'grey', 0.001)
    ball(0.012, 0.012, 0.006, 0.5, 0.34, -0.045, 'led_b')


def i_testlab():
    def stuff():
        monitor(-0.3, -0.12, 'code', ry=0.2)
        keyboard(-0.2, 0.11)
        for k, x in enumerate((0.16, 0.33, 0.49)):
            bx(0.09, 0.016, 0.17, x, 0.63, 0.04, 'black', 0.006, ry=0.1 * (k - 1))
            quad_w = 0.074
            bx(quad_w, 0.002, 0.14, x, 0.639, 0.04, ('led_g', 'led_b', 'led_o')[k], 0.0, ry=0.1 * (k - 1))
        bx(0.42, 0.17, 0.14, 0.32, 0.71, -0.17, 'grey', 0.014)
        for i in range(8):
            ball(0.01, 0.01, 0.006, 0.16 + i * 0.047, 0.74, -0.098, ('led_g', 'led_g', 'led_o')[i % 3])
        for i in range(3):
            cy(0.02, 0.02, 0.2 + i * 0.09, 0.675, -0.095, 'black')
        pipe([(0.16, 0.63, 0.0), (0.05, 0.625, -0.08), (0.1, 0.66, -0.17)], 0.006, 'red', 5)
        pipe([(0.49, 0.63, -0.03), (0.6, 0.63, -0.1), (0.53, 0.68, -0.17)], 0.006, 'blue', 5)
    workstation(stuff, 'grey', 'white', drawers=False)


def i_support():
    def stuff():
        monitor(0.0, -0.12, 'mail')
        keyboard(0.0, 0.11)
        mouse(0.25, 0.11)
        phone(-0.44, 0.0, ry=0.3)
        # гарнитура на подставке
        cy(0.05, 0.012, 0.46, 0.626, -0.04, 'metal')
        cy(0.008, 0.17, 0.46, 0.71, -0.04, 'chrome')
        pipe([(0.39, 0.75, -0.04), (0.4, 0.81, -0.04), (0.46, 0.84, -0.04), (0.52, 0.81, -0.04), (0.53, 0.75, -0.04)], 0.011, 'black', 6)
        for s in (-1, 1):
            ball(0.025, 0.035, 0.035, 0.46 + s * 0.072, 0.735, -0.04, 'red')
        mug(0.62, 0.1, 'mustard')
    workstation(stuff, 'red', 'white')


def i_hr():
    def stuff():
        monitor(-0.2, -0.12, 'mail', ry=0.15)
        keyboard(-0.1, 0.1)
        papers(0.3, 0.05, 4)
        for k in range(3):
            bx(0.16, 0.012, 0.2, 0.5, 0.63 + k * 0.014, -0.08, ('red', 'blue', 'green')[k], 0.003, ry=0.08 * k)
        pot(0.0, 0.0, 0.001, 0.001)
        cy(0.045, 0.07, -0.55, 0.655, -0.02, 'ceramic', r2=0.055)
        bush(-0.55, -0.02, 0.69, 16, 0.12, 0.022)
    workstation(stuff, 'teal', 'oak')


def i_accountant():
    def stuff():
        monitor(-0.18, -0.12, 'sheet', ry=0.1, w=0.46)
        keyboard(-0.1, 0.1)
        mouse(0.14, 0.11)
        bx(0.11, 0.025, 0.16, 0.28, 0.633, 0.06, 'dark', 0.008)
        bx(0.085, 0.004, 0.035, 0.28, 0.648, 0.006, 'led_g', 0.0)
        for r in range(4):
            for c in range(3):
                bx(0.02, 0.007, 0.018, 0.255 + c * 0.028, 0.648, 0.045 + r * 0.025, 'white', 0.002, seg=1)
        for k, c in enumerate(('dark', 'dark', 'red', 'dark', 'blue')):
            binder(0.42 + k * 0.05, -0.15, c, h=0.22)
        desk_lamp(-0.6, -0.14, 'green')
    workstation(stuff, 'dark', 'walnut')


def i_marketing():
    """Доска с планом кампании и столик с макетами."""
    with at(0, -0.3):
        for s in (-1, 1):
            pipe([(s * 0.62, 0.0, 0.14), (s * 0.62, 1.22, 0), (s * 0.62, 0.0, -0.14)], 0.016, 'metal')
        bx(1.34, 0.74, 0.04, 0, 0.86, 0, 'chrome', 0.008)
        quad(1.28, 0.68, 0, 0.86, 0.0215, pic_mat('wb', 'whiteboard.png'))
        bx(1.2, 0.02, 0.07, 0, 0.485, 0.04, 'chrome', 0.005)
        for k, c in enumerate(('red', 'blue', 'black', 'green')):
            pipe([(-0.3 + k * 0.1, 0.505, 0.05), (-0.23 + k * 0.1, 0.505, 0.05)], 0.008, c, 6)
        for k, c in enumerate(('mustard', 'red', 'teal', 'mustard', 'plum')):
            bx(0.07, 0.07, 0.006, 0.34 + (k % 3) * 0.09, 0.93 - (k // 3) * 0.09, 0.025, c, 0.0)


def i_studio():
    """Большой стол игровой студии, 5×2."""
    with at(0, -0.22):
        desk(2.36, 0.58, 'walnut', False)
        bx(0.035, 0.56, 0.45, -0.4, 0.30, 0, 'metal')
        bx(0.035, 0.56, 0.45, 0.4, 0.30, 0, 'metal')
        monitor(-0.52, -0.08, 'design', ry=0.35, w=0.46, h=0.27)
        monitor(0.0, -0.15, 'game', w=0.62, h=0.36)
        monitor(0.52, -0.08, 'code', ry=-0.35, w=0.46, h=0.27)
        keyboard(-0.04, 0.12)
        mouse(0.22, 0.12)
        for s in (-1, 1):
            bx(0.1, 0.19, 0.11, s * 0.95, 0.715, -0.1, 'black', 0.02)
            cy(0.032, 0.012, s * 0.95, 0.73, -0.04, 'grey')
        bx(0.15, 0.035, 0.09, 0.66, 0.64, 0.14, 'dark', 0.016)
        for s in (-1, 1):
            ball(0.022, 0.012, 0.022, 0.66 + s * 0.05, 0.662, 0.14, 'red' if s > 0 else 'blue')
        mug(-0.78, 0.1, 'plum')
        for k in range(3):
            ball(0.035, 0.05, 0.035, -1.05 + k * 0.001, 0.67 + k * 0.001, -0.1, ('teal', 'red', 'green')[k])
        bx(2.2, 0.02, 0.02, 0, 0.575, -0.26, 'led_b', 0.004)
    with at(0, 0.23):
        chair('red')
        bx(0.2, 0.09, 0.055, 0, 0.9, 0.22, 'black', 0.025)


def i_server():
    with at(0, -0.25):
        bx(0.46, 1.25, 0.4, 0, 0.64, 0, 'black', 0.02)
        for i in range(9):
            y = 0.14 + i * 0.125
            bx(0.4, 0.105, 0.012, 0, y, 0.2, 'dark', 0.004)
            for k in range(3):
                ball(0.008, 0.008, 0.005, -0.16 + k * 0.028, y + 0.02, 0.21, ('led_g', 'led_g', 'led_b', 'led_o')[(i + k) % 4])
            for k in range(6):
                bx(0.008, 0.06, 0.004, 0.01 + k * 0.026, y - 0.008, 0.207, 'black', 0.001, seg=1)
        for s in (-1, 1):
            pipe([(s * 0.18, 1.26, -0.1), (s * 0.2, 1.36, -0.16), (s * 0.19, 1.3, -0.23), (s * 0.19, 0.05, -0.22)], 0.016, 'blue' if s < 0 else 'mustard', 6)


def i_boss():
    """Кабинет директора: кресло сзади, стол перед ним (сидит лицом к игроку). 4×2."""
    with at(-0.25, -0.25, math.pi):
        chair('black')
        bx(0.36, 0.2, 0.06, 0, 0.93, 0.225, 'black', 0.03, seg=3)
    with at(0, 0.21):
        bx(1.8, 0.05, 0.6, 0, 0.6, 0, 'walnut', 0.01)
        for s in (-1, 1):
            bx(0.3, 0.55, 0.52, s * 0.7, 0.3, 0, 'walnut', 0.01)
        bx(1.1, 0.4, 0.025, 0, 0.36, 0.22, 'walnut', 0.008)
        bx(1.0, 0.012, 0.012, 0, 0.5, 0.236, 'mustard', 0.004)
        monitor(0.36, -0.02, 'chart', ry=math.pi - 0.25, y=0.625)
        keyboard(-0.2, -0.17, 0.625, math.pi)
        papers(-0.52, -0.06, 3, 0.625)
        bx(0.24, 0.06, 0.05, 0.0, 0.655, 0.22, 'mustard', 0.008)
        cy(0.012, 0.12, 0.66, 0.685, 0.12, 'mustard')
        ball(0.045, 0.045, 0.045, 0.66, 0.78, 0.12, 'mustard')
        cy(0.045, 0.014, 0.66, 0.632, 0.12, 'black')
        desk_lamp(-0.76, 0.02, 'green', 0.625)


# ---------------- отдых ----------------
def i_cooler():
    with at(0, -0.25):
        bx(0.3, 0.72, 0.3, 0, 0.37, 0, 'white', 0.03)
        cy(0.135, 0.3, 0, 0.93, 0, 'water', r2=0.135, bevel=0.04)
        cy(0.05, 0.06, 0, 0.76, 0, 'water')
        bx(0.18, 0.14, 0.03, 0, 0.55, 0.145, 'grey', 0.006)
        for s, c in ((-1, 'blue'), (1, 'red')):
            bx(0.032, 0.035, 0.04, s * 0.045, 0.59, 0.17, c, 0.006)
        cy(0.035, 0.08, 0.19, 0.6, 0.02, 'paper', r2=0.045)


def i_coffee():
    with at(0, -0.25):
        bx(0.92, 0.6, 0.42, 0, 0.3, 0, 'walnut', 0.012)
        for s in (-1, 1):
            bx(0.43, 0.5, 0.012, s * 0.225, 0.3, 0.215, 'walnut', 0.006)
            bx(0.012, 0.14, 0.016, s * 0.04, 0.38, 0.228, 'chrome', 0.005)
        bx(0.96, 0.035, 0.46, 0, 0.617, 0, 'white', 0.008)
        bx(0.3, 0.34, 0.24, -0.18, 0.81, -0.05, 'red', 0.035)
        bx(0.18, 0.15, 0.03, -0.18, 0.77, 0.075, 'black', 0.006)
        cy(0.018, 0.05, -0.18, 0.83, 0.095, 'chrome')
        bx(0.17, 0.015, 0.11, -0.18, 0.645, 0.1, 'chrome', 0.004)
        for k in range(3):
            ball(0.013, 0.013, 0.006, -0.25 + k * 0.035, 0.94, 0.072, ('led_o', 'led_g', 'led_b')[k])
        mug(-0.18, 0.1, 'ceramic', 0.652)
        for k, c in enumerate(('teal', 'mustard', 'plum')):
            mug(0.14 + k * 0.1, 0.06, c, 0.635)
        cy(0.06, 0.13, 0.3, 0.7, -0.1, 'ceramic')
        cy(0.065, 0.02, 0.3, 0.775, -0.1, 'walnut')


def i_kitchen():
    with at(0, -0.25):
        bx(1.3, 0.6, 0.44, -0.3, 0.3, 0, 'cream', 0.012)
        for k in range(3):
            x = -0.73 + k * 0.43
            bx(0.4, 0.5, 0.012, x, 0.31, 0.225, 'cream', 0.006)
            bx(0.1, 0.012, 0.014, x, 0.5, 0.238, 'chrome', 0.004)
        bx(1.34, 0.035, 0.48, -0.3, 0.617, 0, 'walnut', 0.008)
        bx(0.38, 0.22, 0.28, -0.68, 0.745, -0.04, 'white', 0.02)  # микроволновка
        bx(0.24, 0.15, 0.008, -0.73, 0.745, 0.103, 'black', 0.003)
        bx(0.015, 0.16, 0.02, -0.575, 0.745, 0.11, 'chrome', 0.004)
        bx(0.26, 0.012, 0.2, -0.2, 0.64, 0.02, 'chrome', 0.004)  # мойка
        pipe([(-0.2, 0.64, -0.12), (-0.2, 0.79, -0.12), (-0.2, 0.8, -0.05), (-0.2, 0.75, -0.02)], 0.014, 'chrome')
        cy(0.11, 0.02, 0.14, 0.645, 0.02, 'ceramic')
        for k, (dx, c) in enumerate(((-0.04, 'red'), (0.04, 'mustard'), (0.0, 'green'))):
            ball(0.042, 0.042, 0.042, 0.14 + dx, 0.69 + 0.02 * (k == 2), 0.02 + 0.03 * (k - 1), c)
        bx(0.56, 1.18, 0.46, 0.66, 0.6, 0, 'white', 0.04)  # холодильник
        bx(0.54, 0.008, 0.01, 0.66, 0.82, 0.233, 'grey', 0.002)
        for y in (0.96, 0.62):
            bx(0.022, 0.2, 0.03, 0.47, y, 0.245, 'chrome', 0.008)
        for k, c in enumerate(('red', 'teal', 'mustard')):
            bx(0.07, 0.07, 0.008, 0.6 + k * 0.09, 1.02 - k * 0.035, 0.233, c, 0.002, ry=0)


def i_sofa():
    with at(0, -0.22):
        bx(1.36, 0.16, 0.54, 0, 0.19, 0, 'teal', 0.05, seg=3)
        bx(1.36, 0.4, 0.17, 0, 0.47, -0.21, 'teal', 0.07, seg=3)
        for s in (-1, 1):
            bx(0.17, 0.3, 0.54, s * 0.65, 0.36, 0, 'teal', 0.07, seg=3)
            for z in (-0.2, 0.2):
                cy(0.025, 0.11, s * 0.6, 0.055, z, 'walnut', r2=0.034)
        for s in (-1, 1):
            bx(0.55, 0.11, 0.4, s * 0.285, 0.32, 0.05, 'teal', 0.05, seg=3)
            bx(0.52, 0.22, 0.11, s * 0.28, 0.48, -0.11, 'teal', 0.055, rx=-0.12, seg=3)
        bx(0.24, 0.22, 0.08, -0.45, 0.47, -0.04, 'mustard', 0.04, rx=-0.25, ry=0.3, seg=3)
        bx(0.22, 0.2, 0.08, 0.46, 0.46, -0.04, 'cream', 0.04, rx=-0.25, ry=-0.3, seg=3)


def i_pingpong():
    """Стол 4×2 (задние ряды), игрок спереди."""
    with at(0, -0.25):
        bx(1.7, 0.035, 0.88, 0, 0.6, 0, 'teal', 0.008)
        bx(1.66, 0.002, 0.012, 0, 0.619, 0, 'white', 0.0)
        for s in (-1, 1):
            bx(1.7, 0.002, 0.018, 0, 0.619, s * 0.425, 'white', 0.0)
            bx(0.018, 0.002, 0.86, s * 0.84, 0.619, 0, 'white', 0.0)
            for z in (-0.32, 0.32):
                pipe([(s * 0.66, 0.59, z), (s * 0.74, 0.02, z * 1.15)], 0.022, 'metal')
        for i in range(19):
            bx(0.003, 0.08, 0.003, 0, 0.66, -0.45 + i * 0.05, 'white', 0.0)
        bx(0.01, 0.014, 0.94, 0, 0.705, 0, 'white', 0.002)
        for s in (-1, 1):
            cy(0.01, 0.12, 0, 0.66, s * 0.47, 'metal')
        for x, z, c in ((-0.55, 0.2, 'red'), (0.55, -0.2, 'blue')):
            cy(0.065, 0.014, x, 0.625, z, c)
            bx(0.025, 0.012, 0.09, x, 0.625, z + 0.1, 'walnut', 0.004)
        ball(0.018, 0.018, 0.018, 0.2, 0.636, 0.1, 'mustard')


def i_arcade():
    with at(0, -0.27):
        bx(0.46, 0.66, 0.36, 0, 0.33, 0, 'plum', 0.025)
        bx(0.46, 0.55, 0.26, 0, 0.93, -0.06, 'plum', 0.025)
        bx(0.46, 0.14, 0.36, 0, 1.27, -0.01, 'plum', 0.03)
        bx(0.4, 0.09, 0.008, 0, 1.27, 0.175, 'led_o', 0.002)
        bx(0.39, 0.35, 0.02, 0, 0.95, 0.075, 'black', 0.006, rx=-0.16)
        quad(0.34, 0.29, 0, 0.952, 0.093, screen_mat('game'))
        bx(0.46, 0.04, 0.18, 0, 0.68, 0.22, 'dark', 0.008, rx=0.12)
        pipe([(-0.11, 0.69, 0.22), (-0.11, 0.76, 0.22)], 0.009, 'chrome', 6)
        ball(0.028, 0.028, 0.028, -0.11, 0.775, 0.22, 'red')
        for k, c in enumerate(('led_g', 'led_b', 'led_o')):
            cy(0.022, 0.016, 0.02 + k * 0.065, 0.705, 0.22 + 0.02 * (k % 2), c)
        for s in (-1, 1):
            bx(0.02, 1.3, 0.3, s * 0.236, 0.67, -0.02, 'mustard', 0.008)
        bx(0.12, 0.16, 0.008, 0, 0.3, 0.182, 'black', 0.003)


# ---------------- уют и порядок ----------------
def i_plant():
    pot(0, 0, 0.13, 0.19)
    bush(0, 0, 0.17, 46, 0.25, 0.045)


def i_ficus():
    pot(0, 0, 0.17, 0.27, 'ceramic')
    pipe([(0, 0.2, 0), (0.02, 0.55, 0.01), (-0.01, 0.82, 0)], [0.028, 0.022, 0.014], 'walnut')
    for i in range(120):
        a = i * 2.39996
        r = 0.2 * math.sqrt((i % 30) / 30)
        y = 0.62 + 0.55 * (i / 120)
        rr = r * (1.0 - abs(y - 0.9) * 1.4)
        leaf((math.cos(a) * rr, y, math.sin(a) * rr), a + random.uniform(-0.5, 0.5), random.uniform(-0.2, 0.7), 0.12, 0.038,
             'leaf' if i % 3 else 'leaf2', 0.4)


def i_palm():
    pot(0, 0, 0.16, 0.24, 'dark')
    for k in range(5):
        h = 0.55 + k * 0.11
        a0 = k * 1.9
        top = (math.cos(a0) * 0.05, h, math.sin(a0) * 0.05)
        pipe([(0, 0.2, 0), (top[0] * 0.4, h * 0.6, top[2] * 0.4), top], 0.012, 'green', 6)
        for i in range(9):
            az = a0 + (i - 4) * 0.42
            leaf(top, az, 0.55 - abs(i - 4) * 0.08, 0.27, 0.022, 'leaf2' if k % 2 else 'leaf', 0.85)


def i_cactus():
    pot(0, 0, 0.11, 0.15)
    lib.lathe('cactus', [(0.05, 0.0), (0.072, 0.08), (0.07, 0.26), (0.05, 0.31), (0.001, 0.335)], V(0, 0.11, 0), M('leaf'), seg=12, sharp=20)
    for s, h in ((-1, 0.24), (1, 0.3)):
        pipe([(s * 0.05, h, 0), (s * 0.12, h + 0.01, 0), (s * 0.13, h + 0.1, 0)], [0.032, 0.033, 0.028], 'leaf', 10)
        ball(0.028, 0.028, 0.028, s * 0.13, h + 0.1, 0, 'leaf')
    for k in range(7):
        ball(0.016, 0.01, 0.016, 0.02 * math.cos(k), 0.45, 0.02 * math.sin(k), 'red')


def i_shelf():
    with at(0, -0.04):
        for s in (-1, 1):
            bx(0.04, 1.28, 0.3, s * 0.68, 0.64, 0, 'oak', 0.008)
        for k in range(5):
            bx(1.36, 0.035, 0.3, 0, 0.04 + k * 0.31, 0, 'oak', 0.006)
        bx(1.34, 1.26, 0.015, 0, 0.66, -0.145, 'walnut', 0.003)
        books(-0.64, 0.1, 0.06, 0, 0.21)
        books(-0.3, 0.64, 0.37, 0, 0.21)
        books(-0.64, 0.3, 0.68, 0, 0.21)
        books(-0.64, -0.2, 0.99, 0, 0.21)
        books(0.2, 0.64, 0.99, 0, 0.21)
        cy(0.06, 0.1, 0.44, 0.74, 0.02, 'ceramic', r2=0.07)
        bush(0.44, 0.02, 0.79, 18, 0.13, 0.025)
        bx(0.2, 0.2, 0.22, 0.42, 0.16, 0, 'card', 0.012)
        ball(0.08, 0.08, 0.08, -0.46, 0.46, 0.02, 'teal')


def i_cabinet():
    bx(0.9, 0.72, 0.38, 0, 0.38, 0, 'grey', 0.014)
    for s in (-1, 1):
        for k in range(3):
            y = 0.62 - k * 0.22
            bx(0.41, 0.2, 0.012, s * 0.22, y, 0.195, 'grey', 0.006)
            bx(0.1, 0.014, 0.014, s * 0.22, y + 0.05, 0.208, 'chrome', 0.004)
            bx(0.07, 0.035, 0.004, s * 0.22, y - 0.01, 0.202, 'paper', 0.001)
    bx(0.3, 0.14, 0.24, -0.2, 0.81, 0, 'card', 0.008)
    papers(0.2, 0.0, 8, 0.74)


def i_printer():
    bx(0.42, 0.5, 0.4, 0, 0.25, 0, 'dark', 0.015)
    bx(0.38, 0.19, 0.01, 0, 0.36, 0.2, 'grey', 0.005)
    bx(0.38, 0.19, 0.01, 0, 0.14, 0.2, 'grey', 0.005)
    for y in (0.4, 0.18):
        bx(0.12, 0.016, 0.02, 0, y, 0.212, 'black', 0.004)
    bx(0.46, 0.22, 0.42, 0, 0.62, 0, 'white', 0.035)
    bx(0.42, 0.05, 0.36, 0, 0.755, -0.02, 'white', 0.02)
    bx(0.3, 0.012, 0.16, 0, 0.665, 0.25, 'dark', 0.004)
    bx(0.2, 0.004, 0.18, 0, 0.675, 0.24, 'paper', 0.001)
    bx(0.14, 0.012, 0.07, 0.13, 0.74, 0.17, 'black', 0.004, rx=0.35)
    ball(0.009, 0.009, 0.005, 0.18, 0.66, 0.212, 'led_g')


def i_lamp():
    cy(0.16, 0.025, 0, 0.012, 0, 'metal')
    cy(0.014, 1.3, 0, 0.66, 0, 'metal')
    lib.lathe('shade', [(0.2, 0.0), (0.12, 0.22), (0.11, 0.22), (0.19, 0.0)], V(0, 1.22, 0), M('cream'), seg=24, cap=(False, False))
    ball(0.055, 0.065, 0.055, 0, 1.3, 0, 'lamp')


def i_aquarium():
    bx(1.3, 0.48, 0.38, 0, 0.24, 0, 'walnut', 0.015)
    for s in (-1, 1):
        bx(0.6, 0.38, 0.012, s * 0.32, 0.25, 0.195, 'walnut', 0.006)
    bx(1.24, 0.03, 0.34, 0, 0.5, 0, 'black', 0.006)
    bx(1.2, 0.05, 0.3, 0, 0.54, 0, 'cream', 0.01)
    for i in range(16):
        ball(random.uniform(0.02, 0.05), 0.02, random.uniform(0.02, 0.045), random.uniform(-0.55, 0.55), 0.565,
             random.uniform(-0.1, 0.1), random.choice(('grey', 'card', 'cream')))
    for x in (-0.45, -0.38, 0.4, 0.5):
        for k in range(5):
            leaf((x, 0.56, random.uniform(-0.08, 0.08)), random.uniform(0, 6.3), random.uniform(1.0, 1.5), random.uniform(0.14, 0.3), 0.02,
                 'leaf2', 0.1)
    for x, y, z, c, s in ((-0.2, 0.74, 0.02, 'led_o', 1), (0.12, 0.68, -0.04, 'red', -1), (0.28, 0.82, 0.05, 'mustard', 1),
                          (-0.02, 0.86, -0.02, 'led_b', -1)):
        ball(0.045, 0.028, 0.017, x, y, z, c)
        bx(0.035, 0.045, 0.005, x - s * 0.052, y, z, c, 0.004)
        ball(0.006, 0.006, 0.006, x + s * 0.027, y + 0.008, z + 0.014, 'black', 8, 5)
    for x in (-0.605, 0.605):
        for z in (-0.155, 0.155):
            bx(0.016, 0.45, 0.016, x, 0.74, z, 'black', 0.003)
    bx(1.24, 0.035, 0.34, 0, 0.975, 0, 'black', 0.01)
    bx(1.19, 0.42, 0.005, 0, 0.75, 0.155, 'glass', 0.0)


def i_partition():
    """Офисная перегородка на 2 клетки: гасит шум."""
    bx(0.98, 0.82, 0.055, 0, 0.52, 0, 'blue', 0.018)
    bx(1.0, 0.035, 0.07, 0, 0.945, 0, 'chrome', 0.008)
    for s in (-1, 1):
        bx(0.03, 0.9, 0.07, s * 0.485, 0.49, 0, 'chrome', 0.008)
        bx(0.05, 0.035, 0.26, s * 0.4, 0.02, 0, 'metal', 0.01)
    for k, c in enumerate(('paper', 'mustard', 'paper')):
        bx(0.14, 0.17, 0.004, -0.25 + k * 0.22, 0.66 - 0.04 * (k % 2), 0.031, c, 0.001)


def i_whiteboard():
    i_marketing()


def i_tv():
    bx(1.24, 0.3, 0.34, 0, 0.19, 0, 'walnut', 0.012)
    for s in (-1, 1):
        for z in (-0.12, 0.12):
            pipe([(s * 0.55, 0.06, z), (s * 0.58, 0.0, z * 1.2)], 0.018, 'metal', 6)
        bx(0.56, 0.22, 0.008, s * 0.3, 0.19, 0.172, 'dark', 0.003)
    bx(0.2, 0.012, 0.14, 0, 0.346, 0, 'black', 0.004)
    bx(0.05, 0.1, 0.03, 0, 0.39, -0.03, 'black', 0.006)
    bx(1.06, 0.62, 0.035, 0, 0.74, 0, 'black', 0.01)
    quad(1.02, 0.58, 0, 0.74, 0.0185, screen_mat('chart'))


def i_bin():
    lib.lathe('bin', [(0.095, 0.0), (0.12, 0.3), (0.128, 0.31), (0.11, 0.31), (0.09, 0.02)], V(0, 0, 0), M('grey'), seg=18, cap=(True, False))
    for i in range(5):
        ball(0.04, 0.035, 0.04, random.uniform(-0.04, 0.04), 0.2 + i * 0.022, random.uniform(-0.04, 0.04), 'paper', 7, 5)


def i_coatrack():
    cy(0.17, 0.03, 0, 0.015, 0, 'walnut')
    cy(0.022, 1.45, 0, 0.73, 0, 'walnut')
    for k in range(6):
        a = k * math.pi / 3
        y = 1.3 + (k % 2) * 0.1
        pipe([(0, y, 0), (math.cos(a) * 0.14, y + 0.06, math.sin(a) * 0.14)], 0.012, 'walnut', 6)
        ball(0.02, 0.02, 0.02, math.cos(a) * 0.14, y + 0.06, math.sin(a) * 0.14, 'walnut')
    lib.loft('coat', [[V(0.14 + dx * sx, y, dz * sz) for dx, dz in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
                      for y, sx, sz in ((0.75, 0.1, 0.075), (1.0, 0.085, 0.065), (1.24, 0.075, 0.05), (1.32, 0.02, 0.02))],
             M('red'))
    ball(0.09, 0.05, 0.09, -0.11, 1.45, 0.02, 'mustard')


def i_painting():
    """Мольберт с картиной."""
    for s in (-1, 1):
        pipe([(s * 0.2, 0.0, 0.1), (s * 0.04, 1.3, 0)], 0.016, 'oak', 6)
    pipe([(0, 0.0, -0.24), (0, 1.22, -0.01)], 0.016, 'oak', 6)
    bx(0.5, 0.025, 0.07, 0, 0.55, 0.075, 'oak', 0.006)
    bx(0.56, 0.44, 0.03, 0, 0.8, 0.055, 'oak', 0.008)
    quad(0.5, 0.38, 0, 0.802, 0.0725, pic_mat('art1', 'art1.png'))


# ---------------- стены ----------------
WALL_H = 1.55


def i_wall():
    bx(T, WALL_H, 0.1, 0, WALL_H / 2, 0, lib.mat('wall', '#d8d2c6', rough=0.95), 0.0)
    bx(T, 0.09, 0.016, 0, 0.045, 0.057, lib.mat('skirt', '#8d8577', rough=0.6), 0.004)
    bx(T, 0.045, 0.12, 0, WALL_H + 0.022, 0, lib.mat('cap', '#8d8577', rough=0.6), 0.008)


def i_window():
    """Окно на две клетки."""
    wall = lib.mat('wall', '#d8d2c6', rough=0.95)
    trim = lib.mat('skirt', '#8d8577', rough=0.6)
    bx(1.0, 0.5, 0.1, 0, 0.25, 0, wall, 0.0)
    bx(1.0, WALL_H - 1.3, 0.1, 0, (WALL_H + 1.3) / 2, 0, wall, 0.0)
    for s in (-1, 1):
        bx(0.1, 0.8, 0.1, s * 0.45, 0.9, 0, wall, 0.0)
    bx(1.0, 0.09, 0.016, 0, 0.045, 0.057, trim, 0.004)
    bx(1.0, 0.045, 0.12, 0, WALL_H + 0.022, 0, lib.mat('cap', '#8d8577', rough=0.6), 0.008)
    frame = lib.mat('frame', '#f0ece3', rough=0.5)
    for y in (0.51, 0.9, 1.29):
        bx(0.8, 0.035 if y != 0.9 else 0.022, 0.06, 0, y, 0.01, frame, 0.005)
    for x in (-0.39, 0.0, 0.39):
        bx(0.035 if x else 0.022, 0.8, 0.06, x, 0.9, 0.01, frame, 0.005)
    bx(0.92, 0.03, 0.17, 0, 0.485, 0.04, frame, 0.006)
    quad(0.78, 0.76, 0, 0.9, -0.012, lib.mat('sky', '#9fc4e0', rough=0.15, emit='#a9cbe8', emit_k=0.55))
    cy(0.04, 0.06, 0.24, 0.53, 0.07, 'terra', r2=0.05)
    bush(0.24, 0.07, 0.56, 12, 0.08, 0.018)


def i_door():
    """Вход на две клетки."""
    wall = lib.mat('wall', '#d8d2c6', rough=0.95)
    trim = lib.mat('skirt', '#8d8577', rough=0.6)
    for s in (-1, 1):
        bx(0.13, WALL_H, 0.1, s * 0.435, WALL_H / 2, 0, wall, 0.0)
        bx(0.035, 1.42, 0.13, s * 0.362, 0.71, 0, trim, 0.008)
    bx(1.0, WALL_H - 1.42, 0.1, 0, (WALL_H + 1.42) / 2, 0, wall, 0.0)
    bx(0.76, 0.035, 0.13, 0, 1.43, 0, trim, 0.008)
    bx(1.0, 0.045, 0.12, 0, WALL_H + 0.022, 0, lib.mat('cap', '#8d8577', rough=0.6), 0.008)
    for s in (-1, 1):
        bx(0.33, 1.38, 0.035, s * 0.172, 0.7, 0, 'walnut', 0.006)
        bx(0.2, 0.55, 0.008, s * 0.172, 0.98, 0.02, 'glass', 0.003)
        bx(0.022, 0.2, 0.03, s * 0.04, 0.72, 0.035, 'chrome', 0.008)
    bx(0.3, 0.11, 0.02, 0, 1.49, 0.065, 'led_g', 0.005)
    bx(0.8, 0.012, 0.3, 0, 0.006, 0.22, lib.mat('doormat', '#6b4f46', rough=1), 0.004)


def i_curb():
    """Низкий бортик с передней стороны."""
    bx(T, 0.09, 0.1, 0, 0.045, 0, lib.mat('cap', '#8d8577', rough=0.6), 0.01)


# ---------------- кабинет найма ----------------
def i_interview():
    """Стол для собеседования: кресло кандидата в (0, -0.28), сидит лицом к игроку."""
    with at(0, -0.28, math.pi):
        chair('mustard')
    with at(0, 0.16):
        bx(1.25, 0.04, 0.5, 0, 0.60, 0, 'walnut', 0.01)
        for s in (-1, 1):
            for z in (-0.18, 0.18):
                pipe([(s * 0.52, 0.58, z), (s * 0.57, 0.0, z * 1.15)], 0.022, 'metal')
        papers(-0.34, 0.02, 3)
        binder(0.5, -0.04, 'blue', h=0.17)
        mug(0.3, 0.08, 'ceramic')
        pipe([(-0.2, 0.628, 0.12), (-0.1, 0.63, 0.06)], 0.007, 'blue', 6)
        cy(0.045, 0.07, -0.54, 0.655, -0.08, 'ceramic', r2=0.055)
        bush(-0.54, -0.08, 0.69, 14, 0.1, 0.02)


def i_rug():
    bx(2.4, 0.012, 1.8, 0, 0.006, 0, lib.mat('rug', '#7c5a52', rough=1.0), 0.004)
    bx(2.1, 0.002, 1.5, 0, 0.0135, 0, lib.mat('rug2', '#b99a82', rough=1.0), 0.0)
    bx(1.9, 0.002, 1.3, 0, 0.0155, 0, lib.mat('rug3', '#6f7f8c', rough=1.0), 0.0)


# ---------------- каталог ----------------
# id: (колонки, ряды, клетка сотрудника или None, поворот лицом, поза, смещение (x, z), занимаемые клетки или None)
FACE_BACK, FACE_FRONT = math.pi, 0.0
DESK = (3, 2, (1, 1), FACE_BACK, None, (0.0, -0.02), [(0, 0), (1, 0), (2, 0)])


def desk_spec(pose):
    return DESK[:4] + (pose,) + DESK[5:]


ITEMS = {
    'phone': desk_spec('phone'), 'papers': desk_spec('write'), 'sales': desk_spec('phone'), 'design': desk_spec('type'),
    'dev': desk_spec('type'), 'testlab': desk_spec('type'), 'support': desk_spec('phone'), 'hr': desk_spec('write'),
    'accountant': desk_spec('type'),
    'marketing': (3, 2, (1, 1), FACE_BACK, 'present', (0.0, -0.05), [(0, 0), (1, 0), (2, 0)]),
    'studio': (5, 2, (2, 1), FACE_BACK, 'type', (0.0, -0.02), [(0, 0), (1, 0), (2, 0), (3, 0), (4, 0)]),
    'server': (1, 2, (0, 1), FACE_BACK, 'present', (0.0, -0.06), [(0, 0)]),
    'boss': (4, 2, (1, 0), FACE_FRONT, 'type', (0.0, 0.0), [(0, 1), (1, 1), (2, 1), (3, 1), (2, 0)]),
    'cooler': (1, 2, (0, 1), FACE_BACK, 'drink', (0.0, -0.08), [(0, 0)]),
    'coffee': (2, 2, (0, 1), FACE_BACK, 'drink', (0.07, -0.08), [(0, 0), (1, 0)]),
    'kitchen': (4, 2, (1, 1), FACE_BACK, 'eat', (0.0, -0.08), [(0, 0), (1, 0), (2, 0), (3, 0)]),
    'sofa': (3, 2, (1, 1), FACE_FRONT, 'relax', (-0.24, -0.45), [(0, 0), (1, 0), (2, 0)]),
    'pingpong': (4, 3, (1, 2), FACE_BACK, 'play', (0.0, -0.12), [(c, r) for c in range(4) for r in range(2)]),
    'arcade': (1, 2, (0, 1), FACE_BACK, 'play', (0.0, -0.1), [(0, 0)]),
    'plant': (1, 1, None), 'ficus': (1, 1, None), 'palm': (1, 1, None), 'cactus': (1, 1, None),
    'shelf': (3, 1, None), 'cabinet': (2, 1, None), 'printer': (1, 1, None), 'lamp': (1, 1, None), 'aquarium': (3, 1, None),
    'partition': (2, 1, None), 'whiteboard': (3, 1, None), 'tv': (3, 1, None), 'bin': (1, 1, None), 'coatrack': (1, 1, None),
    'painting': (1, 1, None), 'rug': (5, 4, None),
}
STRUCT = ('wall', 'window', 'door', 'curb', 'interview')


def build(name):
    lib.reset()
    random.seed(sum(map(ord, name)))
    if name == 'whiteboard':
        with at(0, 0.3):
            i_marketing()
    else:
        globals()['i_' + name]()
    lib.join_all(name)


def icon(name):
    lib.setup_render(192, 160, 20)
    lo, hi = lib.bounds()
    c = (lo + hi) / 2
    size = hi - lo
    ortho = max(size.x * 0.92 + size.y * 0.55, size.z * 1.1 + size.y * 0.55, 0.45) * 1.05
    lib.camera(c, ortho, yaw=28, pitch=32)
    lib.render(os.path.join(lib.GAME, 'ui', 'item_' + name + '.png'))


def write_geom(heights):
    out = ['-- Сгенерировано tools/art/furniture.py: размеры предметов в клетках. Не править руками.', 'return {']
    for name, spec in ITEMS.items():
        w, d, use = spec[0], spec[1], spec[2]
        if use is None:
            body = [(c, r) for c in range(w) for r in range(d)]
            s = ''
        else:
            face, pose, (ox, oz), body = spec[3], spec[4], spec[5], spec[6]
            s = f', use = {{ {use[0]}, {use[1]} }}, face = {face:.4f}, pose = "{pose}", ox = {ox}, oz = {oz}'
        cells = ', '.join('{ %d, %d }' % c for c in body)
        out.append(f'  {name} = {{ w = {w}, d = {d}, h = {heights.get(name, 1.0):.2f}, body = {{ {cells} }}{s} }},')
    out.append('}')
    with open(os.path.join(lib.GAME, 'scripts', 'geom.lua'), 'w') as f:
        f.write('\n'.join(out) + '\n')


def main():
    args = sys.argv[1:]
    only = args[args.index('--only') + 1].split(',') if '--only' in args else None
    heights = {}
    for name in list(ITEMS) + list(STRUCT):
        if only and name not in only:
            continue
        build(name)
        heights[name] = lib.bounds()[1].z
        lib.export_glb(os.path.join(lib.GAME, 'models', name + '.glb'))
        if name in ITEMS and '--no-icons' not in args:
            icon(name)
        print('готово:', name, flush=True)
    if not only:
        write_geom(heights)


if __name__ == '__main__':
    main()
