// Один материал на все непрозрачные поверхности: картинки лежат в массиве текстур,
// цвет, шероховатость, металл и номер слоя берутся из палитры по номеру в вершине.
import * as THREE from 'three';
import { LAYERS, FILES } from './textures.js';

const L = Object.fromEntries(LAYERS.map((n, i) => [n, i]));

// материал модели -> [слой, ширина плитки м, высота плитки м, сила цвета, сила рельефа]
const RULES = [
  ['cladding', 2, 2, 1, 1.3, 'clad cladg cladw boiler boiler2 esp accw'],
  ['corrug', 2.7, 2.7, 0.8, 1.2, 'roof groof'],
  ['plaster', 2.5, 2.5, 0.8, 0.8, 'wallw gwall white'],
  ['concrete', 3, 3, 0.65, 0.55, 'plinth conc slab floor stackc curb court court2 spot spot2'],
  ['pavement', 1.8, 1.8, 0.9, 1, 'pave'],
  ['asphalt', 7, 7, 0.9, 1, 'asph asph2 gasph gnew'],
  ['gravel', 3, 3, 1, 1.2, 'gravel2 damc resf'],
  ['gravel', 1.6, 1.6, 1, 1.5, 'ballast gball'],
  ['soil', 4, 4, 1, 1.2, 'soil damS gdirt coalpad'],
  ['rocks', 5, 5, 1, 1.8, 'coal'],
  ['rocks', 3, 3, 0.7, 1.2, 'lime'],
  ['sand', 3, 3, 0.8, 1, 'ash gyps salt'],
  ['sand', 45, 45, 0.6, 0.6, 'ashF'],
  ['grass', 3, 3, 1, 1.4, 'grass'],
  ['grass', 1.1, 1.1, 1, 2, 'leaf leaf2'],
  ['bark', 1, 1, 1, 1.5, 'bark sleeper'],
  ['grate', 1.2, 1.2, 1, 1.5, 'grate accdeck deckT'],
  ['shutter', 2, 2, 0.9, 1.2, 'door gate'],
  ['panel', 3, 3, 0.9, 1, 'duct ductL duct2 flue silo tankw tankg insul insulH ipb cross shroud fgd'],
  ['fins', 1.2, 2.4, 1, 1, 'fins'],
  ['glass', 2.4, 1.6, 1, 0.6, 'glass'],
  ['water', 17, 17, 0.5, 0.22, 'water resl'],
  ['flat', 1, 1, 0, 0, 'line gline bulb carglass panel carW carG carB carR carK tyre'],
];
const RULE = {};
for (const [layer, w, h, a, n, names] of RULES) for (const k of names.split(' ')) RULE[k] = [L[layer], w, h, a, n];
const PAINT = [L.paint, 2.2, 2.2, 0.85, 0.7];
export const ruleOf = (k) => RULE[k] || PAINT;

// правки физики поверхностей, чтобы отражения неба выглядели правдоподобно
const TUNE = {
  glass: { roughness: 0.04, metalness: 0.7 }, carglass: { roughness: 0.04, metalness: 0.7 }, water: { roughness: 0.04, metalness: 0.35 },
  panel: { roughness: 0.12, metalness: 0.6 },
  carW: { roughness: 0.22, metalness: 0.3 }, carG: { roughness: 0.2, metalness: 0.65 }, carB: { roughness: 0.2, metalness: 0.45 }, carR: { roughness: 0.2, metalness: 0.4 }, carK: { roughness: 0.45, metalness: 0.2 }, tyre: { roughness: 0.92 }, coal: { shade: 0.6 },
};

export const uniforms = {
  albArr: { value: null }, nrArr: { value: null }, palTex: { value: null },
  texOn: { value: 1 }, nrmOn: { value: 1 }, wear: { value: 1 },
};

