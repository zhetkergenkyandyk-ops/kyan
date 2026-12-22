// prepcar.mjs <config.json> <outdir>
// Splits a car glTF into body.glb (static parts), paint.glb (recolorable paint), wheel_{fl,fr,rl,rr}.glb (centered), meta.json
import { NodeIO, Document } from '@gltf-transform/core';
import { ALL_EXTENSIONS } from '@gltf-transform/extensions';
import { transformPrimitive, compactPrimitive, prune, dedup, weld, joinPrimitives, textureCompress, metalRough } from '@gltf-transform/functions';
import draco3d from 'draco3dgltf';
import fs from 'fs';
import { mat4 } from 'gl-matrix';
const cfg = JSON.parse(fs.readFileSync(process.argv[2], 'utf8'));
const out = process.argv[3]; fs.mkdirSync(out, { recursive: true });
const io = new NodeIO().registerExtensions(ALL_EXTENSIONS).registerDependencies({ 'draco3d.decoder': await draco3d.createDecoderModule() });
const wheelKeys = ['fl', 'fr', 'rl', 'rr'];
const fix = mat4.create(); if (cfg.fix) mat4.set(fix, ...cfg.fix);   // column-major 16
// stretch [sx, sy, sz] — правка пропорций исходника (ширина по x: круг колеса в плоскости y-z не искажается)
if (cfg.stretch) mat4.multiply(fix, mat4.fromScaling(mat4.create(), cfg.stretch), fix);
function classify(node, mat) {
  let n = node; while (n) { for (const k of wheelKeys) if (new RegExp(cfg.wheels[k], 'i').test(n.getName())) return 'wheel_' + k; n = n.getParentNode(); }
  // toPaint: эмблемы не удаляем (под ними в модели дыра), а переносим в краску — значок «закрашивается» в цвет кузова
  if (cfg.toPaint && mat && new RegExp(cfg.toPaint, 'i').test(mat.getName())) return 'paint';
  if (cfg.drop && mat && new RegExp(cfg.drop, 'i').test(mat.getName())) return 'drop';
  if (cfg.wheelSplit) { let q = node; while (q) { if (new RegExp(cfg.wheelSplit, 'i').test(q.getName())) return 'wsplit'; q = q.getParentNode(); } }
  if (cfg.wheelSplitMat && mat && new RegExp(cfg.wheelSplitMat, 'i').test(mat.getName())) return 'wsplit';
  if (cfg.dropNode) { let q = node; while (q) { if (new RegExp(cfg.dropNode, 'i').test(q.getName())) return 'drop'; q = q.getParentNode(); } }
  if (mat && new RegExp(cfg.paint, 'i').test(mat.getName())) return 'paint';
  return 'body';
}
function bboxOf(prims) {
  const lo = [1e9, 1e9, 1e9], hi = [-1e9, -1e9, -1e9];
  for (const p of prims) { const a = p.getAttribute('POSITION'); const v = [0, 0, 0];
    for (let i = 0; i < a.getCount(); i++) { a.getElement(i, v); for (let k = 0; k < 3; k++) { lo[k] = Math.min(lo[k], v[k]); hi[k] = Math.max(hi[k], v[k]); } } }
  return { lo, hi };
}
// pass 1: measure the whole car (after fix) to get scale & ground offset
async function load() { return io.read(cfg.src); }
const groups = {};
let doc = await load();
// старые модели в specular-glossiness: перевести в metal-roughness (движок читает только его)
if (doc.getRoot().listExtensionsUsed().some(e => /SpecularGlossiness/.test(e.extensionName))) await doc.transform(metalRough());
const root = doc.getRoot();
const scene = root.getDefaultScene() || root.listScenes()[0];
const outMeshes = {};
const mkMesh = (g) => outMeshes[g] || (outMeshes[g] = doc.createMesh('__out_' + g));
const visit = (node) => {
  const m = node.getMesh();
  if (m) { const W = mat4.multiply(mat4.create(), fix, node.getWorldMatrix());
    for (const p of m.listPrimitives()) { const g = classify(node, p.getMaterial()); if (g === 'drop') continue;
      const c = p.clone(); for (const sem of c.listSemantics()) c.setAttribute(sem, c.getAttribute(sem).clone()); if (c.getIndices()) c.setIndices(c.getIndices().clone()); transformPrimitive(c, W); mkMesh(g).addPrimitive(c); } }
  for (const c of node.listChildren()) visit(c);
};
for (const n of scene.listChildren()) visit(n);
// scale & ground
const all = Object.values(outMeshes).flatMap(m => m.listPrimitives());
let bb = bboxOf(all); const len = bb.hi[2] - bb.lo[2];
const s = cfg.length ? cfg.length / len : 1;
const S = mat4.fromScaling(mat4.create(), [s, s, s]); for (const p of all) transformPrimitive(p, S);
bb = bboxOf(all); const T = mat4.fromTranslation(mat4.create(), [-(bb.lo[0] + bb.hi[0]) / 2, -bb.lo[1], -(bb.lo[2] + bb.hi[2]) / 2]);
for (const p of all) transformPrimitive(p, T);
bb = bboxOf(all);
// слитые колёса: делим треугольники по четвертям (перед — z<0, лево — x<0)
if (outMeshes.wsplit) {
  for (const p of outMeshes.wsplit.listPrimitives()) {
    const pos = p.getAttribute('POSITION'); const ind = p.getIndices(); const a = [0,0,0], b = [0,0,0], c = [0,0,0];
    const q = { fl: [], fr: [], rl: [], rr: [], body: [] };
    const n = ind ? ind.getCount() : pos.getCount(); const gi = (i) => ind ? ind.getScalar(i) : i;
    for (let i = 0; i < n; i += 3) { pos.getElement(gi(i), a); pos.getElement(gi(i + 1), b); pos.getElement(gi(i + 2), c);
      const x = (a[0] + b[0] + c[0]) / 3, z = (a[2] + b[2] + c[2]) / 3; const k = Math.abs(x) < (cfg.wheelMinX || 0) ? 'body' : (z < 0 ? 'f' : 'r') + (x < 0 ? 'l' : 'r'); q[k].push(gi(i), gi(i + 1), gi(i + 2)); }
    for (const k of [...wheelKeys, 'body']) { if (!q[k].length) continue; const cl = p.clone(); for (const sem of cl.listSemantics()) cl.setAttribute(sem, cl.getAttribute(sem).clone());
      const acc = doc.createAccessor().setType('SCALAR').setArray(new Uint32Array(q[k])); if (p.getIndices()) acc.setBuffer(p.getIndices().getBuffer()); else acc.setBuffer(pos.getBuffer());
      cl.setIndices(acc); compactPrimitive(cl); mkMesh(k === 'body' ? 'body' : 'wheel_' + k).addPrimitive(cl); }
    p.dispose();
  }
  outMeshes.wsplit.dispose(); delete outMeshes.wsplit;
}
// вырезать треугольники (эмблемы) в заданных коробках
for (const cut of (cfg.cuts || [])) for (const p of all) { const mt = p.getMaterial(); if (!mt || !new RegExp(cut.match, 'i').test(mt.getName())) continue;
  const pos = p.getAttribute('POSITION'); const ind = p.getIndices(); if (!ind) continue; const a = [0,0,0], b = [0,0,0], c = [0,0,0]; const keep = []; let removed = 0;
  for (let i = 0; i < ind.getCount(); i += 3) { pos.getElement(ind.getScalar(i), a); pos.getElement(ind.getScalar(i + 1), b); pos.getElement(ind.getScalar(i + 2), c);
    const m = [0, 1, 2].map(k => (a[k] + b[k] + c[k]) / 3); const inside = [0, 1, 2].every(k => m[k] >= cut.lo[k] && m[k] <= cut.hi[k]);
    if (inside) removed++; else keep.push(ind.getScalar(i), ind.getScalar(i + 1), ind.getScalar(i + 2)); }
  if (removed) { ind.setArray(new Uint32Array(keep)); console.error('cut', mt.getName(), removed); } }
