# фактуры и «жилые» мелочи комнаты (вызывается из bake.py)
import math, random
from mathutils import Matrix
from bl import *
import fx

def build(G):
    L,A,box,ball,cyl,tube,kay,plant,text3d,ST,rnd,lamps=(G[k] for k in('L','A','box','ball','cyl','tube','kay','plant','text3d','ST','rnd','lamps'))
    W=lambda o,col,sc=1.0: fx.paint(o,fx.tex('wood',col,scale=sc,rough=.6))
    wood=['8a5a38','a8744a','6b4430'][L-1] if L<3 else 'caa06a'
    # кружки на крючках под нижней полкой
    cols=['e8734f','f2c14e','4fb3a5','ff8fb0','8f7ad6','fff1dc']
    n=[3,6,8][L-1]
    for i in range(n):
        x=-1.3+i*(2.6/max(1,n-1)); c=cols[i%len(cols)]
        A(tube([(x,1.515,-2.93),(x,1.45,-2.93)],.008,'3b2f45'))
        A(cyl((x,1.34,-2.92),.075,.14,c,r2=.082,bev=.012,rough=.4)); A(tube([(x+.07,1.385,-2.92),(x+.135,1.36,-2.92),(x+.07,1.3,-2.92)],.016,c)); A(cyl((x,1.412,-2.92),.064,.004,'4a2a20'))
    # банка чаевых, сахарница, трубочки
    A(cyl((1.48,1.14,.18),.11,.24,'bfe6ea',r2=.12,bev=.02,rough=.15,spec=.5)); A(cyl((1.48,1.27,.18),.125,.03,'e8734f',bev=.008))
    for i in range(14): A(cyl((1.48+rnd.uniform(-.05,.05),1.07+i*.008,.18+rnd.uniform(-.05,.05)),.035,.012,'ffc93c',metal=.7,rough=.3,rot=(rnd.uniform(-.5,.5),0,rnd.uniform(-.5,.5))))
    A(box((1.48,1.13,.305),(.13,.07,.008),'fff1dc',.004)); text3d('МУР!',(1.48,1.13,.312),.045,'7a3a2a',depth=.002)
    A(cyl((1.78,1.1,-.06),.085,.17,'fff6e8',r2=.095,bev=.02,rough=.3)); A(ball((1.78,1.2,-.06),.085,'ff9a7a',(1,.45,1))); A(ball((1.78,1.25,-.06),.022,'fff6e8'))
    A(cyl((-.72,1.1,-.2),.07,.17,'8fd4c8',bev=.012,rough=.3))
    for i in range(7): A(tube([(-.72+rnd.uniform(-.03,.03),1.16,-.2+rnd.uniform(-.03,.03)),(-.72+rnd.uniform(-.09,.09),1.36+rnd.random()*.04,-.2+rnd.uniform(-.06,.06))],.011,cols[i%5]))
    # котёнок спит на холодильнике
    cx,cy,cz=-4.2,2.2,-2.35
    fur='e9d2b0'
    A(cyl((cx,cy-.1,cz),.52,.1,['9a6a8a','e86a6a','6a5ae8'][L-1],bev=.05,seg=32))
    for o in(ball((cx,cy+.1,cz),.34,fur,(1.15,.62,.95),sub=4), ball((cx+.27,cy+.17,cz+.2),.2,fur,(1.05,.9,.95),sub=4)): A(fx.paint(o,fx.tex('fur',fur)))
    for s in(-1,1): A(fx.paint(cyl((cx+.27+s*.11,cy+.36,cz+.19),.07,.13,fur,r2=.006,rot=(0,0,-s*.4),seg=12),fx.tex('fur','c9955f'))); A(tube([(cx+.27+s*.075-.04,cy+.19,cz+.39),(cx+.27+s*.075,cy+.165,cz+.405),(cx+.27+s*.075+.04,cy+.19,cz+.39)],.011,'4a2a30'))
    A(ball((cx+.27,cy+.125,cz+.4),.022,'ff8fa4'))
    A(fx.paint(tube([(cx-.34,cy+.08,cz),(cx-.28,cy+.02,cz+.38),(cx+.14,cy+.02,cz+.42)],.072,fur,taper=(1,.95,.55)),fx.tex('fur','c9955f')))
    for i,sz in enumerate((.09,.11,.14)): text3d('z',(cx+.55+i*.17,cy+.55+i*.2,cz+.25),sz*1.8,'fff6e8',1.2)
    # клубок и мисочка на полу
    bx,bz=2.9,1.7
    for i in range(14):
        a,b=rnd.random()*math.pi,rnd.random()*math.pi; M=Matrix.Rotation(a,3,'X')@Matrix.Rotation(b,3,'Y'); pts=[]
        for k in range(9):
            v=M@Vector((math.cos(k/8*math.tau)*.19,math.sin(k/8*math.tau)*.19,0)); pts.append((bx+v.x,.2+v.z,bz+v.y))
        A(tube(pts,.017,'e8586a' if i%3 else 'ff7a88'))
    A(ball((bx,.2,bz),.18,'e8586a')); A(tube([(bx-.15,.08,bz+.1),(bx-.5,.015,bz+.45),(bx-.2,.015,bz+.75),(bx-.75,.015,bz+1.0)],.016,'e8586a'))
    A(cyl((3.7,.07,.75),.24,.14,'4f9ed8',r2=.19,bev=.02)); A(cyl((3.7,.135,.75),.18,.03,'a86a3a'))
    text3d('БАРСИК',(3.7,.07,.995),.07,'ffffff',depth=.004)
    # доска с меню на левой стене над фартуком окна
    A(W(box((-3.5,3.3,-3.14),(1.9,.56,.07),wood,.02),wood)); A(box((-3.5,3.3,-3.095),(1.74,.42,.02),'2c3f3a',.0))
    text3d('МЕНЮ: чудо — 5 монет',(-3.5,3.37,-3.075),.13,'f6efe0',.35,.003); text3d('спросить у кота',(-3.5,3.2,-3.075),.11,'ffd27a',.35,.003)
    def frame(x,y,fw,fh,bg,cat_col,tilt=0):
        A(box((x,y,-3.2),(fw,fh,.06),'f2c14e' if L==3 else 'a8744a',.02,rot=(0,0,tilt))); A(box((x,y,-3.165),(fw-.09,fh-.09,.012),bg,0,rot=(0,0,tilt)))
        r=fh*.22; A(ball((x,y-r*.35,-3.145),r,cat_col,(1.15,.95,.25),sub=2))
        for s in(-1,1): A(cyl((x+s*r*.7,y+r*.55,-3.145),r*.42,r*.8,cat_col,r2=.003,rot=(0,0,-s*.35),scale=(1,1,.25),seg=10)); A(ball((x+s*r*.42,y-r*.3,-3.11),r*.14,'2a1626',(1,1.2,.4)))
        A(ball((x,y-r*.62,-3.11),r*.09,'ff8fa4',(1.3,1,.4)))
    if L==1:
        A(box((3.4,3.35,-3.215),(.62,.46,.012),'fdf8ea',0,rot=(0,0,-.06))); text3d('МОЙ КАФЕ',(3.4,3.45,-3.2),.09,'4a6ad8',depth=.002); A(ball((3.4,3.28,-3.2),.11,'ff9a3a',(1.2,.95,.12)))
        for s in(-1,1): A(cyl((3.4+s*.09,3.38,-3.2),.055,.1,'ff9a3a',r2=.003,rot=(0,0,-s*.35),scale=(1,1,.12),seg=8))
        for x,y in((3.12,3.55),(3.68,3.53)): A(box((x,y,-3.195),(.13,.05,.006),'f2d98a',0,rot=(0,0,.5 if x<3.4 else -.5)))
    else:
        frame(2.95,3.34,.5,.56,'bfe3ea','f59a3c',.04); frame(3.55,3.28,.42,.46,'f6d0d8','9aa0b5',-.03); frame(4.1,3.36,.46,.5,'e9e2b8','4d4266',.02)
    # часы-кот на средней стене справа
    A(cyl((1.95,2.55,-3.18),.24,.07,wood,bev=.02,rot=(math.pi/2,0,0),seg=32)); A(cyl((1.95,2.55,-3.14),.2,.012,'fff6e8',rot=(math.pi/2,0,0),seg=32))
    for s in(-1,1): A(cyl((1.95+s*.15,2.78,-3.18),.08,.16,wood,r2=.004,rot=(0,0,-s*.55),seg=10,scale=(1,1,.5)))
    A(box((1.95,2.62,-3.128),(.022,.14,.008),'2a1626',.003)); A(box((2.0,2.55,-3.128),(.11,.022,.008),'2a1626',.003)); A(ball((1.95,2.55,-3.122),.022,'e8434f'))
    # занавески и цветы на окнах
    for x in(-3.35,3.35):
        cc=['b8a08a','e86a5a','7a4ab8'][L-1]
        A(tube([(x-1.2,3.0,-3.08),(x+1.2,3.0,-3.08)],.022,'5f4030'))
        for s in(-1,1):
            if L==1 and s>0: continue
            for k in range(5):
                px=x+s*(1.14-k*.085)
                A(tube([(px,3.0,-3.08+(k%2)*.035),(px+s*.02,2.35,-3.06+(k%2)*.035),(px+s*(.06+k*.015),1.85,-3.03+(k%2)*.035),(px+s*.03,1.3,-3.07+(k%2)*.035)],.058,cc,taper=(.75,.95,.6,1.1)))
            if L>1: A(tube([(x+s*.82,1.86,-2.98),(x+s*1.02,1.8,-2.94),(x+s*1.19,1.86,-2.98)],.024,'f2c14e'))
        if L>1:
            A(W(box((x,1.14,-2.98),(1.5,.16,.2),wood,.025),wood))
            for i in range(11):
                px=x-.66+i*.132; A(ball((px,1.24,-2.95+rnd.uniform(-.04,.04)),.075,'4f9e46',(1,.7,1),sub=2))
                A(ball((px+rnd.uniform(-.04,.04),1.33+rnd.random()*.06,-2.93+rnd.uniform(-.05,.05)),.045,rnd.choice(['ff8fb0','ffd34d','fff6e8','ff7a5a','b99aff']),sub=2))
    # флажки-гирлянда
    if L==2:
        pts=[(-5.3+i*.53,3.6-.24*abs(math.sin(i/20*math.pi*4)),-3.05) for i in range(21)]
        A(tube(pts,.008,'5f4030',res=4))
        for i,p in enumerate(pts[:-1]):
            q=pts[i+1]; m=((p[0]+q[0])/2,(p[1]+q[1])/2-.09,-3.04)
            A(cyl(m,.11,.17,['ff8a5c','4fb3a5','f2c14e','ff8fb0'][i%4],r2=.004,seg=3,rot=(math.pi,0,0),scale=(1,1,.12)))
    # за окном: город в несколько планов, деревья и облачка
    pal=['e8a08a','f2c58a','9ac8c0','c4a8e0','f2b0b8','a8c890']
    for side in(-1,1):
        for row,(z,hmin,hmax) in enumerate(((-9.0,1.6,3.0),(-12.5,2.6,4.6),(-17,3.6,6.0))):
            x=side*(1.2+rnd.random())
            for i in range(5):
                w=rnd.uniform(.8,1.3); h=rnd.uniform(hmin,hmax); c=rnd.choice(pal); px=x+side*i*1.45
                A(box((px,h/2-1.2,z),(w,h,.8),c,.05))
                A(cyl((px,h-1.2+.28,z),w*.78,.56,rnd.choice(['b5583f','8a4a7a','4a6a8a']),r2=.02,seg=4,rot=(0,math.pi/4,0),scale=(1,1,.6)))
                wy=.45
                while wy<h-.35-.0:
                    for s in(-1,1):
                        if rnd.random()<.75:
                            lit=rnd.random()<.55
                            A(box((px+s*w*.22,wy-1.2+.1,z+.41),(w*.2,.3,.03),'ffd98a' if lit else '6a86b0',.008,emit=G['city_emit'] if lit else 0))
                    wy+=.55
    for i in range(14):
        x=-9+i*1.4+rnd.uniform(-.3,.3)
        A(cyl((x,-.55,-7.3),.07,.8,'6b4a33')); A(ball((x,.15+rnd.random()*.2,-7.3),rnd.uniform(.42,.66),rnd.choice(['5aa83f','77bd4a','4d9140','ff9ac0','f2b33a']),(1,1.1,1),sub=2))
