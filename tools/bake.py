# Три уровня кафе → модели с одной UV-развёрткой + запечённые (Cycles) световые карты на 4 времени суток.
# python bake.py <уровень> <фазы через запятую> <размер> <сэмплы> <куда>
import tempfile, os
import sys, os, math, glob, random, time
sys.path.insert(0, os.path.dirname(__file__)); from bl import *
import fx, room_extra
import numpy as np
from PIL import Image
ROOT=os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
S=os.environ.get('WORK') or tempfile.gettempdir()
KK=os.environ.get('KAYKIT') or ROOT+'/tools/kaykit'      # сюда распаковать паки KayKit Restaurant и City Builder
AS=(glob.glob(KK+'/KayKit-Rest*/**/Assets/gltf',recursive=True) or [''])[0]+'/'    # залам наверху (4 и 5) эти паки не нужны
CITY=(glob.glob(KK+'/KayKit-City*/**/Assets/gltf',recursive=True) or [''])[0]+'/'
L=int(sys.argv[1]); PHASES=sys.argv[2].split(','); SIZE=int(sys.argv[3]); SPP=int(sys.argv[4]); OUT=sys.argv[5]
reset(); rnd=random.Random(7+L)
_km={}
def kay(name,pos,ry=0,s=1.0,src=AS):
    if name not in _km:
        before=set(bpy.data.objects); bpy.ops.import_scene.gltf(filepath=src+name+'.gltf')
        new=[o for o in set(bpy.data.objects)-before]
        bpy.context.view_layer.update()
        ms=[]
        for o in new:
            if o.type=='MESH': me=o.data.copy(); me.transform(o.matrix_world); ms.append(me)
        for o in new: bpy.data.objects.remove(o)
        for me in ms:
            for m in me.materials:
                b=m.node_tree.nodes.get('Principled BSDF')
                if b: b.inputs['Roughness'].default_value=.85; b.inputs['Specular IOR Level'].default_value=.15; b.inputs['Metallic'].default_value=0
        _km[name]=ms
    out=[]
    for me in _km[name]:
        o=bpy.data.objects.new(name,me.copy()); bpy.context.scene.collection.objects.link(o)
        sc=(s,s,s) if not isinstance(s,tuple) else (s[0],s[2],s[1])
        o.data.transform(Matrix.Translation(B(pos)) @ Matrix.Rotation(ry,4,'Z') @ Matrix.Diagonal((*sc,1))); out.append(o)
    return out
shell=[]; props=[]; hidden=[]
def A(x): (shell if _dst[0]=='s' else props).extend(x if isinstance(x,list) else [x])
_dst=['s']

ST=[dict(wall='d8c3a5',wall2='b98f68',trim='8a6446',floor=('a9764a','99663f','b58454'),top='9b6b43',front='7c5436',accent='c95f4a'),
    dict(wall='f6dcc0',wall2='3f8f86',trim='fff1dc',floor=('c98a55','bb7c4a','d69a63'),top='5a3626',front='2f8a7d',accent='ff8a5c'),
    dict(wall='3c3470',wall2='241f4e',trim='f2c14e',floor=('2b2b55','e9dcc8','2b2b55'),top='f0e6f2',front='5b2a66',accent='ff6fb5'),
    dict(wall='cfe6da',wall2='2f8a7d',trim='fff1dc',floor=('c98a55','bb7c4a','d69a63'),top='5a3626',front='e8734f',accent='ff8a5c'),       # 4: терраса
    dict(wall='b8604a',wall2='8a4436',trim='f2d8b0',floor=('c8765a','a85a48','d8a080'),top='f0e6f2',front='3b2a6e',accent='f2c14e'),   # 5: крыша
    dict(wall='e8f0ea',wall2='a85a48',trim='f6fbf6',floor=('e8dcc0','7fb59a','e8dcc0'),top='f0e6f2',front='3f8f6a',accent='ff8fb0'),       # 6: зимний сад
    dict(wall='2a2f5e',wall2='5a2a3a',trim='d9a94e',floor=('6b3a2a','5a2f22','7a4632'),top='2b1a2e',front='7a2438',accent='f2c14e'),   # 7: лунный джаз
    dict(wall='e9c98f',wall2='c98a55',trim='fff1dc',floor=('dcae72','d09c62','e8bd82'),top='8a5636',front='2fa8b8',accent='ff6a5a'),       # 8: пляж
    dict(wall='3a4266',wall2='232a47',trim='8fd8ff',floor=('3c466e','2c3454','3c466e'),top='c8d4f0',front='4a3a8a',accent='7ee8ff')][L-1]   # 9: космос

# ---------- пол ----------
def floor():
    if L!=3:
        z=-3.4
        while z<4.6:
            x=-5.6-rnd.random()
            while x<5.6:
                w=rnd.uniform(1.3,2.6); A(fx.paint(box((x+w/2,-.06,z+.2),(w-.025,.12,.375),ST['floor'][0],.012,seg=1),fx.tex('wood',rnd.choice(ST['floor']),rough=.6))); x+=w
            z+=.4
    else:
        for i in range(-8,8):
            for k in range(-5,7):
                A(fx.paint(box((i*.7+.35,-.06,k*.7+.35),(.69,.12,.69),ST['floor'][(i+k)%2],.008,seg=1),fx.tex('marble',ST['floor'][(i+k)%2],'8a78b8' if (i+k)%2 else '5a5a90',rough=.45)))
    A(box((0,-.2,.6),(11.4,.1,8.4),'5a3d2b',0))

# ---------- стены с окнами ----------
WIN=[(-3.35,2.05,1.9,1.7),(3.35,2.05,1.9,1.7)]
def wallmat():
    return fx.tex('plaster',ST['wall']) if L==1 else fx.tex('stripes',ST['wall'],'f0cda8') if L==2 else fx.tex('stars',ST['wall'],'ffd76a')
def wall_back():
    zc=-3.4
    def seg(x0,x1,y0,y1,c,z=zc,t=.3):
        if x1-x0>.01 and y1-y0>.01: A(fx.paint(box(((x0+x1)/2,(y0+y1)/2,z),(x1-x0,y1-y0,t),c,0),wallmat() if c==ST['wall'] else fx.tex('wood' if L!=2 else 'plaster',c)))
    xs=[-5.6]
    for (x,y,w,h) in WIN: xs+= [x-w/2,x+w/2]
    xs.append(5.6)
    for i in range(0,len(xs),2): seg(xs[i],xs[i+1],0,3.7,ST['wall'])
    for (x,y,w,h) in WIN:
        seg(x-w/2,x+w/2,0,y-h/2,ST['wall']); seg(x-w/2,x+w/2,y+h/2,3.7,ST['wall'])
        t=ST['trim']
        for yy in(y-h/2,y+h/2): A(box((x,yy,zc+.17),(w+.18,.11,.14),t,.025))
        for xx in(x-w/2,x+w/2): A(box((xx,y,zc+.17),(.11,h+.18,.14),t,.025))
        A(box((x,y,zc+.05),(.055,h,.06),t,.012)); A(box((x,y+.1,zc+.05),(w,.055,.06),t,.012))
        A(box((x,y-h/2-.05,zc+.27),(w+.32,.09,.32),t,.03))
    seg(-5.6,5.6,0,.95,ST['wall2'],zc+.17,.06)
    A(box((0,.98,zc+.22),(11.2,.09,.09),ST['trim'],.02)); A(box((0,.08,zc+.22),(11.2,.16,.08),ST['trim'],.02))
    if L==1:   # облупившаяся штукатурка: кирпичи
        for bx,by,n in((-1.6,2.9,4),(1.45,1.45,3),(4.9,3.2,2),(-5.0,1.5,3)):
            for r in range(n):
                for i in range(n-r%2):
                    A(box((bx+i*.3+(r%2)*.15,by-r*.14,zc+.155),(.27,.11,.04),rnd.choice(['b5583f','c4674a','a84d38']),.012,seg=1))
    else:
        x=-5.5
        while x<5.6: A(box((x,.52,zc+.215),(.07,.78,.03),ST['trim'],.01,seg=1)); x+=.55
def wall_side(s):
    X=s*5.55
    def seg(z0,z1,y0,y1,c,x=X,t=.3): A(fx.paint(box((x,(y0+y1)/2,(z0+z1)/2),(t,y1-y0,z1-z0),c,0),fx.tex('plaster',c)))
    seg(-3.4,-1.9,0,3.7,ST['wall']); seg(.1,4.6,0,3.7,ST['wall']); seg(-1.9,.1,0,1.2,ST['wall']); seg(-1.9,.1,2.9,3.7,ST['wall'])
    x=X-s*.17
    for yy in(1.2,2.9): A(box((x,yy,-.9),(.14,.11,2.18),ST['trim'],.025))
    for zz in(-1.9,-.9,.1): A(box((x,2.05,zz),(.11,1.75,.1),ST['trim'],.02))
    seg(-3.4,4.6,0,.95,ST['wall2'],X-s*.18,.05); A(box((X-s*.23,.98,.6),(.09,.09,8),ST['trim'],.02))

