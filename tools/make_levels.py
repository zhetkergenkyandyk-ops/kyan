# Уровни игры «НОЛЬ»: рельеф, окопы, дома, завод, подвал, квартира. python make_levels.py <game> <уровень|trees>
import sys,os; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
from geo import *
GAME,what=sys.argv[1],sys.argv[2]; LV=GAME+'/levels/'; pi=math.pi
def lua(v):
    if isinstance(v,dict): return '{'+','.join(f'["{k}"]={lua(x)}' for k,x in v.items())+'}'
    if isinstance(v,(list,tuple)): return '{'+','.join(lua(x) for x in v)+'}'
    if isinstance(v,bool): return 'true' if v else 'false'
    if isinstance(v,str): return '"'+v+'"'
    return f'{v:.3f}'.rstrip('0').rstrip('.') if isinstance(v,float) else str(v)
class Level:
    def __init__(s,name,land=None,seed=1): s.name=name; s.land=land; s.g=Geo(seed); s.r=np.random.default_rng(seed+50); s.P={}; s.pts={}; s.paths={}; s.grass=[]; s.tex=None; s.lights=[]
    def H(s,x,z): return s.land.H(x,z) if s.land else 0.
    def prop(s,m,x,z,yaw=0.,sc=1.,y=None,col=None,dy=0.,tilt=(0,0)):
        """Модель на земле; y=None — по рельефу; col=(ширина,высота,глубина) — столкновения."""
        R,t=s.g.X; w=R@np.array((x,0 if y is None else y,z),float)+t; ya=yaw+math.atan2(R[0,2],R[2,2]); yy=(s.H(w[0],w[2]) if y is None else w[1])+dy
        s.P.setdefault(m,[]).append([round(float(q),3) for q in (w[0],yy,w[2],ya,sc,*tilt)])
        if col:
            X=s.g.X; s.g.X=(np.eye(3),np.zeros(3)); s.g.cbox((w[0],yy+col[1]/2,w[2]),col,ya); s.g.X=X
    def pt(s,n,x,z,yaw=0.,y=None): R,t=s.g.X; w=R@np.array((x,y or 0,z),float)+t; s.pts[n]=[float(w[0]),float(w[1]) if y is not None else float(s.H(w[0],w[2])),float(w[2]),float(yaw+math.atan2(R[0,2],R[2,2]))]
    def path(s,n,P): s.paths[n]=[[float(a),float(b)] for a,b in P]
    def scatter(s,models,n,area,free=.9,sc=(.8,1.25),col=None,dens=None,sink=0.):
        k=0;tr=0
        while k<n and tr<n*20:
            tr+=1; x=s.r.uniform(area[0],area[2]);z=s.r.uniform(area[1],area[3]); i=int((x/s.land.size+.5)*(s.land.n-1));j=int((z/s.land.size+.5)*(s.land.n-1))
            if s.land.occ[j,i] or (dens and s.r.random()>dens(x,z)): continue
            q=s.r.uniform(*sc); s.prop(models[s.r.integers(len(models))],x,z,s.r.uniform(0,6.28),q,dy=-sink,col=tuple(np.array(col)*q) if col else None); k+=1
    def occ(s,x0,z0,x1,z1,m=.5): L=s.land; L.occ|=(L.x>x0-m)&(L.x<x1+m)&(L.z>z0-m)&(L.z<z1+m)
    def save(s):
        d=dict(name=s.name,geo=s.g.write(LV+s.name),col=s.name+'_col.gltf',props=s.P,pts=s.pts,paths=s.paths,grass=s.grass,lights=s.lights)
        if s.land: s.land.save(LV+s.name+'.terrain'); d.update(terrain=s.name+'.terrain',size=float(s.land.size),res=int(math.log2((s.land.n-1)/128)),tex=s.tex)
        open(LV+s.name+'.lua','w').write('-- создано tools/make_levels.py\nreturn '+lua(d)+'\n'); print(s.name,'предметов',sum(len(v) for v in s.P.values()))
