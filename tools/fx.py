# процедурные материалы (дерево, штукатурка, мрамор, обои, шерсть) и запекание в текстуру
import bpy, math, time
import numpy as np
from PIL import Image
from bl import *

_tm={}
def tex(kind,col,col2=None,rough=.85,scale=1.0):
    k=(kind,col,col2,rough,scale)
    if k in _tm and _tm[k].name in bpy.data.materials: return _tm[k]
    m=bpy.data.materials.new(kind+col); m.use_nodes=True; nt=m.node_tree; N=nt.nodes.new; L=nt.links.new
    b=nt.nodes['Principled BSDF']; b.inputs['Roughness'].default_value=rough; b.inputs['Specular IOR Level'].default_value=.12
    c=np.array(hexc(col))
    def rgb(f): return lin(tuple(np.clip(c*f,0,1)))
    def mix(fac,a,b_):
        mx=N('ShaderNodeMix'); mx.data_type='RGBA'; L(fac,mx.inputs['Factor'])
        for sock,v in ((mx.inputs[6],a),(mx.inputs[7],b_)):
            if isinstance(v,tuple): sock.default_value=v
            else: L(v,sock)
        return mx.outputs[2]
    def math_(op,a,b_=None):
        n=N('ShaderNodeMath'); n.operation=op
        for i,v in enumerate((a,b_)):
            if v is None: continue
            if isinstance(v,(int,float)): n.inputs[i].default_value=v
            else: L(v,n.inputs[i])
        return n.outputs[0]
    def rng(src,a,b_):
        n=N('ShaderNodeMapRange'); n.clamp=True; L(src,n.inputs['Value']); n.inputs['From Min'].default_value=a; n.inputs['From Max'].default_value=b_; return n.outputs[0]
    g=N('ShaderNodeNewGeometry')
    def vec(sx,sy,sz):   # позиция в координатах Blender с растяжением
        n=N('ShaderNodeVectorMath'); n.operation='MULTIPLY'; L(g.outputs['Position'],n.inputs[0]); n.inputs[1].default_value=(sx*scale,sy*scale,sz*scale); return n.outputs[0]
    def noise(v,sc=1,det=4,dist=0):
        n=N('ShaderNodeTexNoise'); L(v,n.inputs['Vector']); n.inputs['Scale'].default_value=sc; n.inputs['Detail'].default_value=det; n.inputs['Distortion'].default_value=dist; return n.outputs['Fac']
    if kind=='wood':      # волокна вдоль X
        f=rng(noise(vec(.55,9,9),1.6,5,1.4),.3,.7); base=mix(f,rgb(.76),rgb(1.14))
        ln=rng(noise(vec(.35,30,30),1.0,2,.6),.54,.6); out=mix(math_('MULTIPLY',ln,.75),base,rgb(.62))
    elif kind=='plaster':
        f=rng(noise(vec(1,1,1),1.3,7),.34,.66); base=mix(f,rgb(.9),rgb(1.06))
        out=mix(math_('MULTIPLY',rng(noise(vec(1,1,1),14,3),.55,.75),.5),base,rgb(.88))
    elif kind=='stripes':
        x=N('ShaderNodeSeparateXYZ'); L(g.outputs['Position'],x.inputs[0])
        s=rng(math_('SINE',math_('MULTIPLY',x.outputs['X'],math.tau/.5*scale)),-.08,.08); base=mix(s,rgb(1.0),lin(hexc(col2)))
        out=mix(math_('MULTIPLY',rng(noise(vec(1,1,1),2,5),.4,.7),.35),base,rgb(.9))
    elif kind=='stars':   # обои: золотые блёстки
        v=N('ShaderNodeTexVoronoi'); L(vec(1,1,1),v.inputs['Vector']); v.inputs['Scale'].default_value=3.6
        dot=rng(v.outputs['Distance'],.12,.09)
        base=mix(rng(noise(vec(1,1,1),.9,5),.3,.7),rgb(.82),rgb(1.14)); out=mix(dot,base,lin(hexc(col2)))
    elif kind=='marble':
        a=noise(vec(1,1,1),1.7,8,2.2); vein=rng(math_('ABSOLUTE',math_('SUBTRACT',a,.5)),.035,.004)
        base=mix(rng(noise(vec(1,1,1),3,4),.3,.7),rgb(.93),rgb(1.05)); out=mix(vein,base,lin(hexc(col2)))
    elif kind=='fur':     # мягкие прядки
        f=rng(noise(vec(38,38,11),1.0,3,.4),.34,.66); base=mix(f,rgb(.9),rgb(1.08))
        out=mix(rng(noise(vec(1,1,1),3.2,2),.35,.75),base,mix(f,rgb(.96),rgb(1.12)))
    else: out=None
    if out is not None: L(out,b.inputs['Base Color'])
    _tm[k]=m; return m

