# «лепка»: формы плавно сплавляются (SDF) → цельная поверхность без стыков; узоры красятся по точкам; свет запекается
import bpy, bmesh, math, sys, os
import numpy as np
from skimage import measure
sys.path.insert(0, os.path.dirname(__file__))
from bl import *
import fx

def hx(h): return np.array(hexc(h),np.float32)
def smooth(a,b,x):
    t=np.clip((x-a)/(b-a),0,1); return t*t*(3-2*t)

# ---------- формы: каждая возвращает расстояние до поверхности ----------
def rotm(rx=0,ry=0,rz=0):
    cx,sx,cy,sy,cz,sz=math.cos(rx),math.sin(rx),math.cos(ry),math.sin(ry),math.cos(rz),math.sin(rz)
    X=np.array([[1,0,0],[0,cx,-sx],[0,sx,cx]]);Y=np.array([[cy,0,sy],[0,1,0],[-sy,0,cy]]);Z=np.array([[cz,-sz,0],[sz,cz,0],[0,0,1]])
    return (Y@X@Z).astype(np.float32)
def ell(c,r,rot=(0,0,0)):
    c=np.array(c,np.float32); r=np.array(r,np.float32); R=rotm(*rot)
    def f(P):
        q=(P-c)@R; k0=np.linalg.norm(q/r,axis=-1); k1=np.linalg.norm(q/(r*r),axis=-1); return k0*(k0-1)/np.maximum(k1,1e-6)
    return f
def cap(a,b,ra,rb=None):
    a=np.array(a,np.float32); b=np.array(b,np.float32); rb=ra if rb is None else rb; ab=b-a; L=float(ab@ab)+1e-9
    def f(P):
        t=np.clip((P-a)@ab/L,0,1); return np.linalg.norm(P-a-t[...,None]*ab,axis=-1)-(ra+(rb-ra)*t)
    return f
def chain(pts,rads):
    fs=[cap(pts[i],pts[i+1],rads[i],rads[i+1]) for i in range(len(pts)-1)]
    def f(P):
        d=fs[0](P)
        for g in fs[1:]: d=np.minimum(d,g(P))
        return d
    return f
def bez(p,n=12):   # кривая Безье → точки
    p=np.array(p,np.float32); out=[]
    for t in np.linspace(0,1,n):
        q=p.copy()
        while len(q)>1: q=q[:-1]*(1-t)+q[1:]*t
        out.append(q[0])
    return out
def torus(c,R,r,rot=(0,0,0),sq=(1,1,1)):   # кольцо в плоскости XZ
    c=np.array(c,np.float32); M=rotm(*rot); s=np.array(sq,np.float32)
    def f(P):
        q=((P-c)@M)/s; a=np.sqrt(q[...,0]**2+q[...,2]**2)-R; return (np.sqrt(a*a+q[...,1]**2)-r)*float(s.min())
    return f
def rbox(c,h,r,rot=(0,0,0)):
    c=np.array(c,np.float32); h=np.array(h,np.float32)-r; M=rotm(*rot)
    def f(P):
        q=np.abs((P-c)@M)-h; return np.linalg.norm(np.maximum(q,0),axis=-1)+np.minimum(q.max(axis=-1),0)-r
    return f
def inter(*fs):
    def f(P):
        d=fs[0](P)
        for g in fs[1:]: d=np.maximum(d,g(P))
        return d
    return f
def grow(f0,t): return lambda P: f0(P)-t

def vnoise(P,sc,seed=0):
    q=P*np.array(sc,np.float32); i=np.floor(q).astype(np.int64); f=(q-i).astype(np.float32); f=f*f*(3-2*f)
    def h(dx,dy,dz):
        n=(i[...,0]+dx)*374761393+(i[...,1]+dy)*668265263+(i[...,2]+dz)*2147483647+seed*1013
        n=(n^(n>>13))*1274126177; return ((n^(n>>16))&1023).astype(np.float32)/1023
    x=lambda dy,dz: h(0,dy,dz)*(1-f[...,0])+h(1,dy,dz)*f[...,0]
    y=lambda dz: x(0,dz)*(1-f[...,1])+x(1,dz)*f[...,1]
    return y(0)*(1-f[...,2])+y(1)*f[...,2]

