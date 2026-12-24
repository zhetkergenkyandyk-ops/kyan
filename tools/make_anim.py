# Анимации солдат: захваты движений Rocketbox + своя анимация (хват оружия через IK, падения, ранения, ползание, плен). Результат — pickle.
import bpy,sys,math,pickle,os
from mathutils import Vector as V, Matrix as M, Quaternion as Q
R='/home/user/microsoft/microsoft-rocketbox/Assets/'; OUT=sys.argv[-1]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=R+'Avatars/Professions/Military_Male_03/Export/Military_Male_03.fbx')
arm=[o for o in bpy.context.scene.objects if o.type=='ARMATURE'][0]; W=arm.matrix_world.copy()
bones=[b.name for b in arm.data.bones]; par={b.name:(b.parent.name if b.parent else None) for b in arm.data.bones}
rest={b.name:W@b.matrix_local for b in arm.data.bones}      # мировые матрицы покоя (масштаб .01 внутри)
B='Bip01 '; F=V((0,-1,0)); U=V((0,0,1)); Rt=V((-1,0,0))          # персонаж смотрит на −Y; право — −X
def axisang(a,t): return M.Rotation(t,4,a)
def kids(n): return [c for c in bones if par[c]==n]
KID={n:kids(n) for n in bones}
LHP=(-.040,.185,-.034)
class Pose:
    def __init__(s,m=None): s.m={k:v.copy() for k,v in (m or rest).items()}; s.wpn=None
    def pos(s,n): return s.m[B+n].translation.copy()
    def rot(s,n,rm):   # повернуть кость с детьми вокруг её начала (мировая матрица поворота)
        n=n if n in s.m else B+n; p=s.m[n].translation.copy(); T=M.Translation(p)@rm.to_4x4()@M.Translation(-p); s._ap(n,T)
    def _ap(s,n,T):
        s.m[n]=T@s.m[n]
        for c in KID[n]: s._ap(c,T)
    def all(s,T): 
        s._ap(B+'Pelvis',T)
        if s.wpn is not None: s.wpn=T@s.wpn
    def aim(s,n,child,d):   # направить кость к ребёнку вдоль d
        a=(s.pos(child)-s.pos(n)).normalized(); s.rot(n,a.rotation_difference(V(d).normalized()).to_matrix())
    def ik(s,side,wrist,hand_dir,palm,pole):
        up,fo,ha=side+' UpperArm',side+' Forearm',side+' Hand'; a=s.pos(up); L1=(s.pos(fo)-a).length; L2=(s.pos(ha)-s.pos(fo)).length
        d=wrist-a; D=min(max(d.length,.05),(L1+L2)*.995); d=d.normalized(); c=(L1*L1+D*D-L2*L2)/(2*L1*D); c=max(-1,min(1,c)); pl=(pole-d*pole.dot(d)).normalized()
        el=a+d*(L1*c)+pl*(L1*math.sqrt(max(0,1-c*c))); s.aim(up,fo,el-a); s.aim(fo,ha,a+d*D-s.pos(fo)); s.hand(side,hand_dir,palm)
    def frame(s,side):   # оси кисти: вдоль пальцев и нормаль ладони
        h=s.pos(side+' Hand'); f=(s.pos(side+' Finger2')-h).normalized(); ac=(s.pos(side+' Finger4')-s.pos(side+' Finger1')).normalized()
        n=f.cross(ac).normalized(); 
        if side=='L': n=-n
        return f,n     # n — наружу из ладони (проверено по покою)
    def hand(s,side,d,palm):
        d=V(d).normalized(); p=V(palm); p=(p-d*p.dot(d)).normalized(); f,n=s.frame(side); n=(n-f*n.dot(f)).normalized()
        A=M((f,n,f.cross(n))).transposed(); T=M((d,p,d.cross(p))).transposed(); s.rot(side+' Hand',T@A.inverted())
    def curl(s,side,a,thumb=.5,idx=None):
        f,n=s.frame(side); ax=f.cross(n)
        for i in range(1,5):
            k=a if not(i==1 and idx is not None) else idx
            for suf,mul in (('',.75),('1',1.0),('2',.75)):
                nm=B+side+' Finger%d%s'%(i,suf)
                if nm in s.m: s.rot(nm,M.Rotation(k*mul,3,ax))
        for suf,mul in (('',.45),('1',.7),('2',.6)):
            nm=B+side+' Finger0'+suf
            if nm in s.m: s.rot(nm,M.Rotation(thumb*mul,3,(n*.55+f.cross(n)*.8).normalized()))
    # ---- оружие: система координат автомата — вперёд +Y, вверх +Z (как в make_ak.py)
    def weapon(s,o,fw,up=U):
        fw=V(fw).normalized(); x=fw.cross(V(up)).normalized(); u=x.cross(fw); s.wpn=M.LocRotScale(V(o),M((x,fw,u)).transposed(),None)
    def grip(s,trig=.35,lh=True,rh=True):
        w=s.wpn; r=w.to_3x3(); d=lambda v:(r@V(v)).normalized()
        if rh: s.ik('R',w@V((.030,-.118,-.028)),d((-.06,1,-.12)),d((-1,-.08,.05)),V((0,0,-1))+Rt*.55); s.curl('R',1.05,.55,trig)
        if lh: s.ik('L',w@V(LHP),d((.30,1,.10)),d((.25,-.05,1)),V((0,0,-1))-Rt*.25); s.curl('L',.80,.55)
