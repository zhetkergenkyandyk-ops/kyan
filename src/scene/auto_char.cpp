#include "auto_char.h"
#include "commands.h"
#include "humanoid.h"
#include "../autoanim/autoanim3d.hpp"
#include "../core/util.h"
#include "../gfx/res.h"
#include "../render/model.h"
#include "../render/vzm.h"
#include <meshoptimizer/meshoptimizer.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <future>
#include <map>
#include <memory>
#include <set>

namespace autochar {
namespace {
#include "../autoanim/gen_brain.inc"

const aa::Brain& brain() {
  static aa::Brain* b = [] { auto* p = new aa::Brain(); p->loadMemory(kBrain, sizeof kBrain); return p; }();
  return *b;
}

struct Part { GpuMesh* mesh = nullptr; int mat = -1; uint32_t lod[2][2] = {}; };   // lod — (первый индекс, число) упрощённых вариантов в том же буфере
// Общая поза: одна фаза одного шага на всех похожих. Считается раз за кадр, если на неё кто-то смотрит
struct Loop { aa::Animator3 anim; std::vector<mat4> bones, prev; uint64_t tick = 0; double last = -1; uint32_t off = 0; };
struct Rig {
  aa::Character3 ch;
  std::vector<Part> parts; std::vector<Material> mats; std::shared_ptr<Model> model;   // model держит текстуры
  GLuint atlas = 0;                 // картинка героя из рисунка
  float srcSize = 1, height = 1;    // наибольший размер исходной модели (м) и рост в единицах скелета
  float walkV = .5f, runV = 1.1f;   // своя скорость шага и бега (ростов скелета в секунду) при темпе 1
  AABB box;                         // в единицах скелета
  bool fitHeight = false;           // нет «родного» размера (картинка, манекен) — 1.7 м
  bool hasUV = false;               // есть развёртка: своя текстура ложится по ней
  std::map<uint32_t, std::unique_ptr<Loop>> loops; double swept = 0;   // общие позы толпы: (действие, темп, фаза)
  ~Rig() { for (auto& p : parts) meshes::release(p.mesh); if (atlas) gpu::freeTex(atlas); }
};
struct Source { aa::Mesh3 mesh; std::vector<Vertex> verts; std::vector<std::pair<int, std::pair<size_t, size_t>>> parts; };   // материал → диапазон индексов

void addPrim(Source& s, const std::vector<Vertex>& V, const std::vector<uint32_t>& I, int mat, const std::function<void(const Vertex&, vec3&, vec3&)>& place, bool mirrored = false) {
  int base = (int)s.verts.size(); size_t first = s.mesh.tris.size();
  for (const Vertex& v : V) {
    vec3 p, n; place(v, p, n); float l = length(n); n = l > 1e-8f ? n / l : vec3(0, 1, 0);
    s.mesh.pos.push_back({p.x, p.y, p.z}); s.mesh.normal.push_back({n.x, n.y, n.z}); s.mesh.uv.push_back({v.u, v.v}); s.verts.push_back(v);
  }
  for (size_t t = 0; t + 2 < I.size(); t += 3) {
    int a = base + (int)I[t], b = base + (int)I[t + 1], c = base + (int)I[t + 2];
    if (mirrored) std::swap(b, c);   // зеркальная часть: обход треугольников меняется на обратный
    s.mesh.tris.push_back(a); s.mesh.tris.push_back(b); s.mesh.tris.push_back(c);
  }
  s.parts.push_back({mat, {first, s.mesh.tris.size()}});
}

bool mirrors(const mat4& M) { const float* m = M.m; return m[0] * (m[5] * m[10] - m[6] * m[9]) - m[4] * (m[1] * m[10] - m[2] * m[9]) + m[8] * (m[1] * m[6] - m[2] * m[5]) < 0; }
bool fromModel(Source& s, Model& M) {
  for (size_t ni = 0; ni < M.nodes.size(); ni++) {
    const MNode& nd = M.nodes[ni]; if (nd.mesh < 0 || nd.mesh >= (int)M.meshPrims.size()) continue;
    int sk = nd.skin >= 0 && nd.skin < (int)M.skins.size() ? nd.skin : -1;
    std::vector<mat4> bones; if (sk >= 0) { const Skin& K = M.skins[sk]; for (size_t j = 0; j < K.joints.size(); j++) bones.push_back(M.restGlobal[K.joints[j]] * K.ibm[j]); }
    for (int pi : M.meshPrims[nd.mesh]) {
      const Prim& P = M.prims[pi];
      addPrim(s, P.cpuVerts, P.cpuIdx, P.mat, [&](const Vertex& v, vec3& p, vec3& n) {
        vec3 q(v.px, v.py, v.pz), m(v.nx, v.ny, v.nz);
        if (sk >= 0 && P.skinned) {   // скелетная модель: берётся поза покоя, старый скелет дальше не нужен
          p = vec3(); n = vec3(); for (int k = 0; k < 4; k++) if (v.w[k] && v.j[k] < bones.size()) { float w = v.w[k] / 255.f; p = p + xformPoint(bones[v.j[k]], q) * w; n = n + xformDir(bones[v.j[k]], m) * w; }
        } else { p = xformPoint(M.restGlobal[ni], q); n = xformDir(M.restGlobal[ni], m); }
      }, sk < 0 && mirrors(M.restGlobal[ni]));
    }
  }
  return s.mesh.tris.size() >= 3;
}

bool isImage(const std::string& p) { std::string e = fs::ext(p); return e == ".png" || e == ".jpg" || e == ".jpeg" || e == ".bmp" || e == ".tga" || e == ".webp"; }

// Своя скорость шага: по ней темп анимации подгоняется под настоящую скорость, чтобы ноги не скользили
float measure(const aa::Character3& ch, aa::Act act, float fallback) {
  aa::Animator3 a; a.inPlace = true; a.attach(&ch); aa::Step st; st.base = act; a.drive(st);
  float sum = 0; int n = 0; for (int i = 0; i < 180; i++) { a.update(1 / 60.f); if (i >= 60) sum += a.gaitSpeed(), n++; }
  float v = n ? sum / n : 0; return v > .08f && std::isfinite(v) ? v : fallback;
}

// ---- построение скелета: в отдельном потоке, чтобы игра не замирала ----
struct Job {
  std::shared_ptr<Rig> rig = std::make_shared<Rig>(); Source src; aa::Image image; std::string label;
  bool mannequin = false; int force = -1; double t0 = nowSec(); std::vector<std::pair<MeshData, Part>> meshes; aa::Image atlas; bool ok = false;
  std::future<void> work;
};
struct Entry { std::shared_ptr<Rig> rig; std::shared_ptr<Job> job; bool done = false; };   // done без rig — не получилось
std::map<std::string, Entry>& s_rigs = *new std::map<std::string, Entry>();   // при выходе не разрушается (видеокарта уже закрыта)

// то, что требует видеокарты и файлов движка (основной поток)
bool prepare(Job& j, const std::string& file) {
  if (!brain().ready()) return false;
  if (!file.empty() && isImage(file)) {   // плоский рисунок → объёмный герой
    std::vector<uint8_t> bytes; if (!fs::readBytes(project::abs(file), bytes)) { logw("Авто-персонаж: нет файла %s", file.c_str()); return false; }
    int w = 0, h = 0; uint8_t* px = vzm::decodeImage(bytes.data(), bytes.size(), &w, &h); if (!px) { logw("Авто-персонаж: не читается картинка %s", file.c_str()); return false; }
    if (w > 4096 || h > 4096) { free(px); logw("Авто-персонаж: картинка %s больше 4096 точек — уменьшите", file.c_str()); return false; }
    j.image = aa::Image{w, h, std::vector<uint8_t>(px, px + (size_t)w * h * 4)}; free(px);
    j.rig->fitHeight = true;
  } else if (!file.empty()) {
    j.rig->model = loadModel(project::abs(file), true, true);
    if (!j.rig->model || !fromModel(j.src, *j.rig->model)) { logw("Авто-персонаж: модель %s не читается", file.c_str()); return false; }
    j.rig->mats = j.rig->model->mats;
  } else {   // встроенный манекен
    MeshData m = humanoid::mesh(humanoid::Style());
    addPrim(j.src, m.v, m.i, -1, [](const Vertex& v, vec3& p, vec3& n) { p = {v.px, v.py, v.pz}; n = {v.nx, v.ny, v.nz}; });
    j.rig->fitHeight = true; j.mannequin = true; if (j.force < 0) j.force = aa::Humanoid;
  }
  return true;
}

// манекен: суставы и веса известны точно — нейросеть не нужна
aa::Character3 mannequin(const Source& src) {
  // кости humanoid → кости AutoAnim (там «_1» — правая сторона); кисти и стопы едут с предплечьем и голенью
  static const int BONE[humanoid::NB] = {0, 1, 1, 2, 5, 6, 6, 3, 4, 4, 9, 10, 10, 7, 8, 8};
  const vec3* J = humanoid::restJoints();
  auto at = [&](int i) { return aa::V3{-J[i].x, J[i].y, -J[i].z}; };   // манекен смотрит в −Z, AutoAnim — в +Z
  std::vector<aa::V3> joints = {at(0), {0, 1.47f, 0}, {0, 1.68f, 0}, at(8), at(9), at(5), at(6), at(14), at(15), at(11), at(12), at(7), at(4), at(13), at(10)};
  joints.push_back(at(15) + aa::V3{0, -.05f, .13f}); joints.push_back(at(12) + aa::V3{0, -.05f, .13f});
  aa::Mesh3 m = src.mesh; for (auto& p : m.pos) p = {-p.x, p.y, -p.z}; for (auto& v : m.normal) v = {-v.x, v.y, -v.z};
  std::vector<aa::Skin3> skin(m.pos.size(), aa::Skin3{{0, 0, 0, 0}, {0, 0, 0, 0}});
  for (size_t i = 0; i < skin.size() && i < src.verts.size(); i++) {
    const Vertex& v = src.verts[i]; aa::Skin3& k = skin[i];
    for (int e = 0; e < 4; e++) if (v.w[e] && v.j[e] < humanoid::NB) { int b = BONE[v.j[e]], s = 0; while (s < 3 && k.weight[s] > 0 && k.bone[s] != b) s++; k.bone[s] = b; k.weight[s] += v.w[e] / 255.f; }
  }
  return aa::Character3::fromRig(std::move(m), std::move(joints), std::move(skin));
}

// расчёт (отдельный поток): тип, кости, веса, скорости шага
void compute(Job& j) {
  Rig* rig = j.rig.get(); Source& src = j.src;
  if (src.verts.empty()) rig->ch = aa::Character3::fromImage(j.image, brain(), j.atlas, j.force);
  else if (j.mannequin && j.force == aa::Humanoid) rig->ch = mannequin(src);
  else {
    vec3 lo(1e9f, 1e9f, 1e9f), hi(-1e9f, -1e9f, -1e9f); for (auto& p : src.mesh.pos) { lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)}; hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)}; }
    rig->srcSize = std::max({hi.x - lo.x, hi.y - lo.y, hi.z - lo.z, 1e-6f});
    rig->ch = aa::Character3::fromMesh(src.mesh, brain(), j.force);   // порядок вершин сохраняется
  }
  aa::Character3& ch = rig->ch;
  if (!ch.ok() || ch.mesh.pos.empty() || (!src.verts.empty() && ch.mesh.pos.size() != src.verts.size())) return;
  if (ch.joints.size() > 255) ch.detail(255);   // номера костей в вершине — по байту
  if (ch.joints.size() > 255) return;

  // вершины для видеокарты: позы покоя + номера и веса костей
  size_t nv = ch.mesh.pos.size();
  std::vector<Vertex> V(nv);
  for (size_t i = 0; i < nv; i++) {
    Vertex& v = V[i]; if (i < src.verts.size()) v = src.verts[i];
    aa::V3 p = ch.mesh.pos[i], n = ch.mesh.normal[i]; v.px = p.x; v.py = p.y; v.pz = p.z; v.nx = n.x; v.ny = n.y; v.nz = n.z;
    v.u = ch.mesh.uv[i].x; v.v = ch.mesh.uv[i].y; rig->box.add({p.x, p.y, p.z});
    if (v.u != ch.mesh.uv[0].x || v.v != ch.mesh.uv[0].y) rig->hasUV = true;
    const aa::Skin3& k = ch.skin[i]; int acc = 0;
    for (int e = 0; e < 4; e++) { v.j[e] = (uint8_t)k.bone[e]; int q = e == 0 ? 0 : (int)std::lround(std::max(k.weight[e], 0.f) * 255); q = std::min(q, 255 - acc); v.w[e] = (uint8_t)q; acc += q; }
    v.w[0] = (uint8_t)(255 - acc);
  }
  if (src.parts.empty()) src.parts.push_back({-1, {0, ch.mesh.tris.size()}});
  for (auto& part : src.parts) {   // у каждой части свой кусок вершин и индексов
    MeshData d; std::vector<int> remap(nv, -1);
    for (size_t t = part.second.first; t < part.second.second; t++) { int i = ch.mesh.tris[t]; if (remap[i] < 0) { remap[i] = (int)d.v.size(); d.v.push_back(V[i]); d.box.add({V[i].px, V[i].py, V[i].pz}); } d.i.push_back((uint32_t)remap[i]); }
    if (d.i.empty()) continue; Part p; p.mat = part.first; const size_t base = d.i.size(); p.lod[0][0] = (uint32_t)base;   // [0][0] при отсутствии вариантов — конец основной сетки
    if (base > 1500) { std::vector<uint32_t> out(base); size_t was = base; const float share[2] = {.35f, .1f}, err[2] = {.004f, .015f};   // дальние варианты: ошибка — доли точки на том размере, где включаются
      for (int l = 0; l < 2; l++) { float e = 0; const size_t k = meshopt_simplify(out.data(), d.i.data(), base, &d.v[0].px, d.v.size(), sizeof(Vertex), (size_t)(base / 3 * share[l]) * 3, err[l], 0, &e); if (!k || k > was * .8f) break; p.lod[l][0] = (uint32_t)d.i.size(); p.lod[l][1] = (uint32_t)k; d.i.insert(d.i.end(), out.begin(), out.begin() + k); was = k; } }
    j.meshes.push_back({std::move(d), p});
  }
  // выборка вершин для поиска опоры: равномерно и по самым нижним точкам каждой кости
  {
    size_t step = std::max<size_t>(1, nv / 1500); for (size_t i = 0; i < nv; i += step) ch.probe.push_back((int)i);
    std::map<int, std::vector<std::pair<float, int>>> low; for (size_t i = 0; i < nv; i++) low[ch.skin[i].bone[0]].push_back({ch.mesh.pos[i].y, (int)i});
    for (auto& b : low) { size_t k = std::min<size_t>(8, b.second.size()); std::partial_sort(b.second.begin(), b.second.begin() + k, b.second.end()); for (size_t i = 0; i < k; i++) ch.probe.push_back(b.second[i].second); }
  }
  rig->height = std::max(rig->box.hi.y - rig->box.lo.y, .05f);
  rig->walkV = measure(ch, aa::Walk, .5f); rig->runV = std::max(measure(ch, aa::Run, 1.1f), rig->walkV * 1.5f);
  j.ok = true;
}

