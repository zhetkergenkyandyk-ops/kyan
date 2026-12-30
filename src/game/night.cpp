#include "night.h"
#include "runtime.h"
#include "../platform/app.h"
#include "../core/json.h"
#include "../core/util.h"
#include "../gfx/vk.h"
#include "../render/mesh.h"
#include "../render/renderer.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <ctime>
#include <functional>
#include <map>
#include <set>
#include <stb_image_write.h>

namespace night {
using game::Runtime;
std::string folder(const std::string& dir) { return fs::join(dir, ".quanta/night"); }
void stop(const std::string& dir) { fs::writeText(fs::join(folder(dir), "stop"), "1"); }

struct Kind { const char *id, *title, *why; };
static const Kind KINDS[] = {
  {"shadow", "Убрать тень у ламп", "Проверьте места, где тень подсказывает игроку, что за углом кто-то есть"},
  {"cast", "Не рисовать тень от объектов", "Если объект потом сдвинется к свету, тени от него не будет"},
  {"light", "Выключить лампы, которые ничего не освещают", "Лампу мог включать скрипт или событие, до которого бот не дошёл"},
  {"range", "Уменьшить дальность света ламп на треть", "Проверьте, что в тёмных углах всё ещё видно нужное"},
  {"hide", "Скрыть объекты, которых не видно", "Бот видел уровень не отовсюду: объект может быть подсказкой, наградой или частью сюжета"},
  {"mesh", "Упростить сетку", "Вблизи грани могут стать заметны"},
  {"normal", "Убрать карту нормалей", "Рельеф может быть заметен при другом освещении"},
  {"glass", "Прозрачность с вырезом вместо смешивания", "Полупрозрачные места станут сплошными или пропадут"},
  {"refract", "Убрать преломление", "Стекло и вода станут проще"},
  {"grass", "Рисовать ближе", "Вдали трава и растения пропадут раньше"},
  {"sun", "Вдвое ближе убирать тени солнца", "Дальние тени пропадут"},
  {"soft", "Простые края теней солнца", "Края теней станут чётче"},
  {"effect", "Выключить эффект", "Настроение сцены мог задавать именно этот эффект"},
  {"setting", "Настройка проекта", "Действует на весь проект, а не только на этот уровень"},
  {"all", "Всё незаметное вместе", "Проверка суммы: упрощения по одному могли складываться"}};
static const Kind* kindOf(const std::string& id) { for (auto& k : KINDS) if (id == k.id) return &k; return nullptr; }
std::string (*translate)(const std::string&) = [](const std::string& s) { return s; };
std::string title(const std::string& kind, const std::string& param, int n) {
  const Kind* k = kindOf(kind); std::string t = translate(k ? k->title : kind); if (!param.empty()) t += ": " + translate(param); if (n > 1) t += " — " + std::to_string(n); return t;
}
const char* why(const std::string& kind) { const Kind* k = kindOf(kind); return k ? k->why : ""; }

// ---------------- отчёт ----------------
bool save(const std::string& dir, const Report& r) {
  auto N = Json::number; auto T = Json::string; Json j = Json::object(); j.set("when", T(r.when)); j.set("minutes", N(r.minutes)); j.set("tests", N(r.tests)); j.set("views", N(r.views)); j.set("finished", Json::boolean(r.finished)); j.set("frame", N(r.frame));
  Json sc = Json::array(); for (auto& s : r.scenes) sc.push(T(s)); j.set("scenes", sc); Json L = Json::array();
  for (auto& f : r.list) { Json q = Json::object(); q.set("scene", T(f.scene)); q.set("kind", T(f.kind)); q.set("param", T(f.param)); q.set("gpu", N(f.gpu)); q.set("cpu", N(f.cpu)); q.set("noise", N(f.noise)); q.set("seen", N(f.seen)); q.set("peak", N(f.peak)); q.set("same", Json::boolean(f.same)); q.set("view", N(f.view)); q.set("before", T(f.before)); q.set("after", T(f.after));
    Json R = Json::array(), C = Json::array(), E = Json::array(); for (auto& s : f.risks) R.push(T(s)); for (float e : f.each) E.push(N(e));
    for (auto& c : f.changes) { Json o = Json::object(); o.set("file", T(c.file)); o.set("node", T(c.node)); o.set("prop", T(c.prop)); o.set("from", T(c.from.text())); o.set("to", T(c.to.text())); C.push(o); } q.set("risks", R); q.set("changes", C); q.set("each", E); L.push(q); }
  j.set("list", L); fs::mkdirs(folder(dir)); if (!fs::writeText(fs::join(folder(dir), "report.json"), j.dump())) return false;
  // то же самое страницей: открыть в браузере или отправить коллегам
  auto esc = [](const std::string& s) { std::string o; for (char c : s) if (c == '<') o += "&lt;"; else if (c == '&') o += "&amp;"; else if (c == '"') o += "&quot;"; else o += c; return o; }; auto ms = [](float v) { char b[48]; snprintf(b, sizeof b, "%+.2f мс", -v); return std::string(b); };
  std::string h = "<!doctype html><meta charset=utf-8><title>Ночной оптимизатор</title><style>body{font:15px system-ui;margin:0 auto;max-width:1100px;padding:24px;background:#12161e;color:#dde3ee}h1{font-size:24px}section{background:#1b212c;border-radius:10px;padding:14px 18px;margin:14px 0}b.g{color:#5fd38a}b.y{color:#e8c25a}.m{color:#8f9bb0}img{width:49%;border-radius:6px}details{margin-top:8px}</style><h1>Ночной оптимизатор</h1><p class=m>" + esc(r.when) + ", проверок " + std::to_string(r.tests) + ", точек осмотра " + std::to_string(r.views) + ". Ничего не изменено: решать вам.</p>";
  for (auto& f : r.list) { char b[160]; snprintf(b, sizeof b, "%s <span class=m>(± %.2f)</span>, ", ms(f.gpu).c_str(), f.noise); h += "<section><b class=" + std::string(f.same ? "g" : "y") + ">" + esc(title(f.kind, f.param, (int)f.changes.size())) + "</b> · " + b; if (f.same) h += "разницы не видно"; else { snprintf(b, sizeof b, "меняется %.2f %% картинки", f.seen); h += b; }
    if (std::fabs(f.cpu) > .02f) h += ", процессор " + ms(f.cpu); h += "<div class=m>" + esc(f.scene) + " · " + esc(why(f.kind)) + "</div>"; for (auto& s : f.risks) h += "<div>⚠ " + esc(s) + "</div>"; if (!f.before.empty()) h += "<p><img src=\"" + f.before + "\"> <img src=\"" + f.after + "\"></p>";
    h += "<details><summary>Что изменить</summary>"; for (size_t i = 0; i < f.changes.size(); i++) { auto& c = f.changes[i]; h += "<div class=m>" + esc(c.node.empty() ? c.prop : c.node + " · " + c.prop) + ": " + esc(c.from.text()) + " → " + esc(c.to.text()); if (i < f.each.size()) h += " (" + ms(f.each[i]) + ")"; h += "</div>"; } h += "</details></section>"; }
  return fs::writeText(fs::join(folder(dir), "report.html"), h);
}
bool load(const std::string& dir, Report& r) {
  std::string t; Json j; r = Report(); if (!fs::readText(fs::join(folder(dir), "report.json"), t) || !Json::parse(t, j)) return false;
  auto S = [](const Json& o, const char* k) { const Json* q = o.get(k); return q ? q->s : std::string(); }; auto N = [](const Json& o, const char* k) { const Json* q = o.get(k); return q ? q->num() : 0.; }; auto B = [](const Json& o, const char* k) { const Json* q = o.get(k); return q && q->b; };
  r.when = S(j, "when"); r.minutes = N(j, "minutes"); r.tests = (int)N(j, "tests"); r.views = (int)N(j, "views"); r.finished = B(j, "finished"); r.frame = (float)N(j, "frame"); if (auto* a = j.get("scenes")) for (auto& s : a->a) r.scenes.push_back(s.s);
  if (auto* L = j.get("list")) for (auto& q : L->a) { Finding f; f.scene = S(q, "scene"); f.kind = S(q, "kind"); f.param = S(q, "param"); f.gpu = (float)N(q, "gpu"); f.cpu = (float)N(q, "cpu"); f.noise = (float)N(q, "noise"); f.seen = (float)N(q, "seen"); f.peak = (float)N(q, "peak"); f.same = B(q, "same"); f.view = (int)N(q, "view"); f.before = S(q, "before"); f.after = S(q, "after");
    if (auto* a = q.get("risks")) for (auto& s : a->a) f.risks.push_back(s.s); if (auto* a = q.get("each")) for (auto& s : a->a) f.each.push_back((float)s.num());
    if (auto* a = q.get("changes")) for (auto& c : a->a) f.changes.push_back({S(c, "file"), S(c, "node"), S(c, "prop"), Var::parse(S(c, "from")), Var::parse(S(c, "to"))}); r.list.push_back(std::move(f)); }
  return true;
}
Progress progress(const std::string& dir) {
  Progress p; std::string t; Json j; const std::string f = fs::join(folder(dir), "progress.json"); if (!fs::readText(f, t) || !Json::parse(t, j)) return p; if (auto* q = j.get("stage")) p.stage = q->s; if (auto* q = j.get("done")) p.done = (int)q->num(); if (auto* q = j.get("total")) p.total = (int)q->num(); if (auto* q = j.get("left")) p.left = q->num();
  p.alive = std::llabs((long long)std::time(nullptr) - fs::mtimeUnix(f)) < 180 && p.stage != "готово"; return p;
}

// ---------------- насколько заметна разница ----------------
// Глаз не замечает одиночные точки и мелочи на пёстром фоне: картинки сглаживаются, а порог растёт вместе с местным контрастом
Diff compare(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b, int w, int h, float tol) {
  Diff out; if (a.size() != b.size() || (int)a.size() < w * h * 4 || w < 3 || h < 3) return {100, 255}; const size_t n = (size_t)w * h; if (a == b) return out;
  std::vector<float> D[3], Y(n); for (auto& d : D) d.resize(n);
  for (size_t i = 0; i < n; i++) { const float r = a[i * 4], g = a[i * 4 + 1], c = a[i * 4 + 2], R = b[i * 4], G = b[i * 4 + 1], C = b[i * 4 + 2]; Y[i] = .25f * r + .5f * g + .25f * c; D[0][i] = .25f * (R - r) + .5f * (G - g) + .25f * (C - c); D[1][i] = .5f * ((R - r) - (C - c)); D[2][i] = .5f * (G - g) - .25f * ((R - r) + (C - c)); }
  std::vector<float> e; e.reserve(n); size_t seen = 0;
  for (int y = 1; y + 1 < h; y++) for (int x = 1; x + 1 < w; x++) { float s[3] = {}, m = 0, q = 0; for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) { const size_t i = (size_t)(y + dy) * w + x + dx; const float k = (dx ? 1.f : 2.f) * (dy ? 1.f : 2.f) / 16; for (int c = 0; c < 3; c++) s[c] += D[c][i] * k; m += Y[i] * k; q += Y[i] * Y[i] * k; }
      const float v = std::sqrt(s[0] * s[0] + .3f * (s[1] * s[1] + s[2] * s[2])) / (1 + std::sqrt(std::max(q - m * m, 0.f)) * .06f); if (v > tol) seen++; e.push_back(v); }
  const size_t k = e.size() - 1 - e.size() / 2000; std::nth_element(e.begin(), e.begin() + k, e.end()); out.peak = e[k]; out.seen = 100.f * seen / e.size(); return out;   // peak — на 0,05 % самых заметных точек
}

