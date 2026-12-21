import { NodeIO } from '@gltf-transform/core';
import { ALL_EXTENSIONS } from '@gltf-transform/extensions';
import draco3d from 'draco3dgltf';
const io = new NodeIO().registerExtensions(ALL_EXTENSIONS).registerDependencies({ 'draco3d.decoder': await draco3d.createDecoderModule() });
const doc = await io.read(process.argv[2]);
const res = {};
for (const m of doc.getRoot().listMeshes()) for (const p of m.listPrimitives()) { const n = p.getMaterial()?.getName(); const c = (p.getIndices()?.getCount() ?? p.getAttribute('POSITION').getCount()) / 3; res[n] = (res[n] || 0) + c; }
console.log(res);
