# Общие функции моделирования (Blender как модуль Python): детали из профилей, запекание износа, экспорт GLB.
import bpy, bmesh, math, os, sys
from mathutils import Vector, Matrix, Euler
def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    s=bpy.context.scene; s.render.engine='CYCLES'; s.cycles.device='CPU'; s.cycles.samples=5; s.cycles.use_denoising=False
    return s
MATS={}
def mat(name,col,rough=.5,metal=0.,wear=0.,wearcol=(.42,.41,.40),dirt=.35,noise=.12,nscale=40.,bump=.15,tex=None,emit=None):
    """Процедурный материал: цвет + шум + грязь в углублениях (AO) + стёртые рёбра (Bevel) — потом запекается в карты."""
    MATS[name]=dict(col=col,rough=rough,metal=metal,wear=wear,wearcol=wearcol,dirt=dirt,noise=noise,nscale=nscale,bump=bump,tex=tex,emit=emit)
    m=bpy.data.materials.get(name) or bpy.data.materials.new(name); m.use_nodes=True; return m
def _finish(me,name,m,bev,seg=2,smooth=True):
    o=bpy.data.objects.new(name,me); bpy.context.scene.collection.objects.link(o)
    if m: me.materials.append(m if not isinstance(m,str) else bpy.data.materials[m])
    if bev>0:
        b=o.modifiers.new('b','BEVEL'); b.width=bev; b.segments=seg; b.limit_method='ANGLE'; b.angle_limit=math.radians(28); b.harden_normals=False
    if smooth:
        for p in me.polygons: p.use_smooth=True
    return o
def extr(pts,x0,x1,m,bev=.0015,name='e',axis='x',seg=2,taper=0):
    """Профиль в плоскости YZ (или другой), вытянутый по оси."""
    bm=bmesh.new(); A=[];B=[]
    cy=sum(p[0] for p in pts)/len(pts); cz=sum(p[1] for p in pts)/len(pts)
    def V(a,b,c):
        return {'x':(a,b,c),'y':(b,a,c),'z':(b,c,a)}[axis]
    for (y,z) in pts:
        A.append(bm.verts.new(V(x0,y,z))); B.append(bm.verts.new(V(x1,cy+(y-cy)*(1-taper),cz+(z-cz)*(1-taper))))
    n=len(pts); bm.faces.new(A); bm.faces.new(B[::-1])
    for i in range(n): bm.faces.new([A[i],B[i],B[(i+1)%n],A[(i+1)%n]])
    bmesh.ops.recalc_face_normals(bm,faces=bm.faces); me=bpy.data.meshes.new(name); bm.to_mesh(me); bm.free()
    return _finish(me,name,m,bev,seg)
def box(c,s,m,bev=.0015,rot=None,name='box',seg=2):
    bm=bmesh.new(); bmesh.ops.create_cube(bm,size=1); bmesh.ops.scale(bm,vec=s,verts=bm.verts)
    if rot: bmesh.ops.rotate(bm,cent=(0,0,0),matrix=Euler([math.radians(a) for a in rot]).to_matrix(),verts=bm.verts)
    bmesh.ops.translate(bm,vec=c,verts=bm.verts); me=bpy.data.meshes.new(name); bm.to_mesh(me); bm.free(); return _finish(me,name,m,bev,seg)
def cyl(a,b,r,m,r2=None,seg=20,bev=.0006,cap=True,name='cyl'):
    a=Vector(a);b=Vector(b);d=b-a; bm=bmesh.new(); bmesh.ops.create_cone(bm,cap_ends=cap,segments=seg,radius1=r,radius2=r if r2 is None else r2,depth=d.length)
    q=Vector((0,0,1)).rotation_difference(d.normalized()).to_matrix().to_4x4(); bmesh.ops.transform(bm,matrix=Matrix.Translation((a+b)/2)@q,verts=bm.verts)
    me=bpy.data.meshes.new(name); bm.to_mesh(me); bm.free(); return _finish(me,name,m,bev,2)
