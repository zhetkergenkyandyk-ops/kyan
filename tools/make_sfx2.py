# Дополнительные звуки (дробовик, пулемёт, гильзы, сирена, генератор…). python make_sfx2.py <red eclipse sounds> <tts> <game/sfx>
import os,sys,re; s=open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'make_sfx.py')).read(); exec(s[:s.index("for i in (1,2,3): save(f'ak{i}'")])
old=dict((k,int(v)) for k,v in re.findall(r'(\w+)=(\d+)',open(OUT+'/index.lua').read()))
n1=lambda x:x/(np.abs(x).max()+1e-9)
def heavy(lo,body,tl,v):
    t=tt(.7); th=np.sin(2*np.pi*np.cumsum(lo+150*np.exp(-t/.022))/SR)*np.exp(-t/.11); b=n1(bp(N(.7),110,1100)*np.exp(-t/body)); c=n1(bp(N(.7),1200,8500)*np.exp(-t/.008)); x=sat(th*1.3+b*1.15+c*.9,2.6); return add(x,tail(2.1,tl,90,1900)*.34,at(tail(1.6,.4,80,800),.13+v*.02)*.16)
for i in (1,2,3): save(f'sg{i}',heavy(38,.055,.36,i),.97)
for i in (1,2,3): save(f'rpk{i}',add(shot(),at(bp(N(.12),900,3800)*ex(.12,.012)*.10,.03),tail(1.8,.36,90,1500)*.18),.97)
for i in (1,2,3):
    t=tt(.5); f=R.uniform(3900,5200); x=sum(np.sin(2*np.pi*f*h*t+h)*np.exp(-t/(.05/h**.5)) for h in (1,1.53,2.37)); y=add(x,at(x*.4,R.uniform(.07,.11)),at(x*.2,R.uniform(.15,.2))); save(f'casing{i}',y,.5)
t=tt(6.); save('siren',np.sin(2*np.pi*np.cumsum(330+150*np.sin(2*np.pi*t/6-1.57))/SR)+.35*np.sin(2*np.pi*np.cumsum(660+300*np.sin(2*np.pi*t/6-1.57))/SR),.5,22050,False)
t=tt(4.); g=sum(np.sin(2*np.pi*round(25*h*4)/4*t+h*1.7)/h**.8 for h in range(1,16)); save('gener',n1(g)*(1+.12*np.sin(2*np.pi*12.5*t))+n1(np.fft.irfft(np.fft.rfft(N(4.))*np.exp(-np.linspace(0,30,len(t)//2+1)),len(t)))*.25,.5,22050,False)
def splash(L): t=tt(L); return add(n1(bp(N(L),300,5000)*np.exp(-t/.09)),at(n1(bp(N(L),900,7000)*np.exp(-t/.05)),.06)*.5)
for i in (1,2,3): save(f'water_step{i}',splash(.45),.6)
save('good',add(np.sin(2*np.pi*660*tt(.9))*ex(.9,.16),at(np.sin(2*np.pi*990*tt(.7))*ex(.7,.2),.12)),.45,32000)
t=tt(1.3); save('shovel',add(n1(bp(N(.5),700,5500)*np.sin(np.pi*tt(.5)/.5)**2)*.8,at(n1(bp(N(.4),80,900)*ex(.4,.06)),.55)),.7)
for k,v in IDX.items(): old[k]=v
open(OUT+'/index.lua','w').write('-- создано tools/make_sfx.py: имя → число вариантов\nreturn {'+','.join(f'{k}={v}' for k,v in sorted(old.items()))+'}\n'); print(len(old),'звуков')
