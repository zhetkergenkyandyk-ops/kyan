import sys,re,numpy as np; sys.path.insert(0,'gen'); import landmarks as L, ground_col
from scipy.spatial import cKDTree
for t in sys.argv[1:]:
    d=L.Land(t); h,sz=ground_col.read_terrain('game/tracks/%s/terrain.terrain'%t)
    r=L.glb_points('game/tracks/%s/road_col.glb'%t,.6); D,i=d.tree.query(r[:,[0,2]]); m=D>d.W/2+1.0; r=r[m]; D=D[m]; i=i[m]
    lat=((r[:,[0,2]]-d.xz[i])*d.r[i]).sum(1); s=np.sign(lat); H=[]
    for a in (.5,1.0): q=r[:,[0,2]]+d.r[i]*(s*(d.W/2+1.5+a-np.abs(lat)))[:,None]; H.append(r[:,1]-L.sample_h(h,sz,q[:,0],q[:,1]))
    st=np.min(H,0); print(t,'ступенька за краем: медиана %.2f 99%% %.2f макс %.2f'%(np.median(st),np.percentile(st,99),st.max()),'>0.35 м: %.1f%%'%(100*(st>.35).mean()),sorted({int(k/d.n*100) for k in i[st>.35]})[:16], 'клетка %.2f'%(sz/(h.shape[0]-1)))
