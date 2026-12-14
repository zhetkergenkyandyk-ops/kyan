// Рабочая область «Игра»: запущенная игра внутри редактора (как встроенное окно игры в Godot 4.4)
#include "ed.h"
#include "../platform/app.h"
#include <imgui_internal.h>

namespace ed {
static bool s_focused = false; static int s_stretch = 1;   // 0 растянуть, 1 сохранять пропорции, 2 размер 1:1
void gameWorkspace(VkCommandBuffer c) {
  float s = ui::scale(); ImGuiIO& io = ImGui::GetIO();
  ImGui::SetCursorPos({6 * s, 5 * s});
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {3 * s, 3 * s});
  bool run = S.game != nullptr;
  if (!run) {
    ImVec2 av = ImGui::GetContentRegionAvail(); ImVec2 p0 = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList(); dl->AddRectFilled(p0, {p0.x + av.x, p0.y + av.y}, IM_COL32(21, 21, 21, 255));
    float bw = 280 * s; ImGui::SetCursorPos({(ImGui::GetWindowWidth() - bw) * .5f, ImGui::GetWindowHeight() * .5f - 120 * s});
    ui::Icon ic = ui::icon("LogoBig"); if (ic.ok) { ImGui::SetCursorPosX((ImGui::GetWindowWidth() - 96 * s) * .5f); ImGui::Image(ic.tex, {96 * s, 96 * s}, ic.uv0, ic.uv1); }
    ImGui::SetCursorPosX((ImGui::GetWindowWidth() - ImGui::CalcTextSize("Игра не запущена").x) * .5f); ImGui::TextDisabled("Игра не запущена");
    ImGui::Spacing(); ImGui::SetCursorPosX((ImGui::GetWindowWidth() - bw) * .5f);
    if (ImGui::Button("Запустить проект (F5)", {bw, 32 * s})) play(0);
    ImGui::SetCursorPosX((ImGui::GetWindowWidth() - bw) * .5f);
    if (ImGui::Button("Запустить текущую сцену (F6)", {bw, 32 * s})) play(1);
    ImGui::PopStyleVar(); return;
  }
  game::Runtime* R = S.game.get();
  if (toolButton("gpause", "Pause", "Пауза (F7)", R->paused)) R->paused = !R->paused; ImGui::SameLine();
  if (toolButton("gstop", "Stop", "Остановить (F8)")) { stopGame(); ImGui::PopStyleVar(); return; } ImGui::SameLine();
  if (toolButton("grestart", "Reload", "Перезапустить")) { std::string p = S.gameScene; bool main = p == S.cfg.mainScene; stopGame(); if (main) play(0); else if (!p.empty()) play(2, p); else play(1); ImGui::PopStyleVar(); return; }
  ImGui::SameLine(); ImGui::TextDisabled("|"); ImGui::SameLine();
  if (ImGui::Checkbox("Удалённое дерево", &S.remote)) {} ui::tooltip("Показывать в панели «Структура» объекты запущенной игры и менять их свойства на лету");
  ImGui::SameLine(); ImGui::SetNextItemWidth(170 * s); const char* sm[] = {"Растянуть", "Сохранять пропорции", "Размер окна игры 1:1"}; ImGui::Combo("##st", &s_stretch, sm, 3);
  ImGui::SameLine(); ImGui::TextDisabled("|  %s  |  %.0f к/с  |  %.1f с%s", R->scenePath.empty() ? "несохранённая сцена" : R->scenePath.c_str(), R->fps, R->time, R->paused ? "  |  ПАУЗА" : "");
  if (!R->errors.empty()) { ImGui::SameLine(); ui::image("StatusError"); ImGui::SameLine(); ImGui::TextColored({1, .5f, .5f, 1}, "ошибок: %d", (int)R->errors.size()); if (ImGui::IsItemClicked()) ImGui::SetWindowFocus("Отладчик###dbg"); }
  ImGui::PopStyleVar();
  ImVec2 av = ImGui::GetContentRegionAvail(); av.x = std::max(av.x, 32.f); av.y = std::max(av.y, 32.f); ImVec2 p0 = ImGui::GetCursorScreenPos();
  ImDrawList* dl = ImGui::GetWindowDrawList(); dl->AddRectFilled(p0, {p0.x + av.x, p0.y + av.y}, IM_COL32(14, 14, 14, 255));
  float gw = (float)std::max(S.cfg.width, 1), gh = (float)std::max(S.cfg.height, 1); ImVec2 sz = av;
  if (s_stretch == 1) { float k = std::min(av.x / gw, av.y / gh); sz = {gw * k, gh * k}; }
  else if (s_stretch == 2) { sz = {std::min(gw, av.x), std::min(gh, av.y)}; }
  sz.x = std::floor(sz.x); sz.y = std::floor(sz.y);
  ImVec2 pos{std::floor(p0.x + (av.x - sz.x) * .5f), std::floor(p0.y + (av.y - sz.y) * .5f)};
  ImGui::SetCursorScreenPos(pos);
  ImGui::InvisibleButton("##game", sz, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
  bool hovered = ImGui::IsItemHovered();
  if (S.gameFocusReq) { s_focused = true; S.gameFocusReq = false; }
  if (ImGui::IsMouseClicked(0) || ImGui::IsMouseClicked(1)) { if (hovered) s_focused = true; else if (!app::cursorLocked()) s_focused = false; }
  if (!ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !app::cursorLocked() && ImGui::IsMouseClicked(0) && !hovered) s_focused = false;
  // пока игра в фокусе, клавиатура не управляет интерфейсом редактора
  if (s_focused) io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableKeyboard; else io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
  game::Runtime::FrameIn fi; fi.pos = pos; fi.size = sz;
  fi.focused = s_focused && !io.WantTextInput && !ImGui::GetTopMostPopupModal();   // открыт диалог — мышь и клавиатура у редактора
  fi.hovered = hovered || app::cursorLocked();
  // настоящее время кадра. Раньше эта строка была в хвосте комментария выше и не выполнялась: игра во вкладке «Игра»
  // получала шаг по умолчанию 1/60 с на каждый кадр — при 240 к/с время, физика, анимации и таймеры шли в 4 раза быстрее
  fi.dt = S.dt;
  R->update(fi);
  if (!S.game) return;   // игра могла завершиться (get_tree():quit())
  rnd::resize(S.gameView, (int)sz.x, (int)sz.y);
  R->render(c, S.gameView, 1, S.dt);
  dl->AddImage(ui::tex(rnd::viewTex(S.gameView)), pos, {pos.x + sz.x, pos.y + sz.y});
  dl->PushClipRect(pos, {pos.x + sz.x, pos.y + sz.y}, true);
  R->drawHud(dl, pos, sz);
  if (S.showStats) {   // «Статистика кадра»: на что уходит кадр игры и что его ограничивает
    std::string pl = R->perfLine(); ImVec2 ts = ImGui::CalcTextSize(pl.c_str()); ImVec2 p{pos.x + 10 * s, pos.y + sz.y - ts.y - 46 * s};
    dl->AddRectFilled({p.x - 4 * s, p.y - 2 * s}, {p.x + ts.x + 4 * s, p.y + ts.y + 2 * s}, IM_COL32(25, 25, 25, 170), 3 * s); dl->AddText(p, IM_COL32(200, 230, 255, 255), pl.c_str()); }
  if (S.showPolys) { auto ps = rnd::viewStats(S.gameView); ui::polyCounter(dl, {pos.x + sz.x, pos.y + sz.y}, ps.tris, ps.sceneTris, s); }   // правый нижний угол окна игры
  if (R->paused) { const char* t = "ПАУЗА"; ImGui::PushFont(ui::fontBold); ImVec2 ts = ImGui::CalcTextSize(t); dl->AddRectFilled({pos.x + sz.x * .5f - ts.x, pos.y + 12 * s}, {pos.x + sz.x * .5f + ts.x, pos.y + 20 * s + ts.y}, IM_COL32(0, 0, 0, 150), 4);
    dl->AddText({pos.x + (sz.x - ts.x) * .5f, pos.y + 16 * s}, IM_COL32(255, 220, 120, 255), t); ImGui::PopFont(); }
  if (!s_focused) { const char* t = "Щёлкните по игре, чтобы управлять ею"; ImVec2 ts = ImGui::CalcTextSize(t); ImVec2 a{pos.x + (sz.x - ts.x) * .5f, pos.y + sz.y - ts.y - 18 * s};
    dl->AddRectFilled({a.x - 10 * s, a.y - 5 * s}, {a.x + ts.x + 10 * s, a.y + ts.y + 5 * s}, IM_COL32(0, 0, 0, 160), 6); dl->AddText(a, IM_COL32(235, 238, 242, 255), t); }
  else if (R->mouseMode == 2 && !app::cursorLocked() && !app::hidden) { const char* t = "Щёлкните, чтобы захватить мышь (Esc — отпустить)"; ImVec2 ts = ImGui::CalcTextSize(t); ImVec2 a{pos.x + (sz.x - ts.x) * .5f, pos.y + sz.y - ts.y - 18 * s};
    dl->AddRectFilled({a.x - 10 * s, a.y - 5 * s}, {a.x + ts.x + 10 * s, a.y + ts.y + 5 * s}, IM_COL32(0, 0, 0, 160), 6); dl->AddText(a, IM_COL32(235, 238, 242, 255), t); }
  dl->PopClipRect();
  dl->AddRect({pos.x - 1, pos.y - 1}, {pos.x + sz.x + 1, pos.y + sz.y + 1}, s_focused ? ui::col::accent : IM_COL32(71, 71, 71, 255), 0, 0, s_focused ? 2.f : 1.f);
}
}
