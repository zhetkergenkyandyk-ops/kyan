import numpy as np,subprocess,os
SR=32000;import os,tempfile
O=os.path.dirname(os.path.dirname(os.path.abspath(__file__)))+'/game/assets/snd/';RAW=os.path.join(tempfile.mkdtemp(),'a.raw');rng=np.random.default_rng(7)
def T(d):return np.arange(int(d*SR))/SR
def f(m):return 440*2**((m-69)/12)
def env(n,a,d):t=np.arange(n)/SR;return np.minimum(t/max(a,1e-4),1)*np.exp(-t/d)
def lp(x,k):
    X=np.fft.rfft(x);q=np.fft.rfftfreq(len(x),1/SR);return np.fft.irfft(X/(1+(q/k)**4),len(x))
def hp(x,k):return x-lp(x,k)
def save(n,x,g=.9,fl=False):
    x=x/np.abs(x).max()*g;p=O+n;(x*32767).astype('<i2').tofile(RAW)
    ch='2' if x.ndim==2 else '1';out=p+('.flac' if fl else '.wav')
    subprocess.run(['ffmpeg','-y','-loglevel','error','-f','s16le','-ar',str(SR),'-ac',ch,'-i',RAW]+(['-compression_level','12'] if fl else [])+[out],check=True)
def pluck(m,d,b=.35):
    t=T(d);w=f(m);return (np.sin(2*np.pi*w*t)+b*np.sin(4*np.pi*w*t)*np.exp(-t*9)+.2*np.sin(6*np.pi*w*t)*np.exp(-t*16))*env(len(t),.004,d*.32)
def bell(m,d):t=T(d);w=f(m);return np.sin(2*np.pi*w*t+2.2*np.exp(-t*7)*np.sin(2*np.pi*w*3.5*t))*env(len(t),.002,d*.3)
def saw(m,d,cut=1800):
    t=T(d);x=sum(((f(m+k)*t)%1)*2-1 for k in(-.08,0,.08))/3;return lp(x,cut)*np.minimum(t/.03,1)*np.minimum((d-t)/.08,1).clip(0,1)
def square(m,d):t=T(d);return lp(np.sign(np.sin(2*np.pi*f(m)*t))*.6,3200)*env(len(t),.004,d*.45)
def bass(m,d):t=T(d);w=f(m);return np.tanh(1.8*(np.sin(2*np.pi*w*t)+.4*np.sin(4*np.pi*w*t)))*env(len(t),.005,d*.7)
def kick():t=T(.28);return np.sin(2*np.pi*(48*t+ 9*(1-np.exp(-t*28))))*np.exp(-t*13)
def snare():t=T(.2);return hp(rng.normal(size=len(t)),1200)*np.exp(-t*24)*.5+np.sin(2*np.pi*190*t)*np.exp(-t*30)*.6
def hat(d=.05):t=T(d);return hp(rng.normal(size=len(t)),6500)*np.exp(-t*70)*.5
def clap():
    t=T(.2);x=hp(rng.normal(size=len(t)),900);e=sum(np.where(t>=o,np.exp(-(t-o)*60),0) for o in(0,.012,.024));return x*e*.4
