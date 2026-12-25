# аксессуары и декор: python items.py <куда> [имена...]   → <имя>.glb, <имя>.jpg и значок i_<имя>.png
# аксессуары сделаны в координатах гостя (голова: центр y=.94, макушка 1.31; глаза ±.16/.96/.345; шея y=.66),
# на котика они переносятся сдвигом и масштабом в world.lua
import sys, os, math, time
sys.path.insert(0, os.path.dirname(__file__))
from sculpt import *
OUT=sys.argv[1]; ONLY=sys.argv[2:]
GOLD='ffc93c'; INK='2a1626'; WHITE='fffaf2'
rz=lambda a:(0,0,a)
def S(): return Sculpt()

def icon(o,tex,path,size=176):
    """значок для магазина: модель спереди, чуть сбоку и сверху, без фона; цвета — запечённые"""
    sc=bpy.context.scene
    m=bpy.data.materials.new('icon'); m.use_nodes=True; nt=m.node_tree; nt.nodes.clear()
    t=nt.nodes.new('ShaderNodeTexImage'); t.image=bpy.data.images.load(tex)
    e=nt.nodes.new('ShaderNodeEmission'); out=nt.nodes.new('ShaderNodeOutputMaterial')
    nt.links.new(t.outputs['Color'],e.inputs['Color']); nt.links.new(e.outputs['Emission'],out.inputs['Surface'])
    o.data.materials.clear(); o.data.materials.append(m)
    pts=np.array([o.matrix_world@v.co for v in o.data.vertices])
    c=(pts.min(0)+pts.max(0))/2
    d=Vector((-.32,-1,.42)).normalized()
    cam=bpy.data.cameras.new('ic'); cam.type='ORTHO'; co=bpy.data.objects.new('ic',cam); sc.collection.objects.link(co)
    co.location=Vector(c)+d*6; co.rotation_euler=(-d).to_track_quat('-Z','Y').to_euler()
    bpy.context.view_layer.update()
    inv=co.matrix_world.inverted(); q=np.array([inv@Vector(p) for p in pts])
    cam.ortho_scale=float(max(np.ptp(q[:,0]),np.ptp(q[:,1])))*1.08
    cam.shift_x=float((q[:,0].min()+q[:,0].max())/2/cam.ortho_scale); cam.shift_y=float((q[:,1].min()+q[:,1].max())/2/cam.ortho_scale)
    old=sc.camera; sc.camera=co
    r=sc.render; r.resolution_x=r.resolution_y=size; r.film_transparent=True; r.image_settings.file_format='PNG'; r.image_settings.color_mode='RGBA'
    sc.view_settings.view_transform='Standard'; sc.cycles.samples=16
    r.filepath=path; bpy.ops.render.render(write_still=True); sc.camera=old; bpy.data.objects.remove(co)

def run(name,sculpt,lo,hi,h,tris,size):
    if ONLY and name not in ONLY: return
    t0=time.time(); reset(); fx._tm.clear()
    o=sculpt.mesh(lo,hi,h,tris)
    fx.unwrap(o,6.0/size); bake_albedo_map(o,sculpt.color,size); studio()
    img=fx.develop(fx.bake_rgb(o,size,10),.94,1.08)
    img.save(f'{OUT}/{name}.png'); img.save(f'{OUT}/{name}.jpg',quality=92,subsampling=0)
    fx.to_white(o)
    bpy.ops.object.select_all(action='DESELECT'); o.select_set(True)
    bpy.ops.export_scene.gltf(filepath=f'{OUT}/{name}.glb',export_format='GLB',use_selection=True,export_yup=True,export_animations=False,export_normals=False)
    icon(o,f'{OUT}/{name}.png',f'{OUT}/i_{name}.png')
    os.remove(f'{OUT}/{name}.png'); bpy.data.objects.remove(o)
    print(name,f'{time.time()-t0:.0f} с',flush=True)

def A(name,s,lo=(-.62,.5,-.5),hi=(.62,1.82,.62),h=.0065,tris=3500,size=256): run('a_'+name,s,lo,hi,h,tris,size)

