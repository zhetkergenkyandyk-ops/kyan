// Quanta Engine — точка входа.
//   quanta                       менеджер проектов → редактор
//   quanta --path <папка>        открыть проект в редакторе
//   quanta --run <папка>         запустить игру проекта
//   экспортированная игра        (пак встроен в exe или лежит рядом как .pck) — сразу игра
// Проверка без окна: --shot файл.png --frames N [--ws 0..3] [--play] [--select путь] [--script res://x.lua] [--demo папка]
// Замер физики (без окна): --bench-physics N [--bench-steps 360]; проверка физики опытами: --phys-test
// Замер частиц: --bench … --bench-particles N [--bench-particles-cpu] (облако из N частиц на видеокарте или на процессоре)
// Замер: --bench N [--bench-objects 1500] [--bench-lights 128] [--bench-size 1280x720] [--bench-scale 0.67] [--bench-static] [--bench-lamp-shadows] [--bench-night] [--bench-fx] [--bench-city] [--bench-quality 0..5] [--bench-no-occlusion] [--shot файл.png]
// Стартовая сцена в редакторе (для снимков): --starter 0..5, открыть сцену проекта: --open res://x.tscn
// Качество вьюпорта редактора и замера: --quality 0..5 (4 — «Ультра (RT)»: тени, отражения и непрямой свет лучами; 5 — «Кино»)
// Вьюпорт: --stats (статистика кадра: ЦП, GPU, что ограничивает кадр), --view-scale 0.5..2 (масштаб рендера; 0 — «Авто»)
// Консольные команды (.vzm, .nsub): см. cli.h — --vzm2glb, --vzm-list, --vzm-extract, --nsub-build, --nsub2glb, --nsub-check, --model2glb (FBX/OBJ/… → .glb), --model-formats
#include "core/util.h"
#include "platform/app.h"
#include "gfx/vk.h"
#include "render/renderer.h"
#include "render/mesh.h"
#include "scene/node.h"
#include "scene/world.h"
#include "scene/particles.h"
#include "editor/ui.h"
#include "editor/editor.h"
#include "editor/ed.h"
#include "editor/i18n.h"
#include "editor/ed.h"
#include "game/runtime.h"
#include "game/night.h"
#include "game/audio.h"
#include "core/jobs.h"
#include "gfx/res.h"
#include <fstream>
#include <filesystem>
#include "cli.h"
#include <GLFW/glfw3.h>
#include <stb_image.h>
#include <stb_image_write.h>
#include <cstring>
#include <chrono>
#include "editor/sense.h"
#include "editor/gen_logo.inc"
const unsigned char* quantaAppIcon(size_t* n) { *n = sizeof kAppIcon256; return kAppIcon256; }   // значок для APK

#ifdef _WIN32
// ноутбуки с двумя видеокартами (NVIDIA Optimus, AMD PowerXpress): драйвер запускает программу на дискретной видеокарте,
// а не на встроенной — иначе кадров мало, а «большая» видеокарта простаивает
extern "C" { __declspec(dllexport) unsigned long NvOptimusEnablement = 1; __declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1; }
#endif

static void setWindowIcon() {
  std::vector<GLFWimage> imgs; std::vector<stbi_uc*> px;
  for (int i = 0; i < 6; i++) { int w, h, c; stbi_uc* p = stbi_load_from_memory(kAppIcons[i], (int)kAppIconSizes[i], &w, &h, &c, 4); if (!p) continue; px.push_back(p); imgs.push_back({w, h, p}); }
  if (!imgs.empty()) glfwSetWindowIcon(app::win, (int)imgs.size(), imgs.data());
  for (auto* p : px) stbi_image_free(p);
}
static void saveShot(gpu::Image& img, const std::string& shot) {
  std::vector<uint8_t> px; gpu::readback(img, px);
  for (size_t i = 3; i < px.size(); i += 4) px[i] = 255;
  stbi_write_png(shot.c_str(), img.w, img.h, 4, px.data(), img.w * 4); logf("Снимок: %s", shot.c_str());
}
// заставка при запуске редактора: логотип, версия и что сейчас грузится (пока создаются конвейеры рендера и открывается проект)
static void splash(gpu::Image& uiImg, const char* status, float progress) {
  for (int k = 0; k < 2; k++) {                          // два кадра: картинка точно попадает на экран при двойной буферизации
    app::poll(0); if (app::minimized()) return;
    VkCommandBuffer c = gpu::beginFrame(); int sw, sh; gpu::resized(sw, sh);
    if ((int)uiImg.w != sw || (int)uiImg.h != sh) { gpu::waitIdle(); gpu::destroy(uiImg); uiImg = gpu::image(sw, sh, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT); }
    ui::newFrame();
    ImDrawList* dl = ImGui::GetForegroundDrawList(); ImVec2 W = ImGui::GetIO().DisplaySize; float s = ui::scale();
    dl->AddRectFilledMultiColor({0, 0}, W, IM_COL32(16, 26, 44, 255), IM_COL32(16, 26, 44, 255), IM_COL32(7, 11, 20, 255), IM_COL32(7, 11, 20, 255));
    ui::Icon lg = ui::icon("LogoFull"); float lw = std::min(300 * s, W.y * .42f), lh = lg.ok ? lw * lg.h / std::max(lg.w, 1.f) : lw;
    float textH = 70 * s, y0 = (W.y - lh - textH) * .5f; ImVec2 ctr{W.x * .5f, y0 + lh * .42f};
    for (int i = 0; i < 24; i++) dl->AddCircleFilled(ctr, lw * (1.05f - i * .035f), IM_COL32(54, 150, 245, 4), 64);   // мягкое свечение за эмблемой
    if (lg.ok) dl->AddImage(lg.tex, {(W.x - lw) * .5f, y0}, {(W.x + lw) * .5f, y0 + lh}, lg.uv0, lg.uv1);
    auto center = [&](const char* t, float y, ImU32 col) { ImVec2 ts = ImGui::CalcTextSize(t); dl->AddText({(W.x - ts.x) * .5f, y}, col, t); };
    float y = y0 + lh + 18 * s;
    center("2.0  ·  Vulkan 1.3", y, IM_COL32(130, 140, 160, 255));
    float bw = 220 * s, bx = (W.x - bw) * .5f, by = y + 30 * s;                         // полоска загрузки: доля — сколько шагов уже пройдено
    dl->AddRectFilled({bx, by}, {bx + bw, by + 3 * s}, IM_COL32(255, 255, 255, 22), 2 * s);
    dl->AddRectFilledMultiColor({bx, by}, {bx + bw * progress, by + 3 * s}, ui::col::accent, ui::col::accent2, ui::col::accent2, ui::col::accent);
    center(status, by + 12 * s, IM_COL32(200, 208, 222, 255));
    ui::render(c, uiImg, {0, 0, 0, 1});
    gpu::endFrame(uiImg);
  }
}
// настройка редактора из editor_settings.cfg (до создания окна и Vulkan): пусто — нет такой
static std::string readEdPref(const char* key) {
  std::string cfg, k = std::string(key) + " = "; if (!fs::readText(fs::join(fs::configDir(), "editor_settings.cfg"), cfg)) return "";
  size_t p = cfg.find(k); while (p != std::string::npos && p > 0 && cfg[p - 1] != '\n') p = cfg.find(k, p + 1);
  if (p == std::string::npos) return ""; size_t e = cfg.find('\n', p); std::string v = cfg.substr(p + k.size(), e == std::string::npos ? std::string::npos : e - p - k.size());
  while (!v.empty() && (v.back() == '\r' || v.back() == ' ')) v.pop_back(); return v;
}
static float readUiScale() { std::string v = readEdPref("ui_scale"); float s = v.empty() ? 0.f : (float)atof(v.c_str()); return s >= .5f && s <= 3 ? s : 0.f; }

