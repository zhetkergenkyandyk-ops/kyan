// decode_png.mjs in.glb out.glb — Draco → обычная геометрия, WebP → PNG без потерь и без уменьшения
import { NodeIO } from '@gltf-transform/core';
import { ALL_EXTENSIONS } from '@gltf-transform/extensions';
import { prune, dedup } from '@gltf-transform/functions';
import draco3d from 'draco3dgltf';
import sharp from 'sharp';
const io = new NodeIO().registerExtensions(ALL_EXTENSIONS).registerDependencies({ 'draco3d.decoder': await draco3d.createDecoderModule() });
const doc = await io.read(process.argv[2]);
for (const e of doc.getRoot().listExtensionsUsed()) if (['KHR_draco_mesh_compression', 'EXT_texture_webp', 'EXT_meshopt_compression'].includes(e.extensionName)) e.dispose();
let n = 0;
for (const t of doc.getRoot().listTextures()) {
  if (t.getMimeType() === 'image/png') continue;
  const png = await sharp(Buffer.from(t.getImage())).png({ compressionLevel: 6 }).toBuffer();
  t.setImage(new Uint8Array(png)).setMimeType('image/png'); if (t.getURI()) t.setURI(t.getURI().replace(/\.\w+$/, '.png')); n++;
}
await doc.transform(dedup(), prune());
await io.write(process.argv[3], doc);
console.log('ok', process.argv[3], n, 'textures → png');
