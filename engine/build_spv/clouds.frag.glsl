#version 460
#extension GL_GOOGLE_include_directive : require
#line 1
// Панорама облаков: марш луча через слой облаков для каждого направления верхней полусферы.
// rgb — свет облаков (солнце с самозатенением по Беру + многократное рассеяние, небо), a — пропускание.
#include "common.glsl"
#include "atmosphere.glsl"
#include "sky.glsl"
layout(set = 1, binding = 17) uniform sampler3D tNoise;
#include "clouds.glsl"
layout(location = 0) in vec2 vUV; layout(location = 0) out vec4 oCol;
float hgC(float mu, float g) { return (1.0 - g * g) / (4.0 * PI * pow(max(1.0 + g * g - 2.0 * g * mu, 1e-4), 1.5)); }
void main() {
  vec3 rd = cloudDir(vUV);
  float camH = clamp(uCamPos.y, 0.0, uCloud0.z - 1.0);
  float t0 = cloudShell(camH, rd.y, uCloud0.z), t1 = cloudShell(camH, rd.y, uCloud0.z + uCloud0.w);
  t1 = min(t1, t0 + 60000.0);
  vec3 ro = vec3(uCamPos.x, camH, uCamPos.z);
  const int N = 36; float dt = (t1 - t0) / float(N);
  float j = ign(gl_FragCoord.xy + float(int(uJitter.z) % 8) * 3.7);
  float mu = dot(rd, uSunDir.xyz);
  float phase = mix(hgC(mu, 0.75), hgC(mu, -0.2), 0.3) * 4.0 * PI;   // вперёд — яркая кайма, назад — мягкий свет
  vec3 sun = uSunCol.w > 0.5 ? uSunCol.rgb : vec3(0);
  vec3 skyA = skyColor(vec3(0, 1, 0), false), skyG = skyColor(normalize(vec3(rd.x, 0.08, rd.z)), false) * 0.6;   // сверху — зенит, снизу — горизонт
  vec3 S = vec3(0); float T = 1.0;
  for (int i = 0; i < N; i++) {
    vec3 p = ro + rd * (t0 + (float(i) + j) * dt); float h = cloudH(p);
    float d = cloudDens(p, h, true); if (d <= 0.0) continue;
    // самозатенение: 5 шагов к солнцу
    float od = 0.0, ls = 90.0; vec3 lp = p;
    for (int k = 0; k < 5; k++) { lp += uSunDir.xyz * ls; od += cloudDens(lp, cloudH(lp), false) * ls; ls *= 1.7; }
    float light = max(exp(-od), exp(-od * 0.25) * 0.35) * (1.0 - exp(-d * 400.0) * 0.5);   // + многократное рассеяние, «пудра» по краям
    vec3 lum = sun * phase * light * 0.25 + mix(skyG, skyA, h) * (0.35 + 0.65 * h);
    float tr = exp(-d * dt);
    S += T * lum * (1.0 - tr); T *= tr;
    if (T < 0.01) break;
  }
  float fade = exp(-t0 / 45000.0) * smoothstep(0.0, 0.06, rd.y);   // дымка у горизонта
  oCol = vec4(S * fade, mix(1.0, T, fade));
}
