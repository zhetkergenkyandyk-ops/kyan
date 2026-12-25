// Походка животных: простое физическое тело на пружинящих ногах и маленькая нейросеть, которая им управляет.
// Один и тот же код крутит физику и при обучении (tools/train_gait.cpp), и в игре — поэтому сеть ведёт себя одинаково.
// Всё в безразмерных величинах: длина — в высотах бедра L, время — в sqrt(L/g). Так одна сеть годится
// и для мелких, и для крупных зверей при любой тяжести.
#pragma once
#include <algorithm>
#include <cmath>

namespace gait {

constexpr int NIN = 19, NH1 = 24, NH2 = 16, NOUT = 10;
constexpr int NW = NIN * NH1 + NH1 + NH1 * NH2 + NH2 + NH2 * NOUT + NOUT;
constexpr float STEP = .02f;          // шаг физики (в единицах sqrt(L/g))
constexpr int CONTROL_EVERY = 5;      // сеть решает раз в столько шагов
constexpr float REST_Z = .9f;         // высота центра тела в покое

struct Body {
  int legs = 4;          // 2, 4 или 6; порядок: пары от задней к передней, в паре левая (−x), правая (+x)
  float a = .6f;         // половина расстояния между передними и задними бёдрами
  float w = .25f;        // половина ширины постановки ног
  int pairs() const { return legs / 2; }
  float hipX(int i) const { int p = i / 2; return pairs() == 1 ? 0.f : -a + 2 * a * p / (pairs() - 1); }   // вперёд
  float hipY(int i) const { return (i & 1) ? w : -w; }                                                      // вбок
  // сдвиг фазы ноги в обычной походке: два — поочерёдно, четыре — рысь по диагонали, шесть — «треножник»
  float basePhase(int i) const { int p = i / 2; bool left = !(i & 1); return legs == 2 ? (left ? 0.f : .5f) : legs == 4 ? (((p == 0) == left) ? 0.f : .5f) : (((p % 2 == 0) == left) ? 0.f : .5f); }
};

struct State {
  float z = REST_Z, vz = 0, pitch = 0, dpitch = 0, roll = 0, droll = 0, v = 0, phase = 0, duty = .66f;
  float fx[6] = {}, lx[6] = {}, lift[6] = {};   // стопа относительно центра тела (вперёд), точка отрыва, высота подъёма
  bool stance[6] = {true, true, true, true, true, true};
  float act[NOUT] = {};                          // сглаженные решения сети
  int tick = 0;
};

struct Cmd {
  float v = 0;           // желаемая скорость
  float turn = 0;        // боковое ускорение на повороте в долях g (плюс — поворот в сторону +x)
  float gz[6] = {};      // высота земли под стопами относительно земли под телом
};

inline void reset(const Body& b, State& s) { s = State(); for (int i = 0; i < b.legs; i++) s.fx[i] = s.lx[i] = b.hipX(i); }

inline void net(const float* w, const float* in, float* out) {
  float h1[NH1], h2[NH2];
  const float* p = w;
  for (int i = 0; i < NH1; i++) { float s = 0; for (int k = 0; k < NIN; k++) s += p[k] * in[k]; p += NIN; h1[i] = s; }
  for (int i = 0; i < NH1; i++) h1[i] = std::tanh(h1[i] + *p++);
  for (int i = 0; i < NH2; i++) { float s = 0; for (int k = 0; k < NH1; k++) s += p[k] * h1[k]; p += NH1; h2[i] = s; }
  for (int i = 0; i < NH2; i++) h2[i] = std::tanh(h2[i] + *p++);
  for (int i = 0; i < NOUT; i++) { float s = 0; for (int k = 0; k < NH2; k++) s += p[k] * h2[k]; p += NH2; out[i] = s; }
  for (int i = 0; i < NOUT; i++) out[i] = std::tanh(out[i] + *p++);
}

// один шаг STEP. weights == nullptr — обычная походка без нейросети (с ней сравнивается обученная)
inline void step(const Body& b, State& s, const Cmd& c, const float* weights) {
  float slope = 0, meanGz = 0;
  for (int i = 0; i < b.legs; i++) meanGz += c.gz[i] / b.legs;
  if (b.pairs() > 1) slope = ((c.gz[b.legs - 1] + c.gz[b.legs - 2]) - (c.gz[0] + c.gz[1])) * .5f / (2 * b.a + 1e-3f);

  if (weights && s.tick % CONTROL_EVERY == 0) {
    float in[NIN] = {
      std::sin(6.2831853f * s.phase), std::cos(6.2831853f * s.phase), (s.z - REST_Z - meanGz) * 6, s.vz * 4,
      s.pitch * 4, s.dpitch * 2, s.roll * 4, s.droll * 2, s.v, c.v, c.v - s.v, c.turn * 3, b.a,
      b.legs == 2 ? 1.f : 0.f, b.legs == 4 ? 1.f : 0.f, b.legs == 6 ? 1.f : 0.f, slope * 3, s.duty, b.w * 3};
    float out[NOUT]; net(weights, in, out);
    for (int i = 0; i < NOUT; i++) s.act[i] += (out[i] - s.act[i]) * .35f;
  }
  s.tick++;

  // ритм: частота шага растёт со скоростью; стоя зверь доставляет ноги на место и замирает
  float away = 0; for (int i = 0; i < b.legs; i++) away = std::max(away, std::fabs(s.fx[i] - b.hipX(i)));
  bool moving = c.v > .03f || s.v > .05f || away > .16f;
  float f = (.2f + .55f * std::sqrt(std::max(s.v, c.v * .5f))) * (1 + .4f * s.act[0]);
  float run = std::min(1.f, std::max(0.f, (s.v - .6f) / .8f));
  s.duty = std::min(.82f, std::max(.38f, .66f - .18f * run + .14f * s.act[1]));
  if (moving) { s.phase += f * STEP; s.phase -= std::floor(s.phase); }

  float Fz[6] = {}, sumFz = 0;
  const float kSpring = 1 / (.1f * b.legs * .62f), kDamp = 2.85f / (b.legs * .62f);
  for (int i = 0; i < b.legs; i++) {
    int p = i / 2; float front = b.pairs() == 1 ? .5f : (float)p / (b.pairs() - 1);
    float ph = s.phase + b.basePhase(i) + .28f * s.act[2] * front + ((i & 1) ? .18f * s.act[3] : 0.f);
    ph -= std::floor(ph);
    bool st = !moving || ph < s.duty;
    if (s.stance[i] && !st) s.lx[i] = s.fx[i];
    s.stance[i] = st;
    float xh = b.hipX(i);
    if (!st) {   // перенос: стопа летит туда, где понадобится опора
      float u = (ph - s.duty) / (1 - s.duty), e = u * u * (3 - 2 * u);
      float Ts = s.duty / std::max(f, .05f);
      float off = s.v * Ts * .5f + .12f * s.act[front > .5f ? 6 : 7] + .12f * (s.v - c.v);
      float target = xh + std::min(.55f, std::max(-.55f, off));
      s.fx[i] = s.lx[i] + (target - s.lx[i]) * e;
      s.lift[i] = std::sin(3.14159265f * u) * (.11f + .1f * std::min(1.f, s.v));
    } else {
      s.fx[i] -= s.v * STEP; s.lift[i] = 0;
      float rest = 1 + .12f * s.act[front > .5f ? 4 : 5];
      float hh = s.z + xh * s.pitch + b.hipY(i) * s.roll - c.gz[i];
      float hhd = s.vz + xh * s.dpitch + b.hipY(i) * s.droll;
      if (std::fabs(s.fx[i] - xh) < .62f) Fz[i] = std::min(3.f, std::max(0.f, kSpring * (rest - hh) - kDamp * hhd));
      sumFz += Fz[i];
    }
  }

  float drive = std::min(.45f, std::max(-.4f, 1.6f * (c.v - s.v) + .25f * s.act[8] + .05f * s.v));
  float Fx = 0, tPitch = 0, tRoll = 0;
  for (int i = 0; i < b.legs; i++) {
    if (Fz[i] <= 0) continue;
    float fx = std::min(.7f * Fz[i], std::max(-.7f * Fz[i], drive * Fz[i] / sumFz));   // не больше, чем держит трение
    Fx += fx; tPitch += Fz[i] * s.fx[i]; tRoll += Fz[i] * b.hipY(i);
  }
  tPitch += s.z * Fx - .6f * (s.pitch - slope) - .28f * s.dpitch + .15f * s.act[9];
  tRoll += s.z * c.turn - .6f * s.roll - .28f * s.droll;

  float Iy = .08f + b.a * b.a / 3, Ix = .08f + b.w * b.w;
  s.vz += (sumFz - 1) * STEP; s.z += s.vz * STEP;
  s.dpitch += tPitch / Iy * STEP; s.pitch += s.dpitch * STEP;
  s.droll += tRoll / Ix * STEP; s.roll += s.droll * STEP;
  s.v = std::max(0.f, s.v + (Fx - .05f * s.v) * STEP);
}

}  // namespace gait
