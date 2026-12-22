import sys, json, struct, numpy as np
def prims(p):
    b=open(p,'rb').read(); jl=struct.unpack('<I',b[12:16])[0]; j=json.loads(b[20:20+jl]); bo=20+jl+8; B=b[bo:]
    def acc(i):
        a=j['accessors'][i]; bv=j['bufferViews'][a['bufferView']]; n={'SCALAR':1,'VEC2':2,'VEC3':3,'VEC4':4}[a['type']]
        dt={5126:np.float32,5125:np.uint32,5123:np.uint16,5121:np.uint8}[a['componentType']]
        o=bv.get('byteOffset',0)+a.get('byteOffset',0); st=bv.get('byteStride',0)
        if st and st!=n*np.dtype(dt).itemsize:
            return np.array([np.frombuffer(B,dt,n,o+k*st) for k in range(a['count'])])
        return np.frombuffer(B,dt,a['count']*n,o).reshape(-1,n) if n>1 else np.frombuffer(B,dt,a['count'],o)
    out=[]
    for m in j['meshes']:
        for pr in m['primitives']:
            P=acc(pr['attributes']['POSITION']); I=acc(pr['indices']).astype(np.int64)
            out.append((j['materials'][pr['material']]['name'] if 'material' in pr else '-', P, I))
    return out
if __name__=='__main__':
    lo=np.array([float(x) for x in sys.argv[2].split(',')]); hi=np.array([float(x) for x in sys.argv[3].split(',')])
    for f in sys.argv[1].split(','):
        for name,P,I in prims(f):
            T=P[I.reshape(-1,3)]; c=T.mean(1); m=np.all((c>lo)&(c<hi),1)
            if m.any(): print(f.split('/')[-1], name, m.sum(), 'of', len(T), np.round(T[m].reshape(-1,3).min(0),3), np.round(T[m].reshape(-1,3).max(0),3))
