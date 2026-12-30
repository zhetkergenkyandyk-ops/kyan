// Окно «Настройки проекта»: строки строятся из таблицы настроек (game/settings.cpp), поэтому каждая настройка движка есть здесь сама собой
#include "ed.h"
#include "ui.h"
#include "i18n.h"
#include "../core/util.h"
#include "../platform/app.h"
#include <imgui.h>
#include <imgui_stdlib.h>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace ed {
using game::Setting;
static int s_capture = -1;                       // действие, для которого ждём клавишу
static std::string s_page = "general", s_find;   // открытая страница (общие, input, autoload или вкладка таблицы), строка поиска
static bool s_changedOnly = false;
void openSettings(const std::string& tab) {
  S.winSettings = true; s_find.clear(); s_changedOnly = false; s_page = tab == "fundamentals" ? "Рендер" : tab == "physics" ? "Физика" : tab;
  if (tab.rfind("find:", 0) == 0) s_find = tab.substr(5);   // --settings find:тени — для снимков и проверки поиска
}
static bool matches(const Setting& d, const std::string& q) {   // все слова запроса — в подписи, группе, подсказке или имени
  const std::string h = lowerU8(std::string(d.label) + " " + d.group + " " + d.tab + " " + d.tip + " " + d.path() + " " + i18n::tr(d.label)); size_t i = 0;
  while (i < q.size()) { size_t e = q.find(' ', i); if (e == std::string::npos) e = q.size(); if (e > i && h.find(q.substr(i, e - i)) == std::string::npos) return false; i = e + 1; }
  return true;
}
static void label(const char* k) { ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::TextDisabled("%s", k); ImGui::TableNextColumn(); ImGui::SetNextItemWidth(-1); }
static void header(const char* t) { ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::Spacing(); ImGui::PushFont(ui::fontBold); ImGui::TextUnformatted(t); ImGui::PopFont(); ImGui::TableNextColumn(); }

