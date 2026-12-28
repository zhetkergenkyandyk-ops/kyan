// Графика: небо и отражения, солнце по времени суток, постобработка, настройки качества.
import * as THREE from 'three';
import { OrbitControls } from 'three/examples/jsm/controls/OrbitControls.js';
import { EffectComposer } from 'three/examples/jsm/postprocessing/EffectComposer.js';
import { RenderPass } from 'three/examples/jsm/postprocessing/RenderPass.js';
import { OutputPass } from 'three/examples/jsm/postprocessing/OutputPass.js';
import { SMAAPass } from 'three/examples/jsm/postprocessing/SMAAPass.js';
import { UnrealBloomPass } from 'three/examples/jsm/postprocessing/UnrealBloomPass.js';
import { Pass, FullScreenQuad } from 'three/examples/jsm/postprocessing/Pass.js';
import { N8AOPass } from 'n8ao';
import * as mats from './materials.js';

const KEY = 'model.gfx.v1';
const PRESETS = {
  low:    { ratio: 1,    scale: 75,  tex: 512,  normals: false, wear: false, shadows: 1024, ao: 'off',  bloom: false, aa: 'msaa',  clouds: false },
  medium: { ratio: 1.25, scale: 100, tex: 512,  normals: true,  wear: true,  shadows: 2048, ao: 'off',  bloom: false, aa: 'msaa',  clouds: true },
  high:   { ratio: 1.5,  scale: 100, tex: 1024, normals: true,  wear: true,  shadows: 4096, ao: 'low',  bloom: false, aa: 'smaa',  clouds: true },
  ultra:  { ratio: 2,    scale: 100, tex: 1024, normals: true,  wear: true,  shadows: 4096, ao: 'high', bloom: true,  aa: 'smaa',  clouds: true },
  cinema: { ratio: 2,    scale: 100, tex: 1024, normals: true,  wear: true,  shadows: 8192, ao: 'high', bloom: true,  aa: 'accum', clouds: true },
};
const COMMON = { hour: 15, exposure: 100, haze: 100, dynamic: true, fps: false };
const isPhone = () => matchMedia('(pointer: coarse)').matches || Math.min(screen.width, screen.height) < 720;
const autoPreset = () => (isPhone() ? 'medium' : 'high');

function restore() {
  try { const s = JSON.parse(localStorage.getItem(KEY)); if (s && s.preset) return s; } catch { /* хранилище закрыто */ }
  return { preset: 'auto' };
}
const saved = restore();
const settings = { ...COMMON, ...PRESETS[saved.preset] || PRESETS[autoPreset()], ...saved };
const store = () => { try { localStorage.setItem(KEY, JSON.stringify(settings)); } catch { /* не сохранится, и ладно */ } };

// ---------- небо и солнце ----------
const sunDir = new THREE.Vector3();
const sky = {
  sunDir: { value: sunDir }, zenith: { value: new THREE.Color() }, horizon: { value: new THREE.Color() },
  sunCol: { value: new THREE.Color() }, clouds: { value: 1 }, disk: { value: 1 },
};
const SKY_VS = 'varying vec3 p; void main(){p=position;gl_Position=projectionMatrix*modelViewMatrix*vec4(position,1.0);}';
const SKY_FS = `varying vec3 p; uniform vec3 sunDir, zenith, horizon, sunCol; uniform float clouds, disk;${mats.NOISE}
float kFbm(vec2 q){float a=0.5,s=0.0; for(int i=0;i<5;i++){s+=a*kNoise(q); q=q*2.03+17.1; a*=0.5;} return s;}
void main(){
  vec3 d=normalize(p); float h=max(d.y,0.0);
  vec3 c=mix(horizon,zenith,pow(h,0.55));
  float s=max(dot(d,sunDir),0.0);
  c+=sunCol*(pow(s,8.0)*0.10+pow(s,180.0)*0.35+disk*smoothstep(0.99965,0.99985,s)*14.0);
  if(clouds>0.0 && d.y>0.02){
    vec2 q=d.xz/(d.y+0.12)*1.35;
    float n=kFbm(q+vec2(3.1,7.7));
    float cov=smoothstep(0.50,0.80,n)*smoothstep(0.02,0.22,d.y)*clouds;
    float lit=clamp(0.55+(n-kFbm(q+vec2(3.1,7.7)+sunDir.xz*0.25))*2.2,0.0,1.0);
    vec3 cc=mix(horizon*0.85,vec3(1.05,1.03,1.0)*(0.35+length(sunCol)*0.38),lit);
    c=mix(c,cc,cov*0.9);
  }
  if(d.y<0.0) c=mix(horizon,horizon*vec3(0.55,0.50,0.43),smoothstep(0.0,-0.12,d.y));
  gl_FragColor=vec4(c,1.0);
  #include <tonemapping_fragment>
  #include <colorspace_fragment>
}`;
const skyMat = () => new THREE.ShaderMaterial({ side: THREE.BackSide, depthWrite: false, fog: false, uniforms: sky, vertexShader: SKY_VS, fragmentShader: SKY_FS });

