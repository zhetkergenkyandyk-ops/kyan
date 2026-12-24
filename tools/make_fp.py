# Руки от первого лица с АК: стойка, перезарядка, бросок гранаты, жгут, пустые руки (планшет/пульт). Начало координат — глаза.
import sys,os; OUTD,SIDE,NAME=sys.argv[-3:]
src=open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'make_anim.py')).read().split("CL={}")[0].replace("OUT=sys.argv[-1]","OUT=''"); exec(src)
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__))); from blib import pbr
LHP=(-.016,.195,-.040); E=V((0,-.10,1.67)); H=E+Rt*.105+F*.29-U*.150
def basep(): 
    p=Pose(); p.rot('Spine1',M.Rotation(.18,3,U)); return p
def st(o=(0,0,0),pit=0,yaw=0,roll=0,lh=None,rh=None,mag=None,trig=.35,lcurl=.8,rcurl=1.05):
    """o — сдвиг оружия (право, вперёд, вверх); lh/rh — кисть вне хвата: (точка в осях оружия, направление, ладонь)"""
    p=basep(); r=M.Rotation(yaw,3,U)@M.Rotation(pit,3,Rt); f=r@F; u=r@(M.Rotation(roll,3,F)@U); p.weapon(H+Rt*o[0]+F*o[1]+U*o[2],f,u); w=p.wpn; q=w.to_3x3()
    p.grip(trig,lh=lh is None,rh=rh is None)
    if lh: p.ik('L',w@V(lh[0]),(q@V(lh[1])).normalized(),(q@V(lh[2])).normalized(),V((0,0,-1))-Rt*.35); p.curl('L',lcurl,.5)
    if rh: p.ik('R',w@V(rh[0]),(q@V(rh[1])).normalized(),(q@V(rh[2])).normalized(),V((0,0,-1))+Rt*.5); p.curl('R',rcurl,.5)
    p.mag=w@M.Translation(V(mag)) if mag else w.copy(); p.mv=mag; return p
def sq(keys,fps=20):
    out=[]; n=int(keys[-1][0]*fps)
    for i in range(n+1):
        t=i/fps
        for (ta,a,_),(tb,b,e) in zip(keys,keys[1:]):
            if t<=tb+1e-6:
                k=(t-ta)/max(tb-ta,1e-6); k=ease(k) if e=='s' else k*k if e=='a' else k; p=fix(blend(a,b,k)); la,qa,_=a.mag.decompose(); lb,qb,_=b.mag.decompose(); p.mag=M.LocRotScale(la.lerp(lb,k),qa.slerp(qb,k),None); out.append(p); break
    return out
I=st(); MG=((-.045,.05,-.13),(.35,.8,.1),(1,-.1,.1))
G1=st((0,-.02,.03),pit=.22,roll=-.35,lh=MG,lcurl=1.0); 
G2=st((0,-.03,.03),pit=.25,roll=-.42,lh=((-.10,.02,-.42),(.3,.8,.1),(1,-.1,.1)),mag=(-.05,-.03,-.30),lcurl=1.0); G3=st((0,-.03,.02),pit=.25,roll=-.42,lh=((-.16,-.10,-.70),(.3,.8,.1),(1,-.1,.1)),mag=(-.11,-.15,-.60),lcurl=1.0)
G4=st((0,-.02,.03),pit=.26,roll=-.40,lh=((-.05,.085,-.21),(.35,.8,.1),(1,-.1,.1)),mag=(0,.035,-.08),lcurl=1.0); G5=st((0,-.01,.045),pit=.24,roll=-.36,lh=MG,lcurl=1.0)
R1=st((.0,.0,.02),pit=.12,roll=.45,rh=((.075,.03,.06),(-.45,1,-.05),(-.8,-.45,-.2)),rcurl=.95); R2=st((.0,-.015,.02),pit=.13,roll=.45,rh=((.075,-.055,.06),(-.45,1,-.05),(-.8,-.45,-.2)),rcurl=.95)
rel=sq([(0,I,''),(.28,G1,'s'),(.42,G2,'a'),(.72,G3,'l'),(.95,G3,'l'),(1.30,G4,'s'),(1.42,G5,'a'),(1.55,G5,'l'),(1.85,I,'s'),(2.05,R1,'s'),(2.15,R2,'a'),(2.24,R1,'l'),(2.55,I,'s')])
b1=st((0,0,-.006)); idle_=sq([(0,I,''),(1.5,b1,'s'),(3.0,I,'s')])
T1=st((.05,-.06,-.10),pit=-.25,yaw=-.2,lh=((-.30,.02,.10),(.1,.5,1),(.5,1,0)),lcurl=1.1); T2=st((.05,-.06,-.10),pit=-.25,yaw=-.2,lh=((-.18,.38,.25),(.1,1,.2),(.2,.2,-1)),lcurl=.1); thr=sq([(0,I,''),(.28,T1,'s'),(.42,T2,'a'),(.60,T2,'l'),(.95,I,'s')])
def nogun(l,ld,lp,r,rd,rp,lc=.5,rc=.7):
    p=basep(); p.wpn=M.Translation(E-U*2.0); p.mag=p.wpn.copy(); g=lambda d:Rt*d[0]+F*d[1]+U*d[2]
    p.ik('L',E+g(l),g(ld),g(lp),V((0,0,-1))-Rt*.6); p.ik('R',E+g(r),g(rd),g(rp),V((0,0,-1))+Rt*.6); p.curl('L',lc,.4); p.curl('R',rc,.5); return p