def outside():
    A(box((0,-1.35,-12),(40,.2,14),'6fa85a',0))

# ---------- стойка ----------
def counter():
    A(fx.paint(box((0,.96,.08),(6.5,.1,.95),ST['top'],.035),fx.tex('marble',ST['top'],'9a84c0',rough=.3) if L==3 else fx.tex('wood',ST['top'],rough=.45)))
    A(fx.paint(box((0,.46,.06),(6.2,.9,.72),ST['front'],.03),fx.tex('plaster',ST['front'])))
    A(box((0,.05,.1),(6.3,.1,.84),ST['trim'] if L==3 else '4a2f20',.02))
    if L==1:
        x=-3.0
        while x<3.05: A(fx.paint(box((x,.47,.445),(.36,.8,.035),'8d6240',.015,seg=1),fx.tex('wood',rnd.choice(['8d6240','7c5436','9b6e48']),scale=1.6))); x+=.39
        for x in(-2.4,.1,2.3): A(box((x,.55,.47),(.5,.07,.03),'5f4030',.01,rot=(0,0,rnd.uniform(-.25,.25))))
    elif L==2:
        for i in range(-3,4):
            A(box((i*.86,.48,.435),(.7,.62,.04),'37998b',.03)); A(box((i*.86,.48,.455),(.56,.48,.02),'2f8a7d',.02))
        A(box((0,.86,.47),(6.3,.06,.05),'fff1dc',.015))
    else:
        for r in range(5):
            x=-3.0+(r%2)*.11
            while x<3.05: A(cyl((x,.2+r*.165,.425),.1,.04,rnd.choice(['7a3a86','8f4a9c','63307a','a8558f']),seg=6,rot=(math.pi/2,0,0),rough=.3,spec=.4)); x+=.22
        A(box((0,.9,.485),(6.45,.045,.045),'f2c14e',.015,metal=.5,rough=.3))
        A(box((0,.13,.485),(6.3,.035,.035),'ff6fb5',.012,emit=2.5))

def plant(x,y,z,s,hang=False):
    A(cyl((x,y+.14*s,z),.13*s,.28*s,'d9784f',r2=.18*s,seg=16))
    A(cyl((x,y+.29*s,z),.19*s,.045*s,'e8946a',seg=16))
    for i in range(14):
        a=i*2.4; r=.05+.17*rnd.random()
        dy=-rnd.random()*.45 if hang and i>6 else .34+.3*rnd.random()
        A(ball((x+math.cos(a)*r*s,y+dy*s,z+math.sin(a)*r*s*.8),.12*s,rnd.choice(['4f9e46','68b752','3f8a3f']),(1,.45,.7),(rnd.random()-.5,a,rnd.random()-.5),sub=2))
def shelf(x,y,z,w,n):
    A(fx.paint(box((x,y,z),(w,.07,.34),ST['trim'],.02),fx.tex('wood','c99a68' if L>1 else '8a6446',rough=.55)))
    for s in(-1,1): A(box((x+s*(w/2-.14),y-.14,z-.08),(.06,.22,.18),ST['trim'] if L>1 else '6b4a33',.015))
    jars=['jar_A_large','jar_A_medium','jar_B_medium','jar_C_small','jar_C_medium','jar_D_small','jar_B_small','jar_A_small','plate_small','jar_D_medium']
    px=x-w/2+.2
    for i in range(n):
        A(kay(rnd.choice(jars),(px+rnd.uniform(-.04,.04),y+.035,z+.02),rnd.uniform(-.3,.3),.62)); px+=(w-.4)/max(1,n-1)
def table(x,z):
    A(kay('table_round_A_small',(x,0,z),0,.8))
    for s in(-1,1): A(kay('chair_stool',(x+s*.85,0,z+.1),s*.3,1.0))
    A(cyl((x,.85,z),.07,.1,ST['accent'],r2=.09)); A(ball((x,.97,z),.07,'ffd34d',sub=2))
def text3d(s,pos,size,col,emit=0,depth=.035):
    cu=bpy.data.curves.new('f','FONT'); cu.body=s; cu.size=size; cu.align_x='CENTER'; cu.align_y='CENTER'; cu.extrude=depth; cu.bevel_depth=size*.022
    cu.font=bpy.data.fonts.load(ROOT+'/game/ui_font.ttf',check_existing=True)
    o=bpy.data.objects.new('f',cu); bpy.context.scene.collection.objects.link(o)
    me=bpy.data.meshes.new_from_object(o.evaluated_get(bpy.context.evaluated_depsgraph_get())); bpy.data.objects.remove(o)
    me.materials.clear(); me.materials.append(mat(col,emit=emit))
    me.transform(Matrix.Translation(B(pos)) @ Matrix.Rotation(math.pi/2,4,'X'))
    n=bpy.data.objects.new('txt',me); bpy.context.scene.collection.objects.link(n); A(n)
lamps=[]   # (позиция, цвет, мощность-множитель)
def pendant(x,y,z,col,shade):
    A(cyl((x,(y+3.7)/2+.05,z),.012,3.7-y,'2b1a2e',seg=8))
    A(cyl((x,y+.09,z),.26,.2,shade,r2=.07,cap=False)); A(ball((x,y,z),.085,col,emit=6,sub=2)); lamps.append(((x,y-.14,z),col,1.0))
def string_lights(y,z):
    n=26
    pts=[(-5+10*i/n, y-.22*abs(math.sin(i/n*math.pi*4)), z) for i in range(n+1)]
    A(tube(pts,.009,'2b1a2e',res=4))
    cols=['ffd27a','ff8fb0','8fe6ff','b6ff9a']
    for i,p in enumerate(pts[1:-1]): A(ball((p[0],p[1]-.06,p[2]+.01),.048,cols[i%4],emit=4,sub=2))
    for x in(-3.6,-1.2,1.2,3.6): lamps.append(((x,y-.35,z+.1),'ffcf8a',.25))

