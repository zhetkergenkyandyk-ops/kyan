// Android: точка входа игры (NativeActivity). Игра лежит в APK как assets/game.pck (без сжатия),
// настройки экспорта — assets/android.cfg (качество, экранное управление).
#ifdef __ANDROID__
#include "app.h"
#include "android.h"
#include "../core/util.h"
#include "../gfx/vk.h"
#include "../render/renderer.h"
#include "../render/mesh.h"
#include "../scene/node.h"
#include "../scene/world.h"
#include "../editor/ui.h"
#include "../editor/ed.h"
#include "../game/runtime.h"
#include "../game/audio.h"
#include <android/configuration.h>
#include <android_native_app_glue.h>
#include <android/asset_manager.h>
#include <android/native_window.h>
#include <cstdlib>
#include <memory>

static std::string readAsset(android_app* a, const char* name) {
  AAsset* as = AAssetManager_open(a->activity->assetManager, name, AASSET_MODE_BUFFER); if (!as) return "";
  std::string s((size_t)AAsset_getLength(as), 0); if (!s.empty()) AAsset_read(as, &s[0], s.size()); AAsset_close(as); return s;
}
static std::string cfgVal(const std::string& cfg, const char* key) {
  std::string k = std::string(key) + "="; size_t p = 0;
  while ((p = cfg.find(k, p)) != std::string::npos) { if (p == 0 || cfg[p - 1] == '\n') { size_t e = cfg.find('\n', p); std::string v = cfg.substr(p + k.size(), e == std::string::npos ? std::string::npos : e - p - k.size()); while (!v.empty() && (v.back() == '\r' || v.back() == ' ')) v.pop_back(); return v; } p++; }
  return "";
}
// без Vulkan 1.3: сообщение рисуется процессором прямо в окно, пока игру не закроют
static void fatalScreen(const std::string& msg) {
  logf("%s", msg.c_str());
  while (!app::shouldClose()) {
    app::poll(.25);
    if (app::in.pressed(K_ESC)) { app::requestClose(); break; }
    ANativeWindow* w = (ANativeWindow*)app::nativeWindow(); if (!w) continue;
    ANativeWindow_setBuffersGeometry(w, 0, 0, WINDOW_FORMAT_RGBA_8888);
    ANativeWindow_Buffer b; if (ANativeWindow_lock(w, &b, nullptr) != 0) continue;
    if (b.format == WINDOW_FORMAT_RGBA_8888 || b.format == WINDOW_FORMAT_RGBX_8888)
      ui::cpuText((uint32_t*)b.bits, b.width, b.height, b.stride, msg, std::max(18.f, std::min(b.width, b.height) / 26.f));
    ANativeWindow_unlockAndPost(w);
  }
}

