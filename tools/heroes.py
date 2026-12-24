# кот-бариста и гости: python heroes.py <куда> [имена...]
import sys, os, math, time
sys.path.insert(0, os.path.dirname(__file__))
from sculpt import *
OUT=sys.argv[1]; ONLY=sys.argv[2:]
INK='2a1626'; WHITE='fffaf2'; PINK='ff8fa4'; CHEEK='ff9aa0'
rz=lambda s,a:(0,0,s*a)

def tufts(s,col,pts,k=.03):   # пушистые прядки: (откуда, куда, толщина)
    for a,b,r in pts: s.add(cap(a,b,r,.014),col,k,fur=True)

def stripes(cols,masks):
    def fn(P,col):
        for f,c in zip(masks,cols):
            m=smooth(.008,-.008,f(P)); col=col*(1-m[...,None])+hx(c)*m[...,None]
        return col
    return fn
def stripe(a,b,r0,r1=.002): return chain([a,((a[0]+b[0])/2,(a[1]+b[1])/2,(a[2]+b[2])/2),b],[r1,r0,r1])

# ---------- голова ----------
def cat_head(fur,dark,cream,style='cat'):
    s=Sculpt()
    s.add(ell((0,.38,0),(.52,.43,.45)),fur,0,True)
    s.add(ell((0,.27,.06),(.56,.27,.38)),fur,.16,True)                 # широкие щёки
    for sx in(-1,1):
        s.add(ell((sx*.1,.225,.385),(.135,.1,.1)),cream,.07,True)       # подушечки под усами
        tufts(s,fur,[((sx*.4,.3,.08),(sx*.66,.26,.07),.085),((sx*.4,.22,.1),(sx*.63,.13,.09),.075),((sx*.34,.17,.12),(sx*.48,.04,.12),.06)],.06)
    s.add(ell((0,.17,.34),(.12,.085,.09)),cream,.07,True)              # подбородок
    s.add(ell((0,.3,.445),(.06,.04,.045)),PINK,.018)                    # носик
    tufts(s,fur,[((-.03,.73,.15),(-.11,.86,.25),.075),((.04,.75,.14),(.05,.88,.23),.07),((.09,.72,.13),(.17,.81,.22),.055)],.07)
    # мордочка и «очки» вокруг глаз
    s.decal(ell((0,.2,.36),(.24,.15,.2)),cream,.012)
    for sx in(-1,1):
        s.decal(ell((sx*.205,.425,.43),(.15,.165,.14),rz(sx,-.25)),cream,.03,.75)
        s.decal(ell((sx*.37,.27,.4),(.085,.05,.09)),CHEEK,.045,.75)     # румянец
    s.decal(ell((0,.45,.45),(.035,.17,.1)),cream,.02,.9)
    s.decal(ell((-.018,.318,.488),(.022,.012,.02)),'ffe4ea',.008)      # блик на носу
    for sx in(-1,1):
        for dx,dy in((.07,.24),(.12,.215),(.085,.19)): s.decal(ell((sx*dx,dy,.485),(.008,.008,.03)),dark,.004,.8)
    if style=='cat':
        m=[stripe((x*.8,.6,.45),(x*1.25,.8,.02),.03 if x else .04) for x in(-.14,0,.14)]
        for sx in(-1,1):
            m+= [stripe((sx*.62,.42,.0),(sx*.33,.45,.42),.028),stripe((sx*.62,.31,.0),(sx*.4,.33,.4),.022),stripe((sx*.4,.66,.22),(sx*.55,.5,.1),.03)]
        s.pat(stripes([dark]*len(m),m))
    return s
def ear(fur,dark,inner,h=.34,w=.2):
    s=Sculpt()
    s.add(chain([(0,-.04,0),(0,h*.55,-.01),(0,h,-.02)],[w,w*.55,.022]),fur,0,True)
    s.cut(ell((0,h*.4,w*.95),(w*.66,h*.62,w*.55)),.03)
    s.decal(ell((0,h*.34,w*.6),(w*.62,h*.55,w*.65)),inner,.012)
    s.decal(ell((0,h*.98,0),(w*.5,h*.16,w*.7)),dark,.03)
    for a,b in(((-.05,.02,.1),(-.01,.17,.13)),((.04,.01,.1),(.09,.12,.11)),((0,0,.11),(.02,.12,.15))): s.add(cap(a,b,.022,.002),WHITE,.012,True)
    return s

