// Quanta Engine — точка входа.
//   quanta                       менеджер проектов → редактор
//   quanta --path <папка>        открыть проект в редакторе
//   quanta --run <папка>         запустить игру проекта
//   экспортированная игра        (пак встроен в exe или лежит рядом как .pck) — сразу игра
// Проверка без окна: --shot файл.png --frames N [--ws 0..3] [--play] [--select путь] [--script res://x.lua] [--demo папка]
#include "core/util.h"
#include "platform/app.h"
#include "gfx/vk.h"
#include "render/renderer.h"
#include "render/mesh.h"
#include "scene/node.h"
#include "scene/world.h"
#include "editor/ui.h"
#include "editor/editor.h"
#include "editor/ed.h"
#include "game/runtime.h"
#include <GLFW/glfw3.h>
#include <stb_image.h>
#include <stb_image_write.h>
#include <cstring>
#include "editor/gen_logo.inc"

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
static float readUiScale() {
  std::string cfg; if (fs::readText(fs::join(fs::configDir(), "editor_settings.cfg"), cfg)) { size_t p = cfg.find("ui_scale = "); if (p != std::string::npos) { float s = (float)atof(cfg.c_str() + p + 11); if (s >= .5f && s <= 3) return s; } }
  return 0;
}

// ---------------- игра (экспорт или --run) ----------------
static int runGame(const std::string& dir, const std::string& shot, int frames, bool hidden) {
  project::dir = dir; game::Settings cfg; game::loadSettings(dir, cfg);
  if (!app::create(cfg.width, cfg.height, cfg.fullscreen && shot.empty(), hidden, cfg.name.c_str())) return 1;
  setWindowIcon();
  if (!gpu::init(app::win, cfg.vsync)) return 2;
  rnd::init(); classdb::init();
  if (!ui::init(app::win, 1.f, "")) return 3;
  game::hud::font = ui::fontHud;
  rnd::View* view = rnd::newView(); gpu::Image uiImg;
  auto R = std::make_unique<game::Runtime>(); R->cfg = cfg; R->embedded = false;
  std::string err; std::unique_ptr<Node> sc;
  if (!cfg.mainScene.empty()) sc = loadSceneFile(project::abs(cfg.mainScene), &err);
  std::string fatal = sc ? "" : (cfg.mainScene.empty() ? "В проекте не выбрана главная сцена." : "Не удалось загрузить " + cfg.mainScene + ": " + err);
  if (sc) R->start(std::move(sc), cfg.mainScene);
  int f = 0; double last = app::time();
  while (!app::shouldClose()) {
    app::poll(); if (app::minimized()) { app::waitEvents(.1); continue; }
    double now = app::time(); float dt = (float)std::min(now - last, .1); last = now; if (hidden) dt = 1 / 60.f;
    VkCommandBuffer c = gpu::beginFrame(); int sw, sh; gpu::resized(sw, sh);
    if ((int)uiImg.w != sw || (int)uiImg.h != sh) { gpu::waitIdle(); gpu::destroy(uiImg); uiImg = gpu::image(sw, sh, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT); }
    ui::newFrame();
    ImDrawList* dl = ImGui::GetBackgroundDrawList(); ImVec2 sz = ImGui::GetIO().DisplaySize;
    if (fatal.empty()) {
      game::Runtime::FrameIn fi; fi.pos = {0, 0}; fi.size = sz; fi.focused = glfwGetWindowAttrib(app::win, GLFW_FOCUSED) || hidden; fi.hovered = true; fi.dt = dt;
      R->update(fi); if (R->quit) break;
      rnd::resize(view, std::max(1, (int)sz.x), std::max(1, (int)sz.y)); R->render(c, view, 0, dt);
      dl->AddImage(ui::tex(rnd::viewTex(view)), {0, 0}, sz); R->drawHud(dl, {0, 0}, sz);
    } else { dl->AddRectFilled({0, 0}, sz, IM_COL32(20, 22, 28, 255)); dl->AddText({40, 40}, IM_COL32(255, 140, 140, 255), fatal.c_str()); }
    ui::render(c, uiImg, {0, 0, 0, 1});
    gpu::endFrame(uiImg); meshes::nextFrame(); world::tick();
    if (!shot.empty() && ++f >= frames) { gpu::waitIdle(); saveShot(uiImg, shot); break; }
  }
  gpu::waitIdle(); R.reset(); return 0;
}

int main(int argc, char** argv) {
  std::string shot, path, run, demo, select, script, focus, cmd; int frames = 30, ws = -1; bool play = false, pmOnly = false; float scale = 0;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i]; auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
    if (a == "--shot") shot = next(); else if (a == "--frames") frames = atoi(next().c_str()); else if (a == "--path" || a == "-e") path = next();
    else if (a == "--run") run = next(); else if (a == "--demo") demo = next(); else if (a == "--ws") ws = atoi(next().c_str()); else if (a == "--play") play = true;
    else if (a == "--select") select = next(); else if (a == "--script") script = next(); else if (a == "--manager") pmOnly = true; else if (a == "--focus") focus = next(); else if (a == "--console") cmd = next(); else if (a == "--scale") scale = (float)atof(next().c_str());
    else if (fs::exists(fs::join(a, "project.quanta"))) path = a;
  }
  bool hidden = !shot.empty();
  // экспортированная игра: пак внутри exe или рядом
  std::string exe = fs::exePath(); uint64_t off = fs::embeddedPackOffset(exe); std::string pck = fs::join(fs::parent(exe), fs::stem(exe) + ".pck");
  if (path.empty() && run.empty() && demo.empty() && !pmOnly && ((off && fs::mountPack(exe, off)) || (fs::exists(pck) && fs::mountPack(pck, 0)))) return runGame("pck://", shot, frames, hidden);
  if (!run.empty()) return runGame(fs::normalize(run), shot, frames, hidden);
  if (!demo.empty()) { if (!fs::exists(fs::join(demo, "project.quanta"))) { std::string err; if (!pm::createProject(demo, "Демо Quanta", 1, &err)) { loge("%s", err.c_str()); return 4; } } path = demo; }

  // редактор
  if (!app::create(1600, 900, false, hidden, "Quanta Engine")) return 1;
  setWindowIcon();
  if (!hidden) glfwMaximizeWindow(app::win);
  if (!gpu::init(app::win, true)) return 2;
  rnd::init(); classdb::init();
  if (scale <= 0) scale = readUiScale();
  if (scale <= 0) { float sx = 1, sy = 1; glfwGetWindowContentScale(app::win, &sx, &sy); scale = std::max(1.f, std::round(sx * 4) / 4); }
  std::string ini = hidden ? "" : fs::join(fs::configDir(), "editor_layout.ini"); fs::mkdirs(fs::configDir());
  if (!ui::init(app::win, scale, ini)) return 3;
  game::hud::font = ui::fontHud;
  bool manager = true;
  if (!path.empty()) { if (ed::openProject(fs::normalize(path))) manager = false; else loge("Не найден проект: %s", path.c_str()); }
  if (!manager && (ws >= 0 || play)) ed::testSetup(ws < 0 ? 1 : ws, play);
  if (!manager && !select.empty()) { if (Node* r = ed::root()) if (Node* n = select == "." ? r : r->find(select)) ed::select(n); }
  if (!manager && !script.empty()) ed::openScript(script, 0);
  bool pendingTest = !manager && (!focus.empty() || !cmd.empty());
  gpu::Image uiImg; int f = 0; double last = app::time(); std::string title;
  while (true) {
    app::poll();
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
  gpu::waitIdle(); if (!manager) ed::shutdown(); ui::shutdown(); return 0;
}