class Sculpt:
    def __init__(s): s.parts=[]; s.decals=[]; s.pats=[]; s.cuts=[]
    def add(s,f,col,k=.035,fur=False): s.parts.append((f,hx(col),k,fur)); return s
    def cut(s,f,k=.01): s.cuts.append((f,k)); return s                     # ямка / бороздка
    def decal(s,f,col,soft=.006,a=1.0): s.decals.append((f,hx(col),soft,a)); return s   # пятно краски
    def pat(s,fn): s.pats.append(fn); return s
    def dist(s,P):
        d=None
        for f,c,k,fur in s.parts:
            e=f(P)
            if d is None: d=e
            elif k<=0: d=np.minimum(d,e)
            else:
                h=np.maximum(k-np.abs(d-e),0)/k; d=np.minimum(d,e)-h*h*k*.25
        for f,k in s.cuts:
            e=-f(P); h=np.maximum(k-np.abs(d-e),0)/k; d=np.maximum(d,e)+h*h*k*.25
        return d
    def color(s,P):
        ds=np.stack([f(P) for f,c,k,fur in s.parts],0); m=ds.min(0)
        w=np.exp(-(ds-m)/.006); w/=w.sum(0)
        col=np.zeros(P.shape,np.float32); furm=np.zeros(P.shape[:-1],np.float32)
        for i,(f,c,k,fur) in enumerate(s.parts):
            col+=w[i][...,None]*c; furm+=w[i]*fur
        for f,c,soft,a in s.decals:
            mk=smooth(soft,-soft,f(P))*a; col=col*(1-mk[...,None])+c*mk[...,None]
        for fn in s.pats: col=fn(P,col)
        # мягкие прядки шерсти и лёгкая неоднородность
        st=vnoise(P,(95,26,95))*.6+vnoise(P,(190,55,190),7)*.4
        col=col*(1+(st-.5)*.15*furm)[...,None]*(1+(vnoise(P,(9,9,9),3)-.5)*.07)[...,None]
        return np.clip(col,0,1)

    def mesh(s,lo,hi,h,tris):
        xs=[np.arange(lo[i]-2*h,hi[i]+2*h,h,dtype=np.float32) for i in range(3)]
        vol=np.empty((len(xs[0]),len(xs[1]),len(xs[2])),np.float32)
        for i0 in range(0,len(xs[0]),24):
            G=np.stack(np.meshgrid(xs[0][i0:i0+24],xs[1],xs[2],indexing='ij'),-1); vol[i0:i0+24]=s.dist(G)
        v,f,_,_=measure.marching_cubes(vol,0.0,spacing=(h,h,h))
        v=v+np.array([x[0] for x in xs])
        me=bpy.data.meshes.new('s'); me.from_pydata([tuple(B(p)) for p in v],[],[tuple(int(i) for i in t) for t in f]); me.update()
        o=bpy.data.objects.new('s',me); bpy.context.scene.collection.objects.link(o)
        bm=bmesh.new(); bm.from_mesh(me); bmesh.ops.recalc_face_normals(bm,faces=bm.faces); bm.to_mesh(me); bm.free()
        bpy.ops.object.select_all(action='DESELECT'); o.select_set(True); bpy.context.view_layer.objects.active=o
        mo=o.modifiers.new('sm','LAPLACIANSMOOTH'); mo.iterations=1; mo.lambda_factor=.6
        bpy.ops.object.modifier_apply(modifier='sm')
        if len(f)>tris:
            mo=o.modifiers.new('d','DECIMATE'); mo.ratio=tris/len(f); bpy.ops.object.modifier_apply(modifier='d')
        for p in o.data.polygons: p.use_smooth=True
        return o

