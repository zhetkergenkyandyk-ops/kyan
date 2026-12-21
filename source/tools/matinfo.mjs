import { NodeIO } from '@gltf-transform/core';
import { ALL_EXTENSIONS } from '@gltf-transform/extensions';
import draco3d from 'draco3dgltf';
import fs from 'fs';
const io = new NodeIO().registerExtensions(ALL_EXTENSIONS).registerDependencies({ 'draco3d.decoder': await draco3d.createDecoderModule() });
const doc = await io.read(process.argv[2]); const dump = process.argv[3];
for (const m of doc.getRoot().listMaterials()) {
  const t = m.getBaseColorTexture();
  const f = m.getBaseColorFactor().map(v => v.toFixed(2)).join(',');
  let tn = '';
  if (t) { tn = (t.getURI() || t.getName() || 'tex') + ' ' + t.getMimeType(); if (dump) { const fn = `${dump}/${m.getName().replace(/[^\w.-]/g,'_')}.${t.getMimeType().split('/')[1]}`; fs.writeFileSync(fn, t.getImage()); } }
  console.log(m.getName().padEnd(30), 'f=' + f, 'met=' + m.getMetallicFactor().toFixed(2), 'r=' + m.getRoughnessFactor().toFixed(2), m.getAlphaMode(), 'em=' + m.getEmissiveFactor().map(v=>v.toFixed(1)), tn, m.getNormalTexture() ? 'N' : '', m.getMetallicRoughnessTexture() ? 'MR' : '', m.getEmissiveTexture() ? 'E' : '');
}