// ровный шаг времени: кадр, пришедший почти в срок, получает ровно период (или целое число периодов, если кадр пропущен) —
// движение не дрожит от неточности часов и ожиданий. Набежавшая разница с настоящим временем возвращается понемногу (до 5% периода за кадр)
static double pacedDt(double raw, double per) {
  static double debt = 0; double k = std::round(raw / per), dt = raw;
  if (k >= 1 && k <= 4 && std::fabs(raw - k * per) < per * .2) dt = k * per;
  debt += raw - dt; double fix = std::min(std::max(debt, -per * .05), per * .05); dt += fix; debt -= fix;
  if (std::fabs(debt) > per * 4) { dt += debt; debt = 0; }   // слишком разошлись (долгий кадр) — вернуть сразу
  return std::max(dt, 0.0);
}
// ---------------- игра (экспорт или --run) ----------------
static int s_quitAfter = 0;   // --quit-after N: выйти после N кадров и напечатать ровность кадра (проверка ограничителя в обычном окне)
static int runGame(const std::string& dir, const std::string& shot, int frames, bool hidden) {
  project::dir = dir; game::Settings cfg; game::loadSettings(dir, cfg);
  if (!app::create(cfg.width, cfg.height, cfg.fullscreen && shot.empty(), hidden, cfg.name.c_str(), {cfg.resizable, cfg.borderless, cfg.alwaysOnTop, cfg.maximized, cfg.minWidth, cfg.minHeight, cfg.windowOpacity})) return 1;
  setWindowIcon(); gpu::wantGpu = cfg.gpuIndex; gpu::preferIntegrated = cfg.gpuSaver; gpu::queueDepth = std::min(std::max(cfg.gpuQueue, 1), 3); texMaxSize = cfg.texMax; jobs::setThreads(cfg.workers); audio::configure(cfg.sampleRate, cfg.audioLatency);
  if (cfg.logFile) { const std::string d = fs::join(fs::configDir(), "logs"); fs::mkdirs(d); std::string nm = cfg.name; for (char& c : nm) if (std::strchr("/\\:*?\"<>|", c)) c = '_'; static std::ofstream lf(std::filesystem::u8path(fs::join(d, nm + ".log")), std::ios::trunc); lf << cfg.name << " " << cfg.version << "\n"; logSink([](LogLevel, const std::string& s) { lf << s << std::endl; }); }
  if (!gpu::init(app::win, cfg.frameLimit == -1 || cfg.frameLimit == -2)) return 2;   // -2: синхронизация + ограничение чуть ниже частоты монитора (G-Sync/FreeSync)
  if (!hidden) { app::tuneForGames(true); bool slow = false; std::string pp = app::powerPlan(&slow);
    if (!pp.empty()) logf(slow ? "Электропитание: %s — для ровного кадра (1%% low) лучше «Высокая производительность»" : "Электропитание: %s", pp.c_str()); }
  rnd::init(); classdb::init();
  if (!ui::init(app::win, 1.f, "")) return 3;
  game::hud::font = ui::fontHud;
  rnd::View* view = rnd::newView(); gpu::Image uiImg;
  auto R = std::make_unique<game::Runtime>(); R->cfg = cfg; R->embedded = false;
  std::string err; std::unique_ptr<Node> sc;
  if (!cfg.mainScene.empty()) sc = loadSceneFile(project::abs(cfg.mainScene), &err);
  std::string fatal = sc ? "" : (cfg.mainScene.empty() ? "В проекте не выбрана главная сцена." : "Не удалось загрузить " + cfg.mainScene + ": " + err);
  if (sc) R->start(std::move(sc), cfg.mainScene);
  int f = 0; double last = app::time(), refresh = app::refreshRate(), refreshAt = last;
  const bool passEnv = getenv("QUANTA_PASSES") != nullptr; std::vector<std::pair<std::string, double>> passes; int passCnt = 0; double gpuSum = 0;
  while (!app::shouldClose()) {
    app::poll(); if (app::minimized()) { app::waitEvents(.1); continue; }
    double now = app::time(), raw = std::min(now - last, .1); last = now;
    if (now - refreshAt > 2) { refresh = app::refreshRate(); refreshAt = now; }   // окно могли перенести на другой монитор
    // ограничение: N кадров, или на 3 ниже частоты монитора (с G-Sync/FreeSync так нет ни задержки синхронизации, ни разрывов)
    const game::Settings& cfg = R->cfg;   // скрипт мог поменять настройки
    const bool away = !hidden && cfg.unfocusedFps > 0 && !app::focused();
    double cap = away ? cfg.unfocusedFps : cfg.frameLimit > 0 ? cfg.frameLimit : cfg.frameLimit == -2 ? std::max(refresh - 3, 24.0) : 0;
    double per = cap > 0 ? 1 / cap : cfg.frameLimit == -1 ? 1 / refresh : 0;
    // запись кадров (ролики для сайта): QUANTA_RECORD=папка, QUANTA_RECORD_FPS=30, QUANTA_RECORD_SKIP=прогрев без записи
    static const char* recDir = getenv("QUANTA_RECORD"); static const int recFps = getenv("QUANTA_RECORD_FPS") ? std::max(1, atoi(getenv("QUANTA_RECORD_FPS"))) : 30;
    static const int recSkip = getenv("QUANTA_RECORD_SKIP") ? atoi(getenv("QUANTA_RECORD_SKIP")) : 0;
    float dt = (float)(cfg.framePacing && per > 0 ? pacedDt(raw, per) : raw); if (hidden) dt = recDir ? 1.f / recFps : 1 / 60.f;
    VkCommandBuffer c = gpu::beginFrame(); int sw, sh; gpu::resized(sw, sh);
    if ((int)uiImg.w != sw || (int)uiImg.h != sh) { gpu::waitIdle(); gpu::destroy(uiImg); uiImg = gpu::image(sw, sh, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT); }
    ui::newFrame();
    ImDrawList* dl = ImGui::GetBackgroundDrawList(); ImVec2 sz = ImGui::GetIO().DisplaySize;
    if (fatal.empty()) {
      game::Runtime::FrameIn fi; fi.pos = {0, 0}; fi.size = sz; fi.focused = glfwGetWindowAttrib(app::win, GLFW_FOCUSED) || hidden; fi.hovered = true; fi.dt = dt;
      R->update(fi); if (R->quit) break;
      { static const bool perfEnv = getenv("QUANTA_PERF") != nullptr; static double perfAt = 0;   // QUANTA_PERF=1: раз в секунду — на что уходит кадр
        if (perfEnv && now - perfAt > 1) { perfAt = now; logf("%s", R->perfLine().c_str()); } }
      rnd::resize(view, std::max(1, (int)sz.x), std::max(1, (int)sz.y)); R->render(c, view, 0, dt);
      dl->AddImage(ui::tex(rnd::viewTex(view)), {0, 0}, sz); R->drawHud(dl, {0, 0}, sz);
      if (cfg.frameStats) { ImDrawList* fg = ImGui::GetForegroundDrawList(); float hgt = ui::frameStats(fg, {12, 10}, 1.f);   // «Статистика кадра» из настроек проекта
        std::string pl = R->perfLine(); ImVec2 ts = ImGui::CalcTextSize(pl.c_str()); ImVec2 p{12, 10 + hgt + 6};   // на что уходит кадр и что его ограничивает
        fg->AddRectFilled({p.x - 4, p.y - 2}, {p.x + ts.x + 4, p.y + ts.y + 2}, IM_COL32(20, 22, 28, 170), 3); fg->AddText(p, IM_COL32(200, 230, 255, 255), pl.c_str()); }
      if (cfg.polyCounter) { auto ps = rnd::viewStats(view); ui::polyCounter(ImGui::GetForegroundDrawList(), sz, ps.tris, ps.sceneTris, 1.f); }   // счётчик полигонов — правый нижний угол
    } else { dl->AddRectFilled({0, 0}, sz, IM_COL32(20, 22, 28, 255)); dl->AddText({40, 40}, IM_COL32(255, 140, 140, 255), fatal.c_str()); }
    ui::render(c, uiImg, {0, 0, 0, 1});
    gpu::endFrame(uiImg); meshes::nextFrame(); world::tick();
    if (!hidden && cap > 0) app::pace(cap);   // «Не больше N кадров» или «на 3 ниже частоты монитора» из настроек проекта
    static std::vector<double> paceT; if (s_quitAfter > 0) paceT.push_back(app::time());   // проверка: моменты начала кадров после ограничителя
    if (shot.empty()) f++;
    if (passEnv && !shot.empty() && f >= frames / 2) {   // QUANTA_PASSES=1: время проходов GPU (вторая половина кадров)
      for (auto& m : gpu::gpuMarks()) { bool found = false; for (auto& p : passes) if (p.first == m.first) { p.second += m.second; found = true; break; } if (!found) passes.push_back({m.first, m.second}); }
      passCnt++; gpuSum += gpu::gpuMs();
    }
    if (passEnv) { auto st = rnd::lastStats(); if (st.vsmReq || st.vsmPages) printf("кадр %d: вирт. тени — запрошено %d, готово %d, нарисовано %d, смещение %.2f, подвижных в своей карте %d\n", f, st.vsmReq, st.vsmPages, st.vsmDrawn, st.vsmBias, st.vsmDynObjs); }
    if (s_quitAfter > 0 && f + 1 >= s_quitAfter && shot.empty()) { auto L = gpu::frameLows();
      printf("Кадры: %.1f к/с, 1%% low %.1f, 0,1%% low %.1f, худший %.2f мс (%d кадров)\n", L.avgFps, L.low1, L.low01, L.maxMs, L.n);
      float v[1024]; int n = gpu::frameHistory(v, 1024); double mn = 1e9, mx = 0, sum = 0, sq = 0; for (int i = 8; i < n; i++) { mn = std::min(mn, (double)v[i]); mx = std::max(mx, (double)v[i]); sum += v[i]; sq += v[i] * v[i]; }
      if (n > 9) { double m = sum / (n - 8); printf("Время кадра: среднее %.3f мс, от %.3f до %.3f, разброс (σ) %.3f мс\n", m, mn, mx, std::sqrt(std::max(sq / (n - 8) - m * m, 0.0))); }
      if (paceT.size() > 20) { double a = 1e9, b = 0, sm = 0, sq2 = 0; int k = 0;
        for (size_t i = 11; i < paceT.size(); i++) { double d = (paceT[i] - paceT[i - 1]) * 1000; a = std::min(a, d); b = std::max(b, d); sm += d; sq2 += d * d; k++; }
        double m = sm / k; printf("Начало кадров (после ограничителя): среднее %.4f мс, от %.4f до %.4f, разброс (σ) %.4f мс\n", m, a, b, std::sqrt(std::max(sq2 / k - m * m, 0.0))); }
      fflush(stdout); break; }
    if (recDir && hidden && f >= recSkip) { gpu::waitIdle(); char nm[64]; snprintf(nm, sizeof nm, "/f%05d.png", f - recSkip); saveShot(uiImg, std::string(recDir) + nm); }
    if (!shot.empty() && ++f >= frames) { gpu::waitIdle(); saveShot(uiImg, shot);
      auto L = gpu::frameLows(); printf("Кадры: %.1f к/с, 1%% low %.1f, 0,1%% low %.1f, худший %.2f мс (%d кадров)\n", L.avgFps, L.low1, L.low01, L.maxMs, L.n); fflush(stdout); break; }
  }
  if (passCnt) { printf("GPU: %.2f мс/кадр (%d кадров)\n", gpuSum / passCnt, passCnt); for (auto& p : passes) printf("  %-24s %8.2f мс\n", p.first.c_str(), p.second / passCnt); fflush(stdout); }
  gpu::waitIdle(); gpu::savePipelineCache(); R.reset(); return 0;
}