// приближение ACES для цвета дымки при прямом выводе (там туман не проходит тонирование)
function aces(c, exposure) {
  const e = exposure / 0.6, v = [c.r * e, c.g * e, c.b * e];
  const m = (M, x) => M.map((r) => r[0] * x[0] + r[1] * x[1] + r[2] * x[2]);
  const a = m([[0.59719, 0.35458, 0.04823], [0.076, 0.90834, 0.01566], [0.0284, 0.13383, 0.83777]], v);
  const f = a.map((x) => (x * (x + 0.0245786) - 0.000090537) / (x * (0.983729 * x + 0.432951) + 0.238081));
  const o = m([[1.60475, -0.53108, -0.07367], [-0.10208, 1.10813, -0.00605], [-0.00327, -0.07276, 1.07602]], f);
  return new THREE.Color(...o.map((x) => Math.min(1, Math.max(0, x))));
}

// ---------- накопление кадров в покое: гладкие края и мягкие тени ----------
const SAMPLES = 24;
class AccumPass extends Pass {
  constructor() {
    super();
    this.index = 0;
    this.hist = [0, 1].map(() => new THREE.WebGLRenderTarget(1, 1, { type: THREE.HalfFloatType }));
    this.blend = new FullScreenQuad(new THREE.ShaderMaterial({
      uniforms: { a: { value: null }, b: { value: null }, w: { value: 1 } },
      vertexShader: 'varying vec2 v; void main(){v=uv;gl_Position=vec4(position.xy,0.0,1.0);}',
      fragmentShader: 'varying vec2 v; uniform sampler2D a, b; uniform float w; void main(){gl_FragColor=mix(texture2D(a,v),texture2D(b,v),w);}',
    }));
  }
  setSize(w, h) { this.hist.forEach((t) => t.setSize(w, h)); this.index = 0; }
  render(renderer, writeBuffer, readBuffer) {
    const [prev, next] = this.hist, u = this.blend.material.uniforms;
    u.a.value = prev.texture; u.b.value = readBuffer.texture; u.w.value = 1 / (this.index + 1);
    renderer.setRenderTarget(next); this.blend.render(renderer);
    u.a.value = u.b.value = next.texture; u.w.value = 0;
    renderer.setRenderTarget(this.renderToScreen ? null : writeBuffer); this.blend.render(renderer);
    this.hist.reverse(); this.index++;
  }
}
const halton = (i, b) => { let f = 1, r = 0; while (i > 0) { f /= b; r += f * (i % b); i = Math.floor(i / b); } return r; };

