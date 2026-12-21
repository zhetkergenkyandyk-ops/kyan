// decode.mjs in.glb out.glb — Draco → обычная геометрия, WebP → JPEG/PNG (до 2048), для движка
import { NodeIO } from '@gltf-transform/core';
import { ALL_EXTENSIONS } from '@gltf-transform/extensions';
import { textureCompress, prune, dedup } from '@gltf-transform/functions';
import draco3d from 'draco3dgltf';
import sharp from 'sharp';
const io = new NodeIO().registerExtensions(ALL_EXTENSIONS).registerDependencies({ 'draco3d.decoder': await draco3d.createDecoderModule() });
const doc = await io.read(process.argv[2]);
for (const e of doc.getRoot().listExtensionsUsed()) if (['KHR_draco_mesh_compression', 'EXT_texture_webp', 'EXT_meshopt_compression'].includes(e.extensionName)) e.dispose();
// текстуры с прозрачностью — PNG, остальные JPEG
const alphaTex = new Set();
for (const m of doc.getRoot().listMaterials()) if (m.getAlphaMode() !== 'OPAQUE' && m.getBaseColorTexture()) alphaTex.add(m.getBaseColorTexture());
await textureCompress(doc, { encoder: sharp, targetFormat: 'png', resize: [2048, 2048], slots: /.*/, pattern: /.*/ , filter: (t) => alphaTex.has(t) });
await textureCompress(doc, { encoder: sharp, targetFormat: 'jpeg', resize: [2048, 2048], quality: 90, filter: (t) => !alphaTex.has(t) });
await doc.transform(dedup(), prune());
await io.write(process.argv[3], doc);
console.log('ok', process.argv[3]);