def build():
    _dst[0]='s'; floor(); wall_back(); wall_side(-1); wall_side(1); outside()
    _dst[0]='p'; counter()
    # кофемашина справа на стойке
    mc=['8f9aa8','e8533f','f2c14e'][L-1]; mx=2.25
    A(box((mx,1.3,-.08),(.86,.58,.46),mc,.09,rough=.35,spec=.5)); A(box((mx,1.64,-.08),(.74,.12,.4),'3b2f45',.04))
    A(box((mx,1.12,.17),(.6,.14,.06),'3b2f45',.02)); A(box((mx,1.03,.2),(.8,.04,.3),'b9c2cf',.012,metal=.6,rough=.3))
    for s in(-1,1): A(cyl((mx+s*.17,1.19,.2),.045,.14,'d6dde8',metal=.8,rough=.25)); A(ball((mx+s*.24,1.44,.165),.05,'ffffff',(1,1,.4)))
    A(ball((mx,1.45,.17),.06,'7ee081',(1,1,.4),emit=1.5))
    if L>1: A(ball((mx-.2,1.76,-.08),.1,'ffffff',(1,.8,1))); A(cyl((mx+.18,1.76,-.08),.09,.15,'ff9d7a',r2=.11))
    # касса / вкусняшки слева
    A(box((-2.55,1.13,-.02),(.6,.24,.42),ST['accent'],.06)); A(box((-2.55,1.33,-.12),(.42,.2,.06),'3b2f45',.02,rot=(-.35,0,0))); A(box((-2.55,1.34,-.082),(.34,.13,.01),'9ff0c8',0,rot=(-.35,0,0),emit=1.2))
    if L>=2:
        A(cyl((-1.5,1.04,-.08),.3,.05,'fff1dc'))
        for i,(dx,dz,c) in enumerate(((-.12,0,'ff8fb0'),(.12,-.04,'ffd34d'),(0,.12,'a9774a'))):
            A(cyl((-1.5+dx,1.11,-.08+dz),.085,.09,'f6e2c0',r2=.095)); A(ball((-1.5+dx,1.17,-.08+dz),.095,c,(1,.6,1),sub=2)); A(ball((-1.5+dx,1.245,-.08+dz),.03,'e8434f',sub=2))
    # задняя стена: полки
    shelf(0,1.55,-3.05,3.1,[5,8,9][L-1]); shelf(0,2.15,-3.05,3.1,[3,7,9][L-1])
    A(kay('fridge_A_decorated' if L>1 else 'fridge_A',(-4.45,0,-2.55),0,.85))
    A(kay('oven' if L>1 else 'crate_buns',(4.5,0,-2.6),0,.8))
    A(kay('kitchencounter_straight_A_decorated' if L>1 else 'kitchencounter_straight_B',(2.55,0,-2.6),0,(.8,.8,.8)))
    A(kay('kitchencounter_straight_decorated' if L>1 else 'kitchencounter_straight_B',(-2.55,0,-2.6),0,(.8,.8,.8)))
    A(kay('crate_tomatoes' if L>1 else 'crate',(.0,0,-2.75),0,.55)); A(kay('crate_cheese' if L>1 else 'crate_potatoes',(-1.15,0,-2.75),0,.55)); A(kay('crate_lettuce',(1.15,0,-2.75),0,.55))
    table(-4.0,1.5)
    # барный стул гостя
    sx,sz=-1.85,1.05
    A(cyl((sx,.52,sz),.34,.1,ST['accent'],bev=.03)); A(cyl((sx,.25,sz),.06,.46,'5f5468',metal=.5,rough=.35)); A(cyl((sx,.03,sz),.28,.05,'5f5468',metal=.5,rough=.35))
    if L>=2: table(4.0,1.5)
    # вывеска
    if L==1:
        A(box((0,2.92,-3.16),(2.1,.55,.06),'c9a06c',.02,rot=(0,0,.03))); text3d('КОФЕ',(0,2.92,-3.1),.36,'5a3626')
        for s in(-1,1): A(ball((s*.95,3.1,-3.11),.035,'555566',sub=2))
    elif L==2:
        A(box((0,2.95,-3.18),(2.7,.62,.08),'2f4a47',.05)); A(box((0,2.95,-3.2),(2.86,.76,.06),'c98a55',.04)); text3d('УСЫ И ЛАПКИ',(0,2.95,-3.11),.29,'fff1dc',.5)
    else:
        text3d('МЯУ-КАФЕ',(0,3.0,-3.14),.5,'ff7fc4',5.0)
        A(tube([(1.75+math.cos(a)*.3,3.0+math.sin(a)*.3,-3.16) for a in [i*.42+1.0 for i in range(11)]],.028,'7ee8ff',emit=5.0))
        lamps.append(((0,2.8,-2.8),'ff7fc4',.7)); lamps.append(((2.0,2.9,-2.85),'7ee8ff',.4))
    # свет и уют
    if L==1: pendant(-.9,2.6,-.3,'ffcf7a','6b5a48'); pendant(3.4,2.4,-1.2,'ffcf7a','6b5a48'); plant(-3.35,1.19,-3.1,.7)
    if L==2:
        for x in(-1.6,1.6): pendant(x,2.85,-.2,'ffc870','e8734f')
        lamps.append(((0,2.9,-.2),'ffc870',.6))
        plant(-5.0,0,-.4,2.0); plant(5.0,0,3.0,1.7); plant(3.35,1.19,-3.1,.8); plant(-3.3,1.19,-3.1,.7); plant(-1.75,2.6,-3.0,.75,True); plant(1.75,2.6,-3.0,.75,True)
        A(box((-1.7,.012,1.6),(2.6,.02,1.5),'d96a5a',.008)); A(box((-1.7,.026,1.6),(2.2,.012,1.15),'f2d5a8',.004))
    if L==3:
        for x in(-2.55,-1.55,1.55,2.55): pendant(x,2.85+(abs(x)<2)*.14,-.15,'ffd68a','f2c14e')
        lamps.append(((0,2.9,-.15),'ffd68a',.6))
        string_lights(3.42,-3.0)
        plant(-5.0,0,-.4,2.4); plant(5.0,0,-.2,2.2); plant(5.0,0,3.0,1.8); plant(3.35,1.19,-3.1,.8); plant(-3.3,1.19,-3.1,.8); plant(-1.75,2.6,-3.0,.8,True); plant(1.75,2.6,-3.0,.8,True); plant(-.05,2.19,-3.0,.45)
        A(cyl((-1.7,.015,1.6),1.35,.025,'7a2f6e',seg=48)); A(cyl((-1.7,.03,1.6),1.05,.012,'f2c14e',seg=48)); A(cyl((-1.7,.04,1.6),.95,.012,'3b2a6e',seg=48))
        for x in(-1.9,1.9):
            A(box((x,2.85,-3.2),(.62,.5,.05),'f2c14e',.02)); A(box((x,2.85,-3.165),(.5,.38,.02),'2b2b55',0)); A(ball((x,2.83,-3.14),.11,'f59a3c',(1,.85,.3)));
            for s in(-1,1): A(cyl((x+s*.07,2.95,-3.13),.045,.09,'f59a3c',r2=.004,scale=(1,1,.4),rot=(0,0,-s*.3)))
    _dst[0]='s'; EX=dict(globals()); EX['city_emit']=CITY_EMIT; room_extra.build(EX); _dst[0]='p'
    ceil=box((0,3.78,.3),(11.6,.12,7.6),'f0e2d0',0); hidden.append(ceil)   # не виден в игре, но свет от него отражается

# ---------- залы на этажах: столики ставит сама игра ----------
def service_bar(col,top):
    A(fx.paint(box((0,.45,-3.0),(2.9,.9,.55),col,.04),fx.tex('plaster',col))); A(fx.paint(box((0,.94,-2.98),(3.1,.09,.68),top,.03),fx.tex('wood',top,rough=.45)))
    for x in(-1.0,0,1.0): A(box((x,.45,-2.715),(.82,.6,.03),ST['trim'],.02)); A(box((x,.45,-2.7),(.68,.46,.02),col,.01))
    A(box((-.95,1.25,-3.02),(.62,.5,.4),'e8533f',.07,rough=.35,spec=.5)); A(box((-.95,1.54,-3.02),(.52,.09,.34),'3b2f45',.03)); A(ball((-.95,1.34,-2.81),.05,'7ee081',(1,1,.4),emit=1.5))
    for s_ in(-1,1): A(cyl((-.95+s_*.13,1.1,-2.77),.035,.11,'d6dde8',metal=.8,rough=.25))
    for i in range(5): A(cyl((.15+i*.2,1.06,-3.05+(i%2)*.14),.065,.12,['ff8fb0','ffd34d','8fd4c8','fff1dc','9a7ae0'][i],r2=.075,bev=.01))
    A(cyl((1.25,1.06,-2.98),.2,.04,'fff1dc'))
    for dx,c in((-.08,'ff8fb0'),(.08,'ffd34d')): A(cyl((1.25+dx,1.13,-2.98),.07,.09,'f6e2c0',r2=.08)); A(ball((1.25+dx,1.2,-2.98),.078,c,(1,.6,1),sub=2))
def house(x,zz,top,w,d):      # дом вдали: тёплые окна сами зажигаются вечером
    c=rnd.choice(['8a6a9a','c98a72','6a86a8','a8667a','d8b48a','5a6a8a','7a9a8a']); base=-6
    A(box((x,(top+base)/2,zz),(w,top-base,d),c,.05,seg=1))
    kind=rnd.randrange(3)
    if kind==0: A(cyl((x,top+.35,zz),w*.72,.7,rnd.choice(['b5583f','5a4a7a','3f6a70']),r2=.02,seg=4,rot=(0,math.pi/4,0)))
    elif kind==1: A(box((x,top+.06,zz),(w+.12,.14,d+.12),'f2d8b0',.02,seg=1)); A(box((x-w*.2,top+.3,zz),(.22,.36,.22),'a85a48',.02,seg=1))
    else: A(box((x,top+.22,zz),(w*.6,.4,d*.6),c,.04,seg=1))
    cols_=max(1,int(w/.42))
    for row in range(int((top+2.0)/.55)):
        for k in range(cols_):
            if rnd.random()<.55: A(box((x-w/2+(k+.5)*w/cols_,top-.45-row*.55,zz+d/2+.01),(.18,.26,.02),'ffd98a',0))