// ---------------- замер производительности (--bench) ----------------
// Тяжёлая сцена: n объектов (кубы, шары, цилиндры с разными материалами) в группах, k точечных огней, солнце с тенями,
// SSAO, SSR, свечение, туман. Камера облетает сцену. Печатает среднее время ЦП/GPU и разбивку GPU по проходам.
static bool s_benchCity = false; static int s_benchQ = 2;
static int s_benchParts = 0; static bool s_benchPartsCPU = false;   // --bench-particles N [--bench-particles-cpu]: облако частиц в центре (на видеокарте или на процессоре)   // --bench-city: кварталы высоких домов, камера идёт по улице (проверка отсечения закрытых)
static std::unique_ptr<Node> benchScene(int n, int k, bool lampShadows, bool night, bool fx) {
  auto root = makeNode("Node3D", "Bench");
  auto env = makeNode("WorldEnvironment", "Окружение");
  env->set("ssao_enabled", Var::Bool(true)); env->set("ssr_enabled", Var::Bool(true)); env->set("glow_enabled", Var::Bool(true)); env->set("fog_enabled", Var::Bool(true));
  env->set("fog_density", Var::Float(.004f)); env->set("tonemap_mode", Var::Int(4));
  if (fx) {   // --bench-fx: всё новое сразу (лучи света, непрямой свет, облака, размытие движения)
    env->set("volumetric_fog_enabled", Var::Bool(true)); env->set("volumetric_fog_density", Var::Float(.02f)); env->set("ssil_enabled", Var::Bool(true));
    env->set("background_mode", Var::Int(2)); env->set("sky_type", Var::Int(1)); env->set("clouds_enabled", Var::Bool(true)); env->set("motion_blur", Var::Float(.5f));
    env->set("dof_enabled", Var::Bool(true)); env->set("dof_focus_distance", Var::Float(28)); env->set("dof_blur_amount", Var::Float(.6f));
  }
  root->add(std::move(env));
  auto sun = makeNode("DirectionalLight3D", "Солнце"); sun->set("rotation", Var::Vec3({-40 * PI / 180, -30 * PI / 180, 0})); sun->set("shadow_enabled", Var::Bool(true));
  if (night) sun->set("light_energy", Var::Float(0)); root->add(std::move(sun));
  auto gr = makeNode("MeshInstance3D", "Земля"); gr->set("mesh", Var::Int(5)); gr->set("plane_size", Var::Vec2(160, 160)); gr->set("albedo_color", Var::Color({.45f, .47f, .5f, 1})); gr->set("roughness", Var::Float(.6f)); root->add(std::move(gr));
  const vec4 cols[8] = {{.9f, .3f, .25f, 1}, {.25f, .6f, .9f, 1}, {.95f, .8f, .3f, 1}, {.3f, .8f, .4f, 1}, {.8f, .8f, .82f, 1}, {.6f, .35f, .85f, 1}, {.95f, .55f, .2f, 1}, {.2f, .2f, .22f, 1}};
  int side = std::max(1, (int)std::ceil(std::sqrt((float)n))); float step = 2.6f; uint32_t rng = 12345;
  auto rnd01 = [&]() { rng = rng * 1664525u + 1013904223u; return (rng >> 8) / 16777216.f; };
  Node* group = nullptr; int made = 0;
  for (int z = 0; z < side && made < n; z++) for (int x = 0; x < side && made < n; x++, made++) {
    if (made % 64 == 0) { auto g = makeNode("Node3D", "Группа"); group = root->add(std::move(g)); }
    auto m = makeNode("MeshInstance3D", "Объект"); int kind = made % 3; m->set("mesh", Var::Int(kind == 0 ? 1 : kind == 1 ? 2 : 4));
    m->set("position", Var::Vec3({(x - side * .5f) * step, kind == 1 ? .5f : .5f + rnd01() * .6f, (z - side * .5f) * step}));
    m->set("rotation", Var::Vec3({0, rnd01() * 6.28f, 0}));
    int mi = made % 8; m->set("albedo_color", Var::Color(cols[mi])); m->set("roughness", Var::Float(mi == 4 ? .15f : .55f)); m->set("metallic", Var::Float(mi == 4 ? 1.f : 0.f));
    group->add(std::move(m));
  }
  if (s_benchParts > 0) {
    auto p = makeNode(s_benchPartsCPU ? "CPUParticles3D" : "GPUParticles3D", "Частицы"); p->set("position", Var::Vec3({0, 3, 0})); p->set("amount", Var::Int(s_benchParts));
    p->set("lifetime", Var::Float(1)); p->set("randomness", Var::Float(0)); p->set("emission_shape", Var::Int(1)); p->set("emission_radius", Var::Float(6)); p->set("spread", Var::Float(3.1416f));
    p->set("initial_velocity_min", Var::Float(.5f)); p->set("initial_velocity_max", Var::Float(2)); p->set("gravity", Var::Vec3({0, -.5f, 0}));
    p->set("scale_start", Var::Float(.08f)); p->set("scale_end", Var::Float(.02f)); root->add(std::move(p));
  }
  if (s_benchCity) for (int bz = -4; bz <= 4; bz++) for (int bx = -4; bx <= 4; bx++) {
    auto b = makeNode("MeshInstance3D", "Дом"); float hgt = 6 + rnd01() * 14; b->set("mesh", Var::Int(1)); b->set("size", Var::Vec3({9, hgt, 9}));
    b->set("position", Var::Vec3({bx * 13.f, hgt * .5f, bz * 13.f})); b->set("albedo_color", Var::Color({.7f, .68f, .64f, 1})); b->set("roughness", Var::Float(.8f)); root->add(std::move(b));
  }
  for (int i = 0; i < k; i++) {
    auto l = makeNode("OmniLight3D", "Огонь"); float a = rnd01() * 6.28f, r = rnd01() * side * step * .5f;
    l->set("position", Var::Vec3({std::cos(a) * r, 1.2f + rnd01(), std::sin(a) * r})); l->set("omni_range", Var::Float(5 + rnd01() * 4)); l->set("light_energy", Var::Float(2));
    l->set("light_color", Var::Color({.5f + rnd01() * .5f, .5f + rnd01() * .5f, .5f + rnd01() * .5f, 1})); l->set("shadow_enabled", Var::Bool(lampShadows));
    if (night) l->set("light_energy", Var::Float(8)); root->add(std::move(l));
  }
  return root;
}
static int runBench(int frames, int n, int k, int w, int h, const std::string& shot, bool still, bool lampShadows, bool night, float rscale, bool fx) {
  if (!app::create(w, h, false, true, "Quanta Bench")) return 1;
  if (!gpu::init(app::win, false)) return 2;
  rnd::init(); classdb::init();
  std::unique_ptr<Node> sc = benchScene(n, k, lampShadows, night, fx);
  rnd::View* view = rnd::newView(); rnd::setScale(view, rscale); rnd::setQuality(view, s_benchQ); rnd::resize(view, w, h);
  { game::Settings cs; game::loadSettings("", cs); rnd::setTuning(cs.tune); }   // замер с любыми настройками: --set rendering/…=…
  if (getenv("QUANTA_REFERENCE")) { rnd::Tuning t; t.rtReference = true; t.rtGiRays = t.rtReflRays = 4; rnd::setTuning(t); }   // QUANTA_REFERENCE=1: эталон полными путями
  world::Frame fr; int warm = 20; double sCollect = 0, sRender = 0, sFrame = 0, sGpu = 0; int cnt = 0;
  std::vector<std::pair<std::string, double>> passes; rnd::Stats st;
  for (int f = 0; f < warm + frames; f++) {
    app::poll(); static const bool apart = getenv("QUANTA_BENCH_SYNC") != nullptr; if (apart) gpu::waitIdle();   // QUANTA_BENCH_SYNC=1: процессор и видеокарта — по очереди (для замера, когда видеокарту изображает процессор)
    auto t0 = std::chrono::steady_clock::now();
    VkCommandBuffer c = gpu::beginFrame();
    if (s_benchParts > 0) particles::step(sc.get(), 1 / 60.f);
    world::collect(sc.get(), fr, nullptr);
    auto t1 = std::chrono::steady_clock::now();
    float t = still ? 0.f : f / 60.f; rnd::Camera cam; cam.pos = {std::cos(t * .3f) * 30, 14, std::sin(t * .3f) * 30}; cam.view = lookAt(cam.pos, {0, 0, 0}, {0, 1, 0});
    if (s_benchCity) { cam.pos = {6.5f, 1.8f, 40.f - t * 6.f}; cam.view = lookAt(cam.pos, cam.pos + vec3(.25f, -.04f, -1), {0, 1, 0}); }
    rnd::render(c, view, 0, cam, fr.draws, fr.lights, fr.sun, fr.env, t, 1 / 60.f, rnd::Overlay(), &fr.emitters, &fr.slotId);
    auto t2 = std::chrono::steady_clock::now();
    gpu::endFrame(*rnd::viewImage(view)); meshes::nextFrame(); world::tick();
    auto t3 = std::chrono::steady_clock::now();
    if (f >= warm) {
      cnt++; auto ms = [](auto a, auto b) { return std::chrono::duration<double, std::milli>(b - a).count(); };
      sCollect += ms(t0, t1); sRender += ms(t1, t2); sFrame += ms(t0, t3); sGpu += gpu::gpuMs(); st = rnd::lastStats();
      const auto& mk = gpu::gpuMarks();
      for (auto& m : mk) { bool found = false; for (auto& p : passes) if (p.first == m.first) { p.second += m.second; found = true; break; } if (!found) passes.push_back({m.first, m.second}); }
    }
  }
  gpu::waitIdle(); gpu::savePipelineCache();
  printf("\n=== Quanta bench: %dx%d (рендер %d%%), объектов %d, огней %d, кадров %d, камера %s%s%s, качество %d ===\n", w, h, (int)std::lround(rscale * 100), n, k, cnt, still ? "стоит" : "летит", fx ? ", все эффекты" : "", s_benchCity ? ", город" : "", s_benchQ);
  printf("  кадр (всего):          %8.2f мс\n", sFrame / cnt);
  printf("  сбор сцены (ЦП):       %8.2f мс\n", sCollect / cnt);
  printf("  запись команд (ЦП):    %8.2f мс\n", sRender / cnt);
  printf("  GPU:                   %8.2f мс\n", sGpu / cnt);
  printf("  вызовов отрисовки: %d (тени %d), объектов в кадре: %d, скрыто другими: %d, треугольников: %d\n", st.draws, st.shadowDraws, st.objects, st.occluded, st.tris);
  printf("  каскадов перерисовано: %d из 4, ламп с тенями: %d (граней перерисовано %d)\n", st.cascadesDrawn, st.lightShadows, st.lightShadowsDrawn);
  if (s_benchParts > 0) printf("  частицы (%s): %d, живых на видеокарте: %d\n", s_benchPartsCPU ? "процессор" : "видеокарта", s_benchParts, st.particles);
  for (auto& p : passes) { int cps = 0; for (unsigned char ch : p.first) if ((ch & 0xC0) != 0x80) cps++; printf("    %s%*s %8.3f мс\n", p.first.c_str(), std::max(0, 20 - cps), "", p.second / cnt); }
  fflush(stdout);
  if (!shot.empty()) saveShot(*rnd::viewImage(view), shot);
  rnd::freeView(view); return 0;
}

// ---------------- замер физики (--bench-physics N [--bench-steps 360]) ----------------
// N твёрдых тел (ящики и шары, каждый четвёртый — шар) падают кучей на пол; печатает время сборки тел (sync) и шага (step) на ЦП.
// Без окна и видеокарты. Положения в конце — подпись, чтобы сравнивать результаты до и после оптимизаций.
static int runPhysBench(int n, int steps) {
  classdb::init();
  auto root = makeNode("Node3D", "Bench");
  { auto fl = makeNode("StaticBody3D", "Пол"); auto cs = makeNode("CollisionShape3D", "Форма"); cs->set("shape", Var::Int(0)); cs->set("size", Var::Vec3({400, 1, 400}));
    fl->add(std::move(cs)); fl->set("position", Var::Vec3({0, -.5f, 0})); root->add(std::move(fl)); }
  int side = std::max(1, (int)std::ceil(std::sqrt(n / 6.f))); uint32_t rng = 777;
  auto rnd01 = [&]() { rng = rng * 1664525u + 1013904223u; return (rng >> 8) / 16777216.f; };
  std::vector<Node*> bodies;
  for (int i = 0; i < n; i++) {
    int x = i % side, z = (i / side) % side, y = i / (side * side); bool ball = i % 4 == 3;
    auto b = makeNode("RigidBody3D", ball ? "Мяч" : "Ящик"); auto cs = makeNode("CollisionShape3D", "Форма");
    cs->set("shape", Var::Int(ball ? 1 : 0)); if (ball) cs->set("radius", Var::Float(.45f)); else cs->set("size", Var::Vec3({.9f, .9f, .9f}));
    b->add(std::move(cs)); b->set("position", Var::Vec3({(x - side * .5f) * 1.25f + rnd01() * .2f, .6f + y * 1.15f, (z - side * .5f) * 1.25f + rnd01() * .2f}));
    bodies.push_back(root->add(std::move(b)));
  }
  phys::World w; double tSync = 0, tStep = 0, tLast = 0; int lastN = std::min(steps, 120);
  auto ms = [](auto a, auto b) { return std::chrono::duration<double, std::milli>(b - a).count(); };
  for (int s = 0; s < steps; s++) {
    auto t0 = std::chrono::steady_clock::now(); w.sync(root.get());
    auto t1 = std::chrono::steady_clock::now(); w.step(1 / 60.f);
    auto t2 = std::chrono::steady_clock::now(); tSync += ms(t0, t1); tStep += ms(t1, t2); if (s >= steps - lastN) tLast += ms(t0, t2);
  }
  double sig = 0; int awake = 0; for (Node* b : bodies) { vec3 p = b->global().pos(); sig += p.x * 1.3 + p.y * 7.1 + p.z * .7; if (length(b->v3("linear_velocity")) > .05f) awake++; }
  printf("\n=== Quanta bench physics: тел %d, шагов %d (1/60 с) ===\n", n, steps);
  printf("  sync (сборка тел):     %8.3f мс/шаг\n", tSync / steps);
  printf("  step (тела и области): %8.3f мс/шаг\n", tStep / steps);
  printf("  последние %d шагов:    %8.3f мс/шаг (куча улеглась)\n", lastN, tLast / lastN);
  printf("  подпись положений: %.4f, в движении: %d\n", sig, awake);
  printf("  потоков: %d, контактов: %d, цветов: %d, тел в расчёте: %d\n", w.lastLanes, w.contacts, w.colors, w.awake);
  fflush(stdout); return 0;
}


