# предпросмотр персонажей так же, как их соберёт игра
import bpy, sys, os, math
sys.path.insert(0, os.path.dirname(__file__)); from bl import *
C=os.path.dirname(os.path.dirname(os.path.abspath(__file__)))+'/game/assets/cat/'; mode=sys.argv[-2]; reset()
def imp(n,pos=(0,0,0),rot=(0,0,0),tex=None,sc=1.0):
    before=set(bpy.data.objects); bpy.ops.import_scene.gltf(filepath=C+n+'.glb')
    for o in set(bpy.data.objects)-before:
        if o.type!='MESH': continue
        m=bpy.data.materials.new(n); m.use_nodes=True; nt=m.node_tree; nt.nodes.clear()
        t=nt.nodes.new('ShaderNodeTexImage'); t.image=bpy.data.images.load(C+(tex or n)+'.png'); e=nt.nodes.new('ShaderNodeEmission'); out=nt.nodes.new('ShaderNodeOutputMaterial')
        nt.links.new(t.outputs[0],e.inputs[0]); nt.links.new(e.outputs[0],out.inputs[0]); o.data.materials.clear(); o.data.materials.append(m)
        o.parent=None; o.rotation_mode='XYZ'; o.location=B(pos); o.rotation_euler=(rot[0],-rot[2],rot[1]); o.scale=(sc,sc,sc)
def add(a,b): return (a[0]+b[0],a[1]+b[1],a[2]+b[2])
def cat(at,face='idle',hat=None):
    H=add(at,(0,.78,.02))
    imp('cat_body',at); imp('cat_head',H)
    for s in(-1,1):
        imp('cat_ear',add(H,(s*.29,.66,-.02)),(0,0,-s*.42))
        imp('cat_paw',add(at,(s*.27,.62,.1)),(0,0,s*.12) if face!='happy' else (0,0,s*2.3))
        if face=='idle': imp('cat_eye',add(H,(s*.205,.405,.405)),(0,s*.2,0))
    if face=='happy': imp('cat_shut',add(H,(0,.41,.485))); imp('cat_open',H)
    else: imp('cat_mouth',H)
    imp('cat_whiskers',H); imp('cat_tail',add(at,(.3,.16,-.26)))
    if hat: imp('hat_'+hat,H)
sc=bpy.context.scene
if mode=='cat':
    cat((-1.25,0,0)); cat((.55,0,0),'happy'); 
    pos,scale,res=(-.3,1.0,10),3.9,(1300,800)
else:
    names=['cat','blackcat','dog','bunny','bear','panda','frog','owl','alien','ghost']
    EY={'frog':[(-.21,1.255,.225),(.21,1.255,.225)],'alien':[(-.165,.97,.345),(.165,.97,.345),(0,1.16,.33)],'ghost':[(-.145,.96,.372),(.145,.96,.372)]}
    for i,n in enumerate(names):
        at=((i%5)*1.3,-(i//5)*1.95,0); imp('g_'+n,at)
        for p in EY.get(n,[(-.16,.96,.345),(.16,.96,.345)]): imp('e_'+n,add(at,p))
    pos,scale,res=(2.6,-.12,10),6.8,(1500,900)
cam=bpy.data.cameras.new('c'); cam.type='ORTHO'; cam.ortho_scale=scale; co=bpy.data.objects.new('c',cam); sc.collection.objects.link(co)
co.location=B(pos); co.rotation_euler=(math.pi/2,0,0); sc.camera=co
w=bpy.data.worlds.new('w'); sc.world=w; w.use_nodes=True; w.node_tree.nodes['Background'].inputs[0].default_value=lin((.95,.8,.62))
sc.render.engine='CYCLES'; sc.cycles.samples=12; sc.view_settings.view_transform='Standard'
sc.render.resolution_x,sc.render.resolution_y=res; sc.render.filepath=sys.argv[-1]; bpy.ops.render.render(write_still=True)
