// Менеджер проектов (как в Godot): список проектов, создание (пустой / базовый 3D), импорт, запуск
#include "i18n.h"
#include "ed.h"
#include "../platform/app.h"
#include <pfd/portable_file_dialogs.h>
#include <algorithm>
#include <ctime>
#include <sstream>
#include <map>
#include <cstring>
#include <cctype>

namespace pm {
static std::vector<std::string> s_list; static bool s_loaded = false;
static std::string s_chosen; static bool s_run = false, s_has = false;
static std::string s_filter; static int s_sel = -1;
static std::string listFile() { return fs::join(fs::configDir(), "projects.cfg"); }
static void load() {
  if (s_loaded) return; s_loaded = true; s_list.clear(); std::string t;
  if (fs::readText(listFile(), t)) { std::stringstream ss(t); std::string l; while (std::getline(ss, l)) { if (l.rfind("project = ", 0) != 0) continue; Var v = Var::parse(l.substr(10)); if (!v.s.empty() && std::find(s_list.begin(), s_list.end(), v.s) == s_list.end()) s_list.push_back(v.s); } }
}
static void saveList() { fs::mkdirs(fs::configDir()); std::string o; for (auto& p : s_list) o += "project = " + Var::Str(p).text() + "\n"; fs::writeText(listFile(), o); }
void addRecent(const std::string& dir) { load(); std::string d = fs::normalize(dir); s_list.erase(std::remove(s_list.begin(), s_list.end(), d), s_list.end()); s_list.insert(s_list.begin(), d); saveList(); }
bool chosen(std::string& dir, bool& run) { if (!s_has) return false; s_has = false; dir = s_chosen; run = s_run; return true; }

// ---------------- создание проекта ----------------
static std::unique_ptr<Node> box(const char* type, const std::string& name, vec3 pos, vec3 size, vec4 col, float rough = .8f, float metal = 0) {
  auto b = makeNode(type, name); b->set("position", Var::Vec3(pos));
  auto m = makeNode("MeshInstance3D", "Сетка"); m->set("size", Var::Vec3(size)); m->set("albedo_color", Var::Color(col)); m->set("roughness", Var::Float(rough)); m->set("metallic", Var::Float(metal));
  auto s = makeNode("CollisionShape3D", "Форма"); s->set("size", Var::Vec3(size));
  b->add(std::move(m)); b->add(std::move(s)); return b;
}
// шаблон «Базовый 3D»: уровень с небом, солнцем, полом и камерой
static bool basicLevel(const std::string& dir, std::string* err) {
  std::string keep = project::dir; project::dir = dir;
  auto r = makeNode("Node3D", "Главная");
  { auto e = makeNode("WorldEnvironment", "Окружение"); r->add(std::move(e)); }
  { auto l = makeNode("DirectionalLight3D", "Солнце"); l->set("rotation", Var::Vec3({-48 * PI / 180, -35 * PI / 180, 0})); l->set("light_energy", Var::Float(1.1)); r->add(std::move(l)); }
  r->add(box("StaticBody3D", "Пол", {0, -.5f, 0}, {40, 1, 40}, {.42f, .5f, .4f, 1}, .95f));
  { auto c = makeNode("Camera3D", "Камера"); c->set("position", Var::Vec3({0, 3.5f, 8})); c->set("rotation", Var::Vec3({-.38f, 0, 0})); c->set("current", Var::Bool(true)); r->add(std::move(c)); }
  i18n::localizeNames(r.get());
  bool ok = fs::writeText(fs::join(dir, "main.tscn"), saveScene(r.get()));
  project::dir = keep;
  if (!ok && err) *err = "Не удалось записать main.tscn";
  return ok;
}
bool createProject(const std::string& dir, const std::string& name, int tmpl, std::string* err) {
  if (fs::exists(fs::join(dir, "project.quanta"))) { if (err) *err = "В этой папке уже есть проект."; return false; }
  if (!fs::mkdirs(dir) && !fs::isDir(dir)) { if (err) *err = "Не удалось создать папку " + dir; return false; }
  fs::mkdirs(fs::join(dir, ".quanta"));
  game::Settings st; game::defaultActions(st); st.name = name;
  if (tmpl == 1) { st.mainScene = "res://main.tscn"; if (!basicLevel(dir, err)) return false; }
  if (!game::saveSettings(dir, st)) { if (err) *err = "Не удалось записать project.quanta"; return false; }
  addRecent(dir); return true;
}

// ---------------- окно менеджера ----------------
static bool s_create = false; static std::string s_cName = "Новая игра", s_cParent, s_cErr; static int s_cTmpl = 0; static bool s_cMkdir = true;
static std::string s_tab = "proj";
static std::vector<std::string> s_fav; static bool s_favLoaded = false;
static int s_sort = 0; static bool s_grid = false, s_onlyFav = false;
static std::string favFile() { return fs::join(fs::configDir(), "favorites.cfg"); }
static void loadFav() { if (s_favLoaded) return; s_favLoaded = true; std::string t; if (fs::readText(favFile(), t)) { std::stringstream ss(t); std::string l; while (std::getline(ss, l)) if (!l.empty()) s_fav.push_back(l); } }
static void saveFav() { fs::mkdirs(fs::configDir()); std::string o; for (auto& f : s_fav) o += f + "\n"; fs::writeText(favFile(), o); }
static bool isFav(const std::string& d) { return std::find(s_fav.begin(), s_fav.end(), d) != s_fav.end(); }
static void toggleFav(const std::string& d) { if (isFav(d)) s_fav.erase(std::remove(s_fav.begin(), s_fav.end(), d), s_fav.end()); else s_fav.push_back(d); saveFav(); }

struct ProjInfo { bool ok = false; std::string name, desc, mainScene; int scenes = 0, scripts = 0, images = 0, models = 0, sounds = 0, files = 0; uint64_t bytes = 0; int64_t mtime = 0; int w = 0, h = 0; int actions = 0, autoload = 0; double at = -1; };
static std::map<std::string, ProjInfo> s_info;
static void walk(const std::string& d, ProjInfo& pi, int depth) {
  if (depth > 6 || pi.files > 5000) return;
  for (auto& e : fs::list(d)) {
    if (e.name.empty() || e.name[0] == '.') continue; std::string p = fs::join(d, e.name);
    if (e.dir) { walk(p, pi, depth + 1); continue; }
    pi.files++; pi.bytes += e.size; std::string x = fs::ext(e.name);
    if (x == ".tscn") pi.scenes++; else if (x == ".lua") pi.scripts++;
    else if (x == ".png" || x == ".jpg" || x == ".jpeg" || x == ".tga" || x == ".bmp" || x == ".hdr") pi.images++;
    else if (isModelFile("x" + x)) pi.models++;
    else if (x == ".wav" || x == ".mp3" || x == ".ogg" || x == ".flac") pi.sounds++;
    int64_t m = fs::mtimeUnix(p); if (m > pi.mtime) pi.mtime = m;
  }
}
static const ProjInfo& info(const std::string& d) {
  ProjInfo& pi = s_info[d]; double now = ImGui::GetTime();
  if (pi.at >= 0 && now - pi.at < 5.0) return pi;
  pi = ProjInfo(); pi.at = now; pi.ok = fs::exists(fs::join(d, "project.quanta"));
  if (!pi.ok) { pi.name = fs::filename(d); return pi; }
  game::Settings st; game::loadSettings(d, st); pi.name = st.name; pi.desc = st.description; pi.mainScene = st.mainScene; pi.w = st.width; pi.h = st.height;
  pi.actions = (int)st.actions.size(); pi.autoload = (int)st.autoload.size();
  walk(d, pi, 0); return pi;
}
static std::string ago(int64_t t) {
  if (t <= 0) return "—"; int64_t dt = (int64_t)std::time(nullptr) - t;
  if (dt < 60) return "только что"; if (dt < 3600) return std::to_string(dt / 60) + " мин назад"; if (dt < 86400) return std::to_string(dt / 3600) + " ч назад";
  if (dt < 86400 * 7) return std::to_string(dt / 86400) + " дн назад";
  std::time_t tt = (std::time_t)t; char b[64]; std::strftime(b, sizeof b, "%d.%m.%Y", std::localtime(&tt)); return b;
}
static std::string human(uint64_t b) { char t[32]; if (b < 1024) snprintf(t, 32, "%u Б", (unsigned)b); else if (b < 1 << 20) snprintf(t, 32, "%.1f КБ", b / 1024.0); else if (b < 1ull << 30) snprintf(t, 32, "%.1f МБ", b / 1048576.0); else snprintf(t, 32, "%.2f ГБ", b / 1073741824.0); return t; }
static void scanFolder(const std::string& d, int depth) {
  if (depth > 3) return; if (fs::exists(fs::join(d, "project.quanta"))) { addRecent(d); return; }
  for (auto& e : fs::list(d)) if (e.dir && e.name[0] != '.') scanFolder(fs::join(d, e.name), depth + 1);
}
static void open(const std::string& dir, bool run) { s_chosen = dir; s_run = run; s_has = true; }
static std::string lowAscii(std::string s) { for (auto& c : s) c = (char)std::tolower((unsigned char)c); return s; }

// значок + текст на кнопке
static bool iconBtn(const char* icon, const char* label, ImVec2 sz, bool enabled = true, ImU32 tint = 0) {
  float s = ui::scale(); ImGui::BeginDisabled(!enabled); ImVec2 p = ImGui::GetCursorScreenPos();
  if (tint) ImGui::PushStyleColor(ImGuiCol_Button, ui::v4(tint));
  bool r = ImGui::Button((std::string("##") + label + icon).c_str(), sz); if (tint) ImGui::PopStyleColor();
  ImDrawList* l = ImGui::GetWindowDrawList(); ui::Icon ic = ui::icon(icon); float is = 16 * s;
  if (ic.ok) l->AddImage(ic.tex, {p.x + 12 * s, p.y + (sz.y - is) * .5f}, {p.x + 12 * s + is, p.y + (sz.y + is) * .5f}, ic.uv0, ic.uv1, enabled ? 0xFFFFFFFF : 0x60FFFFFF);
  l->AddText({p.x + 36 * s, p.y + (sz.y - ImGui::GetFontSize()) * .5f}, enabled ? ui::col::text : ui::col::textDim, label);
  ImGui::EndDisabled(); return r && enabled;
}
static void chip(ImDrawList* l, ImVec2& p, const char* icon, const std::string& t, ImU32 c) {
  float s = ui::scale(); ImVec2 ts = ImGui::CalcTextSize(t.c_str()); float w = ts.x + 30 * s, h = 20 * s;
  l->AddRectFilled(p, {p.x + w, p.y + h}, (c & 0x00FFFFFF) | 0x26000000, 10 * s); l->AddRect(p, {p.x + w, p.y + h}, (c & 0x00FFFFFF) | 0x50000000, 10 * s);
  ui::Icon ic = ui::icon(icon); if (ic.ok) l->AddImage(ic.tex, {p.x + 6 * s, p.y + 2 * s}, {p.x + 22 * s, p.y + 18 * s}, ic.uv0, ic.uv1);
  l->AddText({p.x + 24 * s, p.y + (h - ts.y) * .5f}, c, t.c_str()); p.x += w + 6 * s;
}
static void sectionTitle(const char* t, const char* sub) {
  float s = ui::scale(); ImGui::PushFont(ui::fontTitle); ImGui::TextUnformatted(t); ImGui::PopFont();
  if (sub) ImGui::TextDisabled("%s", sub);
  ImVec2 p = ImGui::GetCursorScreenPos(); ImDrawList* l = ImGui::GetWindowDrawList();
  l->AddRectFilledMultiColor({p.x, p.y + 4 * s}, {p.x + 160 * s, p.y + 6 * s}, ui::col::accent, ui::col::accent2, ui::col::accent2, ui::col::accent);
  ImGui::Dummy({0, 14 * s});
}

// ---- страница «Проекты» ----
static void pageProjects(float s) {
  float detW = 330 * s;
  ImGui::BeginChild("plist", {ImGui::GetContentRegionAvail().x - detW - 12 * s, 0}, 0);
  // панель инструментов
  if (iconBtn("Add", "Новый проект", {150 * s, 30 * s}, true, IM_COL32(30, 110, 150, 255))) { s_create = true; s_cTmpl = 0; s_cName = i18n::tr("Новая игра"); s_cErr.clear(); } ImGui::SameLine();
  if (iconBtn("Load", "Импорт", {110 * s, 30 * s})) { auto r = pfd::open_file("Импорт проекта: выберите project.quanta", fs::home(), {"Проект Quanta", "project.quanta"}).result(); if (!r.empty()) { addRecent(fs::parent(fs::normalize(r[0]))); s_sel = 0; } } ImGui::SameLine();
  if (iconBtn("Search", "Сканировать", {130 * s, 30 * s})) { auto r = pfd::select_folder("Найти проекты в папке", fs::home()).result(); if (!r.empty()) scanFolder(fs::normalize(r), 0); } ImGui::SameLine();
  ImGui::SetNextItemWidth(std::max(120 * s, ImGui::GetContentRegionAvail().x - 330 * s)); ImGui::InputTextWithHint("##flt", "Фильтр по названию или пути…", &s_filter); ImGui::SameLine();
  ImGui::SetNextItemWidth(150 * s); const char* sorts[] = {"Недавние", "По имени", "По изменению", "По размеру"}; ImGui::Combo("##sort", &s_sort, sorts, 4); ImGui::SameLine();
  auto tog = [&](const char* icon, bool& v, const char* tip) { ImGui::PushID(icon); if (v) ImGui::PushStyleColor(ImGuiCol_Button, ui::v4(IM_COL32(60, 80, 130, 255)));
    ImVec2 p = ImGui::GetCursorScreenPos(); if (ImGui::Button("##t", {30 * s, 30 * s})) v = !v; if (v) ImGui::PopStyleColor(); if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tip);
    ui::Icon ic = ui::icon(icon); if (ic.ok) ImGui::GetWindowDrawList()->AddImage(ic.tex, {p.x + 7 * s, p.y + 7 * s}, {p.x + 23 * s, p.y + 23 * s}, ic.uv0, ic.uv1); ImGui::PopID(); };
  tog("Favorites", s_onlyFav, "Только избранные"); ImGui::SameLine(); tog("Grid", s_grid, "Плитки / список"); ImGui::SameLine();
  { bool r = false; ImVec2 p = ImGui::GetCursorScreenPos(); if (ImGui::Button("##rf", {30 * s, 30 * s})) r = true; if (ImGui::IsItemHovered()) ImGui::SetTooltip("Обновить сведения");
    ui::Icon ic = ui::icon("Reload"); if (ic.ok) ImGui::GetWindowDrawList()->AddImage(ic.tex, {p.x + 7 * s, p.y + 7 * s}, {p.x + 23 * s, p.y + 23 * s}, ic.uv0, ic.uv1); if (r) s_info.clear(); }
  ImGui::Spacing();
  // список
  std::vector<int> order; std::string fl = lowAscii(s_filter);
  for (size_t i = 0; i < s_list.size(); i++) {
    const ProjInfo& pi = info(s_list[i]);
    if (s_onlyFav && !isFav(s_list[i])) continue;
    if (!fl.empty() && lowAscii(pi.name + " " + s_list[i]).find(fl) == std::string::npos) continue;
    order.push_back((int)i);
  }
  if (s_sort == 1) std::stable_sort(order.begin(), order.end(), [](int a, int b) { return info(s_list[a]).name < info(s_list[b]).name; });
  if (s_sort == 2) std::stable_sort(order.begin(), order.end(), [](int a, int b) { return info(s_list[a]).mtime > info(s_list[b]).mtime; });
  if (s_sort == 3) std::stable_sort(order.begin(), order.end(), [](int a, int b) { return info(s_list[a]).bytes > info(s_list[b]).bytes; });
  std::stable_sort(order.begin(), order.end(), [](int a, int b) { return isFav(s_list[a]) > isFav(s_list[b]); });
  ImGui::PushStyleColor(ImGuiCol_ChildBg, ui::v4(ui::col::dark3));
  ImGui::BeginChild("rows", {0, 0}, ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding);
  ImGui::PopStyleColor();
  ImDrawList* l = ImGui::GetWindowDrawList(); float W = ImGui::GetContentRegionAvail().x;
  float cardW = s_grid ? 250 * s : W, cardH = s_grid ? 190 * s : 92 * s; int cols = s_grid ? std::max(1, (int)((W + 10 * s) / (cardW + 10 * s))) : 1;
  if (s_grid) cardW = (W - (cols - 1) * 10 * s) / cols;
  int k = 0;
  for (int i : order) {
    const std::string& d = s_list[i]; const ProjInfo& pi = info(d); bool sel = s_sel == i, fav = isFav(d);
    ImGui::PushID(i); if (s_grid && k % cols) ImGui::SameLine(0, 10 * s);
    ImVec2 p = ImGui::GetCursorScreenPos(); ImVec2 q{p.x + cardW, p.y + cardH};
    bool hov = ImGui::IsMouseHoveringRect(p, q) && ImGui::IsWindowHovered();
    l->AddRectFilled(p, q, sel ? IM_COL32(28, 46, 74, 255) : hov ? IM_COL32(24, 34, 52, 255) : IM_COL32(18, 26, 40, 255), 8 * s);
    l->AddRect(p, q, sel ? ui::col::accent : IM_COL32(40, 56, 82, 255), 8 * s, 0, sel ? 1.5f * s : 1);
    if (sel) l->AddRectFilledMultiColor({p.x + 1, p.y + 8 * s}, {p.x + 4 * s, q.y - 8 * s}, ui::col::accent, ui::col::accent, ui::col::accent2, ui::col::accent2);
    ImGui::InvisibleButton("##card", {cardW, cardH});
    if (ImGui::IsItemClicked()) s_sel = i;
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0) && pi.ok) open(d, false);
    if (ImGui::BeginPopupContextItem("ctx")) {
      s_sel = i;
      if (ImGui::MenuItem("Редактировать", nullptr, false, pi.ok)) open(d, false);
      if (ImGui::MenuItem("Запустить", nullptr, false, pi.ok)) open(d, true);
      if (ImGui::MenuItem(fav ? "Убрать из избранного" : "В избранное")) toggleFav(d);
      if (ImGui::MenuItem("Открыть папку", nullptr, false, pi.ok)) ed::openFolderExternally(d);
      if (ImGui::MenuItem("Копировать путь")) ImGui::SetClipboardText(d.c_str());
      ImGui::Separator(); if (ImGui::MenuItem("Убрать из списка")) { s_list.erase(s_list.begin() + i); saveList(); s_sel = -1; ImGui::EndPopup(); ImGui::PopID(); break; }
      ImGui::EndPopup();
    }
    ui::Icon logo = ui::icon("LogoBig");
    ImU32 dimc = pi.ok ? 0xFFFFFFFF : IM_COL32(255, 255, 255, 70);
    if (s_grid) {
      // превью-баннер
      ImVec2 b0{p.x + 8 * s, p.y + 8 * s}, b1{q.x - 8 * s, p.y + 96 * s};
      l->AddRectFilledMultiColor(b0, b1, IM_COL32(20, 40, 70, 255), IM_COL32(44, 30, 82, 255), IM_COL32(30, 22, 56, 255), IM_COL32(14, 30, 52, 255));
      float is = 64 * s; float cx = (b0.x + b1.x) * .5f, cy = (b0.y + b1.y) * .5f; if (logo.ok) l->AddImage(logo.tex, {cx - is * .5f, cy - is * .5f}, {cx + is * .5f, cy + is * .5f}, logo.uv0, logo.uv1, dimc);
      ImGui::PushFont(ui::fontBold); l->AddText({p.x + 12 * s, p.y + 104 * s}, pi.ok ? ui::col::text : ui::col::textDim, pi.name.c_str()); ImGui::PopFont();
      std::string sub = pi.ok ? ("Изменён " + ago(pi.mtime)) : std::string("папка не найдена"); l->AddText({p.x + 12 * s, p.y + 126 * s}, ui::col::textDim, sub.c_str());
      ImVec2 cp{p.x + 12 * s, p.y + 154 * s};
      if (pi.ok) { chip(l, cp, "PackedScene", std::to_string(pi.scenes), IM_COL32(120, 200, 255, 255)); chip(l, cp, "Script", std::to_string(pi.scripts), IM_COL32(180, 150, 255, 255)); chip(l, cp, "File", human(pi.bytes), IM_COL32(160, 170, 190, 255)); }
    } else {
      float is = 56 * s; if (logo.ok) l->AddImage(logo.tex, {p.x + 16 * s, p.y + (cardH - is) * .5f}, {p.x + 16 * s + is, p.y + (cardH + is) * .5f}, logo.uv0, logo.uv1, dimc);
      ImGui::PushFont(ui::fontBold); l->AddText({p.x + 86 * s, p.y + 10 * s}, pi.ok ? ui::col::text : ui::col::textDim, pi.name.c_str()); ImGui::PopFont();
      l->AddText({p.x + 86 * s, p.y + 33 * s}, ui::col::textDim, pi.ok ? d.c_str() : (d + "   (папка не найдена)").c_str());
      ImVec2 cp{p.x + 86 * s, p.y + 60 * s};
      if (pi.ok) {
        chip(l, cp, "PackedScene", std::to_string(pi.scenes) + " сцен", IM_COL32(120, 200, 255, 255));
        chip(l, cp, "Script", std::to_string(pi.scripts) + " скриптов", IM_COL32(180, 150, 255, 255));
        if (pi.images) chip(l, cp, "ImageTexture", std::to_string(pi.images) + " текстур", IM_COL32(120, 230, 170, 255));
        if (pi.models) chip(l, cp, "Mesh", std::to_string(pi.models) + " моделей", IM_COL32(250, 190, 110, 255));
        if (pi.sounds) chip(l, cp, "AudioStreamPlayer", std::to_string(pi.sounds) + " звуков", IM_COL32(250, 140, 170, 255));
        chip(l, cp, "File", human(pi.bytes), IM_COL32(160, 170, 190, 255));
        std::string t = ago(pi.mtime); ImVec2 ts = ImGui::CalcTextSize(t.c_str()); l->AddText({q.x - ts.x - 44 * s, p.y + 12 * s}, ui::col::textDim, t.c_str());
      }
    }
    // звёздочка
    { ImVec2 sp = s_grid ? ImVec2{q.x - 34 * s, p.y + 14 * s} : ImVec2{q.x - 32 * s, p.y + 10 * s}; ui::Icon st = ui::icon("Favorites");
      bool sh = ImGui::IsMouseHoveringRect(sp, {sp.x + 20 * s, sp.y + 20 * s});
      if (st.ok && (fav || hov)) l->AddImage(st.tex, sp, {sp.x + 20 * s, sp.y + 20 * s}, st.uv0, st.uv1, fav ? IM_COL32(255, 210, 90, 255) : sh ? IM_COL32(255, 255, 255, 220) : IM_COL32(255, 255, 255, 90));
      if (sh && ImGui::IsMouseClicked(0) && ImGui::IsWindowHovered()) toggleFav(d); }
    ImGui::PopID(); k++;
    if (!s_grid) ImGui::Dummy({0, 2 * s});
  }
  if (s_list.empty() || order.empty()) {
    ImGui::Dummy({0, 70 * s}); ui::Icon ic = ui::icon("LogoBig"); float is = 96 * s;
    if (ic.ok) { ImGui::SetCursorPosX((ImGui::GetWindowWidth() - is) * .5f); ImGui::Image(ic.tex, {is, is}, ic.uv0, ic.uv1, {1, 1, 1, .35f}); }
    const char* m = s_list.empty() ? "Проектов пока нет. Создайте первый." : "Ничего не найдено по фильтру.";
    ImGui::SetCursorPosX((ImGui::GetWindowWidth() - ImGui::CalcTextSize(m).x) * .5f); ImGui::TextDisabled("%s", m);
    if (s_list.empty()) { float bw = 300 * s; ImGui::SetCursorPosX((ImGui::GetWindowWidth() - bw) * .5f); ImGui::Spacing();
      if (ImGui::Button("Создать проект", {bw, 36 * s})) { s_create = true; s_cTmpl = 1; s_cName = i18n::tr("Новая игра"); s_cErr.clear(); } }
  }
  ImGui::EndChild(); ImGui::EndChild();
  // подробности
  ImGui::SameLine(0, 12 * s);
  ImGui::PushStyleColor(ImGuiCol_ChildBg, ui::v4(IM_COL32(14, 21, 33, 255)));
  ImGui::BeginChild("details", {detW, 0}, ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding); ImGui::PopStyleColor();
  bool has = s_sel >= 0 && s_sel < (int)s_list.size();
  if (!has) {
    ImGui::Dummy({0, 30 * s}); ImGui::TextDisabled("Выберите проект в списке,"); ImGui::TextDisabled("чтобы увидеть подробности.");
    ImGui::Dummy({0, 20 * s}); ImGui::Separator(); ImGui::Spacing();
    ImGui::TextDisabled("Всего проектов: %d", (int)s_list.size()); ImGui::TextDisabled("Избранных: %d", (int)s_fav.size());
  } else {
    const std::string& d = s_list[s_sel]; const ProjInfo& pi = info(d); ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos(); float w = ImGui::GetContentRegionAvail().x, bh = 120 * s;
    dl->AddRectFilledMultiColor(p, {p.x + w, p.y + bh}, IM_COL32(20, 44, 76, 255), IM_COL32(50, 32, 92, 255), IM_COL32(30, 22, 56, 255), IM_COL32(14, 30, 52, 255));
    ui::Icon logo = ui::icon("LogoBig"); float is = 84 * s; if (logo.ok) dl->AddImage(logo.tex, {p.x + (w - is) * .5f, p.y + (bh - is) * .5f}, {p.x + (w + is) * .5f, p.y + (bh + is) * .5f}, logo.uv0, logo.uv1);
    ImGui::Dummy({w, bh}); ImGui::Spacing();
    ImGui::PushFont(ui::fontTitle); ImGui::TextWrapped("%s", pi.name.c_str()); ImGui::PopFont();
    if (!pi.desc.empty()) ImGui::TextWrapped("%s", pi.desc.c_str()); else ImGui::TextDisabled("Без описания");
    ImGui::Spacing();
    float bw2 = (w - 8 * s) * .5f;
    if (iconBtn("Edit", "Редактировать", {bw2, 34 * s}, pi.ok, IM_COL32(30, 110, 150, 255))) open(d, false); ImGui::SameLine(0, 8 * s);
    if (iconBtn("Play", "Запустить", {bw2, 34 * s}, pi.ok, IM_COL32(40, 120, 80, 255))) open(d, true);
    if (iconBtn("Folder", "Папка", {bw2, 30 * s}, pi.ok)) ed::openFolderExternally(d); ImGui::SameLine(0, 8 * s);
    if (iconBtn("Favorites", isFav(d) ? "Не избранный" : "В избранное", {bw2, 30 * s})) toggleFav(d);
    ImGui::Spacing(); ImGui::SeparatorText("Сведения");
    if (ImGui::BeginTable("inf", 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg)) {
      auto row = [](const char* k, const std::string& v) { ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::TextDisabled("%s", k); ImGui::TableNextColumn(); ImGui::TextWrapped("%s", v.c_str()); };
      row("Путь", d); row("Главная сцена", pi.mainScene.empty() ? "не задана" : pi.mainScene);
      row("Окно игры", std::to_string(pi.w) + " × " + std::to_string(pi.h)); row("Изменён", ago(pi.mtime));
      row("Файлов", std::to_string(pi.files)); row("Размер", human(pi.bytes));
      row("Действия ввода", std::to_string(pi.actions)); row("Автозагрузка", std::to_string(pi.autoload));
      ImGui::EndTable();
    }
    ImGui::SeparatorText("Содержимое");
    struct B { const char* icon; const char* n; int v; ImU32 c; } bars[] = {{"PackedScene", "Сцены", pi.scenes, IM_COL32(120, 200, 255, 255)}, {"Script", "Скрипты Lua", pi.scripts, IM_COL32(180, 150, 255, 255)},
      {"ImageTexture", "Текстуры", pi.images, IM_COL32(120, 230, 170, 255)}, {"Mesh", "Модели", pi.models, IM_COL32(250, 190, 110, 255)}, {"AudioStreamPlayer", "Звуки", pi.sounds, IM_COL32(250, 140, 170, 255)}};
    int mx = 1; for (auto& b : bars) mx = std::max(mx, b.v);
    for (auto& b : bars) {
      ImVec2 c = ImGui::GetCursorScreenPos(); ui::Icon ic = ui::icon(b.icon); if (ic.ok) dl->AddImage(ic.tex, {c.x, c.y + 1 * s}, {c.x + 16 * s, c.y + 17 * s}, ic.uv0, ic.uv1);
      dl->AddText({c.x + 22 * s, c.y}, ui::col::text, b.n); float bx = c.x + 120 * s, bw = w - 160 * s;
      dl->AddRectFilled({bx, c.y + 5 * s}, {bx + bw, c.y + 13 * s}, IM_COL32(30, 40, 58, 255), 4 * s);
      if (b.v) dl->AddRectFilled({bx, c.y + 5 * s}, {bx + bw * b.v / mx, c.y + 13 * s}, b.c, 4 * s);
      std::string v = std::to_string(b.v); dl->AddText({bx + bw + 8 * s, c.y}, ui::col::textDim, v.c_str()); ImGui::Dummy({w, 20 * s});
    }
    ImGui::Spacing(); if (ImGui::Button("Убрать из списка", {-1, 0})) { s_list.erase(s_list.begin() + s_sel); saveList(); s_sel = -1; }
  }
  ImGui::EndChild();
}

