#ifdef __ANDROID__
#include <android/log.h>
#endif
#include "util.h"
#include <cstdarg>
#include <cstring>
#include <cstdio>
#include <chrono>
#include <atomic>
#include <mutex>
#include <algorithm>
#include <filesystem>
#include <map>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>
#endif

namespace sfs = std::filesystem;

// ---------------- журнал ----------------
static std::mutex g_logMx;
static std::vector<std::function<void(LogLevel, const std::string&)>> g_sinks;
static FILE* g_logFile = nullptr; static bool g_logTried = false;

void logSink(std::function<void(LogLevel, const std::string&)> f) { std::lock_guard<std::mutex> lk(g_logMx); g_sinks.push_back(std::move(f)); }
void logMsg(LogLevel lv, const std::string& s) {
  std::lock_guard<std::mutex> lk(g_logMx);
  const char* pre = lv == LogLevel::Error ? "ERROR: " : lv == LogLevel::Warning ? "WARNING: " : "";
  fprintf(stderr, "%s%s\n", pre, s.c_str());
#ifdef __ANDROID__
  __android_log_print(lv == LogLevel::Error ? ANDROID_LOG_ERROR : lv == LogLevel::Warning ? ANDROID_LOG_WARN : ANDROID_LOG_INFO, "Quanta", "%s", s.c_str());
#endif
  if (!g_logFile && !g_logTried) { std::string p = fs::join(fs::configDir(), "quanta_log.txt"); fs::mkdirs(fs::configDir()); g_logTried = true;
#ifdef _WIN32
    g_logFile = _wfopen(std::filesystem::u8path(p).wstring().c_str(), L"w");   // имя пользователя кириллицей
#else
    g_logFile = fopen(p.c_str(), "w");
#endif
  }
  if (g_logFile) { fprintf(g_logFile, "%s%s\n", pre, s.c_str()); fflush(g_logFile); }
  for (auto& f : g_sinks) f(lv, s);
}
#define LOGV(lv) char buf[4096]; va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap); logMsg(lv, buf);
void logf(const char* fmt, ...) { LOGV(LogLevel::Info) }
void logw(const char* fmt, ...) { LOGV(LogLevel::Warning) }
void loge(const char* fmt, ...) { LOGV(LogLevel::Error) }

std::string lowerU8(const std::string& s) {
  std::string r = s; for (size_t i = 0; i < r.size(); i++) { unsigned char c = r[i], d = i + 1 < r.size() ? r[i + 1] : 0;
    if (c == 0xD0 && d >= 0x90 && d <= 0x9F) r[++i] = (char)(d + 0x20); else if (c == 0xD0 && d >= 0xA0 && d <= 0xAF) { r[i] = (char)0xD1; r[++i] = (char)(d - 0x20); }
    else if ((c == 0xD0 && d == 0x81) || (c == 0xD1 && d == 0x91)) { r[i] = (char)0xD0; r[++i] = (char)0xB5; } else if (c < 0x80) r[i] = (char)tolower(c); }
  return r;   // длина та же: место буквы не сдвигается
}
double nowSec() { using namespace std::chrono; return duration<double>(steady_clock::now().time_since_epoch()).count(); }
static std::atomic<uint32_t> g_rs{0x9E3779B9u};
void frandSeed(uint32_t s) { g_rs.store(s * 2654435761u | 1u); }
float frand() { uint32_t x = g_rs.load(); x ^= x << 13; x ^= x >> 17; x ^= x << 5; g_rs.store(x); return (x >> 8) * (1.f / 16777216.f); }

