#include "json.h"
#include <charconv>
#include <cmath>
#include <cstring>

const Json* Json::get(const std::string& k) const {
  if (t != Obj) return nullptr;
  for (auto& kv : o) if (kv.first == k) return &kv.second;
  return nullptr;
}
Json* Json::get(const std::string& k) { return const_cast<Json*>(static_cast<const Json*>(this)->get(k)); }
Json& Json::set(const std::string& k, Json v) {
  if (t != Obj) *this = object();
  for (auto& kv : o) if (kv.first == k) { kv.second = std::move(v); return kv.second; }
  o.emplace_back(k, std::move(v)); return o.back().second;
}
void Json::erase(const std::string& k) {
  for (size_t i = 0; i < o.size(); i++) if (o[i].first == k) { o.erase(o.begin() + i); return; }
}

// ---------------- запись ----------------
static void dumpStr(const std::string& s, std::string& out) {
  out += '"';
  for (unsigned char c : s) {
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\b': out += "\\b"; break;
      case '\f': out += "\\f"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); out += b; }
        else out += (char)c;
    }
  }
  out += '"';
}
static void dumpNum(double v, std::string& out) {
  if (!std::isfinite(v)) { out += "null"; return; }   // как JSON.stringify
  if (v == 0) { out += '0'; return; }                 // и -0 → 0
  char b[64];
  // целые — без точки и показателя (как в JS до 1e21)
  if (std::fabs(v) < 1e21 && v == std::floor(v)) {
    auto r = std::to_chars(b, b + sizeof b, v, std::chars_format::fixed); out.append(b, r.ptr); return;
  }
  auto r = std::to_chars(b, b + sizeof b, v);   // кратчайшая запись, которая читается обратно точно (не зависит от локали)
  out.append(b, r.ptr);
}
void Json::dump(std::string& out) const {
  switch (t) {
    case Null: out += "null"; break;
    case Bool: out += b ? "true" : "false"; break;
    case Num: dumpNum(n, out); break;
    case Str: dumpStr(s, out); break;
    case Arr:
      out += '[';
      for (size_t i = 0; i < a.size(); i++) { if (i) out += ','; a[i].dump(out); }
      out += ']'; break;
    case Obj:
      out += '{';
      for (size_t i = 0; i < o.size(); i++) { if (i) out += ','; dumpStr(o[i].first, out); out += ':'; o[i].second.dump(out); }
      out += '}'; break;
  }
}
std::string Json::dump() const { std::string s; dump(s); return s; }