// ---------- движок ----------
function create(host) {
  const { renderer, scene, sun, hemi, camera } = host;
  const aniso = renderer.capabilities.getMaxAnisotropy();
  const maxTex = renderer.capabilities.maxTextureSize;
  let composer = null, ao = null, bloom = null, smaa = null, accum = null, renderPass = null;
  let envRT = null, pmrem = null, texSize = 0, moving = false, slow = 1, lift = 1, lastDraw = 0, fpsT = 0, fpsN = 0;
  const horizonDirect = new THREE.Color(), size = new THREE.Vector2();

  // небо на камере
  const dome = new THREE.Mesh(new THREE.SphereGeometry(300, 48, 24), skyMat());
  dome.renderOrder = -10; dome.frustumCulled = false; scene.add(dome);
  const envScene = new THREE.Scene(); envScene.add(new THREE.Mesh(new THREE.SphereGeometry(100, 48, 24), skyMat()));

  function environment() {
    pmrem = pmrem || new THREE.PMREMGenerator(renderer);
    const disk = sky.disk.value, tone = renderer.toneMapping; sky.disk.value = 0; // солнце уже даёт прямой свет
    renderer.toneMapping = THREE.NoToneMapping;
    // для отражений и заливки небо берётся бледнее: крыш и стен, закрывающих его, в этой карте нет
    const keep = [sky.zenith, sky.horizon].map((u) => u.value.clone());
    for (const u of [sky.zenith, sky.horizon]) { const c = u.value, l = 0.2126 * c.r + 0.7152 * c.g + 0.0722 * c.b; c.lerp(new THREE.Color(l, l, l), 0.55); }
    const rt = pmrem.fromScene(envScene, 0, 1, 500);
    sky.zenith.value.copy(keep[0]); sky.horizon.value.copy(keep[1]);
    sky.disk.value = disk; renderer.toneMapping = tone;
    if (envRT) envRT.dispose(); envRT = rt; scene.environment = rt.texture;
  }

  function daylight() {
    const t = (settings.hour - 6) / 14, a = Math.PI * t, up = Math.max(0.035, Math.sin(a));
    sunDir.set(Math.cos(a) * 0.75, up * 0.82 + 0.02, Math.sin(a) * 0.62 + 0.05).normalize();
    const day = THREE.MathUtils.smoothstep(up, 0.02, 0.55);
    const c = (lo, hi) => new THREE.Color(lo).lerp(new THREE.Color(hi), day);
    sky.zenith.value.copy(c(0x2a3d66, 0x3f7fc4));
    sky.horizon.value.copy(c(0xd99a6c, 0xbfd3e4));
    sky.sunCol.value.copy(c(0xff8a3c, 0xfff1dc));
    sun.color.copy(sky.sunCol.value); sun.intensity = 1.8 + 1.4 * day;
    hemi.color.copy(c(0x8c8fb0, 0xd4e6f8)); hemi.groundColor.set(0x8d7c62); hemi.intensity = 0.75 - 0.25 * day;
    lift = 1 + 0.45 * (1 - day);                                   // утром и вечером глаз «открывается»
    fog();
  }

  function fog() {
    renderer.toneMappingExposure = 0.88 * lift * settings.exposure / 100;
    horizonDirect.copy(aces(sky.horizon.value, renderer.toneMappingExposure));
    const k = 100 / Math.max(10, settings.haze);
    host.fog(4200 * k, 21000 * k);
  }

  function disposePipeline() {
    if (!composer) return;
    for (const p of composer.passes) p.dispose?.();
    if (ao) { ao.beautyRenderTarget?.dispose(); }
    composer.renderTarget1.dispose(); composer.renderTarget2.dispose();
    composer = ao = bloom = smaa = accum = renderPass = null;
  }

  function pipeline() {
    disposePipeline();
    const s = settings;
    if (s.ao === 'off' && !s.bloom && s.aa === 'msaa') return;
    const rt = new THREE.WebGLRenderTarget(1, 1, { type: THREE.HalfFloatType, samples: s.ao === 'off' ? 4 : 0 });
    composer = new EffectComposer(renderer, rt);
    if (s.ao !== 'off') {
      ao = new N8AOPass(scene, camera(), 2, 2);
      Object.assign(ao.configuration, { screenSpaceRadius: true, aoRadius: s.ao === 'high' ? 40 : 28, distanceFalloff: 0.25, intensity: 2.4, gammaCorrection: false, color: new THREE.Color(0x0a0d12) });
      ao.setQualityMode(s.ao === 'high' ? 'High' : 'Medium');
      composer.addPass(ao);
    } else { renderPass = new RenderPass(scene, camera()); composer.addPass(renderPass); }
    if (s.bloom) { bloom = new UnrealBloomPass(new THREE.Vector2(2, 2), 0.22, 0.45, 2.2); composer.addPass(bloom); }
    composer.addPass(new OutputPass());
    if (s.aa !== 'msaa') { smaa = new SMAAPass(2, 2); composer.addPass(smaa); }
    if (s.aa === 'accum') { accum = new AccumPass(); composer.addPass(accum); }
  }

  function resize() {
    const dpr = Math.min(window.devicePixelRatio || 1, settings.ratio);
    let r = dpr * settings.scale / 100 * (moving && settings.dynamic ? slow : 1);
    // не даём видеопамяти кончиться на больших экранах
    const px = innerWidth * innerHeight, limit = settings.aa === 'accum' ? 9e6 : 7e6;
    if (px * r * r > limit) r = Math.sqrt(limit / px);
    renderer.setPixelRatio(r); renderer.setSize(innerWidth, innerHeight, false);
    if (composer) { composer.setPixelRatio(r); composer.setSize(innerWidth, innerHeight); }
  }

  async function textures() {
    if (texSize === settings.tex) return;
    texSize = settings.tex;
    if (await mats.loadTextures(Math.min(settings.tex, maxTex), Math.min(16, aniso))) { host.texturesReady(); }
  }

  function shadows() {
    const n = Math.min(settings.shadows, maxTex);
    sun.castShadow = n > 0;
    if (n && sun.shadow.mapSize.x !== n) { sun.shadow.mapSize.set(n, n); sun.shadow.map?.dispose(); sun.shadow.map = null; }
    host.invalidate(true);
  }

  function apply(changed) {
    const all = !changed;
    mats.uniforms.texOn.value = 1; mats.uniforms.nrmOn.value = settings.normals ? 1 : 0; mats.uniforms.wear.value = settings.wear ? 1 : 0;
    sky.clouds.value = settings.clouds ? 1 : 0;
    if (all || changed === 'hour') { daylight(); environment(); }
    else fog();
    if (changed === 'clouds') environment();
    if (all || changed === 'tex') textures();
    if (all || ['ao', 'bloom', 'aa'].includes(changed)) pipeline();
    shadows(); resize(); meter();
  }

  function meter() {
    let e = document.getElementById('fps');
    if (!settings.fps) { e?.remove(); return; }
    if (!e) { e = document.createElement('div'); e.id = 'fps'; e.textContent = '…'; document.body.append(e); }
  }

  const jitterDir = new THREE.Vector3();
  function render(cam, ortho) {
    const now = performance.now();
    dome.position.copy(cam.position); dome.visible = !ortho;
    const post = composer && !ortho;
    renderer.info.autoReset = false; renderer.info.reset();           // счёт за весь кадр, а не за последний проход
    scene.fog.color.copy(post ? sky.horizon.value : horizonDirect);
    scene.background = ortho ? horizonDirect : null;
    if (post) {
      if (ao) ao.camera = cam; if (renderPass) renderPass.camera = cam;
      if (accum && accum.index > 0) {
        const i = accum.index;
        renderer.getDrawingBufferSize(size);
        cam.setViewOffset(size.x, size.y, halton(i, 2) - 0.5, halton(i, 3) - 0.5, size.x, size.y);
      }
      composer.render();
      if (cam.view) cam.clearViewOffset();
    } else renderer.render(scene, cam);
    if (settings.fps) {
      fpsN++; if (now - fpsT > 500) { const e = document.getElementById('fps'); const i = renderer.info.render; if (e) e.textContent = `${Math.round(fpsN * 1000 / (now - fpsT))} кадр/с · вызовов ${i.calls} · ${(i.triangles / 1e6).toFixed(2)} млн △`; fpsT = now; fpsN = 0; }
    }
  }

  // вызывается перед кадром: moved — сцена изменилась
  function frame(moved, now) {
    if (moved) {
      if (accum) accum.index = 0;
      if (lastDraw && now - lastDraw < 250) {
        const ms = now - lastDraw;
        if (ms > 36 && slow > 0.55) slow = Math.max(0.55, slow - 0.05); else if (ms < 19 && slow < 1) slow = Math.min(1, slow + 0.02);
      }
      lastDraw = now;
      if (!moving && settings.dynamic && slow < 0.95) { moving = true; resize(); }
      return false;
    }
    if (moving) { moving = false; resize(); return true; }          // остановились — резкий кадр
    if (accum && accum.index < SAMPLES) {
      // солнце чуть смещается от кадра к кадру — тени получают мягкий край
      const i = accum.index;
      jitterDir.copy(sunDir); jitterDir.x += (halton(i + 1, 5) - 0.5) * 0.012; jitterDir.z += (halton(i + 1, 7) - 0.5) * 0.012;
      host.jitterSun(jitterDir.normalize());
      return true;
    }
    return false;
  }

  return { settings, apply, render, frame, resize, sunDir, textures };
}

