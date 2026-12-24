# Перекраска формы Rocketbox (MIT): «свои» — тёмная зелёная «цифра», «чужие» — песочно-серый «пиксель». Чужие шевроны закрашиваются тканью.
import sys,os; import numpy as np; from PIL import Image, ImageFilter
SRC,OUT=sys.argv[1:3]; os.makedirs(OUT,exist_ok=True); rng=np.random.default_rng(3)
def load(f,s=None):
    im=Image.open(f).convert('RGB'); return im if not s else im.resize(s,Image.LANCZOS)
def blur(a,r): return np.asarray(Image.fromarray(np.uint8(np.clip(a,0,1)*255)).filter(ImageFilter.GaussianBlur(r)),np.float32)/255
def fbm(h,w,seed=0):
    r=np.random.default_rng(seed); o=np.zeros((h,w),np.float32); a=.5
    for k in (4,8,16,32,64,128,256):
        o+=a*np.asarray(Image.fromarray(np.uint8(r.random((max(2,h*k//2048),max(2,w*k//2048)))*255)).resize((w,h),Image.BICUBIC),np.float32)/255; a*=.62
    return (o-o.min())/(o.max()-o.min())
PAL={'ru':[(.052,.055,.038),(.112,.116,.070),(.170,.165,.108),(.105,.075,.045)],'ua':[(.115,.115,.090),(.235,.225,.165),(.375,.350,.265),(.150,.120,.085)]}
def cloth(im,side,seed,head=False,patches=(),skin_only=False,boots=True):
    a=np.asarray(im,np.float32)/255; h,w,_=a.shape
    for (x0,y0,x1,y1,dx,dy) in patches:   # закрасить куском соседней ткани с мягким краем
        x0,y0,x1,y1=[int(v) for v in (x0*w,y0*h,x1*w,y1*h)]; dx=int(dx*w); dy=int(dy*h); src=a[y0+dy:y1+dy,x0+dx:x1+dx].copy()
        yy,xx=np.mgrid[0:y1-y0,0:x1-x0]; m=np.minimum(np.minimum(xx,x1-x0-1-xx),np.minimum(yy,y1-y0-1-yy)); m=np.clip(m/12.,0,1)[...,None]; a[y0:y1,x0:x1]=a[y0:y1,x0:x1]*(1-m)+src*m
    mx=a.max(2); mn=a.min(2); L=a@np.array([.3,.59,.11],np.float32); sat=(mx-mn)/np.maximum(mx,1e-3); r,g,b=a[...,0],a[...,1],a[...,2]
    skin=np.clip(((r-b)/np.maximum(r,1e-3)-.36)*9,0,1)*np.clip((r-.22)*8,0,1); skin=blur(np.repeat(skin[...,None],3,2),4)[...,0]
    lb=blur(np.repeat(L[...,None],3,2),46*w/2048)[...,0]; pat=L/np.maximum(lb,.03); n1=fbm(h,w,seed); P=[np.array(c,np.float32) for c in PAL[side]]
    def mix(t,x,y): return x*(1-t[...,None])+y*t[...,None]
    t1=np.clip((pat-.80)/.22,0,1); t2=np.clip((pat-1.10)/.18,0,1); c=mix(t2,mix(t1,P[0],P[1]),P[2]); br=np.clip((n1-.56)*14,0,1)*np.clip((1.02-pat)*6,0,1); c=mix(br*.85,c,P[3])
    shade=np.clip(lb/.36,.12,1.7)**1.1; cl=c*shade[...,None]*np.clip(pat,.55,1.4)[...,None]**.55
    cl=np.clip(cl,0,1)**(1/1.55)
    dark=np.clip((.17-lb)*14,0,1)*np.clip((.2-L)*12,0,1); cl=mix(dark,cl,a*.85)           # металл и пластик остаются
    warm=np.clip(((r-b)-.10)*14,0,1)*(1-skin)
    if head:   # лицо: только грязь и усталость, без ткани
        g=L[...,None]; o=(a*.80+g*.20)*np.array([.86,.84,.83],np.float32); d=fbm(h,w,seed+7); mud=np.clip((d-.52)*3.2,0,1)*.42*np.clip(L*6,0,1); return mix(mud,o,np.array([.17,.13,.09],np.float32)*(.5+.9*g)),np.ones_like(L)
    if boots: cl=mix(warm,cl,(a*np.array([.42,.36,.30],np.float32)))                      # ботинки — тёмные
    o=mix(skin,cl,(a*.8+L[...,None]*.2)*np.array([.86,.84,.83],np.float32))
    d=fbm(h,w,seed+7); mud=np.clip((d-.50)*3.4,0,1)*.52; o=mix(mud*(1-.55*skin),o,np.array([.225,.175,.118],np.float32)*(.65+.7*L[...,None])) # глина
    return o,skin
def blood(a,seed,spots,amt=1.):
    h,w,_=a.shape; yy,xx=np.mgrid[0:h,0:w].astype(np.float32); n=fbm(h,w,seed); n2=np.asarray(Image.fromarray(np.uint8(fbm(h//2,w//2,seed+1)*255)).resize((w,h)),np.float32)/255; m=np.zeros((h,w),np.float32)
    for (x,y,r) in spots: d=np.hypot((xx/w-x),(yy/h-y))/r; m=np.maximum(m,np.clip((.95-d*.85+(n-.5)*3.4+(n2-.5)*1.6)*3.2,0,1))
    sp=(np.asarray(Image.fromarray(np.uint8(rng.random((h//5,w//5))**60*255)).resize((w,h),Image.BICUBIC),np.float32)/255); m=np.maximum(m,np.clip(sp*2-.5,0,1)*.7)*amt
    k=(.35+.65*n)[...,None]; c=np.array([.155,.012,.009],np.float32)*k+a*np.array([.28,.03,.03],np.float32); return a*(1-m[...,None])+c*m[...,None],m
def orm(spec,L,skin,wet=None):
    s=np.asarray(spec.convert('L'),np.float32)/255; ro=np.clip(.93-s*.75-skin*.32,.30,1)
    if wet is not None: ro=ro*(1-wet)+.22*wet
    return np.stack([np.ones_like(ro),ro,np.zeros_like(ro)],2)
def sv(a,f,q=90): Image.fromarray(np.uint8(np.clip(a,0,1)*255)).save(os.path.join(OUT,f),quality=q)
PATCH={'sm004':[(.138,.492,.222,.598,.075,-.035),(.775,.500,.865,.600,-.045,-.075)],'sm005':[(.135,.52,.215,.65,-.02,.14),(.775,.53,.875,.65,.02,.13)],'sm002':[(.135,.52,.215,.65,-.02,.14),(.775,.53,.875,.65,.02,.13)],'sm024':[(.135,.50,.215,.635,-.005,.14),(.78,.505,.87,.625,0,.13),(.475,.575,.54,.64,-.09,0)],'sm022':[(.135,.52,.215,.65,.0,.13),(.80,.52,.895,.65,-.01,.13),(.475,.575,.54,.635,-.09,.0)]}
def tga(m,n): return os.path.join(SRC,'Military_Male_%s'%m,'Textures',n+'.tga')
JOBS=[('01','sm002'),('02','sm024'),('03','sm004'),('04','sm005'),('05','sm022'),('06','sm021')]
if __name__=='__main__':
    only=sys.argv[3:] 
    for m,s in JOBS:
        if only and m not in only: continue
        for part in ('body','equipment','helmet','head'):
            f=[x for x in (tga(m,f'{s}_{part}_color_acu'),tga(m,f'{s}_{part}_color')) if os.path.exists(x)]
            if not f: continue
            im=load(f[0]); 
            if part=='helmet': im=im.resize((1024,1024),Image.LANCZOS)
            sp=load(tga(m,f'{s}_{part}_specular'),im.size); nr=load(tga(m,f'{s}_{part}_normal'),im.size); nr.save(os.path.join(OUT,f'{s}_{part}_nrm.jpg'),quality=90)
            for side in ('ru','ua'):
                a,sk=cloth(im,side,int(m)*10+(side=='ua'),patches=PATCH.get(s,[]) if part=='body' else [],head=part=='head'); 
                sv(a,f'{s}_{part}_{side}.jpg'); sv(orm(sp,a,sk),f'{s}_{part}_{side}_orm.jpg',85)
                if part in('body','head'):
                    spots=[(.5,.6,.10),(.42,.52,.06),(.17,.33,.09),(.12,.18,.05),(.83,.64,.07),(.17,.92,.05)] if part=='body' else [(.42,.42,.07),(.56,.30,.05),(.5,.62,.09)]
                    wa,wm=blood(a,int(m)+40,spots); sv(wa,f'{s}_{part}_{side}_w.jpg'); sv(orm(sp,wa,sk,wm),f'{s}_{part}_{side}_w_orm.jpg',85)
        print(m,'ok',flush=True)