// ---------------- бот ----------------
struct Cand { std::string kind, param; std::vector<Change> ch; std::vector<std::pair<Node*, int>> at; vec3 pos; std::vector<std::string> risks; };   // at[i] — (узел, номер изменения)
struct Bot {
  Options o; std::string dir; Report rep; std::unique_ptr<Runtime> R; rnd::View* view = nullptr; double t0 = 0; int pics = 0; bool halted = false; Node* cam = nullptr;
  struct Eye { mat4 G; std::vector<uint8_t> px; Diff floor; float gpu = 0, cpu = 0; }; std::vector<Eye> eyes; std::map<uint64_t, std::pair<std::string, std::string>> origin; std::map<std::string, std::string> scripts; size_t hot = 0;
  double left() const { return o.minutes * 60 - (nowSec() - t0); }
  bool over() { if (!halted && (left() <= 0 || fs::exists(fs::join(folder(dir), "stop")) || app::shouldClose())) halted = true; return halted; }
  std::string stage; int sDone = 0, sTotal = 0; double toldAt = -10;
  void tell(const std::string& st, int done, int total) { stage = st; sDone = done; sTotal = total; beat(0); }
  void beat(double every) { if (nowSec() - toldAt < every) return; toldAt = nowSec(); const int done = sDone, total = sTotal; Json j = Json::object(); j.set("stage", Json::string(stage)); j.set("done", Json::number(done)); j.set("total", Json::number(total)); j.set("left", Json::number(left())); fs::writeText(fs::join(folder(dir), "progress.json"), j.dump()); }