def cat_body(fur,dark,cream,apron,trim):
    s=Sculpt()
    s.add(ell((0,.27,0),(.43,.36,.36)),fur,0,True)
    s.add(cap((0,.28,0),(0,.68,0),.38,.24),fur,.14,True)
    for sx in(-1,1):
        s.add(ell((sx*.27,.2,.02),(.22,.2,.24)),fur,.07,True)                      # бёдра
        s.add(ell((sx*.25,.07,.3),(.13,.085,.17)),cream,.035,True)                  # задние лапки
        for t in(-.045,.045): s.cut(cap((sx*.25+t,.11,.5),(sx*.25+t,.1,.42),.008),.015)
    tufts(s,cream,[((x,.74,.2),(x*1.35,.6,.3-abs(x)*.3),.06) for x in(-.13,-.065,0,.065,.13)],.045)
    # фартук — настоящая «ткань» поверх шерсти
    base=s.parts[:]
    def body(P):
        d=None
        for f,c,k,fu in base[:4]:
            e=f(P)
            if d is None: d=e
            else:
                h=np.maximum(.1-np.abs(d-e),0)/.1; d=np.minimum(d,e)-h*h*.1*.25
        return d
    s.decal(inter(ell((0,.5,.34),(.2,.33,.2)),lambda P:body(P)-.012),cream,.008)
    skirt=rbox((0,.3,.34),(.31,.2,.3),.1); bib=rbox((0,.55,.34),(.17,.13,.3),.07)
    region=lambda P: np.minimum(skirt(P),bib(P))
    s.add(inter(grow(body,.022),region),apron,0)
    pocket=rbox((0,.27,.4),(.17,.085,.3),.05)
    s.add(inter(grow(body,.042),pocket),apron,.006)
    edge=lambda f,o,w: (lambda P: np.abs(f(P)+o)-w)
    s.decal(inter(edge(region,.022,.006),lambda P:-P[...,2]+.05,lambda P:-P[...,1]+.17),trim,.004)
    s.decal(inter(edge(pocket,.0,.012),lambda P:-P[...,2]+.05),trim,.004)
    # вышитая лапка на кармане
    s.decal(inter(ell((0,.248,.42),(.04,.034,.2)),lambda P:-P[...,2]+.2),trim,.004)
    for x,y in((-.047,.29),(-.017,.308),(.017,.308),(.047,.29)):
        s.decal(inter(ell((x,y,.42),(.014,.017,.2)),lambda P,:-P[...,2]+.2),trim,.004)
    for sx in(-1,1):
        s.add(chain(bez([(sx*.14,.66,.3),(sx*.24,.76,.18),(sx*.2,.8,-.1),(sx*.1,.66,-.3)]),[.022]*12),apron,.006)
        s.add(ell((sx*.14,.65,.318),(.028,.028,.016)),'ffd35a',0)
    # ошейник и бубенчик
    s.add(torus((0,.745,.02),.232,.036,(.14,0,0),(1,1,.95)),'e2394c',0)
    s.add(ell((0,.685,.31),(.066,.064,.06)),'ffc93c',0)
    s.decal(ell((0,.652,.37),(.052,.006,.04)),'6b3a10',.003); s.decal(ell((0,.648,.37),(.012,.014,.04)),'6b3a10',.003)
    s.decal(ell((-.022,.71,.36),(.014,.014,.03)),'fff6c8',.008)
    return s

def paw(fur,dark,cream):
    s=Sculpt()
    s.add(chain([(0,0,0),(0,-.16,.04),(0,-.3,.12)],[.11,.095,.1]),fur,0,True)
    s.add(ell((0,-.335,.15),(.125,.11,.13)),cream,.035,True)
    for t in(-.042,.042): s.cut(cap((t,-.36,.29),(t,-.42,.2),.007),.016)
    s.decal(ell((0,-.4,.21),(.05,.06,.05)),PINK,.006)
    for x,y in((-.075,-.36),(-.028,-.325),(.028,-.325),(.075,-.36)): s.decal(ell((x,y,.265),(.021,.023,.06)),PINK,.004)
    s.pat(stripes([dark,dark],[torus((0,-.09,.02),.1,.016),torus((0,-.18,.05),.095,.013)]))
    return s
def tail(fur,dark,cream):
    pts=bez([(0,0,0),(.42,-.02,-.2),(.72,.3,-.2),(.4,.62,-.08),(.68,.86,-.02)],18)
    s=Sculpt(); s.add(chain(pts,[.09+.035*math.sin(i/17*math.pi)+(.012 if i>12 else 0) for i in range(18)]),fur,0,True)
    tufts(s,cream,[(pts[-1],(pts[-1][0]+.09,pts[-1][1]+.08,pts[-1][2]),.07),(pts[-1],(pts[-1][0]-.02,pts[-1][1]+.12,pts[-1][2]),.06)],.05)
    s.decal(ell(tuple(pts[-1]),(.17,.15,.17)),cream,.02)
    s.pat(stripes([dark]*4,[torus(tuple(pts[i]),.1,.026,(math.atan2(0,1),0,math.atan2(-(pts[i+1][0]-pts[i-1][0]),(pts[i+1][1]-pts[i-1][1])))) for i in(5,8,11,13)]))
    return s

