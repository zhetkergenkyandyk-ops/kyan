// Звук синтезируется на лету: гул реактора, насосы, щелчки, дыхание в скафандре, ветер, двигатели, бур, крики. Без музыки и голосов.
#pragma once

enum Sfx { SFX_CLICK, SFX_LAMP, SFX_STEP, SFX_STEP_METAL, SFX_PICK, SFX_DRILL_HIT, SFX_CRAFT, SFX_ERROR, SFX_ALARM, SFX_DOOR, SFX_IMPACT, SFX_HURT, SFX_CALL, SFX_SUIT, SFX_GROWL, SFX_ROAR, SFX_SHOT, SFX_BOOM, SFX_BEEP, SFX_FLESH, SFX_SWISH, SFX_COUNT };

namespace audio {
struct State {
  float hum = 0, pump = 0, wind = 0, rain = 0, engine = 0, warp = 0, drill = 0, breath = 0, heart = 0;
  float muffle = 0;    // 1 — за бортом вакуум, слышно только через скафандр
};
bool init();
void shutdown();
void set(const State& s);
void play(Sfx s, float volume = 1, float pitch = 1, float pan = 0);
void volume(float v);
}