# ---------- на голову ----------
s=S(); s.add(cap((0,1.27,.04),(.05,1.66,.04),.14,.008),'ff5f7e',0); s.add(ell((.053,1.69,.04),(.055,.055,.055)),'ffd34d',0)
s.pat(lambda P,col: col+(hx('ffe27a')-col)*smooth(.2,.5,np.sin(P[...,1]*75+P[...,0]*40))[...,None]*smooth(1.66,1.62,P[...,1])[...,None]); A('party',s)
s=S(); s.add(inter(ell((0,1.17,-.02),(.31,.22,.29)),lambda P:1.21-P[...,1]),'2fb0a0',0); s.add(torus((0,1.22,-.02),.28,.045,(0,0,0),(1,1,.94)),'1f8a7c',.01); s.add(ell((0,1.42,-.02),(.08,.08,.08)),WHITE,.01,True)
s.pat(lambda P,col: col*(1+.1*np.sin(P[...,0]*120)*smooth(1.27,1.3,P[...,1]))[...,None]); A('beanie',s)
s=S(); s.add(inter(ell((0,1.19,-.02),(.29,.19,.28)),lambda P:1.22-P[...,1]),'e8434f',0); s.add(ell((0,1.235,.26),(.19,.028,.17),(.12,0,0)),'b92c3a',.012); s.add(ell((0,1.385,-.02),(.04,.03,.04)),'ffd34d',.005)
s.decal(ell((0,1.3,.26),(.07,.055,.08)),WHITE,.004); A('cap',s)
s=S(); s.add(ell((0,1.27,-.02),(.3,.03,.29)),'332a44',0); s.add(cap((0,1.3,-.02),(0,1.56,-.02),.17,.185),'332a44',.012); s.add(torus((0,1.33,-.02),.172,.028),'ff7ab0',0); A('top',s)
s=S(); s.add(chain([(0,1.22,-.02),(.04,1.42,-.02),(.2,1.55,-.02),(.38,1.46,.02)],[.26,.15,.07,.03]),'e8333f',0); s.add(torus((0,1.23,-.02),.25,.06),WHITE,.01,True); s.add(ell((.4,1.43,.02),(.085,.085,.085)),WHITE,.012,True); A('santa',s)
s=S(); s.add(ell((0,1.26,-.02),(.44,.028,.42),(.05,0,0)),'e8c46a',0); s.add(inter(ell((0,1.26,-.02),(.24,.19,.23)),lambda P:1.25-P[...,1]),'e8c46a',.015); s.add(torus((0,1.305,-.02),.232,.028),'3a8ae0',0)
s.pat(lambda P,col: col*(1+.1*np.sin(P[...,0]*150)*np.sin(P[...,2]*150))[...,None]); A('straw',s)
s=S(); s.add(ell((0,1.29,-.02),(.38,.085,.23)),'2c2436',0); s.add(inter(ell((0,1.3,-.02),(.24,.2,.19)),lambda P:1.29-P[...,1]),'2c2436',.02)
s.decal(ell((0,1.39,.17),(.05,.045,.06)),WHITE,.003); s.decal(cap((-.08,1.32,.18),(.08,1.37,.18),.012),WHITE,.003); s.decal(cap((.08,1.32,.18),(-.08,1.37,.18),.012),WHITE,.003); s.add(torus((0,1.29,-.02),.3,.016,(0,0,0),(1.22,1,.74)),GOLD,0); A('pirate',s)
s=S(); s.add(torus((0,1.23,-.01),.27,.025,(.06,0,0)),'5aa83a',0)
for i in range(10):
    a=i*math.tau/10+math.pi/2; x,z=math.cos(a)*.27,math.sin(a)*.27-.01; y=1.245-math.sin(a)*.016; c=('ff7ab0','ffd34d','7ab8ff','ffffff','c88aff')[i%5]
    s.add(ell((x,y,z),(.062,.05,.062)),c,.008); s.add(ell((x*1.13,y+.022,z*1.13),(.022,.022,.022)),'ffb020',.003)
