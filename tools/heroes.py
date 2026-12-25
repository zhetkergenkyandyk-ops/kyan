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
    from PIL import Image
    Image.open(f'{OUT}/{name}.png').convert('RGB').save(f'{OUT}/{name}.jpg',quality=92,subsampling=0); os.remove(f'{OUT}/{name}.png')   # в игре — jpg: в восемь раз меньше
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


# ---------- новые гости ----------
def snout(s,col,nose,y=.83,z=.38,r=(.13,.095,.1)):
    s.add(ell((0,y,z),r),col,.05,True); s.add(ell((0,y+.045,z+r[2]*.86),(.05,.034,.032)),nose,.012)
    s.decal(ell((-.014,y+.058,z+r[2]+.015),(.015,.009,.015)),'ffffff',.006,.85)
    for sx in(-1,1): s.add(chain(bez([(0,y-.005,z+r[2]),(sx*.012,y-.045,z+r[2]+.004),(sx*.045,y-.047,z+r[2]-.012),(sx*.066,y-.018,z+r[2]-.035)],10),[.0068]*10),INK,0)
def cheeks(s,y=.845,x=.29,z=.31):
    for sx in(-1,1): s.decal(ell((sx*x,y,z),(.072,.043,.08)),CHEEK,.04,.75)
def bushy(s,col,tip,pts=None,r=None):
    pts=bez(pts or [(.22,.14,-.2),(.7,.12,-.18),(.68,.62,-.14),(.44,.78,-.12)],14)
    s.add(chain(pts,r or [.08+.1*math.sin(i/13*math.pi)*.9 for i in range(14)]),col,.03,True)
    s.decal(ell(tuple(pts[-1]),(.17,.17,.17)),tip,.02)
def apron_g(s,col,trim,y=.32):
    front=lambda P:-P[...,2]+.1
    reg=rbox((0,y,.3),(.2,.17,.3),.07)
    s.decal(inter(reg,front),col,.004)                                   # фартук
    s.decal(inter(rbox((0,y-.05,.3),(.11,.06,.3),.025),front),trim,.004)  # карман
    for sx in(-1,1): s.decal(inter(cap((sx*.13,y+.15,.25),(sx*.19,y+.33,.15),.022),front),col,.004)
def gfox():
    s=base('f0782c','fff1dc'); cears(s,'f0782c','fff1dc'); cheeks(s)
    for sx in(-1,1):
        s.decal(chain([(sx*.31,1.36,0),(sx*.36,1.46,-.02)],[.09,.05]),'3a1c10',.015)
        tufts(s,'fff1dc',[((sx*.3,.86,.16),(sx*.55,.78,.14),.1)],.05); s.decal(ell((sx*.27,.82,.27),(.17,.1,.16)),'fff1dc',.015)
    snout(s,'fff1dc',INK,.825,.37,(.11,.085,.12)); bushy(s,'f0782c','fff1dc')
    scarf(s,'3f8f86','fff1dc'); return s
def graccoon():
    s=base('8f8a94','e8e4ea'); cears(s,'8f8a94','4a4050'); cheeks(s)
    for sx in(-1,1):
        s.decal(ell((sx*.175,.955,.33),(.17,.11,.18),rz(sx,-.35)),'3a3040',.01)
        s.decal(ell((sx*.16,1.06,.32),(.11,.04,.16),rz(sx,.25)),'f6f2f6',.008)
    snout(s,'f6f2f6',INK); s.decal(ell((0,1.08,.34),(.03,.12,.12)),'5a5060',.01)
    bushy(s,'8f8a94','3a3040')
    s.pat(stripes(['3a3040']*3,[torus((x,y,-.15),.16,.035,(0,0,-.9)) for x,y in((.56,.22),(.7,.45),(.6,.66))]))
    bowtie(s,'5ad1a0'); return s
def ghedgehog():
    s=base('e8c59a','fff0da'); cheeks(s)
    rng=np.random.default_rng(3)
    for i in range(70):
        a=rng.uniform(-math.pi,math.pi); e=rng.uniform(-.35,1.45)
        d=(math.cos(e)*math.sin(a),math.sin(e),math.cos(e)*math.cos(a))
        if d[2]>.35 and d[1]<.75: continue
        c=(0,.92,-.04) if i%3 else (0,.45,-.1)
        if c[1]<.6 and d[2]>-.1: continue
        r=.36 if c[1]>.6 else .28
        p0=(c[0]+d[0]*r,c[1]+d[1]*r,c[2]+d[2]*r); p1=(c[0]+d[0]*(r+.2),c[1]+d[1]*(r+.2)-.03,c[2]+d[2]*(r+.2))
        s.add(cap(p0,p1,.07,.006),('7a5236','93663f','5f3e2a')[i%3],.02)
    for sx in(-1,1): s.add(ell((sx*.27,1.2,.12),(.085,.085,.05)),'e8c59a',.02); s.decal(ell((sx*.27,1.2,.16),(.05,.05,.04)),'ffb3a8',.008)
    snout(s,'fff0da',INK,.83,.39,(.1,.08,.12))
    s.add(ell((.16,1.3,.05),(.11,.1,.1)),'e8434f',.0); s.decal(ell((.16,1.4,.06),(.05,.03,.05)),'5a9a30',.004)
    return s
def gpenguin():
    s=base('2b3350','ffffff',False)
    s.decal(ell((0,.36,.26),(.24,.34,.2)),'ffffff',.012)
    for sx in(-1,1):
        s.decal(ell((sx*.14,.95,.33),(.165,.18,.14)),'ffffff',.006); s.add(chain([(sx*.28,.55,0),(sx*.46,.4,.06),(sx*.5,.26,.12)],[.09,.075,.03]),'2b3350',.02)
        s.add(ell((sx*.2,.02,.3),(.12,.05,.14)),'ffa51e',.01)
    s.decal(ell((0,.86,.34),(.2,.11,.16)),'ffffff',.008); cheeks(s,.85,.27,.33)
    s.add(chain([(0,.87,.36),(0,.845,.46),(0,.83,.49)],[.085,.04,.008]),'ffa51e',.006)
    s.add(cap((-.02,1.29,.02),(.04,1.42,.02),.03,.008),'2b3350',.02)
    scarf(s,'ff5f7e','ffe0e8'); return s
def gkoala():
    s=base('a7adba','eef0f4'); cheeks(s)
    for sx in(-1,1):
        s.add(ell((sx*.45,1.14,-.04),(.2,.19,.09)),'a7adba',.035,True); s.cut(ell((sx*.46,1.15,.05),(.12,.11,.045)),.02); s.decal(ell((sx*.46,1.15,.04),(.14,.13,.08)),'f4dfe4',.012)
        tufts(s,'ffffff',[((sx*.5,1.06,.03),(sx*.66,.98,.03),.05)],.03)
    s.add(ell((0,.87,.39),(.075,.105,.06)),'3a3040',.015); s.decal(ell((-.025,.91,.445),(.022,.015,.02)),'ffffff',.008,.8)
    for sx in(-1,1): s.add(chain(bez([(0,.762,.39),(sx*.02,.74,.39),(sx*.05,.745,.38),(sx*.07,.772,.36)],10),[.0068]*10),INK,0)
    s.add(cap((.26,.3,.3),(.4,.68,.32),.016),'7a5a3a',0)
    for p,a in(((.44,.7,.32),-.9),((.33,.68,.32),.9),((.41,.76,.32),-.2),((.36,.56,.33),1.2)): s.add(ell(p,(.032,.08,.014),(0,0,a)),'6fbf5a',0)
    return s
