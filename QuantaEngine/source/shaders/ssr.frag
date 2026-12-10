// Отражения в экранном пространстве: марш луча в пространстве вида по буферу глубины + уточнение,
// цвет — из прошлого кадра (история TAA) с репроекцией. rgb — отражение, a — уверенность.
#include "common.glsl"
layout(location = 0) in vec2 vUV; layout(location = 0) out vec4 oCol;
layout(set = 1, binding = 0) uniform sampler2D tPrev; layout(set = 1, binding = 5) uniform sampler2D gNrm; layout(set = 1, binding = 7) uniform sampler2D gDepth;
vec3 proj(vec3 w) { vec4 c = uViewProj * vec4(w, 1.0); return vec3(c.xy / c.w * 0.5 + 0.5, c.z / c.w); }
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
  // шаг растёт геометрически: близко — точно, далеко — быстро
  float t = 0.0, dt = max(vd * 0.01, 0.04); vec3 hit = vec3(-1); float lastT = 0.0;
  for (int i = 0; i < steps; i++) {
    t += dt * (1.0 + j * 0.5); dt *= 1.12; if (t > maxD) break;
    vec3 w = o + R * t; vec3 s = proj(w);
    if (any(lessThan(s.xy, vec2(0))) || any(greaterThan(s.xy, vec2(1))) || s.z <= 0.0) break;
    float sd = texture(gDepth, s.xy).r; if (sd <= 0.0) { lastT = t; continue; }
    float sceneVD = viewDepth(worldFromDepth(s.xy, sd)), rayVD = viewDepth(w);
    float diff = rayVD - sceneVD;
    if (diff > 0.0 && diff < th + t * 0.03) {
      // уточнение делением пополам
      float a0 = lastT, a1 = t;
      for (int k = 0; k < 5; k++) { float m = (a0 + a1) * 0.5; vec3 wm = o + R * m; vec3 sm = proj(wm); float sdm = texture(gDepth, sm.xy).r;
        float dm = viewDepth(wm) - (sdm <= 0.0 ? 1e9 : viewDepth(worldFromDepth(sm.xy, sdm))); if (dm > 0.0) a1 = m; else a0 = m; }
      hit = o + R * a1; break;
    }
    lastT = t;
  }
  if (hit.x == -1.0 && hit.y == -1.0 && hit.z == -1.0) { oCol = vec4(0); return; }
  vec4 pc = uPrevViewProj * vec4(hit, 1.0); vec2 puv = pc.xy / pc.w * 0.5 + 0.5;
  if (any(lessThan(puv, vec2(0))) || any(greaterThan(puv, vec2(1)))) { oCol = vec4(0); return; }
  vec2 e = min(puv, 1.0 - puv); float edge = saturate(min(e.x, e.y) / max(uSSR.w, 1e-3));
  float facing = smoothstep(-0.05, 0.25, dot(R, -normalize(uCamPos.xyz - P)) * -1.0 + 0.25);   // лучи «в камеру» не видны на экране
  vec3 c = textureLod(tPrev, puv, rough * 4.0).rgb;
  oCol = vec4(min(c, vec3(64.0)), edge * (1.0 - smoothstep(0.6 * maxD, maxD, distance(hit, P))) * max(facing, 0.3));
}