// готовое — на видеокарту (основной поток)
void finish(Entry& e) {
  Job& j = *e.job; j.work.get(); e.done = true;
  if (j.ok) {
    Rig& r = *j.rig; if (!j.atlas.rgba.empty()) { r.atlas = texFromRGBA(j.atlas.rgba.data(), j.atlas.w, j.atlas.h, true); r.hasUV = true; }
    for (auto& m : j.meshes) { Part p = m.second; p.mesh = meshes::upload(m.first, false); if (p.lod[0][1]) { p.mesh->count = p.lod[0][0]; p.mesh->idx.resize(p.mesh->count); } r.parts.push_back(p); }
    logf("Авто-персонаж %s: %s (%.0f%%), %zu вершин, %zu костей, %.0f мс", j.label.c_str(), aa::kindName(r.ch.kind), r.ch.prob[r.ch.kind] * 100, r.ch.mesh.pos.size(), r.ch.joints.size(), (nowSec() - j.t0) * 1000);
    e.rig = j.rig;
  } else logw("Авто-персонаж %s: не получилось поставить кости", j.label.c_str());
  e.job.reset();
}

Entry& request(const std::string& key, const std::string& file, int kind, const std::string& label) {
  auto it = s_rigs.find(key);
  if (it == s_rigs.end()) {
    it = s_rigs.emplace(key, Entry()).first; Entry& e = it->second;
    auto j = std::make_shared<Job>(); j->label = label; j->force = kind - 1;
    if (!prepare(*j, file)) { e.done = true; return e; }
    Job* raw = j.get(); e.job = j; j->work = std::async(std::launch::async, [raw] { compute(*raw); });   // ждём его и в clear(): future не отпустит поток раньше времени
  }
  Entry& e = it->second;
  if (!e.done && e.job && e.job->work.wait_for(std::chrono::seconds(0)) == std::future_status::ready) finish(e);
  return e;
}