def terrace():
    _dst[0]='s'; floor(); wall_side(-1); wall_side(1)
    A(box((0,-6.1,-10),(60,.2,30),'5a7a4a',0))
    for i in range(9):
        x=-9+i*2.3+rnd.uniform(-.4,.4); house(x,-9+rnd.uniform(-1,1),rnd.uniform(.6,2.4),rnd.uniform(1.1,1.7),1.2)
    for i in range(16):
        x=-8+i*1.05+rnd.uniform(-.3,.3); zz=-5.4+rnd.uniform(-.6,.6); y=rnd.uniform(.2,1.2)
        for k in range(3): A(ball((x+rnd.uniform(-.3,.3),y+rnd.uniform(-.25,.25),zz),rnd.uniform(.35,.55),rnd.choice(['4f9e46','68b752','3f8a3f','7ac060']),sub=2))
        A(cyl((x,y-1.6,zz),.09,2.6,'6b4a33',seg=8))
    for s_ in(-1,1):
        for i in range(4): A(ball((s_*(7.2+rnd.random()),1.2+rnd.random(),-2+i*2.0),1.0,rnd.choice(['4f9e46','68b752','3f8a3f']),sub=2))
    zc=-3.4
    def seg(x0,x1,y0,y1,c,z=zc,t=.3): A(fx.paint(box(((x0+x1)/2,(y0+y1)/2,z),(x1-x0,y1-y0,t),c,0),fx.tex('plaster',c)))
    wins=(-3.6,-1.2,1.2,3.6); w_=1.7
    xs=[-5.6]
    for x in wins: xs+=[x-w_/2,x+w_/2]
    xs.append(5.6)
    for i in range(0,len(xs),2): seg(xs[i],xs[i+1],0,3.7,ST['wall'])
    for x in wins:
        seg(x-w_/2,x+w_/2,0,1.15,ST['wall']); seg(x-w_/2,x+w_/2,2.85,3.7,ST['wall']); t=ST['trim']
        A(box((x,1.15,zc+.19),(w_+.18,.1,.18),t,.025))
        for xx in(x-w_/2,x,x+w_/2): A(box((xx,1.95,zc+.14),(.08 if xx==x else .11,1.62,.09),t,.02))
        A(box((x,2.35,zc+.14),(w_,.06,.07),t,.012))
        A(tube([(x+math.cos(a)*w_/2,2.75+math.sin(a)*.3,zc+.16) for a in [math.pi*i/12 for i in range(13)]],.06,t))
        A(box((x,1.27,zc+.27),(1.2,.16,.2),'a85a3a',.04))
        for k in range(9): A(ball((x-.48+k*.12,1.4+rnd.random()*.05,zc+.28),.075,rnd.choice(['4f9e46','68b752','3f8a3f']),sub=2)); A(ball((x-.45+k*.12,1.47+rnd.random()*.05,zc+.33),.035,rnd.choice(['ff8fb0','ffd34d','ff6a5a','fff1dc']),sub=2))
    seg(-5.6,5.6,0,.75,ST['wall2'],zc+.17,.06); A(box((0,.78,zc+.22),(11.2,.08,.09),ST['trim'],.02))
    _dst[0]='p'; service_bar(ST['front'],ST['top'])
    A(box((0,.45,-2.68),(1.5,.46,.05),'2f4a47',.04)); text3d('ТЕРРАСА',(0,.45,-2.64),.27,'fff1dc',.5)
    plant(-4.9,0,-2.7,2.3); plant(4.9,0,-2.7,2.3); plant(-5.0,0,2.4,1.9); plant(5.0,0,2.4,1.9); plant(-2.4,3.45,-2.9,.9,True); plant(2.4,3.45,-2.9,.9,True)
    A(cyl((0,.012,-.3),1.5,.022,'d96a5a',seg=48)); A(cyl((0,.026,-.3),1.2,.012,'f2d5a8',seg=48)); A(cyl((0,.036,-.3),.8,.01,'3f8f86',seg=48))
    for x in(-2.3,2.3): pendant(x,2.75,-.9,'ffcf7a','e8734f'); pendant(x,2.95,1.2,'ffcf7a','e8734f')
    lamps.append(((0,2.6,-2.6),'ffc870',.6))
    hidden.append(box((0,3.78,.3),(11.6,.12,7.6),'f0e2d0',0))
def rooftop():
    _dst[0]='s'
    z=-3.4
    while z<4.6:
        x=-5.6
        while x<5.5:
            A(box((x+.34,-.06,z+.34),(.66,.12,.66),rnd.choice(ST['floor']),.02,seg=1)); x+=.68
        z+=.68
    A(box((0,-.2,.6),(11.4,.1,8.4),'5a3d2b',0))
    def wall(x,z,w,d):
        A(fx.paint(box((x,.32,z),(w,.64,d),ST['wall'],.02),fx.tex('plaster',ST['wall']))); A(box((x,.69,z),(w+.08,.1,d+.08),ST['trim'],.03))
    wall(0,-3.45,11.4,.3); wall(-5.6,.6,.3,8.2); wall(5.6,.6,.3,8.2)
    A(box((0,-2.2,-3.55),(11.6,4.4,.2),ST['wall2'],.02))
    for x in range(-11,12):      # кованая ограда над парапетом
        A(cyl((x*.48,.95,-3.45),.018,.44,'3b2f45',seg=8)); A(ball((x*.48,1.19,-3.45),.035,'f2c14e',sub=2,metal=.5,rough=.3))
    A(box((0,1.13,-3.45),(10.9,.045,.045),'3b2f45',.01))
    # город вокруг и внизу: тёплые окна сами зажигаются вечером
    for row,(zz,lo,hi,n) in enumerate(((-8,-.9,1.0,13),(-12,.2,2.6,13),(-18,1.0,4.2,14))):
        for i in range(n):
            x=(i-(n-1)/2)*(1.75+row*.45)+rnd.uniform(-.3,.3)
            house(x,zz+rnd.uniform(-.7,.7),rnd.uniform(lo,hi),rnd.uniform(1.1,1.7),1.2)
    for s_ in(-1,1):
        for i in range(4): house(s_*(7.6+rnd.random()*1.5),-4+i*2.6,rnd.uniform(-1.2,1.1),1.6,1.6)
    A(box((0,-6.1,-10),(60,.2,30),'5a6a5a',0))
    _dst[0]='p'; service_bar(ST['front'],ST['top'])
    for x in(-4.6,4.6):
        A(cyl((x,1.55,-2.85),.045,3.1,'6b4a33',seg=10))
    for y_,z_,x0,x1 in((3.0,-2.85,-4.6,4.6),):
        pts=[(x0+(x1-x0)*i/30, y_-.35*abs(math.sin(i/30*math.pi*3)), z_) for i in range(31)]
        A(tube(pts,.009,'2b1a2e',res=4))
        for i,p in enumerate(pts[1:-1]): A(ball((p[0],p[1]-.06,p[2]+.01),.055,['ffd27a','ff8fb0','8fe6ff','b6ff9a'][i%4],emit=4,sub=2))
    for x in(-3.0,0,3.0): lamps.append(((x,2.5,-2.6),'ffcf8a',.55))
    for x in(-4.6,4.6):      # фонарики по бокам
        A(cyl((x,.75,1.7),.035,1.5,'3b2f45',seg=8)); A(ball((x,1.62,1.7),.17,'ffd27a',(1,1.25,1),emit=3.5,sub=3)); A(cyl((x,1.85,1.7),.1,.07,'3b2f45')); lamps.append(((x,1.4,1.6),'ffc870',.8))
    for x,zz,sc in((-5.05,-2.9,1.6),(5.05,-2.9,1.6),(-5.05,-.6,1.4),(5.05,.2,1.5),(-5.05,3.0,1.5),(5.05,3.0,1.3),(-2.1,-3.05,.7),(2.1,-3.05,.7)):
        A(box((x,.14,zz),(.6*sc*.7,.28,.6*sc*.7),'8d6240',.03)); plant(x,.24,zz,sc*.8)
    A(box((0,2.05,-3.3),(2.2,.5,.07),'2b2b55',.05)); text3d('НА КРЫШЕ',(0,2.05,-3.24),.3,'ffd27a',2.5)
    for s_ in(-1,1): A(cyl((s_*.85,1.4,-3.32),.03,1.0,'3b2f45',seg=8))
    A(cyl((0,.012,-.3),1.5,.022,'3b2a6e',seg=48)); A(cyl((0,.026,-.3),1.2,.012,'f2c14e',seg=48)); A(cyl((0,.036,-.3),1.05,.01,'5b35a0',seg=48))

def pine(x,y,z,s):      # ёлка в снегу за стеклом
    A(cyl((x,y+.25*s,z),.09*s,.5*s,'6b4a33',seg=8))
    for i in range(3):
        yy=y+(.7+i*.5)*s; r=(.8-i*.18)*s
        A(cyl((x,yy,z),r,.75*s,'2f6f52',r2=.02,seg=12)); A(cyl((x,yy+.22*s,z),r*.52,.33*s,'f4f9ff',r2=.01,seg=12))
