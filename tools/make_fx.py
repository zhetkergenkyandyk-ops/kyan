# Декали: кровь, копоть, пробоина. python make_fx.py <game/tex>
import sys,numpy as np; from PIL import Image,ImageFilter
O=sys.argv[1]; R=np.random.default_rng(4)
def noise(n,o=5,p=.55):
    a=np.zeros((n,n))
    for i in range(o): k=4*2**i; g=Image.fromarray((R.random((k+1,k+1))*255).astype('uint8')).resize((n,n),Image.BICUBIC); a+=np.asarray(g)/255.*p**i
    return (a-a.min())/(a.max()-a.min())
def grid(n): y,x=np.mgrid[0:n,0:n]/(n-1)*2-1; return x,y,np.hypot(x,y),np.arctan2(y,x)
def save(n,rgb,a): Image.fromarray((np.dstack([rgb,a]).clip(0,1)*255).astype('uint8')).save(f'{O}/fx_{n}.png')
n=512; x,y,r,t=grid(n); q=noise(n); w=r+(q-.5)*.55; a=np.clip((.50-w)/.05,0,1)
for _ in range(150):
    d=R.uniform(.35,.93); th=R.uniform(0,6.28); s=R.uniform(.006,.035)*(1.15-d); a=np.maximum(a,np.clip((s-np.hypot(x-np.cos(th)*d,y-np.sin(th)*d))/.008,0,1))
q2=noise(n,6); c=np.dstack([.17+.10*q2,.008+.008*q2,.006+.006*q2]); e=np.clip((.50-w)/.22,0,1)[...,None]; save('blood',c*(1.25-.55*e),a*(.86+.14*q2))
x,y,r,t=grid(n); rays=np.interp((t+np.pi)/(2*np.pi)*90,np.arange(91),np.r_[R.random(90),0]); w=r*(.75+.5*rays)+(noise(n)-.5)*.35; a=np.clip((.82-w)/.55,0,1)**1.2*np.clip((1-r)/.15,0,1); g=noise(n,6)[...,None]; save('scorch',np.ones((n,n,3))*[.045,.040,.035]*(.6+.9*g),np.asarray(Image.fromarray(((a*.95>R.random((n,n))*.9+.04)*255).astype('uint8')).filter(ImageFilter.GaussianBlur(.7)))/255.)
n=128; x,y,r,t=grid(n); w=r+(noise(n)-.5)*.35; core=np.clip((.30-w)/.06,0,1); ring=np.clip((.75-w)/.35,0,1); save('hole',np.ones((n,n,3))*.42*(1-core[...,None])*(.8+.4*noise(n)[...,None])+.012,np.maximum(core,ring*.75))
