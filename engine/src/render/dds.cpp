// Картинки DDS (DirectDraw Surface) → RGBA8: частый формат текстур в моделях из игр (FBX, OBJ, X, 3DS).
// Только верхний уровень детализации. BC1 (DXT1), BC2 (DXT3), BC3 (DXT5), BC4 (ATI1), BC5 (ATI2, нормали),
// BC7, а также несжатые 32/24/16 бит по маскам каналов (заголовок DX10 тоже понимается).
#include "dds.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace dds {
namespace {
uint32_t r32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
uint16_t r16(const uint8_t* p) { return (uint16_t)(p[0] | p[1] << 8); }
void c565(uint16_t c, uint8_t* o) { int r = c >> 11 & 31, g = c >> 5 & 63, b = c & 31; o[0] = (uint8_t)(r * 255 / 31); o[1] = (uint8_t)(g * 255 / 63); o[2] = (uint8_t)(b * 255 / 31); o[3] = 255; }
// цвет BC1: 4 цвета; в BC1 при c0 <= c1 — 3 цвета и прозрачный
void colorBlock(const uint8_t* b, uint8_t out[16][4], bool bc1) {
  uint16_t a = r16(b), c = r16(b + 2); uint8_t pal[4][4]; c565(a, pal[0]); c565(c, pal[1]);
  if (a > c || !bc1) for (int k = 0; k < 3; k++) { pal[2][k] = (uint8_t)((2 * pal[0][k] + pal[1][k]) / 3); pal[3][k] = (uint8_t)((pal[0][k] + 2 * pal[1][k]) / 3); }
  else for (int k = 0; k < 3; k++) { pal[2][k] = (uint8_t)((pal[0][k] + pal[1][k]) / 2); pal[3][k] = 0; }
  pal[2][3] = 255; pal[3][3] = (a > c || !bc1) ? 255 : 0;
  uint32_t idx = r32(b + 4);
  for (int i = 0; i < 16; i++) std::memcpy(out[i], pal[idx >> (2 * i) & 3], 4);
}
// канал BC4 (альфа BC3, каналы BC4/BC5)
void alphaBlock(const uint8_t* b, uint8_t out[16][4], int ch) {
  int a0 = b[0], a1 = b[1]; int pal[8]; pal[0] = a0; pal[1] = a1;
  if (a0 > a1) for (int k = 1; k < 7; k++) pal[k + 1] = ((7 - k) * a0 + k * a1) / 7;
  else { for (int k = 1; k < 5; k++) pal[k + 1] = ((5 - k) * a0 + k * a1) / 5; pal[6] = 0; pal[7] = 255; }
  uint64_t bits = 0; for (int k = 0; k < 6; k++) bits |= (uint64_t)b[2 + k] << (8 * k);
  for (int i = 0; i < 16; i++) out[i][ch] = (uint8_t)pal[bits >> (3 * i) & 7];
}

// ---- BC7 ----
struct Bits { const uint8_t* p; int pos = 0; uint32_t get(int n) { uint32_t v = 0; for (int i = 0; i < n; i++, pos++) v |= (uint32_t)(p[pos >> 3] >> (pos & 7) & 1) << i; return v; } };
const uint8_t W2[] = {0, 21, 43, 64}, W3[] = {0, 9, 18, 27, 37, 46, 55, 64}, W4[] = {0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64};
const uint16_t P2[64] = {0xcccc, 0x8888, 0xeeee, 0xecc8, 0xc880, 0xfeec, 0xfec8, 0xec80, 0xc800, 0xffec, 0xfe80, 0xe800, 0xffe8, 0xff00, 0xfff0, 0xf000,
  0xf710, 0x008e, 0x7100, 0x08ce, 0x008c, 0x7310, 0x3100, 0x8cce, 0x088c, 0x3110, 0x6666, 0x366c, 0x17e8, 0x0ff0, 0x718e, 0x399c,
  0xaaaa, 0xf0f0, 0x5a5a, 0x33cc, 0x3c3c, 0x55aa, 0x9696, 0xa55a, 0x73ce, 0x13c8, 0x324c, 0x3bdc, 0x6996, 0xc33c, 0x9966, 0x0660,
  0x0272, 0x04e4, 0x4e40, 0x2720, 0xc936, 0x936c, 0x39c6, 0x639c, 0x9336, 0x9cc6, 0x817e, 0xe718, 0xccf0, 0x0fcc, 0x7744, 0xee22};
const uint32_t P3[64] = {0xaa685050, 0x6a5a5040, 0x5a5a4200, 0x5450a0a8, 0xa5a50000, 0xa0a05050, 0x5555a0a0, 0x5a5a5050, 0xaa550000, 0xaa555500, 0xaaaa5500, 0x90909090, 0x94949494, 0xa4a4a4a4, 0xa9a59450, 0x2a0a4250,
  0xa5945040, 0x0a425054, 0xa5a5a500, 0x55a0a0a0, 0xa8a85454, 0x6a6a4040, 0xa4a45000, 0x1a1a0500, 0x0050a4a4, 0xaaa59090, 0x14696914, 0x69691400, 0xa08585a0, 0xaa821414, 0x50a4a450, 0x6a5a0200,
  0xa9a58000, 0x5090a0a8, 0xa8a09050, 0x24242424, 0x00aa5500, 0x24924924, 0x24499224, 0x50a50a50, 0x500aa550, 0xaaaa4444, 0x66660000, 0xa5a0a5a0, 0x50a050a0, 0x69286928, 0x44aaaa44, 0x66666600,
  0xaa444444, 0x54a854a8, 0x95809580, 0x96969600, 0xa85454a8, 0x80959580, 0xaa141414, 0x96960000, 0xaaaa1414, 0xa05050a0, 0xa0a5a5a0, 0x96000000, 0x40804080, 0xa9a8a9a8, 0xaaaaaa44, 0x2a4a5254};
const uint8_t A2[64] = {15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 2, 8, 2, 2, 8, 8, 15, 2, 8, 2, 2, 8, 8, 2, 2,
  15, 15, 6, 8, 2, 8, 15, 15, 2, 8, 2, 2, 2, 15, 15, 6, 6, 2, 6, 8, 15, 15, 2, 2, 15, 15, 15, 15, 15, 2, 2, 15};
const uint8_t A3a[64] = {3, 3, 15, 15, 8, 3, 15, 15, 8, 8, 6, 6, 6, 5, 3, 3, 3, 3, 8, 15, 3, 3, 6, 10, 5, 8, 8, 6, 8, 5, 15, 15,
  8, 15, 3, 5, 6, 10, 8, 15, 15, 3, 15, 5, 15, 15, 15, 15, 3, 15, 5, 5, 5, 8, 5, 10, 5, 10, 8, 13, 15, 12, 3, 3};
const uint8_t A3b[64] = {15, 8, 8, 3, 15, 15, 3, 8, 15, 15, 15, 15, 15, 15, 15, 8, 15, 8, 15, 3, 15, 8, 15, 8, 3, 15, 6, 10, 15, 15, 10, 8,
  15, 3, 15, 10, 10, 8, 9, 10, 6, 15, 8, 15, 3, 6, 6, 8, 15, 3, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 3, 15, 15, 8};
int subset(int ns, int part, int i) { if (ns == 1) return 0; if (ns == 2) return P2[part] >> i & 1; return P3[part] >> (2 * i) & 3; }
bool anchor(int ns, int part, int s, int i) { if (s == 0) return i == 0; if (ns == 2) return i == A2[part]; return i == (s == 1 ? A3a[part] : A3b[part]); }
uint8_t interp(int a, int b, int w) { return (uint8_t)((a * (64 - w) + b * w + 32) >> 6); }
void bc7Block(const uint8_t* blk, uint8_t out[16][4]) {
  int mode = 0; while (mode < 8 && !(blk[0] >> mode & 1)) mode++;
  if (mode == 8) { std::memset(out, 0, 64); return; }
  static const int NS[8] = {3, 2, 3, 2, 1, 1, 1, 2}, PB[8] = {4, 6, 6, 6, 0, 0, 0, 6}, RB[8] = {0, 0, 0, 0, 2, 2, 0, 0}, ISB[8] = {0, 0, 0, 0, 1, 0, 0, 0},
    CB[8] = {4, 6, 5, 7, 5, 7, 7, 5}, AB[8] = {0, 0, 0, 0, 6, 8, 7, 5}, EPB[8] = {1, 0, 0, 1, 0, 0, 1, 1}, SPB[8] = {0, 1, 0, 0, 0, 0, 0, 0},
    IB[8] = {3, 3, 2, 2, 2, 2, 4, 2}, IB2[8] = {0, 0, 0, 0, 3, 2, 0, 0};
  Bits bs{blk, mode + 1}; int ns = NS[mode]; int part = (int)bs.get(PB[mode]); int rot = (int)bs.get(RB[mode]); int isel = (int)bs.get(ISB[mode]);
  int ep[6][4] = {};
  for (int c = 0; c < 3; c++) for (int e = 0; e < ns * 2; e++) ep[e][c] = (int)bs.get(CB[mode]);
  for (int e = 0; e < ns * 2; e++) ep[e][3] = AB[mode] ? (int)bs.get(AB[mode]) : 255;
  int cb = CB[mode], ab = AB[mode];
  if (EPB[mode]) { for (int e = 0; e < ns * 2; e++) { int pbit = (int)bs.get(1); for (int c = 0; c < 4; c++) if (c < 3 || ab) ep[e][c] = ep[e][c] << 1 | pbit; } cb++; if (ab) ab++; }
  else if (SPB[mode]) { for (int s = 0; s < ns; s++) { int pbit = (int)bs.get(1); for (int e = 2 * s; e < 2 * s + 2; e++) for (int c = 0; c < 3; c++) ep[e][c] = ep[e][c] << 1 | pbit; } cb++; }
  for (int e = 0; e < ns * 2; e++) { for (int c = 0; c < 3; c++) ep[e][c] = (ep[e][c] << (8 - cb)) | (ep[e][c] >> (2 * cb - 8));
    if (ab) ep[e][3] = (ep[e][3] << (8 - ab)) | (ep[e][3] >> (2 * ab - 8)); }
  int ib = IB[mode], ib2 = IB2[mode]; int idx[16], idx2[16];
  for (int i = 0; i < 16; i++) { int s = subset(ns, part, i); idx[i] = (int)bs.get(anchor(ns, part, s, i) ? ib - 1 : ib); }
  if (ib2) for (int i = 0; i < 16; i++) idx2[i] = (int)bs.get(i == 0 ? ib2 - 1 : ib2);
  auto W = [](int bits) { return bits == 2 ? W2 : bits == 3 ? W3 : W4; };
  for (int i = 0; i < 16; i++) {
    int s = subset(ns, part, i); const int* a = ep[2 * s]; const int* b = ep[2 * s + 1];
    uint8_t px[4];
    if (ib2) { int ci = isel ? idx2[i] : idx[i], ai = isel ? idx[i] : idx2[i]; int cbits = isel ? ib2 : ib, abits = isel ? ib : ib2;
      for (int c = 0; c < 3; c++) px[c] = interp(a[c], b[c], W(cbits)[ci]); px[3] = interp(a[3], b[3], W(abits)[ai]); }
    else for (int c = 0; c < 4; c++) px[c] = interp(a[c], b[c], W(ib)[idx[i]]);
    if (rot) std::swap(px[3], px[rot - 1]);
    std::memcpy(out[i], px, 4);
  }
}
int shiftOf(uint32_t m) { int s = 0; if (!m) return 0; while (!(m & 1)) { m >>= 1; s++; } return s; }
int bitsOf(uint32_t m) { int n = 0; while (m) { n += m & 1; m >>= 1; } return n; }
uint8_t chan(uint32_t px, uint32_t m) { if (!m) return 255; uint32_t v = (px & m) >> shiftOf(m); int nb = bitsOf(m); return (uint8_t)(nb >= 8 ? v >> (nb - 8) : v * 255 / ((1u << nb) - 1)); }
}  // namespace

