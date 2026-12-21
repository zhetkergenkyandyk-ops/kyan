// модели Poly Haven glTF → GLB (картинки как есть, без пережатия); сводка: размеры, треугольники, материалы
import {NodeIO} from '@gltf-transform/core'; import {ALL_EXTENSIONS} from '@gltf-transform/extensions'; import {getBounds, prune, dedup} from '@gltf-transform/functions';
import fs from 'fs'; import path from 'path';
const io = new NodeIO().registerExtensions(ALL_EXTENSIONS); const [src, out] = process.argv.slice(2); fs.mkdirSync(out, {recursive: true});
for (const id of fs.readdirSync(src).sort()) {
  const g = fs.readdirSync(path.join(src, id)).find(f => f.endsWith('.gltf')); if (!g) continue;
  const doc = await io.read(path.join(src, id, g)); await doc.transform(dedup(), prune());
  const sc = doc.getRoot().getDefaultScene() || doc.getRoot().listScenes()[0]; const b = getBounds(sc);
  let tris = 0; for (const m of doc.getRoot().listMeshes()) for (const p of m.listPrimitives()) tris += (p.getIndices() ? p.getIndices().getCount() : p.getAttribute('POSITION').getCount()) / 3;
  await io.write(path.join(out, id + '.glb'), doc);
  const sz = b.max.map((v, i) => (v - b.min[i]).toFixed(2));
  console.log(JSON.stringify({id, size: sz.map(Number), min: b.min.map(v => +v.toFixed(2)), tris, mats: doc.getRoot().listMaterials().map(m => m.getName() + ':' + m.getAlphaMode()), meshes: doc.getRoot().listMeshes().length, mb: +(fs.statSync(path.join(out, id + '.glb')).size / 2 ** 20).toFixed(1)}));
}