A('flowers',s)
s=S(); s.add(torus((0,1.24,0),.24,.018,(-.25,0,0)),GOLD,0)
for i,x in enumerate((-.14,-.07,0,.07,.14)):
    z=math.sqrt(.24**2-x*x); top=1.45 if i==2 else 1.39 if i in(1,3) else 1.34
    s.add(cap((x,1.28,z-.01),(x,top,z-.02),.028,.006),GOLD,.012); s.add(ell((x,top+.008,z-.02),(.022,.022,.022)),('3aa0ff','ff5f9f')[i%2],.003)
A('tiara',s,h=.005)
s=S(); s.add(chain(bez([(-.43,1.0,0),(-.45,1.45,0),(0,1.52,0),(.45,1.45,0),(.43,1.0,0)],22),[.034]*22),'3b2f55',0)
for sx in(-1,1): s.add(ell((sx*.455,.97,0),(.085,.14,.12)),'ff5f7e',.01); s.add(ell((sx*.52,.97,0),(.035,.085,.075)),'3b2f55',.006)
A('phones',s)
s=S()
for sx in(-1,1): s.add(chain([(.2,1.28,.14),(.2+sx*.17,1.34+sx*.04,.14)],[.028,.095]),'ff4f87',.008);
s.add(ell((.2,1.29,.17),(.048,.048,.045)),'ff8fb4',.006); A('bow',s)
s=S(); s.add(inter(ell((0,1.19,-.02),(.29,.19,.27)),lambda P:1.22-P[...,1]),'ffd34d',0); s.add(cap((0,1.36,-.02),(0,1.52,-.02),.018),'3b2f55',.006)
for sx,c in((-1,'e8434f'),(1,'3aa0ff')): s.add(ell((sx*.14,1.52,-.02),(.14,.022,.065),(.25*sx,0,0)),c,.004)
s.add(ell((0,1.53,-.02),(.035,.035,.035)),'3b2f55',.004); s.pat(lambda P,col: col+(hx('ff7a5a')-col)*(smooth(0,.3,np.sin(np.arctan2(P[...,2],P[...,0])*4))*smooth(1.37,1.34,P[...,1]))[...,None]); A('propeller',s)

# ---------- на мордочку ----------
def ring(s,x,col,r=.095,t=.014,z=.455): s.add(torus((x,.962,z),r,t,(math.pi/2,0,0)),col,0)
def temples(s,col,x=.26,z=.455):
    for sx in(-1,1): s.add(chain([(sx*x,.975,z),(sx*.4,.99,.28),(sx*.45,.98,.06)],[.012]*3),col,.004)
s=S()
for sx in(-1,1): ring(s,sx*.16,'7a3a8a')
s.add(chain(bez([(-.065,.975,.455),(0,1.01,.465),(.065,.975,.455)],8),[.011]*8),'7a3a8a',.004); temples(s,'7a3a8a'); A('glasses',s,h=.0045)
s=S()
for sx in(-1,1): s.add(rbox((sx*.165,.96,.455),(.105,.072,.016),.035),'241a30',0); s.decal(cap((sx*.165-.04,.99,.475),(sx*.165+.01,.945,.475),.012),'8a7aa8',.006,.8)
s.add(cap((-.07,1.005,.455),(.07,1.005,.455),.016),'241a30',.006); temples(s,'241a30'); A('sunglasses',s,h=.0045)
s=S()
for sx in(-1,1):
    x=sx*.165
    for d in(-1,1): s.add(cap((x+d*.045,.985,.455),(x,.91,.455),.052,.012),'ff4f87',.03); s.add(ell((x+d*.045,.99,.455),(.056,.056,.018)),'ff4f87',.02)
    s.decal(ell((x-.05,1.005,.475),(.022,.015,.03)),'ffd0e0',.008)
