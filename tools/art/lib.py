"""Общие инструменты моделирования для «Милого Офиса» (Blender как модуль Python: pip install bpy).

Координаты Blender: X вправо, Y назад (от игрока), Z вверх. В движке (glTF) это x, -z, y:
перед предмета смотрит в +Z движка, то есть в -Y Blender.
"""
import math
import os

import bpy  # bmesh и mathutils доступны только после bpy
import bmesh
from mathutils import Matrix, Vector

T = 0.5  # сторона клетки, м

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
GAME = os.path.join(ROOT, 'game')


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    _mats.clear()


def srgb(hexcolor):
    h = hexcolor.lstrip('#')
    def lin(c):
        return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4
    return tuple(lin(int(h[i:i + 2], 16) / 255) for i in (0, 2, 4))


# ---------------- материалы ----------------
_mats = {}


def mat(name, color='#ffffff', rough=0.6, metal=0.0, emit=None, emit_k=1.0, tex=None, alpha=1.0):
    if name in _mats:
        return _mats[name]
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    bsdf = nt.nodes['Principled BSDF']
    rgb = srgb(color)
    bsdf.inputs['Base Color'].default_value = (*rgb, 1)
    bsdf.inputs['Roughness'].default_value = rough
    bsdf.inputs['Metallic'].default_value = metal
    if emit:
        bsdf.inputs['Emission Color'].default_value = (*srgb(emit), 1)
        bsdf.inputs['Emission Strength'].default_value = emit_k
    if tex:
        img = bpy.data.images.load(tex, check_existing=True)
        n = nt.nodes.new('ShaderNodeTexImage')
        n.image = img
        nt.links.new(n.outputs['Color'], bsdf.inputs['Base Color'])
    if alpha < 1:
        bsdf.inputs['Alpha'].default_value = alpha
        m.surface_render_method = 'BLENDED'
    _mats[name] = m
    return m


# ---------------- сетки ----------------
def obj_from_bm(bm, name, material, smooth=True, sharp=42):
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    o = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(o)
    me.materials.append(material)
    for p in me.polygons:
        p.use_smooth = smooth
    if smooth:
        me.set_sharp_from_angle(angle=math.radians(sharp))
    return o


def box_uv(bm, scale=1.0):
    """UV по мировым осям (для текстуры дерева и ткани): выбирается плоскость по нормали грани."""
    uv = bm.loops.layers.uv.get('UVMap') or bm.loops.layers.uv.new('UVMap')
    bm.normal_update()
    for f in bm.faces:
        n = f.normal
        ax = max(range(3), key=lambda i: abs(n[i]))
        for lp in f.loops:
            c = lp.vert.co
            if ax == 2:
                lp[uv].uv = (c.x * scale, c.y * scale)
            elif ax == 1:
                lp[uv].uv = (c.x * scale, c.z * scale)
            else:
                lp[uv].uv = (c.y * scale, c.z * scale)


def box(name, size, pos, material, bevel=0.012, seg=2, rot=(0, 0, 0)):
    """Параллелепипед с фаской. size — полные размеры, pos — центр."""
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1)
    bmesh.ops.scale(bm, vec=Vector(size), verts=bm.verts)
    b = min(bevel, min(size) * 0.49)
    if b > 0.0005:
        bmesh.ops.bevel(bm, geom=list(bm.edges), offset=b, segments=seg, profile=0.5, affect='EDGES')
    box_uv(bm, 1.0)
    o = obj_from_bm(bm, name, material)
    o.location = pos
    o.rotation_euler = rot
    return o


def cyl(name, r, h, pos, material, seg=20, r2=None, bevel=0.006, rot=(0, 0, 0), bseg=2):
    """Цилиндр (или конус, если задан r2 — радиус сверху). pos — центр."""
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, segments=seg, radius1=r, radius2=r if r2 is None else r2, depth=h)
    if bevel > 0:
        rim = [e for e in bm.edges if len(e.link_faces) == 2 and any(len(f.verts) > 4 for f in e.link_faces)]
        bmesh.ops.bevel(bm, geom=rim, offset=min(bevel, h * 0.45, r * 0.45), segments=bseg, profile=0.5, affect='EDGES')
    box_uv(bm, 1.0)
    o = obj_from_bm(bm, name, material)
    o.location = pos
    o.rotation_euler = rot
    return o