def sample(name,step=2,maxf=None,start=1,end=None):
    n0=set(bpy.data.objects); a0=set(bpy.data.actions); d='static' if os.path.exists(R+f'Animations/all_animations_max_motextr_static/m_{name}.max.fbx') else 'xy'
    bpy.ops.import_scene.fbx(filepath=R+f'Animations/all_animations_max_motextr_{d}/m_{name}.max.fbx'); new=[o for o in bpy.data.objects if o not in n0]
    a=[o for o in new if o.type=='ARMATURE'][0]; act=a.animation_data.action; e=int(min(act.frame_range[1],end or 1e9)); e=min(e,start+(maxf or 10**6)*step); out=[]; sc=bpy.context.scene
    for f in range(start,e+1,step):
        sc.frame_set(f); mw=a.matrix_world.copy(); m={}
        for n in bones:
            pb=a.pose.bones.get(n); m[n]=mw@pb.matrix if pb else None
        for n in bones:
            if m[n] is None: m[n]=m[par[n]]@(rest[par[n]].inverted()@rest[n])
        # длины костей — нашего персонажа: переносим только повороты
        q={}
        for n in bones:
            p=par[n]
            if p is None: q[n]=m[n]
            else: loc=(rest[p].inverted()@rest[n]).translation; t=q[p]@loc; q[n]=M.LocRotScale(t,m[n].to_quaternion(),m[n].to_scale())
        out.append(Pose(q))
    for o in new: bpy.data.objects.remove(o)
    for x in set(bpy.data.actions)-a0: bpy.data.actions.remove(x)
    a,b=out[0].pos('Pelvis'),out[-1].pos('Pelvis')      # убрать поступательное движение
    for i,p in enumerate(out):
        k=i/max(1,len(out)-1); t=a+(b-a)*k if d=='xy' else out[0].pos('Pelvis'); 
        c=p.pos('Pelvis') if d!='xy' else None
        p.all(M.Translation((-t.x,-t.y,0))); 
    # лицом на −Y: повернуть по среднему направлению таза
    return out
def facing(ps):
    v=V((0,0,0)); 
    for p in ps: a=(p.pos('R Thigh')-p.pos('L Thigh')); v+=a
    v.z=0; ang=math.atan2(v.y,v.x)-math.atan2(0,-1); r=M.Rotation(-ang,4,'Z')
    for p in ps: p.all(r)
    return ps
