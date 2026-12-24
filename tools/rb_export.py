"""Microsoft Rocketbox (MIT) → npz для people.py.  blender -b -P rb_export.py -- <папка аватара> <куда.npz> [подразделение]"""
import bpy, sys, os
import numpy as np
a = sys.argv[sys.argv.index('--') + 1:]; d, out = a[0], a[1]; lv = int(a[2]) if len(a) > 2 else 1; n = os.path.basename(d.rstrip('/'))
bpy.ops.wm.read_factory_settings(use_empty=True); bpy.ops.import_scene.fbx(filepath=f'{d}/Export/{n}.fbx')
arm = next(o for o in bpy.data.objects if o.type == 'ARMATURE'); o = max((o for o in bpy.data.objects if o.type == 'MESH'), key=lambda o: len(o.data.vertices))
arm.data.pose_position = 'REST'; bpy.context.view_layer.objects.active = o; o.select_set(True); [setattr(m, 'show_viewport', False) for m in o.modifiers]
if o.data.has_custom_normals: bpy.ops.mesh.customdata_custom_splitnormals_clear()
bpy.ops.object.mode_set(mode='EDIT'); bpy.ops.mesh.select_all(action='SELECT'); bpy.ops.mesh.remove_doubles(threshold=1e-5); bpy.ops.mesh.tris_convert_to_quads(face_threshold=.7, shape_threshold=.9, uvs=True, materials=True); bpy.ops.object.mode_set(mode='OBJECT')
base = np.array([v.co for v in o.data.vertices])
if lv:
    m = o.modifiers.new('s', 'SUBSURF'); m.levels = lv; m.uv_smooth = 'PRESERVE_BOUNDARIES'; m.boundary_smooth = 'PRESERVE_CORNERS'; bpy.ops.object.modifier_move_to_index(modifier='s', index=0); m.show_viewport = True; bpy.ops.object.modifier_apply(modifier='s')
me = o.data; me.calc_loop_triangles(); M = np.array(o.matrix_world); V = np.array([v.co for v in me.vertices])
# сглаживание стягивает объём: сдвигаем обратно на среднее смещение исходных вершин
if lv:
    e = np.array([x.vertices for x in me.edges]); D = np.zeros_like(V); nb = len(base); D[:nb] = base - V[:nb]; k = np.zeros(len(V)); k[:nb] = 1; A = np.zeros_like(V); c = np.zeros(len(V))
    for it in range(3):
        A[:] = 0; c[:] = 0
        for p, q in ((e[:, 0], e[:, 1]), (e[:, 1], e[:, 0])): np.add.at(A, p, D[q] * k[q][:, None]); np.add.at(c, p, k[q])
        new = (k == 0) & (c > 0); D[new] = A[new] / c[new][:, None]; k[new] = 1
    V = V + D * .75
W4 = np.c_[V, np.ones(len(V))] @ M.T; V = W4[:, :3]
g = {x.index: x.name for x in o.vertex_groups}; names = [x.name for x in arm.data.bones]; bi = {x: i for i, x in enumerate(names)}; W = np.zeros((len(V), len(names)), 'f4')
for v in me.vertices:
    for x in v.groups:
        if g[x.group] in bi: W[v.index, bi[g[x.group]]] += x.weight
J = np.array([(arm.matrix_world @ b.head_local)[:] for b in arm.data.bones]); T = np.array([t.vertices[:] for t in me.loop_triangles]); L = np.array([t.loops[:] for t in me.loop_triangles]); uv = np.array([x.uv[:] for x in me.uv_layers[0].data]); mi = np.array([t.material_index for t in me.loop_triangles])
Z = lambda p: np.stack([p[:, 0], p[:, 2], -p[:, 1]], 1)
np.savez_compressed(out, v=Z(V), f=T, uv=uv, ft=L, mi=mi, mats=np.array([m.name for m in me.materials]), w=W, bones=np.array(names), J=Z(J)); print('OK', n, len(V), len(T), Z(V).min(0), Z(V).max(0))
