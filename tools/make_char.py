# Сборка персонажа: модель Rocketbox + новая форма + автомат на отдельной кости + все клипы → GLB
import bpy,sys,os,pickle,math; from mathutils import Matrix as M, Vector as V, Quaternion as Q
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__))); from blib import pbr,export
num,pre,side,wound,name,clips,OUT=sys.argv[1:8]; mode=sys.argv[8] if len(sys.argv)>8 else ''
P='/home/user/microsoft/microsoft-rocketbox/Assets/Avatars/Professions/Military_Male_%s/'%num
bpy.ops.wm.read_factory_settings(use_empty=True); bpy.context.scene.render.fps=15
bpy.ops.import_scene.fbx(filepath=P+'Export/Military_Male_%s.fbx'%num)
arm=[o for o in bpy.data.objects if o.type=='ARMATURE'][0]; me=[o for o in bpy.data.objects if o.type=='MESH'][0]
for a in list(bpy.data.actions): bpy.data.actions.remove(a)
T=os.path.join(OUT,'tex/')
for i,m in enumerate(me.data.materials):
    part=m.name.split('_')[-1].split('.')[0]; w='_w' if wound=='w' and part in('body','head') else ''
    f=T+f'{pre}_{part}_{side}{w}.jpg'
    if os.path.exists(f): n=pbr(f'{name}_{part}',f,T+f'{pre}_{part}_{side}{w}_orm.jpg',T+f'{pre}_{part}_nrm.jpg',nk=1.0)
    else: n=pbr(f'{name}_{part}',None,rough=.5); n.node_tree.nodes['Principled BSDF'].inputs['Base Color'].default_value=(.02,.02,.02,1)
    me.data.materials[i]=n
if mode!='hq':   # облегчить: для игры хватает ~60 %
    d=me.modifiers.new('d','DECIMATE'); d.ratio=.72; 
    bpy.context.view_layer.objects.active=me; me.select_set(True)
    while me.modifiers[0]!=d: bpy.ops.object.modifier_move_up(modifier='d')
    bpy.ops.object.modifier_apply(modifier='d')
# нарукавные повязки
W=arm.matrix_world; bw=lambda n:(W@arm.data.bones['Bip01 '+n].matrix_local).translation
col={'ru':(.62,.60,.56,1),'ua':(.60,.44,.04,1)}[side]; tm=bpy.data.materials.new('tape'); tm.use_nodes=True; b=tm.node_tree.nodes['Principled BSDF']; b.inputs['Base Color'].default_value=col; b.inputs['Roughness'].default_value=.75
import bmesh
def band(a,bn,k,r,h):
    p0,p1=bw(a),bw(bn); c=p0.lerp(p1,k); d=(p1-p0).normalized(); bm=bmesh.new(); bmesh.ops.create_cone(bm,cap_ends=False,segments=18,radius1=r,radius2=r*.96,depth=h); q=V((0,0,1)).rotation_difference(d).to_matrix().to_4x4()
    from random import Random; rn=Random(5)
    for v in bm.verts: v.co*=1+rn.uniform(-.03,.03)
    bmesh.ops.transform(bm,matrix=M.Translation(c)@q,verts=bm.verts); m=bpy.data.meshes.new('band'); bm.to_mesh(m); bm.free(); o=bpy.data.objects.new('band',m); bpy.context.scene.collection.objects.link(o); m.materials.append(tm)
    for p in m.polygons: p.use_smooth=True
    g=o.vertex_groups.new(name='Bip01 '+a); g.add(range(len(m.vertices)),1,'REPLACE'); return o
bands=[band('L UpperArm','L Forearm',.42,.079,.055),band('R UpperArm','R Forearm',.42,.079,.055)]
# кость оружия
bpy.context.view_layer.objects.active=arm; bpy.ops.object.mode_set(mode='EDIT'); e=arm.data.edit_bones.new('wpn'); e.head=(0,0,0); e.tail=(0,10,0); bpy.ops.object.mode_set(mode='OBJECT')
wr=W@arm.data.bones['wpn'].matrix_local     # мировая матрица покоя кости
n0=set(bpy.data.objects); bpy.ops.import_scene.gltf(filepath=os.path.join(OUT,'ak74.glb')); new=[o for o in bpy.data.objects if o not in n0]; gun=[o for o in new if o.type=='MESH']
for o in gun: o.data.transform(o.matrix_world); o.matrix_world=M.Identity(4); o.parent=None
bpy.ops.object.select_all(action='DESELECT')
for o in gun: o.select_set(True)
bpy.context.view_layer.objects.active=gun[0]; bpy.ops.object.join(); gun=bpy.context.view_layer.objects.active
d=gun.modifiers.new('d','DECIMATE'); d.ratio=.30; bpy.ops.object.modifier_apply(modifier='d')
for im in bpy.data.images:
    if im.name.startswith(('ak74','Image')) or im.size[0]==2048 and 'ak' in im.name: im.scale(1024,1024)
wq=wr.to_quaternion(); wt=wr.translation; gun.data.transform(M.LocRotScale(wt,wq,None)); g=gun.vertex_groups.new(name='wpn'); g.add(range(len(gun.data.vertices)),1,'REPLACE')
for o in bands+[gun]:
    o.parent=arm; o.matrix_parent_inverse=W.inverted(); md=o.modifiers.new('a','ARMATURE'); md.object=arm
