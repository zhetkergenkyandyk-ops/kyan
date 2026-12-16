#include "cli.h"
#include "core/util.h"
#include "render/vzm.h"
#include "render/nsub.h"
#include "render/import.h"
#include "core/numtext.h"
#include "scene/node.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace cli {
namespace {
void attachConsole() {   // exe собран как оконное приложение: вывод — в консоль, из которой запустили
#ifdef _WIN32
  if (AttachConsole(ATTACH_PARENT_PROCESS) || AllocConsole()) { (void)freopen("CONOUT$", "w", stdout); (void)freopen("CONOUT$", "w", stderr); SetConsoleOutputCP(CP_UTF8); }
#endif
}
std::string swapExt(const std::string& p, const char* e) { size_t s = p.find_last_of("/\\"), d = p.rfind('.'); return (d != std::string::npos && (s == std::string::npos || d > s) ? p.substr(0, d) : p) + e; }
bool readIn(const std::string& f, std::vector<uint8_t>& b) { if (fs::readBytes(f, b)) return true; fprintf(stderr, "нет файла: %s\n", f.c_str()); return false; }
bool writeOut(const std::string& f, const std::vector<uint8_t>& b) { if (fs::writeBytes(f, b.data(), b.size())) return true; fprintf(stderr, "не записать: %s\n", f.c_str()); return false; }
// имя файла из архива — только внутри папки назначения
bool safeName(const std::string& n) {
  if (n.empty() || n[0] == '/' || n[0] == '\\' || n.find(':') != std::string::npos) return false;
  size_t i = 0; while (i <= n.size()) { size_t j = n.find_first_of("/\\", i); if (j == std::string::npos) j = n.size(); std::string part = n.substr(i, j - i); if (part == ".." || part == ".") return false; i = j + 1; }
  return true;
}
}  // namespace

