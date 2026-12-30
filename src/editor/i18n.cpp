// Перевод интерфейса на лету. Ключ — русская строка, нормализованная так же, как в tools/lang_extract.py:
// числа → {0}, {1}…, «текст в кавычках» → «{q}», строки с \n переводятся построчно, пробелы по краям сохраняются.
// Если строки целиком нет в словаре, она режется по « — », «: », « · »… и переводятся части.
#include "../scene/animation.h"
#include "i18n.h"
#include "imgui.h"
#include "../core/util.h"
#include "../scene/node.h"
#include <unordered_map>
#include <cstring>
#include <cstdlib>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace {
struct LangData { const char* code; const char* const* kv; };
#include "gen_lang.inc"   // kLangData[], kLangKeyCount

using Dict = std::unordered_map<std::string, const char*>;
std::string s_lang = "ru";
std::vector<const Dict*> s_chain;                       // язык, затем запасной (английский)
std::unordered_map<std::string, Dict> s_dicts;
std::unordered_map<std::string, std::string> s_cache;   // готовые строки (указатели на них отдаются ImGui)

const Dict* dictFor(const std::string& code) {
  auto it = s_dicts.find(code); if (it != s_dicts.end()) return &it->second;
  for (const LangData& L : kLangData) if (code == L.code) { Dict& d = s_dicts[code]; for (const char* const* p = L.kv; *p; p += 2) d.emplace(p[0], p[1]); return &d; }
  return nullptr;
}
inline bool hasCyr(const char* b, const char* e) { for (const char* p = b; p < e; p++) { unsigned char c = (unsigned char)*p; if (c >= 0xD0 && c <= 0xD4) return true; } return false; }
inline bool isDigit(char c) { return c >= '0' && c <= '9'; }