def lathe(prof,a,d,m,seg=24,bev=0,name='lathe'):
    """Тело вращения: prof=[(вдоль,радиус)…] от точки a по направлению d."""
    d=Vector(d).normalized(); q=Vector((0,0,1)).rotation_difference(d).to_matrix(); a=Vector(a); bm=bmesh.new(); R=[]
    for t,r in prof: R.append([bm.verts.new(a+q@Vector((math.cos(2*math.pi*i/seg)*max(r,1e-5),math.sin(2*math.pi*i/seg)*max(r,1e-5),t))) for i in range(seg)])
    for k in range(len(R)-1):
        for i in range(seg): bm.faces.new([R[k][i],R[k][(i+1)%seg],R[k+1][(i+1)%seg],R[k+1][i]])
    bm.faces.new(R[0][::-1]); bm.faces.new(R[-1]); bmesh.ops.remove_doubles(bm,verts=bm.verts,dist=2e-5); bmesh.ops.recalc_face_normals(bm,faces=bm.faces)
    me=bpy.data.meshes.new(name); bm.to_mesh(me); bm.free(); return _finish(me,name,m,bev,2)
def tube(path,r,m,seg=8,name='tube',closed=False):
    """Провод/труба по точкам."""
    cu=bpy.data.curves.new(name,'CURVE'); cu.dimensions='3D'; cu.bevel_depth=r; cu.bevel_resolution=max(1,seg//4); cu.resolution_u=6
    sp=cu.splines.new('NURBS' if len(path)>2 else 'POLY'); sp.points.add(len(path)-1)
    for i,p in enumerate(path): sp.points[i].co=(*p,1)
    if len(path)>2: sp.use_endpoint_u=True; sp.order_u=min(4,len(path))
    sp.use_cyclic_u=closed; cu.use_fill_caps=True
    o=bpy.data.objects.new(name,cu); bpy.context.scene.collection.objects.link(o); dg=bpy.context.evaluated_depsgraph_get(); me=bpy.data.meshes.new_from_object(o.evaluated_get(dg)); bpy.data.objects.remove(o)
    return _finish(me,name,m,0)
def cut(o,*cs):
    for c in cs:
        b=o.modifiers.new('c','BOOLEAN'); b.operation='DIFFERENCE'; b.object=c; b.solver='EXACT'
        # вычитание — до фаски
        n=len(o.modifiers)-1
        with bpy.context.temp_override(object=o): bpy.ops.object.modifier_move_to_index(modifier=b.name,index=0)
        c.hide_render=True; c['cutter']=1
    return o
def solids(): return [o for o in bpy.context.scene.objects if o.type=='MESH' and not o.get('cutter')]
def join(name,objs=None):
    objs=objs or solids(); dg=bpy.context.evaluated_depsgraph_get(); out=[]
    for o in objs:
        me=bpy.data.meshes.new_from_object(o.evaluated_get(dg)); me.transform(o.matrix_world); n=bpy.data.objects.new(o.name+'_',me); out.append(n)
    for o in list(objs): bpy.data.objects.remove(o)
    for o in list(bpy.context.scene.objects):
        if o.get('cutter'): bpy.data.objects.remove(o)
    for n in out: bpy.context.scene.collection.objects.link(n)
    bpy.ops.object.select_all(action='DESELECT')
    for n in out: n.select_set(True)
    bpy.context.view_layer.objects.active=out[0]
    if len(out)>1: bpy.ops.object.join()
    o=bpy.context.view_layer.objects.active; o.name=name; o.data.name=name
    bm=bmesh.new(); bm.from_mesh(o.data); bmesh.ops.dissolve_degenerate(bm,edges=bm.edges,dist=1e-6); bm.to_mesh(o.data); bm.free()
    for p in o.data.polygons: p.use_smooth=True
    with bpy.context.temp_override(object=o,active_object=o,selected_objects=[o],selected_editable_objects=[o]): bpy.ops.object.shade_smooth_by_angle(angle=math.radians(35)); 
    return o
def _shader(m,scale):
    P=MATS[m.name]; nt=m.node_tree; N=nt.nodes; L=nt.links; N.clear(); out=N.new('ShaderNodeOutputMaterial'); em=N.new('ShaderNodeEmission')
    tc=N.new('ShaderNodeTexCoord'); no=N.new('ShaderNodeTexNoise'); no.inputs['Scale'].default_value=P['nscale']/scale; no.inputs['Detail'].default_value=8; L.new(tc.outputs['Object'],no.inputs['Vector'])
    n2=N.new('ShaderNodeTexNoise'); n2.inputs['Scale'].default_value=P['nscale']*.18/scale; n2.inputs['Detail'].default_value=6; L.new(tc.outputs['Object'],n2.inputs['Vector'])
    ao=N.new('ShaderNodeAmbientOcclusion'); ao.samples=4; ao.inputs['Distance'].default_value=.03*scale
    bv=N.new('ShaderNodeBevel'); bv.samples=4; bv.inputs['Radius'].default_value=.0022*scale; ge=N.new('ShaderNodeNewGeometry')
    dot=N.new('ShaderNodeVectorMath'); dot.operation='DOT_PRODUCT'; L.new(bv.outputs[0],dot.inputs[0]); L.new(ge.outputs['Normal'],dot.inputs[1])
    def math_(op,a,b,cl=False):
        x=N.new('ShaderNodeMath'); x.operation=op; x.use_clamp=cl
        for i,v in enumerate((a,b)):
            if v is None: continue
            if isinstance(v,(int,float)): x.inputs[i].default_value=v
            else: L.new(v,x.inputs[i])
        return x.outputs[0]
    def mixc(f,a,b):
        x=N.new('ShaderNodeMix'); x.data_type='RGBA'; L.new(f,x.inputs[0]) if not isinstance(f,(int,float)) else setattr(x.inputs[0],'default_value',f)
        for i,v in ((6,a),(7,b)):
            if isinstance(v,tuple): x.inputs[i].default_value=(*v[:3],1)
            else: L.new(v,x.inputs[i])
        return x.outputs[2]
    edge=math_('MULTIPLY',math_('SUBTRACT',.992,dot.outputs['Value']),30,True)     # 1 на рёбрах
    edge=math_('MULTIPLY',edge,math_('MULTIPLY',math_('SUBTRACT',no.outputs[0],.36),5,True),True); edge=math_('MULTIPLY',edge,P['wear'],True)
    cav=math_('MULTIPLY',math_('SUBTRACT',.92,ao.outputs['AO']),2.2,True)
    c=P['col']
    if P['tex']:
        im=N.new('ShaderNodeTexImage'); im.image=bpy.data.images.load(P['tex'],check_existing=True); im.projection='BOX'; im.projection_blend=.2
        mp=N.new('ShaderNodeMapping'); mp.inputs['Scale'].default_value=(P.get('ts',1),)*3; L.new(tc.outputs['Object'],mp.inputs[0]); L.new(mp.outputs[0],im.inputs[0])
        x=N.new('ShaderNodeMix'); x.data_type='RGBA'; x.blend_type='MULTIPLY'; x.inputs[0].default_value=1; L.new(im.outputs[0],x.inputs[6]); x.inputs[7].default_value=(*c,1); base=x.outputs[2]
    else: base=mixc(1.0,(0,0,0),tuple(c))
    var=math_('MULTIPLY_ADD',no.outputs[0],P['noise']*2.4,False); N[-1].inputs[2].default_value=1-P['noise']*1.2
    var2=math_('MULTIPLY',var,math_('MULTIPLY_ADD',n2.outputs[0],P['noise']*2.0)); 
    for x in N:
        if x.type=='MATH' and x.operation=='MULTIPLY_ADD' and not x.inputs[2].is_linked and x.inputs[2].default_value==.5: x.inputs[2].default_value=1-P['noise']
    mv=N.new('ShaderNodeVectorMath'); mv.operation='SCALE'; L.new(base,mv.inputs[0]); L.new(var2,mv.inputs['Scale']); base=mv.outputs[0]
    base=mixc(math_('MULTIPLY',cav,P['dirt'],True),base,(.045,.036,.026)); 
    dust=math_('MULTIPLY',math_('MULTIPLY',math_('SUBTRACT',n2.outputs[0],.50),4,True),P['dirt']*.55,True); base=mixc(dust,base,(.17,.14,.10))
    alb=mixc(edge,base,tuple(P['wearcol']))
    ro=math_('MULTIPLY_ADD',no.outputs[0],.22); N[-1].inputs[2].default_value=P['rough']-.11; ro=math_('ADD',ro,math_('MULTIPLY',cav,.25)); ro=math_('ADD',ro,math_('MULTIPLY',dust,.45)); ro=math_('SUBTRACT',ro,math_('MULTIPLY',edge,.12),True)
    me_=math_('MULTIPLY',math_('MAXIMUM',P['metal'],math_('MULTIPLY',edge,1.0 if P['wear']>0 else 0.0)),math_('SUBTRACT',1,math_('MULTIPLY',dust,1.0)),True)
    cmb=N.new('ShaderNodeCombineColor'); L.new(math_('MULTIPLY_ADD',ao.outputs['AO'],.75),cmb.inputs[0]); N[-1].inputs[2].default_value=.25; L.new(ro,cmb.inputs[1]); L.new(me_,cmb.inputs[2])
    # нормаль: фаска + мелкая фактура
    bp=N.new('ShaderNodeBump'); bp.inputs['Strength'].default_value=P['bump']; bp.inputs['Distance'].default_value=.002*scale; L.new(no.outputs[0],bp.inputs['Height']); L.new(bv.outputs[0],bp.inputs['Normal'])
    bs=N.new('ShaderNodeBsdfDiffuse'); L.new(bp.outputs[0],bs.inputs['Normal'])
    return dict(em=em,bs=bs,out=out,alb=alb,orm=cmb.outputs[0],L=L,N=N)
def bake(o,name,res=2048,scale=1.0,outdir='.',uv=True,margin=.003,ts=None):
    """Развёртка + запекание albedo/ORM/normal → один PBR-материал."""
    sc=bpy.context.scene; bpy.context.view_layer.objects.active=o; bpy.ops.object.select_all(action='DESELECT'); o.select_set(True)
    if uv:
        while o.data.uv_layers: o.data.uv_layers.remove(o.data.uv_layers[0])
        o.data.uv_layers.new(name='UV'); bpy.ops.object.mode_set(mode='EDIT'); bpy.ops.mesh.select_all(action='SELECT'); bpy.ops.uv.smart_project(angle_limit=math.radians(60),island_margin=margin,area_weight=.0); bpy.ops.object.mode_set(mode='OBJECT')
    used=[m for m in o.data.materials]; S={m.name:_shader(m,scale) for m in set(used)}; files={}
    for kind in ('alb','orm','nrm'):
        img=bpy.data.images.new(name+'_'+kind,res,res,alpha=False); img.colorspace_settings.name='sRGB' if kind=='alb' else 'Non-Color'
        for m in set(used):
            s=S[m.name]; L=s['L']
            if kind=='nrm': L.new(s['bs'].outputs[0],s['out'].inputs[0])
            else: L.new(s[kind],s['em'].inputs[0]); L.new(s['em'].outputs[0],s['out'].inputs[0])
            t=s['N'].new('ShaderNodeTexImage'); t.image=img; s['N'].active=t; t.select=True
        sc.render.bake.margin=6
        bpy.ops.object.bake(type='NORMAL' if kind=='nrm' else 'EMIT')
        f=os.path.join(outdir,name+'_'+kind+'.jpg'); img.file_format='JPEG'; sc.render.image_settings.quality=92; img.filepath_raw=f; img.save(quality=92) ; files[kind]=f
        for m in set(used):
            for t in [n for n in S[m.name]['N'] if n.type=='TEX_IMAGE' and n.image==img]: S[m.name]['N'].remove(t)
    pm=pbr(name,files['alb'],files['orm'],files['nrm']); 
    emis=[i for i,m in enumerate(o.data.materials) if MATS[m.name].get('emit')]
    keep=[(i,MATS[o.data.materials[i].name]) for i in emis]; idx=[p.material_index for p in o.data.polygons]; o.data.materials.clear(); o.data.materials.append(pm); mp={}
    for i,P in keep:
        e=bpy.data.materials.new(name+'_e%d'%i); e.use_nodes=True; b=e.node_tree.nodes['Principled BSDF']; b.inputs['Base Color'].default_value=(*P['col'],1); b.inputs['Emission Color'].default_value=(*P['emit'][:3],1); b.inputs['Emission Strength'].default_value=P['emit'][3]; b.inputs['Roughness'].default_value=P['rough']; o.data.materials.append(e); mp[i]=len(o.data.materials)-1
    for p,i in zip(o.data.polygons,idx): p.material_index=mp.get(i,0)
    return o
def pbr(name,alb,orm=None,nrm=None,rough=.8,metal=0.,nk=1.,alpha=False,double=False):
    m=bpy.data.materials.new(name); m.use_nodes=True; N=m.node_tree.nodes; L=m.node_tree.links; b=N['Principled BSDF']; b.inputs['Roughness'].default_value=rough; b.inputs['Metallic'].default_value=metal
    def img(f,cs):
        t=N.new('ShaderNodeTexImage'); t.image=bpy.data.images.load(f,check_existing=True); t.image.colorspace_settings.name=cs; return t
    if alb:
        t=img(alb,'sRGB'); L.new(t.outputs[0],b.inputs['Base Color'])
    if orm:
        t=img(orm,'Non-Color'); s=N.new('ShaderNodeSeparateColor'); L.new(t.outputs[0],s.inputs[0]); L.new(s.outputs[1],b.inputs['Roughness']); L.new(s.outputs[2],b.inputs['Metallic'])
    if nrm:
        t=img(nrm,'Non-Color'); n=N.new('ShaderNodeNormalMap'); n.inputs['Strength'].default_value=nk; L.new(t.outputs[0],n.inputs['Color']); L.new(n.outputs[0],b.inputs['Normal'])
    m.use_backface_culling=not double
    return m
def export(path,objs=None,anim=False,q=90):
    bpy.ops.object.select_all(action='DESELECT')
    for o in (objs or bpy.context.scene.objects): o.select_set(True)
    kw=dict(filepath=path,export_format='GLB',use_selection=True,export_image_format='JPEG',export_image_quality=q,export_yup=True,export_apply=False,export_materials='EXPORT',export_animations=anim)
    if anim: kw.update(export_animation_mode='ACTIONS',export_force_sampling=True,export_frame_step=2,export_optimize_animation_size=True,export_skins=True,export_def_bones=False,export_morph=False)
    bpy.ops.export_scene.gltf(**kw); print('экспорт',path,round(os.path.getsize(path)/1e6,2),'МБ')
def preview(path,cam=(1,-1,.6),target=(0,0,0),lens=50,res=(1000,560),samples=24):
    s=bpy.context.scene; c=bpy.data.objects.new('pc',bpy.data.cameras.new('pc')); s.collection.objects.link(c); c.location=cam; c.rotation_euler=(Vector(target)-Vector(cam)).to_track_quat('-Z','Y').to_euler(); c.data.lens=lens; c.data.clip_start=.01; s.camera=c
    w=s.world or bpy.data.worlds.new('w'); s.world=w; w.use_nodes=True; w.node_tree.nodes['Background'].inputs[0].default_value=(.55,.6,.7,1); w.node_tree.nodes['Background'].inputs[1].default_value=.7
    l=bpy.data.objects.new('l',bpy.data.lights.new('l','SUN')); l.data.energy=3.5; l.data.angle=.1; l.rotation_euler=(.7,.3,.9); s.collection.objects.link(l)
    s.render.resolution_x,s.render.resolution_y=res; old=s.cycles.samples; s.cycles.samples=samples; s.render.filepath=path; s.render.image_settings.file_format='PNG'; bpy.ops.render.render(write_still=True); s.cycles.samples=old; bpy.data.objects.remove(c); bpy.data.objects.remove(l)