// --- палитра: 3 точки на материал
const CAP = 256, palData = new Float32Array(CAP * 3 * 4);
const palTex = new THREE.DataTexture(palData, 3, CAP, THREE.RGBAFormat, THREE.FloatType);
palTex.needsUpdate = true; uniforms.palTex.value = palTex;
const SLOTS = new Map();
export function slot(name, mat, rank = 0, rule) {
  let i = SLOTS.get(name);
  if (i !== undefined) return i;
  i = SLOTS.size; if (i >= CAP) throw new Error('палитра переполнена');
  SLOTS.set(name, i);
  const [layer, tw, th, aStr, nStr] = rule || ruleOf(name), t = TUNE[name] || {};
  const sh = t.shade ?? 1;
  palData.set([mat.color.r * sh, mat.color.g * sh, mat.color.b * sh, rank,
    t.roughness ?? mat.roughness, t.metalness ?? mat.metalness, layer, aStr,
    tw, th, nStr, 0], i * 12);
  palTex.needsUpdate = true;
  return i;
}

// --- массивы текстур
const SIZE_N = 512;
const canvas2d = (n) => { const c = document.createElement('canvas'); c.width = c.height = n; return [c, c.getContext('2d', { willReadFrequently: true })]; };
const load = (src) => new Promise((ok, no) => { const im = new Image(); im.onload = () => ok(im); im.onerror = no; im.src = src; });

// слои, которые дешевле нарисовать формулой: заливка, окно с переплётом, рябь, рёбра радиатора
function procedural(name, n) {
  const a = new Uint8ClampedArray(n * n * 4), h = new Float32Array(n * n), rough = new Float32Array(n * n);
  const enc = (v) => 255 * (v <= 0.0031308 ? v * 12.92 : 1.055 * Math.pow(v, 1 / 2.4) - 0.055);
  const hash = (x, y) => { const s = Math.sin(x * 127.1 + y * 311.7) * 43758.5453; return s - Math.floor(s); };
  for (let y = 0; y < n; y++) for (let x = 0; x < n; x++) {
    const u = x / n, v = y / n, i = y * n + x; let c = 0.5, r = 0.5, z = 0;
    if (name === 'glass') {
      const du = Math.min(u % 0.5, 0.5 - (u % 0.5)) * 2.4, dv = Math.min(v, 1 - v) * 1.6;
      const frame = du < 0.035 || dv < 0.05;
      c = frame ? 0.95 : 0.4 + 0.12 * hash(Math.floor(u * 2), 3) + 0.08 * (v - 0.5);
      r = frame ? 1 : 0.4; z = frame ? 1 : 0;
    } else if (name === 'water') {
      // много волн разного направления: целые частоты держат стык плитки, а узор не читается
      for (let k = 1; k <= 40; k++) { const f = 3 + 22 * hash(k, 1), a = hash(k, 2) * Math.PI * 2; z += Math.sin((u * Math.round(f * Math.cos(a)) + v * Math.round(f * Math.sin(a))) * Math.PI * 2 + hash(k, 3) * 6.283) * 2.2 / (f + 4); }
    } else if (name === 'fins') {
      const f = (v * 8) % 1; c = f < 0.35 ? 0.36 : 0.54; if (u < 0.05) c -= 0.06; z = f < 0.35 ? 0 : 1;
    }
    const k = enc(c); a[i * 4] = a[i * 4 + 1] = a[i * 4 + 2] = k; a[i * 4 + 3] = 255; h[i] = z; rough[i] = r;
  }
  const s = name === 'water' ? n / 90 : name === 'glass' ? 1.2 : 1.6, nr = new Uint8ClampedArray(n * n * 4);
  for (let y = 0; y < n; y++) for (let x = 0; x < n; x++) {
    const i = y * n + x, at = (p, q) => h[((q + n) % n) * n + ((p + n) % n)];
    const nx = -(at(x + 1, y) - at(x - 1, y)) * s, ny = -(at(x, y + 1) - at(x, y - 1)) * s, l = Math.hypot(nx, ny, 1);
    nr[i * 4] = (nx / l * 0.5 + 0.5) * 255; nr[i * 4 + 1] = (ny / l * 0.5 + 0.5) * 255; nr[i * 4 + 2] = rough[i] * 255; nr[i * 4 + 3] = 255;
  }
  return { a, nr };
}