// ---- страница «Шаблоны» ----
static void pageTemplates(float s) {
  sectionTitle("Шаблоны проектов", "Начните с нуля или с базовой 3D-сцены.");
  struct T { int id; const char* icon; const char* name; const char* desc; const char* items[6]; } ts[] = {
    {0, "New", "Пустой проект", "Только настройки проекта и действия ввода по умолчанию. Для тех, кто хочет собрать всё сам.", {"project.quanta", "действия WASD / Пробел / геймпад", "папка .quanta", nullptr}},
    {1, "Environment", "Базовый 3D", "Главная сцена с небом, солнцем, полом и камерой — сразу открывается в редакторе.",
     {"main.tscn — главная сцена", "WorldEnvironment: небо и окружение", "DirectionalLight3D — солнце", "StaticBody3D — пол с формой", "Camera3D", nullptr}},
  };
  float W = ImGui::GetContentRegionAvail().x; float cw = std::min(460 * s, (W - 16 * s) * .5f), ch = 300 * s;
  for (int i = 0; i < 2; i++) {
    T& t = ts[i]; if (i) ImGui::SameLine(0, 16 * s); ImGui::PushID(i);
    ImVec2 p = ImGui::GetCursorScreenPos(); ImDrawList* l = ImGui::GetWindowDrawList();
    l->AddRectFilled(p, {p.x + cw, p.y + ch}, IM_COL32(18, 26, 40, 255), 10 * s); l->AddRect(p, {p.x + cw, p.y + ch}, IM_COL32(44, 62, 92, 255), 10 * s);
    l->AddRectFilledMultiColor({p.x + 1, p.y + 1}, {p.x + cw - 1, p.y + 90 * s}, i ? IM_COL32(30, 60, 100, 255) : IM_COL32(26, 36, 54, 255), i ? IM_COL32(70, 44, 120, 255) : IM_COL32(34, 40, 62, 255), IM_COL32(24, 30, 50, 255), IM_COL32(18, 28, 46, 255));
    ui::Icon ic = ui::icon(t.icon, true); if (ic.ok) l->AddImage(ic.tex, {p.x + 20 * s, p.y + 25 * s}, {p.x + 60 * s, p.y + 65 * s}, ic.uv0, ic.uv1);
    ImGui::PushFont(ui::fontTitle); l->AddText({p.x + 76 * s, p.y + 22 * s}, ui::col::text, t.name); ImGui::PopFont();
    l->AddText({p.x + 76 * s, p.y + 52 * s}, ui::col::accent, i ? "рекомендуется" : "минимальный");
    ImGui::SetCursorScreenPos({p.x + 20 * s, p.y + 104 * s}); ImGui::BeginGroup(); ImGui::PushTextWrapPos(p.x - ImGui::GetWindowPos().x + ImGui::GetScrollX() + cw - 20 * s);
    ImGui::TextWrapped("%s", t.desc); ImGui::Spacing();
    for (int j = 0; j < 6 && t.items[j]; j++) { ImGui::TextColored(ui::v4(ui::col::accent), "✓"); ImGui::SameLine(); ImGui::TextDisabled("%s", t.items[j]); }
    ImGui::PopTextWrapPos(); ImGui::EndGroup();
    ImGui::SetCursorScreenPos({p.x + 20 * s, p.y + ch - 50 * s});
    if (iconBtn("Add", "Создать по шаблону", {cw - 40 * s, 34 * s}, true, IM_COL32(30, 110, 150, 255))) { s_create = true; s_cTmpl = t.id; s_cName = i18n::tr("Новая игра"); s_cErr.clear(); }
    ImGui::SetCursorScreenPos({p.x + cw, p.y}); ImGui::Dummy({0, ch}); ImGui::PopID();
  }
}

