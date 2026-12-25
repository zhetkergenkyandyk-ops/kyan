#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_DECODING
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MA_NO_ENGINE
#define MA_NO_NODE_GRAPH
#define MA_NO_RESOURCE_MANAGER
#include "miniaudio.h"
#include "audio.h"
#include <cmath>
#include <cstdint>
#include <mutex>

namespace audio {
static constexpr int SR = 48000;
static constexpr float TWO_PI = 6.2831853f;
struct Voice { int kind = -1; float t = 0, vol = 1, pitch = 1, pan = 0, ph = 0, lp = 0, lp2 = 0; };
static ma_device dev; static bool ok = false;
static std::mutex mx;
static State target, cur; static Voice voices[32]; static float master = .8f;

struct Noise { uint32_t s = 12345; float operator()() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (s >> 8) / 8388608.f - 1; } };
static Noise noise;
// однополюсный фильтр
static inline float lpf(float& z, float x, float hz) { float a = 1 - std::exp(-TWO_PI * hz / SR); z += (x - z) * a; return z; }
static inline float env(float t, float attack, float decay) { return t < attack ? t / attack : std::exp(-(t - attack) / decay); }

static float voiceSample(Voice& v) {
  float t = v.t, s = 0, len = 1;
  float n = noise();
  auto osc = [&](float hz) { v.ph += hz / SR; if (v.ph > 1) v.ph -= 1; return std::sin(v.ph * TWO_PI); };
  switch (v.kind) {
    case SFX_CLICK: len = .05f; s = (osc(1800 * v.pitch) * .5f + n * .5f) * env(t, .001f, .008f); break;
    case SFX_LAMP: len = .35f; s = lpf(v.lp, n, 3200) * env(t, .001f, .006f) * 1.4f + osc(2400) * env(t, .001f, .09f) * .12f + (t > .07f ? n * env(t - .07f, .001f, .004f) * .5f : 0); break;
    case SFX_STEP: len = .25f; s = lpf(v.lp, n, 700 * v.pitch) * env(t, .006f, .05f) * 1.6f; break;
    case SFX_STEP_METAL: len = .3f; s = lpf(v.lp, n, 1400) * env(t, .002f, .02f) * .8f + (osc(183 * v.pitch) * .5f + std::sin(t * TWO_PI * 431 * v.pitch) * .25f) * env(t, .002f, .06f) * .5f; break;
    case SFX_PICK: len = .4f; s = (osc((t < .08f ? 660 : 990) * v.pitch)) * env(std::fmod(t, .08f), .003f, .05f) * .3f; break;
    case SFX_DRILL_HIT: len = .25f; s = lpf(v.lp, n, 2500 * v.pitch) * env(t, .001f, .03f) + osc(140 * v.pitch) * env(t, .002f, .06f) * .6f; break;
    case SFX_CRAFT: len = .9f; { float hit = std::fmod(t, .28f); s = (osc(520 * v.pitch) * .4f + std::sin(t * TWO_PI * 1337) * .2f + n * .3f) * env(hit, .002f, .045f); } break;
    case SFX_ERROR: len = .3f; s = (osc(150) > 0 ? .3f : -.3f) * (t < .12f || t > .17f ? 1.f : 0.f) * .6f; break;
    case SFX_ALARM: len = 1.2f; s = osc(std::fmod(t, .6f) < .3f ? 740.f : 560.f) * .25f * std::fmin(1.f, (len - t) * 6); break;
    case SFX_DOOR: len = 1.3f; s = lpf(v.lp, n, 900 + 2500 * std::exp(-t * 3)) * env(t, .05f, .5f) + osc(70) * env(t, .02f, .25f) * .5f + (t > .9f ? osc(55) * env(t - .9f, .004f, .08f) : 0); break;
    case SFX_IMPACT: len = 1.4f; s = lpf(v.lp, n, 240) * env(t, .002f, .3f) * 5 + osc(46) * env(t, .002f, .35f); break;
    case SFX_HURT: len = .45f; s = lpf(v.lp, n, 500) * env(t, .002f, .08f) * 3 + osc(95 - t * 80) * env(t, .002f, .12f) * .7f; break;
    case SFX_CALL: {
      len = .9f;
      float f = 260 * v.pitch * (1 + .35f * std::sin(t * 13 * v.pitch) * std::exp(-t * 1.5f) + .5f * std::sin(t / len * 3.14f));
      float a = osc(f), grit = 1 + .6f * std::sin(t * TWO_PI * 37 * v.pitch);
      s = std::tanh((a + .5f * std::sin(v.ph * TWO_PI * 2.01f) + .3f * std::sin(v.ph * TWO_PI * 3.02f)) * 1.6f) * grit * std::sin(3.14159f * std::fmin(t / len, 1.f)) * .28f;
      s = lpf(v.lp, s, 2200);
    } break;
    case SFX_SUIT: len = .5f; s = lpf(v.lp, n, 1800) * env(t, .08f, .12f) * .4f; break;
    case SFX_GROWL: {   // низкое горловое рычание с дрожью
      len = 1.1f; float f = 78 * v.pitch * (1 + .08f * std::sin(t * 9) + (n * .06f));
      float a = osc(f), saw = v.ph * 2 - 1, rattle = .45f + .55f * std::pow(.5f + .5f * std::sin(t * TWO_PI * 27 * (1 + .1f * std::sin(t * 5))), 2.f);
      s = lpf(v.lp, std::tanh((a * .6f + saw + lpf(v.lp2, n, 900) * 1.8f) * 2.2f), 1100 * v.pitch) * rattle * std::sin(3.14159f * std::fmin(t / len, 1.f)) * .55f;
    } break;
    case SFX_ROAR: {
      len = 2.1f; float f = 105 * v.pitch * (1 + .55f * std::sin(3.14159f * std::fmin(t / len, 1.f)) + .12f * n);
      float a = osc(f), saw = v.ph * 2 - 1, hoarse = lpf(v.lp2, n, 1800);
      s = lpf(v.lp, std::tanh((a + saw * .8f + std::sin(v.ph * TWO_PI * 1.49f) * .5f + hoarse * 2.4f) * 3.f), 1700 * v.pitch) * env(t, .12f, .9f) * std::fmin(1.f, (len - t) * 2.5f) * .8f;
    } break;
    case SFX_SHOT: len = .3f; s = lpf(v.lp, n, 4200) * env(t, .0008f, .016f) * 1.3f + osc(190 * v.pitch * std::exp(-t * 14)) * env(t, .001f, .05f) * .8f; break;
    case SFX_BOOM: len = 1.1f; s = std::tanh(lpf(v.lp, n, 2600 * std::exp(-t * 6) + 220) * env(t, .0008f, .12f) * 6 + osc(70 * std::exp(-t * 3)) * env(t, .002f, .2f) * 1.6f + (t > .55f && t < .6f ? n * .3f : 0) + (t > .72f && t < .76f ? n * .25f : 0)); break;
    case SFX_BEEP: len = .09f; s = osc(1250 * v.pitch) * env(t, .002f, .035f) * .35f; break;
    case SFX_FLESH: len = .35f; s = lpf(v.lp, n, 900 * v.pitch) * env(t, .002f, .035f) * 2.6f + lpf(v.lp2, n, 3500) * env(t, .012f, .06f) * .5f * (.5f + .5f * std::sin(t * 260)) + osc(85 - t * 90) * env(t, .002f, .07f) * .7f; break;
    case SFX_SWISH: len = .3f; { float w = std::sin(3.14159f * std::fmin(t / len, 1.f)); s = (lpf(v.lp, n, 400 + 2600 * w) - lpf(v.lp2, n, 300)) * w * w * .9f; } break;
    default: break;
  }
  v.t += 1.f / SR;
  if (v.t >= len) v.kind = -1;
  return s * v.vol;
}

