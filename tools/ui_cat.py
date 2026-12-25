from PIL import Image,ImageDraw,ImageFont,ImageFilter,ImageChops
import numpy as np,math
import os
R=os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
U=R+'/game/assets/ui/';F=R+'/game/ui_font.ttf'
def rr(sz,box,r,c,ss=4):
    im=Image.new('L',(sz[0]*ss,sz[1]*ss),0);ImageDraw.Draw(im).rounded_rectangle([v*ss for v in box],r*ss,fill=255);im=im.resize(sz,Image.LANCZOS)
    o=Image.new('RGBA',sz,c+(0,));o.putalpha(im);return o
def grad(im,a,b):
    p=np.array(im).astype(float);h=p.shape[0];k=np.linspace(0,1,h)[:,None,None];p[...,:3]*=(np.array(a)*(1-k)+np.array(b)*k);return Image.fromarray(p.clip(0,255).astype('uint8'))
def shadow(sz,box,r,al,bl):
    s=rr(sz,box,r,(40,12,40));a=s.getchannel('A').filter(ImageFilter.GaussianBlur(bl)).point(lambda v:int(v*al));s.putalpha(a);return s
# логотип
W=Image.new('RGBA',(1400,820),(0,0,0,0))
def word(txt,fs,cy,cols,arc,sp):
    f=ImageFont.truetype(F,fs);ws=[f.getlength(c)+sp for c in txt];x=700-sum(ws)/2;L=[]
    for i,(c,w) in enumerate(zip(txt,ws)):
        m=Image.new('L',(fs*2,fs*2),0);ImageDraw.Draw(m).text((fs,fs),c,font=f,fill=255,anchor='mm',stroke_width=fs//26,stroke_fill=255)
        k=(x+w/2-700)/700;a=-k*arc*22;m=m.rotate(a,Image.BICUBIC);yy=cy+k*k*arc*120+(8 if i%2 else -8);L.append((m,int(x+w/2-fs),int(yy-fs),cols[i%len(cols)]));x+=w
    return L
let=word('КОТ',360,260,[(255,150,40),(255,95,120),(255,176,32)],.8,8)+word('БАРИСТА',215,560,[(255,255,255)],-.2,4)
def lay(gr,off,col):
    A=Image.new('L',W.size,0)
    for m,x,y,_ in let:
        t=Image.new('L',W.size,0);t.paste(m,(x,y));A=ImageChops.lighter(A,t)
    if gr:
        A=A.filter(ImageFilter.GaussianBlur(gr/2.2)).point(lambda v:min(255,int(max(0,v-14)*14)))
    o=Image.new('RGBA',W.size,col);o.putalpha(A);W.alpha_composite(o,(0,off))
lay(44,26,(58,16,54,255));lay(44,0,(92,28,84,255));lay(20,8,(255,214,140,255));lay(20,0,(255,250,238,255))
for m,x,y,c in let:
    t=Image.new('L',W.size,0);t.paste(m,(x,y));white=c==(255,255,255);c=(233,64,54) if white else c
    d=Image.new('RGBA',W.size,tuple(int(v*.72) for v in c)+(255,));d.putalpha(t);W.alpha_composite(d,(0,0))
    up=ImageChops.multiply(t,ImageChops.offset(t,0,-12));g=np.zeros((820,1400,4),'uint8');yy=np.linspace(1.16,.94,820)[:,None]
    for k in range(3):g[...,k]=(c[k]*yy+(18*(yy>1.02))).clip(0,255)
    g[...,3]=np.array(up);W.alpha_composite(Image.fromarray(g))
    hi=ImageChops.subtract(up,ImageChops.offset(up,5,14)).filter(ImageFilter.GaussianBlur(1.5)).point(lambda v:int(v*.55));h=Image.new('RGBA',W.size,(255,255,255,0));h.putalpha(hi);W.alpha_composite(h)
W=W.crop(W.getbbox());W.thumbnail((1000,700),Image.LANCZOS);W.save(U+'logo.png');print(W.size)


# мягкая тень-клякса и пар
y,x=np.mgrid[0:128,0:128];r=np.hypot(x-63.5,y-63.5)/63.5
def dot(n,a,rgb):
    im=np.zeros((128,128,4),np.uint8);im[...,:3]=rgb;im[...,3]=(np.clip(1-r,0,1)**1.5*a).astype(np.uint8);Image.fromarray(im).save(U+n)
dot('blob.png',190,(30,10,30));dot('steam.png',150,(255,255,255))

# рамка обучения: вокруг того, на что сейчас надо нажать
from PIL import ImageDraw as _D
S=4;n=128;im=Image.new('RGBA',(n*S,n*S),(0,0,0,0));d=_D.Draw(im)
d.rounded_rectangle((8*S,8*S,(n-8)*S,(n-8)*S),radius=30*S,outline=(255,255,255,90),width=16*S)
d.rounded_rectangle((11*S,11*S,(n-11)*S,(n-11)*S),radius=27*S,outline=(255,255,255,255),width=9*S)
im.resize((n,n),Image.LANCZOS).save(U+'ring.png')