struct Instance {
  std::string key; std::shared_ptr<Rig> rig; aa::Animator3 anim;
  double last = -1; bool init = false, moving = false, running = false, inAir = false, faceSet = false;
  vec3 lastPos, vel; float yaw = 0, lastNodeYaw = 0, airT = 0, calm = 0, minVy = 0, landT = 0; vec3 look;
  std::vector<mat4> prevBones; mat4 prevM; bool drawn = false, shared = false; aa::Step step;   // drawn — был в прошлом кадре; shared — берёт общую позу; step — что делает
  // свойства узла и материалы частей, прочитанные один раз: заново — когда узел изменился (и дважды в секунду: файл могли переписать)
  struct Look { uint32_t ver = ~0u, tex = 0; double at = -1; float height = 0, speed = 1, turn = 0; bool brain = true, face = true, shadow = true; std::vector<rnd::Material> mats; } look_;
  // текстовые команды
  std::string pending, text;        // say(): новая и выполняемая
  float textT = 0; bool textOnce = false, playing = false;
  // анимации по частям тела: свои, проигрываемая и постоянная поза из pose()
  std::map<std::string, std::shared_ptr<const poses::Anim>> own;
  std::shared_ptr<const poses::Anim> clip; std::string clipName; float clipT = 0; int clipLeft = 1;
  poses::Pose poseWant, poseNow;
  std::string walkText, walkGesture;   // что делать руками и ногами на ходу
  float lockT = 0, lockYaw = 0, unit = 1;
  std::string actionSrc, actionPhrase, actionClip;   // свойство «Действие», разобранное словарём
  AABB world;
};
std::map<std::string, std::shared_ptr<const poses::Anim>>& shared() { static auto& m = *new std::map<std::string, std::shared_ptr<const poses::Anim>>(); return m; }
Instance& of(Node* n) { if (!n->actor) n->actor = std::make_shared<Instance>(); return *(Instance*)n->actor.get(); }

