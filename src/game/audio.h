// Quanta: звук (miniaudio) — AudioStreamPlayer и AudioStreamPlayer3D, предпросмотр в редакторе
#pragma once
#include "../scene/node.h"
#include <string>

namespace game { struct Runtime; }
namespace audio {
bool available();
void play(game::Runtime* R, Node* n, float fromSec = 0);
void stop(Node* n);
bool playing(Node* n);
float position(Node* n);
void update(game::Runtime* R, const mat4& listener, bool mute = false);   // положение слушателя, 3D-звуки, сигнал finished
void stopAll(game::Runtime* R);
void setPaused(game::Runtime* R, bool paused);
bool preview(const std::string& res);                 // редактор: прослушать файл
void stopPreview();
bool previewing();
void configure(int sampleRate, int latencyMs);   // до первого звука
}