  void frame(float dt, float& gpu, float& cpu) {
    app::poll(); VkCommandBuffer c = gpu::beginFrame(); rnd::resize(view, o.width, o.height); const double a = nowSec(); R->render(c, view, 0, dt); cpu = (float)((nowSec() - a) * 1000); gpu::endFrame(*rnd::viewImage(view)); meshes::nextFrame(); world::tick(); gpu = gpu::gpuMs(); }
  static float mid(std::vector<float> v) { if (v.empty()) return 0; std::sort(v.begin(), v.end()); return v[v.size() / 2]; }
  void shoot(size_t e, int frames, std::vector<uint8_t>* px, float& gpu, float& cpu) {   // мир стоит, история кадров начинается заново: одинаковые условия — одинаковая картинка
    beat(3);
    cam->setGlobal(eyes[e].G); rnd::rewind(view); std::vector<float> g, c; for (int i = 0; i < frames; i++) { float a, b; frame(0, a, b); if (i >= std::max(3, frames / 3)) g.push_back(a), c.push_back(b); }
    gpu = mid(g); cpu = mid(c); if (px) { gpu::readback(*rnd::viewImage(view), *px); for (size_t i = 3; i < px->size(); i += 4) (*px)[i] = 255; } rep.tests++; }
  void apply(const std::vector<const Cand*>& S, bool on) {
    for (auto* c : S) for (auto& a : c->at) { const Change& h = c->ch[a.second]; const Var& v = on ? h.to : h.from; if (a.first) a.first->set(h.prop, v); else if (auto* d = game::findSetting(h.prop)) game::setSettingValue(R->cfg, *d, v); } }
  struct Result { bool same = true; Diff d; size_t view = 0; float gpu = 0, cpu = 0; bool whole = true; std::vector<uint8_t> px; };
  Result look(const std::vector<const Cand*>& S, bool early) {   // early — хватит первой точки, где разница видна
    Result r; apply(S, true); for (size_t k = 0; k < eyes.size(); k++) { const size_t e = (hot + k) % eyes.size(); std::vector<uint8_t> px; float g, c; shoot(e, o.frames, &px, g, c); r.gpu += (eyes[e].gpu - g) / eyes.size(); r.cpu += (eyes[e].cpu - c) / eyes.size();
      const Diff d = compare(eyes[e].px, px, o.width, o.height, o.tol); if (d.peak >= r.d.peak || r.px.empty()) r.d = d, r.view = e, r.px = std::move(px);
      if (d.peak > o.tol + eyes[e].floor.peak || d.seen > .02f + eyes[e].floor.seen * 1.5f) { r.same = false; if (early) { hot = e; r.whole = k + 1 == eyes.size(); break; } } }
    apply(S, false); return r; }
  // деление пополам: сразу проверить всех; если разница видна — каждую половину отдельно. Незаметные отсеиваются пачками
  void sift(const std::vector<const Cand*>& S, std::vector<std::vector<const Cand*>>& same, std::vector<std::pair<const Cand*, Result>>& seen) {
    if (S.empty() || over()) return; Result r = look(S, S.size() > 1); if (r.same) { same.push_back(S); return; } if (S.size() == 1) { seen.push_back({S[0], std::move(r)}); return; }
    const size_t h = S.size() / 2; sift({S.begin(), S.begin() + h}, same, seen); sift({S.begin() + h, S.end()}, same, seen); }
  void measure(const std::vector<const Cand*>& S, int repeats, float& gpu, float& cpu, float& noise) {   // было — стало — было — стало: медленный нагрев и чужая нагрузка не искажают разницу
    std::vector<float> g, c; for (int k = 0; k < repeats; k++) { float dg = 0, dc = 0; for (size_t e = 0; e < eyes.size(); e++) { float a, b, x, y; shoot(e, o.frames, nullptr, a, b); apply(S, true); shoot(e, o.frames, nullptr, x, y); apply(S, false); dg += (a - x) / eyes.size(); dc += (b - y) / eyes.size(); } g.push_back(dg); c.push_back(dc); if (over()) break; }
    gpu = mid(g); cpu = mid(c); std::vector<float> d; for (float v : g) d.push_back(std::fabs(v - gpu)); noise = g.size() > 1 ? mid(d) * 1.5f : std::fabs(gpu) * .5f + .05f; }