AABB boxIn(const AABB& b, const mat4& M) { AABB r; for (int i = 0; i < 8; i++) r.add(xformPoint(M, {i & 1 ? b.hi.x : b.lo.x, i & 2 ? b.hi.y : b.lo.y, i & 4 ? b.hi.z : b.lo.z})); return r; }
float wrapA(float a) { return std::remainder(a, 2 * PI); }

// Разбор фразы отдельно от проигрывателя: что в ней за действие (чтобы знать, можно ли совместить с ходьбой)
aa::Act armsOf(const std::string& text) {
  static aa::Animator parser; auto steps = parser.parse(text); if (steps.empty()) return aa::ActCount;
  aa::Act a = steps[0].over != aa::ActCount ? steps[0].over : steps[0].base;
  bool arms = a == aa::Wave || a == aa::Slash || a == aa::Punch || a == aa::Block || a == aa::Cheer || a == aa::Throw || a == aa::Cast;
  return arms ? a : aa::ActCount;
}
bool lasting(aa::Act a) { return a == aa::Die || a == aa::Sit || a == aa::Sleep || a == aa::Crouch; }

// Запустить фразу. once — команда say(): после неё персонаж возвращается к обычной жизни
bool startText(Instance& I, const std::string& text, bool once) {
  if (!I.anim.describe(text, true)) return false;
  I.text = text; I.textOnce = once; I.textT = 0; I.playing = true;
  return true;
}
void stopText(Instance& I) { I.text.clear(); I.textOnce = false; I.playing = false; }
void drive(Instance& I, const aa::Step& s) { I.step = s; I.anim.drive(s); I.playing = false; }
// «крадётся», «грустно», «машет рукой» на ходу: что из фразы можно совместить с шагом
void walkStyle(const std::string& phrase, aa::Step& s) {
  static aa::Animator parser; auto steps = parser.parse(phrase); if (steps.empty()) return;
  for (const aa::Step& t : steps) {
    aa::Act b = t.base, o = t.over;
    if (b == aa::Sneak || b == aa::Crawl || b == aa::Swim || b == aa::Fly || b == aa::Push) s.base = b;
    if (o != aa::ActCount) s.over = o; else if (b == aa::Wave || b == aa::Slash || b == aa::Punch || b == aa::Block || b == aa::Cheer || b == aa::Throw || b == aa::Cast) s.over = b;
    s.style.droop = t.style.droop; s.style.bounce = t.style.bounce; s.style.sway = t.style.sway; s.style.limp = t.style.limp;
  }
}
// своя анимация и постоянная поза — поверх того, что построил AutoAnim
void advance(Instance& I, float dt) {
  if (I.clip) {
    I.clipT += dt; float len = std::max(I.clip->length, .05f);
    if (!I.clip->loop && I.clipT >= len) { if (--I.clipLeft > 0) I.clipT = 0; else { I.clip = nullptr; I.clipName.clear(); } }
  }
  float k = 1 - std::exp(-dt * 12.f);
  for (auto& v : I.poseNow) {   // чего в новой позе нет — плавно отпускаем
    const poses::Value* to = nullptr; for (auto& w : I.poseWant) if (w.ch == v.ch && w.joint == v.joint) to = &w;
    if (to) v.v += (to->v - v.v) * k, v.w += (1 - v.w) * k; else v.w *= 1 - k;
  }
  for (auto& w : I.poseWant) { bool have = false; for (auto& v : I.poseNow) if (w.ch == v.ch && w.joint == v.joint) have = true; if (!have) I.poseNow.push_back({w.ch, w.v, k, w.joint}); }
  I.poseNow.erase(std::remove_if(I.poseNow.begin(), I.poseNow.end(), [](const poses::Value& v) { return v.w < .01f; }), I.poseNow.end());
}

