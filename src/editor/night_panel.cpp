// Окно «Ночной оптимизатор»: запустить бота (отдельным процессом — редактор свободен), утром просмотреть список с картинками
// «до» и «после», отметить нужное и применить. Каждая правка — обычная правка сцены: Ctrl+Z её отменяет, файл сам не сохраняется
#include "ed.h"
#include "i18n.h"
#include "../game/night.h"
#include "../gfx/res.h"
#include "../gfx/vk.h"
#include <algorithm>
#include <cmath>
#include <ctime>
#ifdef _WIN32
#include <windows.h>
#endif

namespace ed {
static night::Report s_rep; static std::vector<bool> s_on; static int64_t s_repAt = -1; static int s_cur = 0; static std::string s_dir; static night::Progress s_prog;
#define s_opt S.cfg.night   // хранится в настройках проекта
static double s_pollAt = -10, s_startAt = 0; static int s_hour = 2, s_min = 0; static bool s_wait = false, s_thisScene = false; static float s_split = .5f;
static struct Pic { std::string file; uint32_t tex = 0; int w = 1, h = 1; } s_pic[2];

static bool launch(const std::vector<std::string>& args) {
#ifdef _WIN32
  std::string cmd = "\"" + fs::exePath() + "\""; for (auto& a : args) cmd += " \"" + a + "\""; int n = MultiByteToWideChar(CP_UTF8, 0, cmd.c_str(), -1, nullptr, 0); std::wstring w(n, 0); MultiByteToWideChar(CP_UTF8, 0, cmd.c_str(), -1, &w[0], n);
  STARTUPINFOW si{}; si.cb = sizeof si; PROCESS_INFORMATION pi{}; if (!CreateProcessW(nullptr, &w[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) return false; CloseHandle(pi.hThread); CloseHandle(pi.hProcess); return true;
#else
  auto q = [](const std::string& s) { std::string o = "'"; for (char c : s) if (c == '\'') o += "'\\''"; else o += c; return o + "'"; }; std::string cmd = q(fs::exePath()); for (auto& a : args) cmd += " " + q(a); return system((cmd + " >/dev/null 2>&1 &").c_str()) == 0;
#endif
}
static void startBot() {
  saveAll(); game::saveSettings(S.projDir, S.cfg); auto num = [](double v) { char b[32]; snprintf(b, sizeof b, "%g", v); return std::string(b); }; std::string only; const std::pair<bool, const char*> K[] = {{s_opt.shadows, "shadows"}, {s_opt.lights, "lights"}, {s_opt.objects, "objects"}, {s_opt.materials, "materials"}, {s_opt.effects, "effects"}, {s_opt.settings, "settings"}}; for (auto& k : K) if (k.first) only += std::string(k.second) + ",";
  std::vector<std::string> a = {"--optimize", S.projDir, "--minutes", num(s_opt.minutes), "--views", num(s_opt.views), "--tolerance", num(s_opt.tol), "--walk", num(s_opt.play), "--repeats", num(s_opt.repeats), "--size", num(s_opt.width) + "x" + num(s_opt.height), "--only", only.empty() ? "none" : only};
  if (s_thisScene && tab() && !tab()->path.empty()) { a.push_back("--scene"); a.push_back(tab()->path); } fs::mkdirs(night::folder(S.projDir)); fs::remove(fs::join(night::folder(S.projDir), "stop"));
  if (launch(a)) { logf("Ночной оптимизатор запущен: до %.0f мин", s_opt.minutes); s_startAt = S.time; s_wait = false; } else loge("Ночной оптимизатор: не удалось запустить %s", fs::exePath().c_str());
}
static void applyChosen() {
  std::map<std::string, std::vector<const night::Change*>> by; for (size_t i = 0; i < s_rep.list.size(); i++) if (s_on[i]) for (auto& c : s_rep.list[i].changes) by[c.file].push_back(&c);
  int done = 0, skip = 0; bool cfg = false; const int cur = S.cur;
  for (auto& f : by) { if (f.first.empty()) { for (auto* c : f.second) if (auto* d = game::findSetting(c->prop)) { if (game::settingValue(S.cfg, *d) == c->from && game::setSettingValue(S.cfg, *d, c->to)) done++, cfg = true; else skip++; } continue; }
    if (!openScene(f.first) || !root()) { skip += (int)f.second.size(); continue; }
    for (auto* c : f.second) { Node* n = c->node == "." ? root() : root()->find(c->node); if (!n || n->fromInstance || n->get(c->prop) != c->from) { skip++; continue; } n->set(c->prop, c->to); done++; } changed("Ночной оптимизатор"); commit(); }
  if (cfg) game::saveSettings(S.projDir, S.cfg); if (cur >= 0 && cur < (int)S.tabs.size()) S.cur = S.selectTab = cur; for (size_t i = 0; i < s_on.size(); i++) s_on[i] = false;
  notice(i18n::tr("Применено изменений: ") + std::to_string(done) + (skip ? "\n" + i18n::tr("Пропущено (уже изменено вручную): ") + std::to_string(skip) : "") + "\n" + i18n::tr("Проверьте игру. Ctrl+Z отменяет правку сцены; сцены не сохранены — сохраните их сами."));
}
static Pic& picture(int k, const std::string& file) {
  Pic& p = s_pic[k]; if (p.file != file) { if (p.tex) { gpu::waitIdle(); gpu::freeTex(p.tex); } p = Pic(); p.file = file; if (!file.empty()) p.tex = texFromFile(fs::join(night::folder(S.projDir), file), false, &p.w, &p.h); } return p;
}
static std::string line(const night::Finding& f) { return night::title(f.kind, f.param, (int)f.changes.size()); }
static bool sure(const night::Finding& f) { return f.gpu > f.noise || f.cpu > .05f; }

void nightWindow() {
  if (s_dir != S.projDir) { s_dir = S.projDir; s_repAt = -1; s_rep = night::Report(); s_on.clear(); s_wait = false; s_prog = night::Progress(); night::translate = i18n::tr; }
  if (s_wait) { const std::time_t t = std::time(nullptr); const std::tm* l = std::localtime(&t); if (l->tm_hour == s_hour && l->tm_min >= s_min && l->tm_min < s_min + 5) startBot(); }
  if (!S.winNight) return; const float s = ui::scale();
  if (S.time - s_pollAt > 1) { s_pollAt = S.time; const bool was = s_prog.alive; s_prog = night::progress(S.projDir); const int64_t at = fs::mtime(fs::join(night::folder(S.projDir), "report.json")); if (at != s_repAt || (was && !s_prog.alive)) { s_repAt = at; for (auto& p : s_pic) if (p.tex) { gpu::waitIdle(); gpu::freeTex(p.tex); p = Pic(); } night::load(S.projDir, s_rep); s_on.assign(s_rep.list.size(), false); s_cur = 0; } }
  ImGui::SetNextWindowSize({1080 * s, 680 * s}, ImGuiCond_FirstUseEver); ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_FirstUseEver, {.5f, .5f});
  if (!ImGui::Begin("Ночной оптимизатор###night", &S.winNight, ImGuiWindowFlags_NoDocking)) { ImGui::End(); return; }
  const bool runs = s_prog.alive || (s_startAt > 0 && S.time - s_startAt < 8);
  if (runs) {
    ImGui::TextUnformatted(s_prog.stage.empty() ? "Запускаю бота…" : s_prog.stage.c_str()); if (s_prog.total > 0) { ImGui::SameLine(); ImGui::TextDisabled("%d / %d", s_prog.done, s_prog.total); }
    ImGui::ProgressBar(s_opt.minutes > 0 && s_prog.left > 0 ? (float)std::min(1.0, 1 - s_prog.left / (s_opt.minutes * 60)) : 0, {-140 * s, 0}, ""); ImGui::SameLine(); if (ImGui::Button("Закончить", {-1, 0})) night::stop(S.projDir);
  } else if (ImGui::CollapsingHeader("Запуск", s_rep.list.empty() ? ImGuiTreeNodeFlags_DefaultOpen : 0)) {
    ImGui::TextWrapped("Бот пройдёт уровни, по очереди упростит лампы, объекты, материалы, эффекты и настройки и для каждого измерит, сколько это экономит и видна ли разница. В проекте он ничего не меняет.");
    float h = (float)(s_opt.minutes / 60); ImGui::SetNextItemWidth(170 * s); if (ImGui::SliderFloat("Сколько работать, ч", &h, .1f, 14, "%.1f")) s_opt.minutes = h * 60; ImGui::SameLine(360 * s); ImGui::SetNextItemWidth(170 * s); ImGui::SliderInt("Точек осмотра", &s_opt.views, 1, 64);
    ImGui::SetNextItemWidth(170 * s); ImGui::SliderFloat("Порог заметности", &s_opt.tol, .5f, 12, "%.1f"); ImGui::SetItemTooltip("На сколько уровней яркости (из 255) может отличаться картинка, чтобы считать, что разницы не видно"); ImGui::SameLine(360 * s); ImGui::SetNextItemWidth(170 * s); ImGui::SliderFloat("Играть до осмотра, с", &s_opt.play, 1, 300, "%.0f");
    ImGui::SetNextItemWidth(170 * s); ImGui::SliderInt("Повторов замера", &s_opt.repeats, 1, 32); ImGui::SetItemTooltip("Больше — точнее миллисекунды"); ImGui::SameLine(360 * s); int wh[2] = {s_opt.width, s_opt.height}; ImGui::SetNextItemWidth(170 * s); if (ImGui::InputInt2("Размер картинки", wh)) s_opt.width = std::clamp(wh[0], 160, 7680), s_opt.height = std::clamp(wh[1], 90, 4320);
    ImGui::Checkbox("Тени", &s_opt.shadows); ImGui::SameLine(); ImGui::Checkbox("Лампы", &s_opt.lights); ImGui::SameLine(); ImGui::Checkbox("Объекты", &s_opt.objects); ImGui::SameLine(); ImGui::Checkbox("Материалы", &s_opt.materials); ImGui::SameLine(); ImGui::Checkbox("Эффекты", &s_opt.effects); ImGui::SameLine(); ImGui::Checkbox("Настройки проекта", &s_opt.settings); ImGui::SameLine(); ImGui::Checkbox("Только открытая сцена", &s_thisScene);
    if (ImGui::Button("Запустить сейчас")) startBot(); ImGui::SameLine(); if (ImGui::Checkbox("Запустить в", &s_wait) && s_wait) logf("Ночной оптимизатор начнёт в %02d:%02d — не закрывайте редактор", s_hour, s_min); ImGui::SameLine(); ImGui::SetNextItemWidth(60 * s); if (ImGui::InputInt("##nh", &s_hour, 0)) s_hour = std::clamp(s_hour, 0, 23); ImGui::SameLine(0, 2 * s); ImGui::TextUnformatted(":"); ImGui::SameLine(0, 2 * s); ImGui::SetNextItemWidth(60 * s); if (ImGui::InputInt("##nm", &s_min, 0)) s_min = std::clamp(s_min, 0, 55); ImGui::SameLine(); ImGui::TextDisabled("редактор должен быть открыт");
  }
  ImGui::Separator();
  if (s_rep.list.empty()) { ImGui::TextDisabled(runs ? "Первые находки появятся через несколько минут." : s_repAt > 0 ? "В прошлый раз бот не нашёл, что упростить." : "Отчёта пока нет."); ImGui::End(); return; }
  { char b[200]; snprintf(b, sizeof b, "%s · %s %.1f %s", s_rep.when.c_str(), i18n::tr("кадр").c_str(), s_rep.frame, i18n::tr("мс").c_str()); ImGui::TextDisabled("%s", b); }
  const float foot = ImGui::GetFrameHeightWithSpacing() + 4 * s; ImGui::BeginChild("##list", {430 * s, -foot}, ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeX);
  if (ImGui::BeginTable("##nt", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp)) {
    ImGui::TableSetupColumn("##c", ImGuiTableColumnFlags_WidthFixed, 26 * s); ImGui::TableSetupColumn("Что"); ImGui::TableSetupColumn("мс", ImGuiTableColumnFlags_WidthFixed, 62 * s); ImGui::TableSetupColumn("Видно", ImGuiTableColumnFlags_WidthFixed, 58 * s); ImGui::TableSetupScrollFreeze(0, 1); ImGui::TableHeadersRow();
    for (size_t i = 0; i < s_rep.list.size(); i++) { const night::Finding& f = s_rep.list[i]; ImGui::PushID((int)i); ImGui::TableNextRow(); ImGui::TableNextColumn(); bool on = s_on[i]; if (ImGui::Checkbox("##on", &on)) { s_on[i] = on; if (on) for (size_t k = 0; k < s_on.size(); k++) if (k != i && f.scene == s_rep.list[k].scene && s_rep.list[k].same && (f.kind == "all" || s_rep.list[k].kind == "all") && f.same) s_on[k] = false; }   // «всё вместе» уже включает остальное
      ImGui::TableNextColumn(); if (ImGui::Selectable("##row", s_cur == (int)i, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap)) s_cur = (int)i; ImGui::SameLine(0, 0); ImGui::TextUnformatted(line(f).c_str());
      ImGui::TableNextColumn(); if (sure(f)) ImGui::TextColored({.45f, .9f, .55f, 1}, "−%.2f", std::max(f.gpu, f.cpu)); else ImGui::TextDisabled("~0"); ImGui::TableNextColumn(); if (f.same) ImGui::TextDisabled("нет"); else ImGui::TextColored({1, .78f, .35f, 1}, "%.1f %%", f.seen); ImGui::PopID(); }
    ImGui::EndTable(); }
  ImGui::EndChild(); ImGui::SameLine(); ImGui::BeginChild("##info", {0, -foot}, ImGuiChildFlags_Borders);
  s_cur = std::clamp(s_cur, 0, (int)s_rep.list.size() - 1); const night::Finding& f = s_rep.list[s_cur];
  ImGui::TextWrapped("%s", line(f).c_str()); ImGui::TextDisabled("%s", f.scene.c_str());
  ImGui::Text("Видеокарта: %+.2f мс (± %.2f)", -f.gpu, f.noise); ImGui::SameLine(); ImGui::TextDisabled("Процессор: %+.2f мс", -f.cpu); if (!sure(f)) ImGui::TextDisabled("Выигрыш меньше погрешности замера.");
  if (!f.before.empty()) { const Pic &a = picture(0, f.before), &b = picture(1, f.after); if (a.tex && b.tex) {   // шторка: слева «до», справа «после»
      const float w = ImGui::GetContentRegionAvail().x, h = w * a.h / a.w; ImVec2 p = ImGui::GetCursorScreenPos(); ImGui::InvisibleButton("##cmp", {w, h}); if (ImGui::IsItemHovered()) s_split = std::clamp((ImGui::GetIO().MousePos.x - p.x) / w, 0.f, 1.f); ImDrawList* dl = ImGui::GetWindowDrawList(); const float x = p.x + w * s_split;
      dl->AddImage(ui::tex(a.tex), p, {x, p.y + h}, {0, 0}, {s_split, 1}); dl->AddImage(ui::tex(b.tex), {x, p.y}, {p.x + w, p.y + h}, {s_split, 0}, {1, 1}); dl->AddLine({x, p.y}, {x, p.y + h}, IM_COL32(255, 255, 255, 220), 2 * s);
      auto tag = [&](const char* t, float tx) { std::string q = i18n::tr(t); ImVec2 z = ImGui::CalcTextSize(q.c_str()); if (tx > p.x + 100 * s) tx -= z.x; dl->AddRectFilled({tx - 5 * s, p.y + 6 * s}, {tx + z.x + 5 * s, p.y + 10 * s + z.y}, IM_COL32(0, 0, 0, 150), 4 * s); dl->AddText({tx, p.y + 8 * s}, IM_COL32_WHITE, q.c_str()); }; tag("До", p.x + 12 * s); tag("После", p.x + w - 12 * s); } }
  ImGui::TextWrapped("%s", night::why(f.kind)); for (auto& r : f.risks) { ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, .78f, .35f, 1)); ImGui::TextWrapped("! %s", r.c_str()); ImGui::PopStyleColor(); }
  if (ImGui::TreeNodeEx("Что изменится", f.changes.size() < 12 ? ImGuiTreeNodeFlags_DefaultOpen : 0)) {
    for (size_t i = 0; i < f.changes.size() && i < 400; i++) { const night::Change& c = f.changes[i]; ImGui::PushID((int)i); std::string t = (c.node.empty() ? c.prop : c.node + " · " + c.prop) + ": " + c.from.text() + " → " + c.to.text(); if (i < f.each.size()) { char b[32]; snprintf(b, sizeof b, "  (%+.2f)", -f.each[i]); t += b; }
      if (ImGui::Selectable(t.c_str()) && !c.file.empty() && openScene(c.file)) if (Node* n = c.node == "." ? root() : root()->find(c.node)) select(n); ImGui::PopID(); }
    ImGui::TreePop(); }
  ImGui::EndChild(); const int chosen = (int)std::count(s_on.begin(), s_on.end(), true);
  if (ImGui::Button("Отметить незаметное")) for (size_t i = 0; i < s_on.size(); i++) s_on[i] = s_rep.list[i].same && s_rep.list[i].kind != "all" && s_rep.list[i].risks.empty(); ImGui::SetItemTooltip("Всё, где разницы не видно и нет предупреждений"); ImGui::SameLine(); ImGui::BeginDisabled(!chosen || S.remote); if (ImGui::Button("Применить отмеченное")) applyChosen(); ImGui::EndDisabled(); ImGui::SameLine(); if (ImGui::Button("Открыть папку отчёта")) openFolderExternally(night::folder(S.projDir));
  ImGui::End();
}
}