// ---- страница «Возможности» ----
static void pageFeatures(float s) {
  sectionTitle("Возможности движка", "Что умеет Quanta Engine «из коробки».");
  struct F { const char* icon; const char* name; const char* text; } fs_[] = {
    {"SnapSurface", "Вьюпорт, где всё берётся мышью", "Схватите объект и тащите — он ляжет на поверхность под курсором. Подсветка под курсором, рамка выделения, меню по правому щелчку, стрелки для точного сдвига."},
    {"PrimRock", "Кластерная геометрия", "Сетки из миллионов треугольников: кластеры по 128, иерархия упрощений, детализация по ошибке в пикселях, закрытые кластеры отбрасывает видеокарта. «Скала» и крупные модели glTF."},
    {"Humanoid3D", "Персонажи с анимацией", "Скелетная анимация на видеокарте, клипы из glTF. «Человек» — готовый манекен: стоит, идёт, бежит, прыгает, машет рукой, танцует; поза — по скорости."},
    {"Grass3D", "Трава и леса", "Поля травы с цветами, редеют вдали; деревья и целые леса (лиственные, ели, берёзы) с упрощёнными вариантами вдали; всё качается на ветру."},
    {"Environment", "Объёмный непрямой свет", "Воксели вокруг камеры (4 уровня) и трассировка конусами: цветные отсветы, свет солнца и ламп с отскоками, тонкие стены не пропускают свет."},
    {"DirectionalLight3D", "Виртуальные тени", "Тени солнца из страниц: точные и вблизи, и вдали; рисуются только страницы, нужные кадру, и только когда над ними что-то изменилось."},
    {"PrimCube", "Быстрый старт", "При открытии проекта сразу открывается главная сцена. Кнопка «+ Создать» — 129 частей: фигуры, физика, кирпичи и конструкции, свет, движение, интерфейс, эффекты."},
    {"Interact", "Взаимодействие в игре", "Игрок от первого лица берёт, кладёт и бросает физические предметы; у объектов со скриптом вызывается _interact(игрок)."},
    {"Environment", "Рендер Vulkan 1.3", "Bindless-ресурсы, отложенное освещение, каскадные тени, SSAO, SSR, свечение, TAA, тональная компрессия AgX/ACES, автоэкспозиция, туман."},
    {"DirectionalLight3D", "Лучи света и тени ламп", "Объёмный туман на фрокселях: лучи солнца и ламп с тенями. Тени от ламп и прожекторов, контактные тени, «сочный» AgX. Кнопка «Витрина графики» покажет всё сразу."},
    {"ProceduralSky", "Облака и непрямой свет", "Объёмные облака плывут по ветру, отбрасывают тени и отражаются. Непрямой свет (SSGI) даёт цветные отсветы. Глубина резкости и размытие движения."},
    {"Timer", "Быстрый рендер", "Отсечение закрытых объектов (Hi-Z), инстансинг, кэш теней, кластерный свет, LOD, масштаб рендера с временным апскейлом, пресеты качества от «Низкого» до «Ультра»."},
    {"PrimCube", "Стекло и вода", "Прозрачные материалы с преломлением, отражениями неба и туманом. Вода с бегущей рябью и потемнением на глубине."},
    {"StatusWarning", "Проверка сцены", "Находит ошибки до запуска: формы без тела, пропавшие файлы, ошибки в скриптах, нулевой масштаб, разорванные сигналы."},
    {"ProceduralSky", "Процедурное небо", "Небо, солнце и окружение без текстур: цвета зенита, горизонта и земли, туман только у горизонта."},
    {"MeshInstance3D", "Процедурные фигуры", "Куб, сфера, капсула, цилиндр, призма, плоскость, квад. Импорт своих моделей (.glb, .fbx, .obj, .dae, .blend и ещё ~60 форматов) и текстур."},
    {"RigidBody3D", "Физика", "Твёрдые тела с вращением, трением и качением; стены из кирпичей, домино, ящики. StaticBody3D, CharacterBody3D, Area3D, RayCast3D, move_and_slide."},
    {"Script", "Скрипты Lua 5.4", "_ready/_process/_physics_process/_input, сигналы, группы, таймеры, Tween, автозагрузка, встроенный редактор кода."},
    {"AudioStreamPlayer3D", "Звук", "AudioStreamPlayer и 3D-звук с затуханием по расстоянию, громкость в дБ, высота, цикл; wav/mp3/flac."},
    {"GPUParticles3D", "Частицы", "На видеокарте: сотни тысяч частиц почти без нагрузки на процессор; мягкие спрайты с объёмным светом, сферы и кубы, вихри, отскок от пола; готовые эффекты — огонь, дым, искры, взрыв, магия, снег, дождь."},
    {"Control", "Интерфейс игры", "Label, Button, ColorRect, ProgressBar, TextureRect; якоря и растяжение, шрифты, модуляция."},
    {"AnimationPlayer", "Твины", "Tween: свойства, интервалы, вызовы, параллель, циклы; плавность sine/back/elastic/bounce."},
    {"Debug", "Отладка", "Удалённое дерево объектов во время игры, Lua-консоль, профайлер (скрипты/физика/рендер), режимы отображения буферов."},
    {"PackedScene", "Сцены и экземпляры", "Сцены в текстовом формате, вложенные экземпляры, наследование, отмена/повтор действий, история."},
    {"Save", "Экспорт", "Сборка игры в один исполняемый файл со встроенным паком ресурсов."},
  };
  float W = ImGui::GetContentRegionAvail().x; int cols = std::max(1, (int)(W / (330 * s))); float cw = (W - (cols - 1) * 12 * s) / cols, ch = 118 * s;
  int i = 0;
  for (auto& f : fs_) {
    if (i % cols) ImGui::SameLine(0, 12 * s); ImVec2 p = ImGui::GetCursorScreenPos(); ImDrawList* l = ImGui::GetWindowDrawList();
    bool hov = ImGui::IsMouseHoveringRect(p, {p.x + cw, p.y + ch});
    l->AddRectFilled(p, {p.x + cw, p.y + ch}, hov ? IM_COL32(24, 36, 56, 255) : IM_COL32(18, 26, 40, 255), 8 * s); l->AddRect(p, {p.x + cw, p.y + ch}, hov ? ui::col::accent : IM_COL32(40, 56, 82, 255), 8 * s);
    l->AddCircleFilled({p.x + 30 * s, p.y + 30 * s}, 18 * s, IM_COL32(40, 60, 100, 255));
    ui::Icon ic = ui::icon(f.icon); if (ic.ok) l->AddImage(ic.tex, {p.x + 21 * s, p.y + 21 * s}, {p.x + 39 * s, p.y + 39 * s}, ic.uv0, ic.uv1);
    ImGui::PushFont(ui::fontBold); l->AddText({p.x + 58 * s, p.y + 20 * s}, ui::col::text, f.name); ImGui::PopFont();
    ImGui::SetCursorScreenPos({p.x + 14 * s, p.y + 54 * s}); ImGui::PushTextWrapPos(p.x - ImGui::GetWindowPos().x + cw - 12 * s); ImGui::TextDisabled("%s", f.text); ImGui::PopTextWrapPos();
    ImGui::SetCursorScreenPos({p.x + cw, p.y}); ImGui::Dummy({0, ch}); if ((i + 1) % cols == 0) ImGui::Dummy({0, 4 * s}); i++;
  }
}