def paint(o,m):   # заменить материал объекта (или списка)
    for x in (o if isinstance(o,list) else [o]):
        x.data.materials.clear(); x.data.materials.append(m)
    return o

def unwrap(o, margin=2.0/1024):
    me=o.data
    uv0=me.uv_layers[0].name if me.uv_layers else None
    if uv0:
        for m in me.materials:
            nt=m.node_tree
            for n in list(nt.nodes):
                if n.type=='TEX_IMAGE' and n.name!='BAKE':
                    u=nt.nodes.new('ShaderNodeUVMap'); u.uv_map=uv0; nt.links.new(u.outputs[0],n.inputs['Vector'])
    lm=me.uv_layers.new(name='lm'); me.uv_layers.active=lm
    bpy.ops.object.select_all(action='DESELECT'); o.select_set(True); bpy.context.view_layer.objects.active=o
    bpy.ops.object.mode_set(mode='EDIT'); bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.uv.smart_project(angle_limit=math.radians(66), island_margin=0.0, area_weight=0.0, correct_aspect=True)
    bpy.ops.uv.select_all(action='SELECT')
    bpy.ops.uv.pack_islands(rotate=True, margin_method='FRACTION', margin=margin)
    bpy.ops.object.mode_set(mode='OBJECT')

def bake_rgb(o,size,margin=6):
    img=bpy.data.images.new('bake',size,size,float_buffer=True,alpha=True)
    for m in o.data.materials:
        nt=m.node_tree; n=nt.nodes.get('BAKE') or nt.nodes.new('ShaderNodeTexImage'); n.name='BAKE'; n.image=img; nt.nodes.active=n
    bpy.ops.object.select_all(action='DESELECT'); o.select_set(True); bpy.context.view_layer.objects.active=o
    bpy.ops.object.bake(type='COMBINED', margin=margin, use_clear=True, uv_layer='lm')
    buf=np.empty(size*size*4,np.float32); img.pixels.foreach_get(buf); bpy.data.images.remove(img)
    return buf.reshape(size,size,4)[...,:3].astype(np.float32)

def denoise(rgb,tmp):
    sc=bpy.context.scene; h,w,_=rgb.shape
    im=bpy.data.images.new('dn_in',w,h,float_buffer=True,alpha=True)
    im.pixels.foreach_set(np.dstack([rgb,np.ones((h,w),np.float32)]).ravel())
    ng=bpy.data.node_groups.new('c','CompositorNodeTree'); sc.compositing_node_group=ng
    ng.interface.new_socket(name='Image',in_out='OUTPUT',socket_type='NodeSocketColor')
    a=ng.nodes.new('CompositorNodeImage'); a.image=im; d=ng.nodes.new('CompositorNodeDenoise'); o=ng.nodes.new('NodeGroupOutput')
    ng.links.new(a.outputs['Image'],d.inputs['Image']); ng.links.new(d.outputs['Image'],o.inputs['Image'])
    if not sc.camera:
        co=bpy.data.objects.new('c',bpy.data.cameras.new('c')); sc.collection.objects.link(co); sc.camera=co
    r=sc.render; r.resolution_x=w; r.resolution_y=h; r.image_settings.file_format='OPEN_EXR'; r.image_settings.color_depth='32'
    r.filepath=tmp; bpy.ops.render.render(write_still=True)
    e=bpy.data.images.load(tmp); buf=np.empty(w*h*4,np.float32); e.pixels.foreach_get(buf)
    bpy.data.images.remove(e); bpy.data.images.remove(im); sc.compositing_node_group=None; bpy.data.node_groups.remove(ng)
    return buf.reshape(h,w,4)[...,:3]

def develop(c,exp=1.0,sat=1.1):
    c=np.maximum(c*exp,0)
    k=.78; c=np.where(c<k,c,k+(1-k)*(1-np.exp(-(c-k)/(1-k)*.8)))   # мягкое плечо: окна и лампы не выгорают
    y=c@np.array([.2126,.7152,.0722],np.float32); c=np.clip(y[...,None]+(c-y[...,None])*sat,0,1)
    s=np.where(c<=.0031308,c*12.92,1.055*np.power(c,1/2.4)-.055)
    s=s+(np.random.default_rng(1).random(s.shape[:2])[...,None]-.5)/255
    return Image.fromarray((np.clip(s,0,1)*255+.5).astype(np.uint8)[::-1])

def to_white(o):   # для экспорта: только геометрия и развёртка запекания
    me=o.data
    while len(me.uv_layers)>1: me.uv_layers.remove(next(u for u in me.uv_layers if u.name!='lm'))
    me.materials.clear(); me.materials.append(mat('ffffff'))
    for p in me.polygons: p.material_index=0
