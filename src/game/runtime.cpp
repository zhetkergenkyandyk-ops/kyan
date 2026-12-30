#include <chrono>
#include "runtime.h"
#include "lua_api.h"
#include "audio.h"
#include "../scene/particles.h"
#include "../core/util.h"
#include "../platform/app.h"
#include <GLFW/glfw3.h>
#include <sstream>
#include <algorithm>
#include <cstring>

namespace game {
Runtime* active = nullptr;

// ---------------- клавиши ----------------
static std::vector<std::pair<int, std::string>>& keyTable() {
  static std::vector<std::pair<int, std::string>> t;
  if (!t.empty()) return t;
  for (int c = 'A'; c <= 'Z'; c++) t.push_back({c, std::string(1, (char)c)});
  for (int c = '0'; c <= '9'; c++) t.push_back({c, std::string(1, (char)c)});
  t.insert(t.end(), {{GLFW_KEY_SPACE, "Space"}, {GLFW_KEY_ENTER, "Enter"}, {GLFW_KEY_ESCAPE, "Escape"}, {GLFW_KEY_TAB, "Tab"}, {GLFW_KEY_BACKSPACE, "Backspace"},
    {GLFW_KEY_LEFT, "Left"}, {GLFW_KEY_RIGHT, "Right"}, {GLFW_KEY_UP, "Up"}, {GLFW_KEY_DOWN, "Down"}, {GLFW_KEY_LEFT_SHIFT, "Shift"}, {GLFW_KEY_LEFT_CONTROL, "Ctrl"},
    {GLFW_KEY_LEFT_ALT, "Alt"}, {GLFW_KEY_RIGHT_SHIFT, "RShift"}, {GLFW_KEY_RIGHT_CONTROL, "RCtrl"}, {GLFW_KEY_RIGHT_ALT, "RAlt"}, {GLFW_KEY_INSERT, "Insert"},
    {GLFW_KEY_DELETE, "Delete"}, {GLFW_KEY_HOME, "Home"}, {GLFW_KEY_END, "End"}, {GLFW_KEY_PAGE_UP, "PageUp"}, {GLFW_KEY_PAGE_DOWN, "PageDown"},
    {GLFW_KEY_CAPS_LOCK, "CapsLock"}, {GLFW_KEY_MINUS, "Minus"}, {GLFW_KEY_EQUAL, "Equal"}, {GLFW_KEY_COMMA, "Comma"}, {GLFW_KEY_PERIOD, "Period"},
    {GLFW_KEY_SLASH, "Slash"}, {GLFW_KEY_SEMICOLON, "Semicolon"}, {GLFW_KEY_APOSTROPHE, "Apostrophe"}, {GLFW_KEY_LEFT_BRACKET, "BracketLeft"},
    {GLFW_KEY_RIGHT_BRACKET, "BracketRight"}, {GLFW_KEY_BACKSLASH, "Backslash"}, {GLFW_KEY_GRAVE_ACCENT, "QuoteLeft"}, {GLFW_KEY_KP_ENTER, "KpEnter"}});
  for (int i = 0; i < 12; i++) t.push_back({GLFW_KEY_F1 + i, "F" + std::to_string(i + 1)});
  for (int i = 0; i < 10; i++) t.push_back({GLFW_KEY_KP_0 + i, "Kp" + std::to_string(i)});
  const char* mb[] = {"Mouse Left", "Mouse Right", "Mouse Middle", "Mouse 4", "Mouse 5"}; for (int i = 0; i < 5; i++) t.push_back({600 + i, mb[i]});
  const char* pb[] = {"Pad A", "Pad B", "Pad X", "Pad Y", "Pad LB", "Pad RB", "Pad Back", "Pad Start", "Pad Guide", "Pad LStick", "Pad RStick", "Pad Up", "Pad Right", "Pad Down", "Pad Left"};
  for (int i = 0; i < 15; i++) t.push_back({700 + i, pb[i]});
  const char* ax[] = {"Pad LX-", "Pad LX+", "Pad LY-", "Pad LY+", "Pad RX-", "Pad RX+", "Pad RY-", "Pad RY+", "Pad LT", "Pad LT+", "Pad RT", "Pad RT+"};
  for (int i = 0; i < 12; i++) if (i != 9 && i != 11) t.push_back({800 + i, ax[i]});
  return t;
}
std::string keyName(int c) { for (auto& k : keyTable()) if (k.first == c) return k.second; return "Key" + std::to_string(c); }
int keyCode(const std::string& n) {
  for (auto& k : keyTable()) if (k.second == n) return k.first;
  if (n.size() == 1) { char c = (char)toupper((unsigned char)n[0]); for (auto& k : keyTable()) if (k.second.size() == 1 && k.second[0] == c) return k.first; }
  std::string l = n; for (auto& c : l) c = (char)tolower((unsigned char)c);
  for (auto& k : keyTable()) { std::string x = k.second; for (auto& c : x) c = (char)tolower((unsigned char)c); if (x == l) return k.first; }
  if (l == "escape" || l == "esc") return GLFW_KEY_ESCAPE; if (l == "return") return GLFW_KEY_ENTER; if (l == "control") return GLFW_KEY_LEFT_CONTROL;
  return -1;
}
std::vector<std::string> allKeyNames() { std::vector<std::string> r; for (auto& k : keyTable()) r.push_back(k.second); return r; }

// ---------------- настройки проекта ----------------
void defaultActions(Settings& s) {
  s.actions = {{"ui_accept", {"Enter", "KpEnter", "Space", "Pad A"}}, {"ui_cancel", {"Escape", "Pad B"}},
    {"ui_left", {"Left", "Pad Left", "Pad LX-"}}, {"ui_right", {"Right", "Pad Right", "Pad LX+"}}, {"ui_up", {"Up", "Pad Up", "Pad LY-"}}, {"ui_down", {"Down", "Pad Down", "Pad LY+"}},
    {"move_left", {"A", "Left", "Pad LX-"}}, {"move_right", {"D", "Right", "Pad LX+"}}, {"move_forward", {"W", "Up", "Pad LY-"}}, {"move_back", {"S", "Down", "Pad LY+"}},
    {"jump", {"Space", "Pad A"}}, {"sprint", {"Shift", "Pad LB"}}, {"interact", {"E", "Pad X"}}, {"fire", {"Mouse Left", "Pad RT"}}};
}
static std::vector<std::string> strList(const std::string& v) { std::vector<std::string> r; size_t i = 0; while ((i = v.find('"', i)) != std::string::npos) { size_t e = v.find('"', i + 1); if (e == std::string::npos) break; r.push_back(v.substr(i + 1, e - i - 1)); i = e + 1; } return r; }
bool loadSettings(const std::string& dir, Settings& s) {
  s = Settings(); defaultActions(s);
  std::string t; if (!fs::readText(fs::join(dir, "project.quanta"), t)) return false;
  std::stringstream ss(t); std::string line, sec; bool inputSeen = false;
  while (std::getline(ss, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back(); if (line.empty() || line[0] == ';') continue;
    if (line[0] == '[') { sec = line.substr(1, line.find(']') - 1); if (sec == "input" && !inputSeen) { inputSeen = true; s.actions.clear(); } continue; }
    size_t eq = line.find('='); if (eq == std::string::npos) continue;
    std::string k = line.substr(0, eq), v = line.substr(eq + 1); while (!k.empty() && k.back() == ' ') k.pop_back(); while (!v.empty() && v[0] == ' ') v.erase(0, 1);
    Var x = Var::parse(v);
    if (sec == "application") { if (k == "config/name") s.name = x.s; else if (k == "run/main_scene") s.mainScene = x.s; else if (k == "config/description") s.description = x.s; }
    else if (sec == "display") { if (k == "window/width") s.width = (int)x.num(); else if (k == "window/height") s.height = (int)x.num(); else if (k == "window/fullscreen") s.fullscreen = x.truthy();
      // window/vsync (0.7) не читается: 0.7 записывал true во все проекты, а теперь по умолчанию кадры без ограничения
      else if (k == "window/frame_limit") s.frameLimit = std::min(std::max((int)x.num(), -2), 1000);
      else if (k == "window/frame_pacing") s.framePacing = x.truthy(); else if (k == "debug/frame_stats") s.frameStats = x.truthy();
      else if (k == "debug/poly_counter") s.polyCounter = x.truthy(); }
    else if (sec == "physics") { phys::Config& P = s.phys; auto f = [&](float lo, float hi) { return std::min(std::max((float)x.num(), lo), hi); };
      if (k == "gravity") s.gravity = (float)x.num(); else if (k == "interpolation") s.physInterp = x.truthy();
      else if (k == "gravity_direction" && x.t == Var::VEC3) s.gravityDir = x.v3();
      else if (k == "ticks_per_second") s.physicsTps = (int)f(10, 1000); else if (k == "max_steps_per_frame") s.maxPhysicsSteps = (int)f(1, 64);
      else if (k == "solver/substeps") P.substeps = (int)f(1, 64); else if (k == "solver/iterations") P.iterations = (int)f(1, 64); else if (k == "solver/relax_iterations") P.relaxIterations = (int)f(0, 64);
      else if (k == "solver/contact_hz") P.contactHz = f(.1f, 1000); else if (k == "solver/contact_damping") P.contactDamping = f(0, 100);
      else if (k == "solver/max_push_velocity") P.maxPush = f(0, 1000); else if (k == "solver/restitution_threshold") P.restitutionThreshold = f(0, 100);
      else if (k == "solver/speculative_margin") P.speculativeMargin = f(0, 10);
      else if (k == "solver/joint_hz") P.jointHz = f(.1f, 1000); else if (k == "solver/joint_damping") P.jointDamping = f(0, 100);
      else if (k == "solver/joint_warm_start") P.jointWarmStart = x.truthy(); else if (k == "solver/max_linear_velocity") P.maxLinearVelocity = f(1, 1e5f);
      else if (k == "sleep/enabled") P.sleeping = x.truthy(); else if (k == "sleep/time") P.sleepTime = f(0, 60);
      else if (k == "sleep/linear_threshold") P.sleepLinear = f(0, 100); else if (k == "sleep/angular_threshold") P.sleepAngular = f(0, 100); }
    else if (sec == "rendering") { if (k == "clear_color") s.clearColor = x.v; else if (k == "render_scale") s.renderScale = std::min(std::max((float)x.num(), .25f), 2.f); else if (k == "quality") s.quality = std::min(std::max((int)x.num(), 0), 5);
      else if (k == "shadows/sun_resolution") s.tune.shadowRes = std::min(std::max((int)x.num(), 0), 16384);
      else if (k == "shadows/distance_scale") s.tune.shadowDistScale = std::min(std::max((float)x.num(), .05f), 20.f);
      else if (k == "geometry/max_error_px") s.tune.geomErrorPx = std::min(std::max((float)x.num(), 0.f), 16.f);
      else if (k == "geometry/lod_distance_scale") s.tune.lodDistScale = std::min(std::max((float)x.num(), .05f), 20.f);
      else if (k == "exposure/bias_ev") s.tune.exposureEV = std::min(std::max((float)x.num(), -10.f), 10.f);
      else if (k == "reflections/ssr_steps") s.tune.ssrSteps = std::min(std::max((int)x.num(), 0), 1024);
      else if (k == "raytracing/software") s.tune.rtSoftware = std::min(std::max((int)x.num(), 0), 2);
      else if (k == "raytracing/mode") s.tune.rtMode = std::min(std::max((int)x.num(), -1), 2);
      else if (k == "raytracing/gi_rays_per_pixel") s.tune.rtGiRays = std::min(std::max((int)x.num(), 1), 16);
      else if (k == "raytracing/reflection_rays_per_pixel") s.tune.rtReflRays = std::min(std::max((int)x.num(), 1), 16);
      else if (k == "raytracing/shadow_rays_per_pixel") s.tune.rtShadowRays = std::min(std::max((int)x.num(), 1), 16);
      else if (k == "raytracing/history_frames") s.tune.rtHistory = std::min(std::max((float)x.num(), 0.0f), 128.0f);
      else if (k == "raytracing/reference") s.tune.rtReference = x.truthy(); else if (k == "raytracing/light_cache") s.tune.rcOn = x.truthy();
      else if (k == "raytracing/light_cache_cell") s.tune.rcCell = (float)x.num(); else if (k == "raytracing/light_cache_history") s.tune.rcHistory = (int)x.num();
      else if (k == "raytracing/denoise_passes") s.tune.denoisePasses = (int)x.num(); else if (k == "raytracing/denoise_sharpness") s.tune.denoiseSharp = (float)x.num();
      else if (k == "raytracing/screen_steps") s.tune.rtScreenSteps = std::min(std::max((int)x.num(), 0), 64);
      else if (k == "raytracing/gi_distance") s.tune.rtGiDist = std::min(std::max((float)x.num(), 0.0f), 2000.0f);
      else if (k == "raytracing/reflection_distance") s.tune.rtReflDist = std::min(std::max((float)x.num(), 1.0f), 20000.0f);
      else if (k == "raytracing/reflection_max_roughness") s.tune.rtReflRoughMax = std::min(std::max((float)x.num(), 0.0f), 1.0f);
      else if (k == "raytracing/effects_resolution") s.tune.fxRes = std::min(std::max((int)x.num(), 0), 2);
      else if (k == "lod/mode") s.tune.lodMode = std::min(std::max((int)x.num(), 0), 2);
      else if (k == "lod/lod1_pixels") s.tune.lod1Px = std::min(std::max((float)x.num(), 0.5f), 10000.0f);
      else if (k == "lod/lod2_pixels") s.tune.lod2Px = std::min(std::max((float)x.num(), 0.25f), 10000.0f);
      else if (k == "lod/lod1_distance") s.tune.lod1Dist = std::min(std::max((float)x.num(), 0.01f), 1000000.0f);
      else if (k == "lod/lod2_distance") s.tune.lod2Dist = std::min(std::max((float)x.num(), 0.01f), 1000000.0f);
      else if (k == "lod/fixed_level") s.tune.lodFixed = std::min(std::max((int)x.num(), 0), 2);
      else if (k == "lod/bias") s.tune.lodBias = std::min(std::max((int)x.num(), -2), 2);
      else if (k == "lod/thinning_distance_scale") s.tune.thinDistScale = std::min(std::max((float)x.num(), 0.0f), 20.0f);
      else if (k == "shadows/cascade_split_1") s.tune.cascadeSplit[0] = std::min(std::max((float)x.num(), 0.005f), 0.99f);
      else if (k == "shadows/cascade_split_2") s.tune.cascadeSplit[1] = std::min(std::max((float)x.num(), 0.005f), 0.99f);
      else if (k == "shadows/cascade_split_3") s.tune.cascadeSplit[2] = std::min(std::max((float)x.num(), 0.005f), 0.99f);
      else if (k == "shadows/bias_scale") s.tune.shadowBiasScale = std::min(std::max((float)x.num(), 0.0f), 10.0f);
      else if (k == "shadows/filter_samples") s.tune.shadowTaps = std::min(std::max((int)x.num(), 1), 16);
      else if (k == "shadows/contact_steps") s.tune.contactSteps = std::min(std::max((int)x.num(), 1), 64);
      else if (k == "shadows/contact_length_scale") s.tune.contactLenScale = std::min(std::max((float)x.num(), 0.05f), 20.0f);
      else if (k == "ambient_occlusion/samples") s.tune.ssaoSamples = std::min(std::max((int)x.num(), 1), 64);
      else if (k == "indirect/screen_samples") s.tune.ssgiSamples = std::min(std::max((int)x.num(), 1), 64);
      else if (k == "dynamic_resolution") s.dynamicRes = x.truthy(); else if (k == "target_fps") s.targetFps = std::min(std::max((int)x.num(), 20), 360); else if (k == "min_render_scale") s.minScale = std::min(std::max((float)x.num(), .25f), 1.f); }
    else if (sec == "time") { if (k == "time_scale") s.timeScale = std::min(std::max((float)x.num(), 1e-4f), 100.f); else if (k == "max_frame_delta") s.maxFrameDelta = std::min(std::max((float)x.num(), .001f), 1.f); }
    else if (sec == "input") s.actions.push_back({k, strList(v)});
    else if (sec == "autoload") s.autoload.push_back({k, x.s});
  }
  if (s.width < 64) s.width = 1152; if (s.height < 64) s.height = 648;
  return true;
}
bool saveSettings(const std::string& dir, const Settings& s) {
  std::string o = "; Проект Quanta Engine\n\n[application]\nconfig/name = " + Var::Str(s.name).text() + "\n";
  if (!s.description.empty()) o += "config/description = " + Var::Str(s.description).text() + "\n";
  o += "run/main_scene = " + Var::Str(s.mainScene).text() + "\n\n[display]\nwindow/width = " + std::to_string(s.width) + "\nwindow/height = " + std::to_string(s.height) +
       "\nwindow/fullscreen = " + (s.fullscreen ? "true" : "false") +
       "\n; частота кадров: 0 — без ограничения, -1 — вертикальная синхронизация, -2 — синхронизация и на 3 ниже частоты монитора (G-Sync/FreeSync), N — не больше N кадров в секунду\nwindow/frame_limit = " + std::to_string(s.frameLimit) +
       (s.framePacing ? std::string() : "\nwindow/frame_pacing = false") + (s.frameStats ? "\ndebug/frame_stats = true" : std::string()) + "\ndebug/poly_counter = " + (s.polyCounter ? "true" : "false") +
       "\n\n[time]\ntime_scale = " + Var::Float(s.timeScale).text() + "\nmax_frame_delta = " + Var::Float(s.maxFrameDelta).text() +
       "\n\n[physics]\ngravity = " + Var::Float(s.gravity).text() + "\ngravity_direction = " + Var::Vec3(s.gravityDir).text() + "\ninterpolation = " + (s.physInterp ? "true" : "false") +
       "\nticks_per_second = " + std::to_string(s.physicsTps) + "\nmax_steps_per_frame = " + std::to_string(s.maxPhysicsSteps) +
       "\nsolver/substeps = " + std::to_string(s.phys.substeps) + "\nsolver/iterations = " + std::to_string(s.phys.iterations) + "\nsolver/relax_iterations = " + std::to_string(s.phys.relaxIterations) +
       "\nsolver/contact_hz = " + Var::Float(s.phys.contactHz).text() + "\nsolver/contact_damping = " + Var::Float(s.phys.contactDamping).text() +
       "\nsolver/max_push_velocity = " + Var::Float(s.phys.maxPush).text() + "\nsolver/restitution_threshold = " + Var::Float(s.phys.restitutionThreshold).text() +
       "\nsolver/speculative_margin = " + Var::Float(s.phys.speculativeMargin).text() +
       "\nsolver/joint_hz = " + Var::Float(s.phys.jointHz).text() + "\nsolver/joint_damping = " + Var::Float(s.phys.jointDamping).text() +
       "\nsolver/joint_warm_start = " + (s.phys.jointWarmStart ? "true" : "false") + "\nsolver/max_linear_velocity = " + Var::Float(s.phys.maxLinearVelocity).text() +
       "\nsleep/enabled = " + (s.phys.sleeping ? "true" : "false") + "\nsleep/time = " + Var::Float(s.phys.sleepTime).text() +
       "\nsleep/linear_threshold = " + Var::Float(s.phys.sleepLinear).text() + "\nsleep/angular_threshold = " + Var::Float(s.phys.sleepAngular).text() +
       "\n\n[rendering]\nclear_color = " + Var::Color(s.clearColor).text() + "\nrender_scale = " + Var::Float(s.renderScale).text() + "\nquality = " + std::to_string(s.quality) +
       (s.tune.shadowRes ? "\nshadows/sun_resolution = " + std::to_string(s.tune.shadowRes) : std::string()) +
       (s.tune.shadowDistScale != 1 ? "\nshadows/distance_scale = " + Var::Float(s.tune.shadowDistScale).text() : std::string()) +
       (s.tune.geomErrorPx > 0 ? "\ngeometry/max_error_px = " + Var::Float(s.tune.geomErrorPx).text() : std::string()) +
       (s.tune.lodDistScale != 1 ? "\ngeometry/lod_distance_scale = " + Var::Float(s.tune.lodDistScale).text() : std::string()) +
       (s.tune.exposureEV != 0 ? "\nexposure/bias_ev = " + Var::Float(s.tune.exposureEV).text() : std::string()) +
       (s.tune.ssrSteps ? "\nreflections/ssr_steps = " + std::to_string(s.tune.ssrSteps) : std::string()) +
       (s.tune.rtSoftware ? "\nraytracing/software = " + std::to_string(s.tune.rtSoftware) : std::string()) +
       (s.tune.rtMode != -1 ? "\nraytracing/mode = " + std::to_string(s.tune.rtMode) : std::string()) +
       (s.tune.rtGiRays != 1 ? "\nraytracing/gi_rays_per_pixel = " + std::to_string(s.tune.rtGiRays) : std::string()) +
       (s.tune.rtReflRays != 1 ? "\nraytracing/reflection_rays_per_pixel = " + std::to_string(s.tune.rtReflRays) : std::string()) +
       (s.tune.rtShadowRays != 1 ? "\nraytracing/shadow_rays_per_pixel = " + std::to_string(s.tune.rtShadowRays) : std::string()) +
       (s.tune.rtHistory != 0.0f ? "\nraytracing/history_frames = " + Var::Float(s.tune.rtHistory).text() : std::string()) +
       (s.tune.rtScreenSteps != 8 ? "\nraytracing/screen_steps = " + std::to_string(s.tune.rtScreenSteps) : std::string()) +
       (s.tune.rtGiDist != 0.0f ? "\nraytracing/gi_distance = " + Var::Float(s.tune.rtGiDist).text() : std::string()) +
       (s.tune.rtReflDist != 1000.0f ? "\nraytracing/reflection_distance = " + Var::Float(s.tune.rtReflDist).text() : std::string()) +
       (s.tune.rtReflRoughMax != 0.75f ? "\nraytracing/reflection_max_roughness = " + Var::Float(s.tune.rtReflRoughMax).text() : std::string()) +
       (s.tune.fxRes != 0 ? "\nraytracing/effects_resolution = " + std::to_string(s.tune.fxRes) : std::string()) +
       (s.tune.lodMode != 0 ? "\nlod/mode = " + std::to_string(s.tune.lodMode) : std::string()) +
       (s.tune.lod1Px != 90.0f ? "\nlod/lod1_pixels = " + Var::Float(s.tune.lod1Px).text() : std::string()) +
       (s.tune.lod2Px != 28.0f ? "\nlod/lod2_pixels = " + Var::Float(s.tune.lod2Px).text() : std::string()) +
       (s.tune.lod1Dist != 30.0f ? "\nlod/lod1_distance = " + Var::Float(s.tune.lod1Dist).text() : std::string()) +
       (s.tune.lod2Dist != 80.0f ? "\nlod/lod2_distance = " + Var::Float(s.tune.lod2Dist).text() : std::string()) +
       (s.tune.lodFixed != 0 ? "\nlod/fixed_level = " + std::to_string(s.tune.lodFixed) : std::string()) +
       (s.tune.lodBias != 0 ? "\nlod/bias = " + std::to_string(s.tune.lodBias) : std::string()) +
       (s.tune.thinDistScale != 1.0f ? "\nlod/thinning_distance_scale = " + Var::Float(s.tune.thinDistScale).text() : std::string()) +
       (s.tune.cascadeSplit[0] != 0.1f ? "\nshadows/cascade_split_1 = " + Var::Float(s.tune.cascadeSplit[0]).text() : std::string()) +
       (s.tune.cascadeSplit[1] != 0.2f ? "\nshadows/cascade_split_2 = " + Var::Float(s.tune.cascadeSplit[1]).text() : std::string()) +
       (s.tune.cascadeSplit[2] != 0.5f ? "\nshadows/cascade_split_3 = " + Var::Float(s.tune.cascadeSplit[2]).text() : std::string()) +
       (s.tune.shadowBiasScale != 1.0f ? "\nshadows/bias_scale = " + Var::Float(s.tune.shadowBiasScale).text() : std::string()) +
       (s.tune.shadowTaps != 16 ? "\nshadows/filter_samples = " + std::to_string(s.tune.shadowTaps) : std::string()) +
       (s.tune.contactSteps != 10 ? "\nshadows/contact_steps = " + std::to_string(s.tune.contactSteps) : std::string()) +
       (s.tune.contactLenScale != 1.0f ? "\nshadows/contact_length_scale = " + Var::Float(s.tune.contactLenScale).text() : std::string()) +
       (s.tune.ssaoSamples != 16 ? "\nambient_occlusion/samples = " + std::to_string(s.tune.ssaoSamples) : std::string()) +
       (s.tune.ssgiSamples != 12 ? "\nindirect/screen_samples = " + std::to_string(s.tune.ssgiSamples) : std::string()) +
       (s.dynamicRes ? "\ndynamic_resolution = true\ntarget_fps = " + std::to_string(s.targetFps) + "\nmin_render_scale = " + Var::Float(s.minScale).text() : std::string()) + "\n\n[input]\n";
  for (auto& a : s.actions) { o += a.first + " = ["; for (size_t i = 0; i < a.second.size(); i++) o += (i ? ", " : "") + Var::Str(a.second[i]).text(); o += "]\n"; }
  if (!s.autoload.empty()) { o += "\n[autoload]\n"; for (auto& a : s.autoload) o += a.first + " = " + Var::Str(a.second).text() + "\n"; }
  return fs::writeText(fs::join(dir, "project.quanta"), o);
}

// ---------------- интерфейс поверх игры ----------------
namespace hud {
ImFont* font = nullptr;
static uint64_t s_armed = 0, s_hover = 0, s_drag = 0, s_focus = 0, s_open = 0;
static uint64_t s_hoverTB = 0;
static bool s_typingNow = false, s_typingPrev = false;
bool typing() { return s_typingPrev; }
static ImU32 col(vec4 c, vec4 m) { return ImGui::ColorConvertFloat4ToU32({c.x * m.x, c.y * m.y, c.z * m.z, c.w * m.w}); }
static bool isBox(const Node* n) {
  const std::string& t = n->type; return t == "VBoxContainer" || t == "HBoxContainer" || t == "GridContainer" || t == "CenterContainer" || t == "MarginContainer";
}
// место ребёнка в контейнере-раскладке (o, sz — прямоугольник контейнера)
static Rect slot(const Node* P, const Node* c, ImVec2 o, ImVec2 sz, float s) {
  std::vector<const Node*> kids; int me = -1;
  for (auto& ch : P->children) if (!ch->freed && ch->is("Control") && ch->b("visible")) { if (ch.get() == c) me = (int)kids.size(); kids.push_back(ch.get()); }
  if (me < 0) return {o, o};
  auto csz = [&](const Node* k) { vec4 z = k->get("size").v; return ImVec2(z.x * s, z.y * s); };
  const std::string& t = P->type;
  if (t == "CenterContainer") { ImVec2 z = csz(c); ImVec2 a{o.x + (sz.x - z.x) * .5f, o.y + (sz.y - z.y) * .5f}; return {a, {a.x + z.x, a.y + z.y}}; }
  if (t == "MarginContainer") { float l = P->f("margin_left") * s, tp = P->f("margin_top") * s, r = P->f("margin_right") * s, b = P->f("margin_bottom") * s;
    return {{o.x + l, o.y + tp}, {std::max(o.x + l, o.x + sz.x - r), std::max(o.y + tp, o.y + sz.y - b)}}; }
  float sep = P->f("separation") * s;
  if (t == "GridContainer") {
    int cols = std::max(P->i("columns"), 1); ImVec2 cell{0, 0}; for (auto* k : kids) { ImVec2 z = csz(k); cell.x = std::max(cell.x, z.x); cell.y = std::max(cell.y, z.y); }
    int cx = me % cols, cy = me / cols; ImVec2 a{o.x + cx * (cell.x + sep), o.y + cy * (cell.y + sep)}; ImVec2 z = csz(c); return {a, {a.x + z.x, a.y + z.y}};
  }
  bool vert = t == "VBoxContainer"; float total = 0; for (auto* k : kids) { ImVec2 z = csz(k); total += vert ? z.y : z.x; } total += sep * (kids.size() - 1);
  int al = P->i("alignment"); float main = vert ? sz.y : sz.x; float pos = al == 1 ? (main - total) * .5f : al == 2 ? main - total : 0.f;
  for (int i = 0; i < me; i++) { ImVec2 z = csz(kids[i]); pos += (vert ? z.y : z.x) + sep; }
  ImVec2 z = csz(c); bool fill = P->b("fill");
  if (vert) return {{o.x, o.y + pos}, {o.x + (fill ? sz.x : z.x), o.y + pos + z.y}};
  return {{o.x + pos, o.y}, {o.x + pos + z.x, o.y + (fill ? sz.y : z.y)}};
}
Rect rectOf(const Node* c, ImVec2 origin, ImVec2 size, float s) {
  if (c->parent && c->parent->is("Control") && isBox(c->parent)) return slot(c->parent, c, origin, size, s);
  if (c->i("anchor") == 9) return {origin, {origin.x + size.x, origin.y + size.y}};   // во весь родительский прямоугольник
  int an = clampi(c->i("anchor"), 0, 8); float ax = (an % 3) * .5f, ay = (an / 3) * .5f; vec4 p = c->get("position").v, z = c->get("size").v;
  ImVec2 a{origin.x + size.x * ax + (p.x - z.x * ax) * s, origin.y + size.y * ay + (p.y - z.y * ay) * s};
  return {a, {a.x + z.x * s, a.y + z.y * s}};
}
static void text(ImDrawList* dl, ImFont* f, float sz, ImVec2 p, ImU32 c, const std::string& t, bool outline, float s, ImU32 ocol = 0, float osize = .06f) {
  if (outline) { ImU32 oc = ocol ? ocol : IM_COL32(0, 0, 0, (int)(((c >> 24) & 255) * .8f)); float o = std::max(1.f, sz * osize);
    for (int i = 0; i < 8; i++) { float a = i * TAU / 8; dl->AddText(f, sz, {p.x + std::cos(a) * o, p.y + std::sin(a) * o}, oc, t.c_str()); } }
  dl->AddText(f, sz, p, c, t.c_str()); (void)s;
}
static std::string utf8(unsigned c) {
  std::string r; if (c < 0x80) r += (char)c; else if (c < 0x800) { r += (char)(0xC0 | (c >> 6)); r += (char)(0x80 | (c & 63)); }
  else if (c < 0x10000) { r += (char)(0xE0 | (c >> 12)); r += (char)(0x80 | ((c >> 6) & 63)); r += (char)(0x80 | (c & 63)); }
  else { r += (char)(0xF0 | (c >> 18)); r += (char)(0x80 | ((c >> 12) & 63)); r += (char)(0x80 | ((c >> 6) & 63)); r += (char)(0x80 | (c & 63)); } return r;
}
static size_t u8len(const std::string& t) { size_t n = 0; for (unsigned char ch : t) if ((ch & 0xC0) != 0x80) n++; return n; }
static void u8pop(std::string& t) { while (!t.empty()) { unsigned char ch = (unsigned char)t.back(); t.pop_back(); if ((ch & 0xC0) != 0x80) break; } }
static std::vector<std::string> lines(const std::string& t) { std::vector<std::string> r; std::stringstream ss(t); std::string l; while (std::getline(ss, l)) { if (!l.empty() && l.back() == '\r') l.pop_back(); r.push_back(l); } return r; }
struct Popup { Rect r; Node* n; float fs; vec4 mod; };
static std::vector<Popup> s_popups;   // раскрытые списки: рисуются поверх всего, после обхода
static bool inside(ImVec2 m, const Rect& r) { return m.x >= r.a.x && m.y >= r.a.y && m.x < r.b.x && m.y < r.b.y; }
static void drawNode(ImDrawList* dl, Node* n, ImVec2 origin, ImVec2 size, float s, vec4 mod, bool interactive, const Emit& emit,
                     ImVec2 mouse, bool down, bool released) {
  if (n->freed) return;
  ImVec2 o = origin, z = size;
  if (n->is("Control")) {
    if (!n->b("visible")) return;
    vec4 m = n->c("modulate"); mod = {mod.x * m.x, mod.y * m.y, mod.z * m.z, mod.w * m.w};
    Rect r = rectOf(n, origin, size, s); o = r.a; z = {r.b.x - r.a.x, r.b.y - r.a.y};
    ImFont* f = font ? font : ImGui::GetFont();
    const std::string& ty = n->type;
    bool hov = interactive && inside(mouse, r);
    auto clickable = [&]() -> bool {   // нажали и отпустили на этом элементе
      if (!interactive) return false; if (hov && down && !s_armed) s_armed = n->id;
      if (released && s_armed == n->id) { s_armed = 0; return hov; } return false; };
    auto hoverSignals = [&]() { if (!interactive) return;
      if (hov && s_hover != n->id) { s_hover = n->id; emit(n, "mouse_entered", nullptr); } else if (!hov && s_hover == n->id) { s_hover = 0; emit(n, "mouse_exited", nullptr); } };
    if (ty == "ColorRect") dl->AddRectFilled(r.a, r.b, col(n->c("color"), mod));
    else if (ty == "Panel") { float cr = n->f("corner_radius") * s, bw = n->f("border_width") * s;
      dl->AddRectFilled(r.a, r.b, col(n->c("color"), mod), cr); if (bw > 0) dl->AddRect(r.a, r.b, col(n->c("border_color"), mod), cr, 0, bw); }
    else if (ty == "Separator") { float t = std::max(n->f("thickness") * s, 1.f);
      if (n->b("vertical")) { float x = (r.a.x + r.b.x) * .5f; dl->AddLine({x, r.a.y}, {x, r.b.y}, col(n->c("color"), mod), t); }
      else { float y = (r.a.y + r.b.y) * .5f; dl->AddLine({r.a.x, y}, {r.b.x, y}, col(n->c("color"), mod), t); } }
    else if (ty == "TextureRect") {
      std::string tp = n->s("texture"); uint32_t tx = tp.empty() ? 0 : world::texture(tp, false);
      if (tx) { ImVec2 a = r.a, b = r.b; int sm = n->i("stretch_mode"); int tw = 0, th = 0; world::textureSize(tp, tw, th);
        if (sm > 0 && tw > 0 && th > 0) { float bw = r.b.x - r.a.x, bh = r.b.y - r.a.y; float k = sm == 1 ? std::min(bw / tw, bh / th) : s; float w = tw * k, h = th * k;
          a = {(r.a.x + r.b.x - w) * .5f, (r.a.y + r.b.y - h) * .5f}; b = {a.x + w, a.y + h}; }
        ImVec2 u0{0, 0}, u1{1, 1}; if (n->b("flip_h")) std::swap(u0.x, u1.x);
        dl->AddImage((ImTextureID)(uint64_t)tx, a, b, u0, u1, col({1, 1, 1, 1}, mod)); }
      else if (!interactive) dl->AddRect(r.a, r.b, col({1, 1, 1, .3f}, mod));
    }
    else if (ty == "NinePatchRect") {
      std::string tp = n->s("texture"); uint32_t tx = tp.empty() ? 0 : world::texture(tp, false); int tw = 0, th = 0; if (tx) world::textureSize(tp, tw, th);
      if (tx && tw > 0 && th > 0) { float mp = (float)std::max(n->i("patch_margin"), 0); float mu = std::min(mp / tw, .5f), mv = std::min(mp / th, .5f);
        float ms = std::min(mp * s, std::min((r.b.x - r.a.x) * .5f, (r.b.y - r.a.y) * .5f));
        float xs[4] = {r.a.x, r.a.x + ms, r.b.x - ms, r.b.x}, ys[4] = {r.a.y, r.a.y + ms, r.b.y - ms, r.b.y}, us[4] = {0, mu, 1 - mu, 1}, vs[4] = {0, mv, 1 - mv, 1};
        ImU32 cc = col(n->c("color"), mod);
        for (int j = 0; j < 3; j++) for (int i = 0; i < 3; i++) if (xs[i + 1] > xs[i] && ys[j + 1] > ys[j]) dl->AddImage((ImTextureID)(uint64_t)tx, {xs[i], ys[j]}, {xs[i + 1], ys[j + 1]}, {us[i], vs[j]}, {us[i + 1], vs[j + 1]}, cc); }
      else if (!interactive) dl->AddRect(r.a, r.b, col({1, 1, 1, .3f}, mod));
    }
    else if (ty == "Label" || ty == "VarLabel") {
      float fs = n->f("font_size") * s * (active && ty == "VarLabel" ? beh::popScale(*active, n) : 1.f); int al = n->i("horizontal_alignment"), va = n->i("vertical_alignment"); float ls = fs * n->f("line_spacing");
      std::vector<std::string> ls0 = lines(active ? active->expand(n->s("text")) : n->s("text")), ln;
      if (n->b("autowrap") && r.b.x - r.a.x > fs) { float ww = r.b.x - r.a.x;   // перенос по словам по ширине надписи
        for (auto& l : ls0) { const char* b = l.c_str(); const char* e = b + l.size(); if (b == e) { ln.push_back(""); continue; }
          while (b < e) { const char* w = f->CalcWordWrapPositionA(fs / f->FontSize, b, e, ww); if (w == b) w = b + 1; std::string part(b, w); while (!part.empty() && part.back() == ' ') part.pop_back(); ln.push_back(part); b = w; while (b < e && *b == ' ') b++; } } }
      else ln = ls0;
      float th = ln.empty() ? 0 : ls * (ln.size() - 1) + fs; float y = va == 0 ? r.a.y : va == 1 ? (r.a.y + r.b.y - th) * .5f : r.b.y - th;
      vec4 oc = n->c("outline_color"); ImU32 ocol = col({oc.x, oc.y, oc.z, std::max(oc.w, 1e-3f)}, mod); float osz = n->f("outline_size");
      bool clip = n->b("clip_text"); if (clip) dl->PushClipRect(r.a, r.b, true);
      for (auto& line : ln) { ImVec2 ts = f->CalcTextSizeA(fs, FLT_MAX, 0, line.c_str()); float x = al == 0 ? r.a.x : al == 1 ? (r.a.x + r.b.x - ts.x) * .5f : r.b.x - ts.x;
        text(dl, f, fs, {x, y}, col(n->c("font_color"), mod), line, n->b("outline"), s, ocol, osz); y += ls; }
      if (clip) dl->PopClipRect();
    } else if (ty == "Button") {
      bool dis = n->b("disabled"); hoverSignals(); if (clickable() && !dis) emit(n, "pressed", nullptr);
      bool ho = hov && !dis, pr = s_armed == n->id && ho; vec4 bg = n->c(pr ? "color_pressed" : ho ? "color_hover" : "color_normal");
      vec4 dm = dis ? vec4(.6f, .6f, .6f, .6f) : vec4(1, 1, 1, 1); vec4 m2 = {mod.x * dm.x, mod.y * dm.y, mod.z * dm.z, mod.w * dm.w};
      float cr = n->f("corner_radius") * s, bw = n->f("border_width") * s;
      dl->AddRectFilled(r.a, r.b, col(bg, m2), cr); if (bw > 0) dl->AddRect(r.a, r.b, col(n->c(ho ? "border_hover" : "border_color"), m2), cr, 0, bw);
      float fs = n->f("font_size") * s; std::string t = active ? active->expand(n->s("text")) : n->s("text"); ImVec2 ts = f->CalcTextSizeA(fs, FLT_MAX, 0, t.c_str()); int al = n->i("horizontal_alignment"); float pad = 8 * s + bw;
      float tx = al == 0 ? r.a.x + pad : al == 2 ? r.b.x - pad - ts.x : (r.a.x + r.b.x - ts.x) * .5f;
      dl->AddText(f, fs, {tx, (r.a.y + r.b.y - ts.y) * .5f}, col(n->c("font_color"), m2), t.c_str());
    } else if (ty == "TextureButton") {
      if (interactive) { if (hov && s_hoverTB != n->id) { s_hoverTB = n->id; emit(n, "mouse_entered", nullptr); } else if (!hov && s_hoverTB == n->id) { s_hoverTB = 0; emit(n, "mouse_exited", nullptr); } }
      if (clickable()) emit(n, "pressed", nullptr);
      bool pr = s_armed == n->id && hov; std::string tp = n->s(pr && !n->s("texture_pressed").empty() ? "texture_pressed" : hov && !n->s("texture_hover").empty() ? "texture_hover" : "texture_normal");
      uint32_t tx = tp.empty() ? 0 : world::texture(tp, false);
      if (tx) { ImVec2 a = r.a, b = r.b; int tw = 0, th = 0; world::textureSize(tp, tw, th);
        if (n->b("keep_aspect") && tw > 0 && th > 0) { float k = std::min((r.b.x - r.a.x) / tw, (r.b.y - r.a.y) / th); float w = tw * k, h = th * k; a = {(r.a.x + r.b.x - w) * .5f, (r.a.y + r.b.y - h) * .5f}; b = {a.x + w, a.y + h}; }
        vec4 tint = pr ? vec4(.8f, .8f, .8f, 1) : hov && n->s("texture_hover").empty() ? vec4(1.15f, 1.15f, 1.15f, 1) : vec4(1, 1, 1, 1);
        dl->AddImage((ImTextureID)(uint64_t)tx, a, b, {0, 0}, {1, 1}, col(tint, mod)); }
      else dl->AddRect(r.a, r.b, col({1, 1, 1, hov ? .6f : .3f}, mod), 4 * s);
    } else if (ty == "CheckBox") {
      bool on = n->b("button_pressed"); if (clickable()) { on = !on; n->set("button_pressed", Var::Bool(on)); Var v = Var::Bool(on); emit(n, "toggled", &v); }
      float h = r.b.y - r.a.y, fs = n->f("font_size") * s; float bx = r.a.x, cy = (r.a.y + r.b.y) * .5f; float textX;
      vec4 acc{.44f, .73f, .98f, 1};
      if (n->i("style") == 1) { float w = std::min(h * 1.7f, fs * 2.2f), hh = w * .5f; ImVec2 a{bx, cy - hh * .5f}, b{bx + w, cy + hh * .5f};
        dl->AddRectFilled(a, b, col(on ? acc : vec4(.3f, .32f, .36f, 1), mod), hh * .5f); float kx = on ? b.x - hh * .5f : a.x + hh * .5f;
        dl->AddCircleFilled({kx, cy}, hh * .38f, col({1, 1, 1, 1}, mod), 20); textX = b.x + 8 * s; }
      else { float b = std::min(h * .8f, fs * 1.1f); ImVec2 a{bx, cy - b * .5f}, e{bx + b, cy + b * .5f};
        dl->AddRectFilled(a, e, col(on ? acc : vec4(.16f, .18f, .21f, .95f), mod), 3 * s); dl->AddRect(a, e, col(hov ? acc : vec4(.45f, .48f, .54f, 1), mod), 3 * s, 0, std::max(1.f, s));
        if (on) { ImVec2 p0{a.x + b * .22f, cy}, p1{a.x + b * .43f, cy + b * .22f}, p2{a.x + b * .8f, cy - b * .25f}; dl->AddLine(p0, p1, col({1, 1, 1, 1}, mod), 2.2f * s); dl->AddLine(p1, p2, col({1, 1, 1, 1}, mod), 2.2f * s); }
        textX = e.x + 8 * s; }
      std::string t = n->s("text"); ImVec2 ts = f->CalcTextSizeA(fs, FLT_MAX, 0, t.c_str()); text(dl, f, fs, {textX, cy - ts.y * .5f}, col({.92f, .93f, .95f, 1}, mod), t, false, s);
    } else if (ty == "Slider") {
      bool vert = n->b("vertical"); float mn = n->f("min_value"), mx = n->f("max_value"), v = n->f("value"), st = n->f("step");
      float k = mx != mn ? clampf((v - mn) / (mx - mn), 0, 1) : 0;
      if (interactive && hov && down && !s_drag) s_drag = n->id;
      if (s_drag == n->id) {
        float t = vert ? 1 - (mouse.y - r.a.y) / std::max(r.b.y - r.a.y, 1.f) : (mouse.x - r.a.x) / std::max(r.b.x - r.a.x, 1.f); t = clampf(t, 0, 1);
        float nv = mn + (mx - mn) * t; if (st > 0) nv = mn + std::round((nv - mn) / st) * st; nv = std::min(std::max(nv, std::min(mn, mx)), std::max(mn, mx));
        if (nv != v) { n->set("value", Var::Float(nv)); Var vv = Var::Float(nv); emit(n, "value_changed", &vv); v = nv; k = mx != mn ? clampf((v - mn) / (mx - mn), 0, 1) : 0; }
        if (released) s_drag = 0; }
      vec4 fc = n->c("fill_color"); float th = std::max(4 * s, (vert ? r.b.x - r.a.x : r.b.y - r.a.y) * .22f), kr = th * 1.5f;
      if (vert) { float x = (r.a.x + r.b.x) * .5f, y = r.b.y - (r.b.y - r.a.y) * k;
        dl->AddRectFilled({x - th * .5f, r.a.y}, {x + th * .5f, r.b.y}, col({.2f, .22f, .26f, .9f}, mod), th); dl->AddRectFilled({x - th * .5f, y}, {x + th * .5f, r.b.y}, col(fc, mod), th);
        dl->AddCircleFilled({x, y}, kr, col(hov || s_drag == n->id ? vec4(1, 1, 1, 1) : vec4(.9f, .91f, .93f, 1), mod), 20); }
      else { float y = (r.a.y + r.b.y) * .5f, x = r.a.x + (r.b.x - r.a.x) * k;
        dl->AddRectFilled({r.a.x, y - th * .5f}, {r.b.x, y + th * .5f}, col({.2f, .22f, .26f, .9f}, mod), th); dl->AddRectFilled({r.a.x, y - th * .5f}, {x, y + th * .5f}, col(fc, mod), th);
        dl->AddCircleFilled({x, y}, kr, col(hov || s_drag == n->id ? vec4(1, 1, 1, 1) : vec4(.9f, .91f, .93f, 1), mod), 20); }
    } else if (ty == "LineEdit") {
      bool ed = n->b("editable");
      if (interactive && down) { if (hov && ed) s_focus = n->id; else if (s_focus == n->id) s_focus = 0; }
      bool foc = s_focus == n->id; std::string t = n->s("text");
      if (foc) {
        s_typingNow = true; std::string nt = t; int mxl = n->i("max_length");
        for (int i = 0; i < app::in.ntyped; i++) { unsigned c = app::in.typed[i]; if (c < 32 || c == 127) continue; if (mxl > 0 && (int)u8len(nt) >= mxl) break; nt += utf8(c); }
        if (app::in.pressed(GLFW_KEY_BACKSPACE)) u8pop(nt);
        if (nt != t) { n->set("text", Var::Str(nt)); t = nt; Var v = Var::Str(nt); emit(n, "text_changed", &v); }
        if (app::in.pressed(GLFW_KEY_ENTER) || app::in.pressed(GLFW_KEY_KP_ENTER)) { Var v = Var::Str(t); emit(n, "text_submitted", &v); }
        if (app::in.pressed(GLFW_KEY_ESCAPE)) s_focus = 0;
      }
      dl->AddRectFilled(r.a, r.b, col({.08f, .09f, .11f, .92f}, mod), 4 * s); dl->AddRect(r.a, r.b, col(foc ? vec4(.44f, .73f, .98f, 1) : hov ? vec4(.5f, .53f, .6f, 1) : vec4(.33f, .36f, .42f, 1), mod), 4 * s, 0, std::max(1.f, s));
      float fs = n->f("font_size") * s; std::string shown = t; if (n->b("secret")) { shown.clear(); for (size_t i = 0; i < u8len(t); i++) shown += "\xE2\x80\xA2"; }
      bool ph = shown.empty() && !foc; if (ph) shown = n->s("placeholder_text");
      float pad = 8 * s; ImVec2 ts = f->CalcTextSizeA(fs, FLT_MAX, 0, shown.c_str()); float ty0 = (r.a.y + r.b.y - fs) * .5f;
      float sx = std::min(0.f, (r.b.x - r.a.x - pad * 2) - ts.x);   // длинный текст — видно конец
      dl->PushClipRect({r.a.x + 2, r.a.y}, {r.b.x - 2, r.b.y}, true);
      dl->AddText(f, fs, {r.a.x + pad + (ph ? 0 : sx), ty0}, col(ph ? vec4(1, 1, 1, .35f) : vec4(.93f, .94f, .96f, 1), mod), shown.c_str());
      if (foc && std::fmod(ImGui::GetTime(), 1.0) < .55) { float cx = r.a.x + pad + sx + (ph ? 0 : ts.x) + 1; dl->AddLine({cx, ty0}, {cx, ty0 + fs}, col({1, 1, 1, .9f}, mod), std::max(1.f, s)); }
      dl->PopClipRect();
    } else if (ty == "OptionButton") {
      auto items = lines(n->s("items")); int sel = n->i("selected"); float fs = n->f("font_size") * s;
      if (clickable()) s_open = s_open == n->id ? 0 : n->id;
      dl->AddRectFilled(r.a, r.b, col(hov ? vec4(.27f, .3f, .36f, .95f) : vec4(.19f, .21f, .25f, .92f), mod), 4 * s);
      dl->AddRect(r.a, r.b, col(s_open == n->id || hov ? vec4(.44f, .73f, .98f, 1) : vec4(.35f, .38f, .44f, 1), mod), 4 * s, 0, std::max(1.f, s));
      std::string t = sel >= 0 && sel < (int)items.size() ? items[sel] : std::string(); float cy = (r.a.y + r.b.y) * .5f;
      dl->AddText(f, fs, {r.a.x + 10 * s, cy - fs * .5f}, col({.92f, .93f, .95f, 1}, mod), t.c_str());
      float ax = r.b.x - 14 * s, aw = 5 * s; dl->AddTriangleFilled({ax - aw, cy - aw * .5f}, {ax + aw, cy - aw * .5f}, {ax, cy + aw * .6f}, col({.8f, .82f, .86f, 1}, mod));
      if (s_open == n->id) s_popups.push_back({r, n, fs, mod});
    } else if (ty == "ProgressBar") {
      float mn = n->f("min_value"), mx = n->f("max_value"), v = n->f("value"), k = mx != mn ? clampf((v - mn) / (mx - mn), 0, 1) : 0;
      float cr = n->f("corner_radius") * s, bw = n->f("border_width") * s; int fm = n->i("fill_mode");
      dl->AddRectFilled(r.a, r.b, col(n->c("back_color"), mod), cr);
      if (k > 0) { float W = r.b.x - r.a.x, H = r.b.y - r.a.y; ImVec2 a = r.a, b = r.b;
        if (fm == 0) b.x = r.a.x + W * k; else if (fm == 1) a.x = r.b.x - W * k; else if (fm == 2) a.y = r.b.y - H * k; else if (fm == 3) b.y = r.a.y + H * k;
        else { float cx = (r.a.x + r.b.x) * .5f; a.x = cx - W * k * .5f; b.x = cx + W * k * .5f; }
        dl->AddRectFilled(a, b, col(n->c("fill_color"), mod), cr); }
      if (bw > 0) dl->AddRect(r.a, r.b, col(n->c("border_color"), mod), cr, 0, bw);
      if (n->b("show_percentage")) { char b[24]; snprintf(b, sizeof b, "%.*f%%", clampi(n->i("percent_decimals"), 0, 4), k * 100); float fs = std::min((r.b.y - r.a.y) * .8f, 18 * s); ImVec2 ts = f->CalcTextSizeA(fs, FLT_MAX, 0, b);
        text(dl, f, fs, {(r.a.x + r.b.x - ts.x) * .5f, (r.a.y + r.b.y - ts.y) * .5f}, col({1, 1, 1, 1}, mod), b, true, s); }
    } else if (ty == "RadialProgress") {
      float mx = n->f("max_value"), v = n->f("value"), k = mx != 0 ? clampf(v / mx, 0, 1) : 0; float th = n->f("thickness") * s;
      ImVec2 c{(r.a.x + r.b.x) * .5f, (r.a.y + r.b.y) * .5f}; float rad = std::max(std::min(r.b.x - r.a.x, r.b.y - r.a.y) * .5f - th * .5f, 1.f);
      dl->AddCircle(c, rad, col(n->c("back_color"), mod), 64, th);
      if (k > 0) { dl->PathArcTo(c, rad, -PI * .5f, -PI * .5f + k * TAU, std::max(8, (int)(64 * k))); dl->PathStroke(col(n->c("fill_color"), mod), 0, th); }
      if (n->b("show_percentage")) { char b[16]; snprintf(b, sizeof b, "%d%%", (int)std::lround(k * 100)); float fs = std::max(rad * .55f, 8.f); ImVec2 ts = f->CalcTextSizeA(fs, FLT_MAX, 0, b);
        text(dl, f, fs, {c.x - ts.x * .5f, c.y - ts.y * .5f}, col({1, 1, 1, 1}, mod), b, true, s); }
    }
  } else if (n->spatial() && !n->b("visible")) return;
  for (size_t i = 0; i < n->children.size(); i++) drawNode(dl, n->children[i].get(), o, z, s, mod, interactive, emit, mouse, down, released);
}
void draw(ImDrawList* dl, Node* root, ImVec2 origin, ImVec2 size, float s, bool interactive, const Emit& emit, ImVec2 mouse, bool down, bool released) {
  if (!root) return; s_popups.clear(); s_typingNow = false;
  bool openBefore = s_open != 0;
  drawNode(dl, root, origin, size, s, {1, 1, 1, 1}, interactive, emit, mouse, down, released);
  // раскрытые списки — поверх всего; щелчок мимо — закрыть
  bool hitPopup = false;
  for (auto& p : s_popups) {
    ImFont* f = font ? font : ImGui::GetFont(); auto items = lines(p.n->s("items")); float rh = p.fs + 12 * s;
    Rect L{{p.r.a.x, p.r.b.y + 2 * s}, {p.r.b.x, p.r.b.y + 2 * s + rh * items.size()}};
    dl->AddRectFilled(L.a, L.b, col({.13f, .15f, .18f, .98f}, p.mod), 4 * s); dl->AddRect(L.a, L.b, col({.44f, .73f, .98f, 1}, p.mod), 4 * s);
    for (size_t i = 0; i < items.size(); i++) { Rect ir{{L.a.x, L.a.y + rh * i}, {L.b.x, L.a.y + rh * (i + 1)}}; bool h = interactive && inside(mouse, ir);
      if ((int)i == p.n->i("selected")) dl->AddRectFilled(ir.a, ir.b, col({.44f, .73f, .98f, .25f}, p.mod));
      if (h) dl->AddRectFilled(ir.a, ir.b, col({1, 1, 1, .12f}, p.mod));
      dl->AddText(f, p.fs, {ir.a.x + 10 * s, ir.a.y + 6 * s}, col({.92f, .93f, .95f, 1}, p.mod), items[i].c_str());
      if (h && down) { hitPopup = true; p.n->set("selected", Var::Int((int)i)); s_open = 0; Var v = Var::Int((int)i); emit(p.n, "item_selected", &v); } }
    if (interactive && inside(mouse, L)) hitPopup = true;
  }
  if (openBefore && down && !hitPopup && s_open != 0 && s_armed != s_open) s_open = 0;
  if (released) { s_armed = 0; s_drag = 0; }
  if (interactive) s_typingPrev = s_typingNow;
}
}

// ---------------- запуск ----------------
Runtime::Runtime() {
  lapi::open(this); active = this;
  world.emit = [this](Node* who, const char* sig, Node* other) { emitSignal(who, sig, other); };
}
Runtime::~Runtime() { stop(); }
void Runtime::updateRay(Node* n) {
  RayRes& r = rays[n->id]; r = RayRes(); if (!n->b("enabled")) return;
  mat4 G = n->global(); vec3 t = n->v3("target_position"); vec3 from = G.pos(), to = from + G.col(0) * t.x + G.col(1) * t.y + G.col(2) * t.z;
  std::vector<uint64_t> ex; if (n->b("exclude_parent") && n->parent) ex.push_back(n->parent->id);
  phys::Hit h; if (world.raycast(from, to, h, ex, (uint32_t)std::max(n->i("collision_mask"), 0))) { r.hit = true; r.pos = h.pos; r.normal = h.normal; r.collider = h.collider ? h.collider->id : 0; }
}
void Runtime::stop() {
  if (weLocked) { app::setCursorLocked(false); weLocked = false; }
  audio::stopAll(this);
  if (!L) return;
  lapi::close(this);
  scene.reset(); orphans.clear(); autoloads.clear(); nodes.clear(); world.clear(); beh.clear();   // в мире физики не должно остаться указателей на удалённые узлы
  if (active == this) active = nullptr;
}
void Runtime::registerNode(Node* n) { n->walk([&](Node* q) { nodes[q->id] = q; }); }
void Runtime::forget(Node* n) {
  n->walk([&](Node* q) { nodes.erase(q->id); lapi::forget(this, q); timers.erase(q->id); noProcess.erase(q->id); noPhysics.erase(q->id); beh::forget(*this, q->id); });
}
void Runtime::error(const std::string& full) {
  std::string first = full.substr(0, full.find('\n')); ScriptError e; e.msg = first; e.time = time;
  size_t p = first.find("res://");
  if (p != std::string::npos) { size_t c = first.find(':', p + 6); if (c != std::string::npos) { e.file = first.substr(p, c - p); e.line = atoi(first.c_str() + c + 1);
      size_t m = first.find(": ", c + 1); if (m != std::string::npos) e.msg = first.substr(m + 2); } }
  errorsTotal++;
  for (auto& x : errors) if (x.file == e.file && x.line == e.line && x.msg == e.msg) { x.count++; x.time = time; return; }
  errors.push_back(e); if (errors.size() > 200) errors.erase(errors.begin());
  logMsg(LogLevel::Error, full);
}
bool Runtime::keyDown(int c) const { return c >= 0 && c < 1024 && key[c]; }
bool Runtime::actionPressed(const std::string& a, float* strength) const {
  float st = 0;
  for (auto& ac : cfg.actions) if (ac.first == a) for (auto& k : ac.second) { int c = keyCode(k); if (c < 0) continue;
      if (c >= 800 && c < 812) { int ai = (c - 800) / 2; float v = ai < 4 ? axis[ai] * ((c - 800) % 2 ? 1.f : -1.f) : axis[ai]; if (c == 808 || c == 810) v = axis[(c - 800) / 2 + 0];
        if (v > .2f) st = std::max(st, clampf((v - .2f) / .8f, 0, 1)); }
      else if (keyDown(c)) st = 1; }
  if (strength) *strength = st; return st > 0;
}
bool Runtime::actionJust(const std::string& a, bool pressed) const {
  for (auto& ac : cfg.actions) if (ac.first == a) for (auto& k : ac.second) { int c = keyCode(k); if (c < 0 || c >= 1024) continue;
      if (inPhysics ? (pressed ? physJustP[c] : physJustR[c]) : pressed ? (key[c] && !prevKey[c]) : (!key[c] && prevKey[c])) return true; }
  return false;
}
Node* Runtime::currentCamera() { return frame.camera; }
void Runtime::emitSignal(Node* n, const std::string& sig, Node* arg) { if (L) lapi::emit(this, n, sig, arg); }
void Runtime::emitSignalVar(Node* n, const std::string& sig, const Var& v) { if (L) lapi::emitVar(this, n, sig, v); }
Node* Runtime::addChild(Node* parent, Node* child) {
  for (auto it = orphans.begin(); it != orphans.end(); ++it) if (it->get() == child) {
    auto u = std::move(*it); orphans.erase(it); parent->add(std::move(u)); if (parent->inTree) enterTree(child); return child; }
  error("add_child: объект " + child->name + " нельзя добавить (он уже в дереве?)"); return nullptr;
}
void Runtime::enterTree(Node* top) {
  beh::prepare(*this, top);   // повторы и разбросы — в настоящие копии, образцы спавнеров — из дерева
  std::vector<Node*> order; top->walk([&](Node* q) { if (!q->freed) order.push_back(q); });
  for (Node* q : order) { q->inTree = true; nodes[q->id] = q; }
  for (Node* q : order) lapi::attach(this, q);
  for (Node* q : order) lapi::connectScene(this, q);
  for (Node* q : order) { lapi::call(this, q, "_enter_tree"); emitSignal(q, "tree_entered"); }
  std::vector<uint64_t> post; std::function<void(Node*)> rec = [&](Node* q) { for (auto& c : q->children) rec(c.get()); post.push_back(q->id); }; rec(top);
  for (uint64_t id : post) { auto it = nodes.find(id); if (it == nodes.end()) continue; Node* q = it->second; if (q->freed || q->ready) continue; q->ready = true;
    if (q->type == "Timer" && q->b("autostart")) timers[q->id] = {q->f("wait_time"), true};
    if ((q->type == "AudioStreamPlayer" || q->type == "AudioStreamPlayer3D") && q->b("autoplay")) audio::play(this, q);
    beh::enter(*this, q);
    lapi::call(this, q, "_ready"); emitSignal(q, "ready"); }
}
void Runtime::queueFree(Node* n) { if (std::find(pendingFree.begin(), pendingFree.end(), n->id) == pendingFree.end()) pendingFree.push_back(n->id); }
void Runtime::flushFree() {
  for (int guard = 0; guard < 8 && !pendingFree.empty(); guard++) {
    std::vector<uint64_t> list; list.swap(pendingFree);
    for (uint64_t id : list) {
      auto it = nodes.find(id); if (it == nodes.end()) continue; Node* n = it->second;
      std::vector<Node*> sub; n->walk([&](Node* q) { sub.push_back(q); });
      for (Node* q : sub) if (q->inTree) { emitSignal(q, "tree_exiting"); lapi::call(this, q, "_exit_tree"); }
      forget(n); n->walk([](Node* q) { q->freed = true; q->inTree = false; });
      world.forgetFreed();   // до уничтожения узлов: иначе до следующего шага физики лучи и move_and_slide (из _input, _process) читали бы удалённое
      if (n == scene.get()) { scene.reset(); continue; }
      if (n->parent) { n->detach(); continue; }
      for (auto o = orphans.begin(); o != orphans.end(); ++o) if (o->get() == n) { orphans.erase(o); break; }
    }
  }
}
void Runtime::changeScene(const std::string& path) { changeTo = path; }
// ---------------- перевод игры и переменные ----------------
static std::vector<std::string> csvRow(const std::string& line) {
  std::vector<std::string> r; std::string cur; bool q = false;
  for (size_t i = 0; i < line.size(); i++) { char c = line[i];
    if (q) { if (c == '"') { if (i + 1 < line.size() && line[i + 1] == '"') { cur += '"'; i++; } else q = false; } else cur += c; }
    else if (c == '"') q = true; else if (c == ',' || c == ';') { r.push_back(cur); cur.clear(); } else if (c != '\r') cur += c; }
  r.push_back(cur); return r;
}
void Runtime::loadTranslations() {
  translations.clear(); std::string t;
  if (!fs::readText(project::abs("res://translations.csv"), t)) return;
  std::stringstream ss(t); std::string line; std::vector<std::string> head;
  while (std::getline(ss, line)) { if (line.empty()) continue; auto row = csvRow(line);
    if (head.empty()) { head = row; continue; }
    for (size_t i = 1; i < row.size() && i < head.size(); i++) if (!row[i].empty()) {
      std::string v = row[i]; size_t p; while ((p = v.find("\\n")) != std::string::npos) v.replace(p, 2, "\n");
      translations[head[i]][row[0]] = v; } }
  if (const char* e = getenv("QUANTA_LOCALE")) locale = e;
  if ((locale.empty() || !translations.count(locale)) && head.size() > 1) locale = head[1];
}
std::string Runtime::tr(const std::string& key) const {
  auto L = translations.find(locale); if (L == translations.end()) return key;
  auto it = L->second.find(key); return it == L->second.end() ? key : it->second;
}
std::string Runtime::expand(const std::string& text) const {
  std::string t = translations.empty() ? text : tr(text);
  if (vars.empty() || t.find('{') == std::string::npos) return t;
  std::string o; o.reserve(t.size());
  for (size_t i = 0; i < t.size(); i++) {
    if (t[i] == '{') { size_t e = t.find('}', i + 1);
      if (e != std::string::npos) { auto it = vars.find(std::string_view(t).substr(i + 1, e - i - 1));
        if (it != vars.end()) { const Var& v = it->second; o += v.t == Var::FLOAT && v.f == (double)(long long)v.f ? std::to_string((long long)v.f) : v.t == Var::STRING ? v.s : v.text(); i = e; continue; } } }
    o += t[i]; }
  return o;
}

bool Runtime::start(std::unique_ptr<Node> root, const std::string& path) {
  loadTranslations();
  world.clear(); beh.clear(); scene = std::move(root); scenePath = path; { vec3 gd = cfg.gravityDir; float gl = length(gd); world.gravity = (gl > 1e-6f ? gd / gl : vec3(0, -1, 0)) * cfg.gravity; } world.cfg = cfg.phys;
  if (!scene) return false;
  if (autoloads.empty()) for (auto& a : cfg.autoload) {
    auto n = makeNode("Node", a.first); n->script = a.second; Node* raw = n.get(); autoloads.push_back(std::move(n)); registerNode(raw); raw->inTree = true;
    lapi::attach(this, raw); lapi::setGlobal(this, a.first, raw); }
  registerNode(scene.get());
  for (auto& a : autoloads) if (!a->ready) { a->ready = true; lapi::call(this, a.get(), "_ready"); }
  enterTree(scene.get());
  if (!started) timeScale = std::min(std::max(cfg.timeScale, 1e-4f), 100.f);   // скорость времени из настроек проекта — при первом запуске (дальше её меняют скрипты)
  started = true; return true;
}

void Runtime::update(const FrameIn& f) {
  // время кадра — всегда настоящее (секунды), а не «один кадр»: скорость игры не зависит от частоты кадров
  auto updStart = std::chrono::steady_clock::now();
  double clockNow = app::time();
  float frameDt = f.dt >= 0 ? f.dt : clockPrev < 0 ? 0.f : (float)(clockNow - clockPrev); clockPrev = clockNow;
  float dt = std::min(frameDt, std::min(std::max(cfg.maxFrameDelta, .001f), 1.f)) * timeScale;
  vpPos = f.pos; vpSize = f.size; focused = f.focused;
  memcpy(prevKey, key, sizeof key); events.clear();
  // ввод: только когда окно игры в фокусе
  bool act = focused;
  if (embedded && act && weLocked && app::in.pressed(GLFW_KEY_ESCAPE)) { app::setCursorLocked(false); weLocked = false; escReleased = true; }
  // короткое нажатие (нажали и отпустили за один кадр) считается нажатым на этот кадр
  bool typing = hud::typing();   // в поле ввода печатают — клавиши не уходят в игру
  for (int k = 0; k < 512; k++) key[k] = act && !typing && (app::in.key[k] || app::in.hit[k]);
  for (int b = 0; b < 8; b++) key[600 + b] = act && (app::in.mb[b] || app::in.mhit[b]) && (f.hovered || weLocked);
  for (int b = 0; b < 15; b++) key[700 + b] = act && app::in.pad && app::in.pb[b];
  float ax[6] = {app::in.lx, app::in.ly, app::in.rx, app::in.ry, app::in.lt, app::in.rt};
  for (int i = 0; i < 6; i++) axis[i] = act && app::in.pad ? ax[i] : 0;
  for (int i = 0; i < 4; i++) { key[800 + i * 2] = axis[i] < -.5f; key[800 + i * 2 + 1] = axis[i] > .5f; }
  key[808] = axis[4] > .5f; key[810] = axis[5] > .5f;
  vec2 m{(float)app::in.mx - vpPos.x, (float)app::in.my - vpPos.y};
  motion = act ? vec2{(float)app::in.dx, (float)app::in.dy} : vec2{0, 0}; mouse = m; wheel = act && f.hovered ? (float)app::in.wheel : 0;
  // захват мыши
  bool wantLock = act && mouseMode == 2 && !app::hidden;
  if (escReleased && act && f.hovered && app::in.mpressed(0)) escReleased = false;
  if (wantLock && !weLocked && !escReleased) { app::setCursorLocked(true); weLocked = true; }
  if ((!wantLock || !act) && weLocked) { app::setCursorLocked(false); weLocked = false; }
  if (!weLocked && mouseMode == 2) motion = {0, 0};
  for (int k = 0; k < 1024; k++) if (key[k] != prevKey[k]) { if (key[k]) physJustP[k] = true; else physJustR[k] = true; }
  for (int k = 0; k < 1024; k++) if (key[k] != prevKey[k] && (k < 512 || (k >= 600 && k < 608))) { InputEvent e; e.type = k < 512 ? 0 : 1; e.code = k; e.pressed = key[k]; e.pos = mouse; events.push_back(e); }
  if (motion.x != 0 || motion.y != 0) { InputEvent e; e.type = 2; e.pos = mouse; e.rel = motion; events.push_back(e); }
  if (wheel != 0) { InputEvent e; e.type = 3; e.code = wheel > 0 ? 1 : -1; e.pressed = true; e.pos = mouse; events.push_back(e); }

  if (scene && !paused) {
    auto snapshot = [&]() { std::vector<uint64_t> ids; for (auto& a : autoloads) ids.push_back(a->id); scene->walk([&](Node* q) { if (!q->freed && q->luaEnv >= 0) ids.push_back(q->id); }); return ids; };
    auto each = [&](const std::vector<uint64_t>& ids, const std::function<void(Node*)>& fn) { for (uint64_t id : ids) { auto it = nodes.find(id); if (it != nodes.end() && !it->second->freed && it->second->inTree) fn(it->second); } };
    if (!events.empty()) { auto ids = snapshot(); std::reverse(ids.begin(), ids.end());
      for (auto& e : events) each(ids, [&](Node* n) { lapi::callInput(this, n, e); }); }
    physAcc += dt; int steps = 0; const float h = 1.f / (float)clampi(cfg.physicsTps, 10, 1000); double tS = 0, tP = 0;
    // бюджет физики: шагов за кадр — сколько помещается в PHYS_BUDGET_MS по замеру среднего шага (не больше 6).
    // Раньше всегда до 6: если шаг дорогой (тысячи тел, тяжёлые скрипты), долгий кадр требовал ещё больше шагов, тот кадр
    // становился ещё дольше — «спираль»: 6 шагов по 40 мс = 4 к/с, а процессор занят одним потоком (~20% общей загрузки),
    // видеокарта простаивает. Теперь кадр короткий, видеокарта получает больше кадров, а физика, которая не успевает
    // за настоящим временем, просто идёт медленнее (как в Unity — «Maximum Allowed Timestep»)
    const float PHYS_BUDGET_MS = 25.f;
    const int capSteps = clampi(cfg.maxPhysicsSteps, 1, 64);
    maxSteps = msStep > 0 ? clampi((int)(PHYS_BUDGET_MS / msStep), 1, capSteps) : capSteps;
    while (physAcc >= h && steps < maxSteps) {
      auto tStep = std::chrono::steady_clock::now();
      physAcc -= h; steps++; if (cfg.physInterp) interpBefore(); beh::physicsMove(*this, h); world.sync(scene.get()); stepDt = h; inPhysics = true;
      auto t0 = std::chrono::steady_clock::now();
      auto ids = snapshot(); each(ids, [&](Node* n) { if (!noPhysics.count(n->id)) lapi::callDt(this, n, "_physics_process", h); });
      beh::physicsLate(*this, h);
      auto t1 = std::chrono::steady_clock::now();
      inPhysics = false; memset(physJustP, 0, sizeof physJustP); memset(physJustR, 0, sizeof physJustR);
      world.sync(scene.get()); world.step(h); world.stepFluids(scene.get(), h); physFrames++;
      scene->walk([&](Node* q) { if (q->type == "RayCast3D" && !q->freed) updateRay(q); });
      if (cfg.physInterp) interpAfter();
      auto t2 = std::chrono::steady_clock::now();
      tS += std::chrono::duration<double, std::milli>(t1 - t0).count(); tP += std::chrono::duration<double, std::milli>(t2 - t1).count();
      float one = (float)std::chrono::duration<double, std::milli>(t2 - tStep).count();   // шаг целиком: сборка тел, _physics_process, шаг, лучи
      msStep = msStep > 0 ? msStep * .8f + one * .2f : one;
    }
    // не успели — лишнее время выбрасывается (дробная часть шага остаётся: сглаживание не дёргается)
    if (physAcc >= h) { physLost += physAcc - std::fmod(physAcc, h); physAcc = std::fmod(physAcc, h); }
    lastSteps = steps;
    auto t3 = std::chrono::steady_clock::now();
    stepDt = dt; auto ids = snapshot(); each(ids, [&](Node* n) { if (!noProcess.count(n->id)) lapi::callDt(this, n, "_process", dt); });
    tS += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t3).count();
    msScripts = msScripts * .9f + (float)tS * .1f; msPhysics = msPhysics * .9f + (float)tP * .1f;
    for (auto& t : timers) { if (!t.second.running) continue; auto it = nodes.find(t.first); if (it == nodes.end()) continue; Node* n = it->second;
      t.second.left -= dt; if (t.second.left <= 0) { if (n->b("one_shot")) t.second.running = false; else { t.second.left += n->f("wait_time"); if (t.second.left <= 0) t.second.left = n->f("wait_time"); }
        emitSignal(n, "timeout"); } }
    beh::process(*this, dt);
    time += dt; lapi::tick(this);
    particles::step(scene.get(), dt);
  }
  if (paused != wasPaused) { audio::setPaused(this, paused); wasPaused = paused; }
  audio::update(this, inverse(cam.view));
  frames++; if (frameDt > 0) fps = fps <= 0 ? 1 / frameDt : fps * .95f + (1 / frameDt) * .05f;
  // скорость физики относительно настоящего времени за последнюю секунду (меньше 1 — процессор не успевает за физикой)
  speedReal += dt; if (speedReal >= 1) { physSpeed = clampf(1 - physLost / (float)speedReal, 0, 1); physLost = 0; speedReal = 0; }
  msUpdate = msUpdate * .9f + (float)std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - updStart).count() * .1f;
  if (!paused && !app::hidden) perfHint();
  flushFree();
  if (!changeTo.empty() || reload) {
    std::string p = reload ? scenePath : changeTo; changeTo.clear(); reload = false; std::string err;
    auto ns = loadSceneFile(project::abs(p), &err);
    if (!ns) error("change_scene_to_file: не загружена сцена " + p + " " + err);
    else { if (scene) { std::vector<Node*> sub; scene->walk([&](Node* q) { sub.push_back(q); }); for (Node* q : sub) lapi::call(this, q, "_exit_tree"); forget(scene.get()); scene.reset(); }
      waiting.clear(); timers.clear(); world.clear(); beh.clear(); scene = std::move(ns); scenePath = p; registerNode(scene.get()); enterTree(scene.get()); }
  }
}
// ---------------- что ограничивает кадр ----------------
// Кадр на процессоре: обновление игры (скрипты, физика) и запись команд рендера идут в основном потоке. Пока он занят,
// видеокарта ждёт, а в диспетчере задач процессор загружен слабо (один поток из многих) — так выглядят «4 к/с при 20% ЦП и 7% GPU»
std::string Runtime::perfLine() const {
  float fm = std::max(gpu::frameMs(), 1e-3f), cpu = gpu::cpuMs(), g = gpu::gpuMs();
  const char* lim = g >= cpu * .9f ? "видеокарта" : msUpdate > msRender ? (msPhysics >= msScripts ? "процессор: физика" : "процессор: скрипты") : "процессор: рендер (запись команд)";
  char b[384], th[48] = "";
  if (world.lastLanes > 1) snprintf(th, sizeof th, ", потоков %d", world.lastLanes);
  snprintf(b, sizeof b, "Кадр %.1f мс: скрипты %.1f, физика %.1f (%d из %d шаг. по %.1f мс%s), рендер %.1f, GPU %.1f — упор: %s%s",
           fm, msScripts, msPhysics, lastSteps, maxSteps, msStep, th, msRender, g, lim,
           physSpeed < .97f ? (physSpeed < .5f ? "; физика замедлена (не успевает)" : "; физика чуть замедлена") : "");
  return b;
}
void Runtime::perfHint() {
  double now = app::time(); float fm = gpu::frameMs(); bool slow = fm > 1000.f / 20 && gpu::gpuMs() < fm * .5f;   // меньше 20 к/с, видеокарта свободна больше половины кадра
  if (!slow) { slowSince = -1; return; }
  if (slowSince < 0) slowSince = now;
  if (now - slowSince < 3 || now - hintAt < 30) return;
  hintAt = now;
  logw("Мало кадров (%.0f к/с), а видеокарта почти свободна: кадр упирается в основной поток процессора. %s", 1000.f / fm, perfLine().c_str());
}
// ---------------- сглаживание физики ----------------
// Физика — 60 шагов в секунду, а кадров может быть сколько угодно (без ограничения — сотни). Без сглаживания тела, персонаж и камера
// стояли бы на месте несколько кадров подряд и прыгали на следующем шаге. Поэтому рисуется промежуточное положение между двумя
// последними шагами (как physics interpolation в Godot и Unity): отставание — не больше шага (16,7 мс), зато движение плавное
void Runtime::interpBefore() {
  interpPre.clear(); interpSkip.clear(); interpTick = true; if (!scene) return;
  scene->walk([&](Node* q) { if (!q->freed && q->spatial()) interpPre.push_back({q->id, q->tver, q->local()}); });
}
void Runtime::interpAfter() {
  for (auto& p : interpPre) {
    auto it = nodes.find(p.id); if (it == nodes.end() || it->second->freed) { interp.erase(p.id); continue; }
    Node* q = it->second;
    if (interpSkip.count(p.id)) { interp.erase(p.id); continue; }                                            // телепорт: reset_physics_interpolation()
    if (q->tver != p.tver) { Interp& I = interp[p.id]; I.tver = q->tver; I.a = p.local; I.b = q->local(); }   // сдвинут этим шагом
    else interp.erase(p.id);                                                                                 // стоит — рисуется как есть
  }
  interpPre.clear(); interpSkip.clear(); interpTick = false;
}
// промежуточная матрица: положение и масштаб — по прямой, поворот — по дуге. Скачок больше 5 м или поворот больше 90° — телепорт
static bool lerpTRS(const mat4& a, const mat4& b, float t, mat4& out) {
  vec3 pa = a.pos(), pb = b.pos(); if (length(pb - pa) > 5.f) return false;
  vec3 sa{length(a.col(0)), length(a.col(1)), length(a.col(2))}, sb{length(b.col(0)), length(b.col(1)), length(b.col(2))};
  auto det3 = [](const mat4& m) { return dot(m.col(0), cross(m.col(1), m.col(2))); };
  if (sa.x < 1e-6f || sa.y < 1e-6f || sa.z < 1e-6f || sb.x < 1e-6f || sb.y < 1e-6f || sb.z < 1e-6f || det3(a) < 0 || det3(b) < 0) {   // вырожденный или зеркальный: поэлементно
    for (int i = 0; i < 16; i++) out.m[i] = a.m[i] + (b.m[i] - a.m[i]) * t; return true; }
  quat qa = quatFromMat(a), qb = quatFromMat(b);
  float d = std::fabs(qa.x * qb.x + qa.y * qb.y + qa.z * qb.z + qa.w * qb.w); if (d < .7071f) return false;   // больше 90°
  out = fromQuat(slerp(qa, qb, t)); vec3 sc = sa + (sb - sa) * t;
  for (int k = 0; k < 3; k++) for (int i = 0; i < 3; i++) out.m[k * 4 + i] *= sc[k];
  vec3 p = pa + (pb - pa) * t; out.m[12] = p.x; out.m[13] = p.y; out.m[14] = p.z; out.m[15] = 1;
  return true;
}
void Runtime::interpFrame() {
  interpL.clear();
  if (!cfg.physInterp || interp.empty()) return;
  float a = clampf(physAcc * (float)clampi(cfg.physicsTps, 10, 1000), 0.f, 1.f);   // доля пути до следующего шага физики
  for (auto it = interp.begin(); it != interp.end();) {
    auto nit = nodes.find(it->first);
    if (nit == nodes.end() || nit->second->freed || nit->second->tver != it->second.tver) { it = interp.erase(it); continue; }   // удалён или сдвинут после шага
    mat4 L; if (lerpTRS(it->second.a, it->second.b, a, L)) interpL[nit->second] = L;
    ++it;
  }
}