  void picture(Finding& f, const Result& r) {
    if (r.px.empty()) return; char b[64]; snprintf(b, sizeof b, "%03d", ++pics); f.before = std::string(b) + "_before.jpg"; f.after = std::string(b) + "_after.jpg"; f.view = (int)r.view;
    auto jpg = [&](const std::string& name, const std::vector<uint8_t>& px) { std::vector<uint8_t> out; stbi_write_jpg_to_func([](void* c, void* d, int n) { auto* o = (std::vector<uint8_t>*)c; o->insert(o->end(), (uint8_t*)d, (uint8_t*)d + n); }, &out, o.width, o.height, 4, px.data(), 92); fs::writeBytes(fs::join(folder(dir), name), out.data(), out.size()); };
    jpg(f.before, eyes[r.view].px); jpg(f.after, r.px); }
  Finding make(const std::string& scene, const std::vector<const Cand*>& S, const Result& r, const std::string& kind = "") {
    Finding f; f.scene = scene; f.kind = kind.empty() ? S[0]->kind : kind; if (kind.empty()) f.param = S[0]->param; if (S.size() == 1 && f.param.empty()) { const std::string& p = S[0]->ch[0].node; f.param = p.substr(p.rfind('/') + 1); } f.seen = r.d.seen; f.peak = r.d.peak; f.same = r.same; std::map<std::string, int> risk; for (auto* c : S) { for (auto& h : c->ch) f.changes.push_back(h); for (auto& s : c->risks) risk[s]++; }
    for (auto& k : risk) f.risks.push_back(k.second > 1 ? k.first + " (ещё " + std::to_string(k.second - 1) + ")" : k.first); return f; }

