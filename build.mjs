// Сборка: node build.mjs <исходная_модель.html> [выход.html]
// Берёт самодостаточный HTML модели, меняет встроенный three.js на сборку с постобработкой,
// добавляет фототекстуры и панель графики и точечно правит код сцены. Данные модели не трогает.
import fs from 'node:fs';
import path from 'node:path';
import * as esbuild from 'esbuild';

const [src, out = 'dist/model.html'] = process.argv.slice(2);
if (!src) { console.error('usage: node build.mjs <model.html> [out.html]'); process.exit(1); }
let html = fs.readFileSync(src, 'utf8');

// каждый якорь обязан найтись ровно один раз
function swap(text, from, to) {
  const i = text.indexOf(from);
  if (i < 0 || text.indexOf(from, i + from.length) >= 0) throw new Error(`якорь не найден или не единственный: ${from.slice(0, 90)}`);
  return text.slice(0, i) + to + text.slice(i + from.length);
}
function between(text, a, b, to) {
  const i = text.indexOf(a), j = text.indexOf(b, i);
  if (i < 0 || j < 0 || text.indexOf(a, i + 1) >= 0) throw new Error(`участок не найден: ${a.slice(0, 90)}`);
  return text.slice(0, i) + to + text.slice(j);
}

// ---------- разбор на части ----------
const v0 = html.indexOf('<script>'), v1 = html.indexOf('<script>const PLAN=');
const a0 = html.indexOf('<script>{\n'), a1 = html.lastIndexOf('</script>');
if (v0 < 0 || v1 < 0 || a0 < 0) throw new Error('это не тот HTML: не найдены блоки скриптов');
let head = html.slice(0, v0);
const data = html.slice(v1, a0);
let app = html.slice(a0 + '<script>'.length, a1);
const tail = html.slice(a1 + '</script>'.length);

// ---------- разметка ----------
head = swap(head, '</style>', `
#gfx{top:max(12px,env(safe-area-inset-top));right:calc(max(12px,env(safe-area-inset-right)) + 52px);max-height:calc(100% - 24px);padding:6px 16px 16px}
#gfx .top{position:sticky;top:-6px;z-index:1;padding-top:14px;margin-top:-6px;background:var(--bg)}
.k.s{justify-content:space-between}.k.s select{font:inherit;min-height:34px;max-width:55%;border:1px solid var(--ln);border-radius:8px;background:var(--bg);color:inherit;padding:0 6px}
.k.r{flex-direction:column;align-items:stretch;gap:2px;padding:6px 10px;cursor:default}.k.r input{width:100%;height:28px}
#fps{position:fixed;left:50%;bottom:4px;transform:translateX(-50%);font:12px/1.6 ui-monospace,monospace;padding:0 8px;border-radius:6px;background:rgba(0,0,0,.6);color:#fff;white-space:nowrap;pointer-events:none}
@media(max-width:719px){#gfx{right:10px;top:auto;bottom:max(10px,env(safe-area-inset-bottom));max-height:62%}}
</style>`);
head = swap(head, '<button id="bH" type="button"', `<button id="bG" type="button" aria-label="Настройки графики" title="Графика" aria-expanded="false"><svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8"><path d="M4 7h9M17 7h3M4 17h3M11 17h9"/><circle cx="15" cy="7" r="2"/><circle cx="9" cy="17" r="2"/></svg></button>
<button id="bH" type="button"`);
head = swap(head, '<div id="load">', `<section id="gfx" class="panel" hidden><div class="top"><h2>Графика</h2><button class="x" id="gX" type="button" aria-label="Закрыть">×</button></div><div id="gfxB"></div><p id="cS">Фототекстуры: Poly Haven (CC0).</p></section>
<div id="load">`);
head = head.replace('<p id="cS">Фототекстуры', '<p style="font-size:13px;color:var(--mut)">Фототекстуры');

