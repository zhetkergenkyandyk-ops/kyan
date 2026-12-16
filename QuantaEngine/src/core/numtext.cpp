#include "numtext.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <algorithm>

namespace numtext {
namespace {
const double kPi = 3.14159265358979323846;

// знаки, которые удобно набирать или вставлять, — к ASCII
std::string normalize(const std::string& in) {
  std::string s; s.reserve(in.size() + 8);
  for (size_t i = 0; i < in.size();) {
    auto is = [&](const char* u) { size_t n = strlen(u); return in.compare(i, n, u) == 0 ? n : 0; };
    size_t k;
    if ((k = is("\xE2\x88\x92")) || (k = is("\xE2\x80\x93"))) { s += '-'; i += k; }          // − –
    else if ((k = is("\xC3\x97")) || (k = is("\xC2\xB7")) || (k = is("\xE2\x8B\x85"))) { s += '*'; i += k; }   // × · ⋅
    else if ((k = is("\xC3\xB7"))) { s += '/'; i += k; }                                     // ÷
    else if ((k = is("\xC2\xB0"))) { s += " deg "; i += k; }                                 // °
    else if ((k = is("\xCF\x80"))) { s += " pi "; i += k; }                                  // π
    else if ((k = is("\xC2\xA0")) || (k = is("\xE2\x80\x89")) || (k = is("\xE2\x80\xAF"))) { s += '\x01'; i += k; }   // неразрывные пробелы — разделитель разрядов
    else if (in[i] == '\'' ) { s += '\x01'; i++; }                                           // 1'000'000
    else { s += in[i]; i++; }
  }
  return s;
}

struct Unit { const char* name; double k; int kind; };   // kind: 0 — множитель, 1 — градусы, 2 — радианы, 3 — обороты
const Unit kUnits[] = {
  {"mm", .001, 0}, {"мм", .001, 0}, {"cm", .01, 0}, {"см", .01, 0}, {"dm", .1, 0}, {"дм", .1, 0}, {"m", 1, 0}, {"м", 1, 0}, {"km", 1000, 0}, {"км", 1000, 0},
  {"in", .0254, 0}, {"inch", .0254, 0}, {"ft", .3048, 0},
  {"ms", .001, 0}, {"мс", .001, 0}, {"s", 1, 0}, {"sec", 1, 0}, {"с", 1, 0}, {"сек", 1, 0}, {"min", 60, 0}, {"мин", 60, 0}, {"h", 3600, 0}, {"ч", 3600, 0},
  {"g", .001, 0}, {"г", .001, 0}, {"kg", 1, 0}, {"кг", 1, 0}, {"t", 1000, 0}, {"т", 1000, 0},
  {"px", 1, 0}, {"пикс", 1, 0}, {"hz", 1, 0}, {"гц", 1, 0}, {"Гц", 1, 0}, {"db", 1, 0}, {"дб", 1, 0}, {"дБ", 1, 0},
  {"deg", 0, 1}, {"град", 0, 1}, {"rad", 0, 2}, {"рад", 0, 2}, {"turn", 0, 3}, {"об", 0, 3},
};

struct P {
  const std::string& s; const Ctx& c; size_t i = 0; std::string err; bool semis; int fdepth = 0;
  P(const std::string& t, const Ctx& cx) : s(t), c(cx) { semis = t.find(';') != std::string::npos; }
  bool fail(const std::string& e) { if (err.empty()) err = e; return false; }
  void ws() { while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n')) i++; }
  bool digit(size_t k) const { return k < s.size() && s[k] >= '0' && s[k] <= '9'; }
  bool identStart(size_t k) const { if (k >= s.size()) return false; unsigned char ch = (unsigned char)s[k]; return std::isalpha(ch) || ch == '_' || ch >= 0x80; }
  bool commaDecimal() const { return fdepth == 0 || semis; }   // в аргументах функций без «;» запятая разделяет аргументы
  std::string peekIdent(size_t& end) const {
    size_t k = i; if (!identStart(k)) { end = k; return ""; }
    while (k < s.size()) { unsigned char ch = (unsigned char)s[k]; if (std::isalnum(ch) || ch == '_' || ch >= 0x80) k++; else break; }
    end = k; std::string r = s.substr(i, k - i); for (auto& ch : r) if ((unsigned char)ch < 128) ch = (char)std::tolower((unsigned char)ch); return r;
  }
  const Unit* unit(const std::string& id) const { for (auto& u : kUnits) if (id == u.name) return &u; return nullptr; }
  double unitK(const Unit& u) const {
    switch (u.kind) { case 1: return c.angleDeg ? 1 : kPi / 180; case 2: return c.angleDeg ? 180 / kPi : 1; case 3: return c.angleDeg ? 360 : 2 * kPi; default: return u.k; }
  }
  bool number(double& v) {
    size_t a = i; std::string t;
    while (i < s.size()) {
      char ch = s[i];
      if (ch >= '0' && ch <= '9') { t += ch; i++; }
      else if (ch == '\x01' && digit(i + 1)) i++;   // разделитель разрядов
      else if (ch == '.' && t.find('.') == std::string::npos && t.find('e') == std::string::npos) { t += '.'; i++; }
      else if (ch == ',' && commaDecimal() && digit(i + 1) && !t.empty() && t.find('.') == std::string::npos && t.find('e') == std::string::npos) { t += '.'; i++; }
      else if ((ch == 'e' || ch == 'E') && !t.empty() && t.find('e') == std::string::npos && (digit(i + 1) || ((s[i + 1] == '+' || s[i + 1] == '-') && digit(i + 2)))) {
        t += 'e'; i++; if (s[i] == '+' || s[i] == '-') t += s[i++]; }
      else break;
    }
    if (t.empty() || t == ".") { i = a; return fail("Ожидалось число"); }
    v = std::strtod(t.c_str(), nullptr); return true;
  }
  bool call(const std::string& f, double& v) {
    std::vector<double> a; i++; fdepth++; ws();
    if (i < s.size() && s[i] == ')') i++;
    else for (;;) { double x; if (!sum(x)) return false; a.push_back(x); ws();
      if (i < s.size() && (s[i] == ';' || (s[i] == ',' && !semis))) { i++; continue; }
      if (i < s.size() && s[i] == ')') { i++; break; }
      return fail("Нет закрывающей скобки после аргументов «" + f + "»"); }
    fdepth--;
    auto need = [&](size_t lo, size_t hi) { if (a.size() < lo || a.size() > hi) return fail("«" + f + "»: нужно аргументов — " + (lo == hi ? std::to_string(lo) : std::to_string(lo) + "–" + std::to_string(hi))); return true; };
    const double D = kPi / 180;
    if (f == "sqrt" || f == "корень") { if (!need(1, 1)) return false; if (a[0] < 0) return fail("Корень из отрицательного числа"); v = std::sqrt(a[0]); }
    else if (f == "cbrt") { if (!need(1, 1)) return false; v = std::cbrt(a[0]); }
    else if (f == "abs" || f == "модуль") { if (!need(1, 1)) return false; v = std::fabs(a[0]); }
    else if (f == "sin") { if (!need(1, 1)) return false; v = std::sin(a[0] * D); }
    else if (f == "cos") { if (!need(1, 1)) return false; v = std::cos(a[0] * D); }
    else if (f == "tan" || f == "tg") { if (!need(1, 1)) return false; v = std::tan(a[0] * D); }
    else if (f == "asin" || f == "arcsin") { if (!need(1, 1)) return false; if (std::fabs(a[0]) > 1) return fail("asin: аргумент вне −1…1"); v = std::asin(a[0]) / D; }
    else if (f == "acos" || f == "arccos") { if (!need(1, 1)) return false; if (std::fabs(a[0]) > 1) return fail("acos: аргумент вне −1…1"); v = std::acos(a[0]) / D; }
    else if (f == "atan" || f == "arctg" || f == "arctan") { if (!need(1, 1)) return false; v = std::atan(a[0]) / D; }
    else if (f == "atan2") { if (!need(2, 2)) return false; v = std::atan2(a[0], a[1]) / D; }
    else if (f == "hypot") { if (!need(2, 3)) return false; double q = 0; for (double x : a) q += x * x; v = std::sqrt(q); }
    else if (f == "round") { if (!need(1, 2)) return false; double m = a.size() > 1 ? std::pow(10.0, std::round(a[1])) : 1; v = std::round(a[0] * m) / m; }
    else if (f == "floor") { if (!need(1, 1)) return false; v = std::floor(a[0]); }
    else if (f == "ceil") { if (!need(1, 1)) return false; v = std::ceil(a[0]); }
    else if (f == "trunc") { if (!need(1, 1)) return false; v = std::trunc(a[0]); }
    else if (f == "min") { if (!need(1, 64)) return false; v = *std::min_element(a.begin(), a.end()); }
    else if (f == "max") { if (!need(1, 64)) return false; v = *std::max_element(a.begin(), a.end()); }
    else if (f == "clamp") { if (!need(3, 3)) return false; v = std::min(std::max(a[0], a[1]), a[2]); }
    else if (f == "lerp") { if (!need(3, 3)) return false; v = a[0] + (a[1] - a[0]) * a[2]; }
    else if (f == "pow") { if (!need(2, 2)) return false; v = std::pow(a[0], a[1]); }
    else if (f == "exp") { if (!need(1, 1)) return false; v = std::exp(a[0]); }
    else if (f == "ln") { if (!need(1, 1)) return false; if (a[0] <= 0) return fail("ln: число должно быть больше 0"); v = std::log(a[0]); }
    else if (f == "log" || f == "lg") { if (!need(1, 2)) return false; if (a[0] <= 0) return fail("log: число должно быть больше 0"); v = a.size() > 1 ? std::log(a[0]) / std::log(a[1]) : std::log10(a[0]); }
    else if (f == "log2") { if (!need(1, 1)) return false; if (a[0] <= 0) return fail("log2: число должно быть больше 0"); v = std::log2(a[0]); }
    else if (f == "sign") { if (!need(1, 1)) return false; v = a[0] > 0 ? 1 : a[0] < 0 ? -1 : 0; }
    else if (f == "deg") { if (!need(1, 1)) return false; v = a[0] / D; }
    else if (f == "rad") { if (!need(1, 1)) return false; v = a[0] * D; }
    else return fail("Неизвестная функция «" + f + "»");
    return true;
  }
  bool primary(double& v) {
    ws(); if (i >= s.size()) return fail("Выражение оборвалось");
    char ch = s[i];
    if (digit(i) || (ch == '.' && digit(i + 1))) return number(v);
    if (ch == '(') { i++; int fd = fdepth; fdepth = 0; if (!sum(v)) return false; fdepth = fd; ws(); if (i >= s.size() || s[i] != ')') return fail("Нет закрывающей скобки"); i++; return true; }
    size_t e; std::string id = peekIdent(e);
    if (id.empty()) return fail(std::string("Непонятный знак «") + ch + "»");
    i = e; ws();
    if (i < s.size() && s[i] == '(') return call(id, v);
    if (id == "pi" || id == "пи") { v = kPi; return true; }
    if (id == "tau") { v = 2 * kPi; return true; }
    if (id == "e") { v = 2.71828182845904523536; return true; }
    if (id == "x" || id == "\xD1\x85" || id == "cur" || id == "v") { v = c.cur; return true; }   // х — русская буква тоже
    if (unit(id)) return fail("Единица «" + id + "» должна стоять после числа");
    return fail("Неизвестное имя «" + id + "»");
  }
  // число с единицами: «25 см», «1 м 20 см», «1 мин 30 с», «45°», «50%»
  bool postfix(double& v) {
    if (!primary(v)) return false;
    bool hadUnit = false;
    for (;;) {
      size_t save = i; ws();
      if (i < s.size() && s[i] == '%') { i++; v *= .01; continue; }
      size_t e; std::string id = peekIdent(e);
      if (!id.empty()) { const Unit* u = unit(id); size_t after = e; while (after < s.size() && s[after] == ' ') after++;
        if (u && !(after < s.size() && s[after] == '(')) { i = e; v *= unitK(*u); hadUnit = true;
          size_t k = i; while (k < s.size() && s[k] == ' ') k++;
          if (digit(k)) { i = k; double w; if (!postfix(w)) return false; v += w; return true; }   // «1 м 20 см» — складываются
          continue; } }
      i = save; break;
    }
    (void)hadUnit; return true;
  }
  bool power(double& v) {
    if (!postfix(v)) return false; ws();
    bool p = i < s.size() && s[i] == '^'; bool pp = i + 1 < s.size() && s[i] == '*' && s[i + 1] == '*';
    if (p || pp) { i += pp ? 2 : 1; double e; if (!unary(e)) return false; v = std::pow(v, e); }
    return true;
  }
  bool unary(double& v) {
    ws(); if (i < s.size() && s[i] == '-') { i++; if (!unary(v)) return false; v = -v; return true; }
    if (i < s.size() && s[i] == '+') { i++; return unary(v); }
    return power(v);
  }
  bool prod(double& v) {
    if (!unary(v)) return false;
    for (;;) {
      ws(); if (i >= s.size()) return true;
      char ch = s[i];
      if ((ch == '*' && !(i + 1 < s.size() && s[i + 1] == '*')) || ch == '/') { i++; double r; if (!unary(r)) return false;
        if (ch == '/') { if (r == 0) return fail("Деление на ноль"); v /= r; } else v *= r; continue; }
      if (ch == '(' || (identStart(i) && !(fdepth == 0 && false))) {   // неявное умножение: «2pi», «3(1+2)», «2 sqrt(2)»
        size_t e; std::string id = peekIdent(e); if (!id.empty() && unit(id)) return true;
        double r; if (!unary(r)) return false; v *= r; continue; }
      return true;
    }
  }
  bool sum(double& v) {
    if (!prod(v)) return false;
    for (;;) { ws(); if (i < s.size() && (s[i] == '+' || s[i] == '-')) { char op = s[i++]; double r; if (!prod(r)) return false; v = op == '+' ? v + r : v - r; } else return true; }
  }
};
}  // namespace

bool eval(const std::string& text, const Ctx& c, double& out, std::string* err) {
  std::string t = normalize(text);
  size_t a = t.find_first_not_of(" \t\r\n"); if (a == std::string::npos) { if (err) *err = "Пустое значение"; return false; }
  t = t.substr(a); while (!t.empty() && (t.back() == ' ' || t.back() == '\t' || t.back() == '\r' || t.back() == '\n')) t.pop_back();
  char rel = 0;
  if (t.size() >= 2 && t[1] == '=' && (t[0] == '+' || t[0] == '-' || t[0] == '*' || t[0] == '/')) { rel = t[0]; t = t.substr(2); }
  else if (!t.empty() && t[0] == '=') t = t.substr(1);   // «=1/3» — как в таблицах
  P p(t, c); double v = 0;
  if (!p.sum(v)) { if (err) *err = p.err; return false; }
  p.ws(); if (p.i < t.size()) { if (err) *err = "Лишнее: «" + t.substr(p.i) + "»"; return false; }
  if (rel == '+') v = c.cur + v; else if (rel == '-') v = c.cur - v; else if (rel == '*') v = c.cur * v;
  else if (rel == '/') { if (v == 0) { if (err) *err = "Деление на ноль"; return false; } v = c.cur / v; }
  if (!std::isfinite(v)) { if (err) *err = "Получилась бесконечность или не число"; return false; }
  out = v; return true;
}

std::string fmtFloat(float x) {
  if (x == 0) return "0";   // и −0
  if (!std::isfinite(x)) return std::isnan(x) ? "nan" : x > 0 ? "inf" : "-inf";
  char b[48];
  for (int p = 7; p <= 9; p++) { snprintf(b, sizeof b, "%.*g", p, (double)x); if ((float)std::strtod(b, nullptr) == x) break; }
  return b;
}
std::string fmtDouble(double x) {
  if (x == 0) return "0";
  if (!std::isfinite(x)) return std::isnan(x) ? "nan" : x > 0 ? "inf" : "-inf";
  if (std::fabs(x) < 3.4e38 && (double)(float)x == x) return fmtFloat((float)x);
  char b[48];
  for (int p = 7; p <= 17; p++) { snprintf(b, sizeof b, "%.*g", p, x); if (std::strtod(b, nullptr) == x) break; }
  return b;
}

static std::string trim(const std::string& s) {
  size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
  return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}
// части списка: разделитель вне скобок
static std::vector<std::string> splitTop(const std::string& s, char sep, bool commaSpaceOnly) {
  std::vector<std::string> r; std::string cur; int d = 0;
  for (size_t i = 0; i < s.size(); i++) {
    char ch = s[i];
    if (ch == '(') d++; else if (ch == ')') d--;
    bool split = d == 0 && ch == sep;
    if (split && commaSpaceOnly) split = i + 1 < s.size() && (s[i + 1] == ' ' || s[i + 1] == '\t');   // «1,5, 2,5»: делит только запятая с пробелом
    if (sep == ' ' && d == 0 && (ch == ' ' || ch == '\t')) { if (!trim(cur).empty()) r.push_back(cur); cur.clear(); continue; }
    if (split) { r.push_back(cur); cur.clear(); } else cur += ch;
  }
  if (!trim(cur).empty() || !r.empty()) r.push_back(cur);
  return r;
}
bool parseList(const std::string& text, std::vector<double>& out, const Ctx& c, std::string* err) {
  out.clear(); std::string t = trim(text);
  // Vector3(…), Color(…), vec3(…)
  { size_t p = t.find('('); if (p != std::string::npos && p > 0 && !t.empty() && t.back() == ')') { bool word = true;
      for (size_t k = 0; k < p; k++) if (!std::isalnum((unsigned char)t[k]) && t[k] != '_') word = false;
      if (word) t = t.substr(p + 1, t.size() - p - 2); } }
  while (t.size() >= 2 && ((t.front() == '(' && t.back() == ')') || (t.front() == '[' && t.back() == ']') || (t.front() == '{' && t.back() == '}'))) t = trim(t.substr(1, t.size() - 2));
  if (t.empty()) { if (err) *err = "Пусто"; return false; }
  std::vector<std::string> parts;
  int depth = 0; bool hasSemi = false, hasTab = false, hasComma = false, commaSpace = false;
  for (size_t i = 0; i < t.size(); i++) { char ch = t[i]; if (ch == '(') depth++; else if (ch == ')') depth--; else if (depth == 0) {
      if (ch == ';') hasSemi = true; else if (ch == '\t') hasTab = true; else if (ch == ',') { hasComma = true; if (i + 1 < t.size() && t[i + 1] == ' ') commaSpace = true; } } }
  if (hasSemi) parts = splitTop(t, ';', false);
  else if (hasTab) parts = splitTop(t, '\t', false);
  else if (hasComma) parts = splitTop(t, ',', commaSpace);
  else parts = splitTop(t, ' ', false);
  for (auto& p : parts) { double v; std::string e; if (!eval(p, c, v, &e)) { if (err) *err = "«" + trim(p) + "»: " + e; return false; } out.push_back(v); }
  return !out.empty();
}

bool parseColor(const std::string& text, float rgba[4]) {
  std::string t = trim(text); if (!t.empty() && t[0] == '#') t = t.substr(1);
  bool hex = !t.empty() && (t.size() == 3 || t.size() == 4 || t.size() == 6 || t.size() == 8);
  for (char ch : t) if (!std::isxdigit((unsigned char)ch)) hex = false;
  if (hex && (text.find('#') != std::string::npos || t.size() >= 6)) {
    auto h = [&](size_t i, size_t n) { return (float)std::strtol(t.substr(i, n).c_str(), nullptr, 16) / (n == 1 ? 15.f : 255.f); };
    size_t n = t.size() <= 4 ? 1 : 2; rgba[3] = 1;
    for (size_t k = 0; k < t.size() / n; k++) rgba[k] = h(k * n, n);
    return true;
  }
  std::vector<double> v; if (!parseList(text, v) || v.size() < 3 || v.size() > 4) return false;
  bool bytes = false; for (size_t k = 0; k < 3; k++) if (v[k] > 1) bytes = true;
  bool allInt = true; for (size_t k = 0; k < 3; k++) if (v[k] != std::floor(v[k]) || v[k] < 0 || v[k] > 255) allInt = false;
  bytes = bytes && allInt;
  for (size_t k = 0; k < 4; k++) rgba[k] = k < v.size() ? (float)(bytes && (k < 3 || v[k] > 1) ? v[k] / 255 : v[k]) : 1.f;
  return true;
}
std::string hexColor(const float rgba[4], bool alpha) {
  auto b = [](float x) { return (int)std::lround(std::min(std::max(x, 0.f), 1.f) * 255); };
  char s[16]; if (alpha) snprintf(s, sizeof s, "#%02X%02X%02X%02X", b(rgba[0]), b(rgba[1]), b(rgba[2]), b(rgba[3])); else snprintf(s, sizeof s, "#%02X%02X%02X", b(rgba[0]), b(rgba[1]), b(rgba[2]));
  return s;
}

void kelvinToRGB(double T, float rgb[3], bool srgb) {
  T = std::min(std::max(T, 500.0), 100000.0);
  // функции цветового соответствия CIE 1931 (2°): аналитическое приближение Wyman, Sloan, Shirley (2013)
  auto g = [](double l, double mu, double s1, double s2) { double t = (l - mu) / (l < mu ? s1 : s2); return std::exp(-.5 * t * t); };
  double X = 0, Y = 0, Z = 0;
  for (double l = 360; l <= 830; l += 1) {
    double xb = 1.056 * g(l, 599.8, 37.9, 31.0) + .362 * g(l, 442.0, 16.0, 26.7) - .065 * g(l, 501.1, 20.4, 26.2);
    double yb = .821 * g(l, 568.8, 46.9, 40.5) + .286 * g(l, 530.9, 16.3, 31.1);
    double zb = 1.217 * g(l, 437.0, 11.8, 36.0) + .681 * g(l, 459.0, 26.0, 13.8);
    double lm = l * 1e-9, B = 1.0 / (std::pow(lm, 5) * (std::exp(1.4387769e-2 / (lm * T)) - 1));   // закон Планка (без постоянного множителя)
    X += B * xb; Y += B * yb; Z += B * zb;
  }
  double c[3] = {3.2404542 * X - 1.5371385 * Y - .4985314 * Z, -.9692660 * X + 1.8760108 * Y + .0415560 * Z, .0556434 * X - .2040259 * Y + 1.0572252 * Z};
  double m = 0; for (double& x : c) { x = std::max(x, 0.0); m = std::max(m, x); }
  for (int k = 0; k < 3; k++) { double x = m > 0 ? c[k] / m : 1;
    if (srgb) x = x <= .0031308 ? 12.92 * x : 1.055 * std::pow(x, 1 / 2.4) - .055;
    rgb[k] = (float)x; }
}

int selfTest(std::string& rep) {
  int fails = 0; char b[512];
  auto ok = [&](bool cond, const std::string& what) { if (!cond) { fails++; rep += "  ОШИБКА: " + what + "\n"; } };
  struct E { const char* t; double cur; bool deg; double want; };
  const E es[] = {
    {"1+2*3", 0, false, 7}, {"2^3^2", 0, false, 512}, {"-2^2", 0, false, -4}, {"(1+2)*3", 0, false, 9}, {"0,5", 0, false, .5}, {"1,5+1", 0, false, 2.5},
    {"1/3", 0, false, 1.0 / 3}, {"50%", 0, false, .5}, {"90\xC2\xB0", 0, false, kPi / 2}, {"90 deg", 0, true, 90}, {"1 rad", 0, true, 180 / kPi},
    {"+=2", 3, false, 5}, {"-=0,5", 3, false, 2.5}, {"*=2", 3, false, 6}, {"/=4", 3, false, .75}, {"x/2", 3, false, 1.5}, {"=1/4", 0, false, .25},
    {"25 см", 0, false, .25}, {"25cm", 0, false, .25}, {"1км+5м", 0, false, 1005}, {"1 м 20 см", 0, false, 1.2}, {"1 мин 30 с", 0, false, 90}, {"250 мс", 0, false, .25},
    {"2pi", 0, false, 2 * kPi}, {"2\xCF\x80", 0, false, 2 * kPi}, {"sin(30)", 0, false, .5}, {"cos(60)", 0, false, .5}, {"atan(1)", 0, true, 45},
    {"max(1;5;3)", 0, false, 5}, {"max(1,5)", 0, false, 5}, {"min(1,5; 2)", 0, false, 1.5}, {"sqrt(16)", 0, false, 4}, {"round(3,14159; 2)", 0, false, 3.14},
    {"2 sqrt(4)", 0, false, 4}, {"3(1+2)", 0, false, 9}, {"1e-3", 0, false, .001}, {"1.5e2", 0, false, 150}, {"10\xE2\x88\x92" "3", 0, false, 7}, {"6\xC3\x97" "7", 0, false, 42},
    {"1\xC2\xA0" "000", 0, false, 1000}, {"0.25 turn", 0, true, 90}, {"hypot(3;4)", 0, false, 5}, {"2**10", 0, false, 1024}, {".5", 0, false, .5}, {"  7 ", 0, false, 7},
    {"lerp(10; 20; 0,25)", 0, false, 12.5}, {"clamp(5; 0; 1)", 0, false, 1}, {"х*10", 2, false, 20},
  };
  for (auto& e : es) { Ctx c; c.cur = e.cur; c.angleDeg = e.deg; double v = 0; std::string er;
    bool r = eval(e.t, c, v, &er);
    snprintf(b, sizeof b, "«%s» = %.12g (нужно %.12g)%s%s", e.t, v, e.want, er.empty() ? "" : " — ", er.c_str());
    ok(r && std::fabs(v - e.want) <= 1e-9 * std::max(1.0, std::fabs(e.want)), b); }
  const char* bad[] = {"", "abc", "(1+2", "1/0", "2 +", "sqrt(-1)", "1 2", "см"};
  for (auto t : bad) { double v; std::string er; bool r = eval(t, Ctx(), v, &er); ok(!r && !er.empty(), std::string("ошибка не замечена: «") + t + "»"); }
  // запись чисел: обратно читается то же самое число
  ok(fmtFloat(.1f) == "0.1", "fmtFloat(0.1f) = " + fmtFloat(.1f)); ok(fmtDouble(.1) == "0.1", "fmtDouble(0.1) = " + fmtDouble(.1));
  ok(fmtDouble((double).1f) == "0.1", "fmtDouble((double)0.1f) = " + fmtDouble((double).1f)); ok(fmtFloat(1.f) == "1", "fmtFloat(1) = " + fmtFloat(1.f));
  { uint32_t st = 12345; int bad = 0;
    for (int k = 0; k < 200000; k++) { st = st * 1664525u + 1013904223u; float f; uint32_t bits = st; std::memcpy(&f, &bits, 4); if (!std::isfinite(f)) continue;
      if ((float)std::strtod(fmtFloat(f).c_str(), nullptr) != f) bad++; }
    snprintf(b, sizeof b, "float: %d из 200000 случайных чисел не прочитались обратно точно", bad); ok(bad == 0, b);
    bad = 0; uint64_t s2 = 99;
    for (int k = 0; k < 200000; k++) { s2 = s2 * 6364136223846793005ull + 1442695040888963407ull; double d; std::memcpy(&d, &s2, 8); if (!std::isfinite(d)) continue;
      if (std::strtod(fmtDouble(d).c_str(), nullptr) != d) bad++; }
    snprintf(b, sizeof b, "double: %d из 200000 случайных чисел не прочитались обратно точно", bad); ok(bad == 0, b);
    // старая запись (7 значащих цифр) теряла точность: сколько float она портила бы
    int lost = 0; st = 777;
    for (int k = 0; k < 200000; k++) { st = st * 1664525u + 1013904223u; float f = (float)((st >> 8) / 16777216.0 * 200 - 100); char q[32]; snprintf(q, sizeof q, "%.7g", (double)f); if ((float)std::strtod(q, nullptr) != f) lost++; }
    snprintf(b, sizeof b, "  (для сравнения: прежняя запись «%%.7g» искажала %d из 200000 чисел от −100 до 100)\n", lost); rep += b; }
  // списки и цвета
  { std::vector<double> v;
    ok(parseList("1, 2, 3", v) && v.size() == 3 && v[2] == 3, "список «1, 2, 3»");
    ok(parseList("1,5; 2,5; 3", v) && v.size() == 3 && v[0] == 1.5 && v[1] == 2.5, "список «1,5; 2,5; 3»");
    ok(parseList("1,5, 2,5, 3", v) && v.size() == 3 && v[0] == 1.5 && v[1] == 2.5, "список «1,5, 2,5, 3»");
    ok(parseList("Vector3(1, -2.5, 3e2)", v) && v.size() == 3 && v[1] == -2.5 && v[2] == 300, "список «Vector3(1, -2.5, 3e2)»");
    ok(parseList("1\t2\t3", v) && v.size() == 3, "список через табуляцию");
    ok(parseList("(1 2 3)", v) && v.size() == 3 && v[1] == 2, "список «(1 2 3)»");
    ok(parseList("1,2,3", v) && v.size() == 3, "список «1,2,3»");
    ok(parseList("max(1,2), 3", v) && v.size() == 2 && v[0] == 2, "список «max(1,2), 3»"); }
  { float c[4];
    ok(parseColor("#ff8000", c) && c[0] == 1 && std::fabs(c[1] - 128 / 255.f) < 1e-6f && c[2] == 0 && c[3] == 1, "цвет #ff8000");
    ok(parseColor("255, 128, 0", c) && std::fabs(c[1] - 128 / 255.f) < 1e-6f, "цвет 255, 128, 0");
    ok(parseColor("Color(1, 0.5, 0, 0.25)", c) && c[1] == .5f && c[3] == .25f, "цвет Color(1, 0.5, 0, 0.25)");
    ok(parseColor("#80FF0040", c) && std::fabs(c[3] - 64 / 255.f) < 1e-6f, "цвет #80FF0040");
    float h[4] = {1, .5f, 0, 1}; ok(hexColor(h, false) == "#FF8000", "hexColor = " + hexColor(h, false)); }
  { float r[3];
    kelvinToRGB(6504, r, false); snprintf(b, sizeof b, "6504 К ≈ белый: %.3f %.3f %.3f", r[0], r[1], r[2]); ok(std::min(r[0], std::min(r[1], r[2])) > .9f, b);
    kelvinToRGB(1900, r, false); snprintf(b, sizeof b, "1900 К (свеча) — оранжевый: %.3f %.3f %.3f", r[0], r[1], r[2]); ok(r[0] == 1 && r[2] < .1f && r[1] < .5f, b);
    kelvinToRGB(12000, r, false); snprintf(b, sizeof b, "12000 К — голубой: %.3f %.3f %.3f", r[0], r[1], r[2]); ok(r[2] == 1 && r[0] < .85f, b); }
  return fails;
}
}  // namespace numtext