static void cb(ma_device*, void* out, const void*, ma_uint32 frames) {
  float* o = (float*)out;
  std::lock_guard<std::mutex> lock(mx);
  static float p1, p2, p3, p4, pp, eng, wl1, wl2, gust, rn, br1, br2, outL, outR;
  static double T = 0;
  for (ma_uint32 i = 0; i < frames; i++) {
    float k = .00008f;
    float* c = &cur.hum; const float* tg = &target.hum;
    for (int j = 0; j < 10; j++) c[j] += (tg[j] - c[j]) * k;
    T += 1.0 / SR; float t = (float)std::fmod(T, 1000.0);
    float n = noise(), s = 0;
    auto adv = [](float& p, float hz) { p += hz / SR; if (p > 1) p -= 1; return std::sin(p * TWO_PI); };
    // гул реактора: низкие гармоники с медленным биением
    s += cur.hum * (adv(p1, 49.f) * .09f + adv(p2, 49.6f) * .07f + adv(p3, 98.3f) * .035f + adv(p4, 196.7f) * .008f + lpf(br2, n, 180) * .12f);
    // насос: мягкий ход поршня раз в 1.4 с
    { float ph = std::fmod(t, 1.4f) / 1.4f; float e = std::pow(std::fmax(0.f, std::sin(ph * TWO_PI)), 3.f); s += cur.pump * (lpf(pp, n, 420) * e * .22f + adv(eng, 71.f) * e * .03f); }
    // ветер: шум с плывущим срезом
    { gust = .5f + .5f * std::sin(t * .37f) * std::sin(t * .11f + 1); float w = lpf(wl1, n, 180 + 700 * gust * cur.wind); w = lpf(wl2, w, 900); s += w * cur.wind * (.35f + .55f * gust); }
    // дождь
    if (cur.rain > .001f) { float r = n - lpf(rn, n, 2500); float drop = (noise() > .9985f) ? noise() * 2 : 0; s += cur.rain * (r * .08f + drop * .15f); }
    // двигатели
    if (cur.engine > .001f) { static float e1, e2; float r = lpf(e1, n, 160 + 200 * cur.engine); r = lpf(e2, r, 500); s += cur.engine * (r * 2.2f + std::sin(t * TWO_PI * 33) * .06f + n * .015f); }
    // прыжок: нарастающий вой
    if (cur.warp > .001f) { static float wp; float f = 90 + 500 * cur.warp; s += cur.warp * cur.warp * (adv(wp, f) * .08f + std::sin(wp * TWO_PI * 1.51f) * .05f + n * .05f); }
    // бур
    if (cur.drill > .001f) { static float d1; float saw = std::fmod(t * 92, 1.f) * 2 - 1; s += cur.drill * lpf(d1, saw * .3f + n * .5f, 1600 + 600 * std::sin(t * 31)) * .5f; }
    // дыхание в шлеме
    if (cur.breath > .001f) {
      float period = 3.6f - 1.6f * cur.heart; float ph = std::fmod(t, period) / period;
      float in = ph < .4f ? std::sin(ph / .4f * 3.14159f) : 0, ex = ph > .48f && ph < .95f ? std::sin((ph - .48f) / .47f * 3.14159f) : 0;
      float a = lpf(br1, n, 650 + 900 * in); s += cur.breath * a * (in * .28f + ex * .2f);
    }
    // сердце при ранениях
    if (cur.heart > .3f) { float ph = std::fmod(t, .75f); float th = (ph < .12f ? std::exp(-ph * 30) : 0) + (ph > .2f && ph < .32f ? std::exp(-(ph - .2f) * 30) * .7f : 0); s += std::sin(t * TWO_PI * 52) * th * (cur.heart - .3f) * .6f; }
    float L = s, R = s;
    for (Voice& v : voices) if (v.kind >= 0) { float pan = v.pan; float x = voiceSample(v); L += x * std::sqrt(std::fmax(0.f, .5f - pan * .5f)) * 1.41f; R += x * std::sqrt(std::fmax(0.f, .5f + pan * .5f)) * 1.41f; }
    float cut = 16000 - 15000 * cur.muffle;
    L = lpf(outL, L, cut); R = lpf(outR, R, cut);
    o[i * 2] = std::tanh(L * master); o[i * 2 + 1] = std::tanh(R * master);
  }
}

bool init() {
  ma_device_config c = ma_device_config_init(ma_device_type_playback);
  c.playback.format = ma_format_f32; c.playback.channels = 2; c.sampleRate = SR; c.dataCallback = cb;
  if (ma_device_init(nullptr, &c, &dev) != MA_SUCCESS) return false;
  if (ma_device_start(&dev) != MA_SUCCESS) { ma_device_uninit(&dev); return false; }
  ok = true; return true;
}
void shutdown() { if (ok) ma_device_uninit(&dev); ok = false; }
void set(const State& s) { if (!ok) return; std::lock_guard<std::mutex> lock(mx); target = s; }
void play(Sfx s, float vol, float pitch, float pan) {
  if (!ok) return; std::lock_guard<std::mutex> lock(mx);
  for (Voice& v : voices) if (v.kind < 0) { v = Voice(); v.kind = s; v.vol = vol; v.pitch = pitch; v.pan = pan; return; }
}
void volume(float v) { std::lock_guard<std::mutex> lock(mx); master = v; }
}