  // ---- точки осмотра: камера во время игры и места, куда можно дойти ----
  bool visit(const std::string& scene) {
    std::string err; auto root = loadSceneFile(project::abs(scene), &err); if (!root) { logw("Ночной оптимизатор: %s — %s", scene.c_str(), err.c_str()); return false; }
    origin.clear(); std::function<void(Node*, const std::string&, const std::string&)> mark = [&](Node* n, const std::string& file, const std::string& path) {   // откуда узел: правка объекта из экземпляра идёт в его сцену
      origin[n->id] = {file, path}; const std::string f = n->instance.empty() ? file : n->instance, p = n->instance.empty() ? path : "."; for (auto& c : n->children) mark(c.get(), c->fromInstance ? f : file, (c->fromInstance ? p : path) == "." ? c->name : (c->fromInstance ? p : path) + "/" + c->name); };
    mark(root.get(), scene, "."); game::Settings cfg = R ? R->cfg : game::Settings(); if (!R) game::loadSettings(dir, cfg); cfg.lazy.on = false; cfg.dynamicRes = false; cfg.frameStats = cfg.polyCounter = false; R.reset(); R = std::make_unique<Runtime>(); R->cfg = cfg; R->embedded = false; R->start(std::move(root), scene);
    Runtime::FrameIn in; in.size = {(float)o.width, (float)o.height}; in.dt = 1 / 60.f; float g, c; Node* first = R->scene.get(); std::vector<mat4> seen; const int N = std::max(30, (int)(o.play * 60));
    for (int i = 0; i < N && !R->quit; i++) { if (i % 120 == 0) tell("проход уровня " + scene, i, N); R->update(in); if (R->scene.get() != first) { logw("Ночной оптимизатор: уровень %s сменился сам — осматриваю то, что было до этого, нельзя", scene.c_str()); return false; } if (N - i <= 60 || i == 0) frame(1 / 60.f, g, c); if (i % 60 == 0) if (Node* q = R->currentCamera()) seen.push_back(q->global()); }
    cam = R->currentCamera(); if (!cam || R->quit) return false; const mat4 G = cam->global(); seen.push_back(G); const vec3 p0 = G.pos(); phys::Hit h; std::vector<vec3> spots; std::vector<mat4> all = {G};
    if (R->world.raycast(p0, p0 - vec3(0, 200, 0), h)) { const float high = p0.y - h.pos.y; for (vec3 q : crowd::reach(*R, h.pos, 60)) spots.push_back(q + vec3(0, high, 0)); }   // куда можно дойти ногами — оттуда и смотрим
    const bool low = !spots.empty() && p0.y - h.pos.y < 5; vec3 fwd = -vec3(G.col(2)); for (auto& q : seen) all.push_back(q);
    for (size_t i = 0; i < spots.size(); i++) { mat4 M = G; if (low) M = rotY((float)(i * 2654435761u % 628) * .01f) * M; M.m[12] = spots[i].x; M.m[13] = spots[i].y; M.m[14] = spots[i].z; all.push_back(M); }
    auto far = [&](const mat4& a, const mat4& b) { return length(a.pos() - b.pos()) + 8 * (1 - dot(normalize(vec3(a.col(2))), normalize(vec3(b.col(2))))); }; std::vector<float> d(all.size(), 1e9f); size_t pick = 0; (void)fwd;
    eyes.clear(); for (int k = 0; k < o.views; k++) { Eye e; e.G = all[pick]; eyes.push_back(std::move(e)); float best = .3f; size_t nx = all.size(); for (size_t i = 0; i < all.size(); i++) { d[i] = std::min(d[i], far(all[i], all[pick])); if (d[i] > best) best = d[i], nx = i; } if (nx == all.size()) break; pick = nx; }
    hot = 0; return true; }
  void baseline() { for (size_t e = 0; e < eyes.size(); e++) { std::vector<uint8_t> px; float g, c; shoot(e, o.frames, &eyes[e].px, eyes[e].gpu, eyes[e].cpu); shoot(e, o.frames, &px, g, c); eyes[e].floor = compare(eyes[e].px, px, o.width, o.height, o.tol); eyes[e].gpu = (eyes[e].gpu + g) / 2; eyes[e].cpu = (eyes[e].cpu + c) / 2; } }

