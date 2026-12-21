import {NodeIO} from '@gltf-transform/core';
const io=new NodeIO(); const d=await io.read(process.argv[2]);
for(const m of d.getRoot().listMaterials()){const t=m.getBaseColorTexture();console.log(m.getName(), t?(t.getName()+' '+t.getSize()):'-')}