// ---------- сцена ----------
app = swap(app, 'renderer.setPixelRatio(Math.min(window.devicePixelRatio || 1, 2));\n', '');
app = swap(app, 'sun.shadow.bias = -0.0004; sun.shadow.normalBias = 0.35; scene.add(sun, sun.target);\n', `sun.shadow.bias = -0.0004; sun.shadow.normalBias = 0.35; scene.add(sun, sun.target);
let fogNear = 4200, fogFar = 21000, planTop = false, texturesDone = false;
const gfx = GFX.create({ renderer, scene, sun, hemi, camera: () => cam,
  fog: (n, f) => { fogNear = n; fogFar = f; if (!planTop) { scene.fog.near = n; scene.fog.far = f; } },
  invalidate: (sh) => { dirty = 3; if (sh) shDirty = true; },
  jitterSun: (d) => { sun.position.copy(sun.target.position).addScaledVector(d, 900); renderer.shadowMap.needsUpdate = true; },
  texturesReady: () => { dirty = 3; if (!texturesDone) { texturesDone = true; imgDone(); } } });
`);

// старые картинки, нарисованные формулами, заменены массивом фототекстур
app = between(app, 'const tClad = tex(', 'const tMesh = tex(', 'const tFence = GFX.fenceTexture(renderer.capabilities.getMaxAnisotropy());\n');
app = app.replace(/map: t(Clad|Conc|Grav|Coal|Fin|Duct|Grate|AshF)\b,? ?/g, '');
app = between(app, 'const sky = new THREE.Mesh(', 'const plane = (w, h, m, y', '');
app = between(app, 'plane(PAD[1] - PAD[0], PAD[3] - PAD[2], new THREE.MeshStandardMaterial', '// --- местность:', `{ const me = plane(PAD[1] - PAD[0], PAD[3] - PAD[2], GFX.paletteMaterial(), -0.02, (S0.x0 + S0.x1) / 2 - OX, -((S0.y0 + S0.y1) / 2 - OY));
  me.geometry.setAttribute('mid', new THREE.BufferAttribute(new Uint8Array(me.geometry.attributes.position.count).fill(GFX.slot('pad', M(0xa4957e, { roughness: 1 }), 0, [GFX.ruleOf('soil')[0], 4, 4, 0.6, 0.8])), 1)); }
`);
app = swap(app, 'let imgLeft = GEO.img.length;', 'let imgLeft = GEO.img.length + 1;');
app = between(app, 'const gMat = gTex.map(', 'const terrM = [];', 'const gMat = gTex.map((t) => GFX.terrainMaterial(t, tDet));\n');

// ---------- слияние геометрии: один материал на весь участок ----------
app = swap(app, "[M0.map ? M0.map.id : '-', M0.side,", '[M0.side,');
app = between(app, 'const KIND = new Map(), pal = (M0, k)', 'const shown = (m) =>', `const KIND = new Map();
for (const b of BATCH.values()) if (!b.own && !KIND.has(b.kind)) { const M0 = MAT[b.m]; KIND.set(b.kind, { mt: GFX.paletteMaterial({ side: M0.side, polygonOffset: M0.polygonOffset, polygonOffsetFactor: M0.polygonOffsetFactor, polygonOffsetUnits: M0.polygonOffsetUnits }) }); }
for (const b of BATCH.values()) {
  const P = new Float32Array(b.n * 3), Nn = new Int8Array(b.n * 4), U = new Float32Array(b.n * 2), I = b.own ? null : new Uint8Array(b.n * 4), k = KIND.get(b.kind); let v = 0;
  for (const [o, m, p] of b.list) {
    const n = p.p.length / 3, id = k ? GFX.slot(m, MAT[m], RANK[m] || 0) : 0; P.set(p.p, v * 3); U.set(p.u, v * 2); for (let i = 0; i < n; i++) { const j = (v + i) * 4; Nn[j] = Math.round(p.n[3 * i] * 127); Nn[j + 1] = Math.round(p.n[3 * i + 1] * 127); Nn[j + 2] = Math.round(p.n[3 * i + 2] * 127); if (I) I[j] = id; }
    // часть объекта для нажатия, подсветки и проверки подписей: те же числа, без второй копии; в сцене её нет, рисуется слитая сетка
    const g = new THREE.BufferGeometry(); g.setAttribute('position', new THREE.BufferAttribute(P.subarray(v * 3, (v + n) * 3), 3)); g.setAttribute('normal', new THREE.BufferAttribute(Nn.subarray(v * 4, (v + n) * 4), 4, true)); g.setAttribute('uv', new THREE.BufferAttribute(U.subarray(v * 2, (v + n) * 2), 2)); if (I) g.setAttribute('mid', new THREE.BufferAttribute(I.subarray(v * 4, (v + n) * 4), 4)); g.computeBoundingSphere(); g.computeBoundingBox();
    const me = new THREE.Mesh(g, MAT[m]); me.userData.o = o; me.userData.k = m; me.userData.kind = k ? b.kind : null; me.matrixAutoUpdate = false; o.meshes.push(me); pick.push(me); v += n;
  }
  const g = new THREE.BufferGeometry(); g.setAttribute('position', new THREE.BufferAttribute(P, 3)); g.setAttribute('normal', new THREE.BufferAttribute(Nn, 4, true)); g.setAttribute('uv', new THREE.BufferAttribute(U, 2)); if (I) g.setAttribute('mid', new THREE.BufferAttribute(I, 4)); g.computeBoundingSphere();
  const me = new THREE.Mesh(g, k ? k.mt : MAT[b.m]); me.castShadow = !NOCAST.has(b.list[0][1]); me.receiveShadow = b.kind !== 'fence'; me.matrixAutoUpdate = false; layers[b.layer].add(me);
}
`);
app = between(app, 'const hot = new Map(); const hotOf =', 'function select(o) {', `const hot = new Map(); const hotOf = (u) => { const key = u.kind || u.k; if (!hot.has(key)) { const b = u.kind ? KIND.get(u.kind).mt : MAT[u.k], h = u.kind ? GFX.paletteMaterial({ side: b.side }) : b.clone(); h.emissive = new THREE.Color(0xe0115f); h.emissiveIntensity = 0.38; h.polygonOffset = true; h.polygonOffsetFactor = -1; h.polygonOffsetUnits = -40; hot.set(key, h); } return hot.get(key); };
`);
app = swap(app, 'm.material = hotOf(MAT[m.userData.k]);', 'm.material = hotOf(m.userData);');

