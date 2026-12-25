// «Дрейф» — точка входа: окно, цикл кадра, ввод и режимы проверки (снимки экрана и тест логики).
#include "core/util.h"
#include "editor/ui.h"
#include "game.h"
#include "gfx/res.h"
#include "gfx/vk.h"
#include "platform/app.h"
#include "stb_image_write.h"
#include <cstdio>
#include <cstring>
#include <ctime>
#ifdef _WIN32
#include <windows.h>
extern "C" { __declspec(dllexport) DWORD NvOptimusEnablement = 1; __declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1; }
#else
#include <unistd.h>
#endif

int simTest();

static std::string exeDirectory(const char* argv0) {
  char buf[4096] = {};
#ifdef _WIN32
  wchar_t w[2048]; DWORD n = GetModuleFileNameW(nullptr, w, 2048); WideCharToMultiByte(CP_UTF8, 0, w, (int)n, buf, sizeof buf - 1, nullptr, nullptr);
#else
  ssize_t n = readlink("/proc/self/exe", buf, sizeof buf - 1); if (n <= 0) snprintf(buf, sizeof buf, "%s", argv0);
#endif
  std::string s = buf; size_t k = s.find_last_of("/\\"); return k == std::string::npos ? "." : s.substr(0, k);
}

// --scene flow: сквозной прогон без игрока — посадка, выход, добыча, взлёт, перелёт, прыжок, сохранение
struct Flow {
  int step = 0; float wait = 0; int errors = 0, iron = 0; bool done = false;
  void check(bool ok, const char* what) { printf("  %s: %s\n", ok ? "да " : "НЕТ", what); if (!ok) errors++; }
  void run(Game& g) {
    Controls none; const float dt = .25f;
    auto tick = [&](const Controls& c) { g.sys.health = 100; g.sys.heat = std::min(g.sys.heat, 40.f); g.update(dt, c); };
    switch (step) {
      case 0: g.newGame(); step++; break;
      case 1: g.land(); check(g.loc == LOC_LANDING && g.planet, "посадка начата, поверхность построена"); step++; break;
      case 2: for (int i = 0; i < 8 && g.loc == LOC_LANDING; i++) tick(none); if (g.loc == LOC_SURFACE) { check(true, "сели"); step++; } break;
      case 3: g.seated = false; g.exitShip(); for (int i = 0; i < 8; i++) tick(none); check(g.who == ON_FOOT && g.grounded, "вышли и стоим на земле"); printf("     зверей %zu, видов %zu, месторождений %zu\n", g.fauna.beasts.size(), g.fauna.kinds.size(), g.planet->deposits.size()); step++; break;
      case 4: {
        Deposit* d = nullptr; for (auto& k : g.planet->deposits) if (k.amount >= 1) { d = &k; break; }
        check(d != nullptr, "на планете есть месторождение"); if (!d) { step++; break; }
        int res = d->res; int before = g.sys.inv[res];
        g.pos = d->pos + vec3(0, 0, 1.6f); g.pos.y = g.planet->height(g.pos.x, g.pos.z); g.vel = vec3(0);
        for (int i = 0; i < 24; i++) { vec3 to = d->pos + vec3(0, .35f, 0) - g.eyeWorld(); g.yaw = std::atan2(-to.x, -to.z); g.pitch = std::atan2(to.y, std::sqrt(to.x * to.x + to.z * to.z)); Controls c; c.fire = true; tick(c); }
        check(g.sys.inv[res] > before, "добыли ресурс буром"); step++; } break;
      case 5: g.enterShip(); g.sys.fuel = 90; g.sys.fault[F_NOZZLE] = false; g.seated = true; g.takeoff(); check(g.loc == LOC_TAKEOFF, "взлёт"); step++; break;
      case 6: for (int i = 0; i < 8 && g.loc == LOC_TAKEOFF; i++) tick(none); if (g.loc == LOC_ORBIT) { check(true, "на орбите"); step++; } break;
      case 7: { int to = (g.pidx + 1) % (int)g.system.planets.size(); g.travel(to, false); check(g.loc == LOC_TRANSIT, "перелёт к соседней планете"); step++; } break;
      case 8: for (int i = 0; i < 40 && g.loc == LOC_TRANSIT; i++) tick(none); if (g.loc == LOC_ORBIT) { check(g.pidx == g.dest, "долетели"); step++; } break;
      case 9: g.land(); check(g.loc == LOC_LANDING && g.planet && g.planet->index == g.pidx, "вторая посадка: мир перестроен"); step++; break;
      case 10: for (int i = 0; i < 8 && g.loc == LOC_LANDING; i++) tick(none); if (g.loc == LOC_SURFACE) { g.sys.fuel = 90; g.takeoff(); step++; } break;
      case 11: for (int i = 0; i < 8 && g.loc == LOC_TAKEOFF; i++) tick(none); if (g.loc == LOC_ORBIT) step++; break;
      case 12: { auto n = galaxy::neighbours(g.gx, g.gy, g.sys.warpRange()); check(!n.empty(), "есть звёзды в радиусе прыжка");
        for (auto& [x, y] : n) if ((x != g.gx || y != g.gy)) { g.sys.fuel = 100; g.sys.heat = 10; g.jump(x, y); break; } check(g.loc == LOC_JUMP, "прыжок начат"); step++; } break;
      case 13: for (int i = 0; i < 8 && g.loc == LOC_JUMP; i++) tick(none); if (g.loc == LOC_ORBIT) { check(true, "прибыли в новую систему"); printf("     %s, планет %zu\n", g.system.name.c_str(), g.system.planets.size()); step++; } break;
      case 14: g.exitShip(); for (int i = 0; i < 4; i++) { Controls c; c.move = 1; tick(c); } check(g.who == EVA, "выход в открытый космос"); g.enterShip(); step++; break;
      case 15: { int x = g.gx, y = g.gy, p = g.pidx; int fe = g.sys.inv[R_IRON]; check(g.save(), "сохранение"); g.sys = Systems(); g.gx += 99; check(g.load(), "загрузка"); check(g.gx == x && g.gy == y && g.pidx == p && g.sys.inv[R_IRON] == fe, "состояние восстановлено"); step++; } break;
      case 16: g.sys.health = -5; g.update(dt, none); check(g.screen == SCR_DEAD, "смерть ведёт на экран конца"); step++; break;
      case 17: g.pendingAction = 1; step++; break;
      default: check(g.screen == SCR_PLAY, "новая игра после конца"); printf("СКВОЗНОЙ ПРОГОН: %s (ошибок %d)\n", errors ? "есть ошибки" : "всё прошло", errors); done = true; break;
    }
  }
};