// нормализация: числа и «кавычки» → заглушки, значения запоминаются по порядку
std::string normalize(const std::string& s, std::vector<std::string>& nums, std::vector<std::string>& quotes) {
  static const std::string L = "\xC2\xAB", R = "\xC2\xBB";   // « »
  std::string o; o.reserve(s.size() + 8);
  for (size_t i = 0; i < s.size();) {
    if (s.compare(i, 2, L) == 0) { size_t j = s.find(R, i + 2); if (j != std::string::npos) { quotes.push_back(s.substr(i + 2, j - i - 2)); o += L + "{q}" + R; i = j + 2; continue; } }
    bool sign = (s[i] == '-' || s[i] == '+') && i + 1 < s.size() && isDigit(s[i + 1]);
    if (isDigit(s[i]) || sign) {
      size_t j = i + (sign ? 1 : 0); while (j < s.size() && isDigit(s[j])) j++;
      while (j + 1 < s.size() && (s[j] == '.' || s[j] == ',') && isDigit(s[j + 1])) { j++; while (j < s.size() && isDigit(s[j])) j++; }
      o += "{" + std::to_string(nums.size()) + "}"; nums.push_back(s.substr(i, j - i)); i = j; continue; }
    o += s[i++];
  }
  return o;
}
std::string trCore(const std::string& s, int depth = 0);
std::string fill(const char* t, const std::vector<std::string>& nums, const std::vector<std::string>& quotes) {
  std::string o; size_t q = 0;
  for (const char* p = t; *p;) {
    if (*p == '{') {
      if (p[1] == 'q' && p[2] == '}') { if (q < quotes.size()) o += trCore(quotes[q++], 3); p += 3; continue; }   // «Название» внутри — тоже переводится
      if (isDigit(p[1])) { char* end; long k = strtol(p + 1, &end, 10); if (*end == '}') { if (k >= 0 && (size_t)k < nums.size()) o += nums[k]; p = end + 1; continue; } } }
    o += *p++;
  }
  return o;
}
bool lookup(const std::string& core, std::string& out) {
  std::vector<std::string> nums, quotes; std::string key = normalize(core, nums, quotes);
  for (const Dict* d : s_chain) { auto it = d->find(key); if (it != d->end()) { out = fill(it->second, nums, quotes); return true; } }
  return false;
}
// одна строка без переводов строк: целиком, иначе по частям
std::string trCore(const std::string& s, int depth) {
  if (s.empty() || !hasCyr(s.data(), s.data() + s.size())) return s;
  size_t a = 0, b = s.size(); while (a < b && (s[a] == ' ' || s[a] == '\t')) a++; while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t')) b--;
  std::string core = s.substr(a, b - a), out;
  if (lookup(core, out)) return s.substr(0, a) + out + s.substr(b);
  if (depth < 4) {
    static const char* seps[] = {"  ", " \xE2\x80\x94 ", " \xC2\xB7 ", ": ", "; ", ". ", " | ", ", ", " (", ") "};   // — ·
    for (const char* sp : seps) { size_t k = core.find(sp); if (k == std::string::npos || k == 0) continue; size_t n = strlen(sp);
      std::string l, r = trCore(core.substr(k + n), depth + 1);
      if (sp[0] == ':' && lookup(core.substr(0, k + 1), l)) return s.substr(0, a) + l + " " + r + s.substr(b);   // «Подпись:» есть в словаре вместе с двоеточием
      l = trCore(core.substr(0, k), depth + 1);
      return s.substr(0, a) + l + sp + r + s.substr(b); }
    // «Подпись:» / «Подпись…» без пробела после знака
    for (const char* tail : {":", "\xE2\x80\xA6", "?", "!", "."}) { size_t n = strlen(tail); if (core.size() > n && core.compare(core.size() - n, n, tail) == 0 && lookup(core.substr(0, core.size() - n), out)) return s.substr(0, a) + out + tail + s.substr(b); }
    // имена с номером: «Постамент2» → «Pedestal2»
    size_t d = core.size(); while (d > 0 && isDigit(core[d - 1])) d--;
    if (d > 0 && d < core.size() && lookup(core.substr(0, d), out)) return s.substr(0, a) + out + core.substr(d) + s.substr(b);
  }
  return s;
}
std::string trFull(const char* b, const char* e) {
  std::string o; const char* p = b;
  while (p < e) { const char* nl = (const char*)memchr(p, '\n', e - p); const char* le = nl ? nl : e;
    o += trCore(std::string(p, le)); if (nl) { o += '\n'; p = nl + 1; } else p = e; }
  return o;
}
const char* hook(const char* b, const char* e, const char** oe) {
  if (s_chain.empty() || !hasCyr(b, e)) { *oe = e; return b; }
  std::string key(b, e);
  auto it = s_cache.find(key);
  if (it == s_cache.end()) { if (s_cache.size() > 60000) s_cache.clear(); it = s_cache.emplace(std::move(key), trFull(b, e)).first; }
  *oe = it->second.data() + it->second.size(); return it->second.data();
}
std::string cfgPath() { return fs::join(fs::configDir(), "language.cfg"); }
std::string systemLanguage() {
  std::string l;
#ifdef _WIN32
  switch (PRIMARYLANGID(GetUserDefaultUILanguage())) { case 0x19: l = "ru"; break; case 0x3f: l = "kk"; break; case 0x22: l = "uk"; break; case 0x07: l = "de"; break; case 0x0a: l = "es"; break;
    case 0x0c: l = "fr"; break; case 0x16: l = "pt"; break; case 0x1f: l = "tr"; break; case 0x23: l = "ru"; break; case 0x43: l = "ru"; break; default: l = "en"; }
#else
  const char* e = getenv("LANGUAGE"); if (!e || !*e) e = getenv("LC_ALL"); if (!e || !*e) e = getenv("LANG"); l = e && *e && strcmp(e, "C") && strcmp(e, "POSIX") ? std::string(e).substr(0, 2) : "ru";
#endif
  for (auto& L : i18n::languages()) if (l == L.code) return l;
  return "en";
}
}  // namespace

