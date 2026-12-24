# Логотип «НОЛЬ», иконка, баннер. python make_logo.py <game/ui> <шрифт Inter Black> <docs> [фон.png]
import sys,os,numpy as np; from PIL import Image,ImageDraw,ImageFont,ImageFilter
O,F,DOC=sys.argv[1:4]; R=np.random.default_rng(12); os.makedirs(O,exist_ok=True); os.makedirs(DOC,exist_ok=True)
def noise(h,w,o=6,base=5):
    a=np.zeros((h,w))
    for i in range(o): k=base*2**i; g=Image.fromarray((R.random((k,int(k*w/h)+1))*255).astype('uint8')).resize((w,h),Image.BICUBIC); a+=np.asarray(g)/255.*.55**i
    return (a-a.min())/(a.max()-a.min())
def ring(S,scale=1.):   # О — отверстие с рваным краем и прицельными рисками
    y,x=np.mgrid[0:S,0:S]/S*2-1; r=np.hypot(x,y); t=np.arctan2(y,x); out=np.clip((.92-r)/.008,0,1); j=.50+.035*np.sin(t*7+1)+.03*np.interp((t+np.pi)/(2*np.pi)*46,np.arange(47),np.r_[R.random(46),0]); inn=np.clip((r-j)/.010,0,1); a=out*inn
    for k in range(9):
        th=R.uniform(0,6.28); L=R.uniform(.60,.86); d=np.abs(np.sin(t-th))*r; m=(np.cos(t-th)>0)&(r<L)&(d<.012*(1-r/L)+.003); a[m]=0
    return a
def logo(W=1840,H=920):
    im=Image.new('L',(W,H),0); d=ImageDraw.Draw(im); f=ImageFont.truetype(F,int(H*.56)); y0=int(H*.10); x=int(W*.02); cap=f.getbbox('Н'); ch=cap[3]-cap[1]; red=np.zeros((H,W))
    A=np.zeros((H,W))
    for c in 'НОЛЬ':
        if c=='О':
            S=int(ch*1.12); a=ring(S); yy=y0-int(ch*.06); red[yy:yy+S,x:x+S]=np.maximum(red[yy:yy+S,x:x+S],a); x+=S+int(W*.014); continue
        b=f.getbbox(c); d.text((x-b[0],y0-cap[1]),c,font=f,fill=255); x+=b[2]-b[0]+int(W*.020)
    A=np.asarray(im)/255.; xr=x
    # трафаретные перемычки
    A[y0+int(ch*.47):y0+int(ch*.47)+int(ch*.035)]*=0; 
    n=noise(H,W); n2=noise(H,W,7,24); wear=np.clip((n*.6+n2*.4-.36)/.05,0,1); A*=wear; red*=np.clip((n2*.6+n*.4-.32)/.05,0,1)
    f2=ImageFont.truetype(F,int(H*.062)); im2=Image.new('L',(W,H),0); d2=ImageDraw.Draw(im2); yb=y0+ch+int(H*.10); d2.rectangle((int(W*.02),yb,xr-int(W*.02),yb+int(H*.008)),fill=210)
    tx='Н У Л Е В А Я   Л И Н И Я'; d2.text((int(W*.02),yb+int(H*.045)),tx,font=f2,fill=225); b=f2.getbbox('BODYCAM'); d2.text((xr-int(W*.02)-b[2],yb+int(H*.045)),'BODYCAM',font=f2,fill=225); t=np.asarray(im2)/255.
    rgb=np.zeros((H,W,3)); a=np.maximum(np.maximum(A,red),t); w=np.array([.93,.92,.88])*(.86+.14*n2[...,None]); rd=np.array([.78,.10,.055])*(.8+.3*n[...,None]); rgb=np.where((red>np.maximum(A,t))[...,None],rd,w)
    return Image.fromarray((np.dstack([rgb,a]).clip(0,1)*255).astype('uint8')).crop((0,0,W,yb+int(H*.16)))
L=logo(); L.save(O+'/logo.png'); print(L.size)
S=512; a=ring(S); y,x=np.mgrid[0:S,0:S]/S*2-1; n=noise(S,S); bg=np.ones((S,S,3))*[.055,.055,.052]*(.7+.8*n[...,None]); c=bg*(1-a[...,None])+np.array([.80,.11,.06])*(.8+.35*n[...,None])*a[...,None]; dot=np.clip((.05-np.hypot(x,y))/.01,0,1)[...,None]; c=c*(1-dot)+np.array([.95,.93,.9])*dot; m=Image.new('L',(S,S),0); ImageDraw.Draw(m).rounded_rectangle((0,0,S-1,S-1),92,fill=255); ic=Image.fromarray((np.dstack([c,np.asarray(m)/255.]).clip(0,1)*255).astype('uint8')); ic.save(O+'/icon.png'); ic.save(O+'/icon.ico',sizes=[(16,16),(32,32),(48,48),(64,64),(128,128),(256,256)])
W,H=1600,640
if len(sys.argv)>4: b=Image.open(sys.argv[4]).convert('RGB'); k=W/b.width; b=b.resize((W,int(b.height*k))); y0=(b.height-H)//2; b=b.crop((0,y0,W,y0+H)); q=np.asarray(b)/255.; 
else: q=np.ones((H,W,3))*.10*(.5+noise(H,W)[...,None])
x=np.linspace(0,1,W)[None,:,None]; q=q*(.28+.72*np.clip((x-.35)/.5,0,1)); b=Image.fromarray((q.clip(0,1)*255).astype('uint8')); l=L.resize((760,int(760*L.height/L.width))); b.paste(l,(60,(H-l.height)//2),l); b.save(DOC+'/banner.jpg',quality=90)
bk=Image.new('RGB',L.size,(18,18,17)); bk.paste(L,(0,0),L); bk.save(DOC+'/logo.png')
