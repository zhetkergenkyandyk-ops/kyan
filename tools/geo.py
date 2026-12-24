# Построитель статичной геометрии уровней (numpy → glTF) и рельефа .terrain. Координаты движка: Y вверх, вперёд −Z, метры.
import numpy as np, json, struct, zlib, os, math
T=dict(  # материал: (текстура, метров на повтор, металл, прозрачн.)
 plank=('weathered_planks',2.0),plank2=('old_planks_02',2.0),raw=('raw_plank_wall',2.0),log=('bark_brown_02',1.2),bag=('hessian_230',.55),soil=('brown_mud_03',2.2),leaf=('brown_mud_leaves_01',2.8),
 brick=('red_brick_03',2.0),silic=('worn_brick_wall',2.4),brickp=('red_brick_plaster_patch_02',2.6),fbrick=('factory_brick',2.4),plaster=('damaged_plaster',2.5),white=('white_plaster_rough_01',2.5),blue=('blue_plaster_weathered',2.5),
 homewall=('wallpaper_home',2.4),panel=('panel_home',2.62),wallpaper=('decrepit_wallpaper',2.2),conc=('concrete_wall_008',3.),cconc=('cracked_concrete_wall',3.),rebar=('rebar_reinforced_concrete',2.2),floorc=('concrete_floor_damaged_01',3.),floord=('damaged_concrete_floor',3.),
 debris=('concrete_debris',2.),rubble=('rubble',2.2),asbestos=('asbestos_sheet',2.),tiles=('grey_roof_tiles',2.),iron=('worn_corrugated_iron',2.),rust=('rusty_metal_02',1.5),green=('green_metal_rust',2.),shutter=('painted_metal_shutter',2.),
 lino=('old_linoleum_flooring_01',2.),wood=('wood_floor_worn',2.),linen=('rough_linen',.6),asphalt=('asphalt_02',3.),road=('road_damaged',4.),worn=('worn_plaster_wall',2.5),plaster4=('plastered_wall_04',2.5),rubber=('rubber_tiles',2.))
def rot(yaw=0,pitch=0,roll=0):
    cy,sy=math.cos(yaw),math.sin(yaw); cp,sp=math.cos(pitch),math.sin(pitch); cr,sr=math.cos(roll),math.sin(roll)
    return np.array([[cy,0,sy],[0,1,0],[-sy,0,cy]])@np.array([[1,0,0],[0,cp,-sp],[0,sp,cp]])@np.array([[cr,-sr,0],[sr,cr,0],[0,0,1]])