def med(a):
    x=math.cos(a)*.035; z=math.sin(a)*.045; return nogun((.02,.36,-.09),(1,.12,.05),(0,-1,.0),(.02+x*.5,.27,-.025+z),(-.55,.75,-.30),(-.3,-.35,-1),.9,1.1)
m0=nogun((-.2,.2,-.6),(.5,1,0),(0,-1,0),(.2,.2,-.6),(-.5,1,0),(0,0,-1)); tq=sq([(0,I,''),(.3,m0,'a'),(.7,med(0),'s')]+[(.7+.16*i,med(i*math.pi/2),'l') for i in range(1,17)]+[(3.6,m0,'s'),(3.95,I,'s')])
pu=nogun((-.105,.36,-.165),(.55,1,.18),(.8,0,.45),(.105,.36,-.165),(-.55,1,.18),(-.8,0,.45),.75,.75); pu2=nogun((-.103,.36,-.161),(.55,1,.18),(.8,0,.45),(.107,.36,-.168),(-.55,1,.18),(-.8,0,.45),.70,.80); pult=sq([(0,pu,''),(.8,pu2,'s'),(1.6,pu,'s')])
emp=nogun((-.30,.05,-.75),(.1,1,-.6),(.8,0,-.4),(.30,.05,-.75),(-.1,1,-.6),(-.8,0,-.4)); empt=sq([(0,emp,''),(1,emp,'l')])
CL={'idle':idle_,'reload':rel,'throw':thr,'tourniquet':tq,'pult':pult,'empty':empt}
# ---- сетка рук
me=[o for o in bpy.data.objects if o.type=='MESH'][0]; arm=[o for o in bpy.data.objects if o.type=='ARMATURE'][0]; T=OUTD+'/tex/'; pre='sm004'
gi={g.index:g.name for g in me.vertex_groups}; keep=set()
for v in me.data.vertices:
    s_=sum(g.weight for g in v.groups if any(k in gi[g.group] for k in('UpperArm','Forearm','Hand','Finger')))
    if s_>.55: keep.add(v.index)
bpy.context.view_layer.objects.active=me; me.select_set(True)
import bmesh; bm=bmesh.new(); bm.from_mesh(me.data); bm.verts.ensure_lookup_table(); body=[i for i,m in enumerate(me.data.materials) if 'body' in m.name][0]
bmesh.ops.delete(bm,geom=[v for v in bm.verts if v.index not in keep],context='VERTS'); bmesh.ops.delete(bm,geom=[f for f in bm.faces if f.material_index!=body],context='FACES')
bmesh.ops.delete(bm,geom=[v for v in bm.verts if not v.link_faces],context='VERTS'); bm.to_mesh(me.data); bm.free()
w_='_w' if NAME.endswith('w') else ''
mt=pbr(NAME+'_arm',T+f'{pre}_body_{SIDE}{w_}.jpg',T+f'{pre}_body_{SIDE}{w_}_orm.jpg',T+f'{pre}_body_nrm.jpg'); me.data.materials.clear(); me.data.materials.append(mt)
for pl in me.data.polygons: pl.material_index=0
sb=me.modifiers.new('s','SUBSURF'); sb.levels=1
while me.modifiers[0]!=sb: bpy.ops.object.modifier_move_up(modifier='s')
bpy.ops.object.modifier_apply(modifier='s')
bpy.context.view_layer.objects.active=arm; bpy.ops.object.mode_set(mode='EDIT')
for n in('wpn','mag'): e=arm.data.edit_bones.new(n); e.head=(0,0,0); e.tail=(0,10,0)
bpy.ops.object.mode_set(mode='OBJECT'); wr=W@arm.data.bones['wpn'].matrix_local; wq=wr.to_quaternion(); wt=wr.translation; S0=M.LocRotScale(wt,wq,None)
n0=set(bpy.data.objects); bpy.ops.import_scene.gltf(filepath=OUTD+'/ak74.glb'); gun=[o for o in bpy.data.objects if o not in n0 and o.type=='MESH']
for o in gun:
    o.data.transform(o.matrix_world); o.matrix_world=M.Identity(4); o.data.transform(S0); g=o.vertex_groups.new(name='mag' if 'mag' in o.name else 'wpn'); g.add(range(len(o.data.vertices)),1,'REPLACE'); o.parent=arm; o.matrix_parent_inverse=W.inverted(); md=o.modifiers.new('a','ARMATURE'); md.object=arm