// ---------- деревья: крона из нескольких неровных комьев вместо гладкого конуса ----------
app = between(app, 'function tree(x, y, h = 6,', 'function bush(', `const ICO = (() => { const t = (1 + Math.sqrt(5)) / 2, v = [[-1, t, 0], [1, t, 0], [-1, -t, 0], [1, -t, 0], [0, -1, t], [0, 1, t], [0, -1, -t], [0, 1, -t], [t, 0, -1], [t, 0, 1], [-t, 0, -1], [-t, 0, 1]].map(V.norm), mid = new Map(), m = (a, b) => { const k = a < b ? a + '_' + b : b + '_' + a; if (!mid.has(k)) mid.set(k, v.push(V.norm(V.add(v[a], v[b]))) - 1); return mid.get(k); }, f = [];
  for (const [a, b, c] of [[0, 11, 5], [0, 5, 1], [0, 1, 7], [0, 7, 10], [0, 10, 11], [1, 5, 9], [5, 11, 4], [11, 10, 2], [10, 7, 6], [7, 1, 8], [3, 9, 4], [3, 4, 2], [3, 2, 6], [3, 6, 8], [3, 8, 9], [4, 9, 5], [2, 4, 11], [6, 2, 10], [8, 6, 7], [9, 8, 1]]) { const d = m(a, b), e = m(b, c), g = m(c, a); f.push([a, d, g], [b, e, d], [c, g, e], [d, e, g]); }
  return { v, f }; })();
function tree(x, y, h = 6, m = 'leaf') {
  cyl('bark', x, y, 0, h * 0.46, 0.13, 6); const R = h * 0.25;
  [[0, 0, 0.62, 1], [0.6, 0.25, 0.5, 0.7], [-0.5, -0.4, 0.53, 0.72], [0.05, -0.1, 0.83, 0.66]].forEach(([dx, dy, dz, k], n) => {
    const c = [x + dx * R, y + dy * R, h * dz], P = ICO.v.map((d, i) => { const s = Math.sin((x * 12.9 + y * 78.2 + n * 37.7 + i * 4.1)) * 43758.5; return V.add(c, V.mul(d, R * k * (0.78 + 0.42 * (s - Math.floor(s))))); });
    for (const [a, b, e] of ICO.f) tri(m, P[a], P[b], P[e], ICO.v[a], ICO.v[b], ICO.v[e]);
  });
}
`);