# ---------- глаза, рот, брови, усы ----------
def eye_parts(name,iris,iris2,rx=.105,ry=.128,star=False):
    """глаз с нарисованной радужкой и бликами (свет не печётся: он «мокрый» и всегда яркий)"""
    s=Sculpt(); s.add(ell((0,0,0),(rx,ry,.055)),INK,0)
    def fn(P,col):
        x=P[...,0]/rx; y=P[...,1]/ry; r=np.sqrt(x*x+y*y)
        col=np.broadcast_to(hx('1d0c1c'),P.shape).copy()
        g=smooth(-.95,.5,-y)[...,None]; ic=hx(iris)*(g)+hx(iris2)*(1-g)
        ir=smooth(.9,.84,r)[...,None]; col=col*(1-ir)+ic*ir
        top=(smooth(-.25,.75,y))[...,None]; col=col*(1-top*.82*ir)+hx('12061a')*top*.82*ir
        pu=smooth(.55,.47,np.sqrt((x/.95)**2+((y-.05)/1.05)**2))[...,None]; col=col*(1-pu)+hx('10040f')*pu
        cres=(smooth(.75,.68,r)*smooth(.42,.5,r)*smooth(.2,.55,-y))[...,None]; col=col+cres*(hx('ffe9b0')-col)*.55
        def dot(cx,cy,a,b): return smooth(1.08,.9,np.sqrt(((x-cx)/a)**2+((y-cy)/b)**2))[...,None]
        for cx,cy,a,b,al in((-.3,.38,.3,.27,1),(.33,-.3,.14,.13,1),(.12,-.52,.07,.06,.8),(-.5,.02,.07,.07,.7)):
            d=dot(cx,cy,a,b)*al; col=col*(1-d)+d
        return col
    s.pat(fn); return s
def arcs(y,up,w=.085,r=.017,col=INK,x=.205,z=0):
    s=Sculpt()
    for sx in(-1,1):
        s.add(chain(bez([(sx*x-w,y-up*.02,z),(sx*x,y+up*.085,z+.012),(sx*x+w,y-up*.02,z)],14),[r*.6]+[r]*12+[r*.6]),col,0)
    return s
def mouth_closed(y=.205,z=.487,col=INK):
    s=Sculpt()
    for sx in(-1,1): s.add(chain(bez([(0,y+.038,z+.004),(sx*.012,y-.02,z+.01),(sx*.06,y-.022,z),(sx*.095,y+.022,z-.028)],14),[.0085]*14),col,0)
    s.add(cap((0,y+.04,z+.004),(0,y+.07,z),.0075),col,0)
    return s
def mouth_open(y=.175,z=.452,sc=1.0):
    s=Sculpt()
    s.add(ell((0,y,z),(.07*sc,.075*sc,.04)),'6a1f35',0)
    s.add(ell((0,y-.038*sc,z+.018),(.046*sc,.032*sc,.032)),'ff6f86',.004)
    s.add(cap((-.066*sc,y+.052*sc,z+.014),(.066*sc,y+.052*sc,z+.014),.012),INK,0)
    return s
def whiskers(col=WHITE):
    s=Sculpt()
    for sx in(-1,1):
        for k,dy in enumerate((.05,-.005,-.06)):
            s.add(chain(bez([(sx*.19,.235+dy*.4,.47),(sx*.45,.27+dy*1.1,.46),(sx*.72,.21+dy*2.1,.3)],14),[.0065-.00038*i for i in range(14)]),col,0)
    return s

def run(name,sculpt,lo,hi,h,tris,size,light=True,occ=None):
    if ONLY and not any(name.startswith(o) for o in ONLY): return
    t0=time.time(); reset(); fx._tm.clear()
    others=[]
    if occ:
        for sc_,off in occ:
            g=sc_[0].mesh(sc_[1],sc_[2],.02,4000); g.data.transform(Matrix.Translation(B(off))); others.append(g)
    o=sculpt.mesh(lo,hi,h,tris)
    finish(o,sculpt.color,f'{OUT}/{name}',size,others,light)
    print(name,f'{time.time()-t0:.0f} с',flush=True)