def gtiger():
    s=base('f79a2a','fff0d8'); rears(s,'f79a2a','fff0d8'); face(s,'fff0d8','e86a7a')
    tail_b(s,'f79a2a',[(.2,.14,-.2),(.64,.1,-.14),(.54,.6,-.1)],[.085-.002*i for i in range(12)])
    m=[stripe((x,1.14,.3),(x*1.3,1.33,.02),.032) for x in(-.13,0,.13)]
    for sx in(-1,1): m+=[stripe((sx*.47,.99,0),(sx*.28,1.0,.31),.028),stripe((sx*.47,.88,0),(sx*.33,.89,.29),.022),stripe((sx*.36,.45,0),(sx*.18,.46,.27),.026),stripe((sx*.33,.33,0),(sx*.2,.33,.25),.022)]
    s.pat(stripes(['4a2418']*len(m),m)); bowtie(s,'3a6adf'); return s
def glion():
    s=base('e8a94a','ffe9c0')
    for i in range(15):
        a=i*math.tau/15; s.add(ell((math.cos(a)*.43,.95+math.sin(a)*.4,-.06),(.16,.16,.13)),('b5622a','c97330')[i%2],.035,True)
    rears(s,'e8a94a','ffe9c0'); face(s,'ffe9c0','7a3a2a')
    tail_b(s,'e8a94a',[(.2,.12,-.22),(.6,.06,-.2),(.62,.4,-.12)],[.04]*12); s.add(ell((.62,.43,-.12),(.09,.11,.09)),'b5622a',.02,True)
    s.add(torus((0,1.33,.02),.11,.025,(0,0,.1)),'ffc93c',0)
    for i in(-1,0,1): s.add(cap((i*.09,1.34,.11),(i*.11,1.45,.13),.028,.006),'ffc93c',.008)
    return s
def gpig():
    s=base('ffabb8','ffd4da',False); cears(s,'ffabb8','f57e98'); cheeks(s)
    s.add(ell((0,.855,.39),(.12,.085,.07)),'ff8fa8',.012)
    for sx in(-1,1): s.decal(ell((sx*.043,.857,.462),(.018,.03,.03)),'a83a58',.004)
    s.add(chain(bez([(-.06,.742,.345),(-.02,.715,.36),(.02,.715,.36),(.06,.742,.345)],12),[.0062]*12),'8a2a48',0)
    s.add(chain([(.1*math.cos(i*.7)*.7+.0,.3+.1*math.sin(i*.7)*.8,-.32-i*.012) for i in range(14)],[.026]*14),'f57e98',.01)
    apron_g(s,'3aa06a','fff1dc'); s.add(torus((0,.665,.01),.205,.03,(.1,0,0)),'3aa06a',0); return s
def gmouse():
    s=base('c8bfd0','f6f0f8'); cheeks(s)
    for sx in(-1,1):
        s.add(ell((sx*.38,1.28,-.04),(.24,.24,.07)),'c8bfd0',.025,True); s.cut(ell((sx*.39,1.29,.04),(.17,.17,.035)),.02); s.decal(ell((sx*.39,1.29,.03),(.19,.19,.07)),'ffb8c8',.012)
    face(s,'f6f0f8','ff7f98')
    for sx in(-1,1):
        for dy in(.02,-.03): s.add(chain(bez([(sx*.1,.82+dy*.3,.39),(sx*.27,.83+dy,.4),(sx*.46,.8+dy*2.2,.3)],10),[.0052]*10),'7a6a80',0)
    s.add(rbox((0,.77,.39),(.033,.028,.012),.007),'ffffff',0); s.cut(cap((0,.8,.41),(0,.74,.41),.003),.005)
    s.add(chain(bez([(.2,.12,-.24),(.7,.04,-.2),(.72,.4,-.05),(.52,.46,.08)],16),[.028-.0011*i for i in range(16)]),'ffb8c8',.01)
    s.add(cap((-.09,.3,.35),(.09,.3,.35),.075,.075),'ffd34d',0)
    for x,y in((-.05,.32),(.06,.28),(.01,.35)): s.cut(ell((x,y,.425),(.022,.022,.022)),.004)
    return s
def ghamster():
    s=base('f4b45c','fff4e2'); rears(s,'f4b45c','ffb8a8'); cheeks(s,.84,.33,.31)
    for sx in(-1,1): s.add(ell((sx*.27,.83,.16),(.22,.17,.2)),'fff4e2',.07,True)
    face(s,'fff4e2',PINK)
    s.decal(ell((0,1.22,.22),(.09,.14,.2)),'fff4e2',.02)
    s.add(ell((0,.31,.34),(.07,.095,.045)),'b5763a',0); s.decal(ell((0,.37,.36),(.08,.04,.06)),'7a4a24',.004)
    return s
def gsheep():
    s=base('f8f2e8','ffffff')
    for i in range(46):
        a=i*2.39996; y=1-2*(i+.5)/46; r=math.sqrt(1-y*y); d=(math.cos(a)*r,y,math.sin(a)*r)
        if not(d[2]>.3 and d[1]<.55): s.add(ell((d[0]*.4,.95+d[1]*.34,d[2]*.33-.04),(.12,.12,.12)),'f8f2e8',.02,True)
        if i%2 and not(d[2]>.45): s.add(ell((d[0]*.31,.38+d[1]*.27,d[2]*.25-.03),(.1,.1,.1)),'f8f2e8',.02,True)
    s.decal(ell((0,.91,.32),(.29,.25,.2)),'6a5466',.01)
    for sx in(-1,1):
        s.add(chain([(sx*.34,1.02,.06),(sx*.52,.98,.1),(sx*.62,.88,.1)],[.075,.085,.045]),'6a5466',.015); s.decal(ell((sx*.52,.97,.17),(.08,.04,.05),rz(sx,-.4)),'e8a0b0',.008)
    face(s,'8a7486','ff9ab0'); s.add(torus((0,.66,.01),.21,.032,(.1,0,0)),'e8434f',0); s.add(ell((0,.63,.26),(.055,.055,.05)),'ffc93c',0); return s
def gcow():
    s=base('f8f6f2','ffffff',False); face(s,None,INK,False)
    s.add(ell((0,.81,.33),(.2,.12,.13)),'ffc0c8',.04)
    for sx in(-1,1):
        s.decal(ell((sx*.07,.83,.47),(.022,.03,.04)),'a8506a',.004)
        s.add(chain([(sx*.33,1.14,-.02),(sx*.48,1.1,0),(sx*.6,1.13,.02)],[.07,.08,.02]),'f8f6f2',.02); s.decal(ell((sx*.47,1.1,.07),(.09,.045,.04)),'ffc0c8',.008)
        s.add(chain([(sx*.19,1.25,-.02),(sx*.27,1.37,-.02),(sx*.24,1.46,0)],[.055,.04,.012]),'e8cf9a',.01)
    s.add(chain(bez([(-.07,.765,.455),(-.03,.74,.47),(.03,.74,.47),(.07,.765,.455)],10),[.0068]*10),INK,0)
    for c_,r in(((-.24,1.11,.23),(.14,.13,.16)),((.31,.9,.18),(.1,.12,.14)),((-.2,.42,.22),(.12,.11,.14)),((.24,.24,.1),(.14,.12,.18)),((.05,1.27,-.1),(.15,.1,.2))):
        s.decal(ell(c_,r),'3a2a3a',.006)
    s.add(torus((0,.66,.01),.215,.036,(.1,0,0)),'3a8ae0',0); s.add(ell((0,.62,.265),(.065,.07,.05)),'ffc93c',0); return s
