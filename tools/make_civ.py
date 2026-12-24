# Мать: гражданская модель Rocketbox (MIT) с седеющими волосами и клипами из anim.pkl. python make_civ.py <Assets/Avatars/Adults/X> <out> <имя>
import bpy,sys,os,pickle,glob,numpy as np; from mathutils import Matrix as M, Vector as V, Quaternion as Q; from PIL import Image
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__))); from blib import pbr
SRC,OUT,name=sys.argv[-3:]
bpy.ops.wm.read_factory_settings(use_empty=True); bpy.context.scene.render.fps=15; bpy.ops.import_scene.fbx(filepath=[f for f in glob.glob(SRC+'/Export/*.fbx') if 'facial' not in f][0])
arm=[o for o in bpy.data.objects if o.type=='ARMATURE'][0]; me=[o for o in bpy.data.objects if o.type=='MESH'][0]
for a in list(bpy.data.actions): bpy.data.actions.remove(a)
for i,m in enumerate(me.data.materials):
    part=m.name.split('_')[-1].split('.')[0]; f=glob.glob(SRC+f'/Textures/*{part}_color.tga'); print(m.name,f)
    if not f: continue
    im=Image.open(f[0]); a=np.asarray(im.convert('RGBA').resize((1024,1024)),float)/255; rgb=a[...,:3]; mx=rgb.max(-1); lum=rgb.mean(-1)
    if part=='head':
        yy,xx=np.mgrid[0:1024,0:1024]/1024.; hair=np.clip((.42-lum)/.16,0,1)*((yy<.52)|(yy>.62))*(1-((xx<.36)&(yy>.6))); n=np.random.default_rng(1).random((1024,64)); n=np.asarray(Image.fromarray((n*255).astype('uint8')).resize((1024,1024)))/255.; g=(lum*1.5+.16)[...,None]*np.array([1,.98,.95]); rgb=rgb*(1-(hair*(.18+.5*n))[...,None])+g*(hair*(.18+.5*n))[...,None]; rgb=(rgb.mean(-1,keepdims=True)*.18+rgb*.82)*np.array([.97,.95,.95])
    if part=='body': rgb=(rgb.mean(-1,keepdims=True)*.5+rgb*.5)*np.array([.72,.70,.74])
    if part=='opacity': rgb=rgb*.9+.1
    p=f'{OUT}/tex/{name}_{part}'; os.makedirs(OUT+'/tex',exist_ok=True)
    if part=='opacity':
        Image.fromarray((np.dstack([rgb,a[...,3]])*255).clip(0,255).astype('uint8')).resize((512,512)).save(p+'.png'); n=pbr(name+part,None,rough=.6,double=True); t=n.node_tree.nodes.new('ShaderNodeTexImage'); t.image=bpy.data.images.load(p+'.png'); b=n.node_tree.nodes['Principled BSDF']; n.node_tree.links.new(t.outputs[0],b.inputs['Base Color']); n.node_tree.links.new(t.outputs[1],b.inputs['Alpha'])
    else: Image.fromarray((rgb*255).clip(0,255).astype('uint8')).save(p+'.jpg',quality=90); n=pbr(name+part,p+'.jpg',rough=.62)
    me.data.materials[i]=n
D=pickle.load(open(OUT+'/anim.pkl','rb')); arm.animation_data_create()
for pb in arm.pose.bones: pb.rotation_mode='QUATERNION'
for n in ('idle','stand','talk','listen','sad','sit','sit_think','sit_nerv','phone'):
    if n not in D: continue
    fr=D[n]; act=bpy.data.actions.new(n); act.use_fake_user=True; arm.animation_data.action=act; nf=len(fr)
    for k in fr[0]:
        if k not in arm.pose.bones or k=='wpn': continue
        qu=[];loc=[];prev=None
        for f in fr:
            l,q=f[k]; q=Q(q); 
            if prev is not None and prev.dot(q)<0: q=-q
            prev=q; loc.append(tuple(l)); qu.append(tuple(q))
        for path,vals,c in (('location',loc,3),('rotation_quaternion',qu,4)):
            if path=='location' and k!='Bip01 Pelvis': continue
            for i in range(c):
                fc=act.fcurve_ensure_for_datablock(arm,'pose.bones["%s"].%s'%(k,path),index=i); fc.keyframe_points.add(nf); co=[]
                for j,v in enumerate(vals): co+=[j+1,v[i]]
                fc.keyframe_points.foreach_set('co',co); fc.update()
    act.use_frame_range=True; act.frame_start=1; act.frame_end=nf
arm.animation_data.action=None
bpy.ops.object.select_all(action='DESELECT'); arm.select_set(True); me.select_set(True); f=f'{OUT}/game/{name}.glb'
bpy.ops.export_scene.gltf(filepath=f,export_format='GLB',use_selection=True,export_image_format='AUTO',export_yup=True,export_animations=True,export_animation_mode='ACTIONS',export_force_sampling=False,export_optimize_animation_size=False,export_def_bones=False,export_morph=False); print('ГОТОВО',os.path.getsize(f)/1e6)
