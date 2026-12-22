// raster — ортографический растеризатор для карточек листвы: треугольники (x,y,z — уже в осях кадра, z к зрителю), UV, нормали, материал
// вход: tris.bin (int32 N; N×(3×(x y z u v nx ny nz), int32 mat)), tex_K.raw (int32 w,h; RGBA8 sRGB + A), выход out.raw: float32 W×H×(r g b a nx ny nz d)
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <vector>
#include <algorithm>
#include <cstdint>
#include <string>
struct V { float x, y, z, u, v, nx, ny, nz; }; struct T { V a[3]; int32_t m; };
struct Tex { int w = 0, h = 0; std::vector<uint8_t> p; };
int main(int c, char** a) {   // raster dir W H x0 y0 x1 y1 ntex cut
  std::string d = a[1]; int W = atoi(a[2]), H = atoi(a[3]); float x0 = atof(a[4]), y0 = atof(a[5]), x1 = atof(a[6]), y1 = atof(a[7]); int nt = atoi(a[8]); float cut = atof(a[9]);
  FILE* f = fopen((d + "/tris.bin").c_str(), "rb"); int32_t n; if (!f || fread(&n, 4, 1, f) != 1) return 1; std::vector<T> t(n); if (fread(t.data(), sizeof(T), n, f) != (size_t)n) return 2; fclose(f);
  std::vector<Tex> tx(nt); for (int k = 0; k < nt; k++) { f = fopen((d + "/tex_" + std::to_string(k) + ".raw").c_str(), "rb"); int32_t s[2]; if (!f || fread(s, 4, 2, f) != 2) return 3; tx[k].w = s[0]; tx[k].h = s[1]; tx[k].p.resize((size_t)s[0] * s[1] * 4); if (!fread(tx[k].p.data(), 1, tx[k].p.size(), f)) return 4; fclose(f); }
  std::vector<float> zb((size_t)W * H, -1e30f), o((size_t)W * H * 8, 0.f); float lin[256]; for (int i = 0; i < 256; i++) { float s = i / 255.f; lin[i] = s <= .04045f ? s / 12.92f : std::pow((s + .055f) / 1.055f, 2.4f); }
  float sx = W / (x1 - x0), sy = H / (y1 - y0);
  for (auto& q : t) {
    float X[3], Y[3]; for (int k = 0; k < 3; k++) { X[k] = (q.a[k].x - x0) * sx; Y[k] = (y1 - q.a[k].y) * sy; }
    int ix0 = std::max(0, (int)std::floor(std::min({X[0], X[1], X[2]}))), ix1 = std::min(W - 1, (int)std::ceil(std::max({X[0], X[1], X[2]})));
    int iy0 = std::max(0, (int)std::floor(std::min({Y[0], Y[1], Y[2]}))), iy1 = std::min(H - 1, (int)std::ceil(std::max({Y[0], Y[1], Y[2]})));
    float D = (X[1] - X[0]) * (Y[2] - Y[0]) - (X[2] - X[0]) * (Y[1] - Y[0]); if (std::fabs(D) < 1e-9f) continue; const Tex& M = tx[q.m];
    for (int y = iy0; y <= iy1; y++) for (int x = ix0; x <= ix1; x++) {
      float px = x + .5f, py = y + .5f; float w1 = ((px - X[0]) * (Y[2] - Y[0]) - (X[2] - X[0]) * (py - Y[0])) / D, w2 = ((X[1] - X[0]) * (py - Y[0]) - (px - X[0]) * (Y[1] - Y[0])) / D, w0 = 1 - w1 - w2;
      if (w0 < 0 || w1 < 0 || w2 < 0) continue; auto L = [&](float V::*m) { return q.a[0].*m * w0 + q.a[1].*m * w1 + q.a[2].*m * w2; };
      float z = L(&V::z); size_t i = (size_t)y * W + x; if (z <= zb[i]) continue;
      float u = L(&V::u), v = L(&V::v); u -= std::floor(u); v -= std::floor(v); size_t k = ((size_t)std::min((int)(v * M.h), M.h - 1) * M.w + std::min((int)(u * M.w), M.w - 1)) * 4;
      if (M.p[k + 3] < cut * 255) continue; zb[i] = z; float* r = &o[i * 8]; for (int j = 0; j < 3; j++) r[j] = lin[M.p[k + j]]; r[3] = 1;
      float N[3] = {L(&V::nx), L(&V::ny), L(&V::nz)}; float l = std::sqrt(N[0] * N[0] + N[1] * N[1] + N[2] * N[2]) + 1e-9f; float sg = N[2] < 0 ? -1.f : 1.f; for (int j = 0; j < 3; j++) r[4 + j] = N[j] / l * sg; r[7] = z; }
  }
  f = fopen((d + "/out.raw").c_str(), "wb"); fwrite(o.data(), 4, o.size(), f); fclose(f); return 0;
}