// ---------------- проверка физики (--phys-test): опыты с известным ответом ----------------
static int s_physPreset = 0;   // --phys-preset 1|2: «Точно» / «Очень точно» из настроек проекта
static void physPreset(phys::World& w, int& tps) {
  w.cfg = phys::Config(); tps = 60;
  if (s_physPreset == 1) { tps = 120; w.cfg.substeps = 8; w.cfg.iterations = 2; w.cfg.relaxIterations = 2; w.cfg.contactHz = 60; }
  if (s_physPreset == 2) { tps = 240; w.cfg.substeps = 16; w.cfg.iterations = 4; w.cfg.relaxIterations = 2; w.cfg.contactHz = 120; w.cfg.speculativeMargin = .01f; }
}
static int runPhysTest() {
  classdb::init(); int fails = 0;
  auto shape = [](int t, vec3 size, float r = .5f, float h = 2) { auto cs = makeNode("CollisionShape3D", "Shape"); cs->set("shape", Var::Int(t));
    if (t == 0) cs->set("size", Var::Vec3(size)); else { cs->set("radius", Var::Float(r)); cs->set("height", Var::Float(h)); } return cs; };
  auto floorOf = [&](Node* root, float fr, float bo, vec3 rot = {}) { auto fl = makeNode("StaticBody3D", "Floor"); fl->add(shape(0, {200, 1, 200}));
    fl->set("position", Var::Vec3({0, -.5f, 0})); fl->set("rotation", Var::Vec3(rot)); fl->set("friction", Var::Float(fr)); fl->set("bounce", Var::Float(bo)); return root->add(std::move(fl)); };
  auto rigid = [&](Node* root, int t, vec3 pos, vec3 size, float r = .5f) { auto b = makeNode("RigidBody3D", "Body"); b->add(shape(t, size, r, 2)); b->set("position", Var::Vec3(pos)); return root->add(std::move(b)); };
  auto run = [](phys::World& w, Node* root, float sec, const std::function<void(int)>& each = nullptr) { int tps; physPreset(w, tps); int n = (int)std::lround(sec * tps), k = tps / 60;
    for (int i = 0; i < n; i++) { w.sync(root); w.step(1.f / tps); if (each && (i + 1) % k == 0) each((i + 1) / k - 1); } };
  auto check = [&](const char* name, bool ok, const char* fmt, double a, double b = 0) { printf("  [%s] %-44s ", ok ? " OK " : "FAIL", name); printf(fmt, a, b); printf("\n"); if (!ok) fails++; };
  printf("\n=== Quanta: проверка физики%s ===\n", s_physPreset == 1 ? " («Точно»: 120 Гц, 8 подшагов)" : s_physPreset == 2 ? " («Очень точно»: 240 Гц, 16 подшагов)" : "");
  { // 1. упругий мяч: высота отскока ≈ e² · h
    auto root = makeNode("Node3D", "T"); floorOf(root.get(), .5f, .8f); Node* b = rigid(root.get(), 1, {0, 5.5f, 0}, {}, .5f); b->set("bounce", Var::Float(.8f)); b->set("linear_damp", Var::Float(0));
    phys::World w; float peak = 0; bool down = false;
    run(w, root.get(), 3, [&](int) { float y = b->global().pos().y - .5f; vec3 v = b->v3("linear_velocity"); if (v.y < -1) down = true; if (down && v.y > 0) peak = std::max(peak, y); });
    check("отскок мяча (e=0,8, с 5 м → ~3,2 м)", peak > 2.8f && peak < 3.5f, "%.2f м", peak); }
  { // 2. ящик ложится на пол и засыпает
    auto root = makeNode("Node3D", "T"); floorOf(root.get(), 1, 0); Node* b = rigid(root.get(), 0, {0, 2, 0}, {1, 1, 1}); b->set("bounce", Var::Float(0));
    phys::World w; int still = -1; run(w, root.get(), 4, [&](int i) { if (still < 0 && length(b->v3("linear_velocity")) < .001f && w.st(b).sleep >= 30) still = i; });
    float y = b->global().pos().y; check("ящик лёг на пол (y = 0,5)", std::fabs(y - .5f) < .02f, "y = %.3f", y);
    check("ящик заснул", still >= 0 && still < 200, "через %.2f с", still / 60.0); }
  { // 3. ящик, брошенный на ребро, опрокидывается и ложится гранью
    auto root = makeNode("Node3D", "T"); floorOf(root.get(), .6f, 0); Node* b = rigid(root.get(), 0, {0, 1.5f, 0}, {1, 1, 1}); b->set("rotation", Var::Vec3({.5f, 0, .7f}));
    phys::World w; run(w, root.get(), 5); mat4 G = b->global(); float up = std::max({std::fabs(G.col(0).y), std::fabs(G.col(1).y), std::fabs(G.col(2).y)});
    check("ящик на ребре опрокинулся на грань", up > .999f && std::fabs(G.pos().y - .5f) < .03f, "ось вверх %.4f, y = %.3f", up, G.pos().y); }
  { // 4. башня из 10 ящиков стоит
    auto root = makeNode("Node3D", "T"); floorOf(root.get(), .6f, 0); std::vector<Node*> bs;
    for (int i = 0; i < 10; i++) { Node* b = rigid(root.get(), 0, {0, .5f + i * 1.0f, 0}, {1, 1, 1}); b->set("bounce", Var::Float(0)); bs.push_back(b); }
    phys::World w; run(w, root.get(), 10); vec3 top = bs.back()->global().pos();
    check("башня из 10 ящиков за 10 с не упала", std::fabs(top.x) < .05f && std::fabs(top.z) < .05f && top.y > 9.3f, "верх: сдвиг %.3f м, y = %.2f", hypot2(top.x, top.z), top.y); }
  { // 5. трение на наклоне: tg 20° < μ — стоит, tg 45° > μ — скользит
    for (int k = 0; k < 2; k++) { float ang = k ? .785f : .349f;
      auto root = makeNode("Node3D", "T"); floorOf(root.get(), .8f, 0, {0, 0, ang});
      vec3 nrm(-std::sin(ang), std::cos(ang), 0); Node* b = rigid(root.get(), 0, nrm * .52f, {1, 1, 1}); b->set("rotation", Var::Vec3({0, 0, ang})); b->set("friction", Var::Float(.8f)); b->set("bounce", Var::Float(0));
      phys::World w; vec3 p0 = b->global().pos(); run(w, root.get(), 2); float d = length(b->global().pos() - p0);
      if (k == 0) check("ящик на склоне 20° (μ=0,8) стоит", d < .05f, "сдвиг %.3f м", d);
      else check("ящик на склоне 45° (μ=0,8) скользит", d > 2, "сдвиг %.2f м", d); } }
  { // 6. шар, пущенный скольжением, начинает катиться при v = 5/7 v0 (сплошной шар)
    auto root = makeNode("Node3D", "T"); floorOf(root.get(), .3f, 0); Node* b = rigid(root.get(), 1, {0, .5f, 0}, {}, .5f);
    b->set("friction", Var::Float(.3f)); b->set("bounce", Var::Float(0)); b->set("rolling_friction", Var::Float(0)); b->set("linear_damp", Var::Float(0)); b->set("angular_damp", Var::Float(0));
    b->set("linear_velocity", Var::Vec3({7, 0, 0})); phys::World w; run(w, root.get(), 2);
    float v = b->v3("linear_velocity").x, wz = b->v3("angular_velocity").z;
    check("шар: скольжение → качение, v = 5/7 v0 = 5,0", std::fabs(v - 5) < .15f, "v = %.2f м/с", v);
    check("шар катится без проскальзывания (v = ω·r)", std::fabs(v + wz * .5f) < .1f, "v - ωr = %.3f", v + wz * .5f); }
  { // 7. пуля 300 м/с не пролетает сквозь стену 10 см
    auto root = makeNode("Node3D", "T"); auto wl = makeNode("StaticBody3D", "Wall"); wl->add(shape(0, {.1f, 10, 10})); wl->set("position", Var::Vec3({5, 0, 0})); root->add(std::move(wl));
    Node* b = rigid(root.get(), 1, {0, 0, 0}, {}, .05f); b->set("gravity_scale", Var::Float(0)); b->set("linear_velocity", Var::Vec3({300, 0, 0}));
    phys::World w; run(w, root.get(), .5f); float x = b->global().pos().x;
    check("пуля 300 м/с не прошла сквозь стену 10 см", x < 5, "x = %.2f", x); }
  { // 8. свободное падение: за 1 с — 4,9 м
    auto root = makeNode("Node3D", "T"); Node* b = rigid(root.get(), 1, {0, 100, 0}, {}, .5f); b->set("linear_damp", Var::Float(0));
    phys::World w; run(w, root.get(), 1); float d = 100 - b->global().pos().y;
    check("свободное падение за 1 с (g·t²/2 = 4,9 м)", std::fabs(d - 4.9f) < .1f, "%.3f м", d); }
  { // 9. удар шаров: импульс сохраняется (равные массы, упругий — обмен скоростями)
    auto root = makeNode("Node3D", "T"); Node* a = rigid(root.get(), 1, {0, 0, 0}, {}, .5f), *c = rigid(root.get(), 1, {2, 0, 0}, {}, .5f);
    for (Node* q : {a, c}) { q->set("gravity_scale", Var::Float(0)); q->set("linear_damp", Var::Float(0)); q->set("bounce", Var::Float(1)); }
    a->set("linear_velocity", Var::Vec3({4, 0, 0})); phys::World w; run(w, root.get(), 1);
    float va = a->v3("linear_velocity").x, vc = c->v3("linear_velocity").x;
    check("упругий удар равных шаров: обмен скоростями", std::fabs(va) < .3f && std::fabs(vc - 4) < .3f, "v1 = %.2f, v2 = %.2f", va, vc);
    check("импульс сохраняется", std::fabs(va + vc - 4) < .05f, "сумма %.3f (было 4)", va + vc); }
  { // 10. момент силы: угловое ускорение = M / I (куб 1 м, 1 кг: I = 1/6)
    auto root = makeNode("Node3D", "T"); Node* b = rigid(root.get(), 0, {0, 0, 0}, {1, 1, 1}); b->set("gravity_scale", Var::Float(0)); b->set("angular_damp", Var::Float(0));
    phys::World w; w.sync(root.get()); w.applyImpulse(b, {}, {}, {0, 1, 0}); float wy = b->v3("angular_velocity").y;
    check("угловой импульс 1 Н·м·с куба 1 кг → ω = 6 рад/с", std::fabs(wy - 6) < .01f, "ω = %.3f", wy); }
  { // 11. капсула, брошенная наклонно, ложится на бок; ящик на ящике под углом сползает и ложится
    auto root = makeNode("Node3D", "T"); floorOf(root.get(), .6f, 0);
    Node* cp = rigid(root.get(), 2, {-4, 3, 0}, {}, .5f); cp->set("rotation", Var::Vec3({0, 0, 1.2f}));
    Node* b1 = rigid(root.get(), 0, {4, .5f, 0}, {1, 1, 1}); Node* b2 = rigid(root.get(), 0, {4.3f, 1.8f, 0}, {1, 1, 1}); b2->set("rotation", Var::Vec3({0, .4f, .5f}));
    phys::World w; run(w, root.get(), 6);
    float yc = cp->global().pos().y; mat4 G = b2->global(); float up = std::max({std::fabs(G.col(0).y), std::fabs(G.col(1).y), std::fabs(G.col(2).y)});
    check("капсула легла на бок: y = 0,5", std::fabs(yc - .5f) < .03f, "y = %.3f", yc);
    check("ящик на ящике лёг гранью", up > .995f, "ось вверх %.4f", up); }
  { // 12. слои столкновений: ящик со слоем 2 проходит сквозь пол со маской 1
    auto root = makeNode("Node3D", "T"); Node* fl = floorOf(root.get(), .6f, 0); fl->set("collision_mask", Var::Int(1)); fl->set("collision_layer", Var::Int(1));
    Node* b = rigid(root.get(), 0, {0, 2, 0}, {1, 1, 1}); b->set("collision_layer", Var::Int(2)); b->set("collision_mask", Var::Int(2));
    phys::World w; run(w, root.get(), 1.5f); float y = b->global().pos().y;
    check("слои: ящик другого слоя прошёл сквозь пол", y < -2, "y = %.2f", y); }
  { // 13. постоянная сила F = m·a: 2 Н на 1 кг без тяжести → за 1 с v = 2 м/с
    auto root = makeNode("Node3D", "T"); Node* b = rigid(root.get(), 0, {0, 0, 0}, {1, 1, 1}); b->set("gravity_scale", Var::Float(0)); b->set("linear_damp", Var::Float(0));
    b->set("constant_force", Var::Vec3({2, 0, 0})); phys::World w; run(w, root.get(), 1); float v = b->v3("linear_velocity").x;
    check("постоянная сила 2 Н, 1 кг: за 1 с v = 2 м/с", std::fabs(v - 2) < .02f, "v = %.3f", v); }
  { // 14. блокировка осей: ящик с запретом движения по Y висит
    auto root = makeNode("Node3D", "T"); Node* b = rigid(root.get(), 0, {0, 5, 0}, {1, 1, 1}); b->set("lock_linear_y", Var::Bool(true));
    phys::World w; run(w, root.get(), 1); float y = b->global().pos().y;
    check("блок оси Y: ящик не падает", std::fabs(y - 5) < .001f, "y = %.4f", y); }
  { // 15. конвейер: ящик на полу со скоростью поверхности 2 м/с разгоняется до 2 м/с
    auto root = makeNode("Node3D", "T"); Node* fl = floorOf(root.get(), 1, 0); fl->set("constant_linear_velocity", Var::Vec3({2, 0, 0}));
    Node* b = rigid(root.get(), 0, {0, .5f, 0}, {1, 1, 1}); b->set("friction", Var::Float(1)); b->set("bounce", Var::Float(0));
    phys::World w; run(w, root.get(), 2); float v = b->v3("linear_velocity").x;
    check("конвейер 2 м/с везёт ящик", std::fabs(v - 2) < .1f, "v = %.2f м/с", v); }
  { // 16. зона с заменой тяжести: внутри тяжесть направлена вверх
    auto root = makeNode("Node3D", "T"); auto ar = makeNode("Area3D", "Zone"); ar->add(shape(0, {20, 20, 20}));
    ar->set("gravity_space_override", Var::Int(2)); ar->set("gravity_direction", Var::Vec3({0, 1, 0})); ar->set("gravity", Var::Float(9.8f)); root->add(std::move(ar));
    Node* b = rigid(root.get(), 1, {0, 0, 0}, {}, .5f); b->set("linear_damp", Var::Float(0));
    phys::World w; run(w, root.get(), .5f); float vy = b->v3("linear_velocity").y;
    check("зона: тяжесть вверх, тело поднимается", vy > 4, "vy = %.2f м/с", vy); }
  auto joint = [](Node* parent, const char* type, vec3 localPos, const char* nodeB = "") { auto j = makeNode(type, type); j->set("position", Var::Vec3(localPos)); j->set("node_b", Var::Str(nodeB)); return parent->add(std::move(j)); };
  { // 17. маятник на петле: период малых колебаний T = 2π·√(L/g) = 2,007 с при L = 1 м
    auto root = makeNode("Node3D", "T"); float a0 = .1f; Node* b = rigid(root.get(), 1, {std::sin(a0), -std::cos(a0), 0}, {}, .05f);
    b->set("linear_damp", Var::Float(0)); b->set("angular_damp", Var::Float(0)); joint(b, "HingeJoint3D", -b->v3("position"));
    phys::World w; std::vector<float> cross; float px = b->global().pos().x, maxR = 0;
    run(w, root.get(), 6.5f, [&](int i) { vec3 p = b->global().pos(); if (px > 0 && p.x <= 0) cross.push_back((i + 1) / 60.f - p.x / (p.x - px) / 60.f); px = p.x; maxR = std::max(maxR, std::fabs(length(p) - 1)); });
    float T = cross.size() >= 3 ? (cross.back() - cross.front()) / (cross.size() - 1) : 0;
    check("маятник: период 2,007 с (петля)", std::fabs(T - 2.007f) < .03f, "T = %.3f с", T);
    check("маятник: длина нити держится", maxR < .005f, "отклонение %.4f м", maxR); }
  { // 18. цепь из 12 звеньев висит и почти не растягивается
    auto root = makeNode("Node3D", "T"); Node* prev = nullptr; std::vector<Node*> ls;
    for (int i = 0; i < 12; i++) { Node* l = rigid(root.get(), 0, {0, -.25f - i * .5f, 0}, {.1f, .5f, .1f}); l->name = "L" + std::to_string(i); l->set("mass", Var::Float(1));
      joint(l, "PinJoint3D", {0, .25f, 0}, prev ? ("../../" + prev->name).c_str() : ""); prev = l; ls.push_back(l); }
    ls.back()->set("linear_velocity", Var::Vec3({3, 0, 0}));
    phys::World w; run(w, root.get(), 8); vec3 tip = ls.back()->global().pos(); float L = length(tip - vec3(0, 0, 0)) + .25f;
    check("цепь 12 звеньев (6 м): растяжение < 1 %", L < 6.06f && L > 5.9f, "длина %.3f м", L); }
  { // 19. ползун с пределом: тело скользит вниз вдоль оси и останавливается на пределе 2 м
    auto root = makeNode("Node3D", "T"); Node* b = rigid(root.get(), 0, {0, 0, 0}, {.5f, .5f, .5f});
    Node* j = joint(b, "SliderJoint3D", {}); j->set("rotation", Var::Vec3({0, 0, PI / 2})); j->set("use_limit", Var::Bool(true)); j->set("lower_limit", Var::Float(-2)); j->set("upper_limit", Var::Float(2));
    phys::World w; run(w, root.get(), 3); vec3 p = b->global().pos();
    check("ползун: упёрся в предел 2 м и не сошёл с оси", std::fabs(p.y + 2) < .03f && hypot2(p.x, p.z) < .005f, "y = %.3f, вбок %.4f", p.y, hypot2(p.x, p.z)); }
  { // 20. пружина: груз 1 кг при 1 Гц растягивает на g/ω² = 0,248 м
    auto root = makeNode("Node3D", "T"); Node* b = rigid(root.get(), 1, {0, -1, 0}, {}, .1f);
    Node* j = joint(b, "SpringJoint3D", {}); j->set("anchor_b", Var::Vec3({0, 1, 0})); j->set("spring_hz", Var::Float(1)); j->set("spring_damping", Var::Float(1)); j->set("length", Var::Float(1));
    phys::World w; run(w, root.get(), 8); float st = -b->global().pos().y - 1;
    check("пружина 1 Гц: растяжение g/ω² = 0,248 м", std::fabs(st - .248f) < .01f, "%.3f м", st); }
  { // 21. сварка: два ящика держат взаимное положение при падении
    auto root = makeNode("Node3D", "T"); floorOf(root.get(), .6f, 0); Node* a = rigid(root.get(), 0, {0, 3, 0}, {1, 1, 1}); Node* c = rigid(root.get(), 0, {1.2f, 3.6f, 0}, {1, 1, 1}); c->name = "C";
    joint(a, "FixedJoint3D", {.6f, .3f, 0}, "../../C"); mat4 r0 = inverse(a->global()) * c->global();
    phys::World w; run(w, root.get(), 4); mat4 r1 = inverse(a->global()) * c->global(); float d = length(r1.pos() - r0.pos());
    check("сварка: ящики не разошлись", d < .01f, "сдвиг %.4f м", d); }
  { // 22. Архимед: ящик 1 м³ массой 500 кг в воде (1000 кг/м³) погружается наполовину
    auto root = makeNode("Node3D", "T"); auto ar = makeNode("Area3D", "Water"); ar->add(shape(0, {40, 10, 40})); ar->set("position", Var::Vec3({0, -5, 0}));
    ar->set("fluid_enabled", Var::Bool(true)); ar->set("fluid_surface", Var::Float(5)); root->add(std::move(ar));
    Node* b = rigid(root.get(), 0, {0, 2, 0}, {1, 1, 1}); b->set("mass", Var::Float(500));
    phys::World w; double ys = 0; int yn = 0; run(w, root.get(), 14, [&](int i) { if (i >= 600) { ys += b->global().pos().y; yn++; } }); float y = (float)(ys / std::max(yn, 1));
    check("плавучесть: ящик 500 кг/м³ наполовину в воде", std::fabs(y) < .03f, "центр y = %.3f (среднее)", y); }
  { // 23. машина: стоит на подвеске, едет вперёд от мотора и тормозит
    auto root = makeNode("Node3D", "T"); floorOf(root.get(), 1, 0); auto car = makeNode("VehicleBody3D", "Car"); car->add(shape(0, {1.8f, .6f, 4}));
    car->set("position", Var::Vec3({0, 1.2f, 0})); car->set("mass", Var::Float(1200));
    for (int i = 0; i < 4; i++) { auto wh = makeNode("VehicleWheel3D", "W" + std::to_string(i)); wh->set("position", Var::Vec3({i % 2 ? .9f : -.9f, -.35f, i < 2 ? -1.4f : 1.4f})); wh->set("use_as_steering", Var::Bool(i < 2)); car->add(std::move(wh)); }
    Node* c = root->add(std::move(car)); phys::World w; run(w, root.get(), 2); float y0 = c->global().pos().y; float up0 = c->global().col(1).y;
    check("машина стоит на подвеске (сжатие g/ω² ≈ 0,1 м)", std::fabs(y0 - .653f) < .03f && up0 > .99f, "y = %.3f, вверх %.4f", y0, up0);
    c->set("engine_force", Var::Float(6000)); float z0 = c->global().pos().z; run(w, root.get(), 3); float v = -c->v3("linear_velocity").z, dz = z0 - c->global().pos().z;
    check("машина разгоняется мотором (a ≈ 5 м/с²)", v > 10 && v < 17 && dz > 15, "v = %.1f м/с, путь %.1f м", v, dz);
    c->set("engine_force", Var::Float(0)); c->set("brake", Var::Float(4000)); run(w, root.get(), 4); float vb = length(c->v3("linear_velocity"));
    check("машина остановилась тормозом", vb < .3f && c->global().col(1).y > .98f, "v = %.2f м/с", vb); }
  { // 24. взрыв отбрасывает ящики от центра, дальние не трогает
    auto root = makeNode("Node3D", "T"); Node* a = rigid(root.get(), 0, {2, 0, 0}, {1, 1, 1}); Node* c = rigid(root.get(), 0, {20, 0, 0}, {1, 1, 1});
    for (Node* q : {a, c}) q->set("gravity_scale", Var::Float(0));
    phys::World w; w.sync(root.get()); int n = w.explode({0, 0, 0}, 6, 10, 0); vec3 va = a->v3("linear_velocity"), vc = c->v3("linear_velocity");
    check("взрыв: ближний ящик отлетел, дальний — нет", n == 1 && va.x > 1 && length(vc) < 1e-4f, "v = %.2f м/с, задето %.0f", va.x, n); }
  { // 26. мотор петли: колесо разгоняется до заданной скорости и держит её; предел петли останавливает рычаг
    auto root = makeNode("Node3D", "T"); Node* b = rigid(root.get(), 0, {0, 0, 0}, {2, .3f, .3f}); b->set("gravity_scale", Var::Float(0)); b->set("angular_damp", Var::Float(0));
    Node* j = joint(b, "HingeJoint3D", {}); j->set("motor_enabled", Var::Bool(true)); j->set("motor_target_velocity", Var::Float(2)); j->set("motor_max_force", Var::Float(100));
    phys::World w; run(w, root.get(), 2); float wz = b->v3("angular_velocity").z;
    check("мотор петли: ω = 2 рад/с", std::fabs(wz - 2) < .02f, "ω = %.3f", wz);
    auto root2 = makeNode("Node3D", "T"); Node* l = rigid(root2.get(), 0, {1, 0, 0}, {2, .2f, .2f}); Node* j2 = joint(l, "HingeJoint3D", {-1, 0, 0});
    j2->set("use_limit", Var::Bool(true)); j2->set("lower_limit", Var::Float(-.5f)); j2->set("upper_limit", Var::Float(.8f));
    phys::World w2; run(w2, root2.get(), 3); mat4 G = l->global(); float ang = std::atan2(G.col(0).y, G.col(0).x);
    check("предел петли (−0,5…0,8): рычаг упал до −0,5 рад", std::fabs(ang + .5f) < .02f, "угол %.3f", ang); }
  auto mover = [&](Node* root, vec3 pos) { auto c = makeNode("CharacterBody3D", "Hero"); c->add(shape(2, {}, .35f, 1.8f)); c->set("position", Var::Vec3(pos)); return root->add(std::move(c)); };
  auto stat = [&](Node* root, vec3 pos, vec3 size, vec3 rot = {}, const char* type = "StaticBody3D") { auto b = makeNode(type, "Block"); b->add(shape(0, size)); b->set("position", Var::Vec3(pos)); b->set("rotation", Var::Vec3(rot)); return root->add(std::move(b)); };
  // персонаж идёт: тяжесть + заданная горизонтальная скорость, как в обычном скрипте
  auto walk = [](phys::World& w, Node* root, Node* c, vec3 v, float sec, const std::function<void(int)>& each = nullptr) { int n = (int)std::lround(sec * 60); for (int i = 0; i < n; i++) { w.sync(root); float vy = c->v3("velocity").y; c->set("velocity", Var::Vec3({v.x, w.st(c).onFloor ? 0 : vy - 9.8f / 60, v.z})); w.moveAndSlide(c, 1 / 60.f); w.sync(root); w.step(1 / 60.f); if (each) each(i); } };
  { // 27. персонаж: стоит, идёт ровно, упирается в стену, поднимается по ступенькам, не лезет на крутой склон
    auto root = makeNode("Node3D", "T"); floorOf(root.get(), 1, 0); Node* c = mover(root.get(), {0, 1.2f, 0}); phys::World w; walk(w, root.get(), c, {}, 1); vec3 p0 = c->global().pos();
    check("персонаж встал на пол (y = 0,9)", std::fabs(p0.y - .9f) < .003f && w.st(c).onFloor, "y = %.4f", p0.y);
    int off = 0; walk(w, root.get(), c, {3, 0, 0}, 2, [&](int) { off += !w.st(c).onFloor; }); vec3 p = c->global().pos();
    check("персонаж прошёл 6 м за 2 с, не отрываясь от пола", std::fabs(p.x - p0.x - 6) < .02f && std::fabs(p.y - .9f) < .003f && !off, "путь %.3f м, в воздухе %.0f шагов", p.x - p0.x, off);
    stat(root.get(), {p.x + 3, 1, 0}, {1, 4, 20}); walk(w, root.get(), c, {3, 0, 1}, 3); vec3 q = c->global().pos();
    check("персонаж скользит вдоль стены", std::fabs(q.x - (p.x + 2.5f - .35f)) < .01f && q.z > 2.5f && w.st(c).onWall, "до стены %.4f м, вдоль %.2f м", p.x + 2.5f - .35f - q.x, q.z);
    auto r2 = makeNode("Node3D", "T"); floorOf(r2.get(), 1, 0); for (int i = 0; i < 8; i++) stat(r2.get(), {2 + i * .4f + 5, .1f + i * .2f - 1, 0}, {10, 2, 4}); Node* d = mover(r2.get(), {0, 1, 0});
    for (auto& ch : r2->children) if (ch->name.rfind("Block", 0) == 0) { vec3 bp = ch->v3("position"); bp.y -= 0; ch->set("position", Var::Vec3(bp)); }
    phys::World w2; walk(w2, r2.get(), d, {}, .5f); walk(w2, r2.get(), d, {3, 0, 0}, 3); vec3 e = d->global().pos();
    check("персонаж поднялся по лестнице (8 ступеней по 20 см)", e.y > .9f + 1.45f && e.x > 6, "высота %.2f м, путь %.2f м", e.y - .9f, e.x);
    auto r3 = makeNode("Node3D", "T"); floorOf(r3.get(), 1, 0); stat(r3.get(), {4, 0, 0}, {6, .5f, 6}, {0, 0, 1.05f}); Node* g = mover(r3.get(), {0, 1, 0}); phys::World w3; walk(w3, r3.get(), g, {}, .5f); walk(w3, r3.get(), g, {4, 0, 0}, 3); vec3 gp = g->global().pos();
    check("персонаж не взбирается на склон 60°", gp.y < 1.05f, "высота %.2f м, x = %.2f", gp.y, gp.x);
    auto r4 = makeNode("Node3D", "T"); floorOf(r4.get(), 1, 0); stat(r4.get(), {4.2f, 0, 0}, {8, .5f, 6}, {0, 0, .52f}); Node* s = mover(r4.get(), {0, 1, 0}); phys::World w4; walk(w4, r4.get(), s, {}, .5f); int air = 0; walk(w4, r4.get(), s, {3, 0, 0}, 1.6f, [&](int) { air += !w4.st(s).onFloor; }); vec3 sp = s->global().pos(); walk(w4, r4.get(), s, {}, 1); vec3 sq = s->global().pos();
    check("персонаж поднялся по склону 30° и не сползает", std::fabs(sp.y - 1.587f) < .02f && air <= 1 && length(sq - sp) < .005f, "высота %.2f м, сполз на %.4f м", sp.y, length(sq - sp)); }
  { // 28. персонаж: не пролетает стену на 200 м/с, едет на платформе, толкает ящик, не проходит в щель
    auto root = makeNode("Node3D", "T"); floorOf(root.get(), 1, 0); Node* c = mover(root.get(), {0, 1, 0}); stat(root.get(), {5, 2, 0}, {.1f, 4, 40}); phys::World w; walk(w, root.get(), c, {}, .3f); walk(w, root.get(), c, {200, 0, 0}, .5f);
    check("персонаж 200 м/с не прошёл сквозь стену 10 см", c->global().pos().x < 4.7f, "x = %.3f", c->global().pos().x);
    auto r2 = makeNode("Node3D", "T"); Node* pl = stat(r2.get(), {0, 0, 0}, {6, .5f, 6}, {}, "AnimatableBody3D"); Node* d = mover(r2.get(), {0, 1.3f, 0}); Node* box = rigid(r2.get(), 0, {1.5f, .75f, 0}, {1, 1, 1}); phys::World w2; walk(w2, r2.get(), d, {}, .5f); vec3 a0 = d->global().pos(), b0 = box->global().pos();
    for (int i = 0; i < 120; i++) { vec3 pp = pl->v3("position"); pp += vec3(2, .5f, 0) / 60.f; pl->set("position", Var::Vec3(pp)); walk(w2, r2.get(), d, {}, 1 / 60.f); }
    check("платформа везёт персонажа (4 м вбок, 1 м вверх)", length(d->global().pos() - a0 - vec3(4, 1, 0)) < .05f, "отстал на %.3f м", length(d->global().pos() - a0 - vec3(4, 1, 0)));
    check("платформа везёт ящик", length(box->global().pos() - b0 - vec3(4, 1, 0)) < .25f, "отстал на %.3f м", length(box->global().pos() - b0 - vec3(4, 1, 0)));
    auto r3 = makeNode("Node3D", "T"); floorOf(r3.get(), .5f, 0); Node* m = mover(r3.get(), {0, 1, 0}); Node* bx = rigid(r3.get(), 0, {1.5f, .5f, 0}, {1, 1, 1}); bx->set("mass", Var::Float(20)); phys::World w3; walk(w3, r3.get(), m, {}, .3f); walk(w3, r3.get(), m, {3, 0, 0}, 2);
    check("персонаж толкает ящик", bx->global().pos().x > 3, "ящик уехал на %.2f м", bx->global().pos().x - 1.5f);
    auto r4 = makeNode("Node3D", "T"); floorOf(r4.get(), 1, 0); stat(r4.get(), {3, 1, .8f}, {2, 2, 1}); stat(r4.get(), {3, 1, -.8f}, {2, 2, 1}); Node* s = mover(r4.get(), {0, 1, 0}); phys::World w4; walk(w4, r4.get(), s, {}, .3f); walk(w4, r4.get(), s, {4, 0, 0}, 3);
    check("персонаж (0,7 м) не пролез в щель 0,6 м", s->global().pos().x < 2.2f, "x = %.2f", s->global().pos().x); }
  { // 29. цилиндр: стоит на торце, катится на боку; оболочка по сетке модели падает и ложится; сетка — пол
    auto root = makeNode("Node3D", "T"); floorOf(root.get(), .6f, 0); Node* a = rigid(root.get(), 3, {0, 1.1f, 0}, {}, .5f), *b = rigid(root.get(), 3, {4, .6f, 0}, {}, .5f); b->set("rotation", Var::Vec3({PI / 2, 0, 0})); b->set("linear_velocity", Var::Vec3({2, 0, 0}));
    auto hb = makeNode("RigidBody3D", "Hull"); { auto cs = makeNode("CollisionShape3D", "S"); cs->set("shape", Var::Int(5)); auto mi = makeNode("MeshInstance3D", "M"); mi->set("mesh", Var::Int(1)); hb->add(std::move(cs)); hb->add(std::move(mi)); } hb->set("position", Var::Vec3({-4, 2, 0})); hb->set("rotation", Var::Vec3({.3f, .2f, .4f})); Node* h = root->add(std::move(hb));
    phys::World w; run(w, root.get(), 3); mat4 A = a->global(), B = b->global(), H = h->global(); float up = std::max({std::fabs(H.col(0).y), std::fabs(H.col(1).y), std::fabs(H.col(2).y)});
    check("цилиндр стоит на торце", std::fabs(A.pos().y - 1) < .01f && A.col(1).y > .999f, "y = %.3f, ось %.4f", A.pos().y, A.col(1).y);
    check("цилиндр катится на боку", std::fabs(B.pos().y - .5f) < .01f && std::fabs(B.col(1).y) < .01f && B.pos().x > 5, "y = %.3f, уехал на %.2f м", B.pos().y, B.pos().x - 4);
    check("выпуклая оболочка куба легла гранью", up > .999f && std::fabs(H.pos().y - .5f) < .02f, "ось вверх %.4f, y = %.3f", up, H.pos().y);
    auto r2 = makeNode("Node3D", "T"); auto fl = makeNode("StaticBody3D", "F"); { auto cs = makeNode("CollisionShape3D", "S"); cs->set("shape", Var::Int(4)); auto mi = makeNode("MeshInstance3D", "M"); mi->set("mesh", Var::Int(1)); mi->set("size", Var::Vec3({40, 1, 40})); mi->set("subdivide", Var::Int(8)); fl->add(std::move(cs)); fl->add(std::move(mi)); } fl->set("position", Var::Vec3({3, -.5f, 1})); fl->set("rotation", Var::Vec3({0, .7f, 0})); r2->add(std::move(fl));
    Node* bx = rigid(r2.get(), 0, {0, 1, 0}, {1, 1, 1}), *sp = rigid(r2.get(), 1, {3, 1, 0}, {}, .5f); sp->set("linear_velocity", Var::Vec3({3, 0, 0})); Node* ch = mover(r2.get(), {-4, 1, 0}); phys::World w2; float hop = 0; walk(w2, r2.get(), ch, {2, 0, .5f}, 1); walk(w2, r2.get(), ch, {2, 0, .5f}, 2, [&](int) { hop = std::max(hop, std::fabs(sp->global().pos().y - .5f)); });
    check("пол-сетка: ящик лежит, шар катится без подскоков", std::fabs(bx->global().pos().y - .5f) < .01f && hop < .005f, "ящик y = %.3f, подскок %.4f м", bx->global().pos().y, hop);
    check("пол-сетка: персонаж идёт", std::fabs(ch->global().pos().y - .9f) < .01f && ch->global().pos().x > 1.5f, "y = %.3f, x = %.2f", ch->global().pos().y, ch->global().pos().x); }
  { // 30. сон: спящая башня просыпается, когда уходит опора; пуля не пролетает сквозь спящий ящик; гайка Джанибекова переворачивается
    auto root = makeNode("Node3D", "T"); floorOf(root.get(), .6f, 0); Node* st = stat(root.get(), {0, .5f, 0}, {2, 1, 2}); Node* b = rigid(root.get(), 0, {0, 1.5f, 0}, {1, 1, 1}); b->set("bounce", Var::Float(0)); phys::World w; run(w, root.get(), 2); bool slept = w.body(b)->asleep; st->set("position", Var::Vec3({10, .5f, 0})); run(w, root.get(), 2);
    check("спящий ящик проснулся, когда убрали опору", slept && std::fabs(b->global().pos().y - .5f) < .01f, "y = %.3f", b->global().pos().y);
    Node* t = rigid(root.get(), 1, {-20, .5f, 0}, {}, .1f); t->set("gravity_scale", Var::Float(0)); t->set("mass", Var::Float(5)); t->set("linear_velocity", Var::Vec3({250, 0, 0})); run(w, root.get(), .5f);
    check("пуля 250 м/с сбила спящий ящик", b->global().pos().x > .3f, "сдвинут на %.2f м", b->global().pos().x);
    auto r2 = makeNode("Node3D", "T"); Node* n = rigid(r2.get(), 0, {}, {.4f, .1f, 1}); for (const char* k : {"gravity_scale", "linear_damp", "angular_damp"}) n->set(k, Var::Float(0)); n->set("angular_velocity", Var::Vec3({10, .01f, 0})); phys::World w2; int flips = 0; float side = 1; run(w2, r2.get(), 10, [&](int) { float x = n->global().col(0).x; if (x * side < -.5f) { flips++; side = -side; } });
    check("гайка Джанибекова: тело само переворачивается", flips >= 1, "переворотов за 10 с: %.0f", flips); }
  { // 31. лучи и пробная сфера: точные ответы по всем формам
    auto root = makeNode("Node3D", "T"); for (int k = 0; k < 4; k++) { auto b = makeNode("StaticBody3D", "S"); b->add(shape(k, {1, 1, 1}, .5f, 2)); b->set("position", Var::Vec3({5, 0, k * 10.f})); root->add(std::move(b)); } phys::World w; w.sync(root.get()); float worst = 0; int hits = 0;
    for (int k = 0; k < 4; k++) { phys::Hit h; if (w.raycast({0, .1f, k * 10.f}, {10, .1f, k * 10.f}, h)) { hits++; worst = std::max(worst, std::fabs(h.t - (k == 1 ? 5 - std::sqrt(.24f) : 4.5f)) + (k == 1 ? 0 : length(h.normal - vec3(-1, 0, 0)))); } }
    for (int k = 0; k < 4; k++) { phys::Hit h; if (w.sphereCast({0, .1f, k * 10.f}, {10, .1f, k * 10.f}, .25f, h)) { hits++; worst = std::max(worst, std::fabs(h.t - (k == 1 ? 5 - std::sqrt(.75f * .75f - .01f) : 4.25f))); } }
    check("лучи и сфера: 8 касаний, точность", hits == 8 && worst < 1e-3f, "касаний %.0f, ошибка %.5f м", hits, worst); }
  { // 32. один и тот же итог на любом числе потоков; крупная куча засыпает
    double sig[2]; int asleep = 0; for (int k = 0; k < 2; k++) { auto root = makeNode("Node3D", "T"); floorOf(root.get(), .6f, 0); std::vector<Node*> bs; for (int i = 0; i < 343; i++) { Node* b = rigid(root.get(), i % 5 == 4 ? 3 : i % 7 == 6 ? 2 : 0, {(i % 7) * 1.15f, .6f + (i / 49) * 2.2f, (i / 7 % 7) * 1.15f}, {1, 1, 1}, .45f); b->set("rotation", Var::Vec3({.3f * std::sin(i * 2.1f), i * .7f, .3f * std::cos(i * 1.3f)})); bs.push_back(b); }
      phys::World w; physPreset(w, asleep); w.cfg.threads = k; for (int i = 0; i < 960; i++) { w.sync(root.get()); w.step(1 / 60.f); } sig[k] = 0; asleep = 0; for (Node* b : bs) { vec3 p = b->global().pos(); sig[k] += p.x * 1.3 + p.y * 7.1 + p.z * .7; asleep += w.body(b)->asleep; } }
    check("куча из 343 тел: итог не зависит от потоков", sig[0] == sig[1], "%.6f и %.6f", sig[0], sig[1]); check("куча из 343 тел успокоилась за 16 с", asleep > 300, "спят %.0f из 343", asleep); }
  // 25. готовые детали палитры: 8 с симуляции на полу — ничего не «взрывается» и не улетает, суставы держатся
  for (const char* id : {"pendulum", "chain", "rope_bridge", "hinged_door", "seesaw", "windmill", "spring_platform", "wrecking_ball", "newton_cradle", "ragdoll", "car", "water_pool"}) {
    auto root = makeNode("Node3D", "T"); floorOf(root.get(), .6f, 0); Node* part = root->add(ed::buildPart(id));
    if (std::string(id) == "water_pool") { Node* c = rigid(root.get(), 0, {0, 3, 0}, {1, 1, 1}); c->set("mass", Var::Float(300)); part->set("position", Var::Vec3({0, -1.5f, 0})); }
    std::vector<Node*> bodies; root->walk([&](Node* q) { if (q->is("RigidBody3D")) bodies.push_back(q); });
    phys::World w; float vmax = 0; bool nan = false;
    run(w, root.get(), 8, [&](int) { for (Node* b : bodies) { vec3 v = b->v3("linear_velocity"); if (!(v.x == v.x) || !(v.y == v.y)) nan = true; vmax = std::max(vmax, length(v)); } });
    int broken = 0; for (auto& kv : w.joints) if (!kv.second.valid) broken++;
    float lowest = 1e9f; for (Node* b : bodies) lowest = std::min(lowest, b->global().pos().y);
    char name[96]; snprintf(name, sizeof name, "деталь «%s»: устойчива", id);
    check(name, !nan && vmax < 40 && lowest > -3 && broken == 0, "v макс %.1f м/с, низ %.2f м", vmax, lowest); }
  printf("  итог: %s (%d ошибок)\n", fails ? "ЕСТЬ ОШИБКИ" : "всё верно", fails);
  fflush(stdout); return fails ? 1 : 0;
}

