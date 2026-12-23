# кусты и папоротники без жёсткой коллизии; камни с обочины — убрать
import re,sys,glob
OFF={'coast':['rock_moss_set_01_53'],'canyon':['namaqualand_boulder_03_178','namaqualand_boulder_03_237'],'autumn':['rock_moss_set_02_53'],'pines':['rock_moss_set_01_134']}
for t in OFF.keys()|{'lakes'}:
    for p in ('lm_base/%s/track.tscn'%t,'game/tracks/%s/track.tscn'%t):
        s=open(p).read(); B=re.split(r'\n(?=\[node )',s); o=[]; k=0
        for b in B:
            m=re.match(r'\[node name="([^"]+)" type="([^"]+)"(?: parent="([^"]+)")?',b); path=(m[3]+'/'+m[1]) if m and m[3] else ''
            if m and m[2]=='CollisionShape3D' and re.match(r'Dress/(shrub|fern|grass|weed|plant)',m[3] or ''): k+=1; continue
            if any(path=='Dress/'+n or path.startswith('Dress/%s/'%n) for n in OFF.get(t,[])): k+=1; continue
            o.append(b)
        open(p,'w').write('\n'.join(o)); print(p,'убрано',k)