// materials override
for (const mt of root.listMaterials()) { const o = (cfg.mats || []).find(r => new RegExp(r.match, 'i').test(mt.getName())); if (!o) continue;
  if (o.color) mt.setBaseColorFactor(o.color); if (o.metal !== undefined) mt.setMetallicFactor(o.metal); if (o.rough !== undefined) mt.setRoughnessFactor(o.rough);
  if (o.blend) mt.setAlphaMode('BLEND'); if (o.opaque) mt.setAlphaMode('OPAQUE'); if (o.emissive) { mt.setEmissiveFactor(o.emissive); }
  if (o.notex) { mt.setBaseColorTexture(null); }
  if (o.nomr) mt.setMetallicRoughnessTexture(null); if (o.noemis) { mt.setEmissiveTexture(null); mt.setEmissiveFactor([0,0,0]); } if (o.nonormal) mt.setNormalTexture(null);
  if (o.texfile && mt.getBaseColorTexture()) { mt.getBaseColorTexture().setImage(fs.readFileSync(o.texfile)).setMimeType(o.texfile.endsWith('.png') ? 'image/png' : 'image/jpeg'); } if (o.nrmfile && mt.getNormalTexture()) mt.getNormalTexture().setImage(fs.readFileSync(o.nrmfile)).setMimeType('image/png'); if (o.double) mt.setDoubleSided(true); }