# ---------- кот ----------
F,D_,C='f59b38','c9601c','ffeed4'
HEAD=(cat_head(F,D_,C),(-.75,-.05,-.55),(.75,1.05,.6))
run('cat_head',HEAD[0],HEAD[1],HEAD[2],.0075,30000,1024)
run('cat_ear',ear(F,D_,'ffaab4'),(-.25,-.25,-.25),(.25,.4,.25),.005,6000,512)
run('cat_body',cat_body(F,D_,C,'2f9a7c','f8e6c4'),(-.55,-.05,-.5),(.55,.9,.55),.0065,30000,1024,occ=[(HEAD,(0,.78,.02))])
run('cat_paw',paw(F,D_,C),(-.18,-.48,-.14),(.18,.13,.32),.0045,6000,512)
run('cat_tail',tail(F,D_,C),(-.15,-.25,-.4),(.95,1.1,.15),.0065,10000,512)
run('cat_eye',eye_parts('e','e08a1c','6b2f0c',.116,.142),(-.13,-.16,-.07),(.13,.16,.07),.0035,2500,256,light=False)
run('cat_shut',arcs(0,1,.085,.016),(-.32,-.06,-.05),(.32,.11,.05),.004,3000,128,light=False)
run('cat_closed',arcs(0,-.55,.085,.015),(-.32,-.08,-.05),(.32,.08,.05),.004,3000,128,light=False)
run('cat_mouth',mouth_closed(),(-.13,.13,.42),(.13,.3,.52),.0028,3000,128,light=False)
run('cat_open',mouth_open(),(-.1,.07,.39),(.1,.27,.5),.003,3000,256,light=False)
run('cat_whiskers',whiskers(),(-.76,.05,.27),(.76,.38,.52),.0045,5000,128,light=False)
run('cat_brows',arcs(0,.35,.05,.013,'a8501a',.2),(-.28,-.04,-.04),(.28,.06,.04),.0035,2000,128,light=False)

# ---------- гости: тело и голова одной фигурой, у каждого свой характер ----------
def base(fur,belly,fuzzy=True,head=True):
    s=Sculpt()
    s.add(ell((0,.24,0),(.34,.29,.29)),fur,0,fuzzy)
    s.add(cap((0,.26,0),(0,.58,0),.3,.2),fur,.11,fuzzy)
    for sx in(-1,1):
        s.add(ell((sx*.2,.06,.22),(.11,.072,.14)),fur,.035,fuzzy)
        s.add(chain([(sx*.2,.54,.04),(sx*.34,.4,.13),(sx*.27,.29,.27)],[.09,.075,.075]),fur,.03,fuzzy)
        s.add(ell((sx*.26,.28,.29),(.085,.075,.075)),belly,.022,fuzzy)
        for t in(-.035,.035):
            s.cut(cap((sx*.2+t,.1,.38),(sx*.2+t,.08,.32),.006),.012)
    s.decal(ell((0,.3,.27),(.19,.24,.18)),belly,.016)
    if head:
        s.add(ell((0,.94,0),(.43,.37,.37)),fur,.05,fuzzy)
        s.add(ell((0,.85,.05),(.45,.23,.31)),fur,.13,fuzzy)
    return s
def face(s,muzzle,nose,mouth=True):
    for sx in(-1,1):
        if muzzle: s.add(ell((sx*.068,.815,.325),(.095,.072,.075)),muzzle,.05,True)
        s.decal(ell((sx*.29,.845,.31),(.072,.043,.08)),CHEEK,.04,.75)
    if muzzle: s.decal(ell((0,.8,.3),(.17,.11,.17)),muzzle,.012)
    s.add(ell((0,.865,.39),(.046,.032,.034)),nose,.014)
    s.decal(ell((-.014,.878,.425),(.016,.009,.016)),'ffffff',.006,.85)
    if mouth:
        for sx in(-1,1): s.add(chain(bez([(0,.83,.402),(sx*.01,.782,.405),(sx*.05,.78,.392),(sx*.072,.815,.37)],10),[.0068]*10),INK,0)
def cears(s,col,inner):
    for sx in(-1,1):
        s.add(chain([(sx*.23,1.18,-.02),(sx*.31,1.32,-.02),(sx*.355,1.45,-.03)],[.14,.08,.012]),col,.04,True)
        s.decal(ell((sx*.29,1.3,.075),(.07,.12,.09),rz(sx,-.45)),inner,.012)
def rears(s,col,inner):
    for sx in(-1,1):
        s.add(ell((sx*.33,1.23,-.02),(.14,.14,.085)),col,.035,True)
        s.cut(ell((sx*.34,1.245,.07),(.08,.08,.04)),.02); s.decal(ell((sx*.34,1.245,.06),(.085,.085,.06)),inner,.012)
