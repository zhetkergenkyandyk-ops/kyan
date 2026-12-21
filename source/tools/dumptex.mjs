import {NodeIO} from '@gltf-transform/core';import fs from 'fs';
const io=new NodeIO(); const d=await io.read(process.argv[2]);
for(const m of d.getRoot().listMaterials()){ if(m.getName()===process.argv[3]){const t=m.getBaseColorTexture(); fs.writeFileSync(process.argv[4], t.getImage()); console.log('ok', t.getMimeType())}}