function arrayTex(data, n, srgb, aniso) {
  const t = new THREE.DataArrayTexture(data, n, n, LAYERS.length);
  t.format = THREE.RGBAFormat; t.type = THREE.UnsignedByteType;
  t.wrapS = t.wrapT = THREE.RepeatWrapping;
  t.magFilter = THREE.LinearFilter; t.minFilter = THREE.LinearMipmapLinearFilter; t.generateMipmaps = true;
  t.anisotropy = aniso; if (srgb) t.colorSpace = THREE.SRGBColorSpace;
  t.needsUpdate = true;
  return t;
}

// пустые массивы на время загрузки, чтобы первый кадр уже рисовался
function blank() {
  const n = LAYERS.length, a = new Uint8Array(n * 4), b = new Uint8Array(n * 4);
  for (let i = 0; i < n; i++) { a.set([188, 188, 188, 255], i * 4); b.set([128, 128, 128, 255], i * 4); }
  uniforms.albArr.value = arrayTex(a, 1, true, 1); uniforms.nrArr.value = arrayTex(b, 1, false, 1);
}
blank();

let job = 0;
export async function loadTextures(size, aniso) {
  const my = ++job, images = await Promise.all(LAYERS.map((n) => FILES[n] ? Promise.all(FILES[n].map(load)) : null));
  if (my !== job) return false;
  const alb = new Uint8Array(size * size * 4 * LAYERS.length), nrm = new Uint8Array(SIZE_N * SIZE_N * 4 * LAYERS.length);
  const [, ga] = canvas2d(size), [, gn] = canvas2d(SIZE_N);
  // строка 0 массива — это v = 0, то есть низ картинки: рисуем перевёрнутой
  const put = (g, n, im, out, i) => { g.setTransform(1, 0, 0, -1, 0, n); g.drawImage(im, 0, 0, n, n); out.set(g.getImageData(0, 0, n, n).data, i * n * n * 4); };
  LAYERS.forEach((name, i) => {
    if (images[i]) { put(ga, size, images[i][0], alb, i); put(gn, SIZE_N, images[i][1], nrm, i); return; }
    const p = procedural(name, 256);
    for (const [data, g, n, out] of [[p.a, ga, size, alb], [p.nr, gn, SIZE_N, nrm]]) { const [c, cg] = canvas2d(256); cg.putImageData(new ImageData(data, 256, 256), 0, 0); g.setTransform(1, 0, 0, 1, 0, 0); g.drawImage(c, 0, 0, n, n); out.set(g.getImageData(0, 0, n, n).data, i * n * n * 4); }
  });
  uniforms.albArr.value.dispose(); uniforms.nrArr.value.dispose();
  uniforms.albArr.value = arrayTex(alb, size, true, aniso);
  uniforms.nrArr.value = arrayTex(nrm, SIZE_N, false, Math.min(aniso, 8));
  return true;
}

// --- шейдеры
export const NOISE = `
float kHash(vec2 p){p=fract(p*vec2(123.34,456.21));p+=dot(p,p+45.32);return fract(p.x*p.y);}
float kNoise(vec2 p){vec2 i=floor(p),f=fract(p);f=f*f*(3.0-2.0*f);return mix(mix(kHash(i),kHash(i+vec2(1,0)),f.x),mix(kHash(i+vec2(0,1)),kHash(i+vec2(1,1)),f.x),f.y);}`;
// касательные из производных: у модели нет своих
export const PERTURB = `
vec3 kPerturb(vec3 P, vec3 N, vec2 st, vec3 m, float face){
  vec3 q0=dFdx(P), q1=dFdy(P); vec2 s0=dFdx(st), s1=dFdy(st);
  vec3 q1p=cross(q1,N), q0p=cross(N,q0);
  vec3 T=q1p*s0.x+q0p*s1.x, B=q1p*s0.y+q0p*s1.y;
  float d=max(dot(T,T),dot(B,B)); float k=d==0.0?0.0:face*inversesqrt(d);
  return normalize(T*(m.x*k)+B*(m.y*k)+N*m.z);
}`;

