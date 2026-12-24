# Звуки: синтез (выстрелы, взрывы, моторы, музыка) + записи Red Eclipse (CC BY-SA 3.0). python make_sfx.py <red eclipse sounds> <tts> <game/sfx>
import sys,os,numpy as np,subprocess
from scipy.signal import butter,sosfilt,fftconvolve
from scipy.io import wavfile
RE,TTS,OUT=sys.argv[1:4]; SR=44100; os.makedirs(OUT,exist_ok=True); IDX={}; R=np.random.default_rng(7)
def bp(x,lo=None,hi=None,o=2):
    if lo: x=sosfilt(butter(o,lo/(SR/2),'high',output='sos'),x)
    if hi: x=sosfilt(butter(o,min(hi,SR*.49)/(SR/2),'low',output='sos'),x)
    return x
N=lambda t:R.standard_normal(int(t*SR)); tt=lambda t:np.arange(int(t*SR))/SR; ex=lambda t,d:np.exp(-tt(t)/d)
def save(n,x,g=.9,rate=SR,fade=True):
    x=np.asarray(x,float); x=x/(np.abs(x).max()+1e-9)*g
    if fade: k=min(len(x)//8,int(.02*SR)); x[-k:]*=np.linspace(1,0,k)
    if rate!=SR: 
        m=int(len(x)*rate/SR); x=np.interp(np.arange(m)*SR/rate,np.arange(len(x)),bp(x,None,rate*.45))
    wavfile.write(f'{OUT}/{n}.wav',rate,(x*32767).astype(np.int16)); b=n.rstrip('0123456789'); k=n[len(b):]; IDX[b]=max(IDX.get(b,1),int(k or 1))
def pad(x,L): L=int(L*SR); return np.r_[x,np.zeros(max(0,L-len(x)))][:L]
def add(*xs): L=max(map(len,xs)); return sum(np.r_[x,np.zeros(L-len(x))] for x in xs)
def at(x,t): return np.r_[np.zeros(int(t*SR)),x]
def og(p,f=''): b=subprocess.run(['ffmpeg','-v','error','-i',f'{RE}/{p}.ogg','-ac','1','-ar',str(SR)]+(['-af',f] if f else [])+['-f','f32le','-'],capture_output=True).stdout; return np.frombuffer(b,'f4').astype(float)
def tail(L,d,lo,hi,dens=1.): x=bp(N(L),lo,hi)*np.exp(-tt(L)/d); return x/np.abs(x).max()
def sat(x,k): return np.tanh(x*k)
def shot(v=1.,far=0):
    c=bp(N(.5),1400,9000)*ex(.5,.006); c/=np.abs(c).max(); b=bp(N(.5),160,1500)*ex(.5,.035); b/=np.abs(b).max(); t=tt(.5); th=np.sin(2*np.pi*np.cumsum(48+130*np.exp(-t/.018))/SR)*ex(.5,.06); m=at(bp(N(.05),2500,7000)*ex(.05,.006),.045); m/=np.abs(m).max()
    x=sat(add(c*1.1*(1-far),b*.95,th*1.1,m*.16*(1-far)),2.2); tl=tail(1.6,.28,120,2200-900*far); echo=at(tail(1.4,.35,90,900),.11+R.uniform(0,.05)); return add(x*(1-.35*far),tl*(.22+.25*far),echo*(.10+.22*far))
def boom(k):
    L=3.8; t=tt(L); s=np.sin(2*np.pi*np.cumsum((26+75*np.exp(-t/.05))/k)/SR)*np.exp(-t/(.42*k)); c=bp(N(L),900,8000)*np.exp(-t/.018); b=bp(N(L),60,900)*np.exp(-t/(.16*k)); r=bp(N(L),30,240)*np.exp(-t/(.9*k)); n=lambda x:x/np.abs(x).max()
    deb=np.zeros(int(L*SR)); 
    for _ in range(70): q=int(R.uniform(.35,3.)*SR); g=bp(N(.05),500,5000)*ex(.05,.007)*R.uniform(.02,.16)*np.exp(-q/SR/1.2); e=min(len(deb),q+len(g)); deb[q:e]+=g[:e-q]
    return sat(n(s)*1.3+n(c)*.8+n(b)*1.1+n(r)*.7,1.9)+deb*1.3
for i in (1,2,3): save(f'ak{i}',shot(),.95); 
for i in (1,2,3): save(f'ak_far{i}',bp(shot(1,1),None,1500),.8)
# «ak3» — чужая стрельба рядом
for i in (1,2,3): save(f'akz{i}',bp(shot(1,.45),None,5200),.9)
for i in (1,2): save(f'boom{i}',boom(1.),.95); save(f'boom_big{i}',boom(1.5),.98); save(f'boom_far{i}',bp(add(boom(1.8),at(tail(3.5,1.1,30,160),.3)*.7),None,190),.85)
t=tt(1.25); save('whistle',(np.sin(2*np.pi*np.cumsum(2100-1250*(t/1.25)**1.4+30*np.sin(t*70))/SR)*.4+bp(N(1.25),700,2600)*.35)*np.minimum(1,t/.7)**2,.6)
t=tt(1.6); save('whistle_low',(np.sin(2*np.pi*np.cumsum(1300-700*(t/1.6))/SR)*.2+bp(N(1.6),400,1500)*.4)*np.minimum(1,t/1.)**2,.4)
for i in (1,2,3): t=tt(.32); f=R.uniform(2200,3400); save(f'whiz{i}',add(bp(N(.32),1500,7500)*np.exp(-((t-.05)/.035)**2)*1.2,np.sin(2*np.pi*np.cumsum(f*np.exp(-t*2.6))/SR)*np.exp(-((t-.09)/.07)**2)*.3),.8)
for i in (1,2,3): x=bp(N(.25),80,900)*ex(.25,.03); w=bp(N(.25),900,3500)*ex(.25,.012)*.4; save(f'hit_flesh{i}',add(x,w),.8)
for i in (1,2,3): save(f'hit_dirt{i}',add(bp(N(.4),200,2500)*ex(.4,.03),at(bp(N(.3),1200,6000)*ex(.3,.06)*.15,.03)),.75)
for i in (1,2): save(f'ricochet{i}',og('weapons/ricochet',f'asetrate={44100*(1.1-.2*i)},aresample=44100') if i==1 else (lambda t:np.sin(2*np.pi*np.cumsum(3300*np.exp(-t*1.7)+140*np.sin(t*90))/SR)*np.exp(-t/.16))(tt(.7)),.55)
t=tt(.5); save('pl_hit',sat(np.sin(2*np.pi*np.cumsum(50+120*np.exp(-t/.02))/SR)*ex(.5,.09)*1.4+bp(N(.5),300,3000)*ex(.5,.02)*.5,2),.95)
P=['player/pain','player/pain2','player/pain3','player/pain4','player/pain5','player/pain6']
for i,p in enumerate(P[:4],1): save(f'pain{i}',og(p,'highpass=f=120'),.7)
for i,p in enumerate(P[2:6],1): save(f'painz{i}',og(p,'asetrate=41000,aresample=44100'),.7)
[save(f'ua_die{i}',og('player/'+p,'asetrate=47000,aresample=44100'),.7) for i,p in enumerate(('death2','death4','death5'),1)]; save('pain_low',og('player/pain5','asetrate=39000,aresample=44100,lowpass=f=2600'),.6)
for i,p in enumerate(('player/death','player/death2','player/death3','player/death4','player/death5'),1): save(f'die{i}',og(p),.75)
def click(f=3000,d=.01,L=.09): return bp(N(L),f*.4,f*2.2)*ex(L,d)+np.sin(2*np.pi*f*tt(L))*ex(L,d*.8)*.3
def mv(L,lo=400,hi=4000): e=np.sin(np.pi*tt(L)/L)**1.5*(1+.6*bp(N(L),None,12)/ (np.abs(bp(N(L),None,12)).max()+1e-9)); return bp(N(L),lo,hi)*e
rl=np.zeros(int(2.6*SR))
for q,x,g in ((.15,mv(.35),.12),(.42,click(1700,.018,.14),.8),(.46,mv(.3,300,3000),.15),(.95,mv(.4),.13),(1.32,click(1200,.022,.16),.9),(1.36,click(2600,.012),.7),(1.85,click(2100,.02,.14),.8),(1.98,click(3000,.016,.14),1.),(2.0,click(900,.03,.2),.5)): i=int(q*SR); rl[i:i+len(x)]+=(x/np.abs(x).max()*g)[:len(rl)-i]
save('reload',rl,.7); save('dry',click(2600,.008),.5); save('click',click(1900,.006),.4); save('pin',add(click(4200,.03,.2),at(click(3300,.02,.2),.13)),.4)
save('cloth',add(mv(1.1,500,5000),at(mv(.7,700,4500),.35)),.35); save('throw',mv(.35,300,3500),.4)
for i in (1,2): save(f'gear{i}',add(mv(.2,1500,7000)*.3,at(click(3800,.006),.04)*.2,at(click(2900,.005),.1)*.15),.3)
for i in range(1,5): t=tt(.28); a=bp(N(.28),90,700)*ex(.28,.035); b=at(bp(N(.2),700,3800)*np.sin(np.pi*tt(.2)/.2)**2*(.5+.5*np.sin(2*np.pi*(35+9*i)*tt(.2))),.05)*.3; save(f'mud_step{i}',add(a,b),.7)
for i,s in enumerate(('concstep','concstep2','concstep3','concstep4'),1): save(f'conc_step{i}',og('player/'+s),.6)
for i in range(1,5): save(f'wood_step{i}',add(np.sin(2*np.pi*(95+12*i)*tt(.2))*ex(.2,.03),bp(N(.2),200,1800)*ex(.2,.02)*.6),.6)
for i in range(1,5): t=tt(.35); save(f'snow_step{i}',bp(N(.35),900,6000)*np.sin(np.pi*t/.35)**2*(R.random(len(t))**3),.5)
for i in (1,2): save(f'bodyfall{i}',add(bp(N(.6),50,500)*ex(.6,.06),at(bp(N(.5),300,2500)*ex(.5,.05)*.35,.12),at(click(2500,.01),.17)*.1),.8)
save('crash',add(og('sfx/debris'),bp(N(.4),1000,8000)*ex(.4,.03)),.7); save('fire',og('ambience/fire')[:int(9*SR)],.6,22050)
# моторы (бесшовные петли)
def motor(base,L=4.,var=.02,harm=10,nz=.25,det=(0,3,-4,6)):
    n=int(L*SR); t=np.arange(n)/SR; x=np.zeros(n)
    for d in det:
        f=round((base+d)*L)/L; ph=2*np.pi*f*t+var*30*np.sin(2*np.pi*round(1.5*L)/L*t+d)+var*18*np.sin(2*np.pi*round(5.25*L)/L*t+2*d)
        for h in range(1,harm): x+=np.sin(ph*h+d*h)/h**.85
    z=np.fft.irfft(np.fft.rfft(R.standard_normal(n))*np.exp(-((np.fft.rfftfreq(n,1/SR)-base*9)/(base*6))**2),n); return x/np.abs(x).max()+z/np.abs(z).max()*nz
save('fpv',motor(232,var=.05,harm=14),.85,fade=False); save('fpv_in',bp(motor(210,var=.03,harm=9),120,3400),.6,22050,False); save('mavic',bp(motor(118,var=.012,harm=9,nz=.2),200,5000),.6,fade=False); save('mavic_in',bp(motor(110,var=.01,harm=5),100,1500),.4,22050,False)
t=tt(1.6); save('fpv_dive',bp(sum(np.sin(2*np.pi*np.cumsum((250+210*t+d)*h)/SR)/h**.8 for h in range(1,12) for d in (0,5,-6)),150,9000)*np.minimum(1,t/.2),.9)
def engine(L=4.): n=int(L*SR); t=np.arange(n)/SR; x=np.zeros(n); f=round(27*L)/L; [x.__iadd__(np.sin(2*np.pi*f*h/2*t+h*h)/h**.9*(1+.3*np.sin(2*np.pi*round(L*1.)/L*t))) for h in range(1,18)]; z=np.fft.irfft(np.fft.rfft(R.standard_normal(n))*(np.fft.rfftfreq(n,1/SR)<500)*(np.fft.rfftfreq(n,1/SR)>40),n); return sat(x/np.abs(x).max()+z/np.abs(z).max()*.5,1.5)
save('engine',engine(),.7,22050,False)
save('static',bp(N(1.4),300,7000)*(R.random(int(1.4*SR))**.5),.5); t=tt(.09); save('beep',np.sin(2*np.pi*1250*t)*np.minimum(1,(.09-t)/.02)*np.minimum(1,t/.005),.35); save('radio_on',add(click(2000,.004)*.5,at(bp(N(.12),900,3500),.02)*.25),.35); save('radio_off',add(bp(N(.10),900,3500)*.25,at(click(1700,.004),.10)*.5),.35)
t=tt(.95); hb=lambda q:np.exp(-((t-q)/.045)**2)*np.sin(2*np.pi*52*(t-q)+1); save('heart',hb(.12)+hb(.36)*.7,.9,22050)
t=tt(7.); save('ring',np.sin(2*np.pi*5200*t)*np.exp(-t/2.2)*.6+np.sin(2*np.pi*4730*t)*np.exp(-t/1.5)*.3,.35)
def lp(x,c=1.): k=int(c*SR); y=x[:-k].copy(); w=np.linspace(0,1,k); y[:k]=y[:k]*w**.5+x[-k:]*(1-w)**.5; return y
save('wind',lp(og('ambience/wind')[:int(20*SR)]),.5,22050,False); save('wind_cold',lp(og('ambience/hollowwind')[:int(20*SR)]),.5,22050,False); save('rain',lp(og('ambience/morph/rain')[:int(16*SR)]),.5,32000,False); save('night',lp(og('ambience/nightcrickets')[:int(12*SR)]),.3,32000,False); save('drip',lp(og('ambience/cavedrip')[:int(18*SR)]),.5,32000,False); save('birds',lp(og('ambience/forest1')[:int(18*SR)]),.4,32000,False)
# далёкий бой: канонада и очереди
L=34; x=np.zeros(int(L*SR)); fb=bp(boom(1.8),None,150); fs=bp(shot(1,1),None,900)
for _ in range(17): i=int(R.uniform(0,L-5)*SR); g=R.uniform(.15,.9); x[i:i+len(fb)]+=fb/np.abs(fb).max()*g
for _ in range(9):
    i=int(R.uniform(0,L-4)*SR); g=R.uniform(.04,.16)
    for k in range(R.integers(3,9)): j=i+int(k*.1*SR); x[j:j+len(fs)]+=(fs/np.abs(fs).max()*g)[:len(x)-j]
save('front',x+bp(N(L),25,90)*.05,.6,22050,False)
# бытовое
t=tt(1.8); save('phone',np.sign(np.sin(2*np.pi*150*t))*bp(N(1.8),100,900)*((t%.9)<.45)*.4+np.sin(2*np.pi*150*t)*((t%.9)<.45),.4,22050); save('door',add(og('ambience/door')),.5); t=tt(1.3); save('knock',sum(at(np.sin(2*np.pi*140*tt(.2))*ex(.2,.025)+bp(N(.2),200,1500)*ex(.2,.015)*.5,q)[:int(1.*SR)] if 0 else pad(at(np.sin(2*np.pi*140*tt(.2))*ex(.2,.025)+bp(N(.2),200,1500)*ex(.2,.015)*.5,q),1.3) for q in (.05,.28,.52)),.6)
# ---- музыка: тёмный эмбиент, петли по 48 с ----
def note(f,L,a,r,kind=0):
    t=tt(L); e=np.minimum(1,t/a)*np.minimum(1,(L-t)/r); x=np.zeros(len(t))
    for d in (-.35,0,.31):
        for h in range(1,7 if kind==0 else 4): x+=np.sin(2*np.pi*(f*h*(1+d*.004))*t+R.random()*6)/h**(1.6 if kind==0 else 2.4)*(1+.25*np.sin(2*np.pi*(.11+.05*h)*t+h))
    return x*e
def piano(f,L=5.): t=tt(L); return sum(np.sin(2*np.pi*f*h*(1+.0004*h*h)*t)*np.exp(-t*(.7+.55*h))/h**1.3 for h in range(1,8))*np.minimum(1,t/.004)
ir=N(3.2)*np.exp(-tt(3.2)/.8); ir=bp(ir,150,4500); ir/=np.sqrt((ir**2).sum()); rev=lambda x,w=.4:x*(1-w)+fftconvolve(x,ir)[:len(x)]*w
hz=lambda m:440*2**((m-69)/12)
def music(name,ch,mel=(),L=48.,pulse=0,g=.6,sub=1.):
    x=np.zeros(int((L+6)*SR)); s=L/len(ch)
    for i,c in enumerate(ch):
        for k,m in enumerate(c): y=note(hz(m),s+5,2.6,3.,0 if k<2 else 1)*(.5 if k else sub); j=int(i*s*SR); x[j:j+len(y)]+=y[:len(x)-j]
    x/=np.abs(x).max()
    for q,m,v in mel: y=piano(hz(m))*v*.45; j=int(q*SR); x[j:j+len(y)]+=y[:len(x)-j]
    if pulse:
        for q in np.arange(0,L,60/pulse): t=tt(.5); y=np.sin(2*np.pi*np.cumsum(38+70*np.exp(-t/.02))/SR)*ex(.5,.11)*(.55 if int(q*pulse/60+.01)%4 else .85); j=int(q*SR); x[j:j+len(y)]+=y[:len(x)-j]
        for q in np.arange(0,L,30/pulse): y=bp(N(.09),2500,8000)*ex(.09,.016)*.05; j=int(q*SR); x[j:j+len(y)]+=y[:len(x)-j]
    x=rev(x,.45); k=int(6*SR); y=x[:int(L*SR)].copy(); y[:k]+=x[int(L*SR):int(L*SR)+k]; save(name,y,g,32000,False)
A=[(38,50,57,62,65),(34,46,53,58,62),(36,48,55,60,63),(33,45,52,57,60)]
music('m_theme',A,[(q+i*12,n,v) for i,p in enumerate(((74,72,69,65),(70,69,65,62),(72,70,67,63),(69,67,64,57))) for q,n,v in zip((1.,4.,7.,9.5),p,(1,.8,.8,.65))],g=.6)
music('m_calm',[(38,50,57,60),(41,53,57,60),(36,48,55,58),(38,50,53,57)],[(q,n,.6) for q,n in ((2,69),(8,65),(14,67),(20,64),(26,62),(33,65),(38,60),(43,62))],g=.45)
music('m_tense',[(38,39,50),(38,50,51),(36,38,48),(38,44,50)],g=.55,sub=1.3)
music('m_fight',[(38,50,53),(38,50,56),(36,48,51),(34,46,53)],pulse=112,g=.6,sub=1.2)
music('m_sad',[(41,53,60,65),(38,50,57,65),(34,46,58,62),(36,48,55,64)],[(q+i*12,n,.95) for i,p in enumerate(((72,77,76,72),(69,74,72,69),(70,74,72,65),(67,72,71,67))) for q,n in zip((.5,3.5,6.5,9.),p)],g=.55)
# ---- крики: синтез речи ----
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
import ttslib; U=ttslib.uk(TTS); Q=ttslib.ru(TTS,'ruslan')
def say(T,txt,sid=0,sp=1.,pitch=1.,shout=0,room=.12):
    a=T.generate(txt,sid=sid,speed=sp/pitch); x=np.array(a.samples); x=np.interp(np.arange(0,len(x),a.sample_rate*pitch/SR),np.arange(len(x)),x); x/=np.abs(x).max(); 
    if shout: x=sat(bp(x,280,6500),2.5+shout)
    return rev(np.r_[x,np.zeros(int(.35*SR))],room)
for n,L in dict(ua_contact=['Контакт! Попереду!','Бачу! Бачу його!','Вогонь! Вогонь!','Обережно, вони тут!'],ua_nade=['Граната!','Лови!'],ua_giveup=['Не стріляй! Здаюсь!','Все! Все, здаюсь! Не треба!'],ua_moan=['Мамо... мамочко...','Допоможіть... хлопці...','Боже... Боже, як болить...','Не хочу... не хочу...']).items():
    for i,s in enumerate(L,1): lo='moan' in n; save(f'{n}{i}',say(U,s,sid=1,sp=.72 if lo else 1.12,pitch=(.94 if i%2 else 1.) if lo else (1.05 if i%2 else .96),shout=0 if lo else 2,room=.2),.8,32000)
for i in (1,2,3): save(f'ua_pain{i}',og(P[(i*2)%6],'asetrate=46500,aresample=44100'),.75)
for n,L in dict(contact=['Контакт!','Вижу! Вон он!','Бью! Держу!'],moan=['Мама... мамочка...','Пацаны... не бросайте...','Больно... больно, твою мать...']).items():
    for i,s in enumerate(L,1): save(f'{n}{i}',say(Q,s,sp=.75 if n=='moan' else 1.15,shout=0 if n=='moan' else 2),.8,32000)
open(OUT+'/index.lua','w').write('-- создано tools/make_sfx.py: имя → число вариантов\nreturn {'+','.join(f'{k}={v}' for k,v in sorted(IDX.items()))+'}\n'); print(len(IDX),'звуков',round(sum(os.path.getsize(OUT+'/'+f) for f in os.listdir(OUT))/1e6,1),'МБ')