static void saveShot(gpu::Image& img, const std::string& path) {
  std::vector<uint8_t> px; gpu::readback(img, px);
  for (size_t i = 3; i < px.size(); i += 4) px[i] = 255;
  stbi_write_png(path.c_str(), img.w, img.h, 4, px.data(), img.w * 4);
  printf("снимок: %s\n", path.c_str());
}

struct Shot {
  std::string file, scene = "menu"; int frames = 12, planet = -1, w = 1600, h = 900;
  float yaw = 1e9f, pitch = 1e9f, tod = -1, dist = 6; bool noUi = false; int biome = -1, diet = 0, walk = -1; float run = 0;
};

// проверка походки: зверь идёт (или бежит при --run) N кадров по 1/60; считаем, скользят ли опорные лапы и касаются ли земли
static const Beast* walkTest(Game& g, Beast& b, const Shot& s) {
  const BeastKind& k = g.fauna.kinds[b.kind];
  std::vector<vec3> prev(k.leg.size()); std::vector<uint8_t> was(k.leg.size(), 0);
  double slip = 0, gap = 0, speed = 0, tilt = 0, roll = 0; int ns = 0, n = 0;
  for (int f = 0; f < s.walk; f++) {
    vec3 fwd{std::sin(b.yaw), 0, std::cos(b.yaw)};
    b.state = s.run > 0 && k.diet == 0 ? 2 : 1; b.timer = 100; b.goal = b.pos + fwd * 30.f; b.home = b.pos;
    g.fauna.update(*g.planet, 1 / 60.f, b.pos, false);
    bool measure = f > s.walk / 3;
    for (size_t i = 0; i < k.leg.size(); i++) {
      const auto& lg = k.leg[i]; vec3 w = (b.M * (b.bones[(size_t)lg.bone + 1] * vec4(lg.foot, 1))).xyz();
      bool st = b.gait.stance[i] && b.gait.lift[i] == 0;
      if (measure && st && was[i]) { vec3 d = w - prev[i]; slip += std::sqrt(d.x * d.x + d.z * d.z) * 60; gap += std::fabs(w.y - g.planet->height(w.x, w.z) - lg.foot.y); ns++; }
      prev[i] = w; was[i] = st;
    }
    if (measure) { speed += b.speed; tilt += std::fabs(b.gait.pitch); roll += std::fabs(b.gait.roll); n++; }
  }
  if (ns) printf("походка: ног %d, скорость %.2f м/с, скольжение опорной лапы %.3f м/с, отрыв от земли %.3f м (бедро %.2f м), тангаж %.3f, крен %.3f рад\n", k.legs, speed / n, slip / ns, gap / ns, k.hipY, tilt / n, roll / n);
  return &b;
}