std::shared_ptr<const poses::Anim> findAnim(Instance& I, const std::string& name) {
  auto it = I.own.find(name); if (it != I.own.end()) return it->second;
  auto s = shared().find(name); if (s != shared().end()) return s->second;
  return poses::builtin(name);
}
// свойство «Действие»: понимает те же слова, что say(). Возвращает фразу для AutoAnim; жест запускает сам (по кругу)
std::string standAction(Instance& I, Node* n) {
  std::string src = n->s("action");
  if (src != I.actionSrc) {
    std::vector<std::string> own; for (auto& e : I.own) own.push_back(e.first); for (auto& e : shared()) own.push_back(e.first);
    if (!I.actionClip.empty() && I.clipName == I.actionClip) { I.clip = nullptr; I.clipName.clear(); }
    I.actionSrc = src; I.actionPhrase = src; I.actionClip.clear();
    if (!src.empty()) { cmds::Result r = cmds::parse(src, own); if (!r.list.empty()) {
      const cmds::Cmd& c = r.list[0];
      if (c.type == cmds::Gesture) I.actionClip = c.phrase, I.actionPhrase.clear();
      else if (c.type == cmds::Pose) I.actionPhrase = c.phrase;
      else if (c.type == cmds::Move && c.overlayPose) I.actionPhrase = c.overlay;
    } }
  }
  if (!I.actionClip.empty() && !I.clip && !I.textOnce && !I.moving && !I.inAir) if (auto a = findAnim(I, I.actionClip)) { I.clip = a; I.clipName = I.actionClip; I.clipT = 0; I.clipLeft = 1; }
  return I.actionPhrase;
}

// Решить, что делать, по тому, как движется объект
void think(Instance& I, Node* n, float dt, float hs, float vy, float unit) {
  Rig& r = *I.rig; aa::Animator3& A = I.anim;
  float h = hs / unit, k = std::min(unit, 1.5f);           // скорость в «ростах скелета» в секунду
  if (!I.moving && hs > .2f * k + .03f) I.moving = true; else if (I.moving && hs < .08f * k + .01f) I.moving = false;
  // в воздухе: заметная вертикальная скорость дольше мгновения (ступеньки и склоны прыжком не считаются);
  // приземление — после падения скорость пропала; наверху прыжка она тоже мала, поэтому просто так ждём дольше
  bool fast = std::fabs(vy) > clampf(.7f * hs, 1.1f, 2.2f);
  if (!I.inAir) { I.airT = fast ? I.airT + dt : 0; if (I.airT > .06f) { I.inAir = true; I.calm = 0; I.minVy = 0; } }
  else {
    I.minVy = std::min(I.minVy, vy); I.calm = std::fabs(vy) < .7f ? I.calm + dt : 0;
    if ((I.minVy < -1.2f && std::fabs(vy) < .7f) || I.calm > .35f) { I.inAir = false; I.airT = 0; I.landT = .16f; }
  }

  if (I.landT > 0) I.landT -= dt;
  std::string say = I.pending, stand = standAction(I, n); I.pending.clear();
  if (!say.empty() && !startText(I, say, true)) logw("Авто-персонаж %s: не понял «%s»", n->name.c_str(), say.c_str());
  if (I.textOnce) {   // команда say() закончилась?
    I.textT += dt;
    if ((I.playing && I.textT > .4f && A.acting() == aa::Idle) || (I.textT > 6.f && !lasting(A.acting()))) stopText(I);
  } else if (!I.text.empty() && I.text != stand) stopText(I);

  A.noLift = false; A.holdU = -1;
  aa::Step s;
  if (I.inAir) {
    s.base = r.ch.kind == aa::Winged ? aa::Fly : aa::Jump; A.noLift = true; if (s.base == aa::Jump) A.holdU = .5f;
    drive(I, s);
  } else if (I.moving) {
    float border = r.walkV * 1.9f; if (!I.running && h > border * 1.1f) I.running = true; else if (I.running && h < border * .85f) I.running = false;
    s.base = I.running ? aa::Run : aa::Walk;
    s.style.speed = clampf(h / (I.running ? r.runV : r.walkV), .45f, 2.4f);
    s.style.amp = I.running ? 1.f : clampf(.65f + .35f * h / r.walkV, .65f, 1.1f);
    if (I.textOnce) { aa::Act o = armsOf(I.text); if (o != aa::ActCount) s.over = o; else stopText(I); }   // на ходу получаются только жесты руками
    else if (!stand.empty()) stopText(I);
    if (!I.walkText.empty()) walkStyle(I.walkText, s);
    drive(I, s);
  } else if (I.landT > 0) {
    s.base = aa::Jump; A.holdU = .9f; A.noLift = true; drive(I, s);
  } else if (I.clip) {   // идёт своя анимация: основа — спокойная стойка
    if (I.textOnce) stopText(I);
    drive(I, s);
  } else {
    if (I.textOnce && !I.playing) startText(I, I.text, true);
    if (I.textOnce) return;
    if (!stand.empty()) { if ((I.playing && I.text == stand) || startText(I, stand, false)) return; }
    s.base = aa::Idle; drive(I, s);
  }
}
}

