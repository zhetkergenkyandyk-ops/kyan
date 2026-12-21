import {NodeIO} from '@gltf-transform/core';
const io=new NodeIO(); const d=await io.read(process.argv[2]);
const [x0,x1,y0,y1,z0,z1]=process.argv[4].split(',').map(Number);
for(const n of d.getRoot().listNodes()){const m=n.getMesh(); if(!m) continue; const M=n.getWorldMatrix();
 for(const p of m.listPrimitives()){ if(p.getMaterial()?.getName()!==process.argv[3]) continue; const pos=p.getAttribute('POSITION'), uv=p.getAttribute('TEXCOORD_0'); const v=[0,0,0],t=[0,0]; const mn=[9,9],mx=[-9,-9]; let c=0;
  for(let i=0;i<pos.getCount();i++){pos.getElement(i,v); const w=[M[0]*v[0]+M[4]*v[1]+M[8]*v[2]+M[12],M[1]*v[0]+M[5]*v[1]+M[9]*v[2]+M[13],M[2]*v[0]+M[6]*v[1]+M[10]*v[2]+M[14]];
   if(w[0]>=x0&&w[0]<=x1&&w[1]>=y0&&w[1]<=y1&&w[2]>=z0&&w[2]<=z1){c++; uv.getElement(i,t); for(let k=0;k<2;k++){mn[k]=Math.min(mn[k],t[k]);mx[k]=Math.max(mx[k],t[k])}}}
  console.log(c, 'uv', mn.map(a=>a.toFixed(3)), mx.map(a=>a.toFixed(3)), 'blend', p.getMaterial().getAlphaMode())}}