def scarf(s,col,col2,y=.66):
    s.add(torus((0,y,.02),.2,.058,(.1,0,0),(1.05,1,1)),col,0)
    s.add(chain([(.1,y,.22),(.15,y-.16,.3),(.17,y-.27,.31)],[.052,.058,.05]),col,.02)
    s.pat(stripes([col2,col2],[inter(rbox((0,y-.14,.3),(.5,.022,.3),.01),lambda P:-P[...,2]+.2),inter(rbox((0,y-.22,.3),(.5,.012,.3),.005),lambda P:-P[...,2]+.2)]))
def bowtie(s,col,y=.66,z=.24):
    for sx in(-1,1): s.add(ell((sx*.075,y,z),(.08,.055,.035),rz(sx,.25)),col,0)
    s.add(ell((0,y,z+.018),(.033,.038,.03)),col,0)
def tail_b(s,col,pts,r):
    s.add(chain(bez(pts,12),r),col,.03,True)

def gcat():
    s=base('9ea4bd','f1f2fa'); cears(s,'9ea4bd','ffb3bd'); face(s,'f1f2fa',PINK)
    tail_b(s,'9ea4bd',[(.2,.14,-.2),(.62,.1,-.1),(.5,.55,-.1)],[.08-.0025*i for i in range(12)])
    m=[stripe((x*.8,1.17,.33),(x*1.2,1.32,.02),.026) for x in(-.12,0,.12)]
    for sx in(-1,1): m+=[stripe((sx*.48,.96,0),(sx*.28,.98,.32),.02),stripe((sx*.47,.87,0),(sx*.33,.89,.3),.018)]
    s.pat(stripes(['646a86']*len(m),m)); scarf(s,'e5484d','fff1dc'); return s
def gblackcat():
    s=base('4d4266','8d7fb0'); cears(s,'4d4266','d49ae0'); face(s,'8d7fb0','ff9ac0')
    tail_b(s,'4d4266',[(.2,.14,-.2),(.66,.12,-.12),(.46,.62,-.1)],[.085-.003*i for i in range(12)])
    s.decal(inter(ell((0,1.17,.33),(.075,.075,.1)),lambda P:-ell((.035,1.19,.33),(.065,.065,.2))(P)),'ffe27a',.004)
    s.add(ell((0,1.29,-.02),(.3,.035,.3),(0,0,.12)),'3a1f66',0)
    s.add(chain([(0,1.3,-.02),(-.02,1.52,-.03),(.14,1.66,-.05)],[.16,.085,.012]),'3a1f66',.03)
    s.decal(torus((0,1.34,-.02),.15,.028,(0,0,.12)),'ffc93c',.005)
    s.add(torus((0,.67,0),.215,.05,(.06,0,0)),'7a3ab8',0); s.add(ell((0,.64,.27),(.05,.05,.03)),'ffd35a',0); return s
def gdog():
    s=base('dba463','fff0d4'); face(s,'fff0d4',INK)
    for sx in(-1,1): s.add(chain([(sx*.33,1.18,-.02),(sx*.49,1.02,.02),(sx*.5,.83,.05)],[.08,.12,.095]),'8d5a36',.015,True)
    s.decal(ell((.17,.99,.3),(.14,.15,.18)),'8d5a36',.012)
    s.add(ell((0,.752,.39),(.045,.055,.022),(.35,0,0)),'ff6f86',0); s.decal(cap((0,.8,.42),(0,.74,.43),.004),'c23a5a',.004)
    tail_b(s,'dba463',[(.18,.16,-.24),(.46,.3,-.2),(.4,.56,-.16)],[.07-.002*i for i in range(12)])
    s.add(torus((0,.665,.01),.205,.04,(.12,0,0)),'2e7dd6',0); s.add(chain([(0,.65,.215),(0,.54,.3)],[.085,.008]),'2e7dd6',.03)
    s.pat(stripes(['ffffff']*5,[ell((x,y,z),(.018,.018,.05)) for x,y,z in((-.05,.62,.27),(.05,.63,.27),(0,.57,.31),(-.13,.66,.21),(.13,.66,.21))])); return s
