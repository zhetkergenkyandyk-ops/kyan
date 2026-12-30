// Небо: физическое (таблица SKYVIEW), процедурное (как ProceduralSkyMaterial) или цвет фона. Солнце — от направленного света.
layout(set = 1, binding = 13) uniform sampler2D uSkyView; layout(set = 1, binding = 14) uniform sampler2D uTransLUT;
vec2 skyUV(vec3 rd) {
  float h = uAtmo.z; float horizon = acos(clamp(sqrt(max(h * h - groundR * groundR, 0.0)) / h, -1.0, 1.0)) - 0.5 * PI;
  float alt = asin(clamp(rd.y, -1.0, 1.0));
  vec2 sh = normalize(uSunDir.xz + vec2(1e-5, 0.0)), dh = normalize(rd.xz + vec2(1e-6, 0.0));
  float az = atan(sh.x * dh.y - sh.y * dh.x, dot(sh, dh));
  float v;
  if (alt < horizon) { float c = sqrt(saturate((horizon - alt) / (0.5 * PI + horizon))); v = 0.5 * (1.0 - c); }
  else { float c = sqrt(saturate((alt - horizon) / (0.5 * PI - horizon))); v = 0.5 * (1.0 + c); }
  return vec2(az / (2.0 * PI) + 0.5, v);
}
float curveMix(float c, float k) { return saturate(1.0 - pow(saturate(1.0 - c), 1.0 / max(k, 1e-3))); }
// sunDisk: рисовать диск солнца (для фона да, для кубкарты отражений — нет: блик даёт прямой свет)
vec3 skyColor(vec3 rd, bool sunDisk) {
  int mode = int(uSkyTop.w + 0.5); float E = uSkyHor.w;
  if (mode == 2) return uClear.rgb * E;
  vec3 sunC = uSunCol.rgb; float sunCos = dot(rd, uSunDir.xyz);
  float sz = max(uGroundHor.w, 0.0035);   // угловой радиус диска (рад)
  if (mode == 0) {   // физическое небо
    vec3 c = texture(uSkyView, skyUV(rd)).rgb * sunC * 6.0;
    vec3 gnd = uGroundBot.rgb * (sunC * max(uSunDir.y, 0.0) * 0.3 + texture(uSkyView, skyUV(vec3(0, 1, 0))).rgb * sunC * 2.0);
    c = mix(c, gnd, smoothstep(0.0, -0.06, rd.y));
    if (sunDisk && rd.y > -0.01) {
      float d = smoothstep(cos(sz * 1.15), cos(sz * 0.85), sunCos);
      vec3 tr = texture(uTransLUT, vec2(clamp(0.5 + 0.5 * uSunDir.y, 0.0, 1.0), 0.0)).rgb;
      c += tr * sunC * d * 40.0 / max(sz * sz * 3000.0, 0.2);
    }
    return c * E;
  }
  // процедурное небо
  float vAng = acos(clamp(rd.y, -1.0, 1.0));
  float c = 1.0 - vAng / (0.5 * PI);
  vec3 sky = mix(uSkyHor.rgb, uSkyTop.rgb, curveMix(c, uGroundBot.w));
  if (uSunCol.w > 0.5) {
    float ang = acos(clamp(sunCos, -1.0, 1.0)); const float amax = 30.0 * PI / 180.0;
    vec3 sl = sunC / PI;   // цвет·энергия (без множителя π прямого света)
    if (ang < sz) { if (sunDisk) sky = sl * 8.0; else sky = mix(sky, sl, 0.5); }
    else if (ang < amax) { float c2 = (ang - sz) / (amax - sz); sky = mix(sl * (sunDisk ? 1.0 : 0.6), sky, curveMix(c2, 0.15)); }
  }
  float cg = (vAng - 0.5 * PI) / (0.5 * PI);
  vec3 ground = mix(uGroundHor.rgb, uGroundBot.rgb, curveMix(cg, 0.02));
  return (rd.y >= 0.0 ? sky : ground) * E;
}