def loopfix(ps,n=8):   # бесшовный цикл
    n=min(n,len(ps)//3); core=ps[:-n]; tail=ps[-n:]
    for i in range(n): core[i]=blend(tail[i],core[i],(i+1)/(n+1))
    return core
def blend(a,b,k):
    p=Pose()
    for n in bones: la,qa,sa=a.m[n].decompose(); lb,qb,sb=b.m[n].decompose(); p.m[n]=M.LocRotScale(la.lerp(lb,k),qa.slerp(qb,k),sa)
    if a.wpn is not None and b.wpn is not None: la,qa,_=a.wpn.decompose(); lb,qb,_=b.wpn.decompose(); p.wpn=M.LocRotScale(la.lerp(lb,k),qa.slerp(qb,k),None)
    else: p.wpn=(b.wpn if b.wpn is not None else a.wpn)
    return p
def fix(p):   # восстановить длины после смешивания
    for n in bones:
        q=par[n]
        if q: loc=(rest[q].inverted()@rest[n]).translation; p.m[n].translation=p.m[q]@loc
    return p
def ease(k): return k*k*(3-2*k)
def seq(keys,fps=15,noise=0):
    """Ключевые позы: [(время, поза, плавность)…] → кадры."""
    out=[]; T=keys[-1][0]; n=int(T*fps)
    for i in range(n+1):
        t=i/fps
        for (ta,a,_),(tb,b,e) in zip(keys,keys[1:]):
            if t<=tb+1e-6: k=(t-ta)/max(tb-ta,1e-6); k=ease(k) if e=='s' else k*k if e=='a' else 1-(1-k)**2 if e=='d' else k; out.append(fix(blend(a,b,k))); break
    return out
def look(p,yaw=0,pitch=0,roll=0): p.rot('Neck',M.Rotation(pitch*.4,3,Rt)@M.Rotation(yaw*.4,3,U)); p.rot('Head',M.Rotation(pitch*.6,3,Rt)@M.Rotation(yaw*.6,3,U)@M.Rotation(roll,3,F)); return p
def aimp(p,z=1.485,pit=0,trig=.45,lean=.10,side=.095,fwd=.30):
    p.rot('Spine1',M.Rotation(-lean,3,Rt)@M.Rotation(.20,3,U)); p.rot('L Clavicle',M.Rotation(-.25,3,U)); c=p.pos('Spine2'); base=V((c.x,c.y,0))
    h=p.pos('Neck').z-1.52; o=base+Rt*side+F*fwd+V((0,0,z+h)); p.weapon(o,F*math.cos(pit)+U*math.sin(pit),U+Rt*.10); look(p,.05,-.10,-.20); p.grip(trig); return p
def low(p,k=1.,ph=0):
    p.rot('Spine1',M.Rotation(-.06,3,Rt)); c=p.pos('Spine2'); r=(p.pos('R UpperArm')-p.pos('L UpperArm')); r.z=0; r=r.normalized(); f=U.cross(r).normalized()   # оси груди
    if f.dot(F)<0: f=-f
    o=c+r*.105+f*.255+V((0,0,-.27)); p.weapon(o,f*.62-r*.42-U*.66,U*.8+f*.6); p.grip(.05); return p
def slung(p):
    c=p.pos('Spine2'); r=(p.pos('R UpperArm')-p.pos('L UpperArm')).normalized(); u=(p.pos('Neck')-p.pos('Spine1')).normalized(); b=r.cross(u).normalized()
    if b.dot(p.pos('Head')-p.pos('Neck'))>0 and False: b=-b
    fr=(p.pos('L Finger0') if 0 else c); f=(p.m[B+'MNose'].translation-p.m[B+'Head'].translation); f=(f-u*f.dot(u)).normalized(); b=-f if b.dot(f)>0 else b
    p.weapon(c+b*.215-u*.10+r*.02,(-u*.92-r*.38),b); return p
def body(rt,rx=0,ry=0,rz=0,dirs={},spine=(0,0),head=(0,0,0),arms={},hands={},cl=.45):
    """Поза с нуля: корень, наклоны тела (вокруг осей мира, сначала rx — вокруг правой оси), направления конечностей в осях тела (право, вперёд, вверх)."""
    p=Pose(); 
    L=lambda d:Rt*d[0]+F*d[1]+U*d[2]
    if spine[0] or spine[1]:
        for s_ in ('Spine','Spine1','Spine2'): p.rot(s_,M.Rotation(-spine[0]/3,3,Rt)@M.Rotation(spine[1]/3,3,F))
        for sd in 'LR': pass
    for k,d in dirs.items():
        ch={'Thigh':'Calf','Calf':'Foot','UpperArm':'Forearm','Forearm':'Hand','Foot':'Toe0'}[k.split()[1]]; p.aim(k,k[0]+' '+ch,L(d))
    look(p,*head)
    for sd in 'LR': p.curl(sd,cl,.3)
    c=p.pos('Pelvis'); T=M.Rotation(rz,4,U)@M.Rotation(ry,4,F)@M.Rotation(-rx,4,Rt); p.all(M.Translation(V((-c.x,-c.y,-c.z)))); p.all(T); p.all(M.Translation(L(rt)))
    return p
CL={}
def add(n,ps,loop=True): CL[n]=ps; print(n,len(ps),flush=True)
mk=lambda ps,fn: [fn(p) for p in ps]
import copy
cp=lambda ps:[ (lambda q:(setattr(q,'wpn',p.wpn),q)[1])(Pose(p.m)) for p in ps]
idle=loopfix(facing(sample('idle_breathe_01',2,60))); nerv=loopfix(facing(sample('idle_look_around_01',2,90))); walk=facing(sample('walk_neutral',2)); run=facing(sample('run_neutral',2)); cr=loopfix(facing(sample('crouch_idle',3,40)))
add('idle',mk(cp(idle),low)); add('look',mk(cp(nerv),low)); add('aim',mk(cp(idle),aimp)); add('walk',mk(cp(walk),low)); add('run',mk(cp(run),low)); add('walk_aim',mk(cp(walk),aimp))
add('crouch_aim',mk(cp(cr),lambda p:aimp(p,lean=.02))); add('crouch',mk(cp(cr),low)); add('stand',mk(cp(idle),slung))
for n,s,st,mx in (('talk','gestic_talk_neutral_01',3,90),('listen','gestic_listen_neutral_01',3,70),('sad','gestic_talk_sad_01',3,80),('sit','sit_chair_idle_neutral_01',3,90),('sit_nerv','sit_chair_idle_nervous_01',3,90),('sit_think','sit_chair_gestic_thoughtful',3,70),('phone','cell_phone_talk_01',3,90),('cough','idle_cough_01',2,80),('wave','wave_01',2,60)):
    add(n,mk(loopfix(facing(sample(s,st,mx))),slung))
add('limp',mk(facing(sample('walk_bruised',2)),low)); add('run_hurt',mk(facing(sample('run_injured',2)),low)); add('run_slung',mk(cp(run),slung)); add('walk_slung',mk(cp(walk),slung))
# ---- падения и ранения (свои позы)
A0=CL['aim'][0]; gw=lambda p,o,f,u=U:(p.weapon(V(o),V(f),V(u)),p)[1]
kn=body((0,-.02,.52),rx=.10,dirs={'L Thigh':(-.1,.35,-1),'R Thigh':(.1,.25,-1),'L Calf':(0,-1,-.25),'R Calf':(0,-1,-.25),'L UpperArm':(-.35,.35,-1),'R UpperArm':(.35,.35,-1),'L Forearm':(.35,.8,.1),'R Forearm':(-.35,.8,.1)},spine=(.45,0),head=(0,-.5,0)); gw(kn,(-.25,-.45,.55),(0,-1,-.3))
back=body((0,-.25,.13),rx=-1.52,dirs={'L Thigh':(-.25,.35,-1),'R Thigh':(.2,.05,-1),'L Calf':(-.1,-.35,-1),'R Calf':(.1,0,-1),'L UpperArm':(-1,.10,-.35),'R UpperArm':(1,.12,.15),'L Forearm':(-.6,.25,-.9),'R Forearm':(.35,.2,1)},spine=(-.05,.08),head=(.55,.05,.1)); gw(back,(-.75,-.25,.035),(-.4,-1,0),(1,0,.12))
b1=body((0,-.18,.42),rx=-.75,dirs={'L Thigh':(-.2,.8,-.7),'R Thigh':(.2,.7,-.9),'L Calf':(0,-.2,-1),'R Calf':(0,-.1,-1),'L UpperArm':(-1,.5,.1),'R UpperArm':(1,.5,.2),'L Forearm':(-.4,1,.3),'R Forearm':(.4,1,.4)},spine=(.2,0),head=(0,-.4,0)); gw(b1,(-.45,-.35,.8),(-.3,-1,.4))
front=body((0,.15,.12),rx=1.50,rz=.12,dirs={'L Thigh':(-.22,.05,-1),'R Thigh':(.35,.35,-1),'L Calf':(-.1,-.1,-1),'R Calf':(-.2,-.55,-1),'L UpperArm':(-.9,.05,.7),'R UpperArm':(.8,.2,-.5),'L Forearm':(.1,.12,1),'R Forearm':(-.15,.5,.7)},spine=(-.02,.05),head=(.9,.0,.1)); gw(front,(-.42,-.62,.035),(.5,-1,0),(1,0,.12))
f1=body((0,.05,.55),rx=.55,dirs={'L Thigh':(-.1,.35,-1),'R Thigh':(.15,.05,-1),'L Calf':(0,-1,-.4),'R Calf':(0,-1,-.5),'L UpperArm':(-.5,.9,-.3),'R UpperArm':(.5,.9,-.3),'L Forearm':(0,1,.1),'R Forearm':(0,1,.1)},spine=(.4,0),head=(.2,-.2,0)); gw(f1,(-.3,-.75,.45),(.2,-1,-.4))
side=body((0,0,.17),rx=-.15,ry=1.42,dirs={'L Thigh':(-.05,.9,-.5),'R Thigh':(.0,.55,-.8),'L Calf':(0,-.75,-.8),'R Calf':(0,-.8,-.7),'L UpperArm':(.25,.8,-.55),'R UpperArm':(.1,.9,-.4),'L Forearm':(.7,.35,-.6),'R Forearm':(-.4,.4,-.7)},spine=(.55,0),head=(.0,-.45,.15)); gw(side,(-.1,-1.0,.035),(-1,-.2,0),(0,1,.12))
s1=body((.05,0,.42),rx=.3,ry=.65,dirs={'L Thigh':(-.05,.8,-.7),'R Thigh':(.05,.4,-.95),'L Calf':(0,-.7,-.8),'R Calf':(0,-.9,-.5),'L UpperArm':(.2,.8,-.6),'R UpperArm':(.4,.8,-.4),'L Forearm':(.6,.5,-.4),'R Forearm':(-.4,.7,-.4)},spine=(.5,0),head=(0,-.4,0)); gw(s1,(-.2,-.8,.5),(-.6,-.8,-.2))
def shut(p):
    for n in ('REyeBlinkTop','LEyeBlinkTop'): p.m[B+n].translation+= (p.pos('Neck')-p.pos('Head')).normalized()*.0085
    return p
hold=lambda p,n=3:[Pose(p.m) if p.wpn is None else (lambda q:(setattr(q,'wpn',p.wpn),q)[1])(Pose(p.m)) for _ in range(n)]
def dead(ps): 
    for p in ps[-3:]: shut(p)
    return ps
add('die_back',dead(seq([(0,A0,''),(.30,b1,'a'),(.62,back,'a'),(.74,blend(back,b1,.05),'d'),(.95,back,'s'),(1.2,back,'s')])))
add('die_front',dead(seq([(0,A0,''),(.38,kn,'a'),(.66,f1,'l'),(.98,front,'a'),(1.12,blend(front,f1,.04),'d'),(1.3,front,'s'),(1.5,front,'s')])))
add('die_side',dead(seq([(0,A0,''),(.42,kn,'a'),(.85,s1,'l'),(1.2,side,'a'),(1.5,side,'s')])))
add('dead_back',dead(hold(back))); add('dead_front',dead(hold(front))); add('dead_side',dead(hold(side)))
# корчится от боли на боку
def tw(p,**k):
    q=Pose(p.m); q.wpn=p.wpn
    for n,(ax,a) in k.items(): q.rot(n.replace('_',' '),M.Rotation(a,3,{'x':Rt,'y':F,'z':U}[ax]))
    return q
P1=tw(side,Spine1=('z',.16),Head=('z',-.35),L_Thigh=('z',.25),R_Calf=('z',-.35)); P2=tw(side,Spine1=('z',-.12),Head=('z',.30),R_Thigh=('z',.30),L_Calf=('z',.30)); P3=tw(side,Spine2=('x',.15),Head=('x',.3),L_Calf=('z',-.35))
add('hurt_side',seq([(0,side,''),(.7,P1,'s'),(1.2,P3,'s'),(1.9,P2,'s'),(2.4,P1,'s'),(3.1,P3,'s'),(3.8,side,'s')]))
add('fall_hurt',seq([(0,A0,''),(.42,kn,'a'),(.85,s1,'l'),(1.15,side,'a'),(1.6,P1,'s'),(2.1,side,'s')]))
# на спине, зажимает ногу / хватает воздух
hb=body((0,-.1,.13),rx=-1.35,dirs={'L Thigh':(-.15,.95,-.6),'R Thigh':(.15,.15,-1),'L Calf':(.05,-.75,-.8),'R Calf':(.05,-.1,-1),'L UpperArm':(-.35,.75,-.65),'R UpperArm':(.25,.85,-.55),'L Forearm':(.25,.75,-.75),'R Forearm':(-.5,.75,-.55)},spine=(.35,0),head=(0,-.45,0)); gw(hb,(-.7,-.1,.035),(-.2,-1,0),(1,0,.12))
h2=tw(hb,Head=('x',.75),Neck=('x',.25),L_Thigh=('z',.12),R_Calf=('x',.25),Spine2=('z',.12)); h3=tw(hb,Head=('z',.4),R_Thigh=('x',.25),R_Calf=('x',-.55),Spine2=('z',-.12))
add('hurt_back',seq([(0,hb,''),(.8,h2,'s'),(1.1,hb,'s'),(1.7,h3,'s'),(2.3,h2,'s'),(3.0,hb,'s')]))
add('fall_back_hurt',seq([(0,A0,''),(.32,b1,'a'),(.70,back,'a'),(1.2,hb,'s'),(1.6,hb,'s')]))
# сидит, привалившись спиной, рука на животе; голова падает
st=body((0,0,.14),rx=-.42,dirs={'L Thigh':(-.18,1,.02),'R Thigh':(.25,1,-.12),'L Calf':(-.05,.62,-1),'R Calf':(.1,1,-.38),'L UpperArm':(-.25,.35,-1),'R UpperArm':(.45,.05,-1),'L Forearm':(.75,.55,-.12),'R Forearm':(.15,.65,-.7)},spine=(.38,.04),head=(.1,-.35,0)); gw(st,(-.55,-.15,.035),(-.1,-1,0),(1,0,.12))
t2=tw(st,Head=('x',.35),Spine2=('x',.05)); t3=tw(st,Head=('z',.35),Spine2=('x',-.05)); add('sit_hurt',seq([(0,st,''),(1.1,t2,'s'),(2.2,st,'s'),(3.0,t3,'s'),(4.2,t2,'s'),(5.2,st,'s')]))
dd=tw(st,Head=('x',-.55),Neck=('x',-.35),Head_=('z',0)) if 0 else tw(st,Head=('x',-.55),Neck=('x',-.35)); add('sit_die',dead(seq([(0,st,''),(.9,t2,'s'),(1.9,dd,'a'),(2.4,dd,'s')]))); add('sit_dead',dead(hold(dd)))
# сдаётся / на коленях
su=body((0,0,.50),rx=.02,dirs={'L Thigh':(-.12,.12,-1),'R Thigh':(.12,.12,-1),'L Calf':(0,-1,-.12),'R Calf':(0,-1,-.12),'L UpperArm':(-1,.15,.45),'R UpperArm':(1,.15,.45),'L Forearm':(.35,.1,1),'R Forearm':(-.35,.1,1)},head=(0,-.15,0),cl=.1); gw(su,(-.3,-.9,.035),(-1,-.3,0),(0,1,.12))
s2=tw(su,Head=('z',.3),Spine2=('z',.06),L_Forearm=('y',.08)); add('surrender',seq([(0,su,''),(1.2,s2,'s'),(2.6,su,'s')])); add('drop_surrender',seq([(0,A0,''),(.6,kn,'s'),(1.2,su,'s'),(1.5,su,'s')]))
# помогает раненому: на колене, руки вперёд-вниз
md=body((0,0,.47),rx=.55,dirs={'L Thigh':(-.1,.85,-.3),'R Thigh':(.12,.1,-1),'L Calf':(0,-.1,-1),'R Calf':(0,-1,-.35),'L UpperArm':(-.15,.75,-.8),'R UpperArm':(.15,.75,-.8),'L Forearm':(.2,.75,-.85),'R Forearm':(-.2,.75,-.85)},spine=(.35,0),head=(0,-.25,0)); slung(md)
m2=tw(md,L_UpperArm=('x',.18),R_Forearm=('x',-.22),Spine2=('z',.06)); m3=tw(md,R_UpperArm=('x',.20),L_Forearm=('x',-.20),Head=('z',.15)); add('medic',seq([(0,md,''),(.45,m2,'s'),(.9,m3,'s'),(1.4,m2,'s'),(1.9,md,'s')]))
# ползёт
def crawl(k):
    a=math.sin(k*2*math.pi); b=-a
    p=body((0,.0,.135),rx=1.42,ry=.06*a,rz=.05*a,dirs={'L Thigh':(-.35-.2*max(a,0),.35*max(a,0),-1+.4*max(a,0)),'R Thigh':(.35+.2*max(b,0),.35*max(b,0),-1+.4*max(b,0)),'L Calf':(.1,-.10-.2*max(a,0),-1),'R Calf':(-.1,-.10-.2*max(b,0),-1),'L UpperArm':(-.55,.45,.55-.65*a),'R UpperArm':(.55,.45,.55-.65*b),'L Forearm':(.35,-.05,1),'R Forearm':(-.35,-.05,1)},spine=(-.38,0),head=(0,.45,0)); return p
def cw(p): c=p.pos('R Hand'); p.weapon(c+V((0,-.02,.03)),(.25,-1,0),(1,0,.3)); return p
add('crawl',[cw(crawl(i/24)) for i in range(25)])
# лёжа целится
pr=body((0,0,.13),rx=1.45,dirs={'L Thigh':(-.32,0,-1),'R Thigh':(.32,0,-1),'L Calf':(-.08,-.03,-1),'R Calf':(.08,-.03,-1)},spine=(-.36,0),head=(0,.95,0)); pr.weapon(pr.pos('Neck')+F*.36+Rt*.08+U*.045,F,U); pr.grip(.45); q=tw(pr,Spine2=('x',.012)); add('prone_aim',seq([(0,pr,''),(1.4,q,'s'),(2.8,pr,'s')]))
# несут на руках/тащит за лямку: спиной вперёд, наклон
def drag(p): p.rot('Spine1',M.Rotation(.0,3,Rt)); p.rot('Spine',M.Rotation(-.5,3,Rt)); c=p.pos('Spine2'); p.ik('R',c+F*.30-U*.52+Rt*.06,(0,.2,-1),(0,0,-1),V((0,1,0))); p.ik('L',c+F*.30-U*.52-Rt*.10,(0,.2,-1),(0,0,-1),V((0,1,0))); p.curl('R',1.1); p.curl('L',1.1); return slung(p)
add('drag',mk(cp(walk)[::-1],drag))
# сидит, спит
sl=tw(st,Head=('x',-.40),Neck=('x',-.25)); sl2=tw(sl,Spine2=('x',.03)); add('sleep',seq([(0,sl,''),(1.8,sl2,'s'),(3.8,sl,'s')]))
# ---- сохранить: базисы костей относительно покоя
rl={n:(rest[par[n]].inverted()@rest[n] if par[n] else rest[n]) for n in bones}; data={}
for n,ps in CL.items():
    fr=[]
    for p in ps:
        b={}
        for k in bones:
            m=(rl[k].inverted()@p.m[par[k]].inverted()@p.m[k]) if par[k] else rl[k].inverted()@p.m[k]; l,q,s=m.decompose(); b[k]=(tuple(l),tuple(q))
        w=p.wpn if p.wpn is not None else M.Translation((0,0,-1)); l,q,s=w.decompose(); b['wpn']=(tuple(l),tuple(q)); fr.append(b)
    data[n]=fr
pickle.dump(data,open(OUT,'wb')); print('клипов',len(data),'кадров',sum(map(len,data.values())))