void clear() { for (auto& e : s_rigs) if (e.second.job && e.second.job->work.valid()) e.second.job->work.wait(); s_rigs.clear(); }
void say(Node* n, const std::string& text) { if (n && n->type == "AutoCharacter3D") { Instance& I = of(n); I.pending = text; I.clip = nullptr; I.clipName.clear(); } }
bool play(Node* n, const std::string& name, int repeat) {
  if (!n || n->type != "AutoCharacter3D") return false; Instance& I = of(n);
  auto a = findAnim(I, name); if (!a) return false;
  I.clip = a; I.clipName = name; I.clipT = 0; I.clipLeft = std::max(repeat, 1); I.pending.clear(); stopText(I);
  return true;
}
void walkWith(Node* n, const std::string& what, bool isPhrase) {
  if (!n || n->type != "AutoCharacter3D") return; Instance& I = of(n);
  I.walkText = isPhrase ? what : ""; I.walkGesture = isPhrase ? "" : what;
  if (!I.walkGesture.empty()) play(n, I.walkGesture, 1000);
}
void stopAll(Node* n) {
  if (!n || !n->actor) return; Instance& I = of(n);
  I.pending.clear(); I.clip = nullptr; I.clipName.clear(); I.walkText.clear(); I.walkGesture.clear(); I.lockT = 0;
  if (I.textOnce || I.playing) { stopText(I); if (I.rig) drive(I, aa::Step()); }
}
bool busy(Node* n) { if (!n || !n->actor) return false; Instance& I = of(n); return !I.pending.empty() || I.textOnce || (I.clip && !I.clip->loop); }
void define(Node* n, const std::string& name, std::shared_ptr<const poses::Anim> a) {
  if (n) { if (n->type == "AutoCharacter3D") of(n).own[name] = std::move(a); } else shared()[name] = std::move(a);
}
std::vector<std::string> animNames(Node* n) {
  std::set<std::string> all; for (auto& e : shared()) all.insert(e.first);
  if (n && n->type == "AutoCharacter3D") for (auto& e : of(n).own) all.insert(e.first);
  return {all.begin(), all.end()};
}
void setPose(Node* n, poses::Pose p) { if (n && n->type == "AutoCharacter3D") of(n).poseWant = std::move(p); }
void forgetDefinitions() { shared().clear(); }
float facing(Node* n) {
  if (!n) return 0; if (n->actor) { Instance& I = of(n); if (I.init) return I.yaw; }
  vec3 fw = -vec3(n->global().col(2)); return std::atan2(fw.x, fw.z);
}
void face(Node* n, float yaw, float hold) { if (!n) return; Instance& I = of(n); I.look = {std::sin(yaw), 0, std::cos(yaw)}; I.faceSet = true; I.lockYaw = yaw; I.lockT = hold; }
float heightOf(Node* n) { const AABB* b = n ? bounds(n) : nullptr; return b ? std::max(b->hi.y - b->lo.y, .2f) : 1.7f; }
const AABB* bounds(const Node* n);
void lookTo(Node* n, vec3 dir) { if (n && dir.x * dir.x + dir.z * dir.z > 1e-8f) { Instance& I = of(n); I.look = dir; I.faceSet = true; } }
std::string doing(Node* n) { if (!n || !n->actor) return ""; Instance& I = of(n); return !I.rig ? "" : I.clip && !I.moving ? I.clipName : I.anim.status(); }
std::string kindName(Node* n) { if (!n || !n->actor) return ""; Instance& I = of(n); return I.rig ? aa::kindName(I.rig->ch.kind) : ""; }
const AABB* bounds(const Node* n) { if (!n->actor) return nullptr; const Instance* I = (const Instance*)n->actor.get(); return I->world.valid() ? &I->world : nullptr; }