def ellipsoid(name, radii, pos, material, seg=16, rings=10, rot=(0, 0, 0)):
    bm = bmesh.new()
    bmesh.ops.create_uvsphere(bm, u_segments=seg, v_segments=rings, radius=1)
    bmesh.ops.scale(bm, vec=Vector(radii), verts=bm.verts)
    o = obj_from_bm(bm, name, material, sharp=180)
    o.location = pos
    o.rotation_euler = rot
    return o


def loft(name, rings, material, cap=(True, True), sharp=50, closed=True):
    """Оболочка по кольцам: rings — список списков точек одинаковой длины."""
    bm = bmesh.new()
    vs = [[bm.verts.new(p) for p in ring] for ring in rings]
    n = len(rings[0])
    for a, b in zip(vs, vs[1:]):
        for i in range(n if closed else n - 1):
            j = (i + 1) % n
            bm.faces.new((a[i], a[j], b[j], b[i]))
    if cap[0]:
        bm.faces.new(list(reversed(vs[0])))
    if cap[1]:
        bm.faces.new(vs[-1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return obj_from_bm(bm, name, material, sharp=sharp)


def lathe(name, profile, pos, material, seg=24, cap=(True, True), sharp=50):
    """Тело вращения вокруг Z: profile = [(радиус, высота), ...]."""
    rings = []
    for r, z in profile:
        rings.append([(r * math.cos(2 * math.pi * i / seg), r * math.sin(2 * math.pi * i / seg), z) for i in range(seg)])
    o = loft(name, rings, material, cap=cap, sharp=sharp)
    o.location = pos
    return o


def circle_ring(center, u, v, ru, rv, n):
    return [center + u * (ru * math.cos(2 * math.pi * i / n)) + v * (rv * math.sin(2 * math.pi * i / n)) for i in range(n)]


def tube(name, pts, radius, material, seg=8, cap=True):
    """Трубка по ломаной. radius — число или список (по точкам)."""
    pts = [Vector(p) for p in pts]
    radii = radius if isinstance(radius, (list, tuple)) else [radius] * len(pts)
    rings = []
    up = Vector((0, 0, 1))
    prev_u = None
    for i, p in enumerate(pts):
        d = (pts[min(i + 1, len(pts) - 1)] - pts[max(i - 1, 0)]).normalized()
        if prev_u is None:
            ref = up if abs(d.dot(up)) < 0.95 else Vector((1, 0, 0))
            u = d.cross(ref).normalized()
        else:
            u = (prev_u - d * prev_u.dot(d)).normalized()
        prev_u = u
        v = d.cross(u).normalized()
        rings.append(circle_ring(p, u, v, radii[i], radii[i], seg))
    return loft(name, rings, material, cap=(cap, cap))


def plate(name, outline, z0, z1, material, bevel=0.008, seg=2, uv=1.0):
    """Плоская деталь произвольной формы: контур в плоскости XY, выдавленный от z0 до z1."""
    bm = bmesh.new()
    lo = [bm.verts.new((x, y, z0)) for x, y in outline]
    hi = [bm.verts.new((x, y, z1)) for x, y in outline]
    n = len(outline)
    bm.faces.new(list(reversed(lo)))
    bm.faces.new(hi)
    for i in range(n):
        j = (i + 1) % n
        bm.faces.new((lo[i], lo[j], hi[j], hi[i]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    if bevel > 0:
        rim = [e for e in bm.edges if len(e.link_faces) == 2 and e.calc_face_angle(0) > 0.7]
        bmesh.ops.bevel(bm, geom=rim, offset=bevel, segments=seg, profile=0.5, affect='EDGES')
    box_uv(bm, uv)
    return obj_from_bm(bm, name, material)


def rounded_rect(w, d, r, n=4, cx=0.0, cy=0.0):
    pts = []
    for (sx, sy, a0) in ((1, 1, 0), (-1, 1, 90), (-1, -1, 180), (1, -1, 270)):
        for i in range(n + 1):
            a = math.radians(a0 + 90 * i / n)
            pts.append((cx + sx * (w / 2 - r) + r * math.cos(a), cy + sy * (d / 2 - r) + r * math.sin(a)))
    return pts


# ---------------- группы деталей ----------------
def place(objs, pos=(0, 0, 0), rz=0.0):
    """Сдвинуть и повернуть вокруг Z группу только что созданных деталей."""
    m = Matrix.Translation(Vector(pos)) @ Matrix.Rotation(rz, 4, 'Z')
    for o in objs:
        o.matrix_world = m @ o.matrix_basis
        o.matrix_basis = o.matrix_world
    return objs


class Group:
    """with Group(pos, rz): всё, что создано внутри, сдвигается и поворачивается целиком."""

    def __init__(self, pos=(0, 0, 0), rz=0.0):
        self.pos, self.rz = pos, rz

    def __enter__(self):
        self.before = set(bpy.context.scene.collection.objects)
        return self

    def __exit__(self, *a):
        new = [o for o in bpy.context.scene.collection.objects if o not in self.before]
        bpy.context.view_layer.update()
        place(new, self.pos, self.rz)
        bpy.context.view_layer.update()


def join_all(name):
    objs = [o for o in bpy.context.scene.collection.objects if o.type == 'MESH']
    bpy.context.view_layer.update()
    for o in objs:
        o.data.transform(o.matrix_world)
        o.matrix_world = Matrix.Identity(4)
    bpy.ops.object.select_all(action='DESELECT')
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    if len(objs) > 1:
        bpy.ops.object.join()
    o = bpy.context.view_layer.objects.active
    o.name = name
    if o.data.uv_layers:
        o.data.uv_layers.active_index = 0
        o.data.uv_layers[0].active_render = True
    return o


def export_glb(path, animations=False):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    bpy.ops.export_scene.gltf(filepath=path, export_format='GLB', export_apply=not animations,
                              export_animations=animations, export_yup=True, export_cameras=False,
                              export_lights=False, **({'export_animation_mode': 'ACTIONS',
                                                       'export_force_sampling': True,
                                                       'export_optimize_animation_size': False} if animations else {}))


# ---------------- картинки для интерфейса ----------------
def setup_render(w, h, samples=24):
    sc = bpy.context.scene
    sc.render.engine = 'CYCLES'
    sc.cycles.samples = samples
    sc.cycles.use_denoising = True
    sc.render.resolution_x, sc.render.resolution_y = w, h
    sc.render.film_transparent = True
    sc.view_settings.view_transform = 'Standard'
    world = bpy.data.worlds.new('w')
    sc.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes['Background']
    bg.inputs['Color'].default_value = (0.75, 0.8, 0.9, 1)
    bg.inputs['Strength'].default_value = 0.75
    sun = bpy.data.lights.new('sun', 'SUN')
    sun.energy = 2.6
    sun.color = (1.0, 0.95, 0.88)
    sun.angle = 0.3
    so = bpy.data.objects.new('sun', sun)
    so.rotation_euler = (math.radians(42), math.radians(-18), math.radians(20))
    sc.collection.objects.link(so)


def camera(target, ortho, yaw=32, pitch=30):
    cam = bpy.data.cameras.new('cam')
    cam.type = 'ORTHO'
    cam.ortho_scale = ortho
    co = bpy.data.objects.new('cam', cam)
    bpy.context.scene.collection.objects.link(co)
    y, p = math.radians(yaw), math.radians(pitch)
    d = Vector((math.sin(y) * math.cos(p), -math.cos(y) * math.cos(p), math.sin(p)))
    co.location = Vector(target) + d * 10
    co.rotation_euler = (-d).to_track_quat('-Z', 'Y').to_euler()
    bpy.context.scene.camera = co
    return co


def render(path):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    bpy.context.scene.render.filepath = path
    bpy.ops.render.render(write_still=True)


def bounds():
    lo, hi = Vector((1e9, 1e9, 1e9)), Vector((-1e9, -1e9, -1e9))
    bpy.context.view_layer.update()
    for o in bpy.context.scene.collection.objects:
        if o.type != 'MESH':
            continue
        for c in o.bound_box:
            p = o.matrix_world @ Vector(c)
            for i in range(3):
                lo[i] = min(lo[i], p[i])
                hi[i] = max(hi[i], p[i])
    return lo, hi