static int runGameAndroid(const std::string& cfgText) {
  project::dir = "pck://"; game::Settings cfg; game::loadSettings("pck://", cfg);
  // мобильные настройки по умолчанию (меняются в окне экспорта)
  std::string v;
  cfg.quality = (v = cfgVal(cfgText, "quality")).empty() ? 1 : std::max(0, std::min(5, atoi(v.c_str())));
  cfg.renderScale = (v = cfgVal(cfgText, "render_scale")).empty() ? .75f : std::max(.25f, std::min(2.f, (float)atof(v.c_str())));
  cfg.dynamicRes = (v = cfgVal(cfgText, "dynamic_res")).empty() ? true : v != "0";
  cfg.targetFps = (v = cfgVal(cfgText, "fps")).empty() ? 60 : std::max(20, atoi(v.c_str()));
  cfg.frameStats = cfgVal(cfgText, "stats") == "1"; cfg.polyCounter = false;
  cfg.frameLimit = -1;   // на телефонах и планшетах — только вертикальная синхронизация (экономит батарею и не греет)
  if (!app::create(cfg.width, cfg.height, true, false, cfg.name.c_str())) return 1;
  if (!gpu::init(nullptr, true)) {
    gpu::surfaceRelease();
    fatalScreen("Игре нужен Vulkan 1.3. Не запустился ни Vulkan видеокарты, ни встроенный программный Vulkan (в APK нет lib/arm64-v8a/libvulkan_lvp.so или устройство не arm64). Экспортируйте игру заново с «Встроенным Vulkan 1.3» или запустите её на другом устройстве.\n\n"
                "This game needs Vulkan 1.3. Neither the GPU driver nor the bundled software Vulkan could start (the APK has no lib/arm64-v8a/libvulkan_lvp.so or the device is not arm64). Export the game again with \"Bundled Vulkan 1.3\" or use another device.\n\n«Назад» / Back — выход / exit.");
    return 2;
  }
  app::gpuReady(true);
  if (gpu::cpuMode()) {   // встроенный программный Vulkan: рисует процессор — меньше пикселей и самое лёгкое качество
    v = cfgVal(cfgText, "cpu_res"); app::cpuRender(v.empty() ? 960 : atoi(v.c_str()));
    cfg.quality = 0; cfg.renderScale = std::min(cfg.renderScale, .75f); cfg.dynamicRes = true; cfg.targetFps = std::min(cfg.targetFps, 30);
    logf("Android: встроенный Vulkan 1.3, кадр %dx%d", app::width, app::height);
  }
  rnd::init(); classdb::init();
  float scale = std::max(1.f, std::min(app::width, app::height) / 720.f);
  if (!ui::init(nullptr, scale, "")) return 3;
  game::hud::font = ui::fontHud;
  rnd::View* view = rnd::newView(); gpu::Image uiImg;
  auto R = std::make_unique<game::Runtime>(); R->cfg = cfg; R->embedded = false;
  std::string err; std::unique_ptr<Node> sc;
  if (!cfg.mainScene.empty()) sc = loadSceneFile(project::abs(cfg.mainScene), &err);
  std::string fatal = sc ? "" : (cfg.mainScene.empty() ? "В проекте не выбрана главная сцена." : "Не удалось загрузить " + cfg.mainScene + ": " + err);
  if (sc) R->start(std::move(sc), cfg.mainScene);
  double last = app::time(); bool away = false;
  while (!app::shouldClose()) {
    app::poll();
    if (app::minimized()) {   // свёрнуто: звук на паузу, кадры не рисуются
      if (!away && fatal.empty()) audio::setPaused(R.get(), true); away = true;
      app::waitEvents(.1); last = app::time(); continue;
    }
    if (away) { away = false; if (fatal.empty() && !R->paused) audio::setPaused(R.get(), false); }
    double now = app::time(); float dt = (float)std::min(now - last, .1); last = now;
    VkCommandBuffer c = gpu::beginFrame(); int sw, sh; gpu::resized(sw, sh);
    if ((int)uiImg.w != sw || (int)uiImg.h != sh) { gpu::waitIdle(); gpu::destroy(uiImg); uiImg = gpu::image(sw, sh, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT); }
    ui::newFrame();
    ImDrawList* dl = ImGui::GetBackgroundDrawList(); ImVec2 sz = ImGui::GetIO().DisplaySize;
    if (fatal.empty()) {
      game::Runtime::FrameIn fi; fi.pos = {0, 0}; fi.size = sz; fi.focused = app::focused(); fi.hovered = true; fi.dt = dt;
      R->update(fi); if (R->quit) { app::requestClose(); break; }
      rnd::resize(view, std::max(1, (int)sz.x), std::max(1, (int)sz.y)); R->render(c, view, 0, dt);
      dl->AddImage(ui::tex(rnd::viewTex(view)), {0, 0}, sz); R->drawHud(dl, {0, 0}, sz);
      app::drawTouchControls(ImGui::GetForegroundDrawList());
      if (cfg.frameStats) ui::frameStats(ImGui::GetForegroundDrawList(), {12, 10}, scale);
    } else { dl->AddRectFilled({0, 0}, sz, IM_COL32(20, 22, 28, 255)); dl->AddText(ui::fontMain, 24 * scale, {40, 40}, IM_COL32(255, 140, 140, 255), fatal.c_str(), nullptr, sz.x - 80); }
    ui::render(c, uiImg, {0, 0, 0, 1});
    gpu::endFrame(uiImg); meshes::nextFrame(); world::tick();
  }
  gpu::waitIdle(); gpu::savePipelineCache(); R.reset(); return 0;
}

void android_main(android_app* a) {
  app::androidInit(a);
  // папка данных приложения: сохранения (user://), журнал, кэш конвейеров
  if (a->activity->internalDataPath) { setenv("HOME", a->activity->internalDataPath, 1); setenv("XDG_CONFIG_HOME", a->activity->internalDataPath, 1); }
  // язык системы → LANG (по нему движок выбирает язык игры и надписей)
  { char lang[3] = {0}, cc[3] = {0}; AConfiguration_getLanguage(a->config, lang); AConfiguration_getCountry(a->config, cc);
    if (lang[0]) { std::string l = std::string(lang, 2) + (cc[0] ? "_" + std::string(cc, 2) : "") + ".UTF-8"; setenv("LANG", l.c_str(), 1); } }
  std::string cfgText = readAsset(a, "android.cfg");
  app::touchConfig(cfgText.empty() ? "touch=1\njoystick=1\nlook=1\nbutton=32:Прыжок\nbutton=69:E\nbutton=-1:Огонь\n" : cfgText);
  AAsset* pk = AAssetManager_open(a->activity->assetManager, "game.pck", AASSET_MODE_BUFFER);
  const void* data = pk ? AAsset_getBuffer(pk) : nullptr;
  if (!data || !fs::mountPackMem(data, (size_t)AAsset_getLength(pk))) {
    app::create(0, 0, true, false, "");
    fatalScreen("В APK нет игры (assets/game.pck). Экспортируйте проект заново из Quanta Engine: Проект → Экспорт игры → Android (APK).\n\n"
                "The APK has no game data (assets/game.pck). Export the project again from Quanta Engine: Project → Export game → Android (APK).");
  } else {
    AAsset_close(pk); pk = nullptr;   // пак уже разобран в память
    runGameAndroid(cfgText);
  }
  if (pk) AAsset_close(pk);
  // NativeActivity: выйти из процесса, иначе при следующем запуске останется старое состояние движка
  _exit(0);
}
#endif
