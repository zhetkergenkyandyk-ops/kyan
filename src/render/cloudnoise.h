// Шум для объёмных облаков: 64³ RGBA8, бесшовный. R — Перлин–Уорли (форма), G/B/A — Уорли 4/8/16 (размывание краёв)
#pragma once
#include <vector>
#include <cstdint>
void genCloudNoise(int N, std::vector<uint8_t>& out);