def gmonkey():
    s=base('8a5634','e8bf94'); cheeks(s)
    for sx in(-1,1):
        s.add(ell((sx*.45,.96,-.03),(.15,.16,.07)),'8a5634',.025); s.cut(ell((sx*.47,.96,.035),(.09,.1,.035)),.015); s.decal(ell((sx*.47,.96,.03),(.11,.12,.06)),'e8bf94',.01)
        s.decal(ell((sx*.14,.97,.32),(.15,.16,.16)),'f2cda4',.012)
    s.decal(ell((0,.83,.33),(.26,.15,.18)),'f2cda4',.012)
    s.add(ell((0,.81,.34),(.17,.11,.09)),'f2cda4',.05)
    for sx in(-1,1):
        s.decal(ell((sx*.026,.852,.43),(.012,.016,.02)),'4a2414',.004)
        s.add(chain(bez([(0,.772,.428),(sx*.04,.765,.42),(sx*.08,.782,.4),(sx*.105,.815,.37)],10),[.0075]*10),INK,0)
    tufts(s,'8a5634',[((-.02,1.26,.06),(-.08,1.4,.1),.06),((.04,1.27,.05),(.07,1.42,.08),.055)],.05)
    tail_b(s,'8a5634',[(.2,.14,-.24),(.75,.05,-.15),(.72,.75,-.1),(.48,.6,-.1)],[.045]*12)
    for i in range(3): s.add(chain(bez([(.27,.25,.34),(.36+i*.03,.28+i*.04,.4),(.4+i*.03,.42+i*.02,.36)],8),[.028,.038,.042,.042,.04,.034,.028,.016]),('ffd84a','f5c830','ffe36a')[i],.004)
    return s
def gelephant():
    s=base('a8b4d8','dfe6fa',False); cheeks(s,.86,.3,.32)
    for sx in(-1,1):
        s.add(ell((sx*.52,.98,-.08),(.25,.32,.06),(0,sx*.25,0)),'a8b4d8',.02); s.decal(ell((sx*.55,.98,-.02),(.19,.25,.08)),'f4b8cc',.015)
        s.add(chain([(sx*.09,.79,.34),(sx*.14,.72,.42),(sx*.16,.75,.5)],[.03,.022,.008]),'fff6e0',0)
    s.add(chain(bez([(0,.9,.33),(0,.72,.52),(0,.52,.52),(.14,.5,.5),(.19,.62,.48)],18),[.115-.0042*i for i in range(18)]),'a8b4d8',.045)
    s.pat(lambda P,col: col*(1-.09*(smooth(.7,1,np.sin(P[...,1]*85))*smooth(.34,.42,P[...,2])*smooth(.82,.72,P[...,1]))[...,None]))
    s.add(ell((0,1.33,0),(.13,.05,.12)),'ff7a5a',0); s.add(ell((0,1.39,0),(.03,.03,.03)),'ffd35a',0); return s
def gdeer():
    s=base('c08050','fbe8cc'); cheeks(s)
    for sx in(-1,1):
        s.add(chain([(sx*.3,1.13,-.04),(sx*.5,1.22,-.04),(sx*.64,1.24,-.02)],[.075,.085,.02]),'c08050',.02,True); s.decal(ell((sx*.5,1.22,.04),(.11,.05,.05),rz(sx,.25)),'ffd8c4',.01)
        s.add(chain([(sx*.16,1.25,-.03),(sx*.2,1.46,-.04),(sx*.3,1.62,-.04)],[.045,.034,.012]),'7a5434',.012)
        s.add(cap((sx*.21,1.46,-.04),(sx*.1,1.58,-.03),.03,.01),'7a5434',.012); s.add(cap((sx*.19,1.38,-.04),(sx*.34,1.45,-.03),.03,.01),'7a5434',.012)
    snout(s,'fbe8cc','5a2a2a',.82,.375,(.115,.09,.11))
    for x,y,z in((-.14,1.18,.27),(.12,1.2,.27),(0,1.25,.24),(-.26,.45,.16),(.25,.4,.18),(.29,.27,.05),(-.3,.28,.03)): s.decal(ell((x,y,z),(.025,.025,.12)),'fff6e4',.008)
    scarf(s,'3f9d6a','d8f4e0'); return s
def gduck():
    s=base('ffd94a','fff0a8'); cheeks(s,.86,.3,.32)
    s.add(ell((0,.845,.42),(.145,.042,.11)),'ff9a1e',.008); s.add(ell((0,.805,.39),(.11,.032,.08)),'e8781a',.008)
    for sx in(-1,1): s.decal(ell((sx*.035,.875,.49),(.012,.016,.022)),'a84a0a',.004); s.add(ell((sx*.2,.02,.3),(.12,.045,.14)),'ff9a1e',.01)
    tufts(s,'ffd94a',[((0,1.27,.02),(-.03,1.45,.05),.045),((.04,1.27,0),(.11,1.4,0),.035)],.04)
    s.add(ell((0,1.3,-.02),(.2,.06,.2)),'2e7dd6',0); s.add(ell((0,1.37,-.02),(.15,.08,.15)),'ffffff',.01); s.decal(torus((0,1.33,-.02),.15,.025),'2e7dd6',.004)
    bowtie(s,'e8434f'); return s
def gchick():
    s=Sculpt(); c='ffdf4a'
    s.add(ell((0,.45,0),(.42,.4,.38)),c,0,True); s.add(ell((0,.86,.02),(.38,.36,.35)),c,.14,True)
    for sx in(-1,1):
        s.add(chain([(sx*.36,.58,0),(sx*.55,.5,.04),(sx*.6,.4,.06)],[.12,.09,.03]),c,.03,True); s.add(ell((sx*.17,.05,.24),(.11,.045,.13)),'ff9a1e',.01)
        s.decal(ell((sx*.25,.83,.3),(.075,.045,.09)),'ff8a6a',.035,.8)
    s.add(chain([(0,.86,.33),(0,.845,.43),(0,.835,.47)],[.075,.035,.006]),'ff9a1e',.005)
    s.add(cap((0,1.18,0),(0,1.36,.02),.03,.008),c,.02,True); s.add(cap((.02,1.18,0),(.13,1.31,0),.03,.008),c,.02,True)
    for x,r in((-.05,.1),(.1,-.3)): pass
    s.add(inter(grow(ell((0,.45,0),(.42,.4,.38)),.02),lambda P:P[...,1]-.34),'ffffff',0)
    for x in(-.3,-.15,0,.15,.3): s.add(cap((x,.34,math.sqrt(max(.14-x*x,0))*.95),(x*1.04,.42,math.sqrt(max(.14-x*x,0))*.98),.035,.008),'ffffff',.01)
    return s
def gwolf():
    s=base('6d7590','e6e9f4'); cears(s,'6d7590','c8a0b8'); cheeks(s)
    for sx in(-1,1):
        tufts(s,'e6e9f4',[((sx*.3,.86,.14),(sx*.57,.8,.1),.1),((sx*.3,.8,.14),(sx*.5,.68,.1),.08)],.05)
        s.decal(ell((sx*.24,.82,.28),(.19,.11,.18)),'e6e9f4',.015); s.decal(ell((sx*.16,1.075,.33),(.09,.035,.12),rz(sx,.3)),'e6e9f4',.008)
    snout(s,'e6e9f4',INK,.83,.38,(.12,.09,.13)); bushy(s,'6d7590','e6e9f4')
    s.add(cap((.05,.75,.45),(.075,.69,.45),.022,.008),'ffffff',0)
    s.add(torus((0,.66,.01),.215,.05,(.08,0,0)),'a83a4a',0); return s
def gotter():
    s=base('8c6248','f2dcc0'); cheeks(s)
    for sx in(-1,1): s.add(ell((sx*.37,1.16,-.02),(.09,.09,.06)),'8c6248',.025,True); s.decal(ell((sx*.37,1.16,.03),(.05,.05,.05)),'c89878',.008)
    s.decal(ell((0,.85,.27),(.3,.19,.2)),'f2dcc0',.015)
    snout(s,'f2dcc0','3a2018',.82,.37,(.14,.09,.1))
    for sx in(-1,1):
        for dy in(.015,-.025): s.add(chain(bez([(sx*.11,.815+dy*.4,.44),(sx*.26,.83+dy,.44),(sx*.42,.8+dy*2,.34)],8),[.0048]*8),'ffffff',0)
    s.add(ell((0,.3,.34),(.1,.075,.04),(0,0,.3)),'ffb08a',0); s.decal(ell((0,.3,.38),(.012,.085,.03),(0,0,.3)),'d8785a',.004)
    for t in(-.45,.45): s.decal(ell((t*.1,.3,.38),(.008,.07,.03),(0,0,.3+t)),'d8785a',.004)
    tail_b(s,'8c6248',[(.16,.1,-.22),(.55,.02,-.2),(.72,.12,-.05)],[.12-.007*i for i in range(12)]); return s
