// Сборка APK: AndroidManifest.xml (двоичный AXML), resources.arsc, ZIP с выравниванием, подпись APK v2.
// Криптография своя и небольшая: SHA-256, длинная арифметика (умножение Монтгомери), RSA 2048, X.509 (DER).
#include "apk.h"
#include "../core/util.h"
#include <sdefl.h>
#include <algorithm>
#include <cstring>
#include <memory>
#include <functional>
#include <cstdio>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#endif

namespace apk {
using Bytes = std::vector<uint8_t>;

// ---------------- SHA-256 ----------------
struct Sha256 {
  uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
  uint8_t buf[64]; size_t n = 0; uint64_t total = 0;
  static uint32_t ror(uint32_t x, int r) { return (x >> r) | (x << (32 - r)); }
  void block(const uint8_t* p) {
    static const uint32_t K[64] = {0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3,
      0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d,
      0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
      0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a,
      0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    uint32_t w[64];
    for (int i = 0; i < 16; i++) w[i] = (uint32_t)p[i * 4] << 24 | (uint32_t)p[i * 4 + 1] << 16 | (uint32_t)p[i * 4 + 2] << 8 | p[i * 4 + 3];
    for (int i = 16; i < 64; i++) { uint32_t s0 = ror(w[i - 15], 7) ^ ror(w[i - 15], 18) ^ (w[i - 15] >> 3), s1 = ror(w[i - 2], 17) ^ ror(w[i - 2], 19) ^ (w[i - 2] >> 10); w[i] = w[i - 16] + s0 + w[i - 7] + s1; }
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
    for (int i = 0; i < 64; i++) {
      uint32_t S1 = ror(e, 6) ^ ror(e, 11) ^ ror(e, 25), ch = (e & f) ^ (~e & g), t1 = hh + S1 + ch + K[i] + w[i];
      uint32_t S0 = ror(a, 2) ^ ror(a, 13) ^ ror(a, 22), mj = (a & b) ^ (a & c) ^ (b & c), t2 = S0 + mj;
      hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
  }
  void add(const void* d, size_t len) {
    const uint8_t* p = (const uint8_t*)d; total += len;
    if (n) { size_t k = std::min(len, 64 - n); memcpy(buf + n, p, k); n += k; p += k; len -= k; if (n == 64) { block(buf); n = 0; } }
    while (len >= 64) { block(p); p += 64; len -= 64; }
    if (len) { memcpy(buf, p, len); n = len; }
  }
  Bytes done() {
    uint64_t bits = total * 8; uint8_t pad = 0x80; add(&pad, 1); uint8_t z = 0; while (n != 56) add(&z, 1);
    uint8_t L[8]; for (int i = 0; i < 8; i++) L[i] = (uint8_t)(bits >> (56 - 8 * i)); add(L, 8);
    Bytes o(32); for (int i = 0; i < 8; i++) for (int j = 0; j < 4; j++) o[i * 4 + j] = (uint8_t)(h[i] >> (24 - 8 * j)); return o;
  }
};
static Bytes sha256(const void* d, size_t n) { Sha256 s; s.add(d, n); return s.done(); }

// ---------------- случайные байты из системы ----------------
static bool randomBytes(uint8_t* p, size_t n) {
#ifdef _WIN32
  return BCryptGenRandom(nullptr, p, (ULONG)n, BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0;
#else
  FILE* f = fopen("/dev/urandom", "rb"); if (!f) return false; bool ok = fread(p, 1, n, f) == n; fclose(f); return ok;
#endif
}

// ---------------- длинные числа (32-битные слова, младшее первое) ----------------
struct Big {
  std::vector<uint32_t> w;
  void trim() { while (!w.empty() && !w.back()) w.pop_back(); }
  bool zero() const { return w.empty(); }
  int bits() const { if (w.empty()) return 0; int b = 32; while (!(w.back() >> (b - 1))) b--; return (int)(w.size() - 1) * 32 + b; }
  bool bit(int i) const { size_t k = (size_t)i / 32; return k < w.size() && ((w[k] >> (i % 32)) & 1); }
  static Big from(uint32_t v) { Big b; if (v) b.w.push_back(v); return b; }
  static Big fromBE(const uint8_t* p, size_t n) { Big b; b.w.assign((n + 3) / 4, 0); for (size_t i = 0; i < n; i++) b.w[(n - 1 - i) / 4] |= (uint32_t)p[i] << (8 * ((n - 1 - i) % 4)); b.trim(); return b; }
  Bytes be(size_t n) const { Bytes o(n, 0); for (size_t i = 0; i < n && i / 4 < w.size(); i++) o[n - 1 - i] = (uint8_t)(w[i / 4] >> (8 * (i % 4))); return o; }
  Bytes beMin() const { Bytes o = be((size_t)(bits() + 7) / 8); if (o.empty()) o.push_back(0); return o; }
};
static int cmp(const Big& a, const Big& b) {
  if (a.w.size() != b.w.size()) return a.w.size() < b.w.size() ? -1 : 1;
  for (size_t i = a.w.size(); i-- > 0;) if (a.w[i] != b.w[i]) return a.w[i] < b.w[i] ? -1 : 1;
  return 0;
}
static Big sub(const Big& a, const Big& b) {   // a >= b
  Big r; r.w.resize(a.w.size()); int64_t c = 0;
  for (size_t i = 0; i < a.w.size(); i++) { int64_t v = (int64_t)a.w[i] - (i < b.w.size() ? b.w[i] : 0) + c; r.w[i] = (uint32_t)v; c = v < 0 ? -1 : 0; }
  r.trim(); return r;
}
static Big mul(const Big& a, const Big& b) {
  Big r; if (a.zero() || b.zero()) return r; r.w.assign(a.w.size() + b.w.size(), 0);
  for (size_t i = 0; i < a.w.size(); i++) { uint64_t c = 0;
    for (size_t j = 0; j < b.w.size(); j++) { uint64_t v = (uint64_t)a.w[i] * b.w[j] + r.w[i + j] + c; r.w[i + j] = (uint32_t)v; c = v >> 32; }
    r.w[i + b.w.size()] = (uint32_t)c; }
  r.trim(); return r;
}
static Big addSmall(Big a, uint32_t v) { uint64_t c = v; for (size_t i = 0; i < a.w.size() && c; i++) { uint64_t s = (uint64_t)a.w[i] + c; a.w[i] = (uint32_t)s; c = s >> 32; } if (c) a.w.push_back((uint32_t)c); return a; }
static Big subSmall(Big a, uint32_t v) { return sub(a, Big::from(v)); }
static uint32_t modSmall(const Big& a, uint32_t m) { uint64_t r = 0; for (size_t i = a.w.size(); i-- > 0;) r = ((r << 32) | a.w[i]) % m; return (uint32_t)r; }
static Big divSmall(const Big& a, uint32_t m) { Big q; q.w.resize(a.w.size()); uint64_t r = 0; for (size_t i = a.w.size(); i-- > 0;) { uint64_t cur = (r << 32) | a.w[i]; q.w[i] = (uint32_t)(cur / m); r = cur % m; } q.trim(); return q; }
static Big mulSmall(const Big& a, uint32_t m) { return mul(a, Big::from(m)); }

// умножение Монтгомери по нечётному модулю
struct Mont {
  Big m; size_t k = 0; uint32_t inv = 0; Big r2;
  explicit Mont(const Big& mod) : m(mod), k(mod.w.size()) {
    uint32_t x = 1; for (int i = 0; i < 5; i++) x *= 2 - m.w[0] * x; inv = (uint32_t)(0u - x);   // -m⁻¹ mod 2³²
    Big r = Big::from(1);
    for (size_t i = 0; i < 2 * 32 * k; i++) {   // R² mod m: удвоение с вычитанием
      uint32_t c = 0; for (auto& v : r.w) { uint32_t nc = v >> 31; v = (v << 1) | c; c = nc; } if (c) r.w.push_back(c);
      if (cmp(r, m) >= 0) r = sub(r, m);
    }
    r2 = r;
  }
  Big mm(const Big& a, const Big& b) const {
    std::vector<uint32_t> t(k + 2, 0);
    for (size_t i = 0; i < k; i++) {
      uint64_t ai = i < a.w.size() ? a.w[i] : 0, c = 0;
      for (size_t j = 0; j < k; j++) { uint64_t v = t[j] + ai * (j < b.w.size() ? b.w[j] : 0) + c; t[j] = (uint32_t)v; c = v >> 32; }
      uint64_t v = (uint64_t)t[k] + c; t[k] = (uint32_t)v; t[k + 1] = (uint32_t)(v >> 32);
      uint32_t u = t[0] * inv; c = 0;
      v = t[0] + (uint64_t)u * m.w[0]; c = v >> 32;
      for (size_t j = 1; j < k; j++) { v = t[j] + (uint64_t)u * m.w[j] + c; t[j - 1] = (uint32_t)v; c = v >> 32; }
      v = (uint64_t)t[k] + c; t[k - 1] = (uint32_t)v; v = (uint64_t)t[k + 1] + (v >> 32); t[k] = (uint32_t)v; t[k + 1] = 0;
    }
    Big r; r.w.assign(t.begin(), t.begin() + k + 1); r.trim(); if (cmp(r, m) >= 0) r = sub(r, m); return r;
  }
  Big pow(const Big& base, const Big& e) const {   // base < m
    Big x = mm(base, r2), acc = mm(Big::from(1), r2);
    for (int i = e.bits() - 1; i >= 0; i--) { acc = mm(acc, acc); if (e.bit(i)) acc = mm(acc, x); }
    return mm(acc, Big::from(1));
  }
};
static Big randomBits(int bits) { Bytes b((size_t)(bits + 7) / 8); randomBytes(b.data(), b.size()); return Big::fromBE(b.data(), b.size()); }
static bool probablePrime(const Big& n) {
  static std::vector<uint32_t> small; if (small.empty()) for (uint32_t p = 3; p < 4000; p += 2) { bool ok = true; for (uint32_t q : small) { if (q * q > p) break; if (p % q == 0) { ok = false; break; } } if (ok) small.push_back(p); }
  for (uint32_t p : small) if (modSmall(n, p) == 0) return false;
  Big n1 = subSmall(n, 1), d = n1; int s = 0; while (!d.bit(0)) { d = divSmall(d, 2); s++; }
  Mont M(n);
  for (int round = 0; round < 8; round++) {
    Big a = round == 0 ? Big::from(2) : addSmall(randomBits(n.bits() - 2), 2);
    Big x = M.pow(a, d); if (cmp(x, Big::from(1)) == 0 || cmp(x, n1) == 0) continue;
    bool comp = true; for (int i = 1; i < s; i++) { x = M.pow(x, Big::from(2)); if (cmp(x, n1) == 0) { comp = false; break; } }
    if (comp) return false;
  }
  return true;
}
static Big randomPrime(int bits, uint32_t e) {
  for (;;) {
    Big p = randomBits(bits); p.w.resize((size_t)bits / 32, 0); p.w.back() |= 0xC0000000u; p.w[0] |= 1; p.trim();   // два старших бита: p·q ровно 2·bits
    if (modSmall(p, e) == 1) continue;   // нужно НОД(e, p−1) = 1
    if (probablePrime(p)) return p;
  }
}
struct Rsa { Big n, e, d; };
static int64_t invMod(int64_t a, int64_t m) { int64_t g = m, x = 0, x1 = 1, a1 = a % m; while (a1) { int64_t q = g / a1, t = g - q * a1; g = a1; a1 = t; t = x - q * x1; x = x1; x1 = t; } return ((x % m) + m) % m; }
static Rsa rsaGenerate() {
  const uint32_t E = 65537; Rsa k; k.e = Big::from(E);
  for (;;) {
    Big p = randomPrime(1024, E), q = randomPrime(1024, E); if (cmp(p, q) == 0) continue;
    k.n = mul(p, q); if (k.n.bits() != 2048) continue;
    Big phi = mul(subSmall(p, 1), subSmall(q, 1));
    int64_t r = modSmall(phi, E), kk = (E - invMod(r, E)) % E;   // kk·φ ≡ −1 (mod e) → d = (kk·φ + 1) / e
    k.d = divSmall(addSmall(mulSmall(phi, (uint32_t)kk), 1), E);
    return k;
  }
}
static const uint8_t kSha256Info[] = {0x30, 0x31, 0x30, 0x0d, 0x06, 0x09, 0x60, 0x86, 0x48, 0x01, 0x65, 0x03, 0x04, 0x02, 0x01, 0x05, 0x00, 0x04, 0x20};
static Bytes rsaSign(const Rsa& k, const Bytes& data) {   // RSASSA-PKCS1-v1_5 + SHA-256
  size_t L = (size_t)(k.n.bits() + 7) / 8; Bytes h = sha256(data.data(), data.size());
  Bytes em(L, 0xFF); em[0] = 0; em[1] = 1; size_t t = sizeof kSha256Info + 32; em[L - t - 1] = 0;
  memcpy(&em[L - t], kSha256Info, sizeof kSha256Info); memcpy(&em[L - 32], h.data(), 32);
  Mont M(k.n); return M.pow(Big::fromBE(em.data(), em.size()), k.d).be(L);
}
static bool rsaVerify(const Rsa& k, const Bytes& data, const Bytes& sig) {
  size_t L = (size_t)(k.n.bits() + 7) / 8; Mont M(k.n); Bytes em = M.pow(Big::fromBE(sig.data(), sig.size()), k.e).be(L);
  Bytes h = sha256(data.data(), data.size()); return memcmp(&em[L - 32], h.data(), 32) == 0 && em[0] == 0 && em[1] == 1;
}

// ---------------- DER (ASN.1) и сертификат X.509 ----------------
static Bytes der(uint8_t tag, const Bytes& c) {
  Bytes o{tag}; size_t n = c.size();
  if (n < 128) o.push_back((uint8_t)n); else { Bytes l; while (n) { l.insert(l.begin(), (uint8_t)n); n >>= 8; } o.push_back((uint8_t)(0x80 | l.size())); o.insert(o.end(), l.begin(), l.end()); }
  o.insert(o.end(), c.begin(), c.end()); return o;
}
static Bytes cat(std::initializer_list<Bytes> parts) { Bytes o; for (auto& p : parts) o.insert(o.end(), p.begin(), p.end()); return o; }
static Bytes derInt(const Big& v) { Bytes b = v.beMin(); if (b[0] & 0x80) b.insert(b.begin(), 0); return der(0x02, b); }
static Bytes derOid(std::initializer_list<uint8_t> o) { return der(0x06, Bytes(o)); }
static Bytes derStr(uint8_t tag, const std::string& s) { return der(tag, Bytes(s.begin(), s.end())); }
static Bytes spki(const Rsa& k) {
  Bytes alg = der(0x30, cat({derOid({0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 0x01, 0x01, 0x01}), Bytes{0x05, 0x00}}));
  Bytes key = der(0x30, cat({derInt(k.n), derInt(k.e)})); key.insert(key.begin(), 0);   // BIT STRING: 0 неиспользуемых бит
  return der(0x30, cat({alg, der(0x03, key)}));
}
static Bytes certificate(const Rsa& k, const std::string& cn) {
  Bytes sigAlg = der(0x30, cat({derOid({0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 0x01, 0x01, 0x0b}), Bytes{0x05, 0x00}}));   // sha256WithRSAEncryption
  auto rdn = [](const Bytes& oid, const std::string& v) { return der(0x31, der(0x30, cat({oid, derStr(0x0c, v)}))); };
  Bytes name = der(0x30, cat({rdn(derOid({0x55, 0x04, 0x03}), cn), rdn(derOid({0x55, 0x04, 0x0a}), "Quanta Engine")}));
  Bytes serial(8); randomBytes(serial.data(), 8); serial[0] &= 0x7f; serial[0] |= 1;
  Bytes validity = der(0x30, cat({derStr(0x17, "250101000000Z"), derStr(0x18, "20750101000000Z")}));
  Bytes tbs = der(0x30, cat({der(0xa0, der(0x02, Bytes{2})), der(0x02, serial), sigAlg, name, validity, name, spki(k)}));
  Bytes sig = rsaSign(k, tbs); sig.insert(sig.begin(), 0);
  return der(0x30, cat({tbs, sigAlg, der(0x03, sig)}));
}
static std::string hex(const Bytes& b) { static const char* H = "0123456789abcdef"; std::string s; for (uint8_t c : b) { s += H[c >> 4]; s += H[c & 15]; } return s; }
static Bytes unhex(const std::string& s) { Bytes b; for (size_t i = 0; i + 1 < s.size(); i += 2) b.push_back((uint8_t)std::stoi(s.substr(i, 2), nullptr, 16)); return b; }
std::string keyPath() { return fs::join(fs::configDir(), "android_signing_key.txt"); }
// ключ подписи: создаётся один раз и хранится в папке настроек (n, d, сертификат в шестнадцатеричном виде)
static bool loadOrCreateKey(Rsa& k, Bytes& cert, std::string* err) {
  std::string t;
  if (fs::readText(keyPath(), t)) {
    auto get = [&](const char* key) { std::string p = std::string(key) + "="; size_t i = t.find(p); if (i == std::string::npos) return std::string(); size_t e = t.find('\n', i); return t.substr(i + p.size(), e == std::string::npos ? std::string::npos : e - i - p.size()); };
    Bytes n = unhex(get("n")), d = unhex(get("d")); cert = unhex(get("cert"));
    k.n = Big::fromBE(n.data(), n.size()); k.d = Big::fromBE(d.data(), d.size()); k.e = Big::from(65537);
    if (k.n.bits() >= 2048 && !k.d.zero() && !cert.empty()) return true;
    logw("Ключ подписи Android повреждён — создаю новый");
  }
  logf("Android: создаю ключ подписи (RSA 2048)…"); double t0 = nowSec();
  k = rsaGenerate();
  Bytes test{1, 2, 3}; if (!rsaVerify(k, test, rsaSign(k, test))) { if (err) *err = "ключ подписи не прошёл проверку"; return false; }
  cert = certificate(k, "Quanta Engine game signing");
  std::string s = "# Ключ подписи APK (Quanta Engine). Храните его: обновление игры ставится поверх старой, только если подписано этим же ключом.\n";
  s += "n=" + hex(k.n.be(256)) + "\nd=" + hex(k.d.be(256)) + "\ncert=" + hex(cert) + "\n";
  fs::mkdirs(fs::configDir());
  if (!fs::writeText(keyPath(), s)) { if (err) *err = "не записан ключ подписи: " + keyPath(); return false; }
  logf("Android: ключ подписи создан за %.1f с: %s", nowSec() - t0, keyPath().c_str());
  return true;
}

// ---------------- двоичный XML (AXML) ----------------
static void u16(Bytes& b, uint32_t v) { b.push_back((uint8_t)v); b.push_back((uint8_t)(v >> 8)); }
static void u32(Bytes& b, uint32_t v) { for (int i = 0; i < 4; i++) b.push_back((uint8_t)(v >> (8 * i))); }
static void u64(Bytes& b, uint64_t v) { for (int i = 0; i < 8; i++) b.push_back((uint8_t)(v >> (8 * i))); }
static void put32(Bytes& b, size_t at, uint32_t v) { for (int i = 0; i < 4; i++) b[at + i] = (uint8_t)(v >> (8 * i)); }
static void pad4(Bytes& b) { while (b.size() % 4) b.push_back(0); }
// пул строк: UTF-8 (флаг 0x100) или UTF-16
static Bytes stringPool(const std::vector<std::string>& strs, bool utf8) {
  Bytes data; std::vector<uint32_t> offs;
  for (auto& s : strs) {
    offs.push_back((uint32_t)data.size());
    std::u16string w; for (size_t i = 0; i < s.size();) { uint32_t c = (uint8_t)s[i]; int n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
      c = n == 1 ? c : n == 2 ? c & 0x1F : n == 3 ? c & 0x0F : c & 0x07; for (int j = 1; j < n && i + j < s.size(); j++) c = (c << 6) | ((uint8_t)s[i + j] & 0x3F); i += n;
      if (c >= 0x10000) { c -= 0x10000; w += (char16_t)(0xD800 + (c >> 10)); w += (char16_t)(0xDC00 + (c & 0x3FF)); } else w += (char16_t)c; }
    if (utf8) {
      auto len8 = [&](size_t n) { if (n > 0x7F) data.push_back((uint8_t)(0x80 | (n >> 8))); data.push_back((uint8_t)n); };
      len8(w.size()); len8(s.size()); data.insert(data.end(), s.begin(), s.end()); data.push_back(0);
    } else {
      if (w.size() > 0x7FFF) { u16(data, 0x8000 | (uint32_t)(w.size() >> 16)); } u16(data, (uint32_t)w.size() & 0xFFFF);
      for (char16_t c : w) u16(data, c); u16(data, 0);
    }
  }
  pad4(data);
  Bytes b; u16(b, 0x0001); u16(b, 28); u32(b, 0); u32(b, (uint32_t)strs.size()); u32(b, 0); u32(b, utf8 ? 0x100 : 0);
  u32(b, 28 + 4 * (uint32_t)strs.size()); u32(b, 0);
  for (uint32_t o : offs) u32(b, o);
  b.insert(b.end(), data.begin(), data.end()); put32(b, 4, (uint32_t)b.size()); return b;
}
struct XAttr { std::string name; uint32_t res = 0; uint8_t type = 3; uint32_t data = 0; std::string str; bool android = true; };
struct XElem { std::string name; std::vector<XAttr> attrs; std::vector<XElem> kids; };
static XAttr aStr(const char* n, uint32_t id, const std::string& v) { XAttr a; a.name = n; a.res = id; a.type = 0x03; a.str = v; return a; }
static XAttr aInt(const char* n, uint32_t id, uint32_t v, bool hex = false) { XAttr a; a.name = n; a.res = id; a.type = hex ? 0x11 : 0x10; a.data = v; return a; }
static XAttr aBool(const char* n, uint32_t id, bool v) { XAttr a; a.name = n; a.res = id; a.type = 0x12; a.data = v ? 0xFFFFFFFFu : 0; return a; }
static XAttr aRef(const char* n, uint32_t id, uint32_t ref) { XAttr a; a.name = n; a.res = id; a.type = 0x01; a.data = ref; return a; }
static Bytes axml(XElem root) {
  const std::string NS = "http://schemas.android.com/apk/res/android";
  std::vector<std::string> strs; std::vector<uint32_t> resIds;
  auto idx = [&](const std::string& s) -> uint32_t { for (size_t i = resIds.size(); i < strs.size(); i++) if (strs[i] == s) return (uint32_t)i; strs.push_back(s); return (uint32_t)strs.size() - 1; };
  // имена атрибутов с идентификаторами ресурсов — первыми (их сопоставляет карта ресурсов)
  std::function<void(XElem&)> collect = [&](XElem& e) {
    std::stable_sort(e.attrs.begin(), e.attrs.end(), [](const XAttr& a, const XAttr& b) { return (a.res ? a.res : 0xFFFFFFFFu) < (b.res ? b.res : 0xFFFFFFFFu); });
    for (auto& a : e.attrs) if (a.res && std::find(resIds.begin(), resIds.end(), a.res) == resIds.end()) { resIds.push_back(a.res); strs.push_back(a.name); }
    for (auto& k : e.kids) collect(k);
  };
  collect(root);
  auto attrName = [&](const XAttr& a) -> uint32_t { if (a.res) for (size_t i = 0; i < resIds.size(); i++) if (resIds[i] == a.res) return (uint32_t)i; return idx(a.name); };
  uint32_t sPrefix = idx("android"), sUri = idx(NS);
  Bytes body; uint32_t line = 1;
  auto node = [&](uint16_t type, uint32_t size) { u16(body, type); u16(body, 16); u32(body, size); u32(body, line++); u32(body, 0xFFFFFFFFu); };
  node(0x0100, 24); u32(body, sPrefix); u32(body, sUri);
  std::function<void(const XElem&)> write = [&](const XElem& e) {
    uint32_t nm = idx(e.name);
    node(0x0102, 36 + 20 * (uint32_t)e.attrs.size()); u32(body, 0xFFFFFFFFu); u32(body, nm); u16(body, 20); u16(body, 20); u16(body, (uint32_t)e.attrs.size()); u16(body, 0); u16(body, 0); u16(body, 0);
    for (auto& a : e.attrs) {
      u32(body, a.android ? sUri : 0xFFFFFFFFu); u32(body, attrName(a));
      uint32_t sv = a.type == 0x03 ? idx(a.str) : 0xFFFFFFFFu; u32(body, sv);
      u16(body, 8); body.push_back(0); body.push_back(a.type); u32(body, a.type == 0x03 ? sv : a.data);
    }
    for (auto& k : e.kids) write(k);
    node(0x0103, 24); u32(body, 0xFFFFFFFFu); u32(body, nm);
  };
  write(root);
  node(0x0101, 24); u32(body, sPrefix); u32(body, sUri);
  Bytes pool = stringPool(strs, true);
  Bytes rmap; u16(rmap, 0x0180); u16(rmap, 8); u32(rmap, 8 + 4 * (uint32_t)resIds.size()); for (uint32_t r : resIds) u32(rmap, r);
  Bytes out; u16(out, 0x0003); u16(out, 8); u32(out, 0);
  out.insert(out.end(), pool.begin(), pool.end()); out.insert(out.end(), rmap.begin(), rmap.end()); out.insert(out.end(), body.begin(), body.end());
  put32(out, 4, (uint32_t)out.size()); return out;
}
static Bytes manifest(const Options& o) {
  XElem m{"manifest"};
  m.attrs = {aInt("versionCode", 0x0101021b, (uint32_t)o.versionCode), aStr("versionName", 0x0101021c, o.versionName), aInt("compileSdkVersion", 0x01010572, 34),
             aStr("compileSdkVersionCodename", 0x01010573, "14")};
  XAttr pk; pk.name = "package"; pk.android = false; pk.str = o.package; m.attrs.push_back(pk);
  XElem sdk{"uses-sdk"}; sdk.attrs = {aInt("minSdkVersion", 0x0101020c, 29), aInt("targetSdkVersion", 0x01010270, 34)};
  XElem app{"application"};
  app.attrs = {aRef("theme", 0x01010000, 0x01030007), aStr("label", 0x01010001, o.label), aRef("icon", 0x01010002, 0x7f010000), aBool("hasCode", 0x0101000c, false),
               aBool("isGame", 0x010103f4, true), aBool("extractNativeLibs", 0x010104ea, !o.vulkanPath.empty()), aInt("appCategory", 0x01010545, 0)};
  XElem act{"activity"};
  int ori = o.orientation == 0 ? 6 : o.orientation == 1 ? 7 : 10;   // sensorLandscape, sensorPortrait, fullSensor
  act.attrs = {aStr("name", 0x01010003, "android.app.NativeActivity"), aBool("exported", 0x01010010, true), aInt("launchMode", 0x0101001d, 2), aInt("screenOrientation", 0x0101001e, (uint32_t)ori),
               aInt("configChanges", 0x0101001f, 0x40007fff, true), aBool("resizeableActivity", 0x010104f6, true)};
  XElem meta{"meta-data"}; meta.attrs = {aStr("name", 0x01010003, "android.app.lib_name"), aStr("value", 0x01010024, "quanta")};
  XElem filt{"intent-filter"}; XElem a1{"action"}; a1.attrs = {aStr("name", 0x01010003, "android.intent.action.MAIN")};
  XElem c1{"category"}; c1.attrs = {aStr("name", 0x01010003, "android.intent.category.LAUNCHER")}; filt.kids = {a1, c1};
  act.kids = {meta, filt}; app.kids = {act};
  m.kids = {sdk, app};
  return axml(m);
}
// resources.arsc: один ресурс — значок drawable/icon (0x7f010000) → res/drawable-nodpi-v4/icon.png
static Bytes resources(const std::string& pkg) {
  Bytes g = stringPool({"res/drawable-nodpi-v4/icon.png"}, true);
  Bytes p; u16(p, 0x0200); u16(p, 288); u32(p, 0); u32(p, 0x7f);
  for (int i = 0; i < 128; i++) u16(p, i < (int)pkg.size() ? (uint8_t)pkg[i] : 0);
  size_t tsAt = p.size(); u32(p, 0); u32(p, 0); size_t ksAt = p.size(); u32(p, 0); u32(p, 0); u32(p, 0);
  put32(p, tsAt, (uint32_t)p.size()); Bytes ts = stringPool({"drawable"}, false); p.insert(p.end(), ts.begin(), ts.end());
  put32(p, ksAt, (uint32_t)p.size()); Bytes ks = stringPool({"icon"}, true); p.insert(p.end(), ks.begin(), ks.end());
  u16(p, 0x0202); u16(p, 16); u32(p, 20); p.push_back(1); p.push_back(0); u16(p, 0); u32(p, 1); u32(p, 0);   // typeSpec
  u16(p, 0x0201); u16(p, 84); u32(p, 104); p.push_back(1); p.push_back(0); u16(p, 0); u32(p, 1); u32(p, 88);   // type
  Bytes cfg(64, 0); cfg[0] = 64; cfg[14] = 0xFF; cfg[15] = 0xFF; p.insert(p.end(), cfg.begin(), cfg.end());   // nodpi
  u32(p, 0); u16(p, 8); u16(p, 0); u32(p, 0); u16(p, 8); p.push_back(0); p.push_back(0x03); u32(p, 0);
  put32(p, 4, (uint32_t)p.size());
  Bytes t; u16(t, 0x0002); u16(t, 12); u32(t, 0); u32(t, 1);
  t.insert(t.end(), g.begin(), g.end()); t.insert(t.end(), p.begin(), p.end()); put32(t, 4, (uint32_t)t.size()); return t;
}

// ---------------- ZIP ----------------
static uint32_t crc32(const uint8_t* p, size_t n) {
  static uint32_t T[256]; static bool init = false;
  if (!init) { for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1; T[i] = c; } init = true; }
  uint32_t c = 0xFFFFFFFFu; for (size_t i = 0; i < n; i++) c = T[(c ^ p[i]) & 255] ^ (c >> 8); return c ^ 0xFFFFFFFFu;
}
struct Zip {
  Bytes out, cd; uint32_t count = 0;
  void add(const std::string& name, const Bytes& data, bool compress, uint32_t align = 4) {
    Bytes comp; uint16_t method = 0;
    if (compress && data.size() > 64) {
      std::unique_ptr<sdefl> s(new sdefl()); comp.resize((size_t)sdefl_bound((int)data.size()));
      int n = sdeflate(s.get(), comp.data(), data.data(), (int)data.size(), 8); comp.resize((size_t)n);
      if (comp.size() < data.size()) method = 8; else comp.clear();
    }
    const Bytes& body = method ? comp : data; uint32_t crc = crc32(data.data(), data.size());
    size_t off = out.size(); Bytes extra;
    if (!method && align > 1) {   // выравнивание данных (как zipalign): запись 0xD935 в доп. поле
      size_t base = off + 30 + name.size(); size_t padN = (align - (base + 6) % align) % align + 6;
      if ((base % align) != 0) { u16(extra, 0xD935); u16(extra, (uint32_t)padN - 4); u16(extra, align); extra.resize(padN, 0); }
    }
    auto hdr = [&](Bytes& b, bool central) {
      u32(b, central ? 0x02014b50 : 0x04034b50); if (central) u16(b, 20); u16(b, method ? 20 : 10); u16(b, 0x0800); u16(b, method);
      u16(b, 0); u16(b, 0x21); u32(b, crc); u32(b, (uint32_t)body.size()); u32(b, (uint32_t)data.size()); u16(b, (uint32_t)name.size());
      u16(b, central ? 0 : (uint32_t)extra.size());
      if (central) { u16(b, 0); u16(b, 0); u16(b, 0); u32(b, 0); u32(b, (uint32_t)off); }
      b.insert(b.end(), name.begin(), name.end()); if (!central) b.insert(b.end(), extra.begin(), extra.end());
    };
    hdr(out, false); out.insert(out.end(), body.begin(), body.end()); hdr(cd, true); count++;
  }
  Bytes eocd(uint32_t cdOff) const { Bytes e; u32(e, 0x06054b50); u16(e, 0); u16(e, 0); u16(e, count); u16(e, count); u32(e, (uint32_t)cd.size()); u32(e, cdOff); u16(e, 0); return e; }
};

// ---------------- подпись APK v2 ----------------
static Bytes lp(const Bytes& b) { Bytes o; u32(o, (uint32_t)b.size()); o.insert(o.end(), b.begin(), b.end()); return o; }
static Bytes contentDigest(const std::vector<std::pair<const uint8_t*, size_t>>& sections) {
  const size_t CH = 1 << 20; Bytes all; uint32_t n = 0;
  for (auto& s : sections) for (size_t o = 0; o < s.second; o += CH) {
    size_t len = std::min(CH, s.second - o); Sha256 h; uint8_t pre[5] = {0xa5, (uint8_t)len, (uint8_t)(len >> 8), (uint8_t)(len >> 16), (uint8_t)(len >> 24)};
    h.add(pre, 5); h.add(s.first + o, len); Bytes d = h.done(); all.insert(all.end(), d.begin(), d.end()); n++;
  }
  Sha256 h; uint8_t pre[5] = {0x5a, (uint8_t)n, (uint8_t)(n >> 8), (uint8_t)(n >> 16), (uint8_t)(n >> 24)}; h.add(pre, 5); h.add(all.data(), all.size()); return h.done();
}
static bool signV2(Zip& z, const Rsa& k, const Bytes& cert, Bytes& apk) {
  uint32_t cdOff = (uint32_t)z.out.size(); Bytes eo = z.eocd(cdOff);
  Bytes dg = contentDigest({{z.out.data(), z.out.size()}, {z.cd.data(), z.cd.size()}, {eo.data(), eo.size()}});
  const uint32_t ALG = 0x0103;   // RSASSA-PKCS1-v1_5 + SHA2-256
  Bytes digest; u32(digest, ALG); digest = cat({digest, lp(dg)});
  Bytes attrs;   // без дополнительных атрибутов
  Bytes signedData = cat({lp(lp(digest)), lp(lp(cert)), lp(attrs)});
  Bytes sig; u32(sig, ALG); sig = cat({sig, lp(rsaSign(k, signedData))});
  Bytes signer = cat({lp(signedData), lp(lp(sig)), lp(spki(k))});
  Bytes v2 = lp(lp(signer));
  Bytes pair; u64(pair, 4 + v2.size()); u32(pair, 0x7109871a); pair.insert(pair.end(), v2.begin(), v2.end());
  uint64_t blockSize = pair.size() + 8 + 16;
  Bytes block; u64(block, blockSize); block.insert(block.end(), pair.begin(), pair.end()); u64(block, blockSize);
  const char* magic = "APK Sig Block 42"; block.insert(block.end(), magic, magic + 16);
  apk = z.out; apk.insert(apk.end(), block.begin(), block.end()); apk.insert(apk.end(), z.cd.begin(), z.cd.end());
  Bytes e2 = z.eocd(cdOff + (uint32_t)block.size()); apk.insert(apk.end(), e2.begin(), e2.end());
  return true;
}

// ---------------- сборка ----------------
bool validPackage(const std::string& p) {
  if (p.empty() || p.size() > 200) return false; int parts = 0; bool start = true;
  for (char c : p) {
    if (c == '.') { if (start) return false; start = true; continue; }
    bool letter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'), ok = letter || c == '_' || (c >= '0' && c <= '9');
    if (!ok || (start && !letter)) return false; if (start) parts++; start = false;
  }
  return !start && parts >= 2;
}
std::string defaultPackage(const std::string& name) {
  static const char* tr[] = {"a", "b", "v", "g", "d", "e", "zh", "z", "i", "y", "k", "l", "m", "n", "o", "p", "r", "s", "t", "u", "f", "h", "c", "ch", "sh", "sch", "", "y", "", "e", "yu", "ya"};
  std::string s;
  for (size_t i = 0; i < name.size();) {
    unsigned char c = (unsigned char)name[i];
    if (c < 0x80) { if (isalnum(c)) s += (char)tolower(c); i++; continue; }
    if ((c == 0xD0 || c == 0xD1) && i + 1 < name.size()) { uint32_t u = ((c & 0x1F) << 6) | ((unsigned char)name[i + 1] & 0x3F); if (u >= 0x410 && u <= 0x44F) s += tr[(u - 0x410) % 32]; i += 2; continue; }
    i++;
  }
  if (s.empty() || !(s[0] >= 'a' && s[0] <= 'z')) s = "game" + s;
  return "com.quanta." + s.substr(0, 40);
}
std::string libPath() {
  std::string dir = fs::parent(fs::exePath());
  for (const char* rel : {"android/arm64-v8a/libquanta.so", "../android/arm64-v8a/libquanta.so", "android/libquanta.so"}) { std::string p = fs::join(dir, rel); if (fs::exists(p)) return p; }
  if (const char* e = getenv("QUANTA_ANDROID_LIB")) if (fs::exists(e)) return e;
  return "";
}
std::string bundledVulkanPath() {
  std::string lib = libPath(); if (lib.empty()) return "";
  std::string p = fs::join(fs::parent(lib), "libvulkan_lvp.so"); return fs::exists(p) ? p : "";
}
bool build(const Options& o, std::string* err) {
  auto fail = [&](const std::string& m) { if (err) *err = m; return false; };
  if (!validPackage(o.package)) return fail("имя пакета «" + o.package + "» не подходит: нужно вида com.studio.game (латиница, цифры, _ и точки)");
  Bytes so; if (o.libPath.empty() || !fs::readBytes(o.libPath, so) || so.size() < 1024) return fail("нет движка для Android (android/arm64-v8a/libquanta.so рядом с редактором)");
  if (o.pack.empty()) return fail("пустой пак игры");
  Rsa key; Bytes cert; if (!loadOrCreateKey(key, cert, err)) return false;
  Zip z;
  z.add("AndroidManifest.xml", manifest(o), true);
  z.add("resources.arsc", resources(o.package), false, 4);
  if (!o.iconPng.empty()) z.add("res/drawable-nodpi-v4/icon.png", o.iconPng, false, 4);
  if (o.vulkanPath.empty()) z.add("lib/arm64-v8a/libquanta.so", so, false, 16384);   // без сжатия и по границе страницы 16 КБ: система грузит прямо из APK
  else {   // + программный Vulkan 1.3 (Mesa lavapipe, ~44 МБ): библиотеки сжаты (APK меньше на ~30 МБ), Android распакует их при установке
    Bytes vk; if (!fs::readBytes(o.vulkanPath, vk) || vk.size() < 1024) return fail("не прочитан " + o.vulkanPath);
    z.add("lib/arm64-v8a/libquanta.so", so, true);
    z.add("lib/arm64-v8a/libvulkan_lvp.so", vk, true);
  }
  z.add("assets/game.pck", o.pack, false, 4096);
  z.add("assets/android.cfg", Bytes(o.cfg.begin(), o.cfg.end()), true);
  Bytes apkData; if (!signV2(z, key, cert, apkData)) return fail("подпись не удалась");
  fs::mkdirs(fs::parent(o.out));
  if (!fs::writeBytes(o.out, apkData.data(), apkData.size())) return fail("не записан " + o.out);
  logf("APK: %s (%.1f МБ), пакет %s", o.out.c_str(), apkData.size() / 1048576.0, o.package.c_str());
  return true;
}
}