def gbunny():
    s=base('f7f0ea','ffffff'); face(s,'ffffff',PINK)
    s.add(chain([(-.15,1.22,-.02),(-.2,1.5,-.03),(-.22,1.73,-.04)],[.09,.125,.075]),'f7f0ea',.045,True)
    s.add(chain([(.15,1.22,-.02),(.24,1.5,-.02),(.41,1.52,.06),(.46,1.34,.1)],[.09,.11,.095,.06]),'f7f0ea',.04,True)
    s.decal(ell((-.2,1.52,.1),(.06,.21,.1),(0,0,.1)),'ffb3c4',.015); s.decal(ell((.23,1.44,.1),(.055,.14,.1),(0,0,-.3)),'ffb3c4',.015)
    for sx in(-1,1): s.add(ell((-.24+sx*.07,1.28,.12),(.08,.05,.035),rz(sx,.4)),'ff6f9f',0)
    s.add(ell((-.24,1.28,.14),(.03,.033,.028)),'ff4f87',0)
    s.add(rbox((0,.76,.388),(.038,.026,.012),.008),'ffffff',0); s.cut(cap((0,.79,.41),(0,.73,.41),.003),.006)
    s.add(ell((0,.2,-.3),(.13,.13,.12)),'ffffff',.025,True)
    s.add(torus((0,.665,.01),.205,.032,(.1,0,0)),'ffb6cc',0); return s
def gbear():
    s=base('a9693f','e9c69b'); rears(s,'a9693f','e9c69b'); face(s,'e9c69b',INK)
    sw=inter(grow(cap((0,.26,0),(0,.58,0),.3,.2),.022),rbox((0,.43,0),(.5,.21,.5),.02))
    s.add(sw,'3f9d6a',0)
    for sx in(-1,1): s.add(chain([(sx*.2,.55,.04),(sx*.33,.42,.12),(sx*.29,.33,.23)],[.11,.096,.09]),'3f9d6a',.015)
    s.add(torus((0,.64,0),.19,.04),'2f7d52',0)
    s.pat(stripes(['f4d35e','f4d35e'],[inter(rbox((0,.44,0),(.6,.022,.6),.008),lambda P:-grow(cap((0,.26,0),(0,.58,0),.3,.2),.012)(P)),inter(rbox((0,.37,0),(.6,.011,.6),.004),lambda P:-grow(cap((0,.26,0),(0,.58,0),.3,.2),.012)(P))]))
    def knit(P,col):
        sweat=smooth(.02,0,np.abs(sw(P)))[...,None]; k=(np.sin(P[...,0]*190)*np.sin(P[...,1]*120))[...,None]; return col*(1+.07*k*sweat)
    s.pat(knit); return s
def gpanda():
    s=base('f8f6f2','ffffff'); rears(s,'342536','4a3650'); face(s,'ffffff',INK)
    for sx in(-1,1):
        s.decal(ell((sx*.165,.97,.32),(.11,.14,.18),rz(sx,-.55)),'342536',.006)
        s.decal(chain([(sx*.2,.54,.04),(sx*.34,.4,.13),(sx*.27,.29,.27)],[.11,.095,.095]),'342536',.008)
        s.decal(ell((sx*.2,.07,.22),(.14,.11,.17)),'342536',.008)
    s.decal(rbox((0,.55,0),(.5,.09,.5),.03),'342536',.01)
    s.add(chain([(.27,.2,.33),(.31,.62,.34)],[.028,.024]),'7cc144',0)
    for y in(.33,.48): s.add(torus((.27+.04*(y-.2)/.42,y,.33+.01*(y-.2)/.42),.027,.009),'5a9a30',0)
    for p,a in(((.38,.62,.34),-.9),((.24,.65,.34),.9),((.33,.69,.33),-.2)): s.add(ell(p,(.035,.09,.016),(0,0,a)),'9ad65a',0)
    s.add(cap((-.04,1.3,.02),(-.03,1.4,.04),.012),'5a9a30',0); s.add(ell((.04,1.42,.04),(.09,.035,.05),(0,0,.45)),'9ad65a',0); return s
def gfrog():
    s=base('6cc24a','e8f7b8',False)
    for sx in(-1,1):
        s.add(ell((sx*.21,1.23,.08),(.16,.16,.15)),'6cc24a',.05)
        s.decal(ell((sx*.21,1.25,.21),(.11,.11,.09)),'fdfff0',.005)
        s.decal(ell((sx*.29,.87,.31),(.075,.045,.09)),'ff8f8a',.035,.7)
        s.decal(ell((sx*.035,.99,.37),(.009,.012,.03)),'2c5a20',.004)
    s.add(chain(bez([(-.22,.89,.305),(-.1,.775,.375),(.1,.775,.375),(.22,.89,.305)],16),[.011]*16),'2c5a20',0)
    for x,y,z in((-.3,1.05,.14),(.34,.99,.13),(-.22,.5,.2),(.24,.44,.22)): s.decal(ell((x,y,z),(.05,.04,.14)),'4ea336',.008)
    s.add(ell((0,1.36,-.03),(.3,.028,.3),(0,0,-.08)),'e8c46a',0); s.add(ell((0,1.39,-.03),(.15,.11,.15)),'e8c46a',.02)
    s.decal(torus((0,1.4,-.03),.14,.03,(0,0,-.08)),'e5484d',.005)
    s.pat(lambda P,col: col*(1+.1*(np.sin(P[...,0]*150)*np.sin(P[...,2]*150)*smooth(1.33,1.36,P[...,1]))[...,None]))
    return s
