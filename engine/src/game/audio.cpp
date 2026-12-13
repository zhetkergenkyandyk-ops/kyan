#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MINIAUDIO_IMPLEMENTATION
#include <miniaudio.h>
#include "audio.h"
#include "runtime.h"
#include "../core/util.h"
#include <unordered_map>
#include <memory>
#include <cmath>

namespace audio {
static ma_engine s_eng; static int s_state = 0;   // 0 не начато, 1 работает, -1 нет устройства
static bool eng() {
  if (s_state == 0) { s_state = ma_engine_init(nullptr, &s_eng) == MA_SUCCESS ? 1 : -1; if (s_state < 0) logw("Звук недоступен: не найдено устройство вывода"); }
  return s_state > 0;
}
bool available() { return eng(); }
struct Snd {
  std::shared_ptr<std::vector<uint8_t>> data; ma_decoder dec; ma_sound snd; bool ok = false; game::Runtime* R = nullptr; uint64_t node = 0; bool spatial = false;
  ~Snd() { if (ok) { ma_sound_uninit(&snd); ma_decoder_uninit(&dec); } }
};
static std::unordered_map<std::string, std::shared_ptr<std::vector<uint8_t>>> s_cache;
static std::unordered_map<uint64_t, std::unique_ptr<Snd>> s_snd;
static std::unique_ptr<Snd> s_prev;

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
  bool sp = n->type == "AudioStreamPlayer3D";
  auto s = load(n->s("stream"), sp); if (!s) return;
  s->R = R; s->node = n->id;
  ma_sound_set_volume(&s->snd, ma_volume_db_to_linear(n->f("volume_db"))); ma_sound_set_pitch(&s->snd, std::max(.01f, n->f("pitch_scale")));
  ma_sound_set_looping(&s->snd, n->b("loop"));
  if (sp) { vec3 p = n->global().pos(); ma_sound_set_position(&s->snd, p.x, p.y, p.z); ma_sound_set_min_distance(&s->snd, std::max(.01f, n->f("unit_size")));
    ma_sound_set_max_distance(&s->snd, std::max(.1f, n->f("max_distance"))); ma_sound_set_attenuation_model(&s->snd, ma_attenuation_model_inverse); }
  if (from > 0) ma_sound_seek_to_pcm_frame(&s->snd, (ma_uint64)(from * ma_engine_get_sample_rate(&s_eng)));
  ma_sound_start(&s->snd);
  s_snd[n->id] = std::move(s);
}
void stop(Node* n) { s_snd.erase(n->id); }
bool playing(Node* n) { auto it = s_snd.find(n->id); return it != s_snd.end() && ma_sound_is_playing(&it->second->snd); }
float position(Node* n) { auto it = s_snd.find(n->id); if (it == s_snd.end()) return 0; float c = 0; ma_sound_get_cursor_in_seconds(&it->second->snd, &c); return c; }
void update(game::Runtime* R, const mat4& L) {
  if (s_state <= 0) return;
  vec3 p = L.pos(), f = -normalize(L.col(2)), u = normalize(L.col(1));
  ma_engine_listener_set_position(&s_eng, 0, p.x, p.y, p.z); ma_engine_listener_set_direction(&s_eng, 0, f.x, f.y, f.z); ma_engine_listener_set_world_up(&s_eng, 0, u.x, u.y, u.z);
  std::vector<uint64_t> done;
  for (auto& kv : s_snd) {
    Snd& s = *kv.second; if (s.R != R) continue;
    auto it = R->nodes.find(kv.first); if (it == R->nodes.end() || it->second->freed) { done.push_back(kv.first); continue; }
    Node* n = it->second;
    if (s.spatial) { vec3 q = n->global().pos(); ma_sound_set_position(&s.snd, q.x, q.y, q.z); }
    ma_sound_set_volume(&s.snd, ma_volume_db_to_linear(n->f("volume_db"))); ma_sound_set_pitch(&s.snd, std::max(.01f, n->f("pitch_scale")));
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