// ---- страница «Клавиши» ----
static void pageKeys(float s) {
  sectionTitle("Горячие клавиши редактора", "Командная палитра Ctrl+Shift+P находит любую команду по имени.");
  const char* keys[][2] = {
    {"Ctrl+Shift+P", "Командная палитра"}, {"Ctrl+N / Ctrl+O", "Новая / открыть сцену"}, {"Ctrl+S / Ctrl+Shift+S", "Сохранить / сохранить как"}, {"Ctrl+Shift+Alt+S", "Сохранить всё"},
    {"Ctrl+Shift+O", "Быстрое открытие файла"}, {"Ctrl+Z / Ctrl+Y", "Отменить / повторить"}, {"Ctrl+C / Ctrl+X / Ctrl+V", "Копировать / вырезать / вставить объекты"}, {"Ctrl+D", "Дублировать объект"},
    {"F5", "Запустить проект"}, {"F6", "Запустить текущую сцену"}, {"F7", "Пауза"}, {"F8", "Остановить"},
    {"Q / W / E / R", "Выбор / перемещение / поворот / масштаб"}, {"T / Y", "Локальные оси / привязка к сетке"}, {"F", "Показать выбранное во вьюпорте"},
    {"ПКМ + WASD, Q/E", "Полёт камеры во вьюпорте"}, {"Ctrl+Shift+F", "Поиск в файлах"}, {"Ctrl+`", "Lua-консоль"}, {"F1", "Справка по API"},
    {"ЛКМ по объекту и тянуть", "Перетащить по поверхностям (Shift — по вертикали)"}, {"ПКМ (щелчок)", "Меню вьюпорта: создать здесь, дублировать, удалить…"},
    {"Стрелки, PageUp / PageDown", "Сдвинуть выделенное (Shift — ×10)"}, {"End / Esc", "Положить на поверхность / снять выделение"},
    {"Ctrl+F1…F4", "Рабочие области 2D / 3D / Код / Игра"}, {"Shift+F11", "Полный экран"}, {"Ctrl+Q", "Выход"},
  };
  if (ImGui::BeginTable("keys", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingFixedFit, {std::min(ImGui::GetContentRegionAvail().x, 720 * s), 0})) {
    ImGui::TableSetupColumn("Клавиши", ImGuiTableColumnFlags_WidthFixed, 260 * s); ImGui::TableSetupColumn("Действие", ImGuiTableColumnFlags_WidthStretch);
    for (auto& k : keys) { ImGui::TableNextRow(0, 26 * s); ImGui::TableNextColumn(); ImGui::PushFont(ui::fontMono); ImGui::TextColored(ui::v4(ui::col::accent), "%s", k[0]); ImGui::PopFont(); ImGui::TableNextColumn(); ImGui::TextUnformatted(k[1]); }
    ImGui::EndTable();
  }
}

