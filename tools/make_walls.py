# Обои и крашеные стены квартиры. python make_walls.py <game/tex>
import sys,numpy as np; from PIL import Image,ImageFilter
O=sys.argv[1]; R=np.random.default_rng(9); n=1024
def noise(o=6,p=.55,base=4):
    a=np.zeros((n,n))
    for i in range(o):
        k=base*2**i; g=R.random((k,k)); g=np.pad(g,((2,2),(2,2)),mode='wrap'); im=Image.fromarray((g*255).astype('uint8')).resize(((k+4)*n//k,)*2,Image.BICUBIC); c=2*n//k; a+=np.asarray(im)[c:c+n,c:c+n]/255.*p**i
    return (a-a.min())/(a.max()-a.min())
def nrm(h,s): gx=(np.roll(h,1,1)-np.roll(h,-1,1))*s; gy=(np.roll(h,1,0)-np.roll(h,-1,0))*s; v=np.dstack([gx,-gy,np.ones_like(h)]); v/=np.linalg.norm(v,axis=2,keepdims=True); return v*.5+.5
def save(name,rgb,rough,h,s):
    Image.fromarray((rgb.clip(0,1)*255).astype('uint8')).save(f'{O}/{name}_d.jpg',quality=90); Image.fromarray((nrm(h,s)*255).astype('uint8')).save(f'{O}/{name}_n.jpg',quality=90); Image.fromarray((np.dstack([np.ones((n,n)),rough,np.zeros((n,n))]).clip(0,1)*255).astype('uint8')).save(f'{O}/{name}_a.jpg',quality=85)
y,x=np.mgrid[0:n,0:n]/n
# обои: полосы и мелкий ромбовидный цветок
st=(np.sin(x*2*np.pi*8)>0)*1.; e=np.abs(np.sin(x*2*np.pi*8)); u=(x*8)%1-.5; v=(y*8+np.floor(x*8)*.5)%1-.5; r=np.hypot(u,v*1.2); t=np.arctan2(v*1.2,u); fl=np.clip((.20*(1+.45*np.cos(5*t))-r)/.03,0,1); leaf=np.clip((.05-np.abs(u-.12*np.sin(v*9)))/.02,0,1)*(np.abs(v)>.2)
base=np.array([.60,.53,.41]); rgb=np.ones((n,n,3))*base*(1-.07*st[...,None]); rgb=rgb*(1-.5*fl[...,None])+np.array([.46,.27,.20])*.5*fl[...,None]; rgb=rgb*(1-.35*leaf[...,None])+np.array([.36,.38,.24])*.35*leaf[...,None]
q=noise(); q2=noise(7,.7,8); rgb*=(.86+.20*q[...,None])*(.95+.1*q2[...,None]); rgb-=np.clip(q-.70,0,1)[...,None]*np.array([.12,.16,.2]); save('wallpaper_home',rgb,.72+.15*q2-.15*fl,q2*.3+fl*.25+st*.1,3.)
# крашеная панель: снизу масляная краска, сверху побелка
b=(y>.42)*1.; ln=np.clip(1-np.abs(y-.42)/.006,0,1); q=noise(); q2=noise(7,.7,8); rgb=np.where(b[...,None]>0,np.array([.30,.40,.36]),np.array([.62,.60,.54]))*(.88+.17*q[...,None])*(.95+.1*q2[...,None]); rgb=rgb*(1-ln[...,None])+np.array([.16,.24,.21])*ln[...,None]; rgb-=np.clip(y-.93,0,1)[...,None]*1.8*np.array([1,1,1])*.4
save('panel_home',rgb,np.where(b>0,.38+.2*q2,.85),q2*.35+q*.5+b*.1,3.)