export function paletteMaterial(opts = {}) {
  const m = new THREE.MeshStandardMaterial(opts);
  m.onBeforeCompile = (s) => {
    Object.assign(s.uniforms, uniforms);
    s.vertexShader = s.vertexShader
      .replace('#include <common>', '#include <common>\nattribute float mid; uniform sampler2D palTex; varying vec3 vPC; varying vec4 vPM; varying vec3 vPT; varying vec2 vUm; varying vec3 vWP; varying vec3 vWN;')
      .replace('#include <project_vertex>', `#include <project_vertex>
int kid=int(mid+0.5); vec4 k0=texelFetch(palTex,ivec2(0,kid),0), k2=texelFetch(palTex,ivec2(2,kid),0);
vPM=texelFetch(palTex,ivec2(1,kid),0); vPC=k0.rgb; vPT=k2.xyz; vUm=uv; vWP=(modelMatrix*vec4(transformed,1.0)).xyz; vWN=normalize(mat3(modelMatrix)*objectNormal);
gl_Position.z-=k0.a*6.0e-7*gl_Position.w;`);
    s.fragmentShader = s.fragmentShader
      .replace('#include <common>', `#include <common>
precision highp sampler2DArray;
uniform sampler2DArray albArr; uniform sampler2DArray nrArr; uniform float texOn; uniform float nrmOn; uniform float wear;
varying vec3 vPC; varying vec4 vPM; varying vec3 vPT; varying vec2 vUm; varying vec3 vWP; varying vec3 vWN;${NOISE}${PERTURB}`)
      .replace('#include <map_fragment>', `
float kLayer=floor(vPM.z+0.5); vec2 kUv=vUm/vPT.xy;
vec4 kA=texture(albArr,vec3(kUv,kLayer)); vec4 kN=texture(nrArr,vec3(kUv,kLayer));
vec3 kDet=mix(vec3(1.0),kA.rgb*2.0,vPM.w*texOn);
float kRough=mix(1.0,kN.b*2.0,0.85*texOn*step(0.001,vPM.w));
if(wear>0.0 && vPM.w>0.0){
  // крупные пятна прячут повтор плитки
  vec2 wp=vWP.xz+vWP.y*vec2(0.7,0.4);
  float big=kNoise(wp*0.045), mid_=kNoise(wp*0.31+7.3);
  kDet*=1.0+wear*((big-0.5)*0.22+(mid_-0.5)*0.10);
  if(abs(vWN.y)<0.4){
    // подтёки от дождя и грязь у земли на стенах
    float streak=kNoise(vec2((vWP.x+vWP.z)*1.9, vWP.y*0.11));
    kDet*=1.0-wear*0.16*smoothstep(0.55,0.95,streak)*kNoise(vec2((vWP.x+vWP.z)*0.23,vWP.y*0.05+3.0));
    float low=(1.0-smoothstep(0.0,2.6,vWP.y))*step(-0.4,vWP.y);
    kDet=mix(kDet,kDet*vec3(0.74,0.68,0.60),wear*low*(0.45+0.55*mid_));
  }
}
diffuseColor.rgb*=vPC*kDet;`)
      .replace('#include <color_fragment>', '')
      .replace('#include <roughnessmap_fragment>', 'float roughnessFactor=clamp(vPM.x*kRough,0.04,1.0);')
      .replace('#include <metalnessmap_fragment>', 'float metalnessFactor=vPM.y;')
      .replace('#include <normal_fragment_maps>', `
if(nrmOn>0.0 && vPT.z>0.0){
  vec3 kn=vec3(kN.rg*2.0-1.0,0.0); kn.xy*=vPT.z*nrmOn; kn.z=sqrt(max(0.04,1.0-dot(kn.xy,kn.xy)));
  normal=kPerturb(-vViewPosition,normal,kUv,kn,faceDirection);
}`);
  };
  m.customProgramCacheKey = () => 'pal';
  return m;
}