namespace i18n {
const std::vector<Lang>& languages() {
  static const std::vector<Lang> v = {{"ru", "Русский", "Russian"}, {"en", "English", "English"}, {"kk", "Қазақша", "Kazakh"}, {"uk", "Українська", "Ukrainian"},
                                      {"de", "Deutsch", "German"}, {"es", "Español", "Spanish"}, {"fr", "Français", "French"}, {"pt", "Português", "Portuguese"}, {"tr", "Türkçe", "Turkish"}};
  return v;
}
const std::string& language() { return s_lang; }
void setLanguage(const std::string& code) {
  bool known = false; for (auto& L : languages()) if (code == L.code) known = true;
  s_lang = known ? code : "ru"; s_chain.clear(); s_cache.clear();
  if (s_lang != "ru") { if (const Dict* d = dictFor(s_lang)) s_chain.push_back(d); if (s_lang != "en" && s_lang != "kk") if (const Dict* d = dictFor("en")) s_chain.push_back(d); }   // казахский: чего нет в словаре — по-русски, остальные — по-английски
  GImGuiTextHook = s_chain.empty() ? nullptr : hook;
  fs::mkdirs(fs::configDir()); fs::writeText(cfgPath(), "language = " + s_lang + "\n");
}
void init() {
  std::string cfg, code;
  if (const char* e = getenv("QUANTA_LANG")) code = e;
  if (code.empty() && fs::readText(cfgPath(), cfg)) { size_t k = cfg.find("language = "); if (k != std::string::npos) { code = cfg.substr(k + 11); while (!code.empty() && (code.back() == '\n' || code.back() == '\r' || code.back() == ' ')) code.pop_back(); } }
  if (code.empty()) code = systemLanguage();
  setLanguage(code);
}
float coverage(const std::string& code) {
  if (code == "ru") return 1; const Dict* d = dictFor(code); return d && kLangKeyCount ? std::min(1.f, (float)d->size() / kLangKeyCount) : 0.f;
}
std::string tr(const std::string& s) { if (s_chain.empty()) return s; const char* e; const char* b = hook(s.data(), s.data() + s.size(), &e); return std::string(b, e); }
void localizeNames(Node* root) {
  if (!root || s_chain.empty()) return;
  auto path = [](const std::string& p) { std::string o; size_t i = 0; while (i <= p.size()) { size_t j = p.find('/', i); if (j == std::string::npos) j = p.size(); std::string c = p.substr(i, j - i);
      o += (c == ".." || c == "." || c.empty()) ? c : trCore(c); if (j < p.size()) o += '/'; i = j + 1; } return o; };
  root->walk([&](Node* n) {
    n->name = trCore(n->name == "Сетка" ? std::string("Меш") : n->name);   // «Сетка» объекта — это меш, а не сетка вьюпорта
    for (const char* k : {"node_a", "node_b", "target"}) { Var v = n->get(k); if (v.t == Var::STRING && !v.s.empty() && hasCyr(v.s.data(), v.s.data() + v.s.size())) n->set(k, Var::Str(path(v.s))); }
    if (n->type == "AnimationPlayer") {   // анимации заготовок (дверь): имена и пути дорожек — вместе с именами объектов
      auto L = anim::parse(n->s("animations")); for (auto& an : L) { an.name = trCore(an.name); for (auto& t : an.tracks) t.path = path(t.path); }
      if (!L.empty()) n->set("animations", Var::Str(anim::serialize(L))); if (!n->s("autoplay").empty()) n->set("autoplay", Var::Str(trCore(n->s("autoplay")))); }
    if (n->type == "TriggerAction" && !n->s("animation").empty()) n->set("animation", Var::Str(trCore(n->s("animation"))));
    { Var v = n->get("text"); if (v.t == Var::STRING && !v.s.empty() && hasCyr(v.s.data(), v.s.data() + v.s.size())) n->set("text", Var::Str(trFull(v.s.data(), v.s.data() + v.s.size()))); }
  });
}
bool languageCombo(const char* id, float width) {
  const Lang* cur = &languages()[0]; for (auto& L : languages()) if (s_lang == L.code) cur = &L;
  bool changed = false; GImGuiTextHookOff++;   // названия языков — как пишут на самих языках
  ImGui::SetNextItemWidth(width);
  if (ImGui::BeginCombo(id, cur->name)) {
    for (auto& L : languages()) { bool sel = s_lang == L.code; float c = coverage(L.code);
      if (ImGui::Selectable(L.name, sel)) { setLanguage(L.code); changed = true; }
      if (c < .5f && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", L.code == std::string("kk") ? "Основной интерфейс переведён, подробные подсказки — по-русски" : "Main interface translated, detailed hints in English");
      if (sel) ImGui::SetItemDefaultFocus(); }
    ImGui::EndCombo(); }
  GImGuiTextHookOff--; return changed;
}
}  // namespace i18n
