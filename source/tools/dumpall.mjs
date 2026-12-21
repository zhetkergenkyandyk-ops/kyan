import {NodeIO} from '@gltf-transform/core';import fs from 'fs';
const io=new NodeIO(); const d=await io.read(process.argv[2]);
for(const m of d.getRoot().listMaterials()){ if(m.getName()!==process.argv[3]) continue;
 for(const [k,t] of [['base',m.getBaseColorTexture()],['mr',m.getMetallicRoughnessTexture()],['nrm',m.getNormalTexture()],['occ',m.getOcclusionTexture()],['emi',m.getEmissiveTexture()]]) if(t){fs.writeFileSync(process.argv[4]+'_'+k+'.png',t.getImage()); console.log(k,t.getSize())}}