s.add(cap((-.07,.985,.455),(.07,.985,.455),.012),'ff4f87',.004); temples(s,'ff4f87'); A('hearts',s,h=.0045)
s=S(); ring(s,.165,GOLD,.1,.016); s.add(chain(bez([(.24,.9,.45),(.34,.72,.4),(.2,.62,.3)],10),[.0075]*10),GOLD,.003); A('monocle',s,h=.0045)
s=S()
for sx in(-1,1): s.add(chain(bez([(0,.815,.52),(sx*.09,.75,.52),(sx*.2,.77,.45),(sx*.22,.86,.4)],14),[.036,.045,.046,.044,.041,.037,.033,.029,.025,.021,.017,.013,.01,.007]),'5a3420',.012)
A('mustache',s,h=.0045)
s=S(); s.add(ell((-.165,.965,.44),(.105,.092,.028)),'241a30',0); s.add(chain([(-.24,1.02,.43),(-.36,1.13,.24),(-.4,1.18,0)],[.012]*3),'241a30',.004); s.add(chain([(-.1,1.03,.44),(.06,1.2,.34),(.3,1.24,.14)],[.012]*3),'241a30',.004); A('eyepatch',s,h=.0045)

# ---------- на шею ----------
def scarfm(col,col2):
    s=S(); s.add(torus((0,.66,.02),.225,.066,(.1,0,0),(1.05,1,1)),col,0); s.add(chain([(.11,.66,.25),(.16,.5,.33),(.18,.39,.34)],[.055,.062,.052]),col,.02)
    s.pat(lambda P,c: c+(hx(col2)-c)*(smooth(.35,.7,np.sin(np.arctan2(P[...,2],P[...,0])*14))*smooth(.55,.6,P[...,1]))[...,None])
    for y in(.47,.42): s.decal(inter(rbox((0,y,.33),(.5,.012,.2),.005),lambda P:-P[...,2]+.22),col2,.004)
    return s
A('scarfred',scarfm('e5484d','fff1dc')); A('scarfblue',scarfm('3a7ae0','ffd34d'))
s=S()
for sx in(-1,1): s.add(ell((sx*.095,.655,.3),(.1,.068,.042),rz(sx*.28)),'e8434f',.006)
s.add(ell((0,.655,.325),(.042,.048,.036)),'b92c3a',.006); A('bowtie',s,h=.0045)
s=S()
for i in range(17):
    a=math.pi*(i/16); x=-math.cos(a)*.22; z=math.sin(a)*.21+.05; y=.68-math.sin(a)*.1
    s.add(ell((x,y,z),(.032,.032,.032)),('ff7ab0','fff1dc','5ac8e8')[i%3],.004)
s.add(ell((0,.52,.3),(.055,.062,.035)),'c86ae0',.004); A('necklace',s,h=.0045)
s=S(); s.add(torus((0,.67,.02),.22,.04,(.1,0,0)),'ff9a3a',0); s.add(chain([(0,.66,.25),(0,.56,.31),(0,.47,.3)],[.13,.075,.01]),'ff9a3a',.02)
s.pat(lambda P,c: c+(hx('fff1dc')-c)*(smooth(.55,.75,np.sin(P[...,0]*55)*np.sin(P[...,1]*55))*smooth(.2,.25,P[...,2]))[...,None]); A('bandana',s)
s=S(); s.add(torus((0,.67,.02),.215,.022,(.1,0,0)),'3a7ae0',0)
for sx in(-1,1): s.add(chain([(sx*.13,.66,.21),(0,.52,.33)],[.028,.028]),'3a7ae0',.006)
s.add(ell((0,.47,.335),(.075,.075,.03)),GOLD,.004); s.decal(ell((0,.47,.37),(.03,.03,.02)),'fff2b8',.004); A('medal',s,h=.0045)

