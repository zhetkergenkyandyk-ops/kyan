// phsplit.mjs src.glb out.glb regex dx dz — оставить верхние узлы сцены по имени (regex), сдвинуть на (dx, 0, dz); остальное удалить
import {NodeIO} from '@gltf-transform/core'; import {ALL_EXTENSIONS} from '@gltf-transform/extensions'; import {prune, getBounds} from '@gltf-transform/functions';
import fs from 'fs';
const io = new NodeIO().registerExtensions(ALL_EXTENSIONS); const [src, out, re, dx, dz] = process.argv.slice(2);
const doc = await io.read(src); const sc = doc.getRoot().getDefaultScene() || doc.getRoot().listScenes()[0]; const R = new RegExp(re);
for (const n of sc.listChildren()) { if (!R.test(n.getName())) { n.dispose(); continue; } const t = n.getTranslation(); n.setTranslation([t[0] + +dx, t[1], t[2] + +dz]); }
await doc.transform(prune()); await io.write(out, doc);
const b = getBounds(sc); const id = out.split('/').pop().replace('.glb', '');
console.log(JSON.stringify({id, size: b.max.map((v, i) => +(v - b.min[i]).toFixed(2)), min: b.min.map(v => +v.toFixed(2)), tris: 0, mats: doc.getRoot().listMaterials().map(m => m.getName() + ':' + m.getAlphaMode()), meshes: doc.getRoot().listMeshes().length, mb: +(fs.statSync(out).size / 2 ** 20).toFixed(1)}));
