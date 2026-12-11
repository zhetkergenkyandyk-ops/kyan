// Quanta: маленький JSON — разбор и запись (manifest.json в .vzm, метаданные .nsub, правка glTF-JSON).
// Порядок полей объекта сохраняется; повтор ключа при разборе заменяет значение (как JSON.parse).
#pragma once
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

struct Json {
  enum Type : uint8_t { Null, Bool, Num, Str, Arr, Obj };
  Type t = Null; bool b = false; double n = 0; std::string s;
  std::vector<Json> a; std::vector<std::pair<std::string, Json>> o;

  Json() = default;
  static Json number(double v) { Json j; j.t = Num; j.n = v; return j; }
  static Json boolean(bool v) { Json j; j.t = Bool; j.b = v; return j; }
  static Json string(std::string v) { Json j; j.t = Str; j.s = std::move(v); return j; }
  static Json array() { Json j; j.t = Arr; return j; }
  static Json object() { Json j; j.t = Obj; return j; }

  bool isNum() const { return t == Num; }
  bool isStr() const { return t == Str; }
  bool isArr() const { return t == Arr; }
  bool isObj() const { return t == Obj; }
  size_t size() const { return t == Arr ? a.size() : t == Obj ? o.size() : 0; }
  const Json* get(const std::string& k) const;          // поле объекта или nullptr
  Json* get(const std::string& k);
  Json& set(const std::string& k, Json v);              // заменить или добавить в конец
  void erase(const std::string& k);
  Json& push(Json v) { if (t != Arr) { *this = array(); } a.push_back(std::move(v)); return a.back(); }
  double num(double def = 0) const { return t == Num ? n : def; }
  const std::string& str() const { return s; }

  std::string dump() const;                             // компактно, как JSON.stringify
  void dump(std::string& out) const;
  static bool parse(const char* p, size_t len, Json& out, std::string* err = nullptr);
  static bool parse(const std::string& s, Json& out, std::string* err = nullptr) { return parse(s.data(), s.size(), out, err); }
};