# ---------- декор кафе (точка опоры — низ по центру, «лицом» к камере) ----------
def D(name,s,lo,hi,h=.008,tris=5000,size=256): run('d_'+name,s,lo,hi,h,tris,size)
def leaves(s,n,c,y,r,sz,cols,seed=1):
    rr=np.random.RandomState(seed)
    for i in range(n):
        a=i*2.39996; q=r*(.25+.75*rr.rand())
        s.add(ell((c[0]+math.cos(a)*q,y+rr.rand()*r,c[1]+math.sin(a)*q*.8),(sz,sz*.55,sz*.8),(rr.rand()-.5,a,rr.rand()-.5)),cols[i%len(cols)],.012)
s=S(); s.add(cap((0,.03,0),(0,.2,0),.075,.11),'5ac8e8',0); s.add(torus((0,.24,0),.08,.018),'fff1dc',.01)
for i,(x,y,z,c) in enumerate(((-.12,.42,0,'ff5f7e'),(.02,.52,-.02,'ffd34d'),(.14,.4,.03,'c88aff'),(-.02,.38,.09,'ffffff'),(.09,.5,.02,'ff9a3a'))):
    s.add(cap((0,.2,0),(x,y,z),.012),'4f9e46',.004)
    for k in range(5): a=k*math.tau/5+i; s.add(ell((x+math.cos(a)*.045,y+math.sin(a)*.045,z),(.038,.038,.022)),c,.008)
    s.add(ell((x,y,z+.02),(.028,.028,.022)),'ffb020',.003)
D('vase',s,(-.25,-.01,-.15),(.25,.64,.18),.005)
s=S(); s.add(ell((0,.015,0),(.2,.018,.2)),WHITE,0); s.add(cap((0,.02,0),(0,.14,0),.035),WHITE,.012); s.add(ell((0,.15,0),(.24,.02,.24)),WHITE,.008)
s.add(cap((0,.19,0),(0,.29,0),.17),'f6c884',0); s.add(cap((0,.31,0),(0,.33,0),.175),'ff8fb0',.008); s.decal(torus((0,.245,0),.17,.014),'fff1dc',.003)
for i in range(8): a=i*math.tau/8; s.add(ell((math.cos(a)*.13,.375,math.sin(a)*.13),(.033,.033,.033)),'fffaf2',.004)
s.add(ell((0,.385,0),(.05,.05,.05)),'e8333f',.004); D('cake',s,(-.3,-.01,-.3),(.3,.46,.3),.005)
s=S(); s.add(ell((0,.19,0),(.2,.16,.16)),'ff9ab8',0); s.add(ell((0,.18,.16),(.085,.065,.05)),'ff7aa0',.012)
for sx in(-1,1):
    s.add(cap((sx*.09,.33,.04),(sx*.13,.42,.05),.045,.008),'ff7aa0',.012); s.decal(ell((sx*.075,.24,.15),(.022,.026,.03)),INK,.003); s.decal(ell((sx*.028,.185,.212),(.012,.02,.02)),'a83a5a',.003)
    for z in(-.08,.08): s.add(cap((sx*.11,.1,z),(sx*.12,.02,z),.045,.04),'ff9ab8',.012)
s.cut(rbox((0,.35,-.02),(.06,.03,.012),.006),.004); s.add(ell((0,.37,-.02),(.052,.052,.016)),GOLD,0); D('piggy',s,(-.25,-.01,-.2),(.25,.47,.25),.005)
s=S(); s.add(rbox((0,.04,0),(.3,.045,.17),.02),'5b3a8a',0); s.add(rbox((0,.27,-.1),(.29,.2,.04),.015),'8ad8f8',0)
s.add(rbox((0,.49,0),(.3,.022,.17),.012),'5b3a8a',.004)
for sx in(-1,1): s.add(cap((sx*.28,.05,.14),(sx*.28,.48,.14),.016),'5b3a8a',.006)
s.add(ell((0,.1,.02),(.27,.035,.13)),'e8cf9a',.006)
for x,y,c in((-.11,.3,'ff8a2a'),(.12,.21,'ffd34d'),(.03,.39,'ff5f7e')):
    s.add(ell((x,y,.02),(.07,.045,.035)),c,.006); s.add(cap((x-.06,y,.02),(x-.115,y,.02),.008,.042),c,.012); s.decal(ell((x+.04,y+.012,.055),(.011,.011,.02)),INK,.002)
