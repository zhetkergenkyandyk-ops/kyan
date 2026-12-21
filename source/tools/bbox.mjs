import { NodeIO } from '@gltf-transform/core';
import { ALL_EXTENSIONS } from '@gltf-transform/extensions';
import { getBounds } from '@gltf-transform/functions';
const io = new NodeIO().registerExtensions(ALL_EXTENSIONS);
const doc = await io.read(process.argv[2]); const s = doc.getRoot().listScenes()[0];
const b = getBounds(s); console.log(JSON.stringify(b));
let tris = 0; for (const m of doc.getRoot().listMeshes()) for (const p of m.listPrimitives()) tris += (p.getIndices() ? p.getIndices().getCount() : p.getAttribute('POSITION').getCount()) / 3;
console.log('tris', tris);
for (const m of doc.getRoot().listMaterials()) console.log('MAT', m.getName(), m.getBaseColorFactor().map(v=>v.toFixed(2)).join(','), 'met', m.getMetallicFactor().toFixed(2), 'rgh', m.getRoughnessFactor().toFixed(2), m.getAlphaMode(), m.getBaseColorTexture()?'C':'', m.getNormalTexture()?'N':'', m.getMetallicRoughnessTexture()?'MR':'', m.getEmissiveTexture()?'E':'');
