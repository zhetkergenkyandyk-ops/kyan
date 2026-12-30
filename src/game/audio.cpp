#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MINIAUDIO_IMPLEMENTATION
#include <miniaudio.h>
#undef near   // windows.h занимает эти слова макросами
#undef far
#undef small
#include "audio.h"
#include "runtime.h"
#include "../core/util.h"
#include "../platform/app.h"
#include <unordered_map>
#include <memory>
#include <cmath>

namespace audio {
static ma_engine s_eng; static int s_state = 0;   // 0 не начато, 1 работает, -1 нет устройства
static int s_rate = 0, s_lat = 0; void configure(int rate, int ms) { if (s_state == 0) s_rate = rate, s_lat = ms; }
static bool eng() {
  if (s_state == 0) { ma_engine_config ec = ma_engine_config_init(); if (s_rate > 0) ec.sampleRate = (ma_uint32)s_rate; if (s_lat > 0) ec.periodSizeInMilliseconds = (ma_uint32)s_lat; s_state = ma_engine_init(&ec, &s_eng) == MA_SUCCESS ? 1 : -1; if (s_state < 0) logw("Звук недоступен: не найдено устройство вывода"); }
  return s_state > 0;
}
bool available() { return eng(); }
struct Snd {
  std::shared_ptr<std::vector<uint8_t>> data; ma_decoder dec; ma_sound snd; bool ok = false; game::Runtime* R = nullptr; uint64_t node = 0; bool spatial = false, hasWas = false; vec3 was;
  ~Snd() { if (ok) { ma_sound_uninit(&snd); ma_decoder_uninit(&dec); } }
};
static std::unordered_map<std::string, std::shared_ptr<std::vector<uint8_t>>> s_cache;
static std::unordered_map<uint64_t, std::unique_ptr<Snd>> s_snd;
static std::unique_ptr<Snd> s_prev; static double s_at = 0; static vec3 s_ear; static bool s_earHas = false;

static std::unique_ptr<Snd> load(const std::string& res, bool spatial) {
  if (!eng() || res.empty()) return nullptr;
  auto& d = s_cache[res];
  if (!d) { d = std::make_shared<std::vector<uint8_t>>(); if (!fs::readBytes(project::abs(res), *d) || d->empty()) { s_cache.erase(res); loge("Звук: не найден файл %s", res.c_str()); return nullptr; } }
  auto s = std::make_unique<Snd>(); s->data = d; s->spatial = spatial;
  ma_decoder_config dc = ma_decoder_config_init(ma_format_f32, 0, 0);
  if (ma_decoder_init_memory(d->data(), d->size(), &dc, &s->dec) != MA_SUCCESS) { loge("Звук: формат не поддерживается (%s). Нужны .wav, .mp3 или .flac", res.c_str()); return nullptr; }
  if (ma_sound_init_from_data_source(&s_eng, &s->dec, spatial ? 0 : MA_SOUND_FLAG_NO_SPATIALIZATION, nullptr, &s->snd) != MA_SUCCESS) { ma_decoder_uninit(&s->dec); return nullptr; }
  s->ok = true; return s;
}
void play(game::Runtime* R, Node* n, float from) {
  stop(n);
  const auto& c = R->cfg; if (!c.audioOn) return;
  bool sp = n->type == "AudioStreamPlayer3D";
  if (c.maxVoices > 0 && (int)s_snd.size() >= c.maxVoices) {   // голосов больше предела: замолкает самый далёкий, а если дальше всех новый — он и не звучит
    auto dist = [&](Node* q) { return q && q->type == "AudioStreamPlayer3D" ? length(q->global().pos() - s_ear) : 0.f; }; uint64_t worst = 0; float d = dist(n); for (auto& kv : s_snd) { auto it = R->nodes.find(kv.first); const float e = it == R->nodes.end() ? 1e9f : dist(it->second); if (e > d) d = e, worst = kv.first; } if (!worst) return; s_snd.erase(worst); }
  auto s = load(n->s("stream"), sp); if (!s) return;
  s->R = R; s->node = n->id;
  ma_sound_set_volume(&s->snd, ma_volume_db_to_linear(n->f("volume_db"))); ma_sound_set_pitch(&s->snd, std::max(.01f, n->f("pitch_scale") * c.pitchScale));
  ma_sound_set_looping(&s->snd, n->b("loop"));
  if (sp) { vec3 p = n->global().pos(); ma_sound_set_position(&s->snd, p.x, p.y, p.z); ma_sound_set_min_distance(&s->snd, std::max(.01f, n->f("unit_size") * c.soundDistScale));
    ma_sound_set_max_distance(&s->snd, std::max(.1f, n->f("max_distance") * c.soundDistScale)); ma_sound_set_doppler_factor(&s->snd, c.doppler); ma_sound_set_attenuation_model(&s->snd, ma_attenuation_model_inverse); ma_sound_set_rolloff(&s->snd, c.rolloff); }
  if (c.soundFade > 0) ma_sound_set_fade_in_milliseconds(&s->snd, 0, 1, (ma_uint64)c.soundFade);
  if (from > 0) ma_sound_seek_to_pcm_frame(&s->snd, (ma_uint64)(from * ma_engine_get_sample_rate(&s_eng)));
  ma_sound_start(&s->snd);
  s_snd[n->id] = std::move(s);
}
void stop(Node* n) { s_snd.erase(n->id); }
bool playing(Node* n) { auto it = s_snd.find(n->id); return it != s_snd.end() && ma_sound_is_playing(&it->second->snd); }
float position(Node* n) { auto it = s_snd.find(n->id); if (it == s_snd.end()) return 0; float c = 0; ma_sound_get_cursor_in_seconds(&it->second->snd, &c); return c; }
void update(game::Runtime* R, const mat4& L, bool mute) {
  if (s_state <= 0) return;
  const auto& c = R->cfg; ma_engine_set_volume(&s_eng, mute || !c.audioOn || c.masterDb <= -80 ? 0.f : ma_volume_db_to_linear(c.masterDb));
  const double now = app::time(); const float dt = s_at > 0 ? (float)std::min(now - s_at, .25) : 0; s_at = now;
  auto vel = [&](vec3 q, vec3& was, bool& has) { vec3 v = has && dt > 1e-4f ? (q - was) / dt : vec3(0, 0, 0); was = q; has = true; return length(v) > 150 ? vec3(0, 0, 0) : v; };   // скорость — для Доплера; скачок (телепорт) — не движение
  vec3 p = L.pos(), f = -normalize(L.col(2)), u = normalize(L.col(1));
  ma_engine_listener_set_position(&s_eng, 0, p.x, p.y, p.z); ma_engine_listener_set_direction(&s_eng, 0, f.x, f.y, f.z); ma_engine_listener_set_world_up(&s_eng, 0, u.x, u.y, u.z);
  { vec3 v = vel(p, s_ear, s_earHas); ma_engine_listener_set_velocity(&s_eng, 0, v.x, v.y, v.z); }
  std::vector<uint64_t> done;
  for (auto& kv : s_snd) {
    Snd& s = *kv.second; if (s.R != R) continue;
    auto it = R->nodes.find(kv.first); if (it == R->nodes.end() || it->second->freed) { done.push_back(kv.first); continue; }
    Node* n = it->second;
    if (s.spatial) { vec3 q = n->global().pos(); ma_sound_set_position(&s.snd, q.x, q.y, q.z); vec3 v = vel(q, s.was, s.hasWas); ma_sound_set_velocity(&s.snd, v.x, v.y, v.z); ma_sound_set_doppler_factor(&s.snd, c.doppler); }
    ma_sound_set_volume(&s.snd, ma_volume_db_to_linear(n->f("volume_db"))); ma_sound_set_pitch(&s.snd, std::max(.01f, n->f("pitch_scale") * c.pitchScale));
    if (ma_sound_at_end(&s.snd) && !ma_sound_is_looping(&s.snd)) done.push_back(kv.first);
  }
  for (uint64_t id : done) { s_snd.erase(id); auto it = R->nodes.find(id); if (it != R->nodes.end() && !it->second->freed) R->emitSignal(it->second, "finished"); }
}
void stopAll(game::Runtime* R) { for (auto it = s_snd.begin(); it != s_snd.end();) { if (it->second->R == R) it = s_snd.erase(it); else ++it; } }
void setPaused(game::Runtime* R, bool paused) {
  for (auto& kv : s_snd) if (kv.second->R == R) { if (paused) ma_sound_stop(&kv.second->snd); else if (!ma_sound_at_end(&kv.second->snd)) ma_sound_start(&kv.second->snd); }
}
bool preview(const std::string& res) { s_prev = load(res, false); if (!s_prev) return false; ma_sound_start(&s_prev->snd); return true; }
void stopPreview() { s_prev.reset(); }
bool previewing() { return s_prev && ma_sound_is_playing(&s_prev->snd); }
}