  // ---- что можно упростить ----
  std::vector<std::string> risksOf(Node* n) {
    std::vector<std::string> r; for (Node* q = n; q && q->parent; q = q->parent) { if (!q->script.empty()) { r.push_back("«" + q->name + "» управляется скриптом " + fs::filename(q->script)); break; } if (!q->groups.empty()) { r.push_back("«" + q->name + "» в группе «" + q->groups[0] + "»"); break; } }
    if (n->name.size() > 3) for (auto& s : scripts) if (s.second.find(n->name) != std::string::npos) { r.push_back("«" + n->name + "» упоминается в " + fs::filename(s.first)); break; }
    return r; }
  void gather(std::vector<Cand>& out) {
    std::map<std::string, size_t> known; auto put = [&](Node* n, const char* kind, const std::string& param, const std::string& prop, const Var& to, const std::string& group = "") {   // group — один материал на многих: пробуется целиком
      auto it = origin.find(n->id); if (it == origin.end() || n->get(prop) == to) return; Change c{it->second.first, it->second.second, prop, n->get(prop), to}; const std::string key = std::string(kind) + "|" + (group.empty() ? c.file + "|" + c.node : group) + "|" + prop;
      auto k = known.find(key); if (k == known.end()) { k = known.emplace(key, out.size()).first; Cand q; q.kind = kind; q.param = param; q.pos = n->spatial() ? n->global().pos() : vec3(); q.risks = risksOf(n); out.push_back(std::move(q)); }
      Cand& q = out[k->second]; int at = -1; for (size_t i = 0; i < q.ch.size(); i++) if (q.ch[i].file == c.file && q.ch[i].node == c.node) at = (int)i; if (at < 0) at = (int)q.ch.size(), q.ch.push_back(c); q.at.push_back({n, at}); };
    R->scene->walk([&](Node* n) {
      const ClassDef* cd = n->cls(); if (!cd || (n->spatial() && !n->b("visible"))) return; const Var off = Var::Bool(false); const std::string& t = n->type; const bool lamp = t == "OmniLight3D" || t == "SpotLight3D" || t == "RectLight3D";
      if (n->is("Light3D")) {
        if (lamp && o.shadows && n->b("shadow_enabled")) put(n, "shadow", "", "shadow_enabled", off);
        if (lamp && o.lights) { put(n, "light", "", "visible", off); const char* rp = t == "OmniLight3D" ? "omni_range" : t == "SpotLight3D" ? "spot_range" : "area_range"; put(n, "range", "", rp, Var::Float(std::round(n->f(rp) * 67) / 100)); }
        if (t == "DirectionalLight3D" && o.shadows && n->b("shadow_enabled")) { put(n, "sun", "", "directional_shadow_max_distance", Var::Float(n->f("directional_shadow_max_distance") * .5f)); if (n->b("shadow_soft")) put(n, "soft", "", "shadow_soft", off); }
        return; }
      if (t == "WorldEnvironment" && o.effects) { for (const PropDef* p : classdb::props(t)) if (p->type == PT::Bool && n->b(p->name)) put(n, "effect", p->group.empty() ? p->label : p->group, p->name, off); return; }
      if (!n->spatial() || n->is("CollisionShape3D")) return;
      if (o.objects && cd->findProp("cast_shadow") && n->b("cast_shadow")) put(n, "cast", "", "cast_shadow", off);
      if (o.objects && cd->findProp("lod_distance")) put(n, "grass", n->name, "lod_distance", Var::Float(std::round(n->f("lod_distance") * .6f)));
      if (t != "MeshInstance3D") return; const int m = n->i("mesh"); if (!m) return;
      bool leaf = true; for (auto& c : n->children) leaf &= !c->spatial() || c->is("CollisionShape3D"); if (o.objects && leaf) put(n, "hide", "", "visible", off);
      if (o.objects) { if (m == 10 && n->i("rock_detail") > 4) put(n, "mesh", "", "rock_detail", Var::Int(n->i("rock_detail") - 2)); else if ((m == 2 || m == 3 || m == 4 || m == 7) && n->i("radial_segments") > 24) put(n, "mesh", "", "radial_segments", Var::Int(std::max(n->i("radial_segments") / 2, 16))); }
      if (o.materials) { const std::string& nm = n->s("normal_texture"); if (!nm.empty()) put(n, "normal", fs::filename(nm), "normal_texture", Var::Str(""), nm); const std::string look = n->s("albedo_texture") + n->get("albedo_color").text();
        if (n->i("transparency") == 2) { put(n, "glass", "", "transparency", Var::Int(1), look); if (n->f("refraction") > 0) put(n, "refract", "", "refraction", Var::Float(0), look); } }
    }); }
  void gatherSettings(std::vector<Cand>& out) {   // выключатели и списки раздела «Рендер»: каждый вариант
    for (auto& d : game::settingsTable()) { if (std::string(d.sec) != "rendering" || (d.show && !d.show(R->cfg))) continue; const std::string k = d.path(); if (k.find("scale") != std::string::npos || k.find("tonemap") != std::string::npos || k.find("dynamic") != std::string::npos || k.find("frame") != std::string::npos || k.find("vsync") != std::string::npos || k.find("stat") != std::string::npos || k.find("poly") != std::string::npos) continue;
      const Var now = game::settingValue(R->cfg, d); auto put = [&](Var v, const std::string& name) { if (v == now) return; Cand c; c.kind = "setting"; c.param = std::string(d.label) + (name.empty() ? "" : " → " + name); c.ch.push_back({"", "", k, now, v}); c.at.push_back({nullptr, 0}); out.push_back(std::move(c)); };
      if (d.kind == game::Setting::Bool) put(Var::Bool(!now.truthy()), now.truthy() ? "выкл." : "вкл."); else if (d.kind == game::Setting::Enum) for (auto& e : d.opts) if (e.first < (int)now.num() && k.find("quality") != std::string::npos) put(Var::Int(e.first), e.second);
      if (d.kind == game::Setting::Int && now.num() >= std::max(d.lo, 1.) * 2) put(Var::Int((int)now.num() / 2), std::to_string((int)now.num() / 2)); } }