bool isDds(const uint8_t* p, size_t n) { return n >= 128 && !std::memcmp(p, "DDS ", 4); }

uint8_t* decode(const uint8_t* p, size_t n, int* w, int* h, std::string* err) {
  auto fail = [&](const char* e) -> uint8_t* { if (err) *err = e; return nullptr; };
  if (!isDds(p, n) || r32(p + 4) != 124) return fail("не DDS");
  uint32_t H = r32(p + 12), Wd = r32(p + 16); if (!Wd || !H || Wd > 16384 || H > 16384) return fail("DDS: неверный размер");
  uint32_t pfFlags = r32(p + 80), four = r32(p + 84), bpp = r32(p + 88), mr = r32(p + 92), mg = r32(p + 96), mb = r32(p + 100), ma = r32(p + 104);
  size_t off = 128; int fmt = 0;   // 1 BC1, 2 BC2, 3 BC3, 4 BC4, 5 BC5, 7 BC7, 10 несжатый по маскам
  auto fcc = [](const char* s) { return (uint32_t)(uint8_t)s[0] | (uint32_t)(uint8_t)s[1] << 8 | (uint32_t)(uint8_t)s[2] << 16 | (uint32_t)(uint8_t)s[3] << 24; };
  if (pfFlags & 4) {
    if (four == fcc("DXT1")) fmt = 1; else if (four == fcc("DXT2") || four == fcc("DXT3")) fmt = 2; else if (four == fcc("DXT4") || four == fcc("DXT5")) fmt = 3;
    else if (four == fcc("ATI1") || four == fcc("BC4U")) fmt = 4; else if (four == fcc("ATI2") || four == fcc("BC5U")) fmt = 5;
    else if (four == fcc("DX10")) {
      if (n < 148) return fail("DDS: обрезан"); uint32_t dx = r32(p + 128); off = 148;
      if (dx >= 70 && dx <= 72) fmt = 1; else if (dx >= 73 && dx <= 75) fmt = 2; else if (dx >= 76 && dx <= 78) fmt = 3; else if (dx >= 79 && dx <= 81) fmt = 4;
      else if (dx >= 82 && dx <= 84) fmt = 5; else if (dx >= 97 && dx <= 99) fmt = 7;
      else if (dx == 28 || dx == 29 || dx == 27) { fmt = 10; bpp = 32; mr = 0xff; mg = 0xff00; mb = 0xff0000; ma = 0xff000000; }
      else if (dx == 87 || dx == 91 || dx == 90) { fmt = 10; bpp = 32; mr = 0xff0000; mg = 0xff00; mb = 0xff; ma = 0xff000000; }
      else return fail("DDS: формат DX10 не поддерживается (BC6H, float и др.)");
    } else return fail("DDS: сжатие не поддерживается");
  } else if (pfFlags & (0x40 | 0x20000 | 0x2 | 0x1)) { fmt = 10; if (!(pfFlags & 1) && !(pfFlags & 2)) ma = 0; if (bpp != 8 && bpp != 16 && bpp != 24 && bpp != 32) return fail("DDS: глубина цвета не поддерживается"); }
  else return fail("DDS: формат не поддерживается");
  uint8_t* out = (uint8_t*)malloc((size_t)Wd * H * 4); if (!out) return fail("не хватило памяти");
  if (fmt == 10) {
    size_t bp = bpp / 8, pitch = Wd * bp; if (off + pitch * H > n) { free(out); return fail("DDS: обрезан"); }
    if ((pfFlags & 0x20000) && !(pfFlags & 0x40)) { mg = mb = mr; }   // яркость
    for (uint32_t y = 0; y < H; y++) for (uint32_t x = 0; x < Wd; x++) {
      const uint8_t* s = p + off + y * pitch + x * bp; uint32_t px = 0; for (size_t k = 0; k < bp; k++) px |= (uint32_t)s[k] << (8 * k);
      uint8_t* o = out + ((size_t)y * Wd + x) * 4; o[0] = chan(px, mr); o[1] = chan(px, mg); o[2] = chan(px, mb); o[3] = ma ? chan(px, ma) : 255; }
  } else {
    size_t bw = (Wd + 3) / 4, bh = (H + 3) / 4, bsz = (fmt == 1 || fmt == 4) ? 8 : 16;
    if (off + bw * bh * bsz > n) { free(out); return fail("DDS: обрезан"); }
    for (size_t by = 0; by < bh; by++) for (size_t bx = 0; bx < bw; bx++) {
      const uint8_t* b = p + off + (by * bw + bx) * bsz; uint8_t px[16][4];
      switch (fmt) {
        case 1: colorBlock(b, px, true); break;
        case 2: colorBlock(b + 8, px, false); for (int i = 0; i < 16; i++) { int a = b[i / 2] >> (4 * (i & 1)) & 15; px[i][3] = (uint8_t)(a * 17); } break;
        case 3: colorBlock(b + 8, px, false); alphaBlock(b, px, 3); break;
        case 4: alphaBlock(b, px, 0); for (int i = 0; i < 16; i++) { px[i][1] = px[i][2] = px[i][0]; px[i][3] = 255; } break;
        case 5: alphaBlock(b, px, 0); alphaBlock(b + 8, px, 1); for (int i = 0; i < 16; i++) {   // нормаль: Z восстанавливается
            float nx = px[i][0] / 127.5f - 1, ny = px[i][1] / 127.5f - 1, nz = std::sqrt(std::max(0.f, 1 - nx * nx - ny * ny)); px[i][2] = (uint8_t)std::lround((nz * .5f + .5f) * 255); px[i][3] = 255; } break;
        default: bc7Block(b, px); break;
      }
      for (int i = 0; i < 16; i++) { size_t x = bx * 4 + (i & 3), y = by * 4 + (i >> 2); if (x < Wd && y < H) std::memcpy(out + (y * Wd + x) * 4, px[i], 4); }
    }
  }
  *w = (int)Wd; *h = (int)H; return out;
}
}  // namespace dds
