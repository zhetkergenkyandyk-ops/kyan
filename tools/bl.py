# общие помощники Blender: всё в координатах игры (Y вверх, камера смотрит в -Z)
import bpy, bmesh, math
from mathutils import Vector, Matrix

def lin(c):
    f=lambda x: x/12.92 if x<=.04045 else ((x+.055)/1.055)**2.4
    return (f(c[0]),f(c[1]),f(c[2]),1)
def hexc(h): return tuple(int(h[i:i+2],16)/255 for i in (0,2,4))
def B(p): return Vector((p[0],-p[2],p[1]))          # игра → Blender

_mats={}
def mat(col, rough=.85, emit=0.0, alpha=1.0, metal=0.0, spec=.15):
    k=(col,rough,emit,alpha,metal,spec)
    if k in _mats: return _mats[k]
    m=bpy.data.materials.new('m'+col+str(len(_mats))); m.use_nodes=True
    b=m.node_tree.nodes['Principled BSDF']
    b.inputs['Base Color'].default_value=lin(hexc(col)); b.inputs['Roughness'].default_value=rough
    b.inputs['Metallic'].default_value=metal
    b.inputs['Specular IOR Level'].default_value=spec
    if emit>0:
        b.inputs['Emission Color'].default_value=lin(hexc(col)); b.inputs['Emission Strength'].default_value=emit
    _mats[k]=m; return m

def reset():
    _mats.clear()
    bpy.ops.wm.read_factory_settings(use_empty=True)

def obj(name, bm, m, smooth=True):
    me=bpy.data.meshes.new(name); bm.to_mesh(me); bm.free()
    if m: me.materials.append(m)
    for p in me.polygons: p.use_smooth=smooth
    o=bpy.data.objects.new(name,me); bpy.context.scene.collection.objects.link(o); return o

def place(o, pos, rot=(0,0,0), scale=(1,1,1)):
    # поворот задан вокруг осей игры: X вправо, Y вверх, Z на камеру
    R=Matrix.Rotation(rot[1],4,'Z') @ Matrix.Rotation(rot[0],4,'X') @ Matrix.Rotation(-rot[2],4,'Y')
    S=Matrix.Diagonal((scale[0],scale[2],scale[1],1))
    o.data.transform(Matrix.Translation(B(pos)) @ R @ S); o.data.update(); return o

def box(pos, size, col, bev=.04, rot=(0,0,0), seg=2, **kw):
    bm=bmesh.new(); bmesh.ops.create_cube(bm,size=1)
    bmesh.ops.scale(bm,vec=Vector((size[0],size[2],size[1])),verts=bm.verts)
    if bev>0: bmesh.ops.bevel(bm,geom=bm.edges,offset=min(bev,min(size)*.45),segments=seg,affect='EDGES',profile=.6)
    return place(obj('box',bm,mat(col,**kw),False),pos,rot)

def ball(pos, r, col, scale=(1,1,1), rot=(0,0,0), sub=3, **kw):
    bm=bmesh.new(); bmesh.ops.create_icosphere(bm,subdivisions=sub,radius=r)
    return place(obj('ball',bm,mat(col,**kw)),pos,rot,scale)

def cyl(pos, r, h, col, r2=None, seg=24, rot=(0,0,0), bev=0, cap=True, scale=(1,1,1), **kw):
    bm=bmesh.new(); bmesh.ops.create_cone(bm,cap_ends=cap,segments=seg,radius1=r,radius2=r if r2 is None else r2,depth=h)
    if bev>0: bmesh.ops.bevel(bm,geom=[e for e in bm.edges if len(e.link_faces)==2 and e.calc_face_angle(0)>1],offset=bev,segments=2,affect='EDGES')
    o=obj('cyl',bm,mat(col,**kw))
    o.data.set_sharp_from_angle(angle=math.radians(50))
    return place(o,pos,rot,scale)

def tube(points, r, col, taper=None, res=8, **kw):
    cu=bpy.data.curves.new('t','CURVE'); cu.dimensions='3D'; cu.bevel_depth=r; cu.bevel_resolution=4; cu.use_fill_caps=True; cu.resolution_u=res
    s=cu.splines.new('BEZIER'); s.bezier_points.add(len(points)-1)
    for i,p in enumerate(points):
        bp=s.bezier_points[i]; bp.co=B(p); bp.handle_left_type=bp.handle_right_type='AUTO'
        if taper: bp.radius=taper[i]
    o=bpy.data.objects.new('t',cu); bpy.context.scene.collection.objects.link(o)
    dg=bpy.context.evaluated_depsgraph_get(); me=bpy.data.meshes.new_from_object(o.evaluated_get(dg)); bpy.data.objects.remove(o)
    me.materials.clear(); me.materials.append(mat(col,**kw))
    for p in me.polygons: p.use_smooth=True
    n=bpy.data.objects.new('tube',me); bpy.context.scene.collection.objects.link(n); return n

def join(objs, name):
    bpy.ops.object.select_all(action='DESELECT')
    for o in objs: o.select_set(True)
    bpy.context.view_layer.objects.active=objs[0]
    if len(objs)>1: bpy.ops.object.join()
    o=bpy.context.view_layer.objects.active; o.name=name; return o

def export(objs, path):
    o=join(objs,'m')
    bpy.ops.object.select_all(action='DESELECT'); o.select_set(True)
    bpy.ops.export_scene.gltf(filepath=path, export_format='GLB', use_selection=True, export_yup=True, export_animations=False)
    bpy.data.objects.remove(o)