# ---------- свет и запекание ----------
def studio():
    sc=bpy.context.scene; sc.render.engine='CYCLES'; sc.cycles.samples=40; sc.cycles.max_bounces=4; sc.view_settings.view_transform='Standard'
    w=bpy.data.worlds.new('w'); sc.world=w; w.use_nodes=True; bg=w.node_tree.nodes['Background']; bg.inputs[0].default_value=(.7,.6,.84,1); bg.inputs[1].default_value=.46
    for d,c,e in(((-.45,.6,.66),(1,.92,.8),1.75),((.75,.4,-.5),(.7,.83,1),2.4),((-.75,.3,-.55),(1,.66,.78),1.5),((.7,.1,.7),(.8,.86,1),.3),((0,-1,.25),(1,.8,.65),.35)):
        l=bpy.data.lights.new('s','SUN'); l.energy=e; l.color=c; l.angle=.7; o=bpy.data.objects.new('s',l); sc.collection.objects.link(o)
        o.rotation_euler=B(d).normalized().to_track_quat('Z','Y').to_euler()

def emit_mat(name,img):
    m=bpy.data.materials.new(name); m.use_nodes=True; nt=m.node_tree; b=nt.nodes['Principled BSDF']
    t=nt.nodes.new('ShaderNodeTexImage'); t.image=img; t.name='COL'
    nt.links.new(t.outputs['Color'],b.inputs['Base Color'])
    b.inputs['Roughness'].default_value=.75; b.inputs['Specular IOR Level'].default_value=.08
    b.inputs['Sheen Weight'].default_value=.35; b.inputs['Sheen Roughness'].default_value=.4
    return m

def bake_albedo_map(o,col_fn,size):
    """позиции точек поверхности в развёртке → цвет по формуле"""
    img=bpy.data.images.new('pos',size,size,float_buffer=True,alpha=True); img.colorspace_settings.name='Non-Color'
    m=bpy.data.materials.new('p'); m.use_nodes=True; o.data.materials.clear(); o.data.materials.append(m)
    n=m.node_tree.nodes.new('ShaderNodeTexImage'); n.image=img; m.node_tree.nodes.active=n
    bpy.context.scene.render.engine='CYCLES'; bpy.context.scene.cycles.samples=1
    bpy.ops.object.select_all(action='DESELECT'); o.select_set(True); bpy.context.view_layer.objects.active=o
    bpy.ops.object.bake(type='POSITION', margin=10, use_clear=True, uv_layer='lm')
    buf=np.empty(size*size*4,np.float32); img.pixels.foreach_get(buf); bpy.data.images.remove(img)
    P=buf.reshape(size,size,4)[...,:3]
    G=np.stack([P[...,0],P[...,2],-P[...,1]],-1).astype(np.float32)   # Blender → игра
    col=np.empty_like(G)
    for i in range(0,size,128): col[i:i+128]=col_fn(G[i:i+128])
    out=bpy.data.images.new('alb',size,size,alpha=True)
    out.pixels.foreach_set(np.dstack([col,np.ones((size,size),np.float32)]).astype(np.float32).ravel()); out.pack()
    o.data.materials.clear(); o.data.materials.append(emit_mat('c',out))
    return out

def finish(o,col_fn,path,size,occ=(),light=True):
    """развёртка → краска → свет → png + glb"""
    fx.unwrap(o,6.0/size)
    alb=bake_albedo_map(o,col_fn,size)
    if light:
        studio()
        img=fx.develop(fx.bake_rgb(o,size,10),.94,1.08)
    else:
        buf=np.empty(size*size*4,np.float32); alb.pixels.foreach_get(buf)
        from PIL import Image
        img=Image.fromarray((np.clip(buf.reshape(size,size,4)[::-1,:,:3],0,1)*255+.5).astype(np.uint8))
    img.save(path+'.png')
    fx.to_white(o)
    bpy.ops.object.select_all(action='DESELECT'); o.select_set(True)
    bpy.ops.export_scene.gltf(filepath=path+'.glb', export_format='GLB', use_selection=True, export_yup=True, export_animations=False, export_normals=False)   # свет запечён — нормали не нужны
    for x in (o,*occ): bpy.data.objects.remove(x)