BC=np.array([[-1,-1,-1],[1,-1,-1],[1,1,-1],[-1,1,-1],[-1,-1,1],[1,-1,1],[1,1,1],[-1,1,1]])*.5
BF=[((1,0,3,2),(0,0,-1),0,1),((4,5,6,7),(0,0,1),0,1),((0,4,7,3),(-1,0,0),2,1),((5,1,2,6),(1,0,0),2,1),((3,7,6,2),(0,1,0),0,2),((0,1,5,4),(0,-1,0),0,2)]
EDGE=dict(brick='brick',brickp='brickp',fbrick='fbrick',silic='silic',white='brick',blue='silic',plaster='brick',plaster4='silic',worn='brick',conc='rebar',cconc='rebar',wallpaper='brick',homewall='brick',panel='brick')   # чем виден излом стены
class Geo:
    def __init__(s,seed=1): s.m={}; s.col=[]; s.r=np.random.default_rng(seed); s.X=(np.eye(3),np.zeros(3)); s.stack=[]
    # локальная система (дом, секция) — всё, что строится внутри, поворачивается вместе с ней
    def push(s,pos,yaw=0,pitch=0,roll=0): s.stack.append(s.X); R,t=s.X; s.X=(R@rot(yaw,pitch,roll),R@np.array(pos,float)+t)
    def pop(s): s.X=s.stack.pop()
    def add(s,mat,v,n,uv,idx,chunk=None):
        R,t=s.X; v=np.asarray(v,float)@R.T+t; n=np.asarray(n,float)@R.T; c=v.mean(0); key=(int(c[0]//48),int(c[2]//48)); s.m.setdefault((key,mat),[]).append((v,n,np.asarray(uv,float),np.asarray(idx,int)))
    def world(s,p): R,t=s.X; return R@np.array(p,float)+t
    def quad(s,mat,p,uvs=None,double=False):
        p=np.array(p,float); n=np.cross(p[1]-p[0],p[2]-p[0]); n/=np.linalg.norm(n)+1e-9; t=T[mat][1]
        if uvs is None:
            u=p[1]-p[0]; u/=np.linalg.norm(u)+1e-9; w=np.cross(n,u); uvs=np.c_[(p-p[0])@u/t,-(p-p[0])@w/t]+s.r.random(2)*0
        s.add(mat,p,np.tile(n,(len(p),1)),uvs,[i for k in range(1,len(p)-1) for i in (0,k,k+1)])
        if double: s.add(mat,p[::-1],np.tile(-n,(len(p),1)),np.asarray(uvs)[::-1],[i for k in range(1,len(p)-1) for i in (0,k,k+1)])
    def box(s,mat,c,size,yaw=0,pitch=0,roll=0,col=False,jit=0,uvo=True,faces=None):
        size=np.array(size,float); R=rot(yaw,pitch,roll); P=BC*size
        if jit: P=P+s.r.uniform(-jit,jit,P.shape)
        t=T[mat][1]; o=s.r.random(2) if uvo else np.zeros(2); V=[];N=[];U=[];I=[]; L=int(np.argmax(size)); 
        for k,(f,n,a,b) in enumerate(BF):
            if faces and k not in faces: continue
            q=P[list(f)]; ua,ub=(a,b)
            if L==ua and size[L]>size[ub]*1.5 and mat in('plank','plank2','raw','wood','log'): uv=np.c_[q[:,ub],q[:,ua]]   # волокна вдоль длинной стороны
            else: uv=np.c_[q[:,ua],-q[:,ub]]
            i0=len(V)*4; V.append(q); N.append(np.tile(n,(4,1))); U.append(uv/t+o); I+= [i0,i0+1,i0+2,i0,i0+2,i0+3]
        s.add(mat,np.concatenate(V)@R.T+np.array(c,float),np.concatenate(N)@R.T,np.concatenate(U),I)
        if col: s.cbox(c,size,yaw,pitch,roll)
    def cbox(s,c,size,yaw=0,pitch=0,roll=0):
        P=(BC*np.array(size,float))@rot(yaw,pitch,roll).T+np.array(c,float); R,t=s.X; P=P@R.T+t
        for f,_,_,_ in BF: s.col.append(P[list(f)])
    def beam(s,mat,a,b,w,h,jit=0,col=False,roll=0):
        a=np.array(a,float);b=np.array(b,float);d=b-a;L=np.linalg.norm(d); yaw=math.atan2(-d[2],d[0]); p=math.asin(max(-1,min(1,d[1]/L)))
        R=rot(yaw,0,p)@rot(0,roll,0); P=BC*np.array([L,h,w]); 
        s.push((a+b)/2); X=s.X; s.X=(X[0]@R,X[1]); s.box(mat,(0,0,0),(L,h,w),jit=jit,col=col); s.X=X; s.pop()
    def log(s,a,b,r,mat='log',seg=9,r2=None,cap='raw',bend=0,jit=.05):
        a=np.array(a,float);b=np.array(b,float);d=b-a;L=np.linalg.norm(d); d/=L; u=np.cross(d,(0,1,0) if abs(d[1])<.9 else (1,0,0)); u/=np.linalg.norm(u); w=np.cross(d,u); r2=r if r2 is None else r2; t=T[mat][1]
        n=max(2,int(L/1.2)+1); V=[];N=[];U=[];I=[]; o=s.r.random(2); bd=(u*s.r.normal()+w*s.r.normal())*bend
        for i in range(n):
            k=i/(n-1); c=a+(b-a)*k+bd*math.sin(k*math.pi); rr=(r+(r2-r)*k)*(1+s.r.uniform(-jit,jit))
            for j in range(seg+1): q=2*math.pi*j/seg; e=u*math.cos(q)+w*math.sin(q); V.append(c+e*rr); N.append(e); U.append((j/seg*max(1,round(2*math.pi*r/t*2)/2)+o[0],L*k/t+o[1]))
        for i in range(n-1):
            for j in range(seg): q=i*(seg+1)+j; I+=[q,q+seg+1,q+1,q+1,q+seg+1,q+seg+2]
        s.add(mat,V,N,U,I)
        if cap:
            for c,dd,rr,fl in ((a,-d,r,1),(b,d,r2,0)):
                ring=[c+(u*math.cos(2*math.pi*j/seg)+w*math.sin(2*math.pi*j/seg))*rr for j in range(seg)]
                if fl: ring=ring[::-1]
                ring=ring[::-1]; nn=np.cross(ring[1]-ring[0],ring[2]-ring[0]); ring=ring if nn@dd>0 else ring[::-1]; s.quad(cap,ring)
    _bag=None
    def bag(s,c,yaw=0,tilt=0,sc=1.,mat='bag',roll=0):
        if Geo._bag is None:
            V=[];N=[];U=[];I=[];na,nb=12,6
            for i in range(nb+1):
                for j in range(na+1):
                    th=2*math.pi*j/na; ph=math.pi*(i/nb-.5); f=lambda q,e:math.copysign(abs(q)**e,q)
                    x=f(math.cos(ph),.45)*f(math.cos(th),.5)*.31; z=f(math.cos(ph),.45)*f(math.sin(th),.6)*.17; y=f(math.sin(ph),.75)*.075; y*=1-.25*(abs(x)/.31)**3; V.append((x,y,z)); N.append((math.cos(ph)*math.cos(th)*.5,math.sin(ph),math.cos(ph)*math.sin(th))); U.append((x/.55,z/.55+y))
            for i in range(nb):
                for j in range(na): q=i*(na+1)+j; I+=[q,q+1,q+na+1,q+1,q+na+2,q+na+1]
            N=np.array(N); N/=np.linalg.norm(N,axis=1)[:,None]; Geo._bag=(np.array(V),N,np.array(U),I)
        V,N,U,I=Geo._bag; k=np.array([sc*s.r.uniform(.92,1.08),sc*s.r.uniform(.85,1.12),sc*s.r.uniform(.92,1.08)]); w=V*k; w[:,1]-=.02*np.sin(w[:,0]*7+s.r.random()*6)*sc; R=rot(yaw,roll,tilt); s.add(mat,w@R.T+np.array(c,float),N@R.T,U+s.r.random(2),I)
    def bags(s,a,b,rows=2,mat='bag',w=1,y=None):
        """Кладка мешков вдоль отрезка a→b (y — функция высоты земли)."""
        a=np.array(a,float);b=np.array(b,float);L=math.hypot(b[0]-a[0],b[2]-a[2]); yaw=math.atan2(-(b[2]-a[2]),b[0]-a[0]); nx=math.sin(yaw);nz=math.cos(yaw)
        for r in range(rows):
            n=max(1,int(L/.56)); 
            for i in range(n):
                k=(i+.5+(r%2)*.45)/n
                if k>1 or (r==rows-1 and s.r.random()<.18): continue
                for ww in range(w):
                    p=a+(b-a)*k; q=(ww-(w-1)/2)*.30+s.r.uniform(-.03,.03); x,z=p[0]+nx*q,p[2]+nz*q; s.bag((x,(y(x,z) if y else p[1])+.07+r*.135,z),yaw+s.r.uniform(-.13,.13),s.r.uniform(-.06,.06))
    # стена: точные прямоугольные проёмы (holes) + рваная пробоина (mask) с краем из целых кирпичей; столкновения — по грубой сетке
    def wall(s,p0,p1,H,th,mask=None,out='brick',inn='plaster',edge=None,holes=(),y0=0.,col=True,top=None):
        p0=np.array(p0,float);p1=np.array(p1,float);L=math.hypot(p1[0]-p0[0],p1[2]-p0[2]); yaw=math.atan2(-(p1[2]-p0[2]),p1[0]-p0[0]); edge=edge or EDGE.get(out,'brick'); h=th/2; top=top or (lambda u:H)
        def axis(end,step,cuts):
            c=sorted({0.,end,*[min(max(q,0.),end) for q in cuts]}); X=[]
            for a,b in zip(c[:-1],c[1:]): n=max(1,int(round((b-a)/step))); X+= [a+(b-a)*k/n for k in range(n)]
            return X+[end]
        HM=max(top(L*k/20) for k in range(21)); hc=[(a,b,c,e) for a,b,c,e in holes if b>0 and a<L]; hit=lambda u,v:any(a<u<b and c<v<e for a,b,c,e in hc)
        bad=mask is not None and any(not mask(L*(i+.5)/40,HM*(j+.5)/14) for i in range(40) for j in range(14))
        X=axis(L,.125 if bad else 99,[q for a,b,_,_ in hc for q in (a,b)]); Y=axis(HM,.075 if bad else 99,[q for _,_,c,e in hc for q in (c,e)]); nx,ny=len(X)-1,len(Y)-1; M=np.ones((ny,nx),bool)
        for j in range(ny):
            v=(Y[j]+Y[j+1])/2; o=.125 if j%2 else 0.
            for i in range(nx):
                u=(X[i]+X[i+1])/2; k=(math.floor((u+o)/.25)+.5)*.25-o; M[j,i]=not hit(u,v) and (not bad or bool(mask(min(max(k,.02),L-.02),v))) and v<top(u)+.0
        def rects(M):
            ny,nx=M.shape; used=np.zeros_like(M); R=[]
            for j in range(ny):
                i=0
                while i<nx:
                    if M[j,i] and not used[j,i]:
                        i1=i
                        while i1+1<nx and M[j,i1+1] and not used[j,i1+1]: i1+=1
                        j1=j
                        while j1+1<ny and M[j1+1,i:i1+1].all() and not used[j1+1,i:i1+1].any(): j1+=1
                        used[j:j1+1,i:i1+1]=True; R.append((i,j,i1+1,j1+1)); i=i1+1
                    else: i+=1
            return R
        s.push((p0[0],p0[1]+y0,p0[2]),yaw)
        for i,j,i1,j1 in rects(M):
            x0,x1,a,b=X[i],X[i1],Y[j],Y[j1]
            for m,zf,fl in ((out,h,0),(inn,-h,1)):
                if m is None: continue
                t=T[m][1]; q=[(x0,a,zf),(x1,a,zf),(x1,b,zf),(x0,b,zf)]; q=q[::-1] if fl else q; s.add(m,q,np.tile((0,0,1 if zf>0 else -1),(4,1)),[(v[0]/t,-v[1]/t) for v in q],[0,1,2,0,2,3])
        if col:
            cx,cy=(axis(L,.25,[q for a,b,_,_ in hc for q in (a,b)]),axis(HM,.25,[q for _,_,c,e in hc for q in (c,e)])) if bad else (X,Y)
            K=np.array([[not hit((cx[i]+cx[i+1])/2,(cy[j]+cy[j+1])/2) and (not bad or bool(mask((cx[i]+cx[i+1])/2,(cy[j]+cy[j+1])/2))) and (cy[j]+cy[j+1])/2<top((cx[i]+cx[i+1])/2) for i in range(len(cx)-1)] for j in range(len(cy)-1)])
            for i,j,i1,j1 in rects(K):
                if (cx[i1]-cx[i])*(cy[j1]-cy[j])>.05: s.cbox(((cx[i]+cx[i1])/2,(cy[j]+cy[j1])/2,0),(cx[i1]-cx[i],cy[j1]-cy[j],th))
        t=T[edge][1]; g=lambda j,i:0<=j<ny and 0<=i<nx and M[j,i]
        def strip(q,n,lu,o): s.add(edge,q,np.tile(n,(4,1)),[(o,0),(o+lu/t,0),(o+lu/t,th/t),(o,th/t)],[0,1,2,0,2,3])
        for j in range(-1,ny):          # горизонтальные торцы
            for up in (0,1):
                i=0
                while i<nx:
                    f=lambda ii:(g(j,ii) and not g(j+1,ii)) if up else (g(j+1,ii) and not g(j,ii))
                    if f(i):
                        i1=i
                        while i1+1<nx and f(i1+1): i1+=1
                        y=Y[j+1]; x0,x1=X[i],X[i1+1]; q=[(x0,y,h),(x1,y,h),(x1,y,-h),(x0,y,-h)]; strip(q if up else q[::-1],(0,1 if up else -1,0),x1-x0,x0/t); i=i1+1
                    else: i+=1
        for i in range(-1,nx):
            for rt in (0,1):
                j=0
                while j<ny:
                    f=lambda jj:(g(jj,i) and not g(jj,i+1)) if rt else (g(jj,i+1) and not g(jj,i))
                    if f(j):
                        j1=j
                        while j1+1<ny and f(j1+1): j1+=1
                        x=X[i+1]; a,b=Y[j],Y[j1+1]; q=[(x,a,h),(x,a,-h),(x,b,-h),(x,b,h)]; q=q if rt else q[::-1]; t_=T[edge][1]; uv=[(p[2]/t_,-p[1]/t_) for p in q]; s.add(out if i in(-1,nx-1) and out else edge,q,np.tile((1 if rt else -1,0,0),(4,1)),uv,[0,1,2,0,2,3]); j=j1+1
                    else: j+=1
        if bad:   # по кромке — сдвинутые и наполовину выбитые кирпичи, лоскуты раствора
            for j in range(ny):
                for i in range(nx):
                    if not M[j,i] or hit((X[i]+X[i+1])/2,(Y[j]+Y[j+1])/2+.1): continue
                    e=[(d,k) for d,k in ((0,1),(0,-1),(1,0),(-1,0)) if 0<=j+d<ny and 0<=i+k<nx and not M[j+d,i+k] and not hit((X[i+k]+X[i+k+1])/2,(Y[j+d]+Y[j+d+1])/2)]
                    if e and s.r.random()<.30: d,k=e[s.r.integers(len(e))]; x=(X[i]+X[i+1])/2+k*s.r.uniform(.03,.11); y=(Y[j]+Y[j+1])/2+(d>0)*.07; s.box(edge,(x,y,s.r.uniform(-h+.07,h-.05)),(s.r.uniform(.11,.24),.068,.118),s.r.uniform(-.35,.35),s.r.uniform(-.12,.12),s.r.uniform(-.12,.12),jit=.008)
        s.pop()
    def gable(s,p0,p1,hr,th,mask=None,out='brick',inn=None,edge=None):
        """Фронтон: ровный скат; если задет взрывом — рваный край."""
        p0=np.array(p0,float);p1=np.array(p1,float);L=math.hypot(p1[0]-p0[0],p1[2]-p0[2]); yaw=math.atan2(-(p1[2]-p0[2]),p1[0]-p0[0]); tp=lambda u:hr*(1-abs(u-L/2)/(L/2)); h=th/2; edge=edge or EDGE.get(out,'brick'); inn=inn or edge
        ok=lambda u,v:mask is None or mask(u,v); n=int(round(L/.125)); n+=n%2; s.push((p0[0],p0[1],p0[2]),yaw); du=L/n; full=all(ok(L*(i+.5)/40,tp(L*(i+.5)/40)*k) for i in range(40) for k in (.1,.5,.95)); cols=[(0,n//2,None),(n//2,n,None)] if full else [(i,i+1,1) for i in range(n)]
        for i0,i1,c in cols:
            a,b=i0*du,i1*du; m=(a+b)/2; iv=[]
            if c is None: iv=[(0.,None)]
            else:
                j=0; st=None; H_=tp(m); N_=int(H_/.075)+1
                for j in range(N_+1):
                    o=.125 if j%2 else 0.; k=(math.floor((m+o)/.25)+.5)*.25-o; g_=j<N_ and ok(min(max(k,0),L),(j+.5)*.075)
                    if g_ and st is None: st=j*.075
                    if not g_ and st is not None: iv.append((st,None if j>=N_ else j*.075)); st=None
            for lo,hi in iv:
                ya,yb=(tp(a),tp(b)) if hi is None else (hi,hi); ya,yb=max(ya,lo),max(yb,lo)
                for mt,z,fl in ((out,h,0),(inn,-h,1)):
                    t=T[mt][1]; q=[(a,lo,z),(b,lo,z),(b,yb,z),(a,ya,z)]; q=q[::-1] if fl else q; s.add(mt,q,np.tile((0,0,-1 if fl else 1),(4,1)),[(v[0]/t,-v[1]/t) for v in q],[0,1,2,0,2,3])
                if hi is not None: s.quad(edge,[(a,ya,h),(b,yb,h),(b,yb,-h),(a,ya,-h)])
                if c: s.quad(edge,[(b,lo,h),(b,lo,-h),(b,yb,-h),(b,yb,h)]); s.quad(edge,[(a,lo,-h),(a,lo,h),(a,ya,h),(a,ya,-h)])
        if full:
            for k in range(6): a=L*k/6;b=L*(k+1)/6;hh=tp((a+b)/2); s.cbox(((a+b)/2,hh/2,0),(b-a,hh,th))
        s.pop()
    def slab(s,x0,z0,x1,z1,y,th,top,bot=None,mask=None,edge='rebar',cell=.5,col=True):
        """Перекрытие с проломами."""
        nx=max(1,round((x1-x0)/cell));nz=max(1,round((z1-z0)/cell)); cx=(x1-x0)/nx;cz=(z1-z0)/nz; bot=bot or top
        for j in range(nz):
            i=0
            while i<nx:
                ok=lambda a:mask is None or mask(x0+(a+.5)*cx,z0+(j+.5)*cz)
                if ok(i):
                    i1=i
                    while i1+1<nx and ok(i1+1): i1+=1
                    a,b=x0+i*cx,x0+(i1+1)*cx; c,d=z0+j*cz,z0+(j+1)*cz; t=T[top][1]; q=[(a,y,d),(b,y,d),(b,y,c),(a,y,c)]; s.add(top,q,np.tile((0,1,0),(4,1)),[(v[0]/t,v[2]/t) for v in q],[0,1,2,0,2,3]); t=T[bot][1]; q=[(a,y-th,c),(b,y-th,c),(b,y-th,d),(a,y-th,d)]; s.add(bot,q,np.tile((0,-1,0),(4,1)),[(v[0]/t,v[2]/t) for v in q],[0,1,2,0,2,3])
                    for q in ([(a,y-th,c),(a,y-th,d),(a,y,d),(a,y,c)],[(b,y-th,d),(b,y-th,c),(b,y,c),(b,y,d)],[(b,y-th,c),(a,y-th,c),(a,y,c),(b,y,c)],[(a,y-th,d),(b,y-th,d),(b,y,d),(a,y,d)]): s.quad(edge,q)
                    if col: s.cbox(((a+b)/2,y-th/2,(c+d)/2),(b-a,th,d-c))
                    i=i1+1
                else: i+=1
    def pile(s,c,r,h,mat='rubble',bits='brick',n=30,yf=None,seed=0,col=True):
        """Куча обломков: бугор + отдельные кирпичи и куски."""
        N=14; V=[];U=[];I=[]; t=T[mat][1]; ph=s.r.random(3)*6
        for i in range(N+1):
            for j in range(N+1):
                x=(i/N*2-1)*r;z=(j/N*2-1)*r; d=min(1,math.hypot(x,z)/r); k=(1-d*d)**1.5; y=h*k*(1+.35*math.sin(x*3/r*2+ph[0])*math.cos(z*2.4/r*2+ph[1]))+s.r.uniform(-.05,.05)*k*h*3; g=(yf(c[0]+x,c[2]+z)-c[1]) if yf else 0
                V.append((c[0]+x,c[1]+g+y-.05-.12*(d>=1),c[2]+z)); U.append((x/t+ph[2],z/t))
        V=np.array(V); G=V.reshape(N+1,N+1,3); nx_=np.gradient(G[:,:,1],2*r/N,axis=0);nz_=np.gradient(G[:,:,1],2*r/N,axis=1); n_=np.stack([-nx_,np.ones_like(nx_),-nz_],-1); n_/=np.linalg.norm(n_,axis=-1)[...,None]
        for i in range(N):
            for j in range(N): q=i*(N+1)+j; I+=[q,q+1,q+N+1,q+1,q+N+2,q+N+1]
        s.add(mat,V,n_.reshape(-1,3),U,I)
        if col:
            R_,t_=s.X; W=V@R_.T+t_
            for i in range(0,N,2):
                for j in range(0,N,2): q=i*(N+1)+j; s.col.append(W[[q,q+2,q+2*N+4,q+2*N+2]])
        for _ in range(n):
            a=s.r.random()*6.28;d=r*s.r.random()**.6*1.15; x,z=math.cos(a)*d,math.sin(a)*d; k=max(0,1-(d/r)**2)**1.5; g=(yf(c[0]+x,c[2]+z)-c[1]) if yf else 0
            if s.r.random()<.75: sz=(.25*s.r.uniform(.4,1),.07,.12)
            else: q=s.r.uniform(.15,.5); sz=(q,q*s.r.uniform(.3,.7),q*s.r.uniform(.5,1))
            s.box(bits,(c[0]+x,c[1]+g+h*k+.02,c[2]+z),sz,s.r.random()*6,s.r.uniform(-.5,.5),s.r.uniform(-.5,.5),jit=.012)
    def mound(s,c,w,d,h,yaw=0,mat='leaf',lift=0.):
        """Земляная насыпь с пологими краями над накатом."""
        s.push(c,yaw); nx,nz=max(6,int(w/.35)),max(6,int(d/.35)); x=np.linspace(-w/2,w/2,nx+1); z=np.linspace(-d/2,d/2,nz+1); X,Z=np.meshgrid(x,z); e=np.minimum(w/2-abs(X),d/2-abs(Z)); k=np.clip(e/.9,0,1); k=k*k*(3-2*k); Y=lift*0+h*k*(1+.12*np.sin(X*2.1+1)*np.cos(Z*1.7))+s.r.uniform(-.03,.03,X.shape)-.12*(k<=0); gz,gx=np.gradient(Y,z,x); N=np.stack([-gx,np.ones_like(Y),-gz],-1); N/=np.linalg.norm(N,axis=-1)[...,None]; t=T[mat][1]; V=np.stack([X,Y,Z],-1).reshape(-1,3); I=[]
        for j in range(nz):
            for i in range(nx): q=j*(nx+1)+i; I+=[q,q+nx+1,q+1,q+1,q+nx+1,q+nx+2]
        s.add(mat,V,N.reshape(-1,3),np.c_[V[:,0]/t,V[:,2]/t],I); s.cbox((0,h*.4,0),(w-1.,h*.9,d-1.)); s.pop()
    def wire(s,a,b,sag=.6,r=.012,mat='rust',n=12):
        a=np.array(a,float);b=np.array(b,float); P=[a+(b-a)*k/n-np.array([0,sag*4*(k/n)*(1-k/n),0]) for k in range(n+1)]
        for i in range(n): s.log(P[i],P[i+1],r,mat,seg=4,cap=None)
    def write(s,path,texrel='../tex/'):
        """Один .gltf на участок 48×48 м (отсечение невидимого) + файл столкновений."""
        out=[]; keys=sorted({k[0] for k in s.m})
        for kk in keys:
            P=[]
            for (k,mat),L in sorted(s.m.items()):
                if k!=kk: continue
                o=0;I=[];
                for v,n,u,i in L: I.append(i+o); o+=len(v)
                P.append((mat,np.concatenate([x[0] for x in L]),np.concatenate([x[1] for x in L]),np.concatenate([x[2] for x in L]),np.concatenate(I)))
            f=f'{path}_{len(out)}.gltf'; gltf(f,P,texrel); out.append(os.path.basename(f))
        if s.col:
            q=np.array(s.col); v=q.reshape(-1,3); i=np.concatenate([np.arange(len(q))[:,None]*4+np.array(k) for k in ([0,1,2,0,2,3],)]).reshape(-1); gltf(path+'_col.gltf',[(None,v,None,None,i)],texrel)
        tri=sum(len(x[3])//3 for L in s.m.values() for x in L); print(os.path.basename(path),'участков',len(out),'треуг.',tri,'столкн.',len(s.col)*2); return out
def gltf(path,prims,texrel):
    b=bytearray(); BV=[];AC=[];M=[];TX=[];IM=[];PR=[]
    def acc(a,ct,ty,tgt,mm=False):
        while len(b)%4: b.append(0)
        d=a.tobytes(); BV.append(dict(buffer=0,byteOffset=len(b),byteLength=len(d),target=tgt)); b.extend(d); q=dict(bufferView=len(BV)-1,componentType=ct,count=len(a),type=ty)
        if mm: q.update(min=[float(x) for x in a.min(0)],max=[float(x) for x in a.max(0)])
        AC.append(q); return len(AC)-1
    for mat,v,n,u,i in prims:
        A=dict(POSITION=acc(v.astype('<f4'),5126,'VEC3',34962,True))
        if n is not None: A['NORMAL']=acc(n.astype('<f4'),5126,'VEC3',34962); A['TEXCOORD_0']=acc(u.astype('<f4'),5126,'VEC2',34962)
        p=dict(attributes=A,indices=acc(i.astype('<u4'),5125,'SCALAR',34963))
        if mat:
            t=T[mat][0]; k=len(IM); IM+= [dict(uri=texrel+t+x) for x in ('_d.jpg','_a.jpg','_n.jpg')]; TX+=[dict(source=k+j,sampler=0) for j in range(3)]
            M.append(dict(name=mat,pbrMetallicRoughness=dict(baseColorTexture=dict(index=k),metallicRoughnessTexture=dict(index=k+1),metallicFactor=1,roughnessFactor=1),normalTexture=dict(index=k+2),occlusionTexture=dict(index=k+1),doubleSided=mat in('iron','asbestos','linen'))); p['material']=len(M)-1
        PR.append(p)
    f=os.path.splitext(path)[0]+'.bin'; open(f,'wb').write(b); g=dict(asset=dict(version='2.0',generator='nol'),scene=0,scenes=[dict(nodes=[0])],nodes=[dict(mesh=0)],meshes=[dict(primitives=PR)],buffers=[dict(uri=os.path.basename(f),byteLength=len(b))],bufferViews=BV,accessors=AC)
    if M: g.update(materials=M,textures=TX,images=IM,samplers=[dict(magFilter=9729,minFilter=9987,wrapS=10497,wrapT=10497)])
    json.dump(g,open(path,'w'))
# ---------------- рельеф ----------------
def noise(n,size,scale,oct=5,seed=0,pers=.5):
    r=np.random.default_rng(seed); o=np.zeros((n,n)); a=1.;sm=0
    for k in range(oct):
        c=max(2,int(size/scale*2**k)+2); g=r.random((c+3,c+3)); x=np.linspace(0,c,n); i=np.minimum(x.astype(int),c); f=x-i; f=f*f*(3-2*f); A=g[i][:,i]*(1-f)[None,:]+g[i][:,i+1]*f[None,:]; B=g[i+1][:,i]*(1-f)[None,:]+g[i+1][:,i+1]*f[None,:]; o+=a*(A*(1-f)[:,None]+B*f[:,None]-.5); sm+=a*.5; a*=pers
    return o/sm
class Land:
    def __init__(s,size=256,n=1025,seed=1,amp=2.,scale=60):
        s.n,s.size=n,size; s.h=noise(n,size,scale,5,seed,.45)*amp+noise(n,size,3,3,seed+9)*.06; a=np.linspace(-size/2,size/2,n); s.x,s.z=np.meshgrid(a,a); s.w=np.zeros((4,n,n)); s.w[0]=1; s.rev=1; s.occ=np.zeros((n,n),bool); s.seed=seed
    def H(s,x,z):
        f=lambda q:min(max((q/s.size+.5)*(s.n-1),0),s.n-1.001); a,b=f(x),f(z); i,j=int(a),int(b); u,v=a-i,b-j; h=s.h; return float((h[j,i]*(1-u)+h[j,i+1]*u)*(1-v)+(h[j+1,i]*(1-u)+h[j+1,i+1]*u)*v)
    def dist(s,pts):
        d=np.full(s.h.shape,1e9)
        for a,b in zip(pts[:-1],pts[1:]):
            ax,az=a[:2];bx,bz=b[:2]; vx,vz=bx-ax,bz-az; t=np.clip(((s.x-ax)*vx+(s.z-az)*vz)/(vx*vx+vz*vz+1e-9),0,1); d=np.minimum(d,np.hypot(s.x-ax-vx*t,s.z-az-vz*t))
        return d
    def paint(s,l,a): s.w*=(1-a); s.w[l]+=a
    def path(s,pts,w,l,flat=.7,fade=1.5,rut=0):
        d=s.dist(pts); a=np.clip(1-(d-w/2)/fade,0,1); a=a*a*(3-2*a); from_=s.h.copy()
        try:
            from scipy.ndimage import gaussian_filter; sm=gaussian_filter(s.h,8/s.size*s.n/2)
        except ImportError: sm=s.h
        s.h=from_*(1-a*flat)+sm*a*flat
        if rut: s.h-=rut*np.exp(-((d-.85)/.22)**2)
        s.paint(l,a)
    def trench(s,pts,hw=.75,depth=1.5,berm=.38,side=0):
        d=s.dist(pts); base=s.h; b=berm*np.exp(-((d-hw-1.0)/.55)**2)*(1+.4*noise(s.n,s.size,2.5,3,int(abs(pts[0][0])*7)+3)); inside=d<hw
        s.berm=np.maximum(getattr(s,'berm',0),b); s.depth=np.maximum(getattr(s,'depth',0),depth*np.clip((hw+.30-d)/.34,0,1)); s.tr=np.maximum(getattr(s,'tr',0),np.clip(1-(d-hw-.2)/2.2,0,1)); s.occ|=d<hw+.9
    def ramp(s,end,prev,hw=.75,depth=1.5,L=4.8):
        """Пологий выход из торца траншеи (вызывать после trench, до dig)."""
        d=np.array(end[:2],float)-np.array(prev[:2],float); d/=np.linalg.norm(d); X=s.x-end[0];Z=s.z-end[1]; t=X*d[0]+Z*d[1]; o=np.abs(-X*d[1]+Z*d[0]); m=(t>-.3)&(t<L+1.2)
        s.depth=np.maximum(s.depth,np.where(m,depth*np.clip(1-t/L,0,1)*np.clip((hw+.30-o)/.34,0,1),0)); s.berm=np.where(m&(o<hw+.35),0,s.berm); s.tr=np.maximum(s.tr,np.where(m,np.clip(1-(o-hw)/1.5,0,1),0)); s.occ|=m&(o<hw+.8)
    def dig(s):
        """Применить все траншеи сразу (стыки без перемычек)."""
        if not hasattr(s,'depth'): return
        ins=s.depth>.35; ref=s.h; s.h=ref-s.depth+s.berm*(s.depth<=0); s.paint(1,s.tr*.9); s.w[:,ins]=np.array([0,1,0,0])[:,None]
    def crater(s,x,z,r,d,burn=True):
        q=np.hypot(s.x-x,s.z-z)/r; q=q*(1+.12*np.sin(np.arctan2(s.z-z,s.x-x)*5+x)); s.h+=np.where(q<1,-d*(1-q*q),0)+d*.32*np.exp(-((q-1.12)/.2)**2); a=np.clip(1.6-q,0,1); s.paint(2 if burn else 1,a)
    def save(s,path):
        n=s.n; s.w=np.maximum(s.w,0); s.w/=s.w.sum(0)+1e-9; w=np.floor(s.w*255+.5).astype(int); w[0]+=255-w.sum(0); w=np.clip(w,0,255).astype(np.uint8); base=float(s.h.min()); q=np.rint((s.h-base)*1024).astype(np.int64)
        p=np.zeros_like(q); p[0,1:]=q[0,:-1]; p[1:,0]=q[:-1,0]; p[1:,1:]=q[1:,:-1]+q[:-1,1:]-q[:-1,:-1]
        # первая строка: l=q[i-1], u=l, ul=u → l; первый столбец: l=q[i-n], u=q[i-n], ul=u → q[i-n]
        d=q-p; zz=((d<<1)^(d>>63)).astype(np.uint32)&0xffffffff; raw=b''.join(((zz>>(8*k))&255).astype(np.uint8).tobytes() for k in range(4))
        for l in range(4): v=w[l]; e=v.copy(); e[:,1:]=v[:,1:]-v[:,:-1]; raw+=e.tobytes()
        c=zlib.compressobj(9,zlib.DEFLATED,-15); z=c.compress(raw)+c.flush(); open(path,'wb').write(b'QTRN'+struct.pack('<IIfI',1,n,s.size,s.rev)+struct.pack('<IIIffff',5,n,1,1.,s.size,.5,.5)+struct.pack('<fII',base,len(raw),len(z))+z); print(os.path.basename(path),round(len(z)/1e6,2),'МБ')
