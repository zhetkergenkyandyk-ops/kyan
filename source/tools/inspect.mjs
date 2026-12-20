import { NodeIO } from '@gltf-transform/core';
import { ALL_EXTENSIONS } from '@gltf-transform/extensions';
import draco3d from 'draco3dgltf';
const io = new NodeIO().registerExtensions(ALL_EXTENSIONS).registerDependencies({'draco3d.decoder': await draco3d.createDecoderModule()});
const doc = await io.read(process.argv[2]);
const root = doc.getRoot();
function walk(n, d) {
  const m = n.getMesh(); const t = n.getTranslation().map(v=>v.toFixed(2)); const s=n.getScale().map(v=>v.toFixed(2));
  let info = '';
  if (m) { info = m.listPrimitives().map(p => `${p.getMaterial()?.getName()}[${p.getAttribute('POSITION').getCount()}]`).join(','); }
  console.log(' '.repeat(d*2) + n.getName() + ' t=' + t + ' s=' + s + ' ' + info);
  for (const c of n.listChildren()) walk(c, d+1);
}
for (const sc of root.listScenes()) for (const n of sc.listChildren()) walk(n, 0);
for (const m of root.listMaterials()) console.log('MAT', m.getName(), m.getBaseColorFactor().map(v=>v.toFixed(2)), 'met', m.getMetallicFactor(), 'rgh', m.getRoughnessFactor(), m.getAlphaMode(), m.getBaseColorTexture()?'tex':'');