// ---------- панель настроек ----------
const UI = [
  ['h', 'Качество'],
  ['preset', 'Набор', [['auto', 'Авто'], ['low', 'Низкое'], ['medium', 'Среднее'], ['high', 'Высокое'], ['ultra', 'Ультра'], ['cinema', 'Кино'], ['custom', 'Своё']]],
  ['range', 'scale', 'Масштаб рендера', 50, 150, 5, (v) => v + '%'],
  ['dynamic', 'Снижать разрешение при движении'],
  ['h', 'Текстуры'],
  ['tex', 'Размер текстур', [[512, '512 px'], [1024, '1024 px']]],
  ['normals', 'Рельеф поверхностей'],
  ['wear', 'Подтёки, пятна, грязь'],
  ['h', 'Свет и эффекты'],
  ['shadows', 'Тени', [[0, 'Выключены'], [1024, '1024'], [2048, '2048'], [4096, '4096'], [8192, '8192']]],
  ['ao', 'Затенение в углах', [['off', 'Нет'], ['low', 'Обычное'], ['high', 'Сильное']]],
  ['aa', 'Сглаживание', [['msaa', 'MSAA'], ['smaa', 'SMAA'], ['accum', 'Накопление']]],
  ['bloom', 'Свечение'],
  ['clouds', 'Облака'],
  ['range', 'hour', 'Время суток', 6.5, 19.5, 0.25, (v) => `${Math.floor(v)}:${String(Math.round(v % 1 * 60)).padStart(2, '0')}`],
  ['range', 'exposure', 'Яркость', 60, 160, 5, (v) => v + '%'],
  ['range', 'haze', 'Дымка', 10, 400, 10, (v) => v + '%'],
  ['fps', 'Счётчик кадров'],
];