def gowl():
    s=base('8d62a6','eddcf7')
    for sx in(-1,1):
        s.add(chain([(sx*.26,1.2,0),(sx*.42,1.38,-.02),(sx*.49,1.5,-.03)],[.11,.05,.008]),'8d62a6',.04,True)
        s.decal(ell((sx*.165,.975,.31),(.165,.175,.2)),'fbeccb',.008)
        s.add(chain([(sx*.3,.55,0),(sx*.42,.36,.02),(sx*.36,.16,.02)],[.1,.09,.03]),'6f4688',.012,True)
        s.decal(ell((sx*.29,.85,.33),(.06,.036,.08)),CHEEK,.035,.6)
        s.add(torus((sx*.165,.975,.395),.108,.012,(math.pi/2,0,0),(1,1,1.1)),'c9922c',0)
    s.add(cap((-.055,.99,.41),(.055,.99,.41),.01),'c9922c',0)
    s.add(chain([(0,.9,.38),(0,.855,.44),(0,.81,.405)],[.055,.035,.006]),'ffae2e',.006)
    def feathers(P,col):
        m=smooth(.02,-.02,ell((0,.32,.27),(.2,.25,.18))(P))
        u=P[...,0]*13; v=P[...,1]*13; u=u+.5*(np.floor(v)%2); d=np.sqrt((u-np.floor(u)-.5)**2+(v-np.floor(v)-.72)**2)
        sc=smooth(.09,.02,np.abs(d-.36))*(v-np.floor(v)<.72)
        return col*(1-(sc*m)[...,None]*.28)
    s.pat(feathers); bowtie(s,'2e7dd6',.66,.25); return s
def galien():
    s=base('5fd6c6','d2fff6',False)
    for sx in(-1,1):
        s.add(chain(bez([(sx*.14,1.26,0),(sx*.17,1.48,0),(sx*.33,1.55,.03)],10),[.028]*10),'5fd6c6',.04); s.add(ell((sx*.34,1.56,.03),(.075,.075,.075)),'ffd84a',.008)
        s.decal(ell((sx*.29,.855,.31),(.07,.042,.09)),'ff9ac0',.035,.8)
        for dx,dy in((.25,.9),(.31,.92),(.29,.875)): s.decal(ell((sx*dx,dy,.33),(.01,.01,.09)),'2f9d90',.004)
    s.add(chain(bez([(-.07,.812,.372),(-.03,.775,.4),(.03,.775,.4),(.07,.812,.372)],12),[.008]*12),'1f5a55',0)
    s.add(torus((0,.66,0),.2,.038),'8a6ae8',0)
    s.decal(inter(ell((0,.42,.3),(.075,.075,.15)),lambda P:-P[...,2]+.15),'ffd84a',.004)
    s.decal(inter(ell((0,.42,.3),(.028,.028,.15)),lambda P:-P[...,2]+.15),'ff7ab0',.004)
    return s
def gghost():
    s=Sculpt(); c='eef1ff'
    s.add(cap((0,.45,0),(0,.93,0),.4,.37),c,0)
    for i in range(7):
        a=i*math.tau/7+.25; s.add(cap((math.cos(a)*.26,.42,math.sin(a)*.24),(math.cos(a)*.34,.13,math.sin(a)*.3),.17,.055),c,.085)
    for sx in(-1,1):
        s.add(chain([(sx*.34,.62,.06),(sx*.5,.55,.14),(sx*.55,.62,.18)],[.1,.07,.055]),c,.05)
        s.decal(ell((sx*.27,.83,.33),(.072,.043,.09)),CHEEK,.035,.8)
    s.add(ell((0,.79,.362),(.05,.065,.03)),'4a2448',.008); s.decal(ell((0,.765,.4),(.03,.02,.03)),'ff7f98',.006)
    s.add(ell((.08,1.31,0),(.2,.028,.2),(0,0,-.2)),'3b2a5a',0); s.add(cap((.09,1.33,0),(.12,1.47,0),.115,.125),'3b2a5a',.01)
    s.decal(torus((.094,1.355,0),.12,.026,(0,0,-.2)),'ff7ab0',.004)
    bowtie(s,'ff5f7e',.55,.39)
    s.pat(lambda P,col: col*(1-.14*smooth(.6,.1,P[...,1]))[...,None]+hx('a9b6ff')*(.14*smooth(.6,.1,P[...,1]))[...,None])
    return s