# ---------- деревья: посечённая посадка ----------
def tree(name,seed,h=7.,r=.16,broken=False,n=9,burnt=False):
    g=Geo(seed); q=g.r
    def limb(a,d,L,r0,lvl):
        P=[np.array(a,float)]; d=np.array(d,float); k=max(3,int(L/.42)); 
        for i in range(k): d=d+q.normal(0,.045+.075*lvl,3)+np.array([0,.05 if lvl else 0,0]); d/=np.linalg.norm(d); P.append(P[-1]+d*L/k)
        for i in range(k): g.log(P[i]-(P[i+1]-P[i])*(.06 if i else 0),P[i+1],r0*(1-.72*i/k),'log',seg=9 if lvl==0 else 6 if lvl==1 else 4,r2=r0*(1-.72*(i+1)/k),cap=None,jit=0)
        return P,d
    P,d=limb((0,-.3,0),(q.normal(0,.05),1,q.normal(0,.05)),h,r,0)
    if broken:
        t=P[-1]; 
        for i in range(9): a=q.random()*6.28; rr=r*.25; b=t+np.array([math.cos(a)*rr,q.uniform(.15,.7),math.sin(a)*rr]); g.log(t+np.array([math.cos(a)*rr*.6,-.25,math.sin(a)*rr*.6]),b,.028,'raw',seg=4,r2=.004,cap=None)
        # отломанная верхушка висит на щепе
        e=t+np.array([q.uniform(1.2,2.2),-h*.35,q.uniform(-.6,.6)]); limb(t+np.array([.05,.0,0]),e-t,2.6,r*.30,1)
    m=len(P)
    for i in range(n):
        k=int(m*q.uniform(.35,.97)); k=min(k,m-1); a=q.random()*6.28; el=q.uniform(.25,.9); L=h*q.uniform(.16,.36)*(1.2-k/m*.6); r0=r*(1-.72*k/m)*.5
        B,_=limb(P[k],(math.cos(a),el,math.sin(a)),L,r0,1)
        for _ in range(q.integers(4,8)):
            j=q.integers(1,len(B)); a2=a+q.normal(0,.9); C,_=limb(B[j],(math.cos(a2),q.uniform(.1,.9),math.sin(a2)),L*q.uniform(.3,.55),r0*.45,2)
            for _ in range(2): j=q.integers(1,len(C)); limb(C[j],(math.cos(a2+q.normal()),.5,math.sin(a2+q.normal())),L*.25,r0*.22,2)
    V=list(g.m.values()); PR=[]
    for mt in ('log','raw'):
        L=[x for (k,mm),l in g.m.items() if mm==mt for x in l]
        if not L: continue
        o=0;I=[]
        for v,nn,u,i in L: I.append(i+o); o+=len(v)
        PR.append((mt,np.concatenate([x[0] for x in L]),np.concatenate([x[1] for x in L]),np.concatenate([x[2] for x in L]),np.concatenate(I)))
    gltf(f'{GAME}/models/{name}.gltf',PR,'../tex/'); print(name,sum(len(p[4])//3 for p in PR))
# ---------- окоп ----------
def lining(L,pts,hw=.75,depth=1.5,seed=0,bags=True,step=None,cover=()):
    g=L.g; q=np.random.default_rng(seed+7); s0=0
    for a,b in zip(pts[:-1],pts[1:]):
        a=np.array(a[:2],float);b=np.array(b[:2],float); l=np.linalg.norm(b-a); d=(b-a)/l; n=np.array([-d[1],d[0]]); yaw=math.atan2(-d[1],d[0]); fl=lambda t,o=0:(a+d*t+n*o)
        h=lambda t:L.H(*fl(t)); kind=['plank','plank2','raw','iron','soil'][q.choice(5,p=[.34,.26,.12,.13,.15])]
        for sd in (-1,1):
            t=.25
            while t<l-.25:
                w=min(l-t-.2,q.uniform(1.4,2.3)); 
                if w<.4: break
                y=h(t+w/2); o=sd*(hw-.02); kk=kind if q.random()<.75 else ['plank','plank2','raw'][q.integers(3)]
                if kk=='iron':
                    p=fl(t+w/2,o); g.box('iron',(p[0],y+.62+q.uniform(-.05,.05),p[1]),(w,1.15,.03),yaw,sd*-.03,q.uniform(-.03,.03))
                elif kk!='soil':
                    hh=0
                    while hh<depth-.28:
                        ph=q.uniform(.15,.24)
                        if q.random()>.05: p=fl(t+w/2+q.uniform(-.06,.06),o+sd*q.uniform(-.015,.02)); g.box(kk,(p[0],y+hh+ph/2+.02,p[1]),(w+q.uniform(-.05,.16),ph-.012,.035),yaw,q.uniform(-.02,.02),q.uniform(-.014,.014),jit=.004)
                        hh+=ph
                p=fl(t+.1,sd*(hw-.09)); g.log((p[0],y-.15,p[1]),(p[0]+n[0]*sd*.05+q.uniform(-.03,.03),y+depth+q.uniform(-.12,.16),p[1]+n[1]*sd*.05),q.uniform(.04,.06),seg=7)
                t+=w
            if bags:
                t=0.3
                while t<l-.8:
                    w=min(l-t-.2,q.uniform(1.8,3.4))
                    if q.random()<.62: p=fl(t,sd*(hw+.42));e=fl(t+w,sd*(hw+.42)); g.bags((p[0],0,p[1]),(e[0],0,e[1]),q.integers(1,4),y=lambda x,z:L.H(x+n[0]*sd*.25,z+n[1]*sd*.25)-.03)
                    t+=w
        # настил
        t=0.
        while t<l:
            if q.random()<.62:
                w=min(l-t,q.uniform(1.2,2.4)); y=max(h(t),h(min(l,t+w)))+.03
                for o in (-.25,.25): p,e=fl(t,o),fl(t+w,o); g.beam('raw',(p[0],y,p[1]),(e[0],y,e[1]),.07,.05)
                for k in range(int(w/.17)):
                    if q.random()<.06: continue
                    p=fl(t+.08+k*.17); g.box('plank2',(p[0],y+.04,p[1]),(.13,.025,.82),yaw+q.uniform(-.05,.05),q.uniform(-.03,.03),0,jit=.004)
                t+=w+q.uniform(0,.5)
            else: t+=1.
    for x0,x1,i in cover:   # перекрытые участки: брёвна, плёнка, земля и мешки
        a=np.array(pts[i][:2],float);b=np.array(pts[i+1][:2],float);l=np.linalg.norm(b-a);d=(b-a)/l;n=np.array([-d[1],d[0]]); t=x0
        while t<x1: p=a+d*t; y=L.H(*p)+depth+.18; e=n*(hw+.65); g.log((p[0]-e[0],y,p[1]-e[1]),(p[0]+e[0],y+q.uniform(-.04,.04),p[1]+e[1]),.085,seg=8); t+=.19
        m=a+d*(x0+x1)/2; y=L.H(*m)+depth+.32; yaw=math.atan2(-d[1],d[0]); g.mound((m[0],y-.02,m[1]),x1-x0+.5,hw*2+2.4,.42,yaw)
        for sd in (0,1): p=a+d*(x1 if sd else x0); g.bags((p[0]-n[0]*(hw+.5),y+.12,p[1]-n[1]*(hw+.5)),(p[0]+n[0]*(hw+.5),y+.12,p[1]+n[1]*(hw+.5)),2)
        for k in range(3): q_=a+d*(x0+(k+.5)*(x1-x0)/3); g.bags((q_[0]-n[0]*(hw+.3),y+.2,q_[1]-n[1]*(hw+.3)),(q_[0]+n[0]*(hw+.3),y+.2,q_[1]+n[1]*(hw+.3)),1)
def zig(x0,z0,z1,amp=3.,step=7.,seed=0):
    q=np.random.default_rng(seed); P=[(x0,z0)]; z=z0; k=1; sg=1 if z1>z0 else -1
    while abs(z1-z)>step*1.3: z+=sg*step*q.uniform(.8,1.2); P.append((x0+k*amp*q.uniform(.5,1.1),z)); k=-k
    P.append((x0,z1)); return P
def bunker(L,x,z,yaw,w=5.,d=4.2,depth=2.35,furn=True):
    """Блиндаж: яма уже выкопана; стены из брёвен, накат, печка, нары, стол."""
    g=L.g; y=L.H(x,z); g.push((x,y,z),yaw); q=g.r
    for k in range(int(depth/.17)+1):
        yy=.09+k*.17
        g.log((-w/2,yy,-d/2),(w/2,yy,-d/2),.088,seg=8)
        for sx in (-1,1): g.log((sx*w/2,yy,-d/2),(sx*w/2,yy,d/2),.088,seg=8)
        g.log((-w/2,yy,d/2),(-.55,yy,d/2),.088,seg=8); g.log((.55,yy,d/2),(w/2,yy,d/2),.088,seg=8)
    for c,s in (((0,depth/2,-d/2-.05),(w,depth,.25)),((-w/2-.05,depth/2,0),(.25,depth,d)),((w/2+.05,depth/2,0),(.25,depth,d)),((-w/4-.28,depth/2,d/2+.05),(w/2-.55,depth,.25)),((w/4+.28,depth/2,d/2+.05),(w/2-.55,depth,.25))): g.cbox(c,s)
    t=-d/2-.4
    while t<d/2+.4: g.log((-w/2-.6,depth+.05,t),(w/2+.6,depth+.05,t),.095,seg=8); t+=.195
    g.mound((0,depth+.12,0),w+4.5,d+4.,.75); g.bags((-w/2-.6,depth+.35,d/2+.7),(w/2+.6,depth+.35,d/2+.7),3)
    for t in range(int(w/.2)): g.box('plank2',(-w/2+.1+t*.2,.03,0),(.185,.035,d),jit=.003)
    for px in (-1,1): g.log((px*.9,0,0),(px*.9,depth,0),.08)
    g.log((-1.1,depth-.09,0),(1.1,depth-.09,0),.09)
    if furn:
        for sx in (-1,1):
            for yy in (.45,1.25):
                if sx==1 and yy>1: continue
                for k in range(5): g.box('raw',(sx*(w/2-.5)+(-.34+k*.17),yy,-.7),(.155,.03,2.),jit=.004)
                for zz in (-1.65,.25): g.log((sx*(w/2-.92),0,zz),(sx*(w/2-.92),1.7 if sx<0 else .5,zz),.04,seg=7)
                g.box('linen',(sx*(w/2-.5),yy+.07,-.7),(.8,.10,1.9),jit=.03,col=True); g.bag((sx*(w/2-.5),yy+.17,-1.45),0,0,.9,'linen')
        L.prop('wooden_table_02',0,-d/2+.55,0.,1.,y=.05,col=(1.1,.8,.6)); L.prop('vintage_radio_transceiver',-.2,-d/2+.5,0.,.9,y=.84); L.prop('russian_food_cans_01',.38,-d/2+.6,.6,1.,y=.84); L.prop('vintage_oil_lamp',.0,0.,0.,.62,y=depth-.75); L.prop('barrel_stove',w/2-.55,d/2-.75,-pi/2,.8,y=.05,col=(.5,.7,.5)); g.log((w/2-.55,.7,d/2-.75),(w/2-.55,depth+1.2,d/2-.75),.06,'rust',seg=10)
        L.prop('wooden_military_crate',-w/2+.7,d/2-.5,.1,.9,y=.05,col=(1.1,.4,.5)); L.prop('metal_jerrycan_green',.8,d/2-.4,.5,1.,y=.05); L.prop('rubber_boots',-1.35,.6,1.1,1.,y=.05); L.prop('painted_wooden_chair_01',.35,-d/2+1.15,2.8,1.,y=.05); L.prop('tea_set_01',.3,-d/2+.42,.2,.45,y=.84); L.prop('cigarette_pack',.1,-d/2+.72,1.,1.,y=.84)
        L.lights.append([*map(float,g.world((0,depth-.62,0))),1.,.62,.28,2.2,7.,1]); L.lights.append([*map(float,g.world((w/2-.7,.45,d/2-.95))),1.,.36,.1,.9,3.,1])
    g.pop()
# ---------- дом ----------
def house(L,x,z,yaw=0.,w=9.,d=7.,H=2.9,style=0,blast=(),roof=1.,seed=0,furn=True,door='z'):
    g=L.g; q=np.random.default_rng(seed*13+3); y=max(L.H(x+a,z+b) for a in(-w/3,0,w/3) for b in(-d/3,0,d/3)) if L.land else 0; g.push((x,y,z),yaw)
    out,inn=[('brick','plaster'),('white','wallpaper'),('blue','wallpaper'),('brickp','worn'),('plaster4','worn'),('fbrick','white')][style%6]
    ph=q.random(4)*6
    def bl(px,py,pz):
        for bx,by,bz,br in blast:
            dd=math.sqrt((px-bx)**2+(py-by)**2*1.2+(pz-bz)**2); 
            if dd<br*(1+.22*math.sin(px*3.1+ph[0])*math.cos(py*4.3+ph[1])+.12*math.sin(px*9+py*7+ph[2])): return True
        return False
    def W(p0,p1,holes,o,i,th=.38,HH=H):
        dx,dz=p1[0]-p0[0],p1[2]-p0[2]; l=math.hypot(dx,dz); dx/=l;dz/=l
        g.wall(p0,p1,HH,th,lambda u,v:not any(a<u<b and c<v<e for a,b,c,e in holes) and not bl(p0[0]+dx*u,v,p0[2]+dz*u),o,i)
        for a,b,c,e in holes:   # перемычки, рамы, подоконники
            m=(a+b)/2; cx,cz=p0[0]+dx*m,p0[2]+dz*m; ya=math.atan2(-dz,dx)
            if bl(cx,(c+e)/2,cz): continue
            g.box('conc',(cx,e+.07,cz),(b-a+.4,.14,th+.02),ya)
            if c>.3:
                g.box('raw',(cx,c-.02,cz),(b-a,.05,th+.12),ya)
                for u in (-1,0,1):
                    if u or q.random()<.7: g.box('raw',(cx+dx*u*(b-a-.06)/2,(c+e)/2,cz+dz*u*(b-a-.06)/2),(.06,e-c,.08),ya,0,q.uniform(-.03,.03))
                for v in (c+.03,e-.03): g.box('raw',(cx,v,cz),(b-a,.06,.08),ya)
                if q.random()<.3:
                    for k in range(5): g.box('plank',(cx,c+.12+k*.26,cz),(b-a+.3,.17,.03),ya,0,q.uniform(-.09,.09))
            else:
                for u in (-1,1): g.box('raw',(cx+dx*u*(b-a-.05)/2,(c+e)/2,cz+dz*u*(b-a-.05)/2),(.06,e-c,th+.04),ya)
                if q.random()<.6: g.box('plank2',(cx+dx*(b-a)/2-dz*.45,(c+e)/2,cz+dz*(b-a)/2+dx*.45),(.9,e-c-.05,.05),ya+pi/2+q.uniform(-.4,.3))
    a,b=w/2,d/2; win=lambda c:(c-.55,c+.55,.95,2.25); dr=lambda c:(c-.52,c+.52,0,2.1)
    W((-a,0,b),(a,0,b),[win(w*.2),dr(w*.5),win(w*.8)],out,inn); W((a,0,-b),(-a,0,-b),[win(w*.25),dr(w*.55),win(w*.82)],out,inn); W((a,0,b),(a,0,-b),[win(d*.3),win(d*.72)],out,inn); W((-a,0,-b),(-a,0,b),[win(d*.5)],out,inn)
    W((-.6,0,-b+.2),(-.6,0,b-.2),[dr(d*.7)],inn,'blue' if style%2 else 'plaster',.14)
    if w>8: W((-.5,0,-.2),(a-.2,0,-.2),[dr((w/2)*.3)],inn,'white',.14)
    # цоколь и пол
    for s in (-1,1): g.box('conc',(0,-.35,s*b),(w+.5,.7,.5)); g.box('conc',(s*a,-.35,0),(.5,.7,d+.5))
    fl='lino' if style%3==1 else 'wood'; g.slab(-a+.1,-b+.1,a-.1,b-.1,.02,.1,fl,mask=lambda px,pz:not any(math.hypot(px-bx,pz-bz)<br*.45 and by<1 for bx,by,bz,br in blast))
    for s,o in ((1,(w*.5-a,b+.6)),(-1,(-(w*.55-a),-b-.6))): g.box('conc',(o[0],-.12,o[1]),(1.5,.25,1.0),col=True)
    # потолок и крыша
    top=lambda px,pz:not any(math.hypot(px-bx,pz-bz)<br*1.05*(1+.2*math.sin(px*5+pz*3)) and by+br>H*.7 for bx,by,bz,br in blast)
    g.slab(-a,-b,a,b,H+.12,.12,'plank2','raw',mask=top,edge='plank2',cell=.25)
    if roof>0:
        hr=d*.36; n=int(w/.9)
        for s in (-1,1):
            W2=lambda u,v:v<hr*(1-abs(u-d/2)/(d/2)) and not bl(s*a,H+v,u-b)
            g.wall((s*a,H,-b if s<0 else b),(s*a,H,b if s<0 else -b),hr,.2,W2,out,'brick',cw=.25)
        for i in range(n+1):
            px=-a+.1+i*(w-.2)/n
            if not top(px,0): 
                if q.random()<.5: g.beam('raw',(px,H+q.uniform(0,.6),-b),(px+q.uniform(-1.5,1.5),q.uniform(.2,1.4),q.uniform(-1,1)),.07,.16)
                continue
            for s in (-1,1):
                if top(px,s*b*.5): g.beam('raw',(px,H+.1,s*(b+.35)),(px,H+hr+.05,0),.06,.15)
        ang=math.atan2(hr,b); sl=math.hypot(hr,b)+.4; mt='asbestos' if style%2==0 else 'iron' if style%3 else 'tiles'
        for s in (-1,1):
            for i in range(int(w/1.1)+1):
                for k in range(3):
                    px=-a+.4+i*1.1; t=(k+.5)*sl/3; pz=s*(b+.35-math.cos(ang)*t); py=H+.12+math.sin(ang)*t+.1
                    if px>a+.3 or not top(px,pz) or q.random()>roof*.93: continue
                    g.box(mt,(px,py,pz),(1.16,.02,sl/3+.12),0,s*ang*(1+q.uniform(-.03,.03)),q.uniform(-.02,.02),faces=(4,5,0,1))
        g.beam('raw',(-a,H+hr+.1,0),(a,H+hr+.1,0),.14,.05) if roof>.9 and not blast else None
        if top(a*.4,0): g.wall((a*.4,H,-.3),(a*.4+.55,H,-.3),hr+.9,.5,None,'brick','brick')
    for bx,by,bz,br in blast:
        g.pile((bx*.85,0,bz*.85),br*1.05,br*.36,'rubble','brick',int(60*br),yf=None)
        for _ in range(5): g.beam('raw',(bx+q.uniform(-br,br),.2,bz+q.uniform(-br,br)),(bx*.5+q.uniform(-2,2),q.uniform(.4,1.6),bz*.5+q.uniform(-2,2)),.07,.14)
    if furn:
        F=[('old_bed_frame',-a+.8,-b+1.4,0.,(.9,.5,2.)),('Sofa_01',a-1.3,b-.75,pi,(1.5,.8,.7)),('painted_wooden_cabinet',a-.8,-b+.65,0.,(1.2,1.2,.6)),('electric_stove',.2,-b+.65,0.,(.6,.85,.6)),('wooden_table_02',1.6,-1.6,.4,(1.1,.8,.7)),('Television_01',a-.8,-b+.6,.1,None),('painted_wooden_chair_01',2.4,-2.1,2.4,None),('vintage_suitcase',-a+1.6,b-.9,.7,None),('trashbag',-1.3,b-.7,.3,None),('pot_enamel_01',.2,-b+.65,0.,None),('wooden_bucket_01',.4,1.2,0.,None),('wall_clock',-a+.21,.6,pi/2,None),('standing_picture_frame_01',1.6,-1.6,.8,None),('plastic_bottle_gallon',.5,1.6,0.,None),('cardboard_box_01',-2.2,1.8,.5,None)]
        yo={'Television_01':1.2,'pot_enamel_01':.88,'wall_clock':1.7,'standing_picture_frame_01':.82}
        for m,px,pz,ya,c in F:
            if any(math.hypot(px-bx,pz-bz)<br*1.0 for bx,by,bz,br in blast) or q.random()<.22: continue
            L.prop(m,px,pz,ya+q.uniform(-.15,.15)*(m!='wall_clock'),1.,y=.02+yo.get(m,0),col=c)
    g.pop()
    if L.land: L.occ(x-w*.6,z-w*.6,x+w*.6,z+w*.6,.3)
def pad(L,x,z,w,d,yaw=0.):
    l=L.land; c,s=math.cos(yaw),math.sin(yaw); u=(l.x-x)*c-(l.z-z)*s; v=(l.x-x)*s+(l.z-z)*c; a=np.clip(1-(np.maximum(abs(u)-w/2,abs(v)-d/2))/3.,0,1); a=a*a*(3-2*a); h=l.H(x,z); l.h=l.h*(1-a)+h*a; l.paint(1,a*.6)
def fence(L,a,b,seed=0,miss=.25):
    q=np.random.default_rng(seed); a=np.array(a,float);b=np.array(b,float);l=np.linalg.norm(b-a);d=(b-a)/l;yaw=math.atan2(-d[1],d[0]); t=0
    while t<l:
        p=a+d*t; y=L.H(*p)
        if q.random()>miss: L.g.box('plank',(p[0],y+.68+q.uniform(-.04,.04),p[1]),(.115,1.35,.025),yaw,q.uniform(-.05,.05),q.uniform(-.05,.05)*(1+3*(q.random()<.1)),jit=.006)
        if abs(t%2.4)<.13: L.g.log((p[0],y-.2,p[1]),(p[0],y+1.4,p[1]),.055,seg=7)
        t+=.13
    for hh in (.35,1.05): 
        n=int(l/2.4)+1
        for i in range(n): 
            if q.random()<miss*.6: continue
            p,e=a+d*l*i/n,a+d*l*(i+1)/n; L.g.beam('raw',(p[0],L.H(*p)+hh,p[1]),(e[0],L.H(*e)+hh,e[1]),.04,.09)
    m=(a+b)/2; L.g.cbox((m[0],L.H(*m)+.7,m[1]),(l,1.4,.12),yaw)
def hedgehog(L,x,z,s=1.):
    y=L.H(x,z)+.62*s
    for d in ((1,1,.2),(-1,1,.3),(.1,1,-1)): v=np.array(d,float);v/=np.linalg.norm(v); L.g.beam('rust',(x-v[0]*.9*s,y-v[1]*.9*s,z-v[2]*.9*s),(x+v[0]*.9*s,y+v[1]*.9*s,z+v[2]*.9*s),.13,.13)
    L.g.cbox((x,y,z),(1.,1.2,1.))
def poles(L,P,h=7.5,broken=()):
    T_=[]
    for i,(x,z) in enumerate(P):
        y=L.H(x,z); br=i in broken; hh=h if not br else 3.; L.g.log((x,y-.5,z),(x+(.3 if not br else .8),y+hh,z),.13,seg=10,r2=.1); L.g.cbox((x,y+2,z),(.28,4.,.28))
        if br: L.g.log((x+.8,y+hh,z),(x+4.2,y+.3,z+1.),.11,r2=.09)
        else: L.g.beam('raw',(x-.8,y+hh-.4,z),(x+1.2,y+hh-.4,z),.1,.12); T_.append((x+.2,y+hh-.3,z)); continue
        T_.append(None)
    for a,b in zip(T_[:-1],T_[1:]):
        for o in (-.8,0,.8):
            if a and b: L.g.wire((a[0]+o,a[1],a[2]),(b[0]+o,b[1],b[2]),.9)
            elif a: L.g.wire((a[0]+o,a[1],a[2]),(a[0]+o+2,a[1]-h+.6,a[2]+(b[2]-a[2] if b else -9)),.4)
TREES=['tree_a','tree_b','tree_c','tree_d','tree_e','tree_f']
SHR=['shrub_02_a','shrub_02_b','shrub_02_c','shrub_02_d']; GR=['grass_tall_a','grass_tall_b','grass2','weed','nettle','shrub_03_a','shrub_03_b','shrub_03_c','shrub_03_d','grass_large_a','grass_mid_a']; DEB=['dry_branches_a','dry_branches_b','dry_branches_c','single_root','bark_debris']
MIL=['ammo_box','old_military_crate','old_military_crate2','wooden_military_crate','metal_jerrycan_green','plastic_bottle_gallon','russian_food_cans_01','cardboard_box_01','trashbag','plastic_crate_01']
def clutter(L,pts,hw,n,seed):
    q=np.random.default_rng(seed)
    for _ in range(n):
        i=q.integers(len(pts)-1); a,b=np.array(pts[i][:2],float),np.array(pts[i+1][:2],float); d=b-a; d/=np.linalg.norm(d); nn=np.array([-d[1],d[0]]); p=a+(b-a)*q.uniform(.15,.85)+nn*(hw-.28)*q.choice([-1,1]); L.prop(MIL[q.choice(len(MIL),p=[.14,.12,.06,.06,.08,.14,.16,.12,.08,.04])],float(p[0]),float(p[1]),float(q.uniform(0,6.28)),float(q.uniform(.85,1.)))
# ================= 1. ПОСАДКА =================
def posadka():
    l=Land(256,1025,3,2.4,70); L=Level('posadka',l,3); q=L.r
    our=zig(0,104,16,2.6,8,4); their=zig(1,-34,-104,2.6,8,9); sideA=[our[4],(9,our[4][1]-3),(13,our[4][1]-9),(12,our[4][1]-17)]; sideB=[our[7],(-8,our[7][1]-1),(-12,our[7][1]-8)]; front=[(-22,20),(-15,16.5),(-8,18),(0,16),(8,17.5),(15,15),(23,18)]
    efr=[(-20,-37),(-12,-33.5),(-5,-36),(1,-34),(9,-36.5),(17,-33),(24,-37)]; sideC=[their[4],(-9,their[4][1]-2),(-13,their[4][1]-9)]; nest=[their[7],(10,their[7][1]+1),(14,their[7][1]-6)]
    for p in (our,their,sideA,sideB,front,efr,sideC,nest): l.trench(p,.78,1.5)
    # блиндажи: ямы
    B1=(sideA[-1][0],sideA[-1][1]-3.2); B2=(sideC[-1][0],sideC[-1][1]-3.2); B0=(our[1][0]-6.,our[1][1]); l.trench([our[1],(our[1][0]-3.5,our[1][1])],.6,1.9)
    for (x,z) in (B1,B2,): l.depth=np.maximum(l.depth,np.where((abs(l.x-x)<2.9)&(abs(l.z-z)<2.5),2.35,0)); l.occ|=(abs(l.x-x)<4.5)&(abs(l.z-z)<4.)
    x,z=B0; l.depth=np.maximum(l.depth,np.where((abs(l.x-x)<2.5)&(abs(l.z-z)<2.9),2.35,0)); l.occ|=(abs(l.x-x)<4.)&(abs(l.z-z)<4.5)
    for p in (our,their): l.ramp(p[0],p[1],.78,1.5); l.ramp(p[-1],p[-2],.78,1.5)
    for p in (front,efr): l.ramp(p[0],p[1],.78,1.5); l.ramp(p[-1],p[-2],.78,1.5)
    l.dig(); qq=np.random.default_rng(8)
    for _ in range(170):
        x,z=qq.uniform(-95,95),qq.uniform(-118,118); no=abs(z+9)<26; 
        if not no and qq.random()<.45: continue
        i=int((x/256+.5)*1024);j=int((z/256+.5)*1024); 
        if l.occ[max(0,j-14):j+14,max(0,i-14):i+14].any(): continue
        l.crater(x,z,qq.uniform(1.,3.2),qq.uniform(.35,1.1))
    for i,(p,hw) in enumerate(((our,.78),(their,.78),(sideA,.78),(sideB,.78),(front,.78),(efr,.78),(sideC,.78),(nest,.78))): lining(L,p,hw,1.5,i,cover=[(2.2,5.6,2),(2.,5.,6)] if i<2 else [])
    bunker(L,B1[0],B1[1],0.); bunker(L,B2[0],B2[1],0.); bunker(L,B0[0],B0[1],pi/2)
    for i,p in enumerate((our,their,front,efr,sideA,sideC)): clutter(L,p,.78,[34,30,24,20,8,8][i],i)
    strip=lambda x,z:math.exp(-(x/9)**4)*(.45 if abs(z+9)<24 else 1)
    L.scatter(TREES,150,(-15,-122,15,122),sc=(.75,1.3),col=(.3,3,.3),dens=strip); L.scatter(TREES,26,(-120,-122,-95,122),sc=(.9,1.4)); L.scatter(TREES,26,(95,-122,120,122),sc=(.9,1.4))
    L.scatter(['dead_tree_trunk','dead_tree_trunk_02','tree_stump_01','root_cluster_01'],34,(-14,-110,14,110),col=(1.6,.5,.6),dens=strip,sc=(.7,1.1)); L.scatter(SHR,120,(-15,-118,15,118),dens=strip,sc=(.6,1.2)); L.scatter(DEB,220,(-16,-115,16,115),dens=strip,sc=(.8,1.5)); L.scatter(GR,420,(-26,-112,26,112),sc=(.9,2.2)); L.scatter(['old_tyre','barrel_03','rusted_wheel_rim_01'],14,(-40,-100,40,100))
    L.prop('btr_burnt',27.,-12.,2.2,dy=-.25,col=(2.6,2.2,7.)); L.prop('btr_burnt',-34.,-58.,.6,dy=-.2,col=(2.6,2.2,7.)); L.prop('truck_burnt',-30.,62.,1.2,dy=-.1,col=(2.4,2.4,7.))
    for x in range(-60,61,9): 
        if abs(x)>5: hedgehog(L,x+q.uniform(-2,2),-24+q.uniform(-2,2))
    # проволока перед вражескими позициями
    for z0 in (-27.5,):
        P=[(x,z0+q.uniform(-.7,.7)) for x in np.arange(-44,45,3.)]
        for a,b in zip(P[:-1],P[1:]):
            y0,y1=L.H(*a),L.H(*b); L.g.log((a[0],y0-.2,a[1]),(a[0]+.05,y0+1.05,a[1]),.03,seg=6)
            if -3<a[0]<3: continue
            for hh in (.3,.6,.92): L.g.wire((a[0],y0+hh,a[1]),(b[0],y1+hh,b[1]),.05,.006,n=3)
            L.g.wire((a[0],y0+.92,a[1]),(b[0],y1+.3,b[1]),.02,.006,n=2)
    # предметы у брустверов и стрелковые ступени
    for x in (-18,-11,-4,4,12,19):
        z=np.interp(x,[p[0] for p in front],[p[1] for p in front]); L.g.box('raw',(x,L.H(x,z)+.17,z-.45),(1.3,.32,.45),0,col=True,jit=.01); L.pt(f'f{x}',x,z-.35)
    for x in (-16,-8,-1,6,13,20): z=np.interp(x,[p[0] for p in efr],[p[1] for p in efr]); L.g.box('raw',(x,L.H(x,z)+.17,z+.45),(1.3,.32,.45),0,col=True,jit=.01); L.pt(f'e{x}',x,z+.35,pi)
    for n,p in dict(our=our,their=their,sideA=sideA,sideB=sideB,front=front,efr=efr,sideC=sideC,nest=nest).items(): L.path(n,p)
    L.pt('start',our[0][0],our[0][1]-1.); L.pt('b0',B0[0],B0[1],-pi/2); L.pt('b1',*B1); L.pt('b2',*B2); L.pt('evac',4,112); L.prop('van',7.,116.,pi*.5,col=(2.,2.1,4.3)); L.prop('truck',-9.,118.,pi*.6,col=(2.4,2.6,7.))
    L.tex=[['brown_mud_leaves_01',3.2],['brown_mud_03',2.6],['burned_ground_01',3.],['excavated_soil_wall',2.6]]; L.grass=[[0.,0.,250.,250.,1]]; L.save()
# ================= 2. СЕЛО =================
def selo():
    l=Land(256,1025,12,2.,90); L=Level('selo',l,12); q=L.r; road=[(0,126),(1,80),(-1,40),(1,0),(-2,-45),(1,-85),(0,-126)]; cross=[(-60,8),(-20,6),(1,5),(24,3),(62,6)]
    l.path(cross,4.,1,.85,2.); l.path(road,6.,2,.92,2.5,.05)
    HS=[(15,88,-pi/2,1,()),(-16,82,pi/2,0,((3,1,3,2.6),)),(16,64,-pi/2,2,((-3.5,1.5,-3,2.8),)),(-15,58,pi/2,3,()),(17,40,-pi/2,0,((0,2.5,0,3.6),)),(-17,34,pi/2,4,((4,1.,-3,2.4),)),(15,-16,-pi/2,3,((-4,1,3,2.5),)),(-16,-13,pi/2,1,((0,3,-3,2.7),)),(16,-38,-pi/2,4,()),(-17,-37,pi/2,2,((4,1.5,3,3.),(-4,2.5,0,2.))),(15,-62,-pi/2,0,((3.5,1,0,2.6),)),(-15,-62,pi/2,5,()),(17,-86,-pi/2,1,((0,2,3,3.),)),(-16,-88,pi/2,3,((-3,1,-3,2.3),)),(38,24,-pi/2+.2,0,((2,1,2,3.),)),(-40,-10,pi/2,1,((0,2,0,3.4),))]
    for x,z,ya,st,bl in HS: pad(L,x,z,12,11,ya); l.occ|=(abs(l.x-x)<6)&(abs(l.z-z)<6)
    # траншея в огородах слева (обход) и позиция у перекрёстка
    tr=zig(-33,46,-34,2.4,8,6); l.trench(tr,.75,1.4); t2=[(6.5,-26),(9,-29),(7,-33)]; l.trench(t2,.7,1.3); l.ramp(tr[0],tr[1],.75,1.4); l.ramp(tr[-1],tr[-2],.75,1.4); l.dig(); qq=np.random.default_rng(5)
    for _ in range(150):
        x,z=qq.uniform(-90,90),qq.uniform(-118,118); i=int((x/256+.5)*1024);j=int((z/256+.5)*1024)
        if l.occ[max(0,j-10):j+10,max(0,i-10):i+10].any() or(abs(x)<4 and qq.random()<.6): continue
        l.crater(x,z,qq.uniform(.9,2.8),qq.uniform(.3,.9))
    l.occ|=l.dist(road)<4.2; l.occ|=l.dist(cross)<2.6
    lining(L,tr,.75,1.4,3,cover=[(2.,5.,4)]); lining(L,t2,.7,1.3,4); clutter(L,tr,.75,18,3)
    for i,(x,z,ya,st,bl) in enumerate(HS): house(L,x,z,ya,9.,7.4,2.9,st,bl,.95 if not bl else .72,i); L.pt(f'h{i}',x,z,ya)
    for i,(x,z,ya,st,bl) in enumerate(HS[:14]): s=1 if x>0 else -1; fence(L,(s*6.6,z+10),(s*6.6,z+2.2),i); fence(L,(s*6.6,z-1.6),(s*6.6,z-9),i+40,.4); 
    for i in range(0,13,2): x,z=HS[i][0],HS[i][1]; s=1 if x>0 else -1; fence(L,(s*6.8,z-10),(s*26,z-10.5),i+80,.35)
    # сараи
    for i,(x,z) in enumerate(((29,80),(-29,70),(30,48),(-28,22),(30,-22),(-30,-54),(29,-72))):
        g=L.g; y=L.H(x,z); g.push((x,y,z),q.uniform(-.2,.2))
        for a,b,h in (((-2,0,1.6),(2,0,1.6),1),((2,0,-1.6),(-2,0,-1.6),0),((2,0,1.6),(2,0,-1.6),0),((-2,0,-1.6),(-2,0,1.6),0)):
            d=np.array(b)-np.array(a);n=int(np.linalg.norm(d)/.17);yaw=math.atan2(-d[2],d[0])
            for k in range(n):
                if (h and .35<k/n<.65) or q.random()<.07: continue
                p=np.array(a)+d*(k+.5)/n; g.box('plank',(p[0],1.1+q.uniform(-.03,.03),p[2]),(.155,2.25,.03),yaw,0,q.uniform(-.02,.02),jit=.005)
            if not h: m=(np.array(a)+np.array(b))/2; g.cbox((m[0],1.1,m[2]),(np.linalg.norm(d),2.2,.1),yaw)
        for k in range(4): g.box('iron',(-1.6+k*1.1,2.42,0),(1.15,.03,3.9),0,.12,q.uniform(-.02,.02),col=k%2==0)
        g.pop(); L.prop('wooden_crate_01',x+.8,z-.8,.3); L.prop('rusted_spade_01',x-1.7,z+.9,0.); L.prop('wooden_ladder',x+1.4,z+.9,1.4)
        L.occ(x-3,z-3,x+3,z+3)
    poles(L,[(-5.3,z) for z in (112,84,56,28,0,-28,-56,-84,-112)],broken=(3,6)); 
    L.prop('btr_burnt',1.8,12.,2.8,dy=-.1,col=(2.6,2.2,7.)); L.prop('truck_burnt',-2.4,-50.,.4,dy=-.05,col=(2.4,2.4,7.)); L.prop('covered_car',4.4,70.,.1,col=(1.8,1.4,4.3)); L.prop('covered_car',-4.6,-22.,2.9,col=(1.8,1.4,4.3)); L.prop('van',4.2,104.,pi+.1,col=(2.,2.1,4.3))
    for x,z,y_ in ((-1.5,28,.2),(1.8,29,-.1),(0.1,-78,.1),(3,-79,.4)): L.prop('concrete_road_barrier',x,z,y_,col=(1.55,.85,.6))
    for i,(x,z,ya,st,bl) in enumerate(HS):
        s=1 if x>0 else -1
        for bx,by,bz,br in bl: R=rot(ya); w=R@np.array([bx*1.15,0,bz*1.15]); L.g.pile((x+w[0],L.H(x+w[0],z+w[2]),z+w[2]),br*.95,.5,'rubble','brick',46,yf=L.H)
    fr=lambda x,z:min(1,(abs(x)-5)/12) if abs(x)>5 else 0
    L.scatter(TREES,70,(-62,-118,62,118),1.,(.6,1.1),(.3,3,.3),fr); L.scatter(SHR,90,(-55,-115,55,115),dens=fr,sc=(.6,1.2)); L.scatter(GR,420,(-34,-112,34,112),sc=(.9,2.2)); L.scatter(DEB,110,(-34,-112,34,112)); L.scatter(['old_tyre','barrel_03','Barrel_01','wooden_bucket_01','trashbag','plastic_crate_01','rusted_wheel_rim_01','cement_bag','cardboard_box_01','metal_jerrycan_green'],80,(-27,-108,27,108))
    L.prop('street_lamp_01',5.4,46.,pi,1.2); L.prop('street_lamp_01',5.4,-8.,pi,1.2,tilt=(.3,.2)); L.prop('modular_chainlink_fence',26.,6.,0.); L.prop('portable_generator',11.,51.,.3,col=(.8,.6,.5)); L.prop('wheelchair_01',7.8,-30.,.8)
    # подбитая скамейка, колодец
    g=L.g; y=L.H(-8,46); 
    for k in range(5): g.log((-8.6,y+.1+k*.17,45.4),(-7.4,y+.1+k*.17,45.4),.09); g.log((-8.6,y+.1+k*.17,46.6),(-7.4,y+.1+k*.17,46.6),.09); g.log((-8.6,y+.18+k*.17,45.4),(-8.6,y+.18+k*.17,46.6),.09); g.log((-7.4,y+.18+k*.17,45.4),(-7.4,y+.18+k*.17,46.6),.09)
    g.cbox((-8,y+.45,46),(1.4,.95,1.4)); 
    for s in (-1,1): g.log((-8+s*.75,y,46),(-8+s*.75,y+2.1,46),.06); g.box('plank',(-8,y+2.3,46+s*.42),(1.9,.03,1.),0,s*.55)
    L.path('road',road); L.path('tr',tr); L.path('t2',t2); L.pt('start',2.4,110); L.pt('end',0,-108); L.pt('well',-8,46)
    L.tex=[['brown_mud_leaves_01',3.2],['brown_mud_03',2.8],['road_damaged',4.5],['excavated_soil_wall',2.6]]; L.grass=[[0.,0.,250.,250.,1]]; L.save()
# ================= 3. ДОРОГА =================
def doroga():
    l=Land(512,1025,21,5.,140); L=Level('doroga',l,21); q=L.r; road=[(0,256),(4,200),(-5,130),(3,60),(-2,0),(5,-70),(-3,-140),(6,-200),(0,-256)]
    l.path(road,7.,2,.95,4.,.0); l.path([(3,-168),(22,-176),(46,-190)],3.6,1,.9,2.); qq=np.random.default_rng(2); l.occ|=l.dist(road)<5.
    for _ in range(170):
        x,z=qq.uniform(-60,60),qq.uniform(-240,190)
        if l.dist([(x,z),(x,z+.01)]) is not None and abs(x)<5.5 and qq.random()<.75: continue
        l.crater(x,z,qq.uniform(1.4,4.),qq.uniform(.4,1.2))
    for i,(m,x,z,ya) in enumerate((('truck_burnt',9.,120.,.5),('btr_burnt',-9.,72.,2.2),('covered_car',7.,44.,1.1),('truck_burnt',-7.5,10.,-.3),('btr_burnt',10.,-34.,1.2),('covered_car',-8.,-60.,.2),('truck_burnt',7.,-104.,2.8),('btr_burnt',-10.,-128.,.4),('covered_car',8.5,-150.,2.))):
        L.prop(m,x,z,ya,dy=-.15,col=(2.4,2.,6.5) if 'car' not in m else (1.8,1.4,4.3)); L.occ(x-4,z-4,x+4,z+4)
    poles(L,[(-12+np.interp(z,[-256,256],[0,0]),z) for z in range(216,-235,-36)],8.,broken=(4,8,9))
    for z in range(238,-240,-9):
        for s in (-1,1):
            if q.random()<.72: L.prop(TREES[q.integers(6)],s*(17+q.uniform(-1.5,1.5)),z+q.uniform(-2,2),q.uniform(0,6.28),q.uniform(.9,1.5),col=(.35,3,.35))
    L.scatter(TREES,60,(-120,-240,120,240),sc=(.8,1.5),dens=lambda x,z:abs(x)>30); L.scatter(SHR,130,(-26,-235,26,235),dens=lambda x,z:abs(x)>8,sc=(.6,1.2)); L.scatter(GR,480,(-20,-230,20,230),dens=lambda x,z:abs(x)>5,sc=(.9,2.2)); L.scatter(['old_tyre','barrel_03','rusted_wheel_rim_01','dead_tree_trunk','plastic_bottle_gallon','cardboard_box_01','tree_stump_01'],80,(-22,-230,22,230),dens=lambda x,z:abs(x)>5)
    # блокпост
    for x,z,y_ in ((-3.4,214,.0),(-4.9,213.6,.2),(3.6,206,.1),(5.2,206.4,-.2)): L.prop('concrete_road_barrier',x,z,y_,col=(1.55,.85,.6))
    g=L.g; 
    for a,b in (((6.,218),(6.,213)),((6.,213),(10.,213)),((-7,210),(-7,205))): g.bags((a[0],0,a[1]),(b[0],0,b[1]),7,w=2,y=L.H); g.cbox(((a[0]+b[0])/2,L.H(*a)+.5,(a[1]+b[1])/2),(abs(a[0]-b[0])+.6,1.,abs(a[1]-b[1])+.6))
    for x in (-6,7,8.5): hedgehog(L,x,200)
    # точка разгрузки
    tr=zig(47,-192,-232,2.,7,3); 
    L.path('road',road); L.pt('start',0,236); L.pt('stop',4.,-160,0.); L.pt('drop',14,-174); L.pt('end',46,-190)
    for k in range(9): L.prop(['wooden_military_crate','old_military_crate','metal_jerrycan_green'][k%3],18.+q.uniform(-2,2),-178.+q.uniform(-2,2),q.uniform(0,3))
    house(L,30,-164,.4,9,7,2.9,0,((2,1.5,2,3.2),),.5,4); L.prop('truck',36.,-182.,1.8,col=(2.4,2.6,7.))
    L.tex=[['withered_grass',3.4],['muddy_tracks',3.],['road_damaged',5.],['excavated_soil_wall',2.6]]; L.grass=[[0.,0.,500.,500.,1]]; L.save()
# ================= 4. ЗАВОД =================
def zavod():
    l=Land(256,1025,31,1.2,90); L=Level('zavod',l,31); q=L.r; g=L.g; l.path([(0,126),(2,80),(0,40)],7.,2,.9,3.); w=l.x; a=np.clip(1-np.maximum(abs(l.x)-36,abs(l.z+20)-52)/6,0,1); h0=l.H(0,30); l.h=l.h*(1-a)+h0*a; l.paint(2,a*.85); l.occ|=(abs(l.x)<23)&(l.z>-52)&(l.z<17); qq=np.random.default_rng(3)
    for _ in range(90):
        x,z=qq.uniform(-80,80),qq.uniform(-110,115)
        if abs(x)<24 and -54<z<19: continue
        l.crater(x,z,qq.uniform(1.,3.),qq.uniform(.3,.9))
    Y=h0+.1; W2,Z0,Z1,HH=20.,14.,-48.,9.
    bl=[(-20,3,-4,4.),(20,5,-22,5.),(6,8,-20,7.),(-8,9,-40,6.),(0,2,14,3.),(12,1,-48,3.4)]
    def bd(x,y,z,k=1.): 
        for bx,by,bz,br in bl:
            if math.sqrt((x-bx)**2+(y-by)**2+(z-bz)**2)<br*k*(1+.2*math.sin(x*2.3+y*3+z)): return True
        return False
    def W(p0,p1,holes,o='fbrick',i='white',th=.5,H=HH,y0=0.):
        d=np.array(p1,float)-np.array(p0,float); n=np.linalg.norm(d); d/=n
        g.wall((p0[0],Y+y0,p0[2]),(p1[0],Y+y0,p1[2]),H,th,lambda u,v:not any(a<u<b and c<v<e for a,b,c,e in holes) and not bd(p0[0]+d[0]*u,v+y0,p0[2]+d[2]*u),o,i,cw=.5,ch=.28)
    big=lambda L_,st=6.,off=1.5:[(off+k*st,off+k*st+3.,4.6,7.6) for k in range(int((L_-1)/st))]
    side=lambda L_:big(L_)+[(1.6+k*12.,4.4+k*12.,1.2,3.4) for k in range(int(L_/12))]
    W((-W2,0,Z0),(W2,0,Z0),big(40)+[(17.,23.,0,4.2),(4,5.2,0,2.2)]); W((W2,0,Z1),(-W2,0,Z1),big(40)+[(6,7.2,0,2.2),(27,30,0,3.2)]); W((W2,0,Z0),(W2,0,Z1),side(62)); W((-W2,0,Z1),(-W2,0,Z0),side(62)+[(30,31.4,0,2.3)])
    g.slab(-W2,Z1,W2,Z0,Y,.3,'floorc',mask=lambda x,z:not(13<x<16.5 and -10<z<-3)); 
    # колонны, фермы, кровля
    for z in np.arange(Z0-4,Z1,-8.):
        for x in (-W2+.8,-6.5,6.5,W2-.8):
            if not bd(x,4,z,.7): g.box('conc',(x,Y+HH/2,z),(.55,HH,.55),col=True,jit=.01); g.box('rust',(x,Y+6.1,z+.45),(.7,.3,.4))
            else: g.box('rebar',(x,Y+.9,z),(.55,1.8,.55),col=True,jit=.09); [g.log((x+dx,Y+1.7,z+dz),(x+dx*2.5+q.uniform(-.3,.3),Y+q.uniform(2.3,3.2),z+dz*2.5),.012,'rust',4) for dx in(-.2,.2) for dz in(-.2,.2)]; g.pile((x+1,Y,z),2.2,.8,'debris','cconc',30)
        for x0,x1 in ((-W2,-6.5),(-6.5,6.5),(6.5,W2)):
            m=(x0+x1)/2
            if bd(m,HH,z,1.): 
                if q.random()<.6: g.beam('rust',(x0,Y+HH-.2,z),(m+1,Y+q.uniform(.5,2.),z+q.uniform(-2,2)),.14,.3)
                continue
            for yy in (HH-.1,HH+1.1): g.beam('rust',(x0,Y+yy,z),(x1,Y+yy,z),.14,.14)
            n=8
            for k in range(n): u0,u1=x0+(x1-x0)*k/n,x0+(x1-x0)*(k+1)/n; g.beam('rust',(u0,Y+(HH-.1 if k%2 else HH+1.1),z),(u1,Y+(HH+1.1 if k%2 else HH-.1),z),.08,.08)
    for i in range(20):
        for k in range(16):
            x,z=-W2+1+i*2.,Z0-2-k*4.
            if z<Z1: continue
            if bd(x,HH+1,z,1.15) or q.random()<.13:
                if q.random()<.3: g.box('iron',(x,Y+.15+q.random()*.5,z),(2.1,.03,3.6),q.random()*6,q.uniform(-.25,.25),q.uniform(-.3,.3))
                continue
            g.box('iron',(x,Y+HH+1.25,z),(2.04,.03,4.1),0,q.uniform(-.02,.02),q.uniform(-.02,.02),faces=(4,5))
    # антресоль с лестницей и кабинеты (левая сторона)
    g.slab(-W2+.3,-46,-9.,-20.,Y+3.4,.25,'floord','cconc',mask=lambda x,z:not bd(x,3.4,z,.8) and not(-11.6<x<-10. and -24.5<z<-20)); 
    W((-9.,0,-20),(-9.,0,-46),[(2,3.3,0,2.2),(6,8.4,1,2.3),(12,13.3,0,2.2),(17,20,1,2.3)],'cconc','worn',.25,3.15); W((-W2,0,-20),(-9.,0,-20),[(3,4.4,0,2.2)],'cconc','plaster',.25,3.15); W((-9.,0,-33),(-W2,0,-33),[(4,5.3,0,2.2)],'worn','blue',.2,3.15)
    for k in range(14): g.box('rust',(-10.8,Y+.24*(k+1)-.03,-20.6-k*.29+0.),(1.3,.05,.32),col=True); 
    g.cbox((-10.8,Y+1.7,-22.6),(1.3,.1,5.2),0,-.69)
    for z in np.arange(-46,-19,2.): g.beam('rust',(-9.,Y+3.4,z),(-9.,Y+4.4,z),.05,.05); 
    for yy in (3.9,4.4): g.beam('rust',(-9.,Y+yy,-46),(-9.,Y+yy,-20),.05,.05)
    # станки, контейнеры, баки
    for x,z,ya in ((0,4,.1),(1,-10,0.),(-1,-28,.05),(12,-34,1.5),(11,2,1.6),(-14,2,.1)):
        g.box('green',(x,Y+.45,z),(2.8,.9,1.3),ya,col=True,jit=.01); g.box('green',(x-.8,Y+1.25,z),(.8,.8,1.),ya,col=True,jit=.01); g.log((x+.2,Y+1.15,z-.2),(x+1.3,Y+1.15,z-.2),.09,'rust',12); g.box('rust',(x+.9,Y+1.1,z),(.5,.4,.9),ya); g.box('shutter',(x-.8,Y+1.3,z+.52),(.6,.5,.05),ya)
    def cont(x,z,ya,m='shutter',y=0.): 
        g.push((x,Y+y,z),ya); g.box(m,(0,1.3,0),(6.,2.5,2.4),col=True); 
        for sx in np.arange(-2.9,3.,.29): g.box(m,(sx,1.3,1.22),(.12,2.3,.05)); g.box(m,(sx,1.3,-1.22),(.12,2.3,.05))
        g.pop()
    cont(26,20,.2); cont(-27,30,1.4,'rust'); cont(-26,-10,1.57,'green'); cont(28,-30,1.5,'rust'); cont(28,-30,1.35,'shutter',2.55); cont(-13,36,.4,'green')
    for x,z in ((30,4),(-31,-30)): g.log((x,Y,z),(x,Y+7,z),2.4,'rust',28,cap='rust'); g.cbox((x,Y+3.5,z),(4.2,7.,4.2))
    g.log((44,Y-1,-20),(44,Y+30,-20),1.9,'fbrick',28,r2=1.2)
    L.prop('overhead_crane',0.,-14.,pi/2,1.,y=Y+4.6); L.prop('industrial_storage_cart',4.,-3.,.4,1.,y=Y,col=(1.5,1.3,1.)); L.prop('industrial_storage_cart',-4.,-38.,1.4,1.,y=Y,col=(1.5,1.3,1.)); L.prop('utility_box_01',19.4,-8.,-pi/2,1.4,y=Y); L.prop('utility_box_01',-19.4,8.,pi/2,1.4,y=Y)
    for _ in range(60): x,z=q.uniform(-18,18),q.uniform(-46,12); L.prop(['barrel_03','Barrel_01','wooden_crate_01','plastic_crate_01','cement_bag','cardboard_box_01','old_tyre','trashbag','metal_jerrycan_green'][q.integers(9)],x,z,q.uniform(0,6),1.,y=Y)
    for x,z in ((-14,-26),(-13,-39),(-17,-43)): L.prop('wooden_table_02',x,z,q.uniform(0,3),1.,y=Y,col=(1.1,.8,.7)); L.prop('painted_wooden_chair_01',x+.9,z,q.uniform(0,6),1.,y=Y); L.prop('painted_wooden_cabinet',x-2.2,z+1.,pi/2,1.,y=Y,col=(.6,1.2,1.2))
    L.prop('classic_laptop',-14.,-26.,.4,.8,y=Y+.8); L.prop('hanging_industrial_lamp',0.,-34.,0.,1.3,y=Y+6.6)
    for x,z,r,h in ((-20,-4,3.4,1.2),(19,-22,4.,1.4),(5,-20,4.2,1.1),(-8,-40,3.2,.9),(0,14,2.4,.5),(12,-47,3.,1.),(-16,13,2.4,.8)): g.pile((x,Y,z),r,h,'debris','fbrick',90)
    for k in range(10): x,z=q.uniform(-16,16),q.uniform(-44,10); g.beam('rust',(x,Y+.1,z),(x+q.uniform(-3,3),Y+q.uniform(.2,1.8),z+q.uniform(-3,3)),.12,.2)
    # вход в подвал
    g.box('rust',(14.7,Y-.1,-6.5),(3.6,.08,7.2)); g.box('conc',(14.7,Y+.45,-10.2),(4.2,1.,.3),col=True); g.box('conc',(12.8,Y+.45,-6.5),(.3,1.,7.),col=True); g.box('conc',(16.7,Y+.45,-6.5),(.3,1.,7.),col=True)
    L.g.bags((-6,Y,-15),(-1,Y,-15.6),6,w=2); g.cbox((-3.5,Y+.45,-15.3),(5.,.9,.6)); L.g.bags((4,Y,-41),(9,Y,-41),6,w=2); g.cbox((6.5,Y+.45,-41),(5.,.9,.6)); L.g.bags((9,Y,-18),(9.4,Y,-14),6,w=2); g.cbox((9.2,Y+.45,-16),(.6,.9,4.4))
    for x,z,y_ in ((-5,24,.3),(4,27,-.2),(10,22,.7),(-11,21,0.)): L.prop('concrete_road_barrier',x,z,y_,1.2,col=(1.8,1.,.7))
    L.prop('truck_burnt',6.,50.,.7,col=(2.4,2.4,7.)); L.prop('btr_burnt',-8.,62.,2.4,col=(2.6,2.2,7.)); L.prop('modular_electricity_poles',-36.,60.,0.); L.prop('modular_chainlink_fence',14.,70.,0.); L.prop('modular_chainlink_fence',-15.,70.,0.)
    L.scatter(TREES,60,(-90,-118,90,118),dens=lambda x,z:abs(x)>34 or z>72 or z<-60,sc=(.8,1.3),col=(.3,3,.3)); L.scatter(GR,300,(-45,18,45,112),sc=(.9,2.)); L.scatter(GR,120,(-45,-90,45,-52)); L.scatter(['old_tyre','barrel_03','rusted_wheel_rim_01','concrete_road_barrier','cement_bag'],50,(-40,18,40,90)); 
    for n,x,z in (('start',0,108),('gate',0,18),('hall',0,-2),('cellar',14.7,-6),('stairs',-10.8,-19.5),('exit',12,-52)): L.pt(n,x,z)
    L.pts['cellar'][1]=Y; L.pts['hall'][1]=Y; L.lights=[[0.,Y+6.5,-34.,1.,.8,.5,3.,12.,0],[15.,Y+2.5,-12.,1.,.45,.2,1.2,6.,1]]
    L.tex=[['withered_grass',3.2],['brown_mud_03',2.8],['concrete_debris',2.6],['excavated_soil_wall',2.6]]; L.grass=[[0.,75.,200.,70.,1]]; L.save()
# ================= 5. ПОДВАЛ =================
def podval():
    L=Level('podval',None,41); g=L.g; q=L.r; H=2.7
    def W(p0,p1,holes=(),bl=(),o='cconc',i='brick'): g.wall(p0,p1,H,.3,lambda u,v:not any(a<u<b and c<v<e for a,b,c,e in holes),o,i)
    # комната 9×7, коридор, обвал, вторая комната 6×6, щель наружу
    W((-4.5,0,-3.5),(4.5,0,-3.5),[(6.2,7.4,0,2.1)]); W((4.5,0,3.5),(-4.5,0,3.5)); W((-4.5,0,3.5),(-4.5,0,-3.5)); W((4.5,0,-3.5),(4.5,0,3.5))
    W((3.4,0,-3.65),(3.4,0,-13.)); W((1.2,0,-13.),(1.2,0,-3.65),[(3.,4.2,0,2.1)]); W((1.2,0,-13),(3.4,0,-13.),[(.5,1.7,0,2.1)]); W((1.05,0,-5.),(-5.,0,-5.)); W((-5.,0,-5.),(-5.,0,-11.)); W((-5.,0,-11.),(1.05,0,-11.)); W((1.,0,-13.2),(1.,0,-22)); W((3.6,0,-22),(3.6,0,-13.2)); W((3.6,0,-22.),(1.,0,-22.),[(.4,2.2,1.7,2.7)])
    for a in ((-4.6,-3.6,4.6,3.6),(1.,-13.2,3.6,-3.5),(-5.,-11.,1.2,-5.),(.9,-22.2,3.8,-13.)): g.slab(a[0],a[1],a[2],a[3],0,.2,'floorc'); g.slab(a[0],a[1],a[2],a[3],H+.25,.25,'conc','cconc',mask=lambda x,z:not(z<-20.3 and x>1.2))
    for z in (-2.2,0,2.2): g.box('conc',(0,H-.12,z),(9.,.26,.3))
    for y,x in ((2.35,-4.2),(2.1,-4.25)): g.log((x,y,-3.4),(x,y,3.4),.06,'rust',12); 
    g.log((3.2,2.4,-3.6),(3.2,2.4,-22),.05,'rust',10)
    g.pile((3.2,0,2.6),2.4,1.9,'debris','brick',160); g.pile((-3.8,0,-9.8),1.5,.8,'debris','brick',60); g.pile((2.4,0,-20.6),2.2,1.7,'debris','brick',120); g.box('cconc',(3.,1.6,2.4),(2.6,.25,2.2),.4,.5,.3,jit=.08); g.box('rebar',(1.9,1.2,-20.),(1.8,.22,1.4),.2,-.5,.2,jit=.08)
    L.prop('old_bed_frame',-3.7,-1.6,0.,y=0.,col=(.9,.5,2.)); L.prop('steel_frame_shelves_01',-1.,3.2,pi/2,.09,y=0.); L.prop('wooden_crate_01',-1.4,-2.9,.2,1.,y=0.,col=(.8,.35,.4)); L.prop('vintage_oil_lamp',-1.4,-2.9,0.,.6,y=.36); L.prop('old_gas_mask',-2.1,2.9,.4,.8,y=0.); L.prop('medical_box',-.6,1.9,.5,1.,y=0.); L.prop('plastic_bottle_gallon',-2.5,-1.2,0.,1.,y=0.); L.prop('barrel_03',1.,2.9,0.,1.,y=0.,col=(.6,.9,.6)); L.prop('cardboard_box_01',.2,3.,.3,1.,y=0.); L.prop('cement_bag',2.,-2.9,.2,1.,y=0.); L.prop('vintage_radio_transceiver',-3.2,-9.,.5,.9,y=.8); L.prop('wooden_table_02',-3.2,-9.,.5,1.,y=0.,col=(1.,.8,.7)); L.prop('russian_food_cans_01',-1.2,-3.05,1.,1.,y=.36); L.prop('wheelchair_01',-1.2,-9.6,2.2,1.,y=0.); L.prop('trashbag',2.9,-8.,0.,1.,y=0.); L.prop('utility_box_01',3.15,-12.,-pi/2,1.,y=.5)
    for _ in range(40): x,z=q.uniform(-4,4),q.uniform(-3,3); g.box('brick',(x,.04,z),(.25*q.uniform(.4,1),.07,.12),q.random()*6,jit=.01)
    L.lights=[[-1.4,.75,-2.9,1.,.6,.26,1.6,6.,1],[2.4,2.6,-21.6,.6,.72,.9,3.,9.,0]]; L.pt('start',.6,1.4,.3,0.); L.pt('andriy',-2.2,-2.2,0.,0.); L.pt('radio',-3.2,-8.2,0.,0.); L.pt('exit',2.3,-19.4,0.,0.); L.pt('room2',-1.,-7.5,0.,0.); L.save()
# ================= 6. КВАРТИРА =================
def kvartira():
    L=Level('kvartira',None,51); g=L.g; q=L.r; H=2.62
    def W(p0,p1,holes=(),o='conc',i='homewall',th=.18): g.wall(p0,p1,H,th,lambda u,v:not any(a<u<b and c<v<e for a,b,c,e in holes),o,i)
    W((3.,0,-2.6),(-3.,0,-2.6),[(1.6,3.6,.85,2.25)]); W((-3.,0,-2.6),(-3.,0,2.4)); W((3.,0,2.4),(3.,0,-2.6)); W((-3.,0,2.4),(3.,0,2.4),[(3.9,4.8,0,2.08)],'panel')
    # коридор и кухня
    W((3.,0,4.),(3.,0,2.4),(),'conc','panel'); W((-3.,0,2.4),(-3.,0,7.),[],'conc','panel'); W((-3.,0,7.),(3.,0,7.),[(1.,2.6,.85,2.25)],'conc','panel'); W((3.,0,7.),(3.,0,4.),[(1.,1.9,0,2.08)],'conc','panel'); W((3.,0,4.),(-.6,0,4.),[(.5,1.4,0,2.08)],'panel','panel',.1)
    g.slab(-3,-2.6,3,2.4,0,.2,'wood'); g.slab(-3,2.4,3,7,0,.2,'lino'); g.slab(-3.1,-2.7,3.1,7.1,H+.2,.2,'conc','white')
    for z,x0,x1 in ((-2.55,-.6,1.4),(6.95,-2.,-.4)):
        for x in (x0+.03,(x0+x1)/2,x1-.03): g.box('white',(x,1.55,z),(.06,1.4,.07))
        for y in (.88,2.22): g.box('white',((x0+x1)/2,y,z),(x1-x0,.06,.07))
        g.box('white',((x0+x1)/2,.83,z+(.12 if z<0 else -.12)),(x1-x0+.2,.05,.35))
    for z,xs in ((-2.6,(-.6,1.4)),(7.,(-2.,-.4))):
        for x in xs: g.box('white',(x+(.13 if x>sum(xs)/2 else -.13),1.55,z),(.38,1.62,.24))
        g.box('white',(sum(xs)/2,2.31,z),(xs[1]-xs[0]+.64,.2,.24))
    for x in (-.85,1.65):
        for k in range(5): g.box('linen',(x+(k-2)*.09,1.3,-2.38+.035*(k%2)),(.1,2.3,.03),(-1)**k*.5)
    g.box('rust',(.4,2.45,-2.38),(3.2,.03,.03)); g.box('white',(.4,.45,-2.44),(1.8,.55,.08)); 
    g.box('white',(3.12,1.04,5.55),(.05,2.06,.86)); g.box('raw',(1.35,1.04,2.9),(.05,2.05,.88),.3)
    L.prop('Sofa_01',-2.45,-.4,pi/2,1.15,y=0.,col=(.8,.8,1.7)); L.prop('painted_wooden_cabinet',2.5,-.2,-pi/2,1.1,y=0.,col=(.65,1.3,1.3)); L.prop('Television_01',2.5,-.2,-pi/2,1.,y=1.3); L.prop('wooden_table_02',.4,-1.9,0.,1.05,y=0.,col=(1.1,.8,.7)); L.prop('classic_laptop',.6,-1.95,.3,.6,y=.84); L.prop('painted_wooden_chair_01',.4,-1.1,pi,1.,y=0.); L.prop('standing_picture_frame_01',.05,-2.05,.3,1.,y=.84); L.prop('wall_clock',-2.88,1.2,pi/2,1.,y=1.7); L.prop('boombox',2.45,.8,-1.4,.7,y=0.); L.prop('vintage_suitcase',-1.,1.7,.5,1.,y=0.); 
    L.prop('electric_stove',2.6,6.6,pi,1.,y=0.,col=(.6,.9,.6)); L.prop('vintage_electric_kettle',2.55,6.65,.4,.8,y=.87); L.prop('wooden_table_02',-1.6,5.2,.0,1.,y=0.,col=(1.1,.8,.7)); L.prop('tea_set_01',-1.6,5.2,.1,.6,y=.8); L.prop('painted_wooden_chair_01',-1.6,6.1,0.,1.,y=0.); L.prop('painted_wooden_chair_01',-.6,5.2,pi/2,1.,y=0.); L.prop('painted_wooden_cabinet',1.2,6.65,pi,.9,y=0.,col=(1.1,1.1,.6)); L.prop('pot_enamel_01',1.2,6.6,0.,1.,y=1.07); L.prop('rubber_boots',2.6,3.6,-1.5,.9,y=0.); L.prop('vintage_crutches_01',2.75,3.1,-1.5,1.,y=0.) 
    # двор: панельки за окном
    for i,(x,z,ya,fl) in enumerate(((-6,-46,.0,9),(30,-60,.2,9),(-40,-58,-.15,5),(4,54,.1,9),(-34,48,-.1,5))):
        g.push((x,-14.,z),ya); w=34.; g.box('conc',(0,fl*1.4,0),(w,fl*2.8,11.)); 
        for f in range(fl):
            for k in range(11):
                for s in (-1,1): g.box('shutter' if q.random()<.3 else 'rust',(-w/2+1.6+k*3.08,1.5+f*2.8,s*5.5),(1.5,1.4,.12))
        g.pop()
    g.box('asphalt',(0,-14.1,0),(200,.2,200))
    L.lights=[[0.,2.4,0.,1.,.82,.6,2.2,7.,0],[-1.2,2.4,5.2,1.,.85,.65,2.,6.,0]]; L.pt('start',-.8,.6,.2,0.); L.pt('door',2.4,5.5,0.,0.); L.pt('table',-1.6,5.2,0.,0.); L.pt('window',.4,-1.4,0.,0.); L.save()
if what=='trees':
    for n,a in zip(TREES,(dict(h=8.,n=16),dict(h=6.5,broken=True,n=8),dict(h=9.5,r=.2,n=20),dict(h=4.2,r=.19,broken=True,n=4),dict(h=7,r=.12,n=14),dict(h=2.6,r=.21,broken=True,n=1))): tree(n,hash(n)%1000 if 0 else TREES.index(n)+3,**a)
else: globals()[what]()