// местность: спутниковый снимок издалека, вблизи фотофактура грунта и травы
export function terrainMaterial(img, det) {
  const m = new THREE.MeshStandardMaterial({ roughness: 0.96 });
  m.onBeforeCompile = (s) => {
    Object.assign(s.uniforms, uniforms, { gImg: { value: img }, gDet: { value: det } });
    s.vertexShader = s.vertexShader
      .replace('#include <common>', '#include <common>\nattribute vec2 guv; attribute float cut; varying vec2 vG; varying float vCut; varying vec3 vP;')
      .replace('#include <begin_vertex>', '#include <begin_vertex>\nvG=guv; vCut=cut; vP=position;');
    s.fragmentShader = s.fragmentShader
      .replace('#include <common>', `#include <common>
precision highp sampler2DArray;
uniform sampler2D gImg; uniform sampler2D gDet; uniform sampler2DArray albArr; uniform sampler2DArray nrArr; uniform float texOn; uniform float nrmOn;
varying vec2 vG; varying float vCut; varying vec3 vP;${PERTURB}`)
      .replace('#include <map_fragment>', `
vec3 im=pow(texture2D(gImg,vG).rgb,vec3(2.2))*1.22; im=mix(vec3(dot(im,vec3(0.3,0.59,0.11))),im,0.9);
float ds=length(vViewPosition);
float d1=texture2D(gDet,vP.xz/13.0).r, d2=texture2D(gDet,vP.xz/170.0).r;
float green=smoothstep(-0.02,0.03,im.g-im.r*0.94);
vec2 u1=vP.xz/3.2, u2=vec2(vP.z,-vP.x)/23.0;
vec3 soilA=texture(albArr,vec3(u1,${L.soil}.0)).rgb, grassA=texture(albArr,vec3(u1,${L.grass}.0)).rgb;
vec3 near_=mix(soilA,grassA,max(green,smoothstep(0.55,0.8,d2)))*2.0;
vec3 far_=texture(albArr,vec3(u2,${L.soil}.0)).rgb*2.0;
float k0=(1.0-smoothstep(60.0,420.0,ds))*texOn, k1=(1.0-smoothstep(250.0,2200.0,ds))*texOn, k2=1.0-smoothstep(900.0,6000.0,ds);
im*=mix(vec3(1.0),near_,0.85*k0)*mix(vec3(1.0),far_,0.45*k1);
im*=1.0+(d1-0.5)*0.4*k1+(d2-0.5)*0.5*k2;
vec3 so=vec3(0.36,0.27,0.18)*mix(vec3(0.8+0.5*d1),soilA*2.0,texOn);
diffuseColor.rgb=mix(im,so,vCut);`)
      .replace('#include <normal_fragment_maps>', `
if(nrmOn>0.0 && k0>0.0){
  vec4 gn=texture(nrArr,vec3(u1,${L.soil}.0));
  vec3 kn=vec3((gn.rg*2.0-1.0)*k0*nrmOn,0.0); kn.z=sqrt(max(0.04,1.0-dot(kn.xy,kn.xy)));
  normal=kPerturb(-vViewPosition,normal,u1,kn,faceDirection);
}`);
  };
  m.customProgramCacheKey = () => 'terrain';
  return m;
}

// сетка ограды: проволока крест-накрест, в альфе дырки
export function fenceTexture(aniso) {
  const n = 256, [c, g] = canvas2d(n);
  g.lineCap = 'round';
  for (const [w, col] of [[9, '#5f6a72'], [4, '#c3ccd2']]) {
    g.lineWidth = w; g.strokeStyle = col; g.beginPath();
    for (let k = -4; k <= 8; k++) { const o = k * n / 4; g.moveTo(o, 0); g.lineTo(o + n, n); g.moveTo(o, 0); g.lineTo(o - n, n); }
    g.stroke();
  }
  const t = new THREE.CanvasTexture(c);
  t.wrapS = t.wrapT = THREE.RepeatWrapping; t.repeat.set(1 / 0.8, 1 / 0.8); t.anisotropy = aniso; t.colorSpace = THREE.SRGBColorSpace;
  return t;
}