def winter():
    _dst[0]='s'
    for i in range(-8,8):
        for k in range(-5,7):
            A(box((i*.7+.35,-.06,k*.7+.35),(.68,.12,.68),ST['floor'][(i+k)%2],.01,seg=1))
    A(box((0,-.2,.6),(11.4,.1,8.4),'5a3d2b',0))
    A(box((0,-1.2,-10),(40,.2,13),'eef5ff',0))
    for i in range(11):
        x=-10+i*2.0+rnd.uniform(-.5,.5); pine(x,-1.1,-6.6+rnd.uniform(-1.2,.6),rnd.uniform(.8,1.5))
    for i in range(9): A(ball((-9+i*2.3,-1.9+rnd.random()*.5,-10.5),rnd.uniform(1.6,2.4),'e4eefc',(1.4,.8,1),sub=2))
    for i in range(130): A(ball((rnd.uniform(-7,7),rnd.uniform(.3,4.0),rnd.uniform(-7.5,-4.4)),rnd.uniform(.012,.03),'ffffff',emit=.8,sub=1))
    zc=-3.4; t=ST['trim']
    def brick(x0,x1,z,h,d):
        A(fx.paint(box(((x0+x1)/2,h/2,z),(x1-x0,h,d),ST['wall2'],.02),fx.tex('plaster',ST['wall2'])))
        for r in range(int(h/.16)):
            x=x0+(r%2)*.16
            while x<x1-.3: A(box((x+.15,.09+r*.16,z+d/2),(.28,.12,.02),rnd.choice(['b5583f','c4674a','a84d38']),.008,seg=1)); x+=.32
    brick(-5.6,5.6,zc,.8,.3); A(box((0,.84,zc+.06),(11.3,.09,.42),t,.02))
    xs=[-5.5,-3.3,-1.1,1.1,3.3,5.5]
    for x in xs: A(box((x,1.9,zc),(.11,2.2,.16),t,.02))
    for x0,x1 in zip(xs,xs[1:]):
        cx=(x0+x1)/2; r=(x1-x0)/2
        A(tube([(cx-math.cos(math.pi*i/14)*r,2.75+math.sin(math.pi*i/14)*.62,zc) for i in range(15)],.055,t))
        A(box((cx,2.72,zc),(x1-x0,.07,.1),t,.012)); A(box((cx,1.75,zc),(x1-x0,.05,.08),t,.01)); A(box((cx,1.78,zc),(.05,1.9,.07),t,.01))
    A(box((0,3.5,zc),(11.4,.3,.3),t,.03))
    for s_ in(-1,1):
        X=s_*5.55
        A(fx.paint(box((X,.4,.6),(.3,.8,8.2),ST['wall2'],.02),fx.tex('plaster',ST['wall2']))); A(box((X-s_*.04,.84,.6),(.42,.09,8.2),t,.02))
        for z in(-3.3,-1.4,.5,2.4,4.3): A(box((X,2.2,z),(.14,2.8,.11),t,.02))
        for y in(2.3,3.55): A(box((X,y,.6),(.1,.08,8.2),t,.012))
    _dst[0]='p'; service_bar(ST['front'],ST['top'])
    A(box((0,.45,-2.68),(2.0,.46,.05),'f6fbf6',.04)); text3d('ЗИМНИЙ САД',(0,.45,-2.64),.23,'2f6f52',.4)
    for x,zz,sc in((-4.95,-2.75,2.5),(4.95,-2.75,2.2),(-5.0,2.2,2.3),(5.0,2.6,2.4),(-2.35,-3.05,1.1),(2.35,-3.05,1.1),(5.0,.3,1.6)): plant(x,0,zz,sc)
    for x in(-3.3,-1.1,1.1,3.3): plant(x,3.05,-3.15,.9,True)
    # фонтанчик слева
    fx0,fz=-4.2,-1.4
    A(cyl((fx0,.2,fz),.75,.4,'d8cfc0',r2=.82,bev=.04,seg=32)); A(cyl((fx0,.41,fz),.66,.03,'7fd4f0',seg=32,rough=.1,emit=.25))
    A(cyl((fx0,.75,fz),.09,.7,'d8cfc0',bev=.02)); A(cyl((fx0,1.14,fz),.3,.1,'d8cfc0',r2=.4,bev=.02,seg=24)); A(ball((fx0,1.34,fz),.13,'a8e8ff',(1,1.3,1),emit=.6))
    for i in range(10):
        a=i*math.tau/10
        A(tube([(fx0+math.cos(a)*.06,1.38,fz+math.sin(a)*.06),(fx0+math.cos(a)*.3,1.4,fz+math.sin(a)*.3),(fx0+math.cos(a)*.46,.55,fz+math.sin(a)*.46)],.012,'cdf2ff'))
    A(cyl((0,.012,-.3),1.5,.022,'3f8f6a',seg=48)); A(cyl((0,.026,-.3),1.2,.012,'f2e8c8',seg=48)); A(cyl((0,.036,-.3),.8,.01,'ff8fb0',seg=48))
    string_lights(3.3,-3.05)
    for x in(-2.3,2.3): pendant(x,2.75,-.9,'ffcf7a','3f8f6a'); pendant(x,2.95,1.2,'ffcf7a','3f8f6a')
    lamps.append(((0,2.6,-2.6),'ffc870',.6))
    hidden.append(box((0,3.95,.3),(11.6,.12,7.6),'f0e2d0',0))