for x,h_ in((-.21,.26),(.22,.32),(.17,.2)): s.add(chain([(x,.08,.02),(x+.025,.08+h_*.5,.02),(x-.015,.08+h_,.02)],[.022,.018,.008]),'3fae5a',.008)
D('aquarium',s,(-.34,-.01,-.2),(.34,.54,.21),.005,7000)
def frame(col,bg):
    s=S(); s.add(rbox((0,0,0),(.34,.3,.03),.02),col,0); s.add(rbox((0,0,.035),(.27,.23,.012),.008),bg,0); return s
s=frame(GOLD,'3a5ae0'); s.add(ell((0,-.05,.055),(.14,.12,.025)),'f59b38',0)
for sx in(-1,1): s.add(cap((sx*.09,.03,.055),(sx*.13,.14,.055),.045,.006),'f59b38',.012); s.decal(ell((sx*.055,-.03,.085),(.022,.03,.03)),INK,.003)
s.decal(ell((0,-.085,.085),(.02,.014,.02)),'ff7aa0',.003); D('portrait',s,(-.37,-.33,-.05),(.37,.33,.1),.005)
s=frame('8a5636','bfeaf8'); s.add(ell((-.02,0,.055),(.16,.1,.022)),'ff8a2a',0); s.add(cap((.11,0,.055),(.21,0,.055),.012,.085),'ff8a2a',.02); s.decal(ell((-.1,.025,.08),(.024,.024,.02)),INK,.003)
for x,y in((-.17,.15),(-.2,.08),(.14,-.15)): s.add(torus((x,y,.052),.022,.007,(math.pi/2,0,0)),'3a9ae0',0)
D('fishpic',s,(-.37,-.33,-.05),(.37,.33,.1),.005)
s=S(); s.add(ell((0,0,0),(.27,.27,.06)),'e8434f',0); s.add(ell((0,0,.035),(.215,.215,.035)),WHITE,0)
for sx in(-1,1): s.add(cap((sx*.13,.21,0),(sx*.22,.37,0),.085,.01),'e8434f',.02)
for i in range(12): a=i*math.tau/12; s.decal(ell((math.cos(a)*.17,math.sin(a)*.17,.07),(.012,.012,.02)),INK,.002)
s.add(cap((0,0,.075),(0,.13,.075),.013),INK,0); s.add(cap((0,0,.075),(.1,.02,.075),.016),INK,0); s.add(ell((0,0,.085),(.025,.025,.012)),GOLD,0)
D('clock',s,(-.3,-.3,-.08),(.3,.41,.11),.005)
s=S(); s.add(chain(bez([(-1.5,.2,0),(-.75,-.06,0),(0,.16,0),(.75,-.06,0),(1.5,.2,0)],40),[.012]*40),'5a3a5a',0)
for i in range(13):
    x=-1.38+i*.23; u=(x+1.5)/3; y=np.interp(u,[0,.25,.5,.75,1],[.19,.04,.1,.04,.19]); c=('ff5f7e','ffd34d','5ac8e8','9ad85a','c88aff')[i%5]
    s.add(cap((x,y-.02,0),(x,y-.17,0),.075,.004),c,.0);
D('flags',s,(-1.55,-.3,-.09),(1.55,.26,.09),.008,6000,512)
s=S();
for x,y,z,c in((-.16,1.05,0,'ff5f7e'),(.14,1.18,-.05,'5ac8e8'),(.02,1.38,.02,'ffd34d'),(-.2,1.32,-.08,'c88aff'),(.22,1.42,-.06,'9ad85a')):
    s.add(ell((x,y,z),(.15,.18,.15)),c,0); s.add(cap((x,y-.19,z),(x,y-.21,z),.028,.02),c,.01); s.add(chain([(x,y-.2,z),(x*.5,y*.55,z*.5),(0,.14,0)],[.006]*3),'8a7a9a',0); s.decal(ell((x-.05,y+.06,z+.13),(.028,.045,.05)),WHITE,.02,.8)