namespace {
uint32_t crowdHash(uint64_t id) { id = (id + 1) * 0x9e3779b97f4a7c15ull; return (uint32_t)(id >> 37); }
void bonesOf(const aa::Animator3::Frame& fr, int nb, std::vector<mat4>& out) {
  out.resize(nb); for (int b = 0; b < nb; b++) { mat4 m; const float* s = fr.bone[b].m; for (int row = 0; row < 3; row++) for (int c = 0; c < 3; c++) m.m[c * 4 + row] = s[row * 3 + c]; m.m[12] = fr.off[b].x; m.m[13] = fr.off[b].y; m.m[14] = fr.off[b].z; out[b] = m; }
}
uint32_t pushBones(world::Frame& F, const std::vector<mat4>& now, const std::vector<mat4>& prev) {
  const uint32_t off = (uint32_t)F.bones.size(); const std::vector<mat4>& p = prev.size() == now.size() ? prev : now; F.bones.insert(F.bones.end(), now.begin(), now.end()); F.bones.insert(F.bones.end(), p.begin(), p.end()); return off;
}
Loop& loopOf(Rig& r, aa::Step s, int slot, int slots, double now, world::Frame& F) {
  const int pace = (int)std::lround(std::log(std::max(s.style.speed, .1f)) / .13f); if (s.base != aa::Idle) { s.style.speed = std::exp(pace * .13f); if (s.base == aa::Walk) s.style.amp = clampf(.65f + .35f * s.style.speed, .65f, 1.1f); }   // темп — ступенями по 13 %
  auto& p = r.loops[(uint32_t)s.base << 16 | (uint32_t)(pace + 128) << 8 | (uint32_t)(slot & 255)]; const int nb = (int)r.ch.joints.size();
  if (!p) { p = std::make_unique<Loop>(); p->anim.inPlace = true; p->anim.attach(&r.ch); p->anim.drive(s); for (int k = slot * 16 / slots; k >= 0; k--) p->anim.update(.05f); bonesOf(p->anim.frame(), nb, p->bones); p->last = now; }   // фазы — со сдвигом по времени
  Loop& L = *p; if (L.tick == F.tick) return L; const double dt = std::min(now - L.last, .1); L.last = now; L.tick = F.tick; L.prev = L.bones;
  if (dt > 0) { L.anim.carry = {0, 0, s.base == aa::Idle ? 0.f : (float)dt * s.style.speed * (s.base == aa::Run ? r.runV : r.walkV)}; L.anim.drive(s); L.anim.update((float)dt); if ((int)L.anim.frame().bone.size() >= nb) bonesOf(L.anim.frame(), nb, L.bones); }
  L.off = pushBones(F, L.bones, L.prev);
  if (now - r.swept > 3 || now < r.swept) { r.swept = now; for (auto it = r.loops.begin(); it != r.loops.end();) if (it->second.get() != &L && (now - it->second->last > 3 || now < it->second->last)) it = r.loops.erase(it); else ++it; }
  return L;
}
// материалы частей: из файла модели, своя текстура, сплошной; оттенок узла
void partMats(const Rig& r, Node* n, uint32_t userTex, std::vector<rnd::Material>& out) {
  const vec4 tint = n->c("color"); auto lin = [](float x) { return x <= .04045f ? x / 12.92f : std::pow((x + .055f) / 1.055f, 2.4f); }; out.clear();
  for (const Part& p : r.parts) {
    rnd::Material m; m.rough = .7f;
    if (p.mat >= 0 && p.mat < (int)r.mats.size()) {
      const Material& mm = r.mats[p.mat]; m.albedo = mm.baseColor; m.tAlb = mm.albedo; m.tNrm = mm.normal; m.tORM = mm.mr; m.rough = mm.rough; m.metal = mm.metal; m.normalScale = mm.normalScale; m.aoK = 0;
      m.emission = mm.emissiveF; m.tEm = mm.emissive; m.flags = mm.blend ? 16 : mm.mask ? 1 : 0; m.alphaCut = mm.alphaCut; m.doubleSided = mm.doubleSided;
    } else if (r.atlas) m.tAlb = r.atlas; else m.flags = 8;   // манекен: цвет — из вершин
    if (userTex) {   // своя текстура поверх модели: всегда сплошная, без металла и свечения файла
      m.albedo = {1, 1, 1, 1}; m.tAlb = userTex; m.tORM = 0; m.tEm = 0; m.emission = {0, 0, 0}; m.metal = 0; m.rough = .7f; m.flags = 0; m.doubleSided = true;
      float sc = std::max(n->f("texture_scale"), .01f);
      if (!r.hasUV) { m.flags = 4; m.uv = {sc, -sc, 0, 0}; m.tNrm = 0; } else m.uv = {sc, sc, 0, 0};   // без развёртки — проекция с трёх сторон
    } else if (n->b("solid")) {   // сплошной: стекло и дырки по альфе выключены; волосы и листья вырезаются как были
      bool cut = p.mat >= 0 && p.mat < (int)r.mats.size() && keepsCutout(r.mats[p.mat]);
      if (!cut) { m.flags &= ~(1 | 16); m.albedo.w = 1; }
      m.doubleSided = true;
    }
    m.albedo = {m.albedo.x * lin(tint.x), m.albedo.y * lin(tint.y), m.albedo.z * lin(tint.z), m.albedo.w};
    out.push_back(m);
  }
}
}

