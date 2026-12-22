import sys; sys.path.insert(0, __file__.rsplit('/', 1)[0]); from bakelib import *
R=np.eye(3); ims=[]
for mid in ['jacaranda_tree','tree_small_02','island_tree_01','island_tree_02','searsia_lucida','fir_sapling_medium','grass_medium_01','grass_medium_02']:
    m=Model(mid); nm=list(m.nodes)[0]
    print(mid,[(n,t[0].shape,t[1],int(t[0][...,3].min())) for n,t in zip(m.names,m.tex)])
    f=np.arange(len(m.F)) if mid.startswith('grass') else np.arange(*m.nodes[nm]); v=m.P[m.F[f].ravel()]; lo,hi=v.min(0),v.max(0); s=max(hi[0]-lo[0],hi[1]-lo[1])/2*1.02; cx=(lo[0]+hi[0])/2; cy=(lo[1]+hi[1])/2
    o=bake(m,f,R,(cx-s,cy-s,cx+s,cy+s),500,500); preview(o,S+'/dl/lk.png'); ims.append(Image.open(S+'/dl/lk.png').copy())
s=Image.new('RGB',(2000,1000)); [s.paste(i,(k%4*500,k//4*500)) for k,i in enumerate(ims)]; s.save(S+'/shots/veg_look.png')