// динамическое разрешение: общий регулятор рендера (тот же, что у «Авто» во вьюпорте). Верх — масштаб рендера проекта
// (до 200%: запас видеокарты уходит на чёткость), низ — min_render_scale
static float dynamicScale(Runtime& R, rnd::View* v) {
  const Settings& c = R.cfg; float hi = std::min(c.renderScale, rnd::maxScale(v));
  if (!c.dynamicRes) { R.dyn = rnd::AutoScale(); return c.renderScale; }
  return rnd::autoScale(R.dyn, c.minScale, hi, c.targetFps);
}
void cameraFromNode(const Node* cn, mat4 G, float aspect, rnd::Camera& cam) {
  for (int k = 0; k < 3; k++) { vec3 a = G.col(k); float l = length(a); if (l > 1e-6f) for (int i = 0; i < 3; i++) G.m[k * 4 + i] /= l; }
  vec3 off = G.col(0) * cn->f("h_offset") + G.col(1) * cn->f("v_offset"); G.m[12] += off.x; G.m[13] += off.y; G.m[14] += off.z;
  cam.view = inverse(G); cam.pos = G.pos(); cam.znear = cn->f("near"); cam.zfar = cn->f("far"); cam.ortho = cn->i("projection") == 1;
  aspect = std::max(aspect, 1e-4f);
  int km = cn->i("keep_aspect"); float fov = cn->f("fov");
  if (km == 2) { float sh = std::max(cn->f("sensor_height"), .01f), fl = std::max(cn->f("focal_length"), .01f); fov = 2 * std::atan(sh * .5f / fl) * 180 / PI; }   // по фокусному расстоянию (как у объектива)
  else if (km == 1) fov = 2 * std::atan(std::tan(fov * PI / 360) / aspect) * 180 / PI;   // задано по горизонтали → по вертикали
  cam.fov = clampf(fov, .01f, 179.9f);
  float sz = cn->f("size"); cam.size = km == 1 ? sz / aspect : sz;   // ортогональная: размер по высоте или ширине
}
void Runtime::render(VkCommandBuffer c, rnd::View* v, int slot, float dt) {
  rnd::setScale(v, dynamicScale(*this, v)); rnd::setQuality(v, cfg.quality); rnd::setTuning(cfg.tune);
  auto r0 = std::chrono::steady_clock::now();
  interpFrame();
  { live::Layer layer; beh::liveApply(*this, layer, &interpL);   // живая анимация — только на этот кадр
    frame.interp = interpL.empty() ? nullptr : &interpL; frame.gameTime = time;
    world::collect(scene.get(), frame, nullptr); frame.interp = nullptr; }
  if (!frame.hasEnv) { frame.env.bg = 2; vec4 cc = cfg.clearColor; frame.env.clear = {std::pow(cc.x, 2.2f), std::pow(cc.y, 2.2f), std::pow(cc.z, 2.2f)}; frame.env.tonemap = 0; }
  int w, h; rnd::viewSize(v, w, h); cam = rnd::Camera();
  if (frame.camera) {
    Node* cn = frame.camera; mat4 G = frame.cameraG;   // как нарисована: со сглаживанием физики (камера на персонаже не дёргается)
    for (int k = 0; k < 3; k++) { vec3 a = G.col(k); float l = length(a); if (l > 1e-6f) for (int i = 0; i < 3; i++) G.m[k * 4 + i] /= l; }
    G = G * beh::cameraShake(*this, cn);   // тряска камеры (CameraShake внутри неё)
    cameraFromNode(cn, G, (float)w / std::max(h, 1), cam);
  } else { cam.pos = {0, 2, 6}; cam.view = lookAt(cam.pos, {0, 0, 0}, {0, 1, 0}); }
  view = cam.view; proj = rnd::projection(cam, (float)w / std::max(h, 1));
  rnd::Overlay ov; rnd::render(c, v, slot, cam, frame.draws, frame.lights, frame.sun, frame.env, (float)time, dt, ov, &frame.emitters, &frame.slotId);
  msRender = msRender * .9f + (float)std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - r0).count() * .1f;
}
void Runtime::drawHud(ImDrawList* dl, ImVec2 o, ImVec2 sz) {
  float s = std::min(sz.x / std::max(cfg.width, 1), sz.y / std::max(cfg.height, 1));
  bool down = key[600], pressed = key[600] && !mouseDownPrev, released = !key[600] && mouseDownPrev; mouseDownPrev = key[600];
  ImVec2 m{o.x + mouse.x, o.y + mouse.y};
  // надписи в 3D (Label3D): под интерфейсом
  { mat4 VP = proj * view; vec3 eye = cam.pos;
    beh::drawLabels3D(dl, scene.get(), s, [&](vec3 p, ImVec2& out, float& ppm, float& dist) {
        vec4 c = VP * vec4(p, 1); if (c.w <= 1e-4f) return false; out = {o.x + (c.x / c.w * .5f + .5f) * sz.x, o.y + (c.y / c.w * .5f + .5f) * sz.y};
        dist = length(p - eye); ppm = cam.ortho ? sz.y * .5f * std::fabs(proj.m[5]) : sz.y * .5f * std::fabs(proj.m[5]) / std::max(c.w, 1e-4f); return true; },
      [&](vec3 p) { vec3 d = p - eye; float L = length(d); if (L < .3f) return false; phys::Hit h; return world.raycast(eye, eye + d * ((L - .25f) / L), h); }); }
  hud::draw(dl, scene.get(), o, sz, s, focused && mouseMode != 2, [this](Node* n, const char* sg, const Var* v) { if (v) emitSignalVar(n, sg, *v); else emitSignal(n, sg); }, m, pressed, released);
  (void)down;
}
}