  void level(const std::string& scene, bool withSettings) {
    if (!visit(scene)) return; rep.scenes.push_back(scene); tell("снимаю исходную картинку: " + scene, 0, 1); baseline(); rep.views += (int)eyes.size(); float fr = 0; for (auto& e : eyes) fr += e.gpu / eyes.size(); rep.frame = std::max(rep.frame, fr);
    std::vector<Cand> C; gather(C); std::map<std::string, std::vector<const Cand*>> by; if (withSettings && o.settings) gatherSettings(C); for (auto& c : C) by[c.kind].push_back(&c); std::vector<const Cand*> good; const size_t from = rep.list.size(); int done = 0, total = (int)by.size();
    logf("Ночной оптимизатор: %s — точек осмотра %zu, что попробовать: %zu, кадр %.2f мс", scene.c_str(), eyes.size(), C.size(), fr);
    for (auto& k : KINDS) { auto it = by.find(k.id); if (it == by.end() || over()) continue; std::vector<const Cand*>& S = it->second; tell(std::string(k.title) + ": " + scene, done++, total);
      std::sort(S.begin(), S.end(), [](const Cand* a, const Cand* b) { auto key = [](vec3 p) { return std::make_tuple(std::floor(p.x / 12), std::floor(p.z / 12), p.y); }; return key(a->pos) < key(b->pos); });   // соседи — в одной пачке
      std::vector<std::vector<const Cand*>> same; std::vector<std::pair<const Cand*, Result>> seen; const bool solo = !std::strcmp(k.id, "effect") || !std::strcmp(k.id, "setting") || !std::strcmp(k.id, "grass") || !std::strcmp(k.id, "normal");   // каждое — отдельная строка отчёта
      if (solo) for (auto* c : S) { if (over()) break; Result r = look({c}, false); if (r.same) { Finding f = make(scene, {c}, r); measure({c}, o.repeats, f.gpu, f.cpu, f.noise); if (f.gpu > f.noise || f.cpu > .05f) { good.push_back(c); rep.list.push_back(f); } } else seen.push_back({c, std::move(r)}); }
      else sift(S, same, seen);
      std::vector<const Cand*> U; for (auto& g : same) U.insert(U.end(), g.begin(), g.end());
      if (!U.empty()) { Result r = look(U, false); while (!r.same && same.size() > 1 && !over()) { size_t w = 0; float worst = -1; for (size_t i = 0; i < same.size(); i++) { Result q = look(same[i], false); if (q.d.peak > worst) worst = q.d.peak, w = i; } same.erase(same.begin() + w); U.clear(); for (auto& g : same) U.insert(U.end(), g.begin(), g.end()); r = look(U, false); }   // вместе стало заметно — убираем самую заметную пачку
        Finding f = make(scene, U, r); measure(U, o.repeats, f.gpu, f.cpu, f.noise); if (std::strcmp(k.id, "hide") || f.gpu > f.noise || f.cpu > .05f) { good.insert(good.end(), U.begin(), U.end()); picture(f, r); rep.list.push_back(std::move(f)); } }
      // заметные: показываем те, что дают больше погрешности и меняют немного
      std::sort(seen.begin(), seen.end(), [](auto& a, auto& b) { return a.second.gpu > b.second.gpu; }); int shown = 0; for (auto& s : seen) { if (over() || shown >= 12) break; if (s.second.gpu <= fr * .003f || (s.second.d.seen > 25 && !solo) || !std::strcmp(k.id, "hide") || !std::strcmp(k.id, "light")) continue; Finding f = make(scene, {s.first}, s.second); measure({s.first}, std::max(1, o.repeats / 2), f.gpu, f.cpu, f.noise); if (f.gpu > f.noise && f.gpu > 0) { picture(f, s.second); rep.list.push_back(std::move(f)); shown++; } }
      flush(); }
    if (good.size() > 1 && !over()) { tell("проверяю всё незаметное вместе: " + scene, done, total); Result r = look(good, false); Finding f = make(scene, good, r, "all"); f.risks.clear(); measure(good, o.repeats, f.gpu, f.cpu, f.noise); picture(f, r); rep.list.push_back(std::move(f)); flush(); }
    // сколько даёт каждый по отдельности — на оставшееся время
    for (size_t i = from; i < rep.list.size() && !over(); i++) { Finding& f = rep.list[i]; if (f.kind == "all" || f.changes.size() < 2 || f.changes.size() > 200) continue; tell("меряю по одному: " + title(f.kind, f.param, 1), (int)i, (int)rep.list.size()); std::vector<float> each; for (auto& h : f.changes) { const Cand* c = nullptr; for (auto& q : C) if (q.kind == f.kind) for (auto& z : q.ch) if (z.node == h.node && z.file == h.file && z.prop == h.prop) c = &q; if (!c || over()) break; float g, u, n; measure({c}, 1, g, u, n); each.push_back(g / c->ch.size()); } if (each.size() == f.changes.size()) f.each = each; }
    flush(); }
  void flush() { std::stable_sort(rep.list.begin(), rep.list.end(), [](const Finding& a, const Finding& b) { if ((a.kind == "all") != (b.kind == "all")) return a.kind == "all"; if (a.same != b.same) return a.same; return a.gpu > b.gpu; }); rep.minutes = (nowSec() - t0) / 60; save(dir, rep); }
};
static bool playable(const std::string& file) { std::string t; if (!fs::readText(file, t)) return false; return t.find("type=\"Camera3D\"") != std::string::npos; }
static void scan(const std::string& d, const std::string& ext, std::vector<std::string>& out) { for (auto& e : fs::list(d)) { if (e.name.empty() || e.name[0] == '.') continue; const std::string p = fs::join(d, e.name); if (e.dir) scan(p, ext, out); else if (fs::ext(p) == ext) out.push_back(p); } }