// ---------------- разбор ----------------
namespace {
struct Parser {
  const char* p; const char* e; std::string err; int depth = 0;
  void ws() { while (p < e && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) p++; }
  bool fail(const char* m) { if (err.empty()) err = m; return false; }
  static void utf8(uint32_t c, std::string& s) {
    if (c < 0x80) s += (char)c;
    else if (c < 0x800) { s += (char)(0xC0 | c >> 6); s += (char)(0x80 | (c & 63)); }
    else if (c < 0x10000) { s += (char)(0xE0 | c >> 12); s += (char)(0x80 | (c >> 6 & 63)); s += (char)(0x80 | (c & 63)); }
    else { s += (char)(0xF0 | c >> 18); s += (char)(0x80 | (c >> 12 & 63)); s += (char)(0x80 | (c >> 6 & 63)); s += (char)(0x80 | (c & 63)); }
  }
  bool hex4(uint32_t& v) {
    if (e - p < 4) return fail("обрезанная \\u-последовательность");
    v = 0; for (int i = 0; i < 4; i++) { char c = *p++; v <<= 4;
      if (c >= '0' && c <= '9') v |= c - '0'; else if (c >= 'a' && c <= 'f') v |= c - 'a' + 10; else if (c >= 'A' && c <= 'F') v |= c - 'A' + 10; else return fail("плохая \\u-последовательность"); }
    return true;
  }
  bool str(std::string& s) {
    if (p >= e || *p != '"') return fail("ожидалась строка");
    p++;
    while (p < e && *p != '"') {
      unsigned char c = (unsigned char)*p++;
      if (c != '\\') { s += (char)c; continue; }
      if (p >= e) return fail("обрезанная строка");
      char x = *p++;
      switch (x) {
        case '"': s += '"'; break; case '\\': s += '\\'; break; case '/': s += '/'; break;
        case 'b': s += '\b'; break; case 'f': s += '\f'; break; case 'n': s += '\n'; break; case 'r': s += '\r'; break; case 't': s += '\t'; break;
        case 'u': {
          uint32_t u; if (!hex4(u)) return false;
          if (u >= 0xD800 && u < 0xDC00 && e - p >= 6 && p[0] == '\\' && p[1] == 'u') {   // суррогатная пара
            const char* save = p; p += 2; uint32_t l; if (!hex4(l)) return false;
            if (l >= 0xDC00 && l < 0xE000) u = 0x10000 + ((u - 0xD800) << 10) + (l - 0xDC00); else p = save;
          }
          utf8(u, s); break;
        }
        default: return fail("плохая escape-последовательность");
      }
    }
    if (p >= e) return fail("строка не закрыта");
    p++; return true;
  }
  bool value(Json& v) {
    ws(); if (p >= e) return fail("неожиданный конец");
    char c = *p;
    if (c == '{') {
      if (++depth > 512) return fail("слишком глубокая вложенность");
      p++; v = Json::object(); ws();
      if (p < e && *p == '}') { p++; depth--; return true; }
      for (;;) {
        ws(); std::string k; if (!str(k)) return false; ws();
        if (p >= e || *p != ':') return fail("ожидалось ':'");
        p++;
        Json x; if (!value(x)) return false;
        v.set(k, std::move(x)); ws();
        if (p < e && *p == ',') { p++; continue; }
        if (p < e && *p == '}') { p++; break; }
        return fail("ожидалось ',' или '}'");
      }
      depth--; return true;
    }
    if (c == '[') {
      if (++depth > 512) return fail("слишком глубокая вложенность");
      p++; v = Json::array(); ws();
      if (p < e && *p == ']') { p++; depth--; return true; }
      for (;;) {
        Json x; if (!value(x)) return false; v.a.push_back(std::move(x)); ws();
        if (p < e && *p == ',') { p++; continue; }
        if (p < e && *p == ']') { p++; break; }
        return fail("ожидалось ',' или ']'");
      }
      depth--; return true;
    }
    if (c == '"') { v = Json(); v.t = Json::Str; return str(v.s); }
    if (e - p >= 4 && !std::memcmp(p, "true", 4)) { p += 4; v = Json::boolean(true); return true; }
    if (e - p >= 5 && !std::memcmp(p, "false", 5)) { p += 5; v = Json::boolean(false); return true; }
    if (e - p >= 4 && !std::memcmp(p, "null", 4)) { p += 4; v = Json(); return true; }
    if (c == '-' || (c >= '0' && c <= '9')) {
      const char* s = p; if (*p == '-') p++;
      while (p < e && ((*p >= '0' && *p <= '9') || *p == '.' || *p == 'e' || *p == 'E' || *p == '+' || *p == '-')) p++;
#ifdef __ANDROID__
      // libc++ из NDK не умеет from_chars для double; strtod в Android не зависит от локали
      std::string num(s, p); char* end = nullptr; double d = strtod(num.c_str(), &end);
      if (end != num.c_str() + num.size()) return fail("плохое число");
#else
      double d = 0; auto r = std::from_chars(s, p, d);   // без локали
      if (r.ec == std::errc::result_out_of_range) d = (*s == '-') ? -HUGE_VAL : HUGE_VAL;
      else if (r.ec != std::errc() || r.ptr != p) return fail("плохое число");
#endif
      v = Json::number(d); return true;
    }
    return fail("неожиданный символ");
  }
};
}
bool Json::parse(const char* p, size_t len, Json& out, std::string* err) {
  Parser P{p, p + len, {}, 0};
  if (len >= 3 && (unsigned char)p[0] == 0xEF && (unsigned char)p[1] == 0xBB && (unsigned char)p[2] == 0xBF) P.p += 3;   // BOM
  Json v; bool ok = P.value(v);
  if (ok) { P.ws(); if (P.p != P.e) ok = P.fail("лишние символы после JSON"); }
  if (!ok) { if (err) *err = P.err + " (позиция " + std::to_string(P.p - p) + ")"; return false; }
  out = std::move(v); return true;
}