for (const ext of root.listExtensionsUsed()) if (/draco|variants|iridescence|clearcoat|transmission|sheen|specular|retro|lights_punctual/i.test(ext.extensionName)) ext.dispose();
const meta = { length: bb.hi[2] - bb.lo[2], width: bb.hi[0] - bb.lo[0], height: bb.hi[1], wheels: {} };
// write each group
for (const [g, mesh] of Object.entries(outMeshes)) {
  const prims = mesh.listPrimitives(); let center = [0, 0, 0];
  if (g.startsWith('wheel_')) { const b = bboxOf(prims); center = [0, 1, 2].map(k => (b.lo[k] + b.hi[k]) / 2);
    const r = Math.max(b.hi[1] - b.lo[1], b.hi[2] - b.lo[2]) / 2; meta.wheels[g.slice(6)] = { pos: center, radius: r, width: b.hi[0] - b.lo[0] };
    const C = mat4.fromTranslation(mat4.create(), center.map(v => -v)); for (const p of prims) transformPrimitive(p, C); }
}
// export: one document per group by cloning and stripping
for (const g of Object.keys(outMeshes)) {
  const d2 = await io.readBinary(await io.writeBinary(doc));
  const r2 = d2.getRoot();
  for (const sc of r2.listScenes()) sc.dispose();
  for (const n of r2.listNodes()) n.dispose();
  const keep = r2.listMeshes().find(m => m.getName() === '__out_' + g);
  for (const m of r2.listMeshes()) if (m !== keep) m.dispose();
  const sc = d2.createScene('s'); const nd = d2.createNode(g).setMesh(keep); sc.addChild(nd); r2.setDefaultScene(sc);
  await d2.transform(prune(), dedup());
  for (const ext of r2.listExtensionsUsed()) if (/draco|variants|iridescence|clearcoat|transmission|sheen|specular|retro/i.test(ext.extensionName)) ext.dispose();
  // текстуры — как в исходнике, без уменьшения и пересжатия (только если в конфиге явно задан tex)
  if (cfg.tex) await d2.transform(textureCompress({ encoder: (await import('sharp')).default, resize: [cfg.tex, cfg.tex] }));
  await io.write(`${out}/${g}.glb`, d2);
}
fs.writeFileSync(`${out}/meta.json`, JSON.stringify(meta, null, 1));
console.log(JSON.stringify(meta));