def gsloth():
    s=base('a89478','e8dcc4'); cheeks(s,.83,.27,.33)
    s.decal(ell((0,.93,.3),(.33,.28,.22)),'f0e4c8',.012)
    for sx in(-1,1):
        s.decal(chain([(sx*.1,1.0,.36),(sx*.22,.95,.34),(sx*.34,.87,.27)],[.075,.07,.035]),'6a5440',.015)
        for t in(-.04,0,.04): s.add(cap((sx*.26+t,.27,.35),(sx*.26+t*1.3,.21,.4),.016,.005),'f0e4c8',.004)
    snout(s,'f0e4c8','4a3020',.83,.36,(.1,.075,.09))
    tufts(s,'a89478',[((-.02,1.27,.08),(-.14,1.36,.16),.07),((.05,1.27,.08),(.02,1.37,.18),.055)],.05)
    s.add(ell((.24,1.22,.14),(.06,.06,.03)),'ff7ab0',0); s.decal(ell((.24,1.22,.18),(.025,.025,.03)),'ffe27a',.004); return s
def gunicorn():
    s=base('fbf4ff','ffffff'); cears(s,'fbf4ff','ffb6dc'); cheeks(s)
    snout(s,'ffd8ec','c86a9a',.82,.37,(.14,.095,.11))
    s.add(chain([(0,1.27,.06),(0,1.45,.1),(0,1.64,.13)],[.055,.035,.006]),'ffd35a',.006)
    s.pat(stripes(['f0a830']*4,[torus((0,y,.075+(y-1.27)*.2),.04,.008,(.2,0,.25)) for y in(1.33,1.39,1.45,1.52)]))
    for i,c in enumerate(('ff7ab0','ffb04a','ffe05a','7ad87a','5ab8ff','a47aff')):
        a=i*.38-.2
        s.add(ell((-.25-math.sin(a)*.17,1.24-i*.13,-.05-i*.015),(.13,.11,.12)),c,.035,True)
    s.add(ell((.09,1.27,.14),(.11,.08,.09)),'ff7ab0',.035,True); return s
def gdragon():
    s=base('6fd08a','fff0b0',False); cheeks(s)
    snout(s,'8ae0a0','2a6a3a',.83,.37,(.15,.095,.12))
    for sx in(-1,1):
        s.add(chain([(sx*.2,1.23,-.02),(sx*.3,1.4,-.08),(sx*.4,1.47,-.14)],[.06,.035,.008]),'ffd35a',.01)
        s.add(chain([(sx*.25,.55,-.18),(sx*.6,.82,-.24),(sx*.82,.72,-.22)],[.06,.045,.012]),'3fae6a',.01)
        for p in((sx*.5,.55,-.23),(sx*.67,.56,-.22),(sx*.8,.66,-.22)): s.add(cap((sx*.57,.76,-.24),p,.075,.008),'ff9a7a',.03)
        s.add(cap((sx*.03,.75,.46),(sx*.035,.71,.46),.018,.006),'ffffff',0) if sx>0 else None
    for y,z in((1.3,-.12),(1.14,-.34),(.93,-.4),(.55,-.3),(.36,-.32)): s.add(cap((0,y,z+.04),(0,y+.07,z-.08),.07,.008),'ffd35a',.01)
    s.pat(stripes(['e8b84a']*5,[rbox((0,y,.3),(.17,.006,.2),.003) for y in(.18,.25,.32,.39,.46)]))
    tail_b(s,'6fd08a',[(.2,.14,-.2),(.7,.04,-.18),(.74,.42,-.1)],[.1-.006*i for i in range(12)]); s.add(cap((.74,.42,-.1),(.72,.6,-.08),.09,.008),'ffd35a',.01); return s

NEW={'fox':(gfox,'e8a020','7a3a04'),'raccoon':(graccoon,'7ac0d8','14384a'),'hedgehog':(ghedgehog,'8a5a3a','241008'),'penguin':(gpenguin,'3a8ae8','0a1c50'),
 'koala':(gkoala,'a8b848','343c0a'),'tiger':(gtiger,'e8c020','6a4a04'),'lion':(glion,'d89018','5a2c04'),'pig':(gpig,'8a5ac8','2a1050'),'mouse':(gmouse,'6a4a5a','180a14'),
 'hamster':(ghamster,'5a3a2a','140804'),'sheep':(gsheep,'c8a860','4a3410'),'cow':(gcow,'6a5a4a','1c1008'),'monkey':(gmonkey,'9a6a2a','321a04'),'elephant':(gelephant,'4a8ad8','0c2050'),
 'deer':(gdeer,'7a5a2a','201004'),'duck':(gduck,'3a9ae0','082c5a'),'chick':(gchick,'7a4a2a','200c04'),'wolf':(gwolf,'f0c030','7a4a04'),'otter':(gotter,'4a3a2a','100a04'),
 'sloth':(gsloth,'7a5a3a','1c0c04'),'unicorn':(gunicorn,'c060e8','3a0c70'),'dragon':(gdragon,'ff6a3a','6a1004')}

# ---------- бариста для зала: коты разной масти в фартуках, с подносом ----------
# ---------- ещё звери ----------
def fold_ears(s,col,inner,y=1.16,x=.34,l=.2):
    for sx in(-1,1):
        s.add(chain([(sx*x,y,-.02),(sx*(x+l*.8),y+l*.2,0),(sx*(x+l*1.4),y+l*.1,.02)],[.07,.08,.02]),col,.02,True)
        s.decal(ell((sx*(x+l*.7),y+l*.18,.05),(l*.5,.04,.05),rz(sx,.2)),inner,.01)
def horns(s,col,x=.16,h=.2,bend=.08,y=1.25):
    for sx in(-1,1): s.add(chain(bez([(sx*x,y,-.02),(sx*(x+bend),y+h*.7,-.04),(sx*(x+bend*2),y+h,-.12)],8),[.055-.0062*i for i in range(8)]),col,.012)
def gzebra():
    s=base('f6f4f2','ffffff'); cears(s,'f6f4f2','ffc0c8'); cheeks(s)
    snout(s,'6a5a6a','3a2a3a',.81,.37,(.145,.1,.11))
    m=[stripe((x,1.14,.34),(x*1.6,1.34,-.05),.03) for x in(-.1,.1)]+[stripe((0,1.1,.37),(0,1.33,.12),.03)]
    for sx in(-1,1):
        m+=[stripe((sx*.46,y,.02),(sx*.24,y-.03,.33),.028) for y in(1.04,.92)]
        m+=[stripe((sx*.36,y,-.02),(sx*.14,y-.06,.3),.026) for y in(.52,.36,.2)]
    s.pat(stripes(['33303c']*len(m),m))
    for y,z in((1.36,-.05),(1.33,-.17),(1.24,-.27),(1.1,-.33),(.93,-.36)): s.add(cap((0,y-.04,z+.03),(0,y+.07,z-.04),.05,.02),'33303c',.02,True)
    return s