// ---- страница «О движке» ----
static void pageAbout(float s) {
  ImGui::Spacing(); ui::Icon ic = ui::icon("LogoFull"); float lw = 300 * s;
  if (ic.ok) { ImGui::SetCursorPosX((ImGui::GetWindowWidth() - lw) * .5f); ImGui::Image(ic.tex, {lw, lw * ic.h / std::max(ic.w, 1.f)}, ic.uv0, ic.uv1); }
  ImGui::Spacing();
  auto center = [&](const char* t, bool dim) { ImGui::SetCursorPosX((ImGui::GetWindowWidth() - ImGui::CalcTextSize(t).x) * .5f); if (dim) ImGui::TextDisabled("%s", t); else ImGui::TextUnformatted(t); };
  center("Quanta Engine — 3D-движок и редактор с объектами, сценами и скриптами на Lua.", false);
  std::string r = "Видеокарта: " + gpu::deviceName + "  •  Vulkan 1.3"; center(r.c_str(), true);
  center("Без встроенных моделей и текстур: процедурные фигуры и небо. Свои модели (.glb, .fbx, .obj…) и картинки — перетаскиванием.", true);
  ImGui::Dummy({0, 16 * s});
  float tw = std::min(620 * s, ImGui::GetContentRegionAvail().x); ImGui::SetCursorPosX((ImGui::GetWindowWidth() - tw) * .5f);
  if (ImGui::BeginTable("lib", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH, {tw, 0})) {
    ImGui::TableSetupColumn("Библиотека"); ImGui::TableSetupColumn("Назначение"); ImGui::TableHeadersRow();
    const char* libs[][2] = {{"Vulkan 1.3 (свой bindless-бэкенд)", "графика"}, {"Lua 5.4", "скрипты"}, {"Dear ImGui (docking), ImGuizmo", "интерфейс редактора, гизмо"}, {"ImGuiColorTextEdit", "редактор кода"}, {"portable-file-dialogs", "системные диалоги"}, {"miniaudio", "звук"}, {"cgltf, stb_image", "импорт моделей и картинок"}, {"GLFW", "окно и ввод"}, {"Noto Sans, JetBrains Mono", "шрифты (OFL)"}};
    for (auto& l : libs) { ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::TextUnformatted(l[0]); ImGui::TableNextColumn(); ImGui::TextDisabled("%s", l[1]); }
    ImGui::EndTable();
  }
}