int run(int argc, char** argv) {
  if (argc < 2) return -1;
  std::string cmd = argv[1];
  if (cmd != "--vzm2glb" && cmd != "--vzm-list" && cmd != "--vzm-extract" && cmd != "--nsub-build" && cmd != "--nsub2glb" && cmd != "--nsub-check" && cmd != "--model2glb" && cmd != "--model-formats" &&
      cmd != "--precision-test") return -1;
  attachConsole();
  if (cmd == "--precision-test") {   // формулы в полях, запись чисел в сцену без потерь, разбор векторов и цветов
    std::string rep; int fails = numtext::selfTest(rep);
    // значения свойств: текст сцены → значение → текст — без изменений, и число то же до последнего бита
    uint32_t st = 2024; int bad = 0;
    for (int k = 0; k < 20000; k++) {
      auto rnd = [&]() { st = st * 1664525u + 1013904223u; return (float)((st >> 8) / 16777216.0 * 2000 - 1000) * (k % 3 == 0 ? 1e-3f : 1.f); };
      Var v = Var::Vec3({rnd(), rnd(), rnd()}); Var b = Var::parse(v.text());
      Var f = Var::Float((double)rnd() / 7); Var g = Var::parse(f.text());
      if (!(b == v) || b.text() != v.text() || !(g == f) || g.text() != f.text() || (float)g.f != (float)f.f) {
        if (bad < 3) printf("  %s -> %s | %s -> %s\n", v.text().c_str(), b.text().c_str(), f.text().c_str(), g.text().c_str()); bad++; }
    }
    char b[160]; snprintf(b, sizeof b, "Значения сцены: %d из 20000 векторов и чисел изменились после записи и чтения\n", bad); rep += b; if (bad) fails++;
    fputs(rep.c_str(), stdout);
    printf(fails ? "ПРОВАЛ: ошибок — %d\n" : "Всё точно: ошибок нет\n", fails); return fails ? 1 : 0;
  }
  std::vector<std::string> pos; nsub::BuildOpt bo; int level = -1;
  for (int i = 2; i < argc; i++) {
    std::string a = argv[i]; auto val = [&]() -> const char* { return i + 1 < argc ? argv[++i] : ""; };
    if (a == "--base") bo.baseTris = atoi(val()); else if (a == "--eps") bo.eps = atof(val()); else if (a == "--levels") bo.levels = atoi(val());
    else if (a == "--threads") bo.threads = atoi(val()); else if (a == "--level") level = atoi(val()); else pos.push_back(a);
  }
  if (cmd == "--model-formats") { printf("Quanta читает модели: *.glb *.gltf *.vzm *.nsub %s\n", imp::patterns().c_str()); return 0; }
  if (pos.empty()) { fprintf(stderr, "не указан входной файл\n"); return 2; }
  std::vector<uint8_t> in; std::string err;
  double t0 = nowSec();
  if (cmd == "--model2glb") {   // FBX, OBJ, DAE, 3DS, BLEND, STL, … → .glb (текстуры внутри, PNG/JPEG)
    if (!readIn(pos[0], in)) return 1;
    std::vector<uint8_t> glb; std::string info; imp::Opt o; o.pngImages = true; std::vector<std::string> deps; o.deps = &deps;
    if (!imp::toGlb(fs::normalize(pos[0]), in, glb, err, &info, o)) { fprintf(stderr, "ошибка: %s\n", err.c_str()); return 1; }
    std::string out = pos.size() > 1 ? pos[1] : swapExt(pos[0], ".glb"); if (!writeOut(out, glb)) return 1;
    printf("готово: %s — %s (%.0f мс)\n", out.c_str(), info.c_str(), (nowSec() - t0) * 1000);
    if (!deps.empty()) { printf("прочитаны и вшиты в .glb:"); for (auto& d : deps) printf(" %s", fs::filename(d).c_str()); printf("\n"); }
    return 0;
  }
  if (cmd == "--vzm2glb") {
    if (!readIn(pos[0], in)) return 1;
    std::vector<uint8_t> glb; if (!vzm::toGlb(in.data(), in.size(), glb, err, true)) { fprintf(stderr, "ошибка: %s\n", err.c_str()); return 1; }
    std::string out = pos.size() > 1 ? pos[1] : swapExt(pos[0], ".glb"); if (!writeOut(out, glb)) return 1;
    printf("готово: %s (%zu байт, %.0f мс)\n", out.c_str(), glb.size(), (nowSec() - t0) * 1000); return 0;
  }
  if (cmd == "--vzm-list") {
    if (!readIn(pos[0], in)) return 1;
    std::vector<vzm::Entry> e; if (!vzm::list(in.data(), in.size(), e, err)) { fprintf(stderr, "ошибка: %s\n", err.c_str()); return 1; }
    static const char* M[] = {"как есть", "deflate", "LZ"};
    for (auto& x : e) printf("%10u %10u  %-8s %s\n", x.size, x.len, x.method >= 0 && x.method < 3 ? M[x.method] : "?", x.name.c_str());
    return 0;
  }
  if (cmd == "--vzm-extract") {
    if (!readIn(pos[0], in)) return 1;
    std::map<std::string, std::vector<uint8_t>> F; if (!vzm::unpack(in.data(), in.size(), F, err)) { fprintf(stderr, "ошибка: %s\n", err.c_str()); return 1; }
    std::string dir = pos.size() > 1 ? pos[1] : swapExt(pos[0], "_files"); int n = 0;
    for (auto& kv : F) {
      if (!safeName(kv.first)) { fprintf(stderr, "пропущен файл с недопустимым именем: %s\n", kv.first.c_str()); continue; }
      std::string f = fs::join(dir, kv.first); fs::mkdirs(fs::parent(f)); if (!writeOut(f, kv.second)) return 1; n++;
    }
    printf("готово: %s (%d файлов)\n", dir.c_str(), n); return 0;
  }
  if (cmd == "--nsub-build") {
    if (pos.size() < 2) { fprintf(stderr, "нужно: --nsub-build вход.glb выход.nsub\n"); return 2; }
    std::vector<uint8_t> out; std::string rep;
    bool ok = nsub::build(pos[0], out, bo, err, &rep); fputs(rep.c_str(), stdout);
    if (!ok) { fprintf(stderr, "ошибка: %s\n", err.c_str()); return 1; }
    if (!writeOut(pos[1], out)) return 1;
    printf("готово: %s (%.1f с)\n", pos[1].c_str(), nowSec() - t0); return 0;
  }
  if (cmd == "--nsub-check") {
    if (pos.size() < 2) { fprintf(stderr, "нужно: --nsub-check исходник.glb файл.nsub\n"); return 2; }
    if (!readIn(pos[1], in)) return 1;
    std::string rep; bool ok = nsub::check(pos[0], in.data(), in.size(), rep, err, bo.threads); fputs(rep.c_str(), stdout);
    if (!ok) { fprintf(stderr, "ошибка: %s\n", err.c_str()); return 1; }
    printf("(%.1f с)\n", nowSec() - t0); return 0;
  }
  // --nsub2glb
  if (!readIn(pos[0], in)) return 1;
  std::vector<uint8_t> glb; std::string info; if (!nsub::toGlb(in.data(), in.size(), glb, err, level, &info)) { fprintf(stderr, "ошибка: %s\n", err.c_str()); return 1; }
  std::string out = pos.size() > 1 ? pos[1] : swapExt(pos[0], ".glb"); if (!writeOut(out, glb)) return 1;
  printf("готово: %s — %s (%.0f мс)\n", out.c_str(), info.c_str(), (nowSec() - t0) * 1000); return 0;
}
}  // namespace cli