# всё — в начало координат по глазам: сдвиг корня
rl={n:(rest[par[n]].inverted()@rest[n] if par[n] else rest[n]) for n in bones}; Wi=W.inverted(); wl=arm.data.bones['wpn'].matrix_local; arm.animation_data_create()
for pb in arm.pose.bones: pb.rotation_mode='QUATERNION'
used=[n for n in bones if any(k in n for k in('Pelvis','Spine','Neck','Clavicle','UpperArm','Forearm','Hand','Finger'))]
for n,fr in CL.items():
    act=bpy.data.actions.new(n); act.use_fake_user=True; arm.animation_data.action=act; tr={}
    for p in fr:
        for k in used:
            m=(rl[k].inverted()@p.m[par[k]].inverted()@p.m[k]) if par[k] else rl[k].inverted()@p.m[k]; l,q,_=m.decompose(); tr.setdefault(k,[]).append((l if par[k] is None else V((0,0,0)),q))
        for k,mm in(('wpn',p.wpn),('mag',p.mag)):
            l,q,_=mm.decompose(); m=wl.inverted()@Wi@M.LocRotScale(l,q,None)@S0.inverted()@W@wl; l,q,_=m.decompose(); tr.setdefault(k,[]).append((l,q))
    for k,v in tr.items():
        pv=None
        for path,c in(('location',3),('rotation_quaternion',4)):
            if path=='location' and k not in('wpn','mag','Bip01 Pelvis'): continue
            vals=[]; 
            for l,q in v:
                if path!='location':
                    if pv is not None and pv.dot(q)<0: q=-q
                    pv=q; vals.append(q)
                else: vals.append(l)
            for i in range(c):
                fc=act.fcurve_ensure_for_datablock(arm,'pose.bones["%s"].%s'%(k,path),index=i); fc.keyframe_points.add(len(vals)); co=[]
                for j,x in enumerate(vals): co+=[j+1,x[i]]
                fc.keyframe_points.foreach_set('co',co); 
                for kp in fc.keyframe_points: kp.interpolation='LINEAR'
                fc.update()
    act.use_frame_range=True; act.frame_start=1; act.frame_end=len(fr)
bpy.context.scene.render.fps=20
if '--sheet' in sys.argv:
    s=bpy.context.scene; s.render.engine='CYCLES'; s.cycles.samples=8; s.cycles.use_denoising=False; s.render.resolution_x=560; s.render.resolution_y=315; s.world=bpy.data.worlds.new('w'); s.world.use_nodes=True; s.world.node_tree.nodes['Background'].inputs[0].default_value=(.6,.65,.7,1)
    l=bpy.data.objects.new('l',bpy.data.lights.new('l','SUN')); l.data.energy=3; l.rotation_euler=(.7,.5,.5); s.collection.objects.link(l); c=bpy.data.objects.new('c',bpy.data.cameras.new('c')); s.collection.objects.link(c); s.camera=c; c.data.angle=math.radians(86); c.data.clip_start=.01; c.location=E; c.rotation_euler=F.to_track_quat('-Z','Y').to_euler()
    for n,f in(('idle',1),('reload',7),('reload',16),('reload',27),('reload',43),('throw',9),('tourniquet',25),('pult',3)):
        a=bpy.data.actions[n]; arm.animation_data.action=a; arm.animation_data.action_slot=a.slots[0]; s.frame_set(f); s.render.filepath=OUTD+f'/fps_{n}{f}.png'; bpy.ops.render.render(write_still=True)
else:
    arm.animation_data.action=None; bpy.ops.object.select_all(action='DESELECT')
    for pb in arm.pose.bones: pb.location=(0,0,0); pb.rotation_quaternion=(1,0,0,0)
    for o in [arm,me]+gun: o.select_set(True)
    os.makedirs(OUTD+'/game',exist_ok=True)
    bpy.ops.export_scene.gltf(filepath=OUTD+f'/game/{NAME}.glb',export_format='GLB',use_selection=True,export_image_format='JPEG',export_image_quality=92,export_animations=True,export_animation_mode='ACTIONS',export_force_sampling=False,export_skins=True,export_morph=False); print('ГОТОВО',NAME,os.path.getsize(OUTD+f'/game/{NAME}.glb')/1e6)