def jazz():
    _dst[0]='s'
    z=-3.4
    while z<4.6:
        x=-5.6-rnd.random()
        while x<5.6:
            w=rnd.uniform(1.2,2.4); A(fx.paint(box((x+w/2,-.06,z+.2),(w-.02,.12,.38),ST['floor'][0],.01,seg=1),fx.tex('wood',rnd.choice(ST['floor']),rough=.4))); x+=w
        z+=.4
    A(box((0,-.2,.6),(11.4,.1,8.4),'3a2418',0))
    zc=-3.4; t=ST['trim']
    def seg(x0,x1,y0,y1,z=zc): A(fx.paint(box(((x0+x1)/2,(y0+y1)/2,z),(x1-x0,y1-y0,.3),ST['wall'],0),fx.tex('stars',ST['wall'],'ffd76a')))
    wx,wy,wr=-2.6,2.2,1.05      # круглое окно с луной
    seg(-5.6,wx-wr,0,3.7); seg(wx+wr,5.6,0,3.7); seg(wx-wr,wx+wr,0,wy-wr); seg(wx-wr,wx+wr,wy+wr,3.7)
    for i in range(24):          # углы квадрата вокруг круга
        a=(i+.5)*math.tau/24
        for k in range(3):
            r=wr+.08+k*.12
            px,py=wx+math.cos(a)*r,wy+math.sin(a)*r
            if abs(px-wx)<wr and abs(py-wy)<wr: A(box((px,py,zc-.02),(.3,.14,.26),ST['wall'],0,rot=(0,0,a+math.pi/2)))
    A(tube([(wx+math.cos(a)*wr,wy+math.sin(a)*wr,zc+.18) for a in[math.tau*i/32 for i in range(33)]],.09,t))
    A(box((wx,wy,zc+.1),(wr*2,.05,.05),t,.01)); A(box((wx,wy,zc+.1),(.05,wr*2,.05),t,.01))
    A(box((wx,wy,zc-2.2),(5.5,4.5,.1),'121846',0))
    A(ball((wx+.42,wy+.38,zc-1.6),.45,'fff2c0',emit=3.0,sub=3)); A(ball((wx+.6,wy+.5,zc-1.2),.38,'121846',sub=3))
    for i in range(60): A(ball((wx+rnd.uniform(-2.3,2.3),wy+rnd.uniform(-1.7,1.9),zc-2.1),rnd.uniform(.012,.03),'ffffff',emit=3,sub=1))
    for i in range(7):
        w=rnd.uniform(.45,.75); h=rnd.uniform(.6,1.5); x=wx-1.7+i*.55
        A(box((x,wy-1.5+h/2,zc-1.0-(i%2)*.4),(w,h,.3),'232a5a',.02,seg=1))
        for k in range(3):
            if rnd.random()<.7: A(box((x,wy-1.5+.2+k*.3,zc-.83-(i%2)*.4),(.1,.14,.02),'ffd98a',0,emit=2))
    A(box((0,.5,zc+.18),(11.2,1.0,.06),ST['wall2'],0)); A(box((0,1.04,zc+.22),(11.2,.08,.1),t,.02))
    x=-5.4
    while x<5.5: A(box((x,.5,zc+.23),(.05,.86,.03),'3a1a26',.008,seg=1)); x+=.45
    for s_ in(-1,1):
        X=s_*5.55
        A(fx.paint(box((X,1.85,.6),(.3,3.7,8.2),ST['wall'],0),fx.tex('plaster',ST['wall'])))
        A(box((X-s_*.18,.5,.6),(.06,1.0,8.2),ST['wall2'],0)); A(box((X-s_*.22,1.04,.6),(.1,.08,8.2),t,.02))
        for k in range(9):      # бархатные занавеси
            A(tube([(X-s_*(.3+(k%2)*.12),3.55,-3.0+k*.17),(X-s_*(.34+(k%2)*.12),2.0,-3.0+k*.19),(X-s_*(.3+(k%2)*.14),.1,-3.0+k*.17)],.11,'a8243c',taper=(.9,.7,1.1)))
    _dst[0]='p'; service_bar(ST['front'],ST['top'])
    A(box((0,.45,-2.68),(2.3,.46,.05),'2b1a2e',.04)); text3d('ЛУННЫЙ ДЖАЗ',(0,.45,-2.64),.23,'ffd27a',2.5)
    # пианино справа
    px,pz=4.1,-2.45
    A(box((px,.85,pz),(1.7,1.55,.55),'1c1420',.05,rough=.2,spec=.6)); A(box((px,.82,pz+.36),(1.7,.12,.3),'1c1420',.02,rough=.2,spec=.6))
    for i in range(17): A(box((px-.76+i*.095,.9,pz+.42),(.085,.035,.2),'fdf6ea',.004))
    for i in range(16):
        if i%7 not in(2,6): A(box((px-.715+i*.095,.93,pz+.37),(.05,.04,.11),'14101a',.004))
    A(box((px,1.66,pz),(1.8,.08,.62),'2b1f30',.02,rough=.2,spec=.6))
    A(cyl((px-.45,1.85,pz),.09,.3,'ff8fb0',r2=.13,bev=.01))
    for k in range(5): A(ball((px-.45+rnd.uniform(-.1,.1),2.05+rnd.random()*.12,pz+rnd.uniform(-.08,.08)),.07,rnd.choice(['ff5a7a','fff1dc','ffd34d']),sub=2))
    # пластинки и саксофон на стене
    for x,y,c in((1.9,2.55,'e8434f'),(2.65,2.95,'4fb3a5'),(3.4,2.5,'f2c14e'),(4.15,2.95,'b99aff')):
        A(cyl((x,y,zc+.18),.33,.03,'14101a',rot=(math.pi/2,0,0),seg=32,rough=.25,spec=.5)); A(cyl((x,y,zc+.2),.12,.02,c,rot=(math.pi/2,0,0),seg=24)); A(cyl((x,y,zc+.215),.025,.02,'fdf6ea',rot=(math.pi/2,0,0)))
    A(tube([(-4.55,2.55,zc+.24),(-4.55,1.75,zc+.24),(-4.42,1.5,zc+.24),(-4.2,1.5,zc+.24),(-4.08,1.72,zc+.24),(-4.05,1.98,zc+.24)],.085,'e8b23c',taper=(.35,.6,.9,1.0,1.2,1.7)))
    A(tube([(-4.55,2.55,zc+.24),(-4.75,2.66,zc+.24)],.028,'2b1a2e'))
    for k in range(4): A(ball((-4.45,2.3-k*.18,zc+.26),.04,'fff2c0',sub=2))
    text3d('ДЖАЗ',(0,2.9,zc+.2),.55,'ff7fc4',5.0)
    for i,(nx,ny) in enumerate(((-1.15,2.55),(1.2,2.45),(1.0,3.3),(-1.0,3.3))):
        A(ball((nx,ny,zc+.2),.07,'7ee8ff',(1.2,.9,.6),emit=4)); A(tube([(nx+.07,ny,zc+.2),(nx+.07,ny+.3,zc+.2),(nx+.17,ny+.22,zc+.2)],.018,'7ee8ff',emit=4))
    lamps.append(((0,2.8,-2.8),'ff7fc4',.8)); lamps.append(((wx,2.3,-2.8),'8fb8ff',.6))
    for x,zz in((-4.9,1.6),(4.9,1.6)):
        A(cyl((x,.75,zz),.035,1.5,'d9a94e',seg=8,metal=.6,rough=.3)); A(cyl((x,1.62,zz),.3,.3,'f2c14e',r2=.14,cap=False)); A(ball((x,1.54,zz),.11,'ffd68a',emit=4,sub=2)); lamps.append(((x,1.4,zz),'ffc870',.9))
    for x,zz,sc in((-5.0,-2.7,2.0),(2.5,-3.05,.9),(5.0,2.9,1.7),(-5.0,2.9,1.7)): plant(x,0,zz,sc)
    string_lights(3.45,-3.0)
    A(cyl((0,.012,-.3),1.5,.022,'a8243c',seg=48)); A(cyl((0,.026,-.3),1.25,.012,'d9a94e',seg=48)); A(cyl((0,.036,-.3),1.1,.01,'3b2a6e',seg=48))
    for x in(-2.3,2.3): pendant(x,2.85,-.9,'ffd68a','a8243c'); pendant(x,3.0,1.2,'ffd68a','a8243c')
    hidden.append(box((0,3.95,.3),(11.6,.12,7.6),'3a2a4a',0))

def palm(x,y,z,s,lean):
    pts=[(x+lean*s*(t*t)*.9, y+t*2.2*s, z) for t in (0,.25,.5,.75,1)]
    A(tube(pts,.11*s,'8a5a34',taper=(1.25,1.1,1.0,.9,.8)))
    cx,cy=pts[-1][0],pts[-1][1]
    for i in range(7):
        a=i*math.tau/7+x
        A(tube([(cx,cy,z),(cx+math.cos(a)*.5*s,cy+.2*s,z+math.sin(a)*.35*s),(cx+math.cos(a)*1.0*s,cy-.2*s,z+math.sin(a)*.65*s)],.09*s,['3f9a44','5cb84e','2f8a3a'][i%3],taper=(.9,1.3,.15)))
    for k in range(3): A(ball((cx+(k-1)*.12*s,cy-.12*s,z+.1),.1*s,'8a5a2a',sub=2))
def beach():
    _dst[0]='s'
    z=-3.4
    while z<4.6:
        x=-5.6-rnd.random()
        while x<5.6:
            w=rnd.uniform(1.3,2.6); A(fx.paint(box((x+w/2,-.06,z+.2),(w-.025,.12,.375),ST['floor'][0],.012,seg=1),fx.tex('wood',rnd.choice(ST['floor']),rough=.6))); x+=w
        z+=.4
    A(box((0,-.2,.6),(11.4,.1,8.4),'8a6a44',0))
    # море, песок, остров и кораблик
    A(box((0,-1.5,-13),(60,.2,20),'2f9ed0',0,rough=.25))
    A(box((0,-1.2,-4.6),(30,.5,2.2),'f2d89a',0))
    for i in range(60): A(box((rnd.uniform(-14,14),-1.38,rnd.uniform(-18,-6)),(rnd.uniform(.3,.9),.03,.07),'cdf2ff',0,emit=.3,seg=1))
    A(ball((-5.5,-1.6,-12),2.2,'f2d89a',(1.3,.5,1),sub=3)); palm(-5.9,-.7,-11.5,1.1,.5); palm(-4.7,-.8,-11.8,.8,-.5)
    A(box((3.6,-1.15,-9),(1.5,.3,.5),'e8533f',.12)); A(cyl((3.6,-.2,-9),.03,1.7,'fff1dc',seg=8))
    A(cyl((3.95,-.05,-9),.55,1.3,'ffffff',r2=.02,seg=3,scale=(1,1,.08))); A(cyl((3.28,-.25,-9),.4,.95,'ffd34d',r2=.02,seg=3,scale=(1,1,.08)))
    A(ball((6.5,2.6,-17),1.1,'ffe27a',emit=2.2,sub=3))
    def rail(x,z,w,d):
        n=int(max(w,d)/.55)
        for i in range(n+1):
            t_=i/n-.5
            A(cyl((x+(t_*w if w>d else 0),.36,z+(t_*d if d>w else 0)),.045,.72,'c98a55',bev=.008,seg=10))
        A(box((x,.75,z),(w+.1 if w>d else .12,.09,d+.1 if d>w else .12),ST['trim'],.03))
    rail(0,-3.45,11.2,.1); rail(-5.55,.6,.1,8.0); rail(5.55,.6,.1,8.0)
    _dst[0]='p'; service_bar(ST['front'],ST['top'])
    A(box((0,.45,-2.68),(1.5,.46,.05),'fff1dc',.04)); text3d('ПЛЯЖ',(0,.45,-2.64),.3,'2f8a9a',.5)
    for x in(-1.65,1.65): A(cyl((x,1.35,-3.0),.055,2.7,'8a5a34',seg=10))
    A(box((0,2.68,-3.0),(3.7,.09,.75),'c9a04a',.02))
    for i in range(46):
        x=-1.85+i*.082
        A(box((x,2.5+rnd.uniform(-.04,.03),-2.63+(i%2)*.03),(.07,.34,.03),rnd.choice(['d8ae54','e8c46a','c29640']),.006,rot=(0,0,rnd.uniform(-.1,.1)),seg=1))
    A(cyl((0,2.98,-3.0),2.0,.55,'d8ae54',r2=.2,seg=8,scale=(1,.4,1)))
    palm(-4.8,0,-2.8,1.25,.45); palm(4.8,0,-2.8,1.15,-.45); palm(-5.0,0,2.7,.95,.3); palm(5.0,0,2.7,1.0,-.3)
    for x,zz,c in((-3.0,-3.2,'ff8fb0'),(3.0,-3.2,'ffd34d')):
        A(cyl((x,.2,zz),.22,.4,'d9784f',r2=.27,seg=16))
        for k in range(14): A(ball((x+rnd.uniform(-.25,.25),.5+rnd.random()*.3,zz+rnd.uniform(-.12,.12)),.11,rnd.choice(['4f9e46','68b752']),(1,.6,1),sub=2))
        for k in range(6): A(ball((x+rnd.uniform(-.25,.25),.7+rnd.random()*.2,zz+.15),.07,c,sub=2))
    A(cyl((0,.012,-.3),1.5,.022,'ff6a5a',seg=48)); A(cyl((0,.026,-.3),1.2,.012,'fff1dc',seg=48)); A(cyl((0,.036,-.3),.8,.01,'2fa8b8',seg=48))
    string_lights(2.35,-2.55)
    for x in(-3.4,3.4):      # факелы
        A(cyl((x,.8,-2.95),.04,1.6,'6b4a33',seg=8)); A(cyl((x,1.65,-2.95),.1,.16,'8a5a34',r2=.14)); A(ball((x,1.86,-2.95),.1,'ffb040',(1,1.7,1),emit=4,sub=2)); lamps.append(((x,1.9,-2.7),'ffb060',.8))
    lamps.append(((0,2.2,-2.4),'ffc870',.6))
    hidden.append(box((0,4.6,.3),(11.6,.12,7.6),'f0e2d0',0)); hidden[-1].hide_render=True
