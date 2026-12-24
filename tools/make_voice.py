# Озвучка всех реплик из story*.lua. python make_voice.py <game> <tts> [поток всего]
import sys,os,re,hashlib,subprocess,json,numpy as np; from scipy.signal import butter,sosfilt,fftconvolve
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__))); import ttslib
GAME,T=sys.argv[1:3]; k,n=(int(sys.argv[3]),int(sys.argv[4])) if len(sys.argv)>4 else (0,1); OUT=GAME+'/voice'; os.makedirs(OUT,exist_ok=True); SR=24000
# кто каким голосом: (голос, говорящий, скорость, высота)
WHO={'ТИМУР':('dmitri',0,1.02,1.03),'TH':('dmitri',0,.93,.98),'ДЕД':('ruslan',0,.92,.86),'СТУДЕНТ':('denis',0,1.06,1.10),'АПТЕКА':('denis',0,1.1,.93),'ГРАНИТ':('ruslan',0,1.06,.96),'СОВА':('ruslan',0,1.0,1.06),'МАМА':('irina',0,.9,.95),'ЖЕНЩИНА':('irina',0,.98,1.05),'ГОЛОС ИЗ ПОДВАЛА':('irina',0,1.05,.98),'ВОДИТЕЛЬ':('denis',0,.82,.97),'БОЕЦ':('denis',0,1.1,1.0),'РАНЕНЫЙ':('denis',0,.85,.9),'ОФИЦЕР':('dmitri',0,.95,.9),'ГОЛОС СНАРУЖИ':('ruslan',0,1.1,.92),'ШМЕЛЬ':('ruslan',0,1.08,.91),'САНЯ':('dmitri',0,1.14,1.09),'СОЛДАТ':('uk',1,.96,1.02),'ПЛЕННЫЙ':('denis',0,1.1,1.05),
 'АНДРІЙ':('uk',1,1.0,.95),'ОСТАП':('uk',1,1.1,1.06),'ПОРАНЕНИЙ':('uk',1,.82,1.0),'ВОЕННЫЙ':('uk',1,.98,.89)}
L=[]
for f in ('story1','story2','story3','story4'):
    s=open(f'{GAME}/{f}.lua').read()
    for m in re.finditer(r'S\.(say|bark|radio|think)\(',s):
        d=1; i=m.end(); q=False
        while d: # до закрывающей скобки
            c=s[i]
            if c=='"': q=not q
            elif not q: d+=(c in '({')-(c in ')}')
            i+=1
        body=s[m.end():i-1]; st=re.findall(r'"([^"]*)"',re.sub(r'S\.flag\("\w+"\)','',re.sub(r'(clip|after|anim|tr) = "[^"]*"','',body)))
        if m[1]=='think': L+=[('TH',x,0) for x in st]
        else:
            if body.startswith('S.flag'): ws,tx=st[:2],st[2:]; L+=[(w,x,0) for w in ws[:1] for x in tx]
            else: L+=[(st[0],x,m[1]=='radio') for x in st[1:]]
seen={}; 
for w,x,r in L: seen.setdefault(x,(w,r))
seen={x:v for x,v in seen.items() if re.search(r'[а-яіїєґА-ЯІЇЄҐ]{2}',x)}
if k==0:
    for x,(w,r) in seen.items(): print(w,'|',x)
    print(len(seen),'реплик', sorted({w for w,_ in seen.values()}-set(WHO)))
cache={}
def voice(v): 
    if v not in cache: cache[v]=ttslib.uk(T) if v=='uk' else ttslib.ru(T,v)
    return cache[v]
def bp(x,lo,hi): x=sosfilt(butter(2,lo/(SR/2),'high',output='sos'),x); return sosfilt(butter(3,min(hi,SR*.48)/(SR/2),'low',output='sos'),x)
ir=np.random.default_rng(1).standard_normal(int(.25*SR))*np.exp(-np.arange(int(.25*SR))/SR/.05); ir/=np.sqrt((ir**2).sum())
idx={}
for i,(x,(w,rad)) in enumerate(seen.items()):
    if i%n!=k: continue
    v,sid,sp,pi=WHO.get(w,('denis',0,1,1)); t=x.replace('…','...').replace('«','').replace('»','').replace('—','-'); t=re.sub(r'\bFPV\b','эф пи ви',t).replace('БТР','бэтээр').replace('БК','бэка').replace('ЗАГС','загс')
    h=hashlib.md5(f'{x}{v}{sid}{sp}{pi}{rad}'.encode()).hexdigest()[:10]; f=f'{OUT}/{h}.mp3'
    if not os.path.exists(f):
        a=voice(v).generate(t,sid=sid,speed=sp/pi); y=np.asarray(a.samples,float); rt=a.sample_rate*pi; y=np.interp(np.arange(0,len(y)/rt,1/SR),np.arange(len(y))/rt,y); nz=np.where(np.abs(y)>.01)[0]; y=y[max(0,nz[0]-600):nz[-1]+2400]
        y=bp(y,90,9500)
        if rad: y=np.tanh(bp(y,420,3100)/np.abs(y).max()*3.2); y+=np.random.default_rng(i).standard_normal(len(y))*.022; y=bp(y,380,3300)
        elif w=='TH': y=bp(y,110,5200); y=y+.35*fftconvolve(y,ir)[:len(y)]
        else: y=y/np.abs(y).max(); y=np.tanh(y*1.5); y=y+.12*fftconvolve(y,ir)[:len(y)]
        rms=np.sqrt((y[np.abs(y)>.02*np.abs(y).max()]**2).mean()); y=y*(.15/rms); y=np.tanh(y*1.1); 
        subprocess.run(['ffmpeg','-v','error','-y','-f','s16le','-ar',str(SR),'-ac','1','-i','-','-b:a','56k',f],input=(y.clip(-1,1)*32000).astype('<i2').tobytes(),check=True)
    d=float(subprocess.run(['ffprobe','-v','error','-show_entries','format=duration','-of','csv=p=0',f],capture_output=True,text=True).stdout); idx[x]=(h,round(d,2))
print('поток',k,len(idx))
json.dump(idx,open(f'{OUT}/part{k}.json','w'),ensure_ascii=False)
# затем part*.json собираются в voice/index.lua