// расставляет игру в нужное для снимка положение
static void stage(Game& g, const Shot& s) {
  if (s.scene == "menu") return;
  g.quickstart = true; g.newGame(); g.fade = 0; g.noticeT = 0;
  if (s.planet >= 0) g.pidx = std::min(s.planet, (int)g.system.planets.size() - 1);
  if (s.biome >= 0) {   // ближайшая система с планетой такого биома
    float best = 1e9f;
    for (auto& [x, y] : galaxy::neighbours(g.gx, g.gy, 150)) {
      SystemDesc n = galaxy::system(x, y); float d = galaxy::distance(g.gx, g.gy, x, y);
      if (d < best) for (size_t i = 0; i < n.planets.size(); i++) if (n.planets[i].biome == s.biome) { best = d; g.system = n; g.pidx = (int)i; break; }
    }
    printf("планета: %s (%s)\n", g.here().name.c_str(), biomeName(g.here().biome));
  }
  if (s.scene == "cockpit") { g.pos = {0, 0, -1.2f}; g.pitch = -.14f; g.sys.fault[F_LAMP] = false; }
  else if (s.scene == "dark") { g.pos = {0, 0, -1.2f}; g.pitch = -.14f; }
  else if (s.scene == "cabin") { g.pos = {0, 0, -2.6f}; g.yaw = PI; g.pitch = -.18f; g.sys.fault[F_LAMP] = false; }
  else if (s.scene == "nav") { g.pos = {0, 0, -2.4f}; g.seated = true; g.panel = P_NAV; }
  else if (s.scene == "bench") { g.pos = {0, 0, 2.5f}; g.yaw = -PI * .5f; g.panel = P_BENCH; }
  else if (s.scene == "map") { g.panel = P_GALAXY; }
  else if (s.scene == "eva") { g.exitShip(); g.pos = {-9, 4, 9}; g.yaw = -.85f; g.pitch = -.18f; }
  else if (s.scene == "warp") { g.pos = {0, 0, -1.6f}; g.sys.fault[F_LAMP] = false; g.travel((g.pidx + 1) % (int)g.system.planets.size(), true); g.transT = 3; g.pitch = -.08f; }
  else if (s.scene == "surface" || s.scene == "window" || s.scene == "ship" || s.scene == "creature") {
    g.buildSurface(); g.loc = LOC_SURFACE; g.sys.fault[F_LAMP] = false;
    if (s.tod >= 0) g.dayBase = s.tod;
    if (s.scene == "window") { g.pos = {0, 0, -3.4f}; g.pitch = -.08f; }
    else {
      g.exitShip();
      if (s.scene == "surface") { g.pos = (g.shipMatrix() * vec4(0, 0, -11, 1)).xyz(); g.pos.y = g.planet->height(g.pos.x, g.pos.z); g.yaw = g.shipYaw; g.pitch = .02f; }
      if (s.scene == "ship") { g.pos = (g.shipMatrix() * vec4(-13, 0, -11, 1)).xyz(); g.pos.y = g.planet->height(g.pos.x, g.pos.z) + .2f; g.yaw = g.shipYaw - 2.27f; g.pitch = .04f; }
      if (s.scene == "creature") {
        for (int i = 0; i < 30; i++) g.fauna.update(*g.planet, .1f, g.planet->landing, false);
        const Beast* b = nullptr; for (const Beast& k : g.fauna.beasts) if (g.fauna.kinds[k.kind].diet == s.diet) { b = &k; break; }
        if (!b && !g.fauna.beasts.empty()) b = &g.fauna.beasts[0];
        if (b && s.walk >= 0) b = walkTest(g, const_cast<Beast&>(*b), s);
        if (b) {
          const BeastKind& kd = g.fauna.kinds[b->kind]; vec3 side{std::cos(b->yaw), 0, -std::sin(b->yaw)}, fw{std::sin(b->yaw), 0, std::cos(b->yaw)};
          vec3 p = b->pos + (s.walk >= 0 ? side * 1.1f : side * .9f + fw * .55f) * s.dist * .5f * kd.size; p.y = std::max(g.planet->height(p.x, p.z), b->pos.y - .3f);
          g.pos = p; vec3 d = b->pos + vec3(0, kd.hipY * .9f, 0) - (p + vec3(0, 1.66f, 0)); g.yaw = std::atan2(-d.x, -d.z); g.pitch = std::atan2(d.y, std::sqrt(d.x * d.x + d.z * d.z));
          printf("зверь: %s (%s)\n%s", kd.name.c_str(), kd.role.c_str(), kd.traits.c_str());
        }
      }
    }
  }
  if (s.yaw < 1e8f) g.yaw += s.yaw * PI / 180;
  if (s.pitch < 1e8f) g.pitch = s.pitch * PI / 180;
  g.noticeT = 0; g.fade = 0;
}