static bool settingRow(game::Settings& c, const Setting& d) {
  bool ch = false; const bool changed = game::settingChanged(c, d); const float rst = 26 * ui::scale(); void* p = d.ptr(c);
  ImGui::PushID(&d); ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding();
  ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(changed ? ImGuiCol_Text : ImGuiCol_TextDisabled)); ImGui::TextUnformatted(d.label); ImGui::PopStyleColor();
  auto tip = [&] { if (!*d.tip || !ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) return; ui::tooltip(d.tip); };
  tip();
  if (ImGui::BeginPopupContextItem("ctx")) {
    if (ImGui::MenuItem("Скопировать имя для скрипта")) ImGui::SetClipboardText(("ProjectSettings.get_setting(\"" + d.path() + "\")").c_str());
    if (ImGui::MenuItem("Скопировать имя")) ImGui::SetClipboardText(d.path().c_str());
    if (ImGui::MenuItem("Как было", nullptr, false, changed)) { game::resetSetting(c, d); ch = true; } ImGui::EndPopup(); }
  ImGui::TableNextColumn(); ImGui::SetNextItemWidth(changed ? -rst : -1);
  const ImGuiSliderFlags P = ImGuiSliderFlags_NoRoundToFormat | ImGuiSliderFlags_AlwaysClamp | (d.log ? ImGuiSliderFlags_Logarithmic : 0); const float lo = (float)d.lo, hi = (float)d.hi;
  char zf[96]; auto zero = [&](bool z, const char* f) { if (!z || !d.zero) return f; snprintf(zf, sizeof zf, "%s", i18n::tr(d.zero).c_str()); for (char* q = zf; *q; q++) if (*q == '%') *q = ' '; return (const char*)zf; };
  switch (d.kind) {
    case Setting::Bool: ch |= ImGui::Checkbox("##v", (bool*)p); break;
    case Setting::Int: { int& v = *(int*)p; if (hi - lo <= 64) ch |= ImGui::SliderInt("##v", &v, (int)lo, (int)hi, zero(v == 0, d.fmt ? d.fmt : "%d"), ImGuiSliderFlags_AlwaysClamp);
      else ch |= ImGui::DragInt("##v", &v, std::max(.2f, (hi - lo) / 2000), (int)lo, (int)hi, zero(v == 0, d.fmt ? d.fmt : "%d"), P); break; }
    case Setting::Float: { float& v = *(float*)p; const float step = std::min(std::max(std::fabs(v) * .01f, (hi - lo) * 1e-5f), (hi - lo) * .002f);   // шаг — под величину числа
      ch |= ImGui::DragFloat("##v", &v, std::max(step, 1e-4f), lo, hi, zero(v == 0, d.fmt ? d.fmt : "%.3f"), P); break; }
    case Setting::Enum: { int& v = *(int*)p; const char* cur = nullptr; for (auto& o : d.opts) if (o.first == v) cur = o.second; char own[32]; snprintf(own, sizeof own, "%d", v);
      if (ImGui::BeginCombo("##v", cur ? cur : own)) { for (auto& o : d.opts) if (ImGui::Selectable(o.second, o.first == v)) { v = o.first; ch = true; }
        ImGui::Separator(); ImGui::TextDisabled("Своё значение"); ImGui::SameLine(); ImGui::SetNextItemWidth(110 * ui::scale()); int w = v;   // между пунктами списка тоже можно
        if (ImGui::InputInt("##own", &w, 0, 0, ImGuiInputTextFlags_EnterReturnsTrue)) { game::setSettingValue(c, d, Var::Int(w)); ch = true; ImGui::CloseCurrentPopup(); } ImGui::EndCombo(); } break; }
    case Setting::Color: ch |= ImGui::ColorEdit4("##v", (float*)p, ImGuiColorEditFlags_NoAlpha); break;
    case Setting::Vec3: ch |= ImGui::DragFloat3("##v", (float*)p, .001f, lo, hi, d.fmt, P); break;
    case Setting::Text: ch |= ImGui::InputText("##v", (std::string*)p); break;
  }
  tip();
  if (changed) { ImGui::SameLine(0, 4 * ui::scale()); if (toolButton("rst", "Reload", "Как было")) { game::resetSetting(c, d); ch = true; } }
  ImGui::PopID(); return ch;
}
static bool rows(game::Settings& c, const char* tab, const std::string& q) {   // tab == nullptr — по всем вкладкам (поиск, «только изменённые»)
  bool ch = false; std::string group; int shown = 0;
  if (!ImGui::BeginTable("rows", 2, ImGuiTableFlags_SizingStretchProp)) return false;
  ImGui::TableSetupColumn("k", ImGuiTableColumnFlags_WidthFixed, 270 * ui::scale()); ImGui::TableSetupColumn("v");
  for (auto& d : game::settingsTable()) {
    if (tab && std::string(d.tab) != tab) continue; if (!tab && !(q.empty() || matches(d, q))) continue; if (s_changedOnly && !game::settingChanged(c, d)) continue;
    if (tab && !s_changedOnly && d.show && !d.show(c)) continue;   // при поиске видно и то, что сейчас не действует
    const std::string g = tab ? d.group : i18n::tr(d.tab) + "  ›  " + i18n::tr(d.group);
    if (g != group) { group = g; header(g.c_str()); int k = 0;
      if (tab) for (auto& p : game::settingPresets()) if (!strcmp(p.tab, d.tab) && !strcmp(p.group, d.group)) { if (k++) ImGui::SameLine(); ImGui::PushID(&p); if (ImGui::SmallButton(p.label)) { p.apply(c); ch = true; } if (*p.tip) ui::tooltip(p.tip); ImGui::PopID(); } }
    ch |= settingRow(c, d); shown++;
  }
  ImGui::EndTable(); if (!shown) ImGui::TextDisabled(s_changedOnly ? "Все настройки — как в новом проекте" : "Ничего не найдено");
  return ch;
}
static bool generalPage(game::Settings& c) {
  bool ch = false; if (!ImGui::BeginTable("g", 2, ImGuiTableFlags_SizingStretchProp)) return false;
  ImGui::TableSetupColumn("k", ImGuiTableColumnFlags_WidthFixed, 270 * ui::scale()); ImGui::TableSetupColumn("v");
  label("Название"); ch |= ImGui::InputText("##n", &c.name); label("Описание"); ch |= ImGui::InputText("##d", &c.description);
  label("Главная сцена"); ImGui::SetNextItemWidth(-34 * ui::scale()); ch |= ImGui::InputText("##ms", &c.mainScene); ImGui::SameLine();
  if (toolButton("pickms", "Load", "Выбрать сцену")) ImGui::OpenPopup("pick_ms"); { std::string o; if (quickPick("pick_ms", ".tscn", o)) { c.mainScene = o; ch = true; } }
  ImGui::EndTable(); return ch;
}
static bool inputPage(game::Settings& c) {
  bool ch = false;
  static std::string newAct;
  ImGui::SetNextItemWidth(260 * ui::scale()); ImGui::InputTextWithHint("##na", "Новое действие", &newAct); ImGui::SameLine();
  if (ImGui::Button("Добавить") && !newAct.empty()) { c.actions.push_back({newAct, {}}); newAct.clear(); ch = true; }
  ImGui::SameLine(); if (ImGui::Button("Сбросить по умолчанию")) { game::defaultActions(c); ch = true; }
  ImGui::TextDisabled("В скриптах: Input.is_action_pressed(\"jump\"), Input.get_vector(\"move_left\", \"move_right\", \"move_forward\", \"move_back\")");
  ImGui::BeginChild("acts", {0, 0}, ImGuiChildFlags_Borders);
  for (size_t i = 0; i < c.actions.size(); i++) {
    auto& a = c.actions[i]; ImGui::PushID((int)i);
    ImGui::AlignTextToFramePadding(); ui::image("Key"); ImGui::SameLine(); ImGui::PushFont(ui::fontBold); ImGui::TextUnformatted(a.first.c_str()); ImGui::PopFont();
    ImGui::SameLine(240 * ui::scale());
    for (size_t k = 0; k < a.second.size(); k++) { ImGui::PushID((int)k); std::string lbl = a.second[k] + "  ×";
      if (ImGui::SmallButton(lbl.c_str())) { a.second.erase(a.second.begin() + k); ch = true; ImGui::PopID(); break; } ui::tooltip("Убрать"); ImGui::SameLine(); ImGui::PopID(); }
    if (ImGui::SmallButton("+ клавиша")) { s_capture = (int)i; ImGui::OpenPopup("cap"); }
    ImGui::SameLine(); if (toolButton("del", "Remove", "Удалить действие")) { c.actions.erase(c.actions.begin() + i); ch = true; ImGui::PopID(); break; }
    if (ImGui::BeginPopup("cap")) {
      ImGui::TextUnformatted("Нажмите клавишу, кнопку мыши или геймпада…"); ImGui::Separator();
      std::string got;
      for (int k = 32; k < 349; k++) if (app::in.pressed(k)) got = game::keyName(k);
      for (int b = 0; b < 5; b++) if (app::in.mpressed(b) && !ImGui::IsAnyItemHovered() && ImGui::IsWindowHovered()) got = game::keyName(600 + b);
      for (int b = 0; b < 15; b++) if (app::in.ppressed(b)) got = game::keyName(700 + b);
      ImGui::TextDisabled("или выберите:"); ImGui::SetNextItemWidth(200 * ui::scale());
      static int pick = 0; auto names = game::allKeyNames();
      if (ImGui::BeginCombo("##pick", names[pick % names.size()].c_str())) { for (size_t q = 0; q < names.size(); q++) if (ImGui::Selectable(names[q].c_str(), (int)q == pick)) pick = (int)q; ImGui::EndCombo(); }
      ImGui::SameLine(); if (ImGui::Button("Добавить##k")) got = names[pick % names.size()];
      if (!got.empty() && s_capture >= 0 && s_capture < (int)c.actions.size()) { auto& v = c.actions[s_capture].second; if (std::find(v.begin(), v.end(), got) == v.end()) v.push_back(got); ch = true; ImGui::CloseCurrentPopup(); }
      ImGui::EndPopup();
    }
    ImGui::Separator(); ImGui::PopID();
  }
  ImGui::EndChild();
  return ch;
}
static bool autoloadPage(game::Settings& c) {
  bool ch = false;
  ImGui::TextWrapped("Скрипты-синглтоны: создаются при запуске игры, живут между сценами и доступны в любом скрипте по имени (например, Game.score).");
  static std::string an, ap;
  ImGui::SetNextItemWidth(160 * ui::scale()); ImGui::InputTextWithHint("##an", "Имя", &an); ImGui::SameLine(); ImGui::SetNextItemWidth(260 * ui::scale()); ImGui::InputTextWithHint("##ap", "res://скрипт.lua", &ap);
  ImGui::SameLine(); if (toolButton("pa", "Load", "Выбрать")) ImGui::OpenPopup("pick_al"); quickPick("pick_al", ".lua", ap);
  ImGui::SameLine(); if (ImGui::Button("Добавить##al") && !an.empty() && !ap.empty()) { c.autoload.push_back({an, ap}); an.clear(); ap.clear(); ch = true; }
  for (size_t i = 0; i < c.autoload.size(); i++) { ImGui::PushID((int)i); ImGui::BulletText("%s  →  %s", c.autoload[i].first.c_str(), c.autoload[i].second.c_str()); ImGui::SameLine();
    if (ImGui::SmallButton("Удалить")) { c.autoload.erase(c.autoload.begin() + i); ch = true; ImGui::PopID(); break; } ImGui::PopID(); }
  return ch;
}
void settingsWindow() {
  if (!S.winSettings) return;
  ImGui::SetNextWindowSize({940 * ui::scale(), 640 * ui::scale()}, ImGuiCond_FirstUseEver); ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_FirstUseEver, {.5f, .5f});
  if (!ImGui::Begin("Настройки проекта###projset", &S.winSettings, ImGuiWindowFlags_NoDocking)) { ImGui::End(); return; }
  auto& c = S.cfg; bool ch = false; int nch = 0; for (auto& d : game::settingsTable()) nch += game::settingChanged(c, d);
  ImGui::SetNextItemWidth(-230 * ui::scale()); ImGui::InputTextWithHint("##find", "Найти настройку: тени, гравитация, glow…", &s_find); ImGui::SameLine();
  char b[96]; snprintf(b, sizeof b, "%s (%d)###chg", i18n::tr("Только изменённые").c_str(), nch); ImGui::Checkbox(b, &s_changedOnly);
  std::vector<const char*> tabs; for (auto& d : game::settingsTable()) if (std::find_if(tabs.begin(), tabs.end(), [&](const char* t) { return !strcmp(t, d.tab); }) == tabs.end()) tabs.push_back(d.tab);
  const bool all = !s_find.empty() || s_changedOnly;
  ImGui::BeginChild("pages", {150 * ui::scale(), 0}, ImGuiChildFlags_Borders);
  auto page = [&](const char* id, const char* t) { if (ImGui::Selectable(t, !all && s_page == id)) { s_page = id; s_find.clear(); s_changedOnly = false; } };
  page("general", "Общие"); for (auto* t : tabs) page(t, t); ImGui::Separator(); page("input", "Карта ввода"); page("autoload", "Автозагрузка");
  ImGui::EndChild(); ImGui::SameLine(); ImGui::BeginChild("page", {0, 0});
  if (all) ch |= rows(c, nullptr, lowerU8(s_find)); else if (s_page == "general") ch |= generalPage(c); else if (s_page == "input") ch |= inputPage(c); else if (s_page == "autoload") ch |= autoloadPage(c); else ch |= rows(c, s_page.c_str(), "");
  ImGui::EndChild(); if (ch) game::saveSettings(S.projDir, c);
  ImGui::End();
}
}
