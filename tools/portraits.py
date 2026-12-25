# портреты гостей для альбома: python portraits.py  → game/assets/ui/p_<имя>.png
import bpy, sys, os, math, glob, re
sys.path.insert(0, os.path.dirname(__file__)); from bl import *
ROOT=os.path.dirname(os.path.dirname(os.path.abspath(__file__))); C=ROOT+'/game/assets/cat/'; U=ROOT+'/game/assets/ui/'
EY={'frog':[(-.21,1.255,.225),(.21,1.255,.225)],'alien':[(-.165,.97,.345),(.165,.97,.345),(0,1.16,.33)],'ghost':[(-.145,.96,.372),(.145,.96,.372)]}
def imp(n,pos=(0,0,0),C=C):
    before=set(bpy.data.objects); bpy.ops.import_scene.gltf(filepath=C+n+'.glb')
    for o in set(bpy.data.objects)-before:
        if o.type!='MESH': continue
        m=bpy.data.materials.new(n); m.use_nodes=True; nt=m.node_tree; nt.nodes.clear()
        t=nt.nodes.new('ShaderNodeTexImage'); t.image=bpy.data.images.load(C+n+'.jpg'); e=nt.nodes.new('ShaderNodeEmission'); out=nt.nodes.new('ShaderNodeOutputMaterial')
        nt.links.new(t.outputs[0],e.inputs[0]); nt.links.new(e.outputs[0],out.inputs[0]); o.data.materials.clear(); o.data.materials.append(m)
        o.parent=None; o.location=B(pos)
A=ROOT+'/game/assets/acc/'
D=open(ROOT+'/game/scripts/data.lua',encoding='utf-8').read()
WHO={i:(i,{}) for i in re.findall(r'\n  G\("(\w+)"',D)}                                   # обычные гости
for i,base,wear in re.findall(r'\nC\("(\w+)", "(\w+)", "[^"]*", \{([^}]*)\}',D):        # гости в нарядах
    WHO[i]=(base,dict(re.findall(r'(\w+) = "(\w+)"',wear)))
names=sys.argv[1:] or sorted(WHO)
for n in names:
    base,wear=WHO[n]; eyes=EY.get(base,[(-.16,.96,.345),(.16,.96,.345)])
    reset(); imp('g_'+base)
    for p in eyes: imp('e_'+base,p)
    for slot,acc in wear.items():
        off=(0,eyes[0][1]-.96,eyes[0][2]-.345) if slot=='face' else (0,0,0)
        imp('a_'+acc,off,A)
    sc=bpy.context.scene
    cam=bpy.data.cameras.new('c'); cam.type='ORTHO'; cam.ortho_scale=1.3; co=bpy.data.objects.new('c',cam); sc.collection.objects.link(co)
    co.location=B((0,1.14,10)); co.rotation_euler=(math.pi/2,0,0); sc.camera=co
    sc.render.engine='CYCLES'; sc.cycles.samples=8; sc.view_settings.view_transform='Standard'; sc.render.film_transparent=True
    sc.render.image_settings.color_mode='RGBA'; sc.render.resolution_x=sc.render.resolution_y=160; sc.render.filepath=U+f'p_{n}.png'
    bpy.ops.render.render(write_still=True)
from PIL import Image, ImageDraw      # пустая кромка: иначе при растяжении низ «заворачивается» наверх полоской
for n in names:
    im=Image.open(U+f'p_{n}.png').convert('RGBA'); a=im.getchannel('A'); d=ImageDraw.Draw(a); d.rectangle([0,0,159,159],outline=0,width=3); im.putalpha(a); im.save(U+f'p_{n}.png')
print('портретов:',len(names))
