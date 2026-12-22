// Упростить тяжёлые сканы (meshoptimizer): число треугольников до target, текстуры не трогаются (байты картинок те же).
// node simplify.mjs in.glb out.glb target [error]
import { NodeIO } from '@gltf-transform/core';
import { ALL_EXTENSIONS } from '@gltf-transform/extensions';
import { weld, simplify } from '@gltf-transform/functions';
import { MeshoptSimplifier } from 'meshoptimizer';
const [, , inp, out, target, err] = process.argv;
const io = new NodeIO().registerExtensions(ALL_EXTENSIONS);
const doc = await io.read(inp);
const tris = () => { let n = 0; for (const m of doc.getRoot().listMeshes()) for (const p of m.listPrimitives()) { const i = p.getIndices(); n += (i ? i.getCount() : p.getAttribute('POSITION').getCount()) / 3; } return n; };
const before = tris(); const t = +target;
if (before > t) {
  await MeshoptSimplifier.ready;
  await doc.transform(weld(), simplify({ simplifier: MeshoptSimplifier, ratio: t / before, error: err ? +err : 0.02, lockBorder: false }));
}
await io.write(out, doc);
console.log(inp.split('/').pop(), Math.round(before), '->', Math.round(tris()));