// ---------------- файлы ----------------
namespace fs {
static std::map<std::string, std::vector<uint8_t>> g_pack; static bool g_packOn = false;
static bool isPck(const std::string& p) { return p.rfind("pck://", 0) == 0; }
static std::string pckKey(const std::string& p) { std::string k = normalize(p.substr(6)); while (!k.empty() && k[0] == '/') k.erase(0, 1); while (!k.empty() && k.back() == '/') k.pop_back(); return k; }
static sfs::path P(const std::string& s) { return sfs::u8path(s); }
static std::string S(const sfs::path& p) { auto u = p.u8string(); return normalize(std::string(u.begin(), u.end())); }

bool readBytes(const std::string& path, std::vector<uint8_t>& out) {
  if (isPck(path)) { auto it = g_pack.find(pckKey(path)); if (it == g_pack.end()) return false; out = it->second; return true; }
#ifdef _WIN32
  FILE* f = _wfopen(P(path).wstring().c_str(), L"rb");
#else
  FILE* f = fopen(path.c_str(), "rb");
#endif
  if (!f) return false;
  fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
  out.resize(n > 0 ? (size_t)n : 0); size_t r = n > 0 ? fread(out.data(), 1, (size_t)n, f) : 0; fclose(f);
  return r == out.size();
}
bool readText(const std::string& path, std::string& out) { std::vector<uint8_t> b; if (!readBytes(path, b)) return false; out.assign(b.begin(), b.end()); return true; }
bool writeBytes(const std::string& path, const void* data, size_t n) {
  mkdirs(parent(path));
#ifdef _WIN32
  FILE* f = _wfopen(P(path).wstring().c_str(), L"wb");
#else
  FILE* f = fopen(path.c_str(), "wb");
#endif
  if (!f) return false; size_t w = fwrite(data, 1, n, f); fclose(f); return w == n;
}
bool writeText(const std::string& path, const std::string& s) { return writeBytes(path, s.data(), s.size()); }
static bool pckDir(const std::string& k) { if (k.empty()) return g_packOn; std::string pre = k + "/"; auto it = g_pack.lower_bound(pre); return it != g_pack.end() && it->first.rfind(pre, 0) == 0; }
bool exists(const std::string& path) { if (isPck(path)) { std::string k = pckKey(path); return g_pack.count(k) || pckDir(k); } std::error_code ec; return !path.empty() && sfs::exists(P(path), ec); }
int64_t mtime(const std::string& path) { if (isPck(path)) return g_pack.count(pckKey(path)) ? 1 : 0; std::error_code ec; auto t = sfs::last_write_time(P(path), ec); if (ec) return 0; return (int64_t)t.time_since_epoch().count(); }
int64_t mtimeUnix(const std::string& path) {
  if (isPck(path)) return 0; std::error_code ec; auto t = sfs::last_write_time(P(path), ec); if (ec) return 0;
  auto sys = std::chrono::time_point_cast<std::chrono::seconds>(t - sfs::file_time_type::clock::now() + std::chrono::system_clock::now());
  return (int64_t)sys.time_since_epoch().count();
}
bool copyFile(const std::string& a, const std::string& b) { std::error_code ec; mkdirs(parent(b)); sfs::copy_file(P(a), P(b), sfs::copy_options::overwrite_existing, ec); return !ec; }
bool isDir(const std::string& path) { if (isPck(path)) return pckDir(pckKey(path)); std::error_code ec; return sfs::is_directory(P(path), ec); }
bool mkdirs(const std::string& path) { if (path.empty()) return true; std::error_code ec; sfs::create_directories(P(path), ec); return isDir(path); }
bool remove(const std::string& path) { std::error_code ec; return sfs::remove(P(path), ec); }
bool rename(const std::string& a, const std::string& b) { std::error_code ec; sfs::rename(P(a), P(b), ec); return !ec; }
std::vector<Entry> list(const std::string& dir) {
  std::vector<Entry> v; std::error_code ec;
  if (isPck(dir)) { std::string k = pckKey(dir), pre = k.empty() ? "" : k + "/"; std::map<std::string, bool> seen;
    for (auto& kv : g_pack) { if (kv.first.rfind(pre, 0) != 0) continue; std::string rest = kv.first.substr(pre.size()); size_t sl = rest.find('/');
      if (sl == std::string::npos) v.push_back({rest, false, kv.second.size()}); else if (!seen[rest.substr(0, sl)]) { seen[rest.substr(0, sl)] = true; v.push_back({rest.substr(0, sl), true, 0}); } }
    return v; }
  for (auto& e : sfs::directory_iterator(P(dir), ec)) {
    std::string n = S(e.path().filename()); if (n.empty() || n[0] == '.') continue;
    bool d = e.is_directory(ec); v.push_back({n, d, d ? 0 : (uint64_t)e.file_size(ec)});
  }
  std::sort(v.begin(), v.end(), [](const Entry& a, const Entry& b) {
    if (a.dir != b.dir) return a.dir;
    std::string x = a.name, y = b.name; for (auto& c : x) c = (char)tolower((unsigned char)c); for (auto& c : y) c = (char)tolower((unsigned char)c); return x < y; });
  return v;
}
// ---- пак: «QPCK», u32 число, [u32 длина имени, имя, u64 размер, байты]…; встроенный — в конце exe: u64 смещение + «QPCKEND!» ----
static bool readPackAt(FILE* f, uint64_t off) {
  if (fseek(f, (long)off, SEEK_SET) != 0) return false; char mg[4]; uint32_t n = 0;
  if (fread(mg, 1, 4, f) != 4 || memcmp(mg, "QPCK", 4) != 0 || fread(&n, 4, 1, f) != 1) return false;
  for (uint32_t i = 0; i < n; i++) { uint32_t ln = 0; uint64_t sz = 0; if (fread(&ln, 4, 1, f) != 1 || ln > 4096) return false; std::string nm(ln, 0);
    if (fread(&nm[0], 1, ln, f) != ln || fread(&sz, 8, 1, f) != 1) return false; std::vector<uint8_t> b(sz); if (sz && fread(b.data(), 1, sz, f) != sz) return false;
    g_pack[nm] = std::move(b); }
  return true;
}
static FILE* openR(const std::string& p) {
#ifdef _WIN32
  return _wfopen(P(p).wstring().c_str(), L"rb");
#else
  return fopen(p.c_str(), "rb");
#endif
}
uint64_t embeddedPackOffset(const std::string& exe) {
  FILE* f = openR(exe); if (!f) return 0; uint64_t off = 0; char mg[8];
  if (fseek(f, -16, SEEK_END) == 0 && fread(&off, 8, 1, f) == 1 && fread(mg, 1, 8, f) == 8 && memcmp(mg, "QPCKEND!", 8) == 0) {} else off = 0;
  fclose(f); return off;
}
bool mountPack(const std::string& file, uint64_t off) { FILE* f = openR(file); if (!f) return false; g_pack.clear(); bool ok = readPackAt(f, off); fclose(f); g_packOn = ok; return ok; }
// пак в памяти (Android: assets/game.pck внутри APK)
bool mountPackMem(const void* data, size_t size) {
#ifdef _WIN32
  (void)data; (void)size; return false;
#else
  FILE* f = fmemopen(const_cast<void*>(data), size, "rb"); if (!f) return false; g_pack.clear(); bool ok = readPackAt(f, 0); fclose(f); g_packOn = ok; return ok;
#endif
}
bool packMounted() { return g_packOn; }
bool writePack(const std::string& out, const std::string& srcDir, const std::vector<std::string>& files, bool append, std::string* err) {
  mkdirs(parent(out));
#ifdef _WIN32
  FILE* f = _wfopen(P(out).wstring().c_str(), append ? L"ab" : L"wb");
#else
  FILE* f = fopen(out.c_str(), append ? "ab" : "wb");
#endif
  if (!f) { if (err) *err = "не открыт для записи: " + out; return false; }
  fseek(f, 0, SEEK_END); uint64_t start = (uint64_t)ftell(f);
  fwrite("QPCK", 1, 4, f); uint32_t n = (uint32_t)files.size(); fwrite(&n, 4, 1, f);
  for (auto& rel : files) { std::vector<uint8_t> b; if (!readBytes(join(srcDir, rel), b)) { if (err) *err = "не прочитан " + rel; fclose(f); return false; }
    uint32_t ln = (uint32_t)rel.size(); uint64_t sz = b.size(); fwrite(&ln, 4, 1, f); fwrite(rel.data(), 1, ln, f); fwrite(&sz, 8, 1, f); if (sz) fwrite(b.data(), 1, sz, f); }
  if (append) { fwrite(&start, 8, 1, f); fwrite("QPCKEND!", 1, 8, f); }
  fclose(f); return true;
}
std::string normalize(const std::string& p) { std::string s = p; for (auto& c : s) if (c == '\\') c = '/'; return s; }
std::string join(const std::string& a, const std::string& b) {
  if (a.empty()) return b; if (b.empty()) return a;
  std::string x = normalize(a); if (x.back() == '/') x.pop_back(); std::string y = normalize(b); if (y[0] == '/') y.erase(0, 1); return x + "/" + y;
}
std::string parent(const std::string& p) { std::string s = normalize(p); while (s.size() > 1 && s.back() == '/') s.pop_back(); size_t i = s.rfind('/'); return i == std::string::npos ? "" : i == 0 ? "/" : s.substr(0, i); }
std::string filename(const std::string& p) { std::string s = normalize(p); size_t i = s.rfind('/'); return i == std::string::npos ? s : s.substr(i + 1); }
std::string ext(const std::string& p) { std::string f = filename(p); size_t i = f.rfind('.'); if (i == std::string::npos) return ""; std::string e = f.substr(i); for (auto& c : e) c = (char)tolower((unsigned char)c); return e; }
std::string stem(const std::string& p) { std::string f = filename(p); size_t i = f.rfind('.'); return i == std::string::npos ? f : f.substr(0, i); }
std::string home() {
#ifdef _WIN32
  wchar_t buf[MAX_PATH]; if (SHGetFolderPathW(nullptr, CSIDL_PERSONAL, nullptr, 0, buf) == S_OK) return S(sfs::path(buf));
  return "C:/";
#else
  const char* h = getenv("HOME"); return h ? h : "/";
#endif
}
std::string configDir() {
#ifdef _WIN32
  wchar_t buf[MAX_PATH]; if (SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, 0, buf) == S_OK) return S(sfs::path(buf) / L"Quanta");
  return "Quanta";
#else
  const char* x = getenv("XDG_CONFIG_HOME"); return x ? join(x, "quanta") : join(home(), ".config/quanta");
#endif
}
std::string exePath() {
#ifdef _WIN32
  wchar_t buf[MAX_PATH]; GetModuleFileNameW(nullptr, buf, MAX_PATH); return S(sfs::path(buf));
#else
  std::error_code ec; return S(sfs::read_symlink("/proc/self/exe", ec));
#endif
}
}
