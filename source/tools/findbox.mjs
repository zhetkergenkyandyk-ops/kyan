import {NodeIO} from '@gltf-transform/core';
import {getBounds} from '@gltf-transform/core';
const io=new NodeIO(); const d=await io.read(process.argv[2]);
const [x0,x1,y0,y1,z0,z1]=process.argv[3].split(',').map(Number);
for(const n of d.getRoot().listNodes()){const m=n.getMesh(); if(!m) continue; const M=n.getWorldMatrix();
 for(const p of m.listPrimitives()){const pos=p.getAttribute('POSITION'); const idx=p.getIndices(); const v=[0,0,0]; let hit=0,tot=0; const mn=[1e9,1e9,1e9],mx=[-1e9,-1e9,-1e9];
  for(let i=0;i<pos.getCount();i++){pos.getElement(i,v); const w=[M[0]*v[0]+M[4]*v[1]+M[8]*v[2]+M[12],M[1]*v[0]+M[5]*v[1]+M[9]*v[2]+M[13],M[2]*v[0]+M[6]*v[1]+M[10]*v[2]+M[14]];
   tot++; if(w[0]>=x0&&w[0]<=x1&&w[1]>=y0&&w[1]<=y1&&w[2]>=z0&&w[2]<=z1){hit++; for(let k=0;k<3;k++){mn[k]=Math.min(mn[k],w[k]);mx[k]=Math.max(mx[k],w[k])}}}
  if(hit) console.log(n.getName(), p.getMaterial()?.getName(), hit+'/'+tot, mn.map(a=>a.toFixed(2)).join(','), mx.map(a=>a.toFixed(2)).join(','))}}
