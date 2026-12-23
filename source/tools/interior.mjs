// Салон и скрытая начинка машины: что видно только сквозь стёкла — упрощается и становится матовым (без отражений),
// что не видно ниоткуда — удаляется. Текстуры не трогаются. node interior.mjs carDir
import { NodeIO } from '@gltf-transform/core';
import { ALL_EXTENSIONS } from '@gltf-transform/extensions';
import { weld, simplifyPrimitive, prune } from '@gltf-transform/functions';
import { MeshoptSimplifier } from 'meshoptimizer';
import fs from 'fs'; import { execFileSync } from 'child_process';
const dir = process.argv[2], S = new URL('../interior/', import.meta.url).pathname;
const io = new NodeIO().registerExtensions(ALL_EXTENSIONS);
const meta = JSON.parse(fs.readFileSync(dir + '/meta.json'));
const isGlass = m => m && (m.getAlphaMode() === 'BLEND' || m.getExtension('KHR_materials_transmission') || /glass|window|widnow|windscreen|lens/i.test(m.getName()));
const docs = {}, soup = [], owners = [];
const add = async (name, offset) => {
  const p = dir + '/' + name + '.glb'; if (!fs.existsSync(p)) return;
  const doc = await io.read(p); docs[name] = doc;
  for (const node of doc.getRoot().listNodes()) { const mesh = node.getMesh(); if (!mesh) continue; const M = node.getWorldMatrix();
    for (const prim of mesh.listPrimitives()) { const pos = prim.getAttribute('POSITION'), ind = prim.getIndices(); const n = (ind ? ind.getCount() : pos.getCount()) / 3; const g = isGlass(prim.getMaterial()) ? 1 : 0;
      owners.push({ name, prim, mesh, first: soup.length, n });
      const e = [];
      for (let t = 0; t < n; t++) { const tri = []; for (let k = 0; k < 3; k++) { pos.getElement(ind ? ind.getScalar(t * 3 + k) : t * 3 + k, e);
          const [x, y, z] = e; tri.push(M[0] * x + M[4] * y + M[8] * z + M[12] + offset[0], M[1] * x + M[5] * y + M[9] * z + M[13] + offset[1], M[2] * x + M[6] * y + M[10] * z + M[14] + offset[2]); }
        soup.push([tri, g]); } } }
};
await add('body', [0, 0, 0]); await add('paint', [0, 0, 0]);
for (const [k, w] of Object.entries(meta.wheels)) await add('wheel_' + k, w.pos);
const own = new Uint8Array(soup.length); for (const o of owners) if (o.name === 'body') own.fill(1, o.first, o.first + o.n);
const buf = Buffer.alloc(4 + soup.length * 37); buf.writeUInt32LE(soup.length, 0);
soup.forEach(([tri, g], i) => { let o = 4 + i * 37; for (const v of tri) { buf.writeFloatLE(v, o); o += 4; } buf.writeUInt8(g | (own[i] ? 2 : 0), o); });

fs.writeFileSync(S + 'soup.bin', buf); execFileSync(S + 'vis', [S + 'soup.bin', S + 'vis.bin']);
const vis = fs.readFileSync(S + 'vis.bin');
await MeshoptSimplifier.ready;
const doc = docs.body; if (!doc) process.exit(0);
await doc.transform(weld());
// после weld порядок треугольников тот же — берём группы по нему
const matte = new Map(); let st = [0, 0, 0], after = 0;
for (const o of owners.filter(o => o.name === 'body')) {
  const prim = o.prim, ind = prim.getIndices(); if (!ind || ind.getCount() / 3 !== o.n) { console.log('  ! пропуск (другое число треугольников)', o.n); after += o.n; continue; }
  const src = ind.getArray(), groups = [[], [], []];
  for (let t = 0; t < o.n; t++) groups[vis[o.first + t]].push(src[t * 3], src[t * 3 + 1], src[t * 3 + 2]);
  for (let g = 0; g < 3; g++) st[g] += groups[g].length / 3;
  if (isGlass(prim.getMaterial())) { after += o.n; continue; }
  const acc = a => doc.createAccessor().setType('SCALAR').setArray(new Uint32Array(a)).setBuffer(doc.getRoot().listBuffers()[0]);
  if (groups[1].length) {
    let m = prim.getMaterial();
    if (m && !matte.has(m)) { const c = m.clone().setName(m.getName() + '_int').setMetallicFactor(0).setRoughnessFactor(0.92).setMetallicRoughnessTexture(null);
      c.setExtension('KHR_materials_clearcoat', null); c.setExtension('KHR_materials_specular', null); matte.set(m, c); }
    const p2 = prim.clone().setIndices(acc(groups[1])).setMaterial(m ? matte.get(m) : null); o.mesh.addPrimitive(p2);
    const n = groups[1].length / 3;
    if (n > 200) simplifyPrimitive(p2, { simplifier: MeshoptSimplifier, ratio: Math.max(0.28, 200 / n), error: 0.012, lockBorder: false });
    after += p2.getIndices() ? p2.getIndices().getCount() / 3 : 0;
  }
  if (groups[0].length) { prim.setIndices(acc(groups[0])); after += groups[0].length / 3; } else o.mesh.removePrimitive(prim);
}
await doc.transform(prune({ keepAttributes: true }));
await io.write(dir + '/body.glb', doc);
const tot = st[0] + st[1] + st[2];
console.log(dir.split('/').pop(), 'кузов', tot, '→', Math.round(after), '| снаружи', st[0], 'салон', st[1], 'не видно', st[2]);
