// parts.mjs file — меши с мировыми габаритами и материалами
import { NodeIO } from '@gltf-transform/core';
import { ALL_EXTENSIONS } from '@gltf-transform/extensions';
import { getBounds } from '@gltf-transform/functions';
const io = new NodeIO().registerExtensions(ALL_EXTENSIONS);
const doc = await io.read(process.argv[2]); const s = doc.getRoot().listScenes()[0];
const sb = getBounds(s); const sz = sb.max.map((v,i)=>v-sb.min[i]);
const out = [];
s.traverse((n) => { const m = n.getMesh(); if (!m) return; const b = getBounds(n);
  const c = b.min.map((v,i)=>((v+b.max[i])/2)); const d = b.max.map((v,i)=>v-b.min[i]);
  out.push(`${n.getName().slice(0,40).padEnd(40)} c=${c.map(v=>v.toFixed(2)).join(',')} d=${d.map(v=>v.toFixed(2)).join(',')} ${m.listPrimitives().map(p=>p.getMaterial()?.getName()).join('|')}`); });
console.log('scene', sb.min.map(v=>v.toFixed(2)).join(','), '..', sb.max.map(v=>v.toFixed(2)).join(','));
console.log(out.join('\n'));
