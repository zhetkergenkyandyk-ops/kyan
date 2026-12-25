#version 460
#extension GL_GOOGLE_include_directive : require
#line 1
// Отражения в экранном пространстве: марш луча в пространстве вида по буферу глубины + уточнение,
// цвет — из прошлого кадра (история TAA) с репроекцией. rgb — отражение, a — уверенность.
#include "common.glsl"
layout(location = 0) in vec2 vUV; layout(location = 0) out vec4 oCol;
layout(set = 1, binding = 0) uniform sampler2D tPrev; layout(set = 1, binding = 5) uniform sampler2D gNrm; layout(set = 1, binding = 7) uniform sampler2D gDepth;
void main() {
  float dz = texture(gDepth, vUV).r; if (dz <= 0.0) { oCol = vec4(0); return; }
  vec4 nn = texture(gNrm, vUV); float rough = nn.z; if (rough > 0.75) { oCol = vec4(0); return; }
  vec3 P = worldFromDepth(vUV, dz); vec3 N = decodeN(nn.xy); vec3 V = normalize(P - uCamPos.xyz);
  if (uJitter.w > 0.5) V = viewRay(vUV);
  vec3 R = reflect(V, N);
  float vd = viewDepth(P); float maxD = min(vd * 3.0 + 10.0, 300.0);
  int steps = int(uSSR.y); float th = uSSR.z;
  float j = ign(gl_FragCoord.xy + float(int(uJitter.z) % 16) * 5.3);
  vec3 o = P + N * (0.02 + vd * 0.002);
  // шаг растёт геометрически: близко — точно, далеко — быстро.
  // Точка луча в пространстве отсечения линейна по t, поэтому матрица умножается один раз, а не на каждом шаге.
  vec4 c0 = uViewProj * vec4(o, 1.0), dc = uViewProj * vec4(R, 0.0);
  float vd0 = viewDepth(o), dvd = -(uView * vec4(R, 0.0)).z;
  float t = 0.0, dt = max(vd * 0.01, 0.04); float hitT = -1.0; float lastT = 0.0;
  for (int i = 0; i < steps; i++) {
    t += dt * (1.0 + j * 0.5); dt *= 1.12; if (t > maxD) break;
    vec4 cc = c0 + dc * t; if (cc.w <= 0.0) break; vec3 s = vec3(cc.xy / cc.w * 0.5 + 0.5, cc.z / cc.w);
    if (any(lessThan(s.xy, vec2(0))) || any(greaterThan(s.xy, vec2(1))) || s.z <= 0.0) break;
    float sd = texture(gDepth, s.xy).r; if (sd <= 0.0) { lastT = t; continue; }
    float diff = (vd0 + dvd * t) - linDepth(sd);
    if (diff > 0.0 && diff < th + t * 0.03) {
      // уточнение делением пополам
      float a0 = lastT, a1 = t;
      for (int k = 0; k < 5; k++) { float m = (a0 + a1) * 0.5; vec4 cm = c0 + dc * m; vec2 sm = cm.xy / cm.w * 0.5 + 0.5; float sdm = texture(gDepth, sm).r;
        float dm = (vd0 + dvd * m) - (sdm <= 0.0 ? 1e9 : linDepth(sdm)); if (dm > 0.0) a1 = m; else a0 = m; }
      hitT = a1; break;
    }
    lastT = t;
  }
  vec3 hit = hitT < 0.0 ? vec3(-1) : o + R * hitT;
  if (hit.x == -1.0 && hit.y == -1.0 && hit.z == -1.0) { oCol = vec4(0); return; }
  vec4 pc = uPrevViewProj * vec4(hit, 1.0); vec2 puv = pc.xy / pc.w * 0.5 + 0.5;
  if (any(lessThan(puv, vec2(0))) || any(greaterThan(puv, vec2(1)))) { oCol = vec4(0); return; }
  vec2 e = min(puv, 1.0 - puv); float edge = saturate(min(e.x, e.y) / max(uSSR.w, 1e-3));
  float facing = smoothstep(-0.05, 0.25, dot(R, -normalize(uCamPos.xyz - P)) * -1.0 + 0.25);   // лучи «в камеру» не видны на экране
  vec3 c = textureLod(tPrev, puv, rough * 4.0).rgb;
  oCol = vec4(min(c, vec3(64.0)), edge * (1.0 - smoothstep(0.6 * maxD, maxD, distance(hit, P))) * max(facing, 0.3));
}