void draw(Node* n, const mat4& G, double now, world::Frame& F, uint32_t userTex) {
  Instance& I = of(n);
  Instance::Look& K = I.look_; const double wall = nowSec(); const bool fresh = K.ver != n->ver || K.tex != userTex || wall - K.at > .5;
  if (fresh || !I.rig) {
    std::string file = n->s("model_file"); int kind = n->i("body");
    std::string key = file + "|" + std::to_string(kind); if (!file.empty()) key += "|" + std::to_string(fs::mtime(project::abs(file)));
    Entry& made = request(key, file, kind, n->name);
    if (made.done && (key != I.key || I.rig != made.rig)) {   // пока новый скелет считается, виден прежний
      I.key = key; I.rig = made.rig; I.anim = aa::Animator3(); I.anim.inPlace = true; I.prevBones.clear(); I.drawn = false; stopText(I); I.init = false; I.last = -1;
      if (I.rig) I.anim.attach(&I.rig->ch);
    }
    K.ver = n->ver; K.tex = userTex; K.at = made.done ? wall : -1; K.height = n->f("height"); K.speed = std::max(n->f("animation_speed"), 0.f); K.turn = n->f("turn_model") * PI / 180.f; K.brain = n->b("auto"); K.face = n->b("face_motion"); K.shadow = n->b("cast_shadow");
    if (I.rig) partMats(*I.rig, n, userTex, K.mats);
  }
  if (!I.rig) return;
  Rig& r = *I.rig;
  float dt = I.last < 0 ? 0.f : (float)std::min(std::max(now - I.last, 0.0), .1); I.last = now;
  vec3 pos = G.pos(); vec3 fw = -vec3(G.col(2)); float nodeYaw = std::atan2(fw.x, fw.z);   // «вперёд» узла — его −Z
  float nodeScale = length(vec3(G.col(1))); if (nodeScale < 1e-6f) nodeScale = 1;
  float want = K.height;   // «родного» размера у манекена и рисунка нет: наибольший размер — 1.7 м
  float unit = (want > 0 ? want / r.height : r.fitHeight ? 1.7f / std::max({r.height, r.box.hi.x - r.box.lo.x, r.box.hi.z - r.box.lo.z}) : r.srcSize) * nodeScale;   // метров в единице скелета
  if (!I.init || length(pos - I.lastPos) > std::max(3.f, 3 * unit)) { I.init = true; I.lastPos = pos; I.vel = {0, 0, 0}; I.yaw = I.lastNodeYaw = nodeYaw; I.moving = I.inAir = false; I.airT = I.landT = 0; I.prevBones.clear(); I.drawn = false; }
  if (dt > 0) { vec3 v = (pos - I.lastPos) / dt; float k = 1 - std::exp(-dt * 12.f); I.vel = I.vel + (v - I.vel) * k; I.lastPos = pos; }
  float hs = std::sqrt(I.vel.x * I.vel.x + I.vel.z * I.vel.z); I.shared = I.shared && F.posePx > 0;
  if (dt > 0) {
    if (K.brain) think(I, n, dt, hs, I.vel.y, unit);
    else {   // авто выключено: только команды say() и свойство «Действие»
      std::string say = I.pending, stand = standAction(I, n); I.pending.clear();
      if (!say.empty()) startText(I, say, true);
      else if (!I.textOnce && !stand.empty() && (!I.playing || I.text != stand)) startText(I, stand, false);
      else if (!I.textOnce && stand.empty() && I.playing) { drive(I, aa::Step()); I.text.clear(); }
      I.moving = I.inAir = false;
    }
    {   // косы и хвосты отстают, когда объект движется: сдвиг за кадр в осях модели
      vec3 d = I.vel * (dt / unit); float c = std::cos(I.yaw), s = std::sin(I.yaw);
      I.anim.carry = {d.x * c - d.z * s, d.y, d.x * s + d.z * c};
    }
    float adt = dt * K.speed;
    advance(I, adt);
    I.unit = unit;
    // издалека не разобрать, чей это шаг: маленькие на экране идут в одной из нескольких общих фаз
    const float px = F.eyePx > 0 ? unit * r.height * F.eyePx / std::max(length(pos - F.eye), .1f) : 1e9f;
    I.shared = px < F.posePx * (I.shared ? 1.2f : 1.f) && K.brain && K.speed == 1 && !I.clip && I.poseNow.empty() && !I.textOnce && !I.playing && !I.inAir && I.landT <= 0 && I.walkText.empty() && (I.step.base == aa::Walk || I.step.base == aa::Run || I.step.base == aa::Idle);
    if (I.shared) I.anim.post = nullptr;
    else { if (I.clip || !I.poseNow.empty()) {
      I.anim.post = [&I](aa::Pose3& p) {
        if (I.clip) poses::apply(poses::sample(*I.clip, I.clipT), I.rig->ch, p, I.unit, I.moving || I.inAir);
        if (!I.poseNow.empty()) poses::apply(I.poseNow, I.rig->ch, p, I.unit, false);
      };
    } else I.anim.post = nullptr;
    I.anim.update(adt); }
  }
  // поворот: на ходу — по движению, стоя — как сказали (lookTo) или как повернули узел
  float wantYaw = I.yaw;
  if (I.lockT > 0) { I.lockT -= dt; wantYaw = I.lockYaw; }
  else if (!K.face) wantYaw = nodeYaw;
  else if (I.moving) { wantYaw = std::atan2(I.vel.x, I.vel.z); I.faceSet = false; }
  else if (I.faceSet) wantYaw = std::atan2(I.look.x, I.look.z);
  else if (std::fabs(wrapA(nodeYaw - I.lastNodeYaw)) > .002f) { I.look = fw; I.faceSet = true; wantYaw = nodeYaw; }
  I.lastNodeYaw = nodeYaw;
  I.yaw = wrapA(I.yaw + wrapA(wantYaw - I.yaw) * (dt > 0 ? 1 - std::exp(-dt * 10.f) : 0));

  const int nb = (int)r.ch.joints.size(); uint32_t off; const aa::Animator3::Frame* fr = &I.anim.frame();
  if (I.shared) { Loop& L = loopOf(r, I.step, (int)(crowdHash(n->id) % (uint32_t)std::max(F.poses, 1)), std::max(F.poses, 1), now, F); off = L.off; fr = &L.anim.frame(); I.prevBones.clear(); }
  if ((int)fr->bone.size() < nb || (int)fr->off.size() < nb) return;
  if (!I.shared) { std::vector<mat4> bones; bonesOf(*fr, nb, bones); off = pushBones(F, bones, I.prevBones); I.prevBones = std::move(bones); }
  mat4 M = translate(pos) * rotY(I.yaw + K.turn) * scale({unit, unit, unit}) * translate({fr->root.x, fr->root.y, fr->root.z}) * scale({fr->sx, fr->sy, fr->sx});
  mat4 prevM = I.drawn && n->hasPrev ? I.prevM : M;
  AABB lb = r.box; vec3 e{.45f, .25f, .45f}; lb.lo = lb.lo - e; lb.hi = lb.hi + e; AABB wbox = boxIn(lb, M);
  for (size_t k = 0; k < r.parts.size(); k++) {
    const Part& p = r.parts[k]; GpuMesh* g = p.mesh; if (!g || !g->count) continue;
    rnd::Draw d; d.buf = g->buf.buf; d.vOff = 0; d.iOff = g->iOff; d.count = g->count; d.M = M; d.prevM = prevM; d.mat = K.mats[k]; d.castShadow = K.shadow; d.nBones = nb; d.box = wbox;
    for (auto& l : p.lod) if (l[1]) d.lod[d.nLod++] = {g->buf.buf, 0, g->iOff + (VkDeviceSize)l[0] * 4, l[1]};
    F.boneFix.push_back({(uint32_t)F.draws.size(), off}); F.draws.push_back(d); F.drawNodes.push_back(n);
  }
  I.drawn = true; I.prevM = M; I.world = boxIn(r.box, M); n->prevGlobal = G; n->hasPrev = true;
}
}