s.add(rbox((0,.1,0),(.1,.1,.1),.02),'ff7ab0',0); s.decal(rbox((0,.1,0),(.025,.11,.11),.005),GOLD,.003)
D('balloons',s,(-.42,-.01,-.26),(.42,1.64,.2),.008,7000,512)
s=S(); s.add(rbox((0,.36,0),(.32,.36,.22),.04),'8a5636',0); s.add(rbox((0,.4,.22),(.22,.2,.02),.01),'e8c46a',.004); s.pat(lambda P,col: col*(1-.25*(smooth(.6,.9,np.sin(P[...,1]*90))*smooth(.2,.22,P[...,2])*smooth(.6,.55,P[...,1])))[...,None])
s.add(ell((0,.75,0),(.22,.03,.18)),'241a30',.004); s.add(ell((0,.775,0),(.07,.012,.06)),'ff5f7e',.002)
s.add(chain(bez([(.18,.76,-.05),(.28,1.05,-.05),(.05,1.14,.02),(-.06,1.13,.12)],14),[.03+.002*i for i in range(14)]),GOLD,.01)
s.add(cap((-.06,1.13,.12),(-.2,1.2,.33),.07,.23),GOLD,.02); s.cut(ell((-.22,1.21,.38),(.17,.17,.1),(0,-.4,0)),.01)
D('gramophone',s,(-.5,-.01,-.27),(.37,1.45,.48),.008,8000,512)
s=S(); s.add(ell((0,.03,0),(.24,.035,.24)),'3b2f55',0); s.add(cap((0,.05,0),(0,1.35,0),.025),GOLD,.01); s.add(cap((0,1.3,0),(0,1.66,0),.3,.15),'ff8a5c',0); s.add(torus((0,1.31,0),.29,.022),'fff1dc',.004)
s.add(ell((0,1.29,0),(.1,.08,.1)),'fff6c0',.004); s.pat(lambda P,col: col+(hx('ffd0a0')-col)*(smooth(.6,.9,np.sin(np.arctan2(P[...,2],P[...,0])*12))*smooth(1.32,1.36,P[...,1]))[...,None])
D('lamp',s,(-.34,-.01,-.34),(.34,1.7,.34),.009,5000)
s=S(); s.add(cap((0,.02,0),(0,.34,0),.17,.23),'d9784f',0); s.add(torus((0,.35,0),.22,.03),'e8946a',.01)
s.add(cap((0,.3,0),(0,1.12,0),.14,.13),'4f9e46',0)
for sx,y0,y1 in((-1,.62,.9),(1,.76,1.04)): s.add(chain([(sx*.1,y0,0),(sx*.3,y0,0),(sx*.3,y1,0)],[.075,.078,.072]),'4f9e46',.02)
s.pat(lambda P,col: col*(1+.16*(smooth(.75,1,np.sin(np.arctan2(P[...,2],P[...,0])*11))*smooth(.38,.42,P[...,1]))[...,None]))
for x,y,z in((0,1.27,0),(-.3,.99,.02),(.3,1.13,.02)): s.add(ell((x,y,z),(.055,.045,.055)),'ff7ab0',.006); s.add(ell((x,y+.03,z),(.022,.022,.022)),'ffd34d',.003)
D('cactus',s,(-.42,-.01,-.26),(.42,1.34,.26),.008,7000,512)
s=S(); c='c08858'
s.add(ell((0,.13,0),(.11,.12,.09)),c,0); s.add(ell((0,.31,.01),(.13,.11,.1)),c,.02,True)
for sx in(-1,1):
    s.add(ell((sx*.1,.41,0),(.05,.05,.035)),c,.012); s.add(ell((sx*.11,.15,.05),(.042,.07,.045),rz(sx*.6)),c,.012); s.add(ell((sx*.08,.04,.09),(.052,.045,.065)),c,.012); s.decal(ell((sx*.048,.33,.11),(.015,.018,.03)),INK,.002)
