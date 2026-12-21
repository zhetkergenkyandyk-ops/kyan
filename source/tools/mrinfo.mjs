import {NodeIO} from '@gltf-transform/core';import sharp from 'sharp';
const io=new NodeIO(); const d=await io.read(process.argv[2]);
for(const m of d.getRoot().listMaterials()){const t=m.getMetallicRoughnessTexture(); let s='-'; if(t){const {data,info}=await sharp(Buffer.from(t.getImage())).raw().toBuffer({resolveWithObject:true}); const n=info.width*info.height; let g=[],b=[]; for(let i=0;i<n;i++){g.push(data[i*info.channels+1]);b.push(data[i*info.channels+2])} s='G '+[...new Set(g)].slice(0,12)+' | B '+[...new Set(b)].slice(0,12)}
console.log(m.getName(), m.getMetallicFactor(), m.getRoughnessFactor(), s)}