void frame(float dt) {
  (void)dt; load(); loadFav(); float s = ui::scale();
  { static bool once = false; if (!once) { once = true; if (const char* e = getenv("QUANTA_PM_TAB")) s_tab = e; if (getenv("QUANTA_PM_GRID")) s_grid = true; if (getenv("QUANTA_PM_SEL")) s_sel = 0; } }
  if (s_cParent.empty()) s_cParent = fs::join(fs::home(), "Quanta Projects");
  ImGuiViewport* vp = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(vp->WorkPos); ImGui::SetNextWindowSize(vp->WorkSize);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0}); ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0);
  ImGui::PushStyleColor(ImGuiCol_WindowBg, ui::v4(ui::col::dark2));
  ImGui::Begin("##pm", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoDocking);
  ImGui::PopStyleColor(); ImGui::PopStyleVar(2);
  ImDrawList* dl = ImGui::GetWindowDrawList(); ImVec2 W = ImGui::GetWindowSize(), P = ImGui::GetWindowPos();
  // шапка
  float headH = 76 * s, navW = 210 * s, footH = 28 * s;
  dl->AddRectFilledMultiColor(P, {P.x + W.x, P.y + headH}, IM_COL32(16, 26, 44, 255), IM_COL32(32, 22, 60, 255), IM_COL32(32, 22, 60, 255), IM_COL32(16, 26, 44, 255));
  dl->AddRectFilledMultiColor({P.x, P.y + headH - 2 * s}, {P.x + W.x, P.y + headH}, ui::col::accent, ui::col::accent2, ui::col::accent2, ui::col::accent);
  { ui::Icon ic = ui::icon("LogoBig"); float is = 56 * s; if (ic.ok) dl->AddImage(ic.tex, {P.x + 20 * s, P.y + (headH - is) * .5f}, {P.x + 20 * s + is, P.y + (headH + is) * .5f}, ic.uv0, ic.uv1);
    ImGui::PushFont(ui::fontTitle); dl->AddText({P.x + 88 * s, P.y + 14 * s}, IM_COL32(240, 244, 250, 255), "QUANTA"); float tw = ImGui::CalcTextSize("QUANTA ").x; ImGui::PopFont();
    dl->AddText({P.x + 88 * s + tw, P.y + 24 * s}, IM_COL32(150, 190, 240, 255), "ENGINE"); dl->AddText({P.x + 88 * s, P.y + 46 * s}, IM_COL32(150, 156, 170, 255), "Менеджер проектов"); }
  // правая часть шапки: значок рендера и счётчики
  { std::string g = "Vulkan 1.3  •  " + gpu::deviceName; ImVec2 ts = ImGui::CalcTextSize(g.c_str()); float x = P.x + W.x - ts.x - 40 * s, y = P.y + (headH - 26 * s) * .5f;
    dl->AddRectFilled({x - 12 * s, y}, {x + ts.x + 12 * s, y + 26 * s}, IM_COL32(20, 34, 56, 255), 13 * s); dl->AddRect({x - 12 * s, y}, {x + ts.x + 12 * s, y + 26 * s}, IM_COL32(54, 214, 245, 120), 13 * s);
    dl->AddText({x, y + (26 * s - ts.y) * .5f}, IM_COL32(170, 220, 245, 255), g.c_str());
    // язык интерфейса — виден с первого экрана
    float cw = 150 * s; ImGui::SetCursorScreenPos({x - 24 * s - cw, y + (26 * s - ImGui::GetFrameHeight()) * .5f});
    { ui::Icon ic = ui::icon("Globe"); if (!ic.ok) ic = ui::icon("Info"); float is = 16 * s; ImVec2 cp = ImGui::GetCursorScreenPos();
      if (ic.ok) dl->AddImage(ic.tex, {cp.x - is - 6 * s, cp.y + (ImGui::GetFrameHeight() - is) * .5f}, {cp.x - 6 * s, cp.y + (ImGui::GetFrameHeight() + is) * .5f}, ic.uv0, ic.uv1); }
    i18n::languageCombo("##lang", cw); }
  // левая навигация
  dl->AddRectFilled({P.x, P.y + headH}, {P.x + navW, P.y + W.y - footH}, IM_COL32(12, 18, 28, 255));
  dl->AddLine({P.x + navW, P.y + headH}, {P.x + navW, P.y + W.y - footH}, IM_COL32(38, 54, 78, 255));
  ImGui::SetCursorPos({10 * s, headH + 14 * s});
  ImGui::BeginGroup();
  struct N { const char* id; const char* icon; const char* name; } nav[] = {{"proj", "FileList", "Проекты"}, {"tmpl", "New", "Шаблоны"}, {"feat", "Tools", "Возможности"}, {"keys", "Keyboard", "Горячие клавиши"}, {"about", "Info", "О движке"}};
  for (auto& n : nav) {
    bool on = s_tab == n.id; ImVec2 p = ImGui::GetCursorScreenPos(); ImVec2 sz{navW - 20 * s, 38 * s};
    if (ImGui::InvisibleButton(n.id, sz)) s_tab = n.id; bool hov = ImGui::IsItemHovered();
    if (on || hov) dl->AddRectFilled(p, {p.x + sz.x, p.y + sz.y}, on ? IM_COL32(28, 46, 74, 255) : IM_COL32(22, 32, 48, 255), 7 * s);
    if (on) dl->AddRectFilledMultiColor({p.x, p.y + 6 * s}, {p.x + 3 * s, p.y + sz.y - 6 * s}, ui::col::accent, ui::col::accent, ui::col::accent2, ui::col::accent2);
    ui::Icon ic = ui::icon(n.icon); if (ic.ok) dl->AddImage(ic.tex, {p.x + 14 * s, p.y + 11 * s}, {p.x + 30 * s, p.y + 27 * s}, ic.uv0, ic.uv1, on ? 0xFFFFFFFF : 0xB0FFFFFF);
    dl->AddText({p.x + 42 * s, p.y + (sz.y - ImGui::GetFontSize()) * .5f}, on ? ui::col::text : ui::col::textDim, n.name);
    if (!strcmp(n.id, "proj")) { std::string c = std::to_string(s_list.size()); ImVec2 ts = ImGui::CalcTextSize(c.c_str()); float cx = p.x + sz.x - 14 * s - ts.x;
      dl->AddRectFilled({cx - 7 * s, p.y + 10 * s}, {cx + ts.x + 7 * s, p.y + 28 * s}, IM_COL32(40, 60, 100, 255), 9 * s); dl->AddText({cx, p.y + (sz.y - ts.y) * .5f}, ui::col::text, c.c_str()); }
    ImGui::Dummy({0, 2 * s});
  }
  ImGui::EndGroup();
  // быстрые действия внизу навигации
  ImGui::SetCursorPos({10 * s, W.y - footH - 96 * s});
  if (iconBtn("Add", "Новый проект", {navW - 20 * s, 36 * s}, true, IM_COL32(30, 110, 150, 255))) { s_create = true; s_cTmpl = 0; s_cName = i18n::tr("Новая игра"); s_cErr.clear(); }
  ImGui::SetCursorPosX(10 * s); if (iconBtn("Folder", "Папка проектов", {navW - 20 * s, 32 * s})) { fs::mkdirs(s_cParent); ed::openFolderExternally(s_cParent); }
  // содержимое
  ImGui::SetCursorPos({navW + 1, headH});
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {16 * s, 14 * s});
  ImGui::BeginChild("body", {W.x - navW - 1, W.y - headH - footH}, ImGuiChildFlags_AlwaysUseWindowPadding, 0);
  ImGui::PopStyleVar();
  if (s_tab == "proj") pageProjects(s); else if (s_tab == "tmpl") pageTemplates(s); else if (s_tab == "feat") pageFeatures(s); else if (s_tab == "keys") pageKeys(s); else pageAbout(s);
  ImGui::EndChild();
  // строка состояния
  { float y = P.y + W.y - footH; dl->AddRectFilled({P.x, y}, {P.x + W.x, P.y + W.y}, IM_COL32(10, 15, 24, 255)); dl->AddLine({P.x, y}, {P.x + W.x, y}, IM_COL32(38, 54, 78, 255));
    std::string t = "Проектов: " + std::to_string(s_list.size()) + "    Избранных: " + std::to_string(s_fav.size()) + "    Папка по умолчанию: " + s_cParent;
    dl->AddText({P.x + 14 * s, y + (footH - ImGui::GetFontSize()) * .5f}, ui::col::textDim, t.c_str());
    const char* h = "Двойной щелчок — открыть  •  ПКМ — меню проекта"; ImVec2 hs = ImGui::CalcTextSize(h); dl->AddText({P.x + W.x - hs.x - 14 * s, y + (footH - hs.y) * .5f}, ui::col::textDim, h); }
  // создание проекта
  if (s_create) { ImGui::OpenPopup("###newproj"); s_create = false; }
  ImGui::SetNextWindowSize({660 * s, 0}); ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Appearing, {.5f, .5f});
  if (ImGui::BeginPopupModal("Создать новый проект###newproj", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
    ImGui::TextDisabled("Название проекта:"); ImGui::SetNextItemWidth(620 * s); ImGui::InputText("##n", &s_cName);
    ImGui::TextDisabled("Папка, в которой будет создан проект:"); ImGui::SetNextItemWidth(520 * s); ImGui::InputText("##p", &s_cParent); ImGui::SameLine();
    if (ImGui::Button("Обзор…", {94 * s, 0})) { auto r = pfd::select_folder("Папка проектов", s_cParent).result(); if (!r.empty()) s_cParent = fs::normalize(r); }
    ImGui::Checkbox("Создать отдельную папку с названием проекта", &s_cMkdir);
    std::string target = s_cMkdir ? fs::join(s_cParent, s_cName) : s_cParent;
    ImGui::TextDisabled("Проект будет в: %s", target.c_str());
    ImGui::Spacing(); ImGui::SeparatorText("Шаблон");
    ImGui::RadioButton("Пустой проект", &s_cTmpl, 0); ImGui::SameLine(220 * s); ImGui::TextDisabled("только настройки — начните с нуля");
    ImGui::RadioButton("Базовый 3D", &s_cTmpl, 1); ImGui::SameLine(220 * s); ImGui::TextDisabled("главная сцена: небо, солнце, пол, камера");
    ImGui::SeparatorText("Рендер");
    static int rmode = 0; ImGui::RadioButton("Vulkan — полный (тени, SSAO, SSR, свечение)", &rmode, 0);
    ImGui::BeginDisabled(); ImGui::RadioButton("Мобильный (в разработке)", &rmode, 1); ImGui::EndDisabled();
    bool exists = fs::exists(fs::join(target, "project.quanta")); bool nonEmpty = fs::isDir(target) && !fs::list(target).empty();
    if (exists) ImGui::TextColored({1, .5f, .5f, 1}, "Здесь уже есть проект — используйте «Импорт».");
    else if (nonEmpty) ImGui::TextColored({1, .8f, .45f, 1}, "Папка не пуста — файлы проекта будут добавлены к ней.");
    if (!s_cErr.empty()) ImGui::TextColored({1, .5f, .5f, 1}, "%s", s_cErr.c_str());
    ImGui::Spacing(); float bw = 200 * s; ImGui::SetCursorPosX(ImGui::GetWindowWidth() - bw - 130 * s - 20 * s);
    ImGui::BeginDisabled(s_cName.empty() || exists);
    if (ImGui::Button("Создать и редактировать", {bw, 0})) { std::string err; if (createProject(target, s_cName, s_cTmpl, &err)) { ImGui::CloseCurrentPopup(); open(target, false); } else s_cErr = err; }
    ImGui::EndDisabled(); ImGui::SameLine(); if (ImGui::Button("Отмена", {120 * s, 0}) || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
  }
  ImGui::End();
}
}