GUESTS={'cat':(gcat,'7ab648','2d5e18'),'blackcat':(gblackcat,'d8e23a','4a7a10'),'dog':(gdog,'9a5a2a','35170a'),'bunny':(gbunny,'e0507a','5a1030'),
 'bear':(gbear,'8a4a20','2e1406'),'panda':(gpanda,'6a4a3a','1c0c08'),'frog':(gfrog,'c8a828','4a3404'),'owl':(gowl,'f0a020','6a2a04'),'alien':(galien,'9a6af0','2a0a6a'),'ghost':(gghost,'5a8ae8','101c5a')}
EYES={'frog':[(-.21,1.255,.225),(.21,1.255,.225)],'alien':[(-.165,.97,.345),(.165,.97,.345),(0,1.16,.33)],'ghost':[(-.145,.96,.372),(.145,.96,.372)]}
for name,(fn,i1,i2) in GUESTS.items():
    run('g_'+name,fn(),(-.72,-.05,-.55),(.72,1.85,.6),.008,34000,1024)
    run('e_'+name,eye_parts('e',i1,i2,.079,.097),(-.09,-.11,-.07),(.09,.11,.07),.0028,2000,256,light=False)
run('g_shut',arcs(0,1,.062,.012,INK,.0),(-.09,-.05,-.04),(.09,.09,.04),.0035,800,64,light=False)

# ---------- шляпы кота ----------
def hats():
    b=Sculpt(); b.add(ell((.05,.83,-.02),(.33,.12,.31),(0,0,-.16)),'e8434f',0); b.add(torus((.03,.775,-.02),.19,.035,(0,0,-.16)),'b92c3a',.01); b.add(cap((.085,.93,-.02),(.11,1.02,-.02),.025),'b92c3a',.015)
    run('hat_beret',b,(-.35,.65,-.4),(.45,1.1,.4),.006,6000,512)
    c=Sculpt(); c.add(cap((0,.78,-.04),(0,.96,-.04),.23,.21),WHITE,0); c.add(ell((0,1.08,-.04),(.27,.17,.26)),WHITE,.03)
    for x in(-.19,0,.19): c.add(ell((x,1.07,.02 if x else -.04),(.15,.15,.16)),WHITE,.045)
    c.decal(torus((0,.81,-.04),.23,.02),'d8d2e8',.005)
    for x in(-.13,-.045,.045,.13): c.cut(cap((x,.82,.21),(x,.93,.2),.006),.015)
    run('hat_chef',c,(-.45,.55,-.4),(.45,1.3,.35),.0065,8000,512)
    k=Sculpt(); base_=inter(torus((0,.86,-.02),.19,.055,(0,0,0),(1,1.7,1)),lambda P:-P[...,1]+.8)
    k.add(base_,'ffc93c',0)
    for i in range(6):
        a=i*math.tau/6+math.pi/2; x,z=math.cos(a)*.19,math.sin(a)*.19-.02
        k.add(cap((x,.9,z),(x*1.08,1.06,z*1.05),.045,.008),'ffc93c',.025); k.add(ell((x*1.09,1.075,z*1.05),(.028,.028,.028)),'fff2b8',.004)
        k.decal(ell((math.cos(a)*.245,.87,math.sin(a)*.245-.02),(.035,.04,.035)),('e8434f','3aa0ff')[i%2],.005)
    run('hat_crown',k,(-.3,.7,-.35),(.3,1.15,.3),.005,7000,512)
    w=Sculpt(); w.add(ell((0,.79,-.03),(.48,.035,.46),(.04,0,-.05)),'4a2a80',0)
    w.add(chain([(0,.8,-.03),(0,1.06,-.04),(.07,1.3,-.06),(.25,1.4,-.08)],[.25,.15,.07,.012]),'5b35a0',.04)
    w.decal(torus((0,.86,-.03),.23,.035,(0,0,-.05)),'ffc93c',.005)
    w.decal(rbox((0,.865,.21),(.05,.045,.08),.008),'fff2b8',.004); w.decal(rbox((0,.865,.21),(.022,.02,.09),.004),'5b35a0',.003)
    for p in((-.11,1.0,.13),(.1,1.1,.07),(.02,1.22,.03)): w.decal(ell(p,(.022,.022,.08)),'ffe27a',.004)
    run('hat_witch',w,(-.55,.7,-.55),(.55,1.45,.5),.006,9000,512)
hats()