int main(int argc, char** argv) {
  { int r = cli::run(argc, argv); if (r >= 0) return r; }   // консольные команды — без окна
  std::string shot, path, run, demo, select, script, focus, cmd, openSc, settingsTab, cmdList, typeText; int frames = 30, ws = -1; bool play = false, pmOnly = false; float scale = 0;
  int bench = 0, benchN = 1500, benchK = 128, benchW = 1280, benchH = 720, starter = -1, benchPhys = 0, benchSteps = 360; bool benchStatic = false, benchLampSh = false, benchNight = false, benchFx = false; float benchScale = 1;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i]; auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
    if (a == "--shot") shot = next(); else if (a == "--frames") frames = atoi(next().c_str()); else if (a == "--path" || a == "-e") path = next();
    else if (a == "--run") run = next(); else if (a == "--demo") demo = next(); else if (a == "--ws") ws = atoi(next().c_str()); else if (a == "--play") play = true;
    else if (a == "--select") select = next(); else if (a == "--open") openSc = next(); else if (a == "--settings") settingsTab = next(); else if (a == "--script") script = next(); else if (a == "--manager") pmOnly = true; else if (a == "--focus") focus = next(); else if (a == "--console") cmd = next(); else if (a == "--cmds") cmdList = next(); else if (a == "--type") typeText = next(); else if (a == "--scale") scale = (float)atof(next().c_str());
    else if (a == "--set") { std::string v = next(); size_t e = v.find('='); if (e != std::string::npos) game::settingOverrides.push_back({v.substr(0, e), v.substr(e + 1)}); }   // любая настройка проекта на один запуск: --set quality=5
    else if (a == "--quit-after") s_quitAfter = atoi(next().c_str());
    else if (a == "--bench") bench = atoi(next().c_str()); else if (a == "--bench-objects") benchN = atoi(next().c_str()); else if (a == "--bench-lights") benchK = atoi(next().c_str());
    else if (a == "--starter") starter = atoi(next().c_str()); else if (a == "--bench-static") benchStatic = true; else if (a == "--bench-lamp-shadows") benchLampSh = true; else if (a == "--bench-night") benchNight = true;
    else if (a == "--bench-scale") benchScale = (float)atof(next().c_str()); else if (a == "--bench-fx") benchFx = true; else if (a == "--bench-city") s_benchCity = true; else if (a == "--bench-quality") s_benchQ = atoi(next().c_str()); else if (a == "--bench-no-occlusion") rnd::setOcclusion(false);
    else if (a == "--bench-size") { std::string v = next(); sscanf(v.c_str(), "%dx%d", &benchW, &benchH); }
    else if (a == "--quality") { int q = std::min(std::max(atoi(next().c_str()), 0), 5); ed::S.viewQuality = q; s_benchQ = q; }
    else if (a == "--stats") ed::S.showStats = true; else if (a == "--view-scale") ed::S.viewScale = (float)atof(next().c_str());
    else if (a == "--bench-particles") s_benchParts = atoi(next().c_str()); else if (a == "--bench-particles-cpu") s_benchPartsCPU = true;
    else if (a == "--bench-physics") benchPhys = atoi(next().c_str()); else if (a == "--bench-steps") benchSteps = atoi(next().c_str());
    else if (fs::exists(fs::join(a, "project.quanta"))) path = a;
  }
  for (int i = 1; i + 1 < argc; i++) if (std::string(argv[i]) == "--phys-preset") s_physPreset = std::min(std::max(atoi(argv[i + 1]), 0), 2);
  for (int i = 1; i < argc; i++) if (std::string(argv[i]) == "--phys-test") return runPhysTest();
  for (int i = 1; i < argc; i++) if (std::string(argv[i]) == "--world-test") return game::worldTest(); else if (std::string(argv[i]) == "--crowd-test") return game::crowdTest();
  // --optimize папка [--minutes 480] [--views 8] [--size 1280x720] [--tolerance 3] [--scene res://…] [--only shadows,lights,objects,materials,effects,settings]
  { std::string dir, only; night::Options o; for (int i = 1; i + 1 < argc; i++) if (std::string(argv[i]) == "--optimize") { game::Settings c; game::loadSettings(fs::normalize(argv[i + 1]), c); o = c.night; }
    for (int i = 1; i < argc; i++) { std::string a = argv[i]; auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
      if (a == "--night-test") return night::test(); else if (a == "--optimize") dir = next(); else if (a == "--minutes") o.minutes = atof(next().c_str()); else if (a == "--views") o.views = std::max(1, atoi(next().c_str())); else if (a == "--size") sscanf(next().c_str(), "%dx%d", &o.width, &o.height); else if (a == "--tolerance") o.tol = (float)atof(next().c_str());
      else if (a == "--scene") o.scene = next(); else if (a == "--warm") o.frames = std::max(4, atoi(next().c_str())); else if (a == "--repeats") o.repeats = std::max(1, atoi(next().c_str())); else if (a == "--walk") o.play = (float)atof(next().c_str()); else if (a == "--only") only = next(); }
    if (!only.empty()) { auto has = [&](const char* k) { return only.find(k) != std::string::npos; }; o.shadows = has("shadows"); o.lights = has("lights"); o.objects = has("objects"); o.materials = has("materials"); o.effects = has("effects"); o.settings = has("settings"); }
    if (!dir.empty()) return night::run(fs::normalize(dir), o); }
  for (int i = 1; i + 1 < argc; i++) if (std::string(argv[i]) == "--bench-crowd") return game::benchCrowd(atoi(argv[i + 1]), 5);
  for (int i = 1; i + 2 < argc; i++) if (std::string(argv[i]) == "--world-save") { classdb::init(); return fs::writeText(argv[i + 1], saveScene(game::livingWorld(atoi(argv[i + 2]), argc > i + 3).get())) ? 0 : 1; }   // та же сцена — файлом
  for (int i = 1; i + 1 < argc; i++) if (std::string(argv[i]) == "--bench-world") return game::benchWorld(atoi(argv[i + 1]), 5);
  for (int i = 1; i < argc; i++) if (std::string(argv[i]) == "--sense-test") return classdb::init(), sense::test(std::vector<std::string>(argv + i + 1, argv + argc));
  if (benchPhys > 0) return runPhysBench(benchPhys, std::max(benchSteps, 1));
  if (bench > 0) return runBench(bench, benchN, benchK, benchW, benchH, shot, benchStatic, benchLampSh, benchNight, benchScale, benchFx);
  bool hidden = !shot.empty();
  // экспортированная игра: пак внутри exe или рядом
  std::string exe = fs::exePath(); uint64_t off = fs::embeddedPackOffset(exe); std::string pck = fs::join(fs::parent(exe), fs::stem(exe) + ".pck");
  if (path.empty() && run.empty() && demo.empty() && !pmOnly && ((off && fs::mountPack(exe, off)) || (fs::exists(pck) && fs::mountPack(pck, 0)))) return runGame("pck://", shot, frames, hidden);
  if (!run.empty()) return runGame(fs::normalize(run), shot, frames, hidden);
  if (!demo.empty()) { i18n::init(); if (!fs::exists(fs::join(demo, "project.quanta"))) { std::string err; if (!pm::createProject(demo, "BasicProject", 1, &err)) { loge("%s", err.c_str()); return 4; } } path = demo; }

  // редактор
  if (!app::create(1600, 900, false, hidden, "Quanta Engine")) return 1;
  setWindowIcon();
  if (!hidden) glfwMaximizeWindow(app::win);
  // редактор: по умолчанию без вертикальной синхронизации — кадров столько, сколько тянет видеокарта (Настройки редактора → Производительность)
  if (!gpu::init(app::win, readEdPref("vsync") == "true")) return 2;
  if (scale <= 0) scale = readUiScale();
  if (scale <= 0) { float sx = 1, sy = 1; glfwGetWindowContentScale(app::win, &sx, &sy); scale = std::max(1.f, std::round(sx * 4) / 4); }
  std::string ini = hidden ? "" : fs::join(fs::configDir(), "editor_layout.ini"); fs::mkdirs(fs::configDir());
  if (!ui::init(app::win, scale, ini)) return 3;         // интерфейс — раньше рендера: заставка видна, пока создаются конвейеры
  game::hud::font = ui::fontHud;
  gpu::Image uiImg;
  if (!hidden) splash(uiImg, "Загрузка рендера…", .35f);
  rnd::init(); classdb::init();
  bool manager = true;
  if (!path.empty()) { if (!hidden) splash(uiImg, "Открываю проект…", .8f);
    if (ed::openProject(fs::normalize(path))) manager = false; else loge("Не найден проект: %s", path.c_str()); }
  if (!manager && starter >= 0) ed::starterScene(starter);
  for (int i = 1; i + 1 < argc; i++) if (std::string(argv[i]) == "--save-main") {   // стартовая сцена → main.tscn проекта (снимки для сайта: --run)
    if (Node* r = ed::root()) fs::writeText(fs::join(path, argv[i + 1]), saveScene(r)); return 0; }
  if (!manager && !openSc.empty()) ed::openScene(openSc);
  if (!manager && !settingsTab.empty()) ed::openSettings(settingsTab);   // окно настроек проекта на вкладке (для снимков и документации)
  if (!manager && (ws >= 0 || play)) ed::testSetup(ws < 0 ? 1 : ws, play);
  if (!manager && !select.empty()) { if (Node* r = ed::root()) if (Node* n = select == "." ? r : r->find(select)) ed::select(n); }
  if (!manager && !script.empty()) { size_t at = script.rfind('@'); int ln = at != std::string::npos ? atoi(script.c_str() + at + 1) : 0; ed::openScript(at != std::string::npos ? script.substr(0, at) : script, ln); }
  bool pendingTest = !manager && (!focus.empty() || !cmd.empty());
  int f = 0; double last = app::time(); std::string title;
  if (!hidden) app::tuneForGames(false);   // Windows 11: без «экономии» EcoQoS, когда редактор не на переднем плане
  while (true) {
    // экономия: менеджер проектов и редактор без изменений ждут ввода, а не рисуют кадр за кадром (снимки и тесты — без ожидания)
    double wait = 0; if (!hidden && shot.empty() && !pendingTest) {
      if (manager) wait = app::anyDown() || app::time() - app::lastInput() < .6 ? 0 : app::focused() ? .25 : .5;
      else wait = ed::idleWait(); }
    app::poll(wait);
    if (manager && app::shouldClose()) break;
    if (app::minimized()) { app::waitEvents(.1); continue; }
    double now = app::time(); float dt = (float)std::min(now - last, .25); last = now; if (hidden) dt = 1 / 60.f;
    VkCommandBuffer c = gpu::beginFrame(); int sw, sh; gpu::resized(sw, sh);
    if ((int)uiImg.w != sw || (int)uiImg.h != sh) { gpu::waitIdle(); gpu::destroy(uiImg); uiImg = gpu::image(sw, sh, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT); }
    ui::newFrame();
    if (manager) {
      pm::frame(dt); std::string dir; bool runIt = false;
      if (pm::chosen(dir, runIt)) {
        if (runIt) { std::string cmd = "\"" + exe + "\" --run \"" + dir + "\"";
#ifdef _WIN32
          cmd = "start \"\" " + cmd;
#else
          cmd += " &";
#endif
          if (system(cmd.c_str())) {} }
        else if (ed::openProject(dir)) manager = false;
      }
    } else {
      // проверка без окна: «напечатать» текст в редактор кода по символу в кадр (~ — Enter, ` — вниз, < — Backspace, ^ — Ctrl+Space)
      if (!manager && !typeText.empty() && !script.empty() && f == 28) { size_t at = script.rfind('@'); ed::openScript(at != std::string::npos ? script.substr(0, at) : script, at != std::string::npos ? atoi(script.c_str() + at + 1) : 0); }
      static ImGuiKey held = ImGuiKey_None; static bool ctrl = false;
      if (!manager && held != ImGuiKey_None) { ImGui::GetIO().AddKeyEvent(held, false); if (ctrl) ImGui::GetIO().AddKeyEvent(ImGuiMod_Ctrl, false); held = ImGuiKey_None; ctrl = false; }
      else if (!manager && !typeText.empty() && f >= 30) { ImGuiIO& io = ImGui::GetIO(); unsigned char c0 = (unsigned char)typeText[0]; size_t n = c0 < 0x80 ? 1 : c0 < 0xE0 ? 2 : c0 < 0xF0 ? 3 : 4;
        std::string ch = typeText.substr(0, n); typeText.erase(0, n);
        if (ch == "^") { io.AddKeyEvent(ImGuiMod_Ctrl, true); io.AddKeyEvent(ImGuiKey_Space, true); held = ImGuiKey_Space; ctrl = true; }
        else if (ch == "~") { io.AddKeyEvent(ImGuiKey_Enter, true); held = ImGuiKey_Enter; }
        else if (ch == "<") { io.AddKeyEvent(ImGuiKey_Backspace, true); held = ImGuiKey_Backspace; }
        else if (ch == "`") { io.AddKeyEvent(ImGuiKey_DownArrow, true); held = ImGuiKey_DownArrow; }
        else io.AddInputCharactersUTF8(ch.c_str()); }
      if (!manager && !cmdList.empty() && f >= 20 && f % 4 == 0) {   // по одной команде каждые 4 кадра
        size_t k = cmdList.find(';'); std::string c = cmdList.substr(0, k); cmdList = k == std::string::npos ? "" : cmdList.substr(k + 1);
        if (c.rfind("click:", 0) == 0 || c.rfind("rclick:", 0) == 0) {   // click:x,y — щелчок мыши (левый/правый), отпускание через кадр
          bool r = c[0] == 'r'; float x = 0, y = 0; sscanf(c.c_str() + (r ? 7 : 6), "%f,%f", &x, &y); ImGuiIO& io = ImGui::GetIO();
          io.AddMousePosEvent(x, y); io.AddMouseButtonEvent(r ? 1 : 0, true); io.AddMouseButtonEvent(r ? 1 : 0, false); } else
        if (c.rfind("select:", 0) == 0) { if (Node* r = ed::root()) if (Node* n = c == "select:." ? r : r->find(c.substr(7))) ed::select(n); }
        else if (c == "export-android") ed::openExport(1);
        else if (c.rfind("apk:", 0) == 0) printf("APK: %s\n", ed::exportApk(c.substr(4)).c_str());   // apk:путь.apk — собрать APK с настройками окна экспорта
        else if (c.rfind("part:", 0) == 0) {   // part:id или part:id@x,y,z — готовая деталь из палитры в эту точку
          std::string id = c.substr(5); vec3 at{0, 0, 0}; size_t a = id.find('@'); if (a != std::string::npos) { sscanf(id.c_str() + a + 1, "%f,%f,%f", &at.x, &at.y, &at.z); id = id.substr(0, a); }
          ed::quickCreate(id, &at, true); }
        else ed::runCommand(c); }
      if (pendingTest && f == 25) { if (!focus.empty()) ed::openPanel(focus.c_str()); if (!cmd.empty()) ed::testConsole(cmd); pendingTest = false; }
      ed::frame(c, dt);
      if (ed::wantsManager()) { manager = true; }
    }
    std::string t = manager ? "Quanta Engine — Менеджер проектов" : ed::title();
    if (t != title) { title = t; glfwSetWindowTitle(app::win, title.c_str()); }
    ui::render(c, uiImg, ui::v4(ui::col::dark2));
    gpu::endFrame(uiImg); meshes::nextFrame(); world::tick();
    if (!shot.empty() && ++f >= frames) { gpu::waitIdle(); saveShot(uiImg, shot); break; }
    if (!manager && ed::wantsQuit()) break;
  }
  gpu::waitIdle(); gpu::savePipelineCache(); if (!manager) ed::shutdown(); ui::shutdown(); return 0;
}
