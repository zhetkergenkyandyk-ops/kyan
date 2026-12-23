# что из коллизий сцены торчит над полотном (коробки, цилиндры) в габарите 0.3..5 м
import re,sys,json,math,numpy as np
from scipy.spatial import cKDTree
def E(r):
    x,y,z=r; cx,sx,cy,sy,cz,sz=math.cos(x),math.sin(x),math.cos(y),math.sin(y),math.cos(z),math.sin(z)
    return np.array([[cy,0,sy],[0,1,0],[-sy,0,cy]])@np.array([[1,0,0],[0,cx,-sx],[0,sx,cx]])@np.array([[cz,-sz,0],[sz,cz,0],[0,0,1]])
V=lambda s:np.array([float(v) for v in re.search(r'Vector3\((.*?)\)',s)[1].split(',')])
for t in sys.argv[1:]:
    sys.path.insert(0,'gen'); import landmarks as L
    d=L.Land(t); P=d.P; W=d.edge
    s=open('game/tracks/%s/track.tscn'%t).read(); nodes={}; hit={}
    rows=[]
    for i in range(len(P)):
        for o in np.arange(-W+.6,W-.5,1.0): rows.append((P[i,0]+d.r[i][0]*o,P[i,1],P[i,2]+d.r[i][1]*o,i,o))
    R=np.array(rows); T=cKDTree(R[:,[0,2]])
    for b in re.split(r'\n(?=\[node )',s):
        m=re.match(r'\[node name="([^"]+)" type="([^"]+)"(?: parent="([^"]+)")?',b)
        if not m: continue
        path=m[1] if m[3] in (None,'.') else m[3]+'/'+m[1]; par=nodes.get(m[3] or '.',(np.eye(3),np.zeros(3),''))
        g=lambda k,dv:V(re.search(r'\n%s = (Vector3\(.*?\))'%k,b)[1]) if re.search(r'\n%s = Vector3'%k,b) else np.array(dv,float)
        A=par[0]@E(g('rotation',(0,0,0)))@np.diag(g('scale',(1,1,1))); p=par[0]@g('position',(0,0,0))+par[1]; mf=re.search(r'mesh_file = "([^"]+)"',b)
        nodes[path]=(A,p,mf[1] if mf else par[2])
        if m[2]!='CollisionShape3D' or not re.search(r'\nsize = |\nradius = ',b): continue
        sz=re.search(r'\nsize = ',b); h=g('size',(1,1,1))/2
        if not sz: r=float(re.search(r'\nradius = ([\d.]+)',b)[1]); hh=re.search(r'\nheight = ([\d.]+)',b); h=np.array([r,float(hh[1])/2 if hh else r,r])
        iv=np.linalg.inv(A); rad=np.linalg.norm(A@h)
        for j in T.query_ball_point(p[[0,2]],rad+1):
            for y in (.4,1.5,3,4.8):
                q=iv@(R[j,:3]+[0,y,0]-p)
                if (abs(q)<h).all(): hit.setdefault(path,set()).add((int(R[j,3]),float(round(R[j,4],1)),y)); break
    print(t,'полотно ±%.1f'%W,'коробок на дороге:',len(hit))
    for k,v in list(hit.items())[:12]:
        v=sorted(v); print('  ',k,'%.0f%%'%(v[0][0]/len(P)*100),'сбоку',sorted({x[1] for x in v})[:9],'выс',v[0][2], [n for n in re.findall(r'mesh_file = "([^"]+)"',s[s.find('parent="%s"'%'/'.join(k.split('/')[:-1])):][:700])][:1])