int run(const std::string& dir, const Options& o) {
  project::dir = dir; Bot b; b.o = o; b.dir = dir; b.t0 = nowSec(); fs::mkdirs(folder(dir)); for (auto& e : fs::list(folder(dir))) if (!e.dir && (e.name == "stop" || fs::ext(e.name) == ".jpg")) fs::remove(fs::join(folder(dir), e.name));   // картинки прошлой ночи
  game::Settings cfg; game::loadSettings(dir, cfg); if (!app::create(o.width, o.height, false, true, "Ночной оптимизатор", {})) return 1; if (!gpu::init(app::win, false)) return 2; rnd::init(); classdb::init(); b.view = rnd::newView(); rnd::resize(b.view, o.width, o.height);
  std::vector<std::string> levels, lua; if (!o.scene.empty()) levels.push_back(o.scene); else { if (!cfg.mainScene.empty()) levels.push_back(cfg.mainScene); std::vector<std::string> f; scan(dir, ".tscn", f); for (auto& p : f) if (project::res(p) != cfg.mainScene && playable(p)) levels.push_back(project::res(p)); }
  scan(dir, ".lua", lua); for (auto& p : lua) fs::readText(p, b.scripts[p]);
  const std::time_t now = std::time(nullptr); char when[32]; std::strftime(when, sizeof when, "%d.%m.%Y %H:%M", std::localtime(&now)); b.rep.when = when; bool first = true; for (auto& s : levels) { if (b.over()) break; b.level(s, first); first = false; }
  b.rep.finished = true; b.flush(); b.tell("готово", 1, 1); printf("Ночной оптимизатор: уровней %zu, проверок %d, предложений %zu, %.1f мин\n", b.rep.scenes.size(), b.rep.tests, b.rep.list.size(), b.rep.minutes);
  for (auto& f : b.rep.list) { printf("  %-60s %+.2f мс (± %.2f), процессор %+.2f, %s", title(f.kind, f.param, (int)f.changes.size()).c_str(), -f.gpu, f.noise, -f.cpu, f.same ? "разницы не видно" : ""); if (!f.same) printf("меняется %.2f %%, до %.1f", f.seen, f.peak); printf("\n"); } fflush(stdout);
  gpu::waitIdle(); gpu::savePipelineCache(); b.R.reset(); return 0;
}
// проверка мерки различий: шум и сдвиг яркости ниже порога не видны, пропавшая тень — видна
int test() {
  int bad = 0, n = 0; auto check = [&](bool ok, const char* w) { n++; bad += !ok; printf("  %s %s\n", ok ? "[ OK ]" : "[ НЕТ ]", w); }; const int w = 320, h = 180; std::vector<uint8_t> a(w * h * 4, 255), b; for (int i = 0; i < w * h; i++) for (int c = 0; c < 3; c++) a[i * 4 + c] = (uint8_t)(120 + (i % w) / 8);
  check(compare(a, a, w, h, 3).seen == 0, "одинаковые картинки"); b = a; for (int i = 0; i < w * h; i += 97) b[i * 4 + 1] ^= 4; { Diff d = compare(a, b, w, h, 3); check(d.seen == 0 && d.peak < 3, "редкий шум в одну точку не виден"); }
  b = a; for (auto& x : b) x = (uint8_t)std::min(255, x + 2); { Diff d = compare(a, b, w, h, 3); check(d.seen == 0, "сдвиг яркости на 2 из 255 не виден"); } b = a; for (int y = 60; y < 80; y++) for (int x = 100; x < 130; x++) for (int c = 0; c < 3; c++) b[(y * w + x) * 4 + c] -= 25; { Diff d = compare(a, b, w, h, 3); check(d.seen > .8f && d.peak > 15, "пропавшая тень видна"); }
  { Report r, q; r.when = "сегодня"; Finding f; f.kind = "shadow"; f.gpu = 1.8f; f.same = true; f.changes.push_back({"res://a.tscn", "Зал/Лампа «1»", "shadow_enabled", Var::Bool(true), Var::Bool(false)}); r.list.push_back(f); const std::string d = fs::join(fs::configDir(), "night_test"); save(d, r); check(load(d, q) && q.list.size() == 1 && q.list[0].changes[0].node == "Зал/Лампа «1»" && q.list[0].changes[0].to == Var::Bool(false) && std::fabs(q.list[0].gpu - 1.8f) < 1e-4f, "отчёт читается обратно"); }
  printf("Ночной оптимизатор: проверок %d, ошибок %d\n", n, bad); return bad ? 1 : 0;
}
}