def ggiraffe():
    s=base('ffd35a','fff0b8'); fold_ears(s,'ffd35a','ffb0a0'); cheeks(s)
    for sx in(-1,1):
        s.add(cap((sx*.13,1.26,-.02),(sx*.17,1.52,-.04),.04,.035),'ffd35a',.012); s.add(ell((sx*.17,1.55,-.04),(.062,.062,.062)),'a86028',0)
    snout(s,'fff0b8','8a5030',.81,.37,(.15,.1,.11))
    for x,y,z,r in((-.2,1.19,.24,.07),(.18,1.21,.25,.08),(0,1.27,.14,.09),(-.34,.99,.18,.08),(.35,1.01,.17,.07),(-.26,.5,.17,.08),(.27,.42,.19,.09),(-.29,.23,.12,.08),(.2,.6,.13,.06),(.33,.86,.14,.06)):
        s.decal(ell((x,y,z),(r,r*.85,r*1.3)),'b8702a',.006)
    tail_b(s,'ffd35a',[(.18,.14,-.24),(.5,.1,-.2),(.55,.35,-.14)],[.03]*12); s.add(ell((.55,.37,-.14),(.06,.08,.06)),'a86028',.01,True); return s
def gturtle():
    s=base('8ac860','e8f0b0',False); cheeks(s)
    s.add(ell((0,.4,-.12),(.45,.42,.3)),'5a8a3a',.01)
    s.decal(torus((0,.4,-.02),.42,.04,(math.pi/2,0,0),(1,1,.95)),'c8d878',.006)
    for x,y in((-.36,.5),(.36,.5),(-.34,.24),(.34,.24),(0,.82)): s.add(ell((x,y,-.14),(.13,.12,.14)),'7aa848',.02)
    s.pat(stripes(['b8a860']*3,[rbox((0,y,.3),(.2,.007,.2),.003) for y in(.2,.3,.4)]))
    face(s,'a8d880','4a7a30')
    s.add(ell((0,1.29,0),(.27,.1,.27)),'e8434f',0); s.add(cap((0,1.3,.16),(0,1.27,.38),.085,.07),'e8434f',.02); s.add(ell((0,1.39,0),(.04,.035,.04)),'ffd35a',.004); return s
def gsnail():
    s=base('ffc890','ffe6c8',False); cheeks(s)
    for r,x,c in((.34,.16,'c8689a'),(.25,.24,'f08ab0'),(.16,.31,'ffc0d8'),(.08,.37,'fff0c8')):
        s.add(ell((x,.46,-.26),(r,r,.14+(.34-r)*.5)),c,.006)
    for sx in(-1,1):
        s.add(chain([(sx*.13,1.24,0),(sx*.19,1.46,0),(sx*.25,1.56,.02)],[.05,.034,.03]),'ffc890',.02); s.add(ell((sx*.26,1.58,.02),(.065,.065,.065)),'e88858',.006)
    face(s,None,'d86a4a'); s.add(torus((0,.66,.01),.21,.035,(.1,0,0)),'5aa8e8',0); return s
def gbee():
    s=base('ffce30','ffe070'); cheeks(s)
    s.pat(stripes(['3a2a30']*3,[rbox((0,y,0),(.6,.045,.6),.01) for y in(.14,.34,.54)]))
    for sx in(-1,1):
        s.add(ell((sx*.5,.66,-.24),(.27,.17,.035),(0,0,sx*.5)),'dff2ff',0); s.add(ell((sx*.44,.4,-.25),(.19,.12,.03),(0,0,-sx*.4)),'cfe8ff',0)
        s.add(chain(bez([(sx*.14,1.27,0),(sx*.18,1.46,0),(sx*.3,1.52,.04)],8),[.022]*8),'3a2a30',.02); s.add(ell((sx*.31,1.53,.04),(.062,.062,.062)),'3a2a30',.004)
    s.add(cap((0,.2,-.3),(0,.14,-.5),.09,.008),'3a2a30',.02); face(s,None,'3a2a30'); return s
def gladybug():
    s=base('4a3448','6a5068',False); cheeks(s)
    s.add(ell((0,.38,-.08),(.42,.4,.31)),'e8383f',.006)
    s.decal(rbox((0,.4,-.3),(.012,.45,.3),.004),'3a2030',.004)
    for x,y in((-.34,.52),(.34,.5),(-.33,.26),(.35,.24),(-.22,.66),(.23,.67),(0,.13)): s.decal(ell((x,y,-.02 if abs(x)>.3 else .08),(.065,.065,.25)),'3a2030',.005)
    s.decal(ell((0,.9,.3),(.3,.27,.2)),'ffe0c8',.008)
    for sx in(-1,1):
        s.add(chain(bez([(sx*.13,1.27,0),(sx*.2,1.45,0),(sx*.34,1.46,.04)],8),[.024]*8),'3a2030',.02); s.add(ell((sx*.35,1.47,.04),(.065,.065,.065)),'e8383f',.004)
    face(s,None,'8a3a4a'); return s
def gcroc():
    s=base('5ab060','d8e890',False); cheeks(s,.9,.31,.3)
    s.add(ell((0,.79,.36),(.25,.11,.2)),'5ab060',.05)
    for sx in(-1,1):
        s.add(ell((sx*.08,.86,.54),(.045,.04,.04)),'5ab060',.012); s.decal(ell((sx*.08,.88,.57),(.015,.015,.02)),'2a5a2a',.003)
        for x in(.05,.12,.19): s.add(cap((sx*x,.745,.53-x*.55),(sx*x,.705,.535-x*.55),.02,.004),'ffffff',0)
    s.add(chain(bez([(-.22,.77,.4),(-.1,.745,.55),(.1,.745,.55),(.22,.77,.4)],14),[.009]*14),'2a5a2a',0)
    for y,z in((1.3,-.1),(1.14,-.32),(.92,-.38),(.56,-.3),(.34,-.3)): s.add(cap((0,y,z+.04),(0,y+.06,z-.07),.065,.01),'3a8a48',.01)
    tail_b(s,'5ab060',[(.18,.12,-.22),(.66,.02,-.16),(.76,.3,-.06)],[.12-.009*i for i in range(12)])
    s.add(torus((0,.66,.01),.21,.035,(.1,0,0)),'ff9a3a',0); return s
def gparrot():
    s=base('e8483a','ffd23a'); cheeks(s,.86,.3,.3)
    for sx in(-1,1):
        s.decal(ell((sx*.17,.96,.32),(.15,.15,.18)),'fff4ea',.008)
        s.add(chain([(sx*.3,.56,0),(sx*.45,.36,.02),(sx*.4,.14,0)],[.1,.095,.028]),'2a9ae8',.012,True); s.decal(ell((sx*.42,.44,.04),(.1,.09,.12)),'3ac860',.008)
        s.add(ell((sx*.16,.02,.3),(.09,.04,.11)),'8a8a98',.01)
    s.add(chain([(0,.9,.36),(0,.86,.49),(0,.77,.47)],[.085,.07,.012]),'f0b030',.006); s.add(cap((0,.8,.37),(0,.75,.4),.05,.025),'6a5a60',.004)
    for x,y,c in((-.07,1.42,'ffd23a'),(0,1.48,'3ac860'),(.08,1.41,'2a9ae8')): s.add(chain([(x*.5,1.27,0),(x,y,-.02),(x*1.9,y+.05,-.04)],[.05,.04,.008]),c,.02,True)
    return s
def gflamingo():
    s=base('ff8cb0','ffc8da'); cheeks(s)
    for sx in(-1,1):
        s.add(chain([(sx*.3,.55,0),(sx*.44,.36,.02),(sx*.38,.14,-.02)],[.1,.09,.028]),'f86a98',.012,True)
    s.add(chain([(0,.89,.36),(0,.84,.48),(0,.76,.46)],[.078,.062,.03]),'fff0e0',.006); s.add(chain([(0,.83,.485),(0,.755,.455),(0,.72,.43)],[.062,.045,.012]),'3a2a34',.004)
    tufts(s,'ff8cb0',[((-.02,1.28,.04),(-.1,1.44,.08),.05),((.03,1.28,.03),(.05,1.47,.02),.045),((.07,1.27,.02),(.17,1.4,0),.04)],.04)
    s.add(torus((0,.66,.01),.21,.03,(.1,0,0)),'7a5ae8',0); return s