def space():
    _dst[0]='s'
    for i in range(-6,6):
        for k in range(-4,6):
            A(box((i*.95+.475,-.06,k*.95+.2),(.92,.12,.92),ST['floor'][(i+k)%2],.015,seg=1,metal=.35,rough=.35))
    A(box((0,-.2,.6),(11.4,.1,8.4),'1a1f33',0))
    for x in(-2.85,2.85): A(box((x,.006,.6),(.07,.012,8.0),'7ee8ff',0,emit=2.2))
    zc=-3.4; t=ST['trim']
    holes=((-3.4,2.15,.95),(0,2.3,1.15),(3.4,2.15,.95))
    step=.2
    ix=-5.6
    while ix<5.6:              # стена клетками, в круглых окнах — пусто
        iy=0.0
        while iy<3.7:
            cx,cy=ix+step/2,iy+step/2
            if not any((cx-hx_)**2+(cy-hy)**2<(r-.02)**2 for hx_,hy,r in holes): A(box((cx,cy,zc),(step,step,.3),ST['wall'],0,seg=1))
            iy+=step
        ix+=step
    for hx_,hy,r in holes:
        A(tube([(hx_+math.cos(a)*(r+.04),hy+math.sin(a)*(r+.04),zc+.17) for a in[math.tau*i/40 for i in range(41)]],.12,'c8d4f0'))
        A(tube([(hx_+math.cos(a)*(r+.17),hy+math.sin(a)*(r+.17),zc+.17) for a in[math.tau*i/40 for i in range(41)]],.02,'7ee8ff',emit=3))
        for i in range(10):
            a=i*math.tau/10; A(ball((hx_+math.cos(a)*(r+.04),hy+math.sin(a)*(r+.04),zc+.29),.035,'5a6488',sub=2))
    A(box((0,2.0,zc-3.0),(14,7,.1),'0b0e26',0))
    for i in range(260): A(ball((rnd.uniform(-6.5,6.5),rnd.uniform(.2,4.6),zc-2.9),rnd.uniform(.008,.028),rnd.choice(['ffffff','ffffff','bfe0ff','ffe0b0']),emit=3,sub=1))
    A(ball((-3.6,2.3,zc-1.7),.6,'e8904a',emit=.25,sub=4)); A(tube([(-3.6+math.cos(a)*.95,2.3+math.sin(a)*.22,zc-1.7+math.sin(a)*.3) for a in[math.tau*i/40 for i in range(41)]],.045,'f2d8a0',emit=.5))
    A(ball((.45,1.95,zc-1.8),.75,'3a8ae0',emit=.2,sub=4))
    for k in range(9): A(ball((.45+rnd.uniform(-.5,.4),1.95+rnd.uniform(-.45,.45),zc-1.12),rnd.uniform(.1,.22),'58c070',(1.3,.8,.3),emit=.2,sub=2))
    A(ball((3.7,2.5,zc-1.6),.34,'e8e4f8',emit=.5,sub=3))
    A(box((0,.45,zc+.18),(11.2,.9,.06),ST['wall2'],0)); A(box((0,.94,zc+.22),(11.2,.07,.1),t,.02,emit=1.2))
    for s_ in(-1,1):
        X=s_*5.55
        A(box((X,1.85,.6),(.3,3.7,8.2),ST['wall'],0))
        A(box((X-s_*.18,.45,.6),(.06,.9,8.2),ST['wall2'],0)); A(box((X-s_*.22,.94,.6),(.08,.06,8.2),t,.015,emit=1.2))
        for z in(-2.2,.2,2.6):
            A(box((X-s_*.19,2.1,z),(.08,1.1,1.5),'1a2038',.02))
            for k in range(18): A(box((X-s_*.245,1.7+(k//6)*.32,z-.55+(k%6)*.22),(.02,.1,.13),rnd.choice(['7ee8ff','ff6fb5','ffd34d','7ee081','3c466e']),0,emit=1.6,seg=1))
    _dst[0]='p'; service_bar(ST['front'],ST['top'])
    A(box((0,.45,-2.68),(2.0,.46,.05),'14182e',.04)); text3d('КОСМОС',(0,.45,-2.64),.27,'7ee8ff',2.8)
    A(box((0,.93,-2.7),(3.1,.035,.035),'ff6fb5',.01,emit=3))
    for x in(-1.7,1.7):
        A(cyl((x,.2,-3.05),.2,.4,'c8d4f0',r2=.26,seg=16,metal=.5,rough=.3))
        for k in range(5): A(tube([(x,.4,-3.05),(x+(k-2)*.12,.85+rnd.random()*.3,-3.05+rnd.uniform(-.1,.1)),(x+(k-2)*.22,1.0+rnd.random()*.5,-3.05)],.035,'58e0b0',taper=(1,.9,.5),emit=.5))
        A(ball((x,1.55,-3.05),.09,'ff8fd0',emit=2,sub=2))
    A(cyl((0,.012,-.3),1.5,.022,'7ee8ff',seg=48,emit=.6)); A(cyl((0,.026,-.3),1.42,.012,'2c3454',seg=48)); A(cyl((0,.036,-.3),.85,.01,'4a3a8a',seg=48)); A(cyl((0,.045,-.3),.35,.008,'ff6fb5',seg=48,emit=.5))
    for x in(-2.3,2.3): pendant(x,2.85,-.9,'a8f0ff','c8d4f0'); pendant(x,3.0,1.2,'a8f0ff','c8d4f0')
    lamps.append(((0,3.0,-2.6),'9fd8ff',.9)); lamps.append(((-4.6,1.8,.2),'ff8fd0',.6)); lamps.append(((4.6,1.8,.2),'7ee8ff',.6))
    hidden.append(box((0,3.95,.3),(11.6,.12,7.6),'20263e',0))

# ---------- развёртка ----------
def prepare(objs,name):
    o=join(objs,name); me=o.data
    bm=bmesh.new(); bm.from_mesh(me)
    bm.normal_update()
    dead=[f for f in bm.faces if f.normal.z<-.8 or f.normal.y>.8]     # вниз и от камеры — не видно
    bmesh.ops.delete(bm,geom=dead,context='FACES')
    bm.to_mesh(me); bm.free()
    # материалы KayKit читают свою старую развёртку, новую — только запекание
    uv0=me.uv_layers[0].name if me.uv_layers else None
    for m in me.materials:
        nt=m.node_tree
        for n in list(nt.nodes):
            if n.type=='TEX_IMAGE' and uv0:
                u=nt.nodes.new('ShaderNodeUVMap'); u.uv_map=uv0; nt.links.new(u.outputs[0],n.inputs['Vector'])
    lm=me.uv_layers.new(name='lm'); me.uv_layers.active=lm
    bpy.ops.object.select_all(action='DESELECT'); o.select_set(True); bpy.context.view_layer.objects.active=o
    bpy.ops.object.mode_set(mode='EDIT'); bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.uv.smart_project(angle_limit=math.radians(66), island_margin=.0, area_weight=0.0, correct_aspect=True)
    bpy.ops.uv.select_all(action='SELECT')
    bpy.ops.uv.pack_islands(rotate=True, margin_method='FRACTION', margin=1.6/1024)
    bpy.ops.object.mode_set(mode='OBJECT')
    print(name,'граней',len(me.polygons))
    return o

# ---------- свет по времени суток ----------
PH={ # солнце: направление НА солнце, цвет, сила; небо; заполнение спереди; лампы, Вт; экспозиция
 'morning':dict(sun=((-.62,.45,-.64),'ffd2a0',4.6), sky=('b8d4ff',1.0), fill=('ffe6d8',70), lamp=5, exp=1.05),
 'day':    dict(sun=((-.38,.8,-.46),'fff5e4',5.0), sky=('bfe0ff',1.6), fill=('f2f6ff',95), lamp=2, exp=1.0),
 'sunset': dict(sun=((-.74,.27,-.62),'ff8a3c',8.0), sky=('ff8f8a',.8), fill=('b488e0',50), lamp=18, exp=1.05),
 'evening':dict(sun=((.45,.55,-.7),'6f8dff',1.0), sky=('28306e',.6), fill=('6a6ad8',24), lamp=42, exp=1.12)}
lights=[]
def set_light(ph):
    p=PH[ph]; sc=bpy.context.scene
    for m in bpy.data.materials:      # окна домов горят по-настоящему только вечером и на закате
        b=m.node_tree.nodes.get('Principled BSDF') if m.node_tree else None
        if b and m.name.startswith('mffd98a'): b.inputs['Emission Strength'].default_value={'morning':.15,'day':0,'sunset':.9,'evening':2.6}[ph]
    for o in lights: bpy.data.objects.remove(o)
    lights.clear()
    def add(kind,pos,col,energy,**kw):
        l=bpy.data.lights.new('l',kind); l.color=lin(hexc(col))[:3]; l.energy=energy
        for k,v in kw.items(): setattr(l,k,v)
        o=bpy.data.objects.new('l',l); sc.collection.objects.link(o); o.location=B(pos); lights.append(o); return o
    d,c,e=p['sun']; s=add('SUN',(0,6,0),c,e,angle=math.radians(2.0)); s.rotation_euler=B(d).normalized().to_track_quat('Z','Y').to_euler()
    f=add('AREA',(.6,2.9,4.6),p['fill'][0],p['fill'][1],size=5.0); f.rotation_euler=B((-.1,.4,1)).normalized().to_track_quat('Z','Y').to_euler()
    for pos,col,k in lamps: add('POINT',pos,col,p['lamp']*k,shadow_soft_size=.09)
    w=sc.world; bg=w.node_tree.nodes['Background']; bg.inputs[0].default_value=lin(hexc(p['sky'][0])); bg.inputs[1].default_value=p['sky'][1]

def denoise(rgb):
    sc=bpy.context.scene; h,w,_=rgb.shape
    im=bpy.data.images.new('dn_in',w,h,float_buffer=True,alpha=True)
    im.pixels.foreach_set(np.dstack([rgb,np.ones((h,w),np.float32)]).ravel())
    ng=bpy.data.node_groups.new('c','CompositorNodeTree'); sc.compositing_node_group=ng
    ng.interface.new_socket(name='Image',in_out='OUTPUT',socket_type='NodeSocketColor')
    a=ng.nodes.new('CompositorNodeImage'); a.image=im; d=ng.nodes.new('CompositorNodeDenoise'); o=ng.nodes.new('NodeGroupOutput')
    ng.links.new(a.outputs['Image'],d.inputs['Image']); ng.links.new(d.outputs['Image'],o.inputs['Image'])
    r=sc.render; r.resolution_x=w; r.resolution_y=h; r.image_settings.file_format='OPEN_EXR'; r.image_settings.color_depth='32'
    r.filepath=S+f'/dn{L}.exr'; bpy.ops.render.render(write_still=True)
    e=bpy.data.images.load(r.filepath); buf=np.empty(w*h*4,np.float32); e.pixels.foreach_get(buf)
    bpy.data.images.remove(e); bpy.data.images.remove(im); sc.compositing_node_group=None; bpy.data.node_groups.remove(ng)
    return buf.reshape(h,w,4)[...,:3]

def develop(c,exp):
    c=np.maximum(c*exp,0)
    k=.78; c=np.where(c<k,c,k+(1-k)*(1-np.exp(-(c-k)/(1-k)*.8)))          # мягкое плечо: окна и лампы не выгорают
    y=c@np.array([.2126,.7152,.0722],np.float32); c=np.clip(y[...,None]+(c-y[...,None])*1.1,0,1)
    s=np.where(c<=.0031308,c*12.92,1.055*np.power(c,1/2.4)-.055)
    s=s+(np.random.default_rng(1).random(s.shape[:2])[...,None]-.5)/255
    return Image.fromarray((np.clip(s,0,1)*255+.5).astype(np.uint8)[::-1])

CITY_EMIT=1.0
if L==4: terrace()
elif L==5: rooftop()
elif L==6: winter()
elif L==7: jazz()
elif L==8: beach()
elif L==9: space()
else: build()
atl={'shell':prepare(shell,'shell'),'props':prepare(props,'props')}
sc=bpy.context.scene; sc.render.engine='CYCLES'; sc.cycles.samples=SPP; sc.render.threads_mode='FIXED'; sc.render.threads=3; sc.cycles.max_bounces=5; sc.cycles.diffuse_bounces=4
sc.cycles.sample_clamp_indirect=6; sc.view_settings.view_transform='Standard'
w=bpy.data.worlds.new('w'); sc.world=w; w.use_nodes=True
cam=bpy.data.cameras.new('c'); co=bpy.data.objects.new('c',cam); sc.collection.objects.link(co); sc.camera=co
os.makedirs(OUT,exist_ok=True)
if os.environ.get('PREVIEW'):      # быстрый взгляд на зал с игровой камеры, без запекания
    set_light(PHASES[0]); cam.sensor_fit='VERTICAL'; cam.angle_y=math.radians(41)
    co.location=B((0,4.3,7.6)); co.rotation_euler=(B((0,4.3,7.6))-B((0,.55,-.8))).to_track_quat('Z','Y').to_euler()
    for o in hidden: o.hide_render=True
    r=sc.render; r.resolution_x=960; r.resolution_y=540; sc.cycles.samples=SPP; r.filepath=OUT+f'/preview{L}.png'; bpy.ops.render.render(write_still=True); sys.exit(0)
for ph in PHASES:
    set_light(ph)
    for name,o in atl.items():
        t0=time.time()
        img=bpy.data.images.new('bake',SIZE,SIZE,float_buffer=True,alpha=True)
        for m in o.data.materials:
            nt=m.node_tree; n=nt.nodes.get('BAKE') or nt.nodes.new('ShaderNodeTexImage'); n.name='BAKE'; n.image=img; nt.nodes.active=n
        bpy.ops.object.select_all(action='DESELECT'); o.select_set(True); bpy.context.view_layer.objects.active=o
        bpy.ops.object.bake(type='COMBINED', margin=6, use_clear=True, uv_layer='lm')
        buf=np.empty(SIZE*SIZE*4,np.float32); img.pixels.foreach_get(buf); bpy.data.images.remove(img)
        rgb=buf.reshape(SIZE,SIZE,4)[...,:3].astype(np.float32)
        try: rgb=denoise(rgb)
        except Exception as ex: print('без шумоподавления:',ex)
        develop(rgb,PH[ph]['exp']).save(f'{OUT}/l{L}_{ph}_{name}.jpg',quality=91,subsampling=0)
        print(f'готово уровень {L} {ph} {name} за {time.time()-t0:.0f} с',flush=True)
# модели: только геометрия и новая развёртка
white=mat('ffffff')
for name,o in atl.items():
    me=o.data
    while len(me.uv_layers)>1: me.uv_layers.remove(next(u for u in me.uv_layers if u.name!='lm'))
    me.materials.clear(); me.materials.append(white)
    for p in me.polygons: p.material_index=0
    bpy.ops.object.select_all(action='DESELECT'); o.select_set(True)
    bpy.ops.export_scene.gltf(filepath=f'{OUT}/l{L}_{name}.glb', export_format='GLB', use_selection=True, export_yup=True, export_animations=False, export_normals=True)
print('УРОВЕНЬ',L,'ГОТОВ')
