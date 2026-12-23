import sys,numpy as np; sys.path.insert(0,'gen'); import landmarks as L
from scipy.spatial import cKDTree
for t in sys.argv[1:]:
    d=L.Land(t); W=d.edge; P=d.P; bad=[]
    import glob
    h0=d.h
    # высоты итогового рельефа
    d2=L.Land.__new__(L.Land)
    try:
        v=L.glb_points('game/tracks/%s/ground_col.glb'%t); T=cKDTree(P[:,[0,2]]); dd,ix=T.query(v[:,[0,2]]); m=dd<W-.3; diff=v[m,1]-P[ix[m],1]
        k=np.argsort(-diff)[:6]; print(t,'вершин земли под полотном',m.sum(),'макс выше оси %.2f'%(diff.max() if m.any() else -9),[(int(ix[m][j]/len(P)*100),round(float(diff[j]),2),round(float(dd[m][j]),1)) for j in k])
    except Exception as e: print(t,repr(e))