def track(name,bpm,chords,scale,lead,style,seed,bars=16):
    r=np.random.default_rng(seed);b=60/bpm;n=int(bars*4*b*SR);M=np.zeros((n,2))
    def add(x,at,g,pan=0):
        i=int(at*SR);ix=(i+np.arange(len(x)))%n   # хвосты заворачиваются в начало — бесшовная петля
        np.add.at(M,(ix,0),x*g*(1-max(pan,0)));np.add.at(M,(ix,1),x*g*(1+min(pan,0)))
    motif=[r.choice([0,1,2,2,4,4,5,7]) for _ in range(8)];rh=[0,.75,1.5,2,2.5,3,3.5] if style!='calm' else [0,1,1.5,2.5,3]
    K,Sn,Cl=kick(),snare(),clap()
    for B in range(bars):
        ro,q=chords[B%len(chords)];t0=B*4*b;sec=B//4
        for k in q:add(saw(ro+k,4*b,900+300*(sec%2)),t0,.07,(k%5-2)*.2)
        for s in range(8):
            if style=='calm' and s%2:continue
            add(bass(ro-24+(12 if s%4==3 else 0),b*.48),t0+s*b/2,.3)
        for s in range(16):
            if (sec>0 or style=='calm') and (s%2==0 or style=='fast'):
                add(pluck(ro+q[(s*2+s//3)%len(q)]+12*(1+(s//4)%2),.35),t0+s*b/4,.07,(-.5 if s%4<2 else .5))
        mot=motif if B%4<3 else motif[::-1]
        for i,h in enumerate(rh):
            if sec==2 and i%2 and style!='fast':continue
            dg=mot[i]+(B%2)*(1 if i>4 else 0);cand=scale[dg%len(scale)]+12*(dg//len(scale))
            on=[(ro+c)%12 for c in q]
            if h in(0,2):cand=min((c+12*o for c in on for o in range(-1,3)),key=lambda c:abs(c-cand)+.01*c)
            add(lead(60+cand+(12 if sec==3 else 0),.6),t0+h*b,.17,.12);add(lead(60+cand,.5),t0+(h+.75)*b,.05,-.6)
        for s in range(4):
            if style!='calm' or s%2==0:add(K,t0+s*b,.55)
            if s%2:add(Cl if style!='calm' else hat(.1),t0+s*b,.5);add(Sn,t0+s*b,.22 if style!='calm' else 0)
            add(hat(),t0+(s+.5)*b,.24,.3)
            if style=='fast':add(hat(),t0+(s+.25)*b,.12,-.3);add(hat(),t0+(s+.75)*b,.12,-.3)
        if B%8==7:
            for s in range(4):add(Sn,t0+(3+s/4)*b,.15+.07*s)
    save(name,np.tanh(M*1.15),.8,True)

def noise(d):return rng.normal(size=int(d*SR))
def chill(name,bpm,chords,seed,bright=1.0,bars=16):   # мягкий кофейный лоу-фай
    r=np.random.default_rng(seed);b=60/bpm;n=int(bars*4*b*SR);M=np.zeros((n,2))
    def add(x,at,g,pan=0):
        i=int(at*SR);ix=(i+np.arange(len(x)))%n;np.add.at(M,(ix,0),x*g*(1-max(pan,0)));np.add.at(M,(ix,1),x*g*(1+min(pan,0)))
    def ep(m,d):
        t=T(d);w=f(m);return (np.sin(2*np.pi*w*t+1.1*np.exp(-t*3)*np.sin(2*np.pi*w*t))+.15*np.sin(4*np.pi*w*t)*np.exp(-t*6))*env(len(t),.008,d*.45)*(1+.08*np.sin(2*np.pi*4.5*t))
    K,H=kick(),hat()
    pent=[0,2,4,7,9]
    for B in range(bars):
        ro,q=chords[B%len(chords)];t0=B*4*b
        for i,k in enumerate(q):
            add(ep(ro+k,b*2.6),t0+i*.018,.13,(i-1.5)*.2);add(ep(ro+k,b*1.3),t0+2.5*b+i*.012,.07,(1.5-i)*.2)
        for at,off,d in((0,0,1.4),(1.75,7,.5),(2.5,0,1.0),(3.5,q[1],.5)):add(bass(ro-24+off,b*d),t0+at*b,.22)
        if B>=2:
            for at in(0,.5,1.5,2,2.75,3.5):
                if r.random()<.55:
                    nt=ro+q[int(r.integers(len(q)))]+12;add(bell(nt,.9) if bright>.9 else ep(nt,.9),t0+at*b,.085,r.uniform(-.5,.5))
        for s in range(4):
            if s in(0,2):add(lp(K,900),t0+(s+(.0 if s==0 else .25))*b,.42)
            if s in(1,3):add(lp(snare(),2500*bright),t0+s*b,.2)
            add(H,t0+s*b,.09*bright,.3);add(H,t0+(s+.62)*b,.14*bright,-.3)
    crack=np.zeros(n);ix=rng.integers(0,n,int(n/SR*14));crack[ix]=rng.uniform(-1,1,len(ix))
    M+=(hp(lp(crack,5000),600)*.12+lp(noise(n/SR),1800)[:n]*.004)[:,None]
    save(name,np.tanh(lp(M[:,0],7000)[:,None]*[1,0]+lp(M[:,1],7000)[:,None]*[0,1]),.75,True)
M7,m7,D7=[0,4,7,11],[0,3,7,10],[0,4,7,10]
chill('m_menu',84,[(53,M7),(52,m7),(50,m7),(48,M7)],1)
chill('m_morning',92,[(48,M7),(57,m7),(53,M7),(55,D7)],2,1.3)
chill('m_day',104,[(55,M7),(52,m7),(57,m7),(50,D7)],3,1.2)
chill('m_sunset',82,[(53,M7),(55,D7),(52,m7),(57,m7)],4,.9)
chill('m_evening',72,[(50,m7),(55,D7),(48,M7),(45,m7)],5,.8)
def sweep(a,b,d,sh=1.):t=T(d);k=(t/d)**sh;w=a*(b/a)**k;return np.sin(2*np.pi*np.cumsum(w)/SR)
def seq(ns,st,ins=bell,d=.5):
    x=np.zeros(int((len(ns)*st+d+.05)*SR))
    for i,m in enumerate(ns):
        for k in(m if isinstance(m,tuple) else (m,)):y=ins(k,d);j=int(i*st*SR);x[j:j+len(y)]+=y
    return x
# мяу: пила с плавающим тоном и двумя «гласными» формантами
def meow(n,d,lo,hi,g):
    t=T(d);k=t/d;fr=lo+(hi-lo)*np.sin(np.pi*np.minimum(k*1.25,1))**.8-(k>.8)*(k-.8)*(hi-lo)*1.5;ph=np.cumsum(fr)/SR
    src=sum(np.sin(2*np.pi*h*ph)/h**.8 for h in range(1,14))
    f1=lp(src,1100)-lp(src,500);f2=lp(src,3200)-lp(src,1800);mix=np.sin(np.pi*np.minimum(k*1.1,1))
    x=(f1*(.4+mix)+f2*(1.1-mix)*.8+lp(src,600)*.25)*np.sin(np.pi*k)**.6
    save(n,x,g)
meow('meow',.55,430,720,.6);meow('meow2',.38,520,880,.55);meow('meow3',.7,360,600,.55)
t=T(.9);x=lp(noise(.9),300)*(.55+.45*np.sin(2*np.pi*26*t))**3*np.sin(np.pi*t/.9);save('purr',x,.7)
t=T(.7);x=(lp(noise(.7),2500)-lp(noise(.7),600))*.3*np.sin(np.pi*t/.7)**.5
for i in range(26):
    j=int(rng.uniform(.02,.62)*SR);y=sweep(rng.uniform(350,600),rng.uniform(800,1500),.045)*np.hanning(int(.045*SR))*.45;x[j:j+len(y)]+=y
save('pour',x,.6)
save('drop',sweep(900,280,.12,.5)*env(int(.12*SR),.003,.05),.55)
x=np.zeros(int(1.0*SR))
for i in range(9):
    y=(hp(noise(.07),2000)*.6+sweep(2600,2100,.07)*.25)*env(int(.07*SR),.004,.022);j=int((.02+i*.1)*SR);x[j:j+len(y)]+=y
save('shake',x,.6)
save('bell',seq([(91,95),(91,98)],.13,bell,1.1),.55)
save('magic',seq([72,76,79,83,84,88,91,95,(96,100)],.065,bell,.8),.65)
t=T(.4);save('paper',hp(noise(.4),2500)*np.sin(np.pi*t/.4)**2*(.6+.4*np.sin(2*np.pi*17*t)),.4)
save('coin',np.where(T(.28)<.06,np.sin(2*np.pi*988*T(.28)),np.sin(2*np.pi*1319*T(.28)))*env(len(T(.28)),.002,.09),.5)
save('button',seq([76],.05,pluck,.16),.45);save('buy',seq([79,84,(88,91)],.09,bell,.8),.7);save('good',seq([72,76,79,(84,88)],.08,bell,.8),.7)
save('meh',seq([67,64],.14,pluck,.4),.55);save('yuck',sweep(320,90,.5)*np.sin(2*np.pi*22*T(.5))*env(int(.5*SR),.01,.3),.55)
