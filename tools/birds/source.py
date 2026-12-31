#!/usr/bin/env python3
"""Исходная модель птицы (glb, obj, blend) → npz: вершины, треугольники, развёртка, картинки. Запускается с модулем bpy.

python3 -I tools/birds/source.py <модель> <итог.npz> [fwd=-y] [t=кадр 0..1] [target=треугольников] [pitch=градусы] [only=имена деталей] [sub=1 — сгладить]
"""
import os
import sys

import bpy
import mathutils
import numpy as np


def load(path):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    if path.endswith(".glb"):
        bpy.ops.import_scene.gltf(filepath=path)
    elif path.lower().endswith(".obj"):
        bpy.ops.wm.obj_import(filepath=path)
    else:
        bpy.ops.wm.open_mainfile(filepath=path, use_scripts=False, load_ui=False)


def base_color(m):
    """Картинка (или цвет) основного тона и прозрачности материала."""
    col, img, alpha = (.8, .8, .8), None, None
    if m and m.use_nodes:
        def up(sock, deep=0):
            if not sock.is_linked or deep > 5:
                return None
            n = sock.links[0].from_node
            if n.type == "TEX_IMAGE":
                return n.image
            for i in n.inputs:
                r = up(i, deep + 1)
                if r:
                    return r
        for n in m.node_tree.nodes:
            if n.type == "BSDF_PRINCIPLED":
                img = up(n.inputs["Base Color"]) or up(n.inputs["Emission Color"]); col = tuple(n.inputs["Base Color"].default_value)[:3]; alpha = up(n.inputs["Alpha"])
            elif n.type in ("BSDF_DIFFUSE", "EMISSION", "BACKGROUND") and not img:
                img = up(n.inputs["Color"]); col = tuple(n.inputs["Color"].default_value)[:3]
        if not img:
            img = next((n.image for n in m.node_tree.nodes if n.type == "TEX_IMAGE" and n.image and n.image.size[0]), None)
    return col, img, alpha


def pix(i):
    a = np.empty(i.size[0] * i.size[1] * 4, "f4"); i.pixels.foreach_get(a)
    return (np.clip(a.reshape(i.size[1], i.size[0], 4), 0, 1) * 255 + .5).astype("u1")


def main(path, out, fwd="-y", t=.3, target=16000, pitch=0., only="", smart=1.15, sub=0):
    load(path); sc = bpy.context.scene; fr = [a.frame_range for a in bpy.data.actions]
    if fr:
        sc.frame_set(int(fr[0][0] + (fr[0][1] - fr[0][0]) * t))
    dg = bpy.context.evaluated_depsgraph_get(); parts, mats = [], []
    for o in sc.objects:
        if o.type != "MESH" or o.name.startswith("Icosphere") or only and not any(k in o.name for k in only.split(",")):
            continue
        me = bpy.data.meshes.new_from_object(o.evaluated_get(dg), depsgraph=dg); me.transform(o.evaluated_get(dg).matrix_world)
        if not len(me.polygons):
            continue
        while len(me.uv_layers) > 1:
            me.uv_layers.remove(me.uv_layers[-1])
        if not me.uv_layers:
            me.uv_layers.new()
        me.uv_layers[0].name = "src"; me.shape_keys and o.shape_key_clear(); n = bpy.data.objects.new("P", me); parts.append(n)
    for o in list(sc.objects):
        bpy.data.objects.remove(o)
    for n in parts:
        sc.collection.objects.link(n); n.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    if len(parts) > 1:
        bpy.ops.object.join()
    o = bpy.context.view_layer.objects.active; me = o.data
    # вперёд → −Z, вверх → +Y
    ax = {"x": 0, "y": 1, "z": 2}; f = mathutils.Vector((0, 0, 0)); f[ax[fwd[1]]] = -1 if fwd[0] == "-" else 1; u = mathutils.Vector((0, 0, 1)) if fwd[1] != "z" else mathutils.Vector((0, -1, 0)); r = f.cross(u)
    M = mathutils.Matrix((r, u, -f)).to_4x4(); me.transform(mathutils.Matrix.Rotation(np.radians(pitch), 4, "X") @ M)
    bpy.ops.object.mode_set(mode="EDIT"); bpy.ops.mesh.select_all(action="SELECT"); bpy.ops.mesh.quads_convert_to_tris(); bpy.ops.mesh.remove_doubles(threshold=1e-5 * max(o.dimensions)); bpy.ops.object.mode_set(mode="OBJECT")
    a = np.empty(len(me.vertices) * 3); me.vertices.foreach_get("co", a); a = a.reshape(-1, 3); box = np.stack([a.min(0), a.max(0)])      # габарит до сглаживания: по нему заданы опорные точки
    if sub:
        d = o.modifiers.new("s", "SUBSURF"); d.levels = int(sub); d.uv_smooth = "PRESERVE_BOUNDARIES"; bpy.ops.object.modifier_apply(modifier="s"); me = o.data
        bpy.ops.object.mode_set(mode="EDIT"); bpy.ops.mesh.select_all(action="SELECT"); bpy.ops.mesh.quads_convert_to_tris(); bpy.ops.object.mode_set(mode="OBJECT"); me = o.data
    if len(me.polygons) > target:
        d = o.modifiers.new("d", "DECIMATE"); d.ratio = target / len(me.polygons); d.use_collapse_triangulate = True; bpy.ops.object.modifier_apply(modifier="d"); me = o.data
    me.uv_layers.new(name="atlas"); me.uv_layers.active = me.uv_layers["atlas"]
    bpy.ops.object.mode_set(mode="EDIT"); bpy.ops.mesh.select_all(action="SELECT"); bpy.ops.uv.smart_project(angle_limit=smart, island_margin=.003, area_weight=.2); bpy.ops.object.mode_set(mode="OBJECT")
    V = np.empty(len(me.vertices) * 3); me.vertices.foreach_get("co", V); F = np.empty(len(me.polygons) * 3, int); me.loops.foreach_get("vertex_index", F); K = np.empty(len(me.polygons), int); me.polygons.foreach_get("material_index", K)
    uv = []
    for n in ("src", "atlas"):
        a = np.empty(len(me.loops) * 2); me.uv_layers[n].data.foreach_get("uv", a); uv.append(a.reshape(-1, 3, 2))
    d = {}
    for i, m in enumerate(me.materials or [None]):
        c, im, al = base_color(m); d[f"col{i}"] = np.array(c); mats.append((m and m.name, im and im.name, al and al.name))
        if im and im.size[0]:
            d[f"img{i}"] = pix(im)
        if al and al != im and al.size[0]:
            d[f"alp{i}"] = pix(al)
    V = V.reshape(-1, 3); np.savez_compressed(out, V=V, F=F.reshape(-1, 3), K=K, uv0=uv[0], uv1=uv[1], box=box, **d)
    print("ГОТОВО", os.path.basename(out), "верш", len(V), "тр", len(K), "от", V.min(0).round(2), "до", V.max(0).round(2), mats[:6])


if __name__ == "__main__":
    kw = dict(a.split("=", 1) for a in sys.argv[3:]); num = lambda v: float(v) if v.lstrip("-").replace(".", "", 1).isdigit() else v
    main(sys.argv[1], sys.argv[2], **{k: int(num(v)) if k in ("target", "sub") else num(v) for k, v in kw.items()})