int main(int argc, char** argv) {
  Shot shot; bool fullscreen = true; int quality = -1; uint32_t seed = 0;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i]; auto next = [&]() { return i + 1 < argc ? std::string(argv[++i]) : std::string(); };
    if (a == "--simtest") return simTest();
    else if (a == "--windowed") fullscreen = false;
    else if (a == "--quality") quality = atoi(next().c_str());
    else if (a == "--seed") seed = (uint32_t)strtoul(next().c_str(), nullptr, 10);
    else if (a == "--shot") shot.file = next();
    else if (a == "--scene") shot.scene = next();
    else if (a == "--frames") shot.frames = std::max(1, atoi(next().c_str()));
    else if (a == "--walk") shot.walk = std::max(0, atoi(next().c_str()));
    else if (a == "--run") shot.run = 1;
    else if (a == "--planet") shot.planet = atoi(next().c_str());
    else if (a == "--size") sscanf(next().c_str(), "%dx%d", &shot.w, &shot.h);
    else if (a == "--yaw") shot.yaw = (float)atof(next().c_str());
    else if (a == "--pitch") shot.pitch = (float)atof(next().c_str());
    else if (a == "--tod") shot.tod = (float)atof(next().c_str());
    else if (a == "--dist") shot.dist = (float)atof(next().c_str());
    else if (a == "--no-ui") shot.noUi = true;
    else if (a == "--biome") shot.biome = atoi(next().c_str());
    else if (a == "--diet") shot.diet = atoi(next().c_str());
  }
  bool test = !shot.file.empty();
  if (!app::create(test ? shot.w : 1600, test ? shot.h : 900, fullscreen && !test, test, "Дрейф")) { fprintf(stderr, "Не удалось открыть окно\n"); return 1; }
  if (!gpu::init(app::win, !test)) {
#ifdef _WIN32
    MessageBoxW(nullptr, L"Нужна видеокарта с поддержкой Vulkan 1.3 и свежий драйвер.", L"Дрейф", MB_ICONERROR);
#endif
    fprintf(stderr, "Нет подходящей видеокарты (Vulkan 1.3)\n"); return 2;
  }
  rnd::init();
  if (!ui::init(app::win, 1.f, "")) return 3;
  std::string dir = exeDirectory(argv[0]);
  if (!assets::init(dir)) { fprintf(stderr, "Нет папки assets рядом с программой\n");
#ifdef _WIN32
    MessageBoxW(nullptr, L"Рядом с Drift.exe нужна папка assets.", L"Дрейф", MB_ICONERROR);
#endif
    return 4; }

  // одна галактика на всех: стартовая система спроектирована так, чтобы первая цепочка ремонта проходилась
  Game g; g.init(seed ? seed : 7u);
  if (quality >= 0) g.quality = quality;
  if (!test) audio::init();
  Flow flow; bool flowing = shot.scene == "flow";
  if (flowing) g.screen = SCR_PLAY;
  else if (test) stage(g, shot);

  rnd::View* view = rnd::newView(); gpu::Image uiImg;
  Frame frame; int f = 0, curQuality = -1; double last = app::time();
  bool locked = false;
  while (!app::shouldClose() && !g.quit) {
    app::poll();
    if (app::minimized()) { app::waitEvents(.1); last = app::time(); continue; }
    double now = app::time(); float dt = (float)std::min(now - last, .05); last = now;
    if (test) dt = 1 / 30.f;
    bool wantLock = !test && !g.wantsCursor() && !g.pendingLand;
    if (wantLock != locked) { locked = wantLock; app::setCursorLocked(locked); }
    Controls c;
    if (!test) {
      const app::Input& in = app::in;
      if (in.pressed(K_F11)) app::toggleFullscreen();
      c.esc = in.pressed(K_ESC); c.tab = in.pressed(K_TAB);
      if (locked) {
        c.mx = (float)in.dx; c.my = (float)in.dy;
        c.move = (in.down(K_W) ? 1.f : 0) - (in.down(K_S) ? 1.f : 0); c.strafe = (in.down(K_D) ? 1.f : 0) - (in.down(K_A) ? 1.f : 0);
        c.vert = (in.down(K_SPACE) ? 1.f : 0) - (in.down(K_LCTRL) ? 1.f : 0);
        c.run = in.down(K_LSHIFT); c.jump = in.pressed(K_SPACE); c.use = in.down(K_E); c.usePressed = in.pressed(K_E);
        c.fire = in.mdown(0); c.firePressed = in.mpressed(0); c.scan = in.pressed(K_F); c.lamp = in.pressed(K_L);
      }
    }
    VkCommandBuffer cmd = gpu::beginFrame(); int sw, sh; gpu::resized(sw, sh);
    if ((int)uiImg.w != sw || (int)uiImg.h != sh) { gpu::waitIdle(); gpu::destroy(uiImg); uiImg = gpu::image(sw, sh, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT); }
    ui::newFrame();
    ImVec2 sz = ImGui::GetIO().DisplaySize;
    bool landNow = g.pendingLand && f > 0;
    if (flowing) flow.run(g);
    else if (!test) g.update(dt, c);
    else if (f > 0) { Controls none; float t = g.transT; g.update(shot.scene == "creature" && shot.walk < 0 ? 1 / 30.f : 1e-4f, none); if (shot.scene == "warp") g.transT = t; g.noticeT = 0; g.fade = 0; }
    else g.update(1e-4f, Controls());
    g.compose(frame, dt);
    rnd::resize(view, std::max(1, (int)sz.x), std::max(1, (int)sz.y));
    if (curQuality != g.quality) { curQuality = g.quality; rnd::setQuality(view, curQuality); }
    rnd::Overlay ov;
    rnd::render(cmd, view, 0, frame.cam, frame.draws, frame.lights, frame.sun, frame.env, g.time + (test ? f / 30.f : 0), dt, ov, &frame.emitters);
    ImGui::GetBackgroundDrawList()->AddImage(ui::tex(rnd::viewTex(view)), {0, 0}, sz);
    if (!shot.noUi) g.drawUi();
    ui::render(cmd, uiImg, {0, 0, 0, 1});
    gpu::endFrame(uiImg); meshes::nextFrame();
    // посадка — после кадра с заставкой: генерация занимает несколько секунд
    if (landNow) { g.pendingLand = false; g.land(); last = app::time(); }
    if (g.pendingAction) { g.runPending(); last = app::time(); }
    f++;
    if (flowing && !flow.done && f < 400) continue;
    if (test && f >= (flowing ? 0 : shot.frames)) { gpu::waitIdle(); saveShot(uiImg, shot.file); break; }
  }
  if (!test && g.screen == SCR_PLAY) g.save();
  gpu::waitIdle(); gpu::savePipelineCache();
  audio::shutdown();
  return flow.errors ? 5 : 0;
}
