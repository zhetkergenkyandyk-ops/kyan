# Бесшовная ткань формы для рукавов: python make_camo.py <out/tex>. camo_ru (цифровая флора), camo_ua (пиксель), варианты _w — в крови
import sys,numpy as np; from PIL import Image,ImageFilter
O=sys.argv[1]+'/'; N=1024
def fn(seed,per,oct=4,gain=.55):
    r=np.random.default_rng(seed); a=np.zeros((N,N))
    for o in range(oct):
        k=per*2**o; g=r.random((k,k)); g=np.pad(g,2,mode='wrap'); im=Image.fromarray((g*65535).astype('uint32').astype('int32')).resize(((k+4)*N//k,)*2,Image.BICUBIC); q=2*N//k; a+=np.asarray(im,float)[q:q+N,q:q+N]/65535*gain**o
    return (a-a.min())/(a.max()-a.min())
def pix(a,p): n=N//p; return np.kron(a.reshape(n,p,n,p).mean((1,3)),np.ones((p,p)))
def srgb(*c): return np.array(c)/255.
yy,xx=np.mgrid[0:N,0:N]; weave=(np.sin((xx+yy)*2*np.pi/6)*.5+np.sin((xx-yy)*2*np.pi/6)*.3)+ (np.random.default_rng(3).random((N,N))-.5)*.9
def camo(cols,ths,p,seeds,name):
    c=np.ones((N,N,3))*cols[0]
    for col,th,s in zip(cols[1:],ths,seeds): m=pix(fn(s,5,5,.62),p)>th; c[m]=col
    dirt=fn(77,3,6); wear=fn(78,12,3); c=c*(1+weave[...,None]*.035)*(.80+.30*wear[...,None]); mud=np.clip((dirt-.52)/.25,0,1)[...,None]*.6; c=c*(1-mud)+srgb(92,76,58)*mud*(.85+.15*weave[...,None]*.3)
    Image.fromarray((c.clip(0,1)*255).astype('uint8')).save(O+name+'.jpg',quality=93)
    b=np.clip((fn(91,3,6,.6)-.50)/.05,0,1)[...,None]*.93; ed=np.clip((fn(91,3,6,.6)-.50)/.16,0,1)[...,None]; bl=c*(1-b)+(srgb(72,9,8)*(1-ed)+srgb(38,4,5)*ed)*b; Image.fromarray((bl.clip(0,1)*255).astype('uint8')).save(O+name+'_w.jpg',quality=93)
camo([srgb(98,100,76),srgb(74,80,56),srgb(78,68,52),srgb(46,47,39)],(.50,.60,.66),8,(1,2,3),'camo_ru')
camo([srgb(142,134,106),srgb(112,110,82),srgb(92,80,58),srgb(66,66,50)],(.50,.60,.67),8,(11,12,13),'camo_ua')
h=weave*.5+fn(5,24,3)*3; gx=(np.roll(h,-1,1)-np.roll(h,1,1)); gy=(np.roll(h,-1,0)-np.roll(h,1,0)); n=np.dstack([-gx*.55,gy*.55,np.ones((N,N))]); n/=np.linalg.norm(n,axis=2)[...,None]; Image.fromarray(((n*.5+.5)*255).astype('uint8')).save(O+'camo_nrm.jpg',quality=94)
o=np.dstack([np.clip(.93+weave*.05,0,1),np.clip(.90+weave*.04,0,1),np.zeros((N,N))]); Image.fromarray((o*255).astype('uint8')).save(O+'camo_orm.jpg',quality=92)