def gbat():
    s=base('6a5478','b8a0c4'); cheeks(s)
    for sx in(-1,1):
        s.add(chain([(sx*.24,1.18,-.02),(sx*.38,1.4,-.03),(sx*.46,1.6,-.04)],[.15,.09,.012]),'6a5478',.04,True); s.decal(ell((sx*.34,1.37,.07),(.08,.16,.09),rz(sx,-.45)),'e8a0c0',.012)
        s.add(chain([(sx*.3,.56,-.1),(sx*.62,.86,-.16),(sx*.86,.7,-.14)],[.05,.035,.012]),'4a3858',.012)
        for p in((sx*.5,.4,-.14),(sx*.68,.44,-.14),(sx*.84,.6,-.14)): s.add(cap((sx*.6,.8,-.16),p,.085,.008),'8a6a9a',.035)
        s.add(cap((sx*.04,.778,.4),(sx*.045,.73,.4),.018,.005),'ffffff',0)
    face(s,'b8a0c4','4a2a48'); return s
def gsquirrel():
    s=base('d8702c','ffe8c8'); cears(s,'d8702c','ffc8a0'); cheeks(s,.84,.32,.3)
    for sx in(-1,1): tufts(s,'d8702c',[((sx*.34,1.4,-.02),(sx*.4,1.55,-.03),.05)],.04); s.add(ell((sx*.25,.84,.17),(.2,.16,.18)),'ffe8c8',.07,True)
    face(s,'ffe8c8','6a2a1a'); s.add(rbox((0,.77,.39),(.032,.03,.012),.007),'ffffff',0); s.cut(cap((0,.8,.41),(0,.74,.41),.003),.005)
    bushy(s,'d8702c','ffd8a0',[(.18,.14,-.26),(.76,.2,-.3),(.7,1.0,-.26),(.36,1.16,-.2)],[.1+.13*math.sin(i/13*math.pi) for i in range(14)])
    s.add(ell((0,.3,.35),(.075,.09,.06)),'b5763a',0); s.add(ell((0,.37,.36),(.09,.045,.07)),'7a4a24',.004); return s
def gskunk():
    s=base('41364a','f4f0f6'); rears(s,'41364a','e8a8bc'); cheeks(s)
    s.decal(ell((0,1.18,.2),(.07,.22,.24)),'ffffff',.012); face(s,'f4f0f6','ff7f98')
    bushy(s,'41364a','ffffff',[(.18,.14,-.26),(.72,.14,-.26),(.72,.8,-.2),(.34,1.02,-.16)],[.09+.11*math.sin(i/13*math.pi) for i in range(14)])
    s.pat(stripes(['ffffff']*2,[chain(bez([(.18,.2,-.16),(.66,.2,-.1),(.68,.76,-.02),(.36,1.0,0)],14),[.045]*14),cap((0,1.3,-.1),(0,.5,-.34),.07)]))
    s.add(torus((0,.66,.01),.21,.032,(.1,0,0)),'ffb6cc',0); return s
def ggoat():
    s=base('e8e0d4','ffffff'); fold_ears(s,'e8e0d4','ffb8b0',1.1,.33,.22); cheeks(s); horns(s,'b89468',.14,.24,.09)
    snout(s,'ffffff','d86a7a',.82,.37,(.125,.095,.11))
    s.add(chain([(0,.74,.4),(0,.64,.42),(.01,.55,.39)],[.06,.042,.008]),'fff8ee',.012,True)
    s.add(torus((0,.66,.01),.215,.034,(.1,0,0)),'2a9a70',0); s.add(ell((.02,.6,.27),(.05,.055,.045)),'ffc93c',0); return s
def ghorse():
    s=base('b06a3a','e8c8a0'); cears(s,'b06a3a','e8a890'); cheeks(s)
    snout(s,'e8c8a0','5a3020',.8,.38,(.16,.11,.12))
    s.decal(ell((0,1.12,.33),(.05,.17,.14)),'fff4e2',.012)
    for i,(x,y,z) in enumerate(((0,1.33,.14),(-.1,1.36,.02),(.06,1.36,-.1),(0,1.28,-.24),(0,1.14,-.33),(0,.97,-.36),(0,.8,-.33))):
        s.add(ell((x,y,z),(.11,.11,.1)),'4a2a1a',.04,True)
    s.add(chain([(-.04,1.33,.2),(-.16,1.22,.34),(-.2,1.1,.33)],[.08,.06,.012]),'4a2a1a',.03,True)
    bushy(s,'4a2a1a','4a2a1a',[(.18,.16,-.24),(.55,.3,-.22),(.62,.08,-.18)],[.06+.06*math.sin(i/13*math.pi) for i in range(14)])
    s.add(torus((0,.66,.01),.215,.038,(.1,0,0)),'e8434f',0); return s
def gkangaroo():
    s=base('d09058','f6dcb4'); cheeks(s)
    for sx in(-1,1):
        s.add(chain([(sx*.18,1.22,-.02),(sx*.27,1.46,-.03),(sx*.34,1.64,-.04)],[.085,.09,.02]),'d09058',.035,True); s.decal(ell((sx*.27,1.46,.06),(.05,.15,.08),rz(sx,-.32)),'ffc0b0',.012)
    snout(s,'f6dcb4','5a2a2a',.82,.375,(.12,.092,.11))
    s.add(ell((0,.24,.27),(.17,.13,.09)),'b87844',.012)
    s.add(ell((0,.37,.33),(.095,.09,.07)),'e8b078',.02,True)
    for sx in(-1,1): s.add(ell((sx*.06,.46,.34),(.028,.055,.022),rz(sx,-.3)),'e8b078',.004); s.decal(ell((sx*.03,.38,.4),(.014,.017,.03)),'2a1420',.003)
    tail_b(s,'d09058',[(.14,.08,-.26),(.6,-.02,-.22),(.8,.2,-.1)],[.11-.006*i for i in range(12)]); return s
def gredpanda():
    s=base('d0582c','5a2a24'); rears(s,'d0582c','fff4ea'); cheeks(s)
    for sx in(-1,1):
        s.decal(ell((sx*.17,1.09,.31),(.085,.05,.14),rz(sx,.2)),'fff4ea',.008); s.decal(ell((sx*.28,.84,.27),(.14,.11,.16)),'fff4ea',.012)
        s.decal(chain([(sx*.19,.9,.36),(sx*.25,.76,.3)],[.035,.05]),'8a3420',.008)
    snout(s,'fff4ea',INK,.825,.37,(.11,.085,.11))
    bushy(s,'d0582c','8a3420')
    s.pat(stripes(['ffd0a0']*3,[torus((x,y,-.15),.16,.033,(0,0,-.9)) for x,y in((.56,.22),(.7,.45),(.6,.66))])); return s
def gpolar():
    s=base('f4f8ff','ffffff'); rears(s,'f4f8ff','b8cce8'); cheeks(s)
    snout(s,'ffffff',INK,.82,.37,(.14,.1,.11))
    s.pat(lambda P,col: col*(1-.1*smooth(.7,.05,P[...,1]))[...,None]+hx('b8d0f8')*(.1*smooth(.7,.05,P[...,1]))[...,None])
    scarf(s,'3a7ae0','ffffff'); return s