D=pickle.load(open(os.path.join(OUT,'anim.pkl'),'rb')); want=D.keys() if clips=='all' else clips.split(',')
arm.animation_data_create(); rl=arm.data.bones['wpn'].matrix_local; Wi=W.inverted()
for pb in arm.pose.bones: pb.rotation_mode='QUATERNION'
from bpy_extras import anim_utils
def setclip(n):
    fr=D[n]; act=bpy.data.actions.new(n); act.use_fake_user=True; arm.animation_data.action=act; nf=len(fr)
    keys=[k for k in fr[0] if k in arm.pose.bones and ('Finger' in k or any(abs(fr[0][k][0][i])>1e-9 for i in range(3)) or 1)]
    for k in keys:
        loc=[];qu=[]; prev=None
        for f in fr:
            l,q=f[k]; q=Q(q); 
            if k=='wpn':
                m=rl.inverted()@Wi@M.LocRotScale(V(l),Q(q),None)@M.LocRotScale(wt,wq,None).inverted()@W@rl; l,q,_=m.decompose()
            if prev is not None and prev.dot(q)<0: q=-q
            prev=q; loc.append(tuple(l)); qu.append(tuple(q))
        if all(max(abs(a[i]-loc[0][i]) for a in loc)<1e-5 for i in range(3)) and all(max(abs(a[i]-qu[0][i]) for a in qu)<1e-5 for i in range(4)) and Q(qu[0]).angle<1e-3 and V(loc[0]).length<1e-3 and k!='wpn': continue
        for path,vals,c in (('location',loc,3),('rotation_quaternion',qu,4)):
            if path=='location' and k not in('wpn','Bip01 Pelvis') and max(V(v).length for v in vals)<2e-2: continue
            for i in range(c):
                fc=act.fcurve_ensure_for_datablock(arm,'pose.bones["%s"].%s'%(k,path),index=i); fc.keyframe_points.add(nf); co=[]
                for j,v in enumerate(vals): co+=[j+1,v[i]]
                fc.keyframe_points.foreach_set('co',co)
                for kp in fc.keyframe_points: kp.interpolation='LINEAR'
                fc.update()
    act.frame_range; act.use_frame_range=True; act.frame_start=1; act.frame_end=nf; return act
acts={n:setclip(n) for n in want if n in D}
for o in bpy.data.objects:
    if o.type=='EMPTY': o.hide_render=True
if mode=='sheet':
    s=bpy.context.scene; s.render.engine='CYCLES'; s.cycles.samples=6; s.cycles.use_denoising=False; s.render.resolution_x=300; s.render.resolution_y=300; s.world=bpy.data.worlds.new('w'); s.world.use_nodes=True; s.world.node_tree.nodes['Background'].inputs[0].default_value=(.6,.65,.7,1); s.world.node_tree.nodes['Background'].inputs[1].default_value=.8
    l=bpy.data.objects.new('l',bpy.data.lights.new('l','SUN')); l.data.energy=3; l.rotation_euler=(.7,.2,.5); s.collection.objects.link(l); c=bpy.data.objects.new('c',bpy.data.cameras.new('c')); s.collection.objects.link(c); s.camera=c; c.data.lens=48
    gr=bpy.data.meshes.new('g'); gr.from_pydata([(-5,-5,0),(5,-5,0),(5,5,0),(-5,5,0)],[],[(0,1,2,3)]); go=bpy.data.objects.new('g',gr); s.collection.objects.link(go)
    os.makedirs(OUT+'/sheet',exist_ok=True)
    for n,a in acts.items():
        arm.animation_data.action=a; fr=int(a.frame_end)
        if hasattr(a,'slots') and a.slots: arm.animation_data.action_slot=a.slots[0]
        s.frame_set(max(1,int(fr*(.99 if n.startswith(('die','fall','drop')) else .35)))); p=V((-2.6,-3.6,1.7)); c.location=p; c.rotation_euler=(V((0,0,.75))-p).to_track_quat('-Z','Y').to_euler(); s.render.filepath=OUT+f'/sheet/{n}.png'; bpy.ops.render.render(write_still=True)
else:
    objs=[arm,me,gun]+bands; arm.animation_data.action=None
    for pb in arm.pose.bones: pb.location=(0,0,0); pb.rotation_quaternion=(1,0,0,0)
    bpy.ops.object.select_all(action='DESELECT')
    for o in objs: o.select_set(True)
    f=os.path.join(OUT,'game',name+'.glb'); os.makedirs(os.path.dirname(f),exist_ok=True)
    bpy.ops.export_scene.gltf(filepath=f,export_format='GLB',use_selection=True,export_image_format='JPEG',export_image_quality=86,export_yup=True,export_animations=True,export_animation_mode='ACTIONS',export_force_sampling=False,export_optimize_animation_size=True,export_skins=True,export_morph=False,export_def_bones=False,export_influence_nb=4)
    print('ГОТОВО',name,round(os.path.getsize(f)/1e6,1),'МБ')
