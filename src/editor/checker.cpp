// Проверка сцены: находит ошибки и узкие места до запуска игры (формы без тела, пропавшие файлы, ошибки в скриптах,
// нет света или камеры, лишние тени, нулевой масштаб, повторяющиеся имена, разорванные подключения сигналов).
#include "ed.h"
#include "../game/lua_api.h"
#include <map>
#include <set>
#include <cmath>

namespace ed {
struct Issue { int level; uint64_t node; std::string text, fix; };   // level: 0 ошибка, 1 предупреждение, 2 совет
static std::vector<Issue> s_issues; static double s_last = -100; static uint64_t s_ver = ~0ull; static int s_counts[3];

static uint64_t sceneVersion(Node* r) { uint64_t h = 1469598103934665603ull; if (r) r->walk([&](Node* n) { h = (h ^ (n->ver + n->id * 31 + n->script.size())) * 1099511628211ull; }); return h; }

std::vector<Issue> checkScene(Node* r) {
  std::vector<Issue> out; if (!r) return out;
  auto add = [&](int lv, Node* n, std::string t, std::string fix = {}) { out.push_back({lv, n ? n->id : 0, std::move(t), std::move(fix)}); };
  int cams = 0, curCams = 0, envs = 0, suns = 0, lights = 0, emissive = 0, spatial = 0, shadowLamps = 0, blend = 0, total = 0;
  std::map<std::string, std::pair<bool, int>> scriptCache;   // путь → (есть, строка ошибки)
  std::set<std::string> rockKinds; int bigRocks = 0;   // разные скалы — разные сетки в памяти
  r->walk([&](Node* n) {
    total++; if (n->fromInstance) return;
    const std::string& t = n->type;
    if (n->spatial()) spatial++;
    if (t == "Camera3D") { cams++; if (n->b("current")) curCams++; }
    if (t == "WorldEnvironment") envs++;
    if (t == "DirectionalLight3D") { suns++; lights++; if (n->f("light_energy") <= 0) add(2, n, "Солнце с нулевой энергией ничего не освещает", "Поставьте «Энергия» больше 0 или удалите"); }
    if (t == "OmniLight3D" || t == "SpotLight3D" || t == "RectLight3D") { lights++; if (n->b("shadow_enabled")) shadowLamps++;
      float rng = n->f(t == "OmniLight3D" ? "omni_range" : t == "SpotLight3D" ? "spot_range" : "area_range"); if (rng <= 0 || n->f("light_energy") <= 0) add(2, n, "Лампа не светит: нулевая дальность или энергия"); }
    if (t == "MeshInstance3D") {
      vec4 e = n->c("emission"); if ((e.x + e.y + e.z) > 0 && n->f("emission_energy") > 0) emissive++;
      if (n->i("transparency") == 2) blend++;
      if (n->i("mesh") == 9 && n->s("mesh_file").empty()) add(1, n, "Модель не выбрана: объект невидим", "Укажите «Файл модели» (.glb, .gltf, .fbx, .obj, .dae, .blend, .3ds, .stl и др.)");
      if (n->i("mesh") == 10) {   // скала: кластерная геометрия
        int dt = n->i("rock_detail"); vec3 sz = n->v3("size"); char k[160];
        snprintf(k, sizeof k, "%.3f %.3f %.3f %d %d %.3f", sz.x, sz.y, sz.z, dt, n->i("rock_seed"), n->f("rock_roughness")); rockKinds.insert(k);
        if (dt >= 8) bigRocks++;
        if (dt >= 9) add(2, n, "Скала с детализацией 9: около 5 млн треугольников и ~250 МБ видеопамяти на вариант, построение — секунды", "Для большинства камней хватает 7; 8–9 — для крупных скал, к которым камера подходит вплотную");
        if (n->i("transparency") == 2) add(2, n, "Прозрачная скала рисуется без кластеров — целиком, со всеми треугольниками", "Сделайте её непрозрачной или уменьшите «Детализацию»");
      }
    }
    if (t == "CPUParticles3D" && n->i("amount") > 20000)
      add(2, n, std::to_string(n->i("amount")) + " частиц: они считаются на процессоре, кадр заметно замедлится", "Замените на «Частицы» (GPUParticles3D): те же настройки, но считает видеокарта — сотни тысяч частиц почти бесплатны");
    if (t == "GPUParticles3D" && n->i("amount") > 1000000)
      add(1, n, std::to_string(n->i("amount") / 1000) + " тыс. частиц: " + std::to_string((long long)n->i("amount") * 36 / (1 << 20)) + " МБ памяти видеокарты, спрайты закрывают друг друга", "Обычно хватает 10–200 тысяч; для тумана лучше «Окружение» → объёмный туман");
    if (t == "Grass3D") {
      vec4 sz = n->c("size"); double area = n->i("shape") == 1 ? 3.14159 * .25 * sz.x * sz.y : (double)sz.x * sz.y, blades = area * n->f("density");
      if (blades > 2e7) add(2, n, "Поле травы на " + std::to_string((long long)(blades / 1e6)) + " млн травинок: вблизи рисуется всё поле до «Видна до»", "Уменьшите «Густоту» или «Видна до» — трава вдали всё равно редеет");
      if (n->b("cast_shadow") && blades > 2e6) add(2, n, "Тени у большой травы дороги: каждая травинка рисуется ещё и в карты теней", "Выключите «Отбрасывает тень» — мелкая трава почти не отбрасывает заметной тени");
    }
    if (t == "Tree3D" && n->i("count") > 1500 && n->b("cast_shadow"))
      add(2, n, "Лес из " + std::to_string(n->i("count")) + " деревьев с тенями: тени — заметная часть кадра", "Тени дальних деревьев берутся из упрощённых вариантов; если медленно — выключите тени у фоновых лесов");
    // файлы в свойствах (модели, текстуры, звуки)
    for (const PropDef* pd : classdb::props(t)) {
      if (pd->type != PT::File) continue; const std::string& f = n->s(pd->name);
      if (!f.empty() && !fs::exists(project::abs(f))) add(0, n, "Нет файла «" + f + "» (" + pd->label + ")", "Файл удалён или переименован — выберите его заново");
    }
    // скрипт
    if (!n->script.empty()) {
      auto it = scriptCache.find(n->script);
      if (it == scriptCache.end()) {
        std::string code; bool ok = fs::readText(project::abs(n->script), code); int line = 0; std::string msg;
        if (ok && !lapi::checkSyntax(code, n->script, &line, &msg)) { it = scriptCache.insert({n->script, {true, std::max(line, 1)}}).first; add(0, n, "Ошибка в скрипте " + n->script + ", строка " + std::to_string(std::max(line, 1)) + ": " + msg); }
        else it = scriptCache.insert({n->script, {ok, 0}}).first;
        if (!ok) add(0, n, "Нет файла скрипта «" + n->script + "»", "Создайте скрипт заново или уберите его у объекта");
      } else if (!it->second.first) add(0, n, "Нет файла скрипта «" + n->script + "»");
    }
    // физика: форма должна быть ребёнком тела, у тела — хотя бы одна форма
    if (t == "CollisionShape3D" && !(n->parent && n->parent->is("CollisionObject3D")))
      add(0, n, "Форма столкновения не действует: она должна лежать прямо внутри тела (StaticBody3D, RigidBody3D, CharacterBody3D, Area3D)", "Перетащите её внутрь тела");
    if (n->is("CollisionObject3D")) {
      bool has = false; for (auto& c : n->children) if (c->type == "CollisionShape3D") has = true;
      if (!has) add(1, n, "У тела нет формы столкновения — оно ни с чем не сталкивается", "Добавьте внутрь CollisionShape3D");
      if (t == "RigidBody3D") for (Node* p = n->parent; p; p = p->parent) if (p->type == "RigidBody3D") { add(1, n, "Физическое тело внутри другого физического тела ведёт себя непредсказуемо"); break; }
    }
    if (n->spatial()) {
      vec3 sc = n->v3("scale");
      if (std::fabs(sc.x) < 1e-6f || std::fabs(sc.y) < 1e-6f || std::fabs(sc.z) < 1e-6f) add(1, n, "Нулевой масштаб: объект невидим, а у тел ломается физика", "Задайте масштаб больше 0");
      else if (n->is("CollisionObject3D") || t == "CollisionShape3D") { if (sc.x < 0 || sc.y < 0 || sc.z < 0) add(1, n, "Отрицательный масштаб у физики даёт неверные столкновения"); }
    }
    // имена детей должны различаться (иначе пути вида «A/B» в скриптах неоднозначны)
    if (n->children.size() > 1) { std::set<std::string> seen; for (auto& c : n->children) if (!seen.insert(c->name).second) { add(1, c.get(), "Два объекта с именем «" + c->name + "» в одном родителе: поиск по пути найдёт только первый"); break; } }
    // подключения сигналов
    for (auto& cn : n->conns) if (!n->find(cn.to)) add(0, n, "Сигнал «" + cn.signal + "» подключён к несуществующему объекту «" + cn.to + "»", "Подключите заново на вкладке «События»");
  });
  if (spatial > 0) {
    if (lights == 0 && emissive == 0 && envs == 0) add(1, nullptr, "В 3D-сцене нет ни света, ни окружения — всё будет тёмным", "Добавьте «Солнце» и «Окружение (небо)» из меню «+»");
    else if (lights == 0 && emissive == 0) add(2, nullptr, "Нет источников света: видно только освещение от неба");
    if (envs == 0) add(2, nullptr, "Нет «Окружения»: фон серый, без неба и отражений", "Добавьте WorldEnvironment");
    if (envs > 1) add(1, nullptr, "Несколько «Окружений» — действует только первое");
    if (cams > 0 && curCams == 0) add(1, nullptr, "Ни одна камера не отмечена «Текущая» — в игре будет взята первая", "Включите «Текущая» у нужной камеры");
    if (curCams > 1) add(1, nullptr, "Несколько камер отмечены «Текущая» — в игре будет только одна");
    if (suns > 1) add(2, nullptr, "Несколько солнц: тени есть только у первого, остальные лишь светят");
  }
  if (shadowLamps > 4) add(2, nullptr, std::to_string(shadowLamps) + " ламп с тенями: одновременно тени есть у 4 ближайших к камере — остальные светят без теней");
  if (blend > 200) add(2, nullptr, std::to_string(blend) + " прозрачных объектов: каждый рисуется отдельно — это дорого", "Используйте «Отсечение по альфе», где можно");
  if (rockKinds.size() > 24) add(2, nullptr, std::to_string(rockKinds.size()) + " разных скал: каждая — своя сетка в видеопамяти (десятки МБ) и своё построение кластеров",
    "Скалы с одинаковыми «Размером», «Детализацией», «Вариантом» и «Неровностью» делят одну сетку: повторяйте несколько вариантов, а разнообразие давайте поворотом и масштабом");
  if (bigRocks > 12 && rockKinds.size() > 12) add(2, nullptr, std::to_string(bigRocks) + " скал с детализацией 8–9: много видеопамяти", "Вдали кластеры и так упрощают скалы — высокая детализация нужна лишь тем, к которым подходит камера");
  if (total > 20000) add(2, nullptr, std::to_string(total) + " объектов в сцене: сохранение и запуск станут медленными", "Разбейте уровень на подсцены");
  std::stable_sort(out.begin(), out.end(), [](const Issue& a, const Issue& b) { return a.level < b.level; });
  return out;
}

void checkerPanel() {
  float s = ui::scale(); Node* r = root();
  uint64_t v = sceneVersion(r);
  if (v != s_ver || S.time - s_last > 2) { s_issues = checkScene(r); s_ver = v; s_last = S.time; s_counts[0] = s_counts[1] = s_counts[2] = 0; for (auto& i : s_issues) s_counts[i.level]++; }
  if (!r) { ImGui::TextDisabled("Сцена пуста."); return; }
  if (s_issues.empty()) { ImGui::TextColored(ImVec4(.45f, .9f, .55f, 1), "Проблем не найдено"); ImGui::TextDisabled("Сцена проверяется автоматически при каждом изменении."); return; }
  ImGui::TextColored(ImVec4(1, .42f, .42f, 1), "Ошибок: %d", s_counts[0]); ImGui::SameLine(110 * s);
  ImGui::TextColored(ImVec4(1, .78f, .35f, 1), "Предупреждений: %d", s_counts[1]); ImGui::SameLine(290 * s);
  ImGui::TextColored(ImVec4(.55f, .8f, 1, 1), "Советов: %d", s_counts[2]);
  ImGui::Separator();
  static const ImVec4 col[3] = {{1, .42f, .42f, 1}, {1, .78f, .35f, 1}, {.55f, .8f, 1, 1}}; static const char* tag[3] = {"ошибка", "внимание", "совет"};
  if (ImGui::BeginTable("##chk", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp)) {
    ImGui::TableSetupColumn("##l", ImGuiTableColumnFlags_WidthFixed, 72 * s); ImGui::TableSetupColumn("##n", ImGuiTableColumnFlags_WidthFixed, 150 * s); ImGui::TableSetupColumn("##t");
    for (size_t k = 0; k < s_issues.size(); k++) {
      const Issue& is = s_issues[k]; Node* n = is.node ? findId(is.node) : nullptr; ImGui::PushID((int)k);
      ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::TextColored(col[is.level], "%s", tag[is.level]);
      ImGui::TableNextColumn();
      if (n) { ui::image(classIcon(n->type)); ImGui::SameLine(); if (ImGui::Selectable(n->name.c_str(), false, ImGuiSelectableFlags_SpanAllColumns)) select(n); }
      else ImGui::TextDisabled("сцена");
      ImGui::TableNextColumn(); ImGui::TextWrapped("%s", is.text.c_str());
      if (!is.fix.empty()) { ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(.6f, .66f, .74f, 1)); ImGui::TextWrapped("→ %s", is.fix.c_str()); ImGui::PopStyleColor(); }
      ImGui::PopID();
    }
    ImGui::EndTable();
  }
}
// перед запуском игры: ошибки — в журнал (игра всё равно запускается)
int checkBeforePlay() {
  auto v = checkScene(root()); int errs = 0;
  for (auto& i : v) if (i.level == 0) { errs++; Node* n = i.node ? findId(i.node) : nullptr; loge("Проверка сцены: %s%s%s", n ? n->name.c_str() : "", n ? ": " : "", i.text.c_str()); }
  if (errs) logw("Проверка сцены нашла ошибок: %d (подробно — «Инструменты → Проверка сцены»)", errs);
  return errs;
}
}