def gseal():
    s=base('a8b8c8','e8f0f8',False); cheeks(s,.85,.31,.31)
    for sx in(-1,1):
        s.add(chain([(sx*.3,.4,.06),(sx*.5,.2,.16),(sx*.66,.12,.18)],[.09,.075,.02]),'8a9ab0',.02)
        s.add(ell((sx*.08,.815,.35),(.11,.08,.08)),'e8f0f8',.03)
        for dy in(.02,-.015,-.05):
            s.decal(ell((sx*.1,.82+dy,.425),(.009,.009,.02)),'5a6a80',.003)
            s.add(chain(bez([(sx*.14,.82+dy,.4),(sx*.3,.83+dy*1.6,.4),(sx*.45,.8+dy*2.6,.3)],8),[.0048]*8),'ffffff',0)
    s.add(ell((0,.87,.42),(.055,.036,.036)),'3a3040',.01)
    s.add(chain(bez([(-.06,.77,.4),(-.02,.74,.42),(.02,.74,.42),(.06,.77,.4)],10),[.0068]*10),INK,0)
    for x,y,z in((-.2,1.22,.2),(.26,1.14,.22),(.3,.45,.15)): s.decal(ell((x,y,z),(.04,.032,.1)),'8a9ab0',.008)
    for sx in(-1,1): s.add(ell((sx*.2,.05,-.28),(.17,.045,.12),(0,sx*.6,0)),'8a9ab0',.02)
    return s
def goctopus():
    s=Sculpt(); c='c86ae0'
    s.add(ell((0,.98,0),(.45,.42,.38)),c,0); s.add(cap((0,.5,0),(0,.82,0),.22,.3),c,.12)
    for i in range(8):
        a=i*math.tau/8+.39; cx,cz=math.cos(a),math.sin(a)
        s.add(chain(bez([(cx*.14,.46,cz*.12),(cx*.36,.08,cz*.3),(cx*.62,.02,cz*.46),(cx*.66,.22,cz*.44)],14),[.12-.0068*k for k in range(14)]),c,.05)
    for x,y,z in((-.2,1.29,.19),(.18,1.32,.16),(.34,1.1,.2),(-.34,.62,.12)): s.decal(ell((x,y,z),(.055,.045,.12)),'e8a0f8',.008)
    cheeks(s,.85,.3,.31)
    s.add(chain(bez([(-.075,.83,.37),(-.03,.785,.4),(.03,.785,.4),(.075,.83,.37)],12),[.009]*12),'5a2068',0)
    bowtie(s,'ffd35a',.64,.28); return s
def gcrab():
    s=Sculpt(); c='f0583a'
    s.add(ell((0,.9,0),(.48,.36,.36)),c,0); s.add(ell((0,.38,0),(.34,.26,.27)),c,.1); s.add(cap((0,.45,0),(0,.7,0),.2),c,.1)
    s.decal(ell((0,.34,.26),(.22,.17,.14)),'ffc0a0',.012)
    for sx in(-1,1):
        s.add(chain([(sx*.3,.55,.04),(sx*.54,.66,.1),(sx*.62,.86,.12)],[.075,.065,.07]),c,.03)
        s.add(ell((sx*.66,1.02,.12),(.16,.18,.1),(0,0,-sx*.3)),c,.03); s.cut(cap((sx*.63,1.04,.12),(sx*.7,1.24,.12),.05,.075),.02)
        for k,(x,y) in enumerate(((.5,.3),(.52,.16),(.46,.05))): s.add(chain([(sx*.24,.34-k*.08,0),(sx*x,y+.06,.04),(sx*(x+.1),y-.06 if y>.1 else y,.06)],[.055,.04,.018]),'d8442c',.02)
    cheeks(s,.83,.3,.29)
    s.add(chain(bez([(-.1,.82,.355),(-.04,.76,.39),(.04,.76,.39),(.1,.82,.355)],12),[.01]*12),'6a1a14',0)
    return s
def gbeaver():
    s=base('96603c','e8c498'); rears(s,'96603c','d89878'); cheeks(s)
    face(s,'e8c498','4a2418')
    for sx in(-1,1): s.add(rbox((sx*.035,.76,.385),(.03,.045,.014),.008),'ffffff',0)
    s.add(ell((.4,.12,-.14),(.24,.06,.19),(0,.5,.35)),'6a4028',.012)
    s.pat(stripes(['4a2a18']*3,[cap((.22+i*.09,.02+i*.045,-.02),(.34+i*.09,.3+i*.045,-.26),.008) for i in range(3)]))
    s.add(ell((0,1.3,0),(.25,.11,.25)),'ffb020',0); s.add(torus((0,1.28,0),.25,.025),'e89010',.01); s.add(ell((0,1.4,0),(.06,.04,.18)),'ffc848',.02); return s
def gllama():
    s=base('f0e4d0','fffaf0'); cheeks(s)
    for sx in(-1,1):
        s.add(chain([(sx*.18,1.22,-.02),(sx*.25,1.42,-.03),(sx*.22,1.58,-.02)],[.075,.065,.016]),'f0e4d0',.03,True); s.decal(ell((sx*.23,1.42,.05),(.038,.12,.07)),'ffc0b8',.01)
    for i in range(14):
        a=i*2.39996; r=.04+.011*i
        s.add(ell((math.cos(a)*r*1.3,1.33-i*.008,math.sin(a)*r+.02),(.09,.09,.09)),'fffaf0',.025,True)
    snout(s,'fffaf0','8a5a5a',.81,.375,(.135,.1,.11))
    s.add(torus((0,.66,.01),.215,.045,(.1,0,0)),'e8547a',0)
    for i,c in enumerate(('ffd35a','3ac8b0','7a5ae8','ffd35a','3ac8b0')): x=(i-2)*.085; s.add(ell((x,.6,.245-x*x),(.03,.045,.03)),c,0)
    return s
def grhino():
    s=base('9a94b0','d8d4e8',False); cears(s,'9a94b0','e8a8c0'); cheeks(s,.88,.31,.3)
    s.add(ell((0,.8,.34),(.2,.13,.14)),'9a94b0',.05)
    s.add(cap((0,.88,.46),(0,1.02,.56),.055,.008),'fff0d0',.008); s.add(cap((0,.98,.37),(0,1.07,.41),.033,.006),'fff0d0',.008)
    for sx in(-1,1): s.decal(ell((sx*.08,.79,.475),(.022,.028,.03)),'4a3a5a',.004)
    s.add(chain(bez([(-.09,.74,.445),(-.03,.71,.475),(.03,.71,.475),(.09,.74,.445)],10),[.0075]*10),INK,0)
    s.add(torus((0,.66,.01),.215,.036,(.1,0,0)),'f0b030',0); return s
def ghippo():
    s=base('b890c8','e8d0f0',False); cheeks(s,.9,.33,.28)
    for sx in(-1,1):
        s.add(ell((sx*.27,1.28,-.02),(.085,.09,.06)),'b890c8',.025); s.decal(ell((sx*.27,1.29,.04),(.04,.045,.04)),'ff9ac0',.008)
    s.add(ell((0,.78,.33),(.3,.15,.18)),'d0a8dc',.05)
    for sx in(-1,1):
        s.add(ell((sx*.11,.85,.49),(.055,.04,.035)),'d0a8dc',.012); s.decal(ell((sx*.11,.865,.52),(.022,.018,.03)),'6a3a78',.004)
        s.add(rbox((sx*.07,.69,.47),(.028,.028,.014),.007),'ffffff',0)
    s.add(chain(bez([(-.18,.75,.43),(-.07,.705,.505),(.07,.705,.505),(.18,.75,.43)],14),[.009]*14),'6a3a78',0)
    s.add(ell((.22,1.27,.12),(.07,.07,.035)),'ff6f9f',0); s.decal(ell((.22,1.27,.16),(.028,.028,.03)),'ffe27a',.004); return s