// ---------- техника: вся заново, из src/vehicles.js ----------
app = between(app, '// автопоезд: самосвальный полуприцеп', '// насыпь у подпорных стенок', '');
app = between(app, 'function veh(k, x, y, a, inside, tag) {', '// ===== block.js =====', fs.readFileSync('src/vehicles.js', 'utf8') + '\n');

// ---------- камера, свет, цикл ----------
app = swap(app, "'gl_Position=projectionMatrix*modelViewMatrix*vec4(position,1.0);}'".slice(0, 0) + 'gl_FragColor=vec4(0.80,0.03,0.30,1.0);}', 'gl_FragColor=vec4(0.60,0.002,0.073,1.0);\\n#include <colorspace_fragment>\\n}');
app = swap(app, 'scene.fog.near = top ? 1e6 : 4500; scene.fog.far = top ? 2e6 : 21000;', 'planTop = top; scene.fog.near = top ? 1e6 : fogNear; scene.fog.far = top ? 2e6 : fogFar;');
app = swap(app, 'const w = innerWidth, h = innerHeight; renderer.setSize(w, h, false);', 'const w = innerWidth, h = innerHeight; gfx.resize();');
app = swap(app, "sD.set(...(mode === 'plan' ? [-0.18, 1, 0.22] : [-0.52, 0.72, 0.6]));", "if (mode === 'plan') sD.set(-0.18, 1, 0.22); else sD.copy(gfx.sunDir);");
app = swap(app, 'if (dirty > 0) { dirty--; draw(); }', 'if (dirty > 0) { dirty--; gfx.frame(true, now); draw(); } else if (gfx.frame(false, now)) draw();');
app = swap(app, "sky.position.copy(cam.position); sky.visible = mode === '3d'; cam.updateMatrixWorld(); renderer.render(scene, cam);", "cam.updateMatrixWorld(); gfx.render(cam, mode === 'plan');");
app = swap(app, 'r[2] > W0 - 62 && r[1] < 230', 'r[2] > W0 - 62 && r[1] < 290');

// ---------- панель ----------
app = swap(app, "m.hidden = !on; $('bM').setAttribute('aria-expanded', String(on)); if (on) { $('card').hidden = true; }", "m.hidden = !on; $('bM').setAttribute('aria-expanded', String(on)); if (on) { $('card').hidden = true; gfxPanel(false); }");
app = swap(app, '// ---------- меню ----------\n', `// ---------- меню ----------
function gfxPanel(v) { const p = $('gfx'), on = v === undefined ? p.hidden : v; p.hidden = !on; $('bG').setAttribute('aria-expanded', String(on)); if (on) { menu(false); $('card').hidden = true; } }
$('bG').onclick = () => gfxPanel(); $('gX').onclick = () => gfxPanel(false);
`);
app = swap(app, "menu(false); c.hidden = false;", "menu(false); gfxPanel(false); c.hidden = false;");
app = swap(app, "if (e.key === 'Escape') { if (!$('menu').hidden) menu(false);", "if (e.key === 'Escape') { if (!$('gfx').hidden) gfxPanel(false); else if (!$('menu').hidden) menu(false);");
app = swap(app, 'resize(); setWalls(true); go(', "GFX.panel($('gfxB'), gfx); gfx.apply(); resize(); setWalls(true); go(");
app = swap(app, 'window.APP = { pick,', 'window.APP = { gfx, pick,');

// ---------- сборка ----------
const left = app.match(/\bt(Clad|Conc|Grav|Coal|Fin|Duct|Grate|AshF)\b/); if (left) throw new Error(`осталась ссылка на старую текстуру ${left[0]}`);
const bundle = await esbuild.build({ entryPoints: ['src/gfx.js'], bundle: true, minify: true, format: 'iife', target: 'es2020', loader: { '.webp': 'dataurl', '.jpg': 'dataurl' }, write: false, legalComments: 'inline' });
const lib = bundle.outputFiles[0].text.replaceAll('</script', '<\\/script');
const min = (await esbuild.transform(app, { minifyWhitespace: true, minifySyntax: true, target: 'es2020', charset: 'utf8' })).code;
const result = `${head}<script>${lib}</script>\n${data}<script>${min}</script>${tail}`;
fs.mkdirSync(path.dirname(out), { recursive: true });
fs.writeFileSync(out, result);
console.log(`${out}: ${(result.length / 1e6).toFixed(1)} МБ`);