s.add(ell((0,.28,.1),(.058,.042,.038)),'f2d8b0',.01); s.add(ell((0,.295,.14),(.018,.013,.012)),INK,.002); s.add(ell((0,.21,.09),(.035,.028,.022)),'e8434f',0); D('teddy',s,(-.2,-.01,-.13),(.2,.48,.18),.004)
s=S(); s.add(ell((0,.14,0),(.13,.13,.1)),WHITE,0); s.add(ell((0,.31,.01),(.12,.105,.095)),WHITE,.02)
for sx in(-1,1): s.add(cap((sx*.07,.38,0),(sx*.1,.46,0),.042,.006),WHITE,.012); s.decal(chain(bez([(sx*.02,.32,.11),(sx*.045,.34,.11),(sx*.07,.32,.1)],6),[.006]*6),INK,.002)
s.add(chain([(.1,.2,.04),(.15,.32,.06),(.14,.43,.08)],[.04,.038,.042]),WHITE,.012); s.add(torus((0,.235,.01),.085,.016,(.1,0,0)),'e8434f',0); s.add(ell((0,.12,.105),(.06,.072,.016)),GOLD,0); s.decal(ell((0,.285,.105),(.012,.009,.012)),'ff7aa0',.002)
D('luckycat',s,(-.17,-.01,-.13),(.21,.5,.16),.004)
s=S(); s.add(rbox((0,.04,0),(.11,.045,.09),.012),'5a3626',0); s.add(cap((0,.07,0),(0,.17,0),.025,.02),GOLD,.008); s.add(ell((0,.29,0),(.11,.13,.1)),GOLD,.02); s.cut(ell((0,.43,0),(.09,.06,.08)),.01)
for sx in(-1,1): s.add(torus((sx*.12,.3,0),.052,.014,(math.pi/2,0,0)),GOLD,.004)
s.decal(ell((0,.29,.11),(.04,.04,.03)),'fff2b8',.003); D('trophy',s,(-.21,-.01,-.13),(.21,.44,.14),.004)
s=S(); s.add(cap((0,.2,0),(0,.62,0),.008),'b8b8c8',0); s.add(ell((0,0,0),(.22,.22,.22)),'c8d0e8',0)
def mirror(P,col):
    a=np.floor(np.arctan2(P[...,2],P[...,0])*5.5); b=np.floor(P[...,1]*17); v=np.mod(np.sin(a*12.9898+b*78.233)*43758.5453,1)
    pal=np.stack([hx(c) for c in('ffffff','b8e8ff','ffc8e8','d8d0ff','fff0b8','9ab0d8')]); return np.where((smooth(.21,.19,P[...,1]))[...,None]>0, pal[(v*6).astype(int)%6], col)
s.pat(mirror); D('disco',s,(-.25,-.25,-.25),(.25,.66,.25),.005,6000)
s=S()
for d in(-1,1): s.add(chain(bez([(0,-.2,0),(d*.36,.02,0),(d*.27,.32,0),(0,.1,0)],22),[.038]*22),'ff4f87',.01)
s.add(rbox((0,.04,-.05),(.34,.3,.015),.012),'2b1a4e',0); D('neon',s,(-.38,-.3,-.09),(.38,.36,.06),.005)
s=S(); s.add(cap((0,.34,0),(0,.62,0),.006),'8a7a9a',0); s.add(cap((-.34,.34,0),(.34,.34,0),.013),'8a5636',0)
for x,y,c in((-.3,.06,'ff8a2a'),(-.1,-.1,'5ac8e8'),(.12,.02,'ff5f7e'),(.31,-.08,'ffd34d')):
    s.add(cap((x,.34,0),(x,y,0),.004),'8a7a9a',0); s.add(ell((x,y,0),(.085,.055,.03)),c,.004); s.add(cap((x-.07,y,0),(x-.13,y,0),.008,.05),c,.012); s.decal(ell((x+.045,y+.014,.03),(.012,.012,.02)),INK,.002)
D('mobile',s,(-.45,-.2,-.06),(.45,.66,.06),.004)