NEW2={'zebra':(gzebra,'8a6a3a','2a1808'),'giraffe':(ggiraffe,'7a5a2a','1c0e04'),'turtle':(gturtle,'6ab848','1a3a0a'),'snail':(gsnail,'e88848','4a1c04'),
 'bee':(gbee,'7a5aa0','1c0c30'),'ladybug':(gladybug,'5ab890','083a28'),'croc':(gcroc,'e8c020','5a4004'),'parrot':(gparrot,'8a5a2a','1c0c04'),
 'flamingo':(gflamingo,'e8a020','6a3a04'),'bat':(gbat,'f06090','600820'),'squirrel':(gsquirrel,'6a3a1a','180804'),'skunk':(gskunk,'9a6ae8','22085a'),
 'goat':(ggoat,'e8c030','6a5004'),'horse':(ghorse,'6a4a2a','150a04'),'kangaroo':(gkangaroo,'7a4a1a','1a0a02'),'redpanda':(gredpanda,'8a4a1a','200a02'),
 'polar':(gpolar,'4a7ae0','0a1a50'),'seal':(gseal,'3a5a8a','05101c'),'octopus':(goctopus,'e8b830','6a3c04'),'crab':(gcrab,'3aa8a0','04302c'),
 'beaver':(gbeaver,'7a5a3a','1a0c04'),'llama':(gllama,'a0682a','2a1404'),'rhino':(grhino,'7ab040','1c3404'),'hippo':(ghippo,'5ab0d8','06304a')}

# ---------- ещё бариста ----------
BARISTA_MORE={'b5':('6a5a72','f4f0f6','e8a8bc','3a7ae0','fff1dc'),'b6':('f6f4f2','ffffff','ffb3c4','8a5ac8','ffe8a8')}
def barista(fur,belly,inner,apron,trim,marks=None,eye='7ab648'):
    def fn():
        s=base(fur,belly); cears(s,fur,inner); face(s,belly,PINK)
        tail_b(s,fur,[(.2,.14,-.2),(.62,.1,-.12),(.5,.6,-.1)],[.08-.0025*i for i in range(12)])
        if marks:
            m=[stripe((x*.8,1.17,.33),(x*1.2,1.32,.02),.028) for x in(-.12,0,.12)]
            for sx in(-1,1): m+=[stripe((sx*.48,.96,0),(sx*.28,.98,.32),.022),stripe((sx*.47,.87,0),(sx*.33,.89,.3),.02)]
            s.pat(stripes([marks]*len(m),m))
        for sx,c in((-1,'2a1626'),(1,'2a1626')):   # глаза нарисованы: бариста в зале всегда улыбается
            s.add(chain(bez([(sx*.16-.06,.955,.375),(sx*.16,1.0,.392),(sx*.16+.06,.955,.375)],12),[.008]+[.015]*10+[.008]),c,0)
        apron_g(s,apron,trim,.34); s.add(torus((0,.665,.01),.205,.03,(.1,0,0)),apron,0)
        s.add(ell((.36,.42,.3),(.22,.018,.2)),'d8dce8',0)
        s.add(cap((.34,.45,.3),(.34,.56,.3),.055,.065),'ffffff',0); s.add(ell((.34,.57,.3),(.05,.018,.05)),'8a5630',0)
        return s
    return fn
BARISTA={'b1':barista('f59b38','ffeed4','ffaab4','2f9a7c','f8e6c4','c9601c'),'b2':barista('9ea4bd','f1f2fa','ffb3bd','e8643f','fff1dc','646a86'),
 'b3':barista('fff4e4','ffffff','ffb3bd','7a4ab8','ffd35a'),'b4':barista('4d4266','8d7fb0','d49ae0','e0486a','ffd0dc')}

# ---------- столики с табуретами (для залов на этажах) ----------
def table_set(top,leg,seat,deco):
    s=Sculpt()
    s.add(ell((0,.62,0),(.62,.045,.45)),top,0); s.decal(torus((0,.625,0),.56,.012,(0,0,0),(1,1,.73)),leg,.006)
    s.add(cap((0,.05,0),(0,.6,0),.06,.05),leg,.015); s.add(ell((0,.035,0),(.3,.035,.24)),leg,.02)
    # стул гостя за столом (гость сидит лицом к игроку) и один свободный табурет сбоку
    s.add(ell((0,.24,-.6),(.3,.05,.26)),seat,0)
    for sx in(-1,1):
        s.add(cap((sx*.19,.02,-.7),(sx*.21,.86,-.82),.035),leg,.012); s.add(cap((sx*.17,.02,-.44),(sx*.17,.22,-.45),.035),leg,.012)
    s.add(ell((0,.8,-.83),(.27,.12,.045)),seat,.01)
    s.add(ell((.88,.34,.12),(.19,.05,.18)),seat,0); s.add(cap((.88,.03,.12),(.88,.31,.12),.04),leg,.012); s.add(ell((.88,.025,.12),(.15,.025,.14)),leg,.015)
    deco(s); return s
def d_wood(s):
    s.add(cap((.0,.68,-.1),(.0,.78,-.1),.05,.065),'e8734f',0)
    for i,c in enumerate(('ff8fb0','ffd34d','ffffff')):
        x=(i-1)*.06; s.add(cap((0,.78,-.1),(x,.92,-.1),.007),'4f9e46',0); s.add(ell((x,.94,-.1),(.035,.035,.035)),c,.004)
def d_cafe(s):
    s.add(cap((0,.67,-.08),(0,.82,-.08),.04,.04),'fff1dc',0); s.add(ell((0,.87,-.08),(.025,.045,.025)),'ffb03a',0)
    s.add(cap((-.2,.68,.08),(-.2,.71,.08),.07),'ffffff',0)
def d_roof(s):
    s.add(ell((0,.75,-.08),(.085,.11,.085)),'ffe89a',0); s.add(torus((0,.68,-.08),.07,.015),'5a3a2a',0); s.add(torus((0,.84,-.08),.04,.012),'5a3a2a',0)
TABLES={'t1':lambda:table_set('a9764a','5f3e2a','c95f4a',d_wood),'t2':lambda:table_set('f4eee6','4a6a70','2f8a7d',d_cafe),'t3':lambda:table_set('5b4a80','f2c14e','ff6fb5',d_roof)}

GUESTS={'cat':(gcat,'7ab648','2d5e18'),'blackcat':(gblackcat,'d8e23a','4a7a10'),'dog':(gdog,'9a5a2a','35170a'),'bunny':(gbunny,'e0507a','5a1030'),
 'bear':(gbear,'8a4a20','2e1406'),'panda':(gpanda,'6a4a3a','1c0c08'),'frog':(gfrog,'c8a828','4a3404'),'owl':(gowl,'f0a020','6a2a04'),'alien':(galien,'9a6af0','2a0a6a'),'ghost':(gghost,'5a8ae8','101c5a')}
EYES={'frog':[(-.21,1.255,.225),(.21,1.255,.225)],'alien':[(-.165,.97,.345),(.165,.97,.345),(0,1.16,.33)],'ghost':[(-.145,.96,.372),(.145,.96,.372)]}
GUESTS.update(NEW); GUESTS.update(NEW2)
for _k,_v in BARISTA_MORE.items(): BARISTA[_k]=barista(*_v)
for name,(fn,i1,i2) in GUESTS.items():
    if ONLY and not any(('g_'+name).startswith(o) or ('e_'+name).startswith(o) for o in ONLY): continue
    run('g_'+name,fn(),(-.72,-.05,-.55),(.72,1.85,.6),.008,34000,1024)
    run('e_'+name,eye_parts('e',i1,i2,.079,.097),(-.09,-.11,-.07),(.09,.11,.07),.0028,2000,256,light=False)
run('g_shut',arcs(0,1,.062,.012,INK,.0),(-.09,-.05,-.04),(.09,.09,.04),.0035,800,64,light=False)

for name,fn in BARISTA.items():
    if not ONLY or any(('b_'+name).startswith(o) for o in ONLY): run('b_'+name,fn(),(-.72,-.05,-.55),(.72,1.85,.6),.008,26000,1024)
for name,fn in TABLES.items():
    if not ONLY or any(('tb_'+name).startswith(o) for o in ONLY): run('tb_'+name,fn(),(-1.15,-.02,-.95),(1.15,1.05,.55),.0085,14000,512)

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
