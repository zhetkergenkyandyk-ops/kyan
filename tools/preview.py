# предпросмотр персонажей так же, как их соберёт игра
import bpy, sys, os, math
sys.path.insert(0, os.path.dirname(__file__)); from bl import *
C=os.path.dirname(os.path.dirname(os.path.abspath(__file__)))+'/game/assets/cat/'; mode=sys.argv[-2]; reset()
def imp(n,pos=(0,0,0),rot=(0,0,0),tex=None,sc=1.0):
    before=set(bpy.data.objects); bpy.ops.import_scene.gltf(filepath=C+n+'.glb')
    for o in set(bpy.data.objects)-before:
        if o.type!='MESH': continue
        m=bpy.data.materials.new(n); m.use_nodes=True; nt=m.node_tree; nt.nodes.clear()
        t=nt.nodes.new('ShaderNodeTexImage'); t.image=bpy.data.images.load(C+(tex or n)+'.jpg'); e=nt.nodes.new('ShaderNodeEmission'); out=nt.nodes.new('ShaderNodeOutputMaterial')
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
    ALL=['cat','blackcat','dog','bunny','bear','panda','frog','owl','alien','ghost','fox','raccoon','hedgehog','penguin','koala','tiger','lion','pig','mouse','hamster','sheep','cow','monkey','elephant','deer','duck','chick','wolf','otter','sloth','unicorn','dragon']
    names=mode.split(',') if mode!='guests' else [n for n in ALL if os.path.exists(C+'g_'+n+'.glb')]
    EY={'frog':[(-.21,1.255,.225),(.21,1.255,.225)],'alien':[(-.165,.97,.345),(.165,.97,.345),(0,1.16,.33)],'ghost':[(-.145,.96,.372),(.145,.96,.372)]}
    cols=min(8,max(4,int(len(names)**.5*1.5+.5))); rows=(len(names)+cols-1)//cols
    for i,n in enumerate(names):
        at=((i%cols)*1.3,-(i//cols)*1.95,0); imp(n if n.startswith(('b_','tb_')) else 'g_'+n,at)
        if not n.startswith(('b_','tb_')):
            for p in EY.get(n,[(-.16,.96,.345),(.16,.96,.345)]): imp('e_'+n,add(at,p))
    w_,h_=cols*1.3+.3,rows*1.95+.2
    pos,scale,res=((cols-1)*.65,.9-(rows-1)*.975,10),max(w_,h_),(int(1500*min(1,w_/max(w_,h_))),int(1500*min(1,h_/max(w_,h_))))
cam=bpy.data.cameras.new('c'); cam.type='ORTHO'; cam.ortho_scale=scale; co=bpy.data.objects.new('c',cam); sc.collection.objects.link(co)
co.location=B(pos); co.rotation_euler=(math.pi/2,0,0); sc.camera=co
w=bpy.data.worlds.new('w'); sc.world=w; w.use_nodes=True; w.node_tree.nodes['Background'].inputs[0].default_value=lin((.95,.8,.62))
sc.render.engine='CYCLES'; sc.cycles.samples=12; sc.view_settings.view_transform='Standard'
sc.render.resolution_x,sc.render.resolution_y=res; sc.render.filepath=sys.argv[-1]; bpy.ops.render.render(write_still=True)