function panel(box, engine) {
  const sync = [];
  const change = (key, value) => {
    if (key === 'preset') {
      settings.preset = value;
      if (value !== 'custom') Object.assign(settings, PRESETS[value === 'auto' ? autoPreset() : value]);
      store(); sync.forEach((f) => f()); engine.apply(); return;
    }
    settings[key] = value;
    if (key in PRESETS.high) settings.preset = 'custom';
    store(); sync.forEach((f) => f()); engine.apply(key);
  };
  for (const row of UI) {
    if (row[0] === 'h') { const h = document.createElement('h3'); h.textContent = row[1]; box.append(h); continue; }
    const l = document.createElement('label'); l.className = 'k';
    const text = document.createElement('span');
    let input;
    if (row[0] === 'range') {
      const [, key, name, min, max, step, fmt] = row;
      l.classList.add('r'); input = document.createElement('input'); Object.assign(input, { type: 'range', min, max, step, id: 'g_' + key });
      input.oninput = () => { text.textContent = `${name}: ${fmt(+input.value)}`; };
      input.onchange = () => change(key, +input.value);
      sync.push(() => { input.value = settings[key]; text.textContent = `${name}: ${fmt(settings[key])}`; });
      l.append(text, input);
    } else if (Array.isArray(row[2])) {
      const [key, name, opts] = row;
      input = document.createElement('select'); input.id = 'g_' + key;
      for (const [v, t] of opts) input.add(new Option(t, v));
      input.onchange = () => change(key, typeof opts[0][0] === 'number' ? +input.value : input.value);
      sync.push(() => { input.value = String(settings[key]); });
      text.textContent = name; l.classList.add('s'); l.append(text, input);
    } else {
      const [key, name] = row;
      input = document.createElement('input'); input.type = 'checkbox'; input.id = 'g_' + key;
      input.onchange = () => change(key, input.checked);
      sync.push(() => { input.checked = !!settings[key]; });
      text.textContent = name; l.append(input, text);
    }
    box.append(l);
  }
  sync.forEach((f) => f());
}

window.THREE = THREE;
window.OrbitControls = OrbitControls;
window.GFX = { create, panel, settings, ...mats };
