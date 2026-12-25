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

// ---- космос: звёзды, туманности, планеты (режим неба 3 и звёзды поверх неба планет) ----
float vn3(vec3 p) {
  vec3 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f);
  return mix(mix(mix(hash13(i), hash13(i + vec3(1,0,0)), f.x), mix(hash13(i + vec3(0,1,0)), hash13(i + vec3(1,1,0)), f.x), f.y),
             mix(mix(hash13(i + vec3(0,0,1)), hash13(i + vec3(1,0,1)), f.x), mix(hash13(i + vec3(0,1,1)), hash13(i + vec3(1,1,1)), f.x), f.y), f.z);
}
float fbm3(vec3 p) { float a = 0.5, s = 0.0; for (int i = 0; i < 5; i++) { s += a * vn3(p); p = p * 2.07 + vec3(11.7, 3.1, 7.3); a *= 0.5; } return s; }
vec3 starLayer(vec3 rd, float scale, float thresh, float gain) {
  vec3 p = rd * scale, i = floor(p); float h = hash13(i);
  if (h < thresh) return vec3(0);
  vec3 c = i + 0.5 + (vec3(hash13(i + 3.1), hash13(i + 7.7), hash13(i + 13.3)) - 0.5) * 0.6;
  float d = length(p - normalize(c) * scale);
  float m = pow((h - thresh) / (1.0 - thresh), 3.0);
  float t = hash13(i + 21.0);
  vec3 col = t < 0.2 ? vec3(0.65, 0.76, 1.0) : t < 0.75 ? vec3(1.0, 0.97, 0.93) : vec3(1.0, 0.72, 0.45);
  return col * (smoothstep(0.34, 0.02, d) * (0.15 + m * 3.0) * gain);
}
vec3 galaxyGlow(vec3 rd) {
  float a = uNeb.w; vec3 n = normalize(vec3(sin(a) * 0.55, 0.78, cos(a) * 0.55));
  float lat = dot(rd, n);
  float band = exp(-lat * lat * 16.0);
  vec3 q = rd * 3.2 + vec3(uStars.y * 0.37);
  float clouds = fbm3(q * 2.0), dust = fbm3(q * 4.3 + 5.0);
  vec3 c = vec3(0.55, 0.58, 0.72) * band * (0.25 + 1.5 * clouds * clouds) * 0.09;
  c *= 1.0 - 0.85 * smoothstep(0.45, 0.75, dust) * exp(-lat * lat * 60.0);
  float nb = fbm3(q + fbm3(q * 1.7) * 2.2);
  float nb2 = fbm3(q * 1.9 + 31.0);
  c += uNeb.rgb * pow(saturate(nb * 1.9 - 0.82), 2.0) * uStars.w * 0.55;
  c += uNeb.bgr * pow(saturate(nb2 * 2.0 - 1.05), 2.0) * uStars.w * 0.35;
  return c;
}
vec3 starField(vec3 rd) {
  float a = uNeb.w; vec3 n = normalize(vec3(sin(a) * 0.55, 0.78, cos(a) * 0.55));
  float dense = exp(-dot(rd, n) * dot(rd, n) * 14.0);
  return starLayer(rd, 110.0, 0.987, 1.4) + starLayer(rd, 260.0, 0.982 - dense * 0.02, 0.6) + starLayer(rd, 520.0, 0.975 - dense * 0.06, 0.28);
}
// планеты: луч — сфера на единичном расстоянии; c — то, что за телом
vec3 skyBodies(vec3 rd, vec3 c, float veil) {
  int n = int(uStars.z + 0.5);
  for (int k = 0; k < n; k++) {
    vec3 D = uBody[k].xyz; float r = sin(clamp(uBody[k].w, 0.0, 1.5)); float b = dot(rd, D);
    if (b < 0.0) continue;
    float ringK = uBodyB[k].w;
    vec3 T = normalize(cross(D, abs(D.y) > 0.95 ? vec3(1, 0, 0) : vec3(0, 1, 0))), U = cross(T, D);
    vec3 axis = normalize(U * 0.93 + T * 0.28 - D * 0.22);
    float disc = b * b - (1.0 - r * r);
    float tHit = 1e9; vec3 body = vec3(0); float cover = 0.0;
    vec3 ssun = normalize(uSunDir.xyz);
    int kind = int(uBodyA[k].w + 0.5);
    float edge = fwidth(b * b - (1.0 - r * r)) + 1e-7;
    if (disc > -edge) {
      tHit = b - sqrt(max(disc, 0.0));
      vec3 nr = normalize(rd * tHit - D);
      vec3 q = vec3(dot(nr, T), dot(nr, axis), dot(nr, cross(T, axis))) + float(k) * 7.13 + uStars.y * 0.11;
      float lat = dot(nr, axis);
      vec3 surf;
      if (kind == 1) {
        float w = fbm3(q * 3.0) * 1.6 + fbm3(q * 9.0) * 0.35;
        float s = sin(lat * 17.0 + w * 3.4) * 0.5 + 0.5;
        surf = mix(uBodyA[k].rgb, uBodyB[k].rgb, s) * (0.82 + 0.36 * fbm3(vec3(lat * 9.0 + w, lat * 23.0, 0.0)));
        float spot = smoothstep(0.82, 0.93, fbm3(q * 2.3 + 40.0)); surf = mix(surf, uBodyA[k].rgb * 1.5, spot * 0.6);
      } else {
        float h = fbm3(q * 2.6 + fbm3(q * 5.0));
        float m = fbm3(q * 11.0);
        if (kind == 2) {
          surf = h < 0.5 ? uBodyB[k].rgb * (0.7 + 0.5 * h) : uBodyA[k].rgb * (0.55 + 0.9 * m);
          surf = mix(surf, vec3(0.85), smoothstep(0.52, 0.72, fbm3(q * 4.0 + vec3(fbm3(q * 2.0) * 3.0))));
          surf = mix(surf, vec3(0.9), smoothstep(0.82, 0.9, abs(lat) + m * 0.1));
        } else {
          surf = mix(uBodyB[k].rgb, uBodyA[k].rgb, smoothstep(0.35, 0.65, h)) * (0.6 + 0.8 * m);
          float cr = vn3(q * 8.0); surf *= 1.0 - 0.35 * smoothstep(0.08, 0.0, abs(cr - 0.72));
        }
      }
      float nl = dot(nr, ssun);
      float lit = smoothstep(-0.12, 0.45, nl) * max(nl * 0.85 + 0.15, 0.0);
      float fres = pow(1.0 - saturate(dot(nr, -rd)), 3.0);
      body = surf * (lit * 1.25 + 0.006);
      vec3 atm = kind == 2 ? vec3(0.32, 0.55, 1.0) : mix(uBodyA[k].rgb, vec3(1), 0.35);
      body += atm * fres * smoothstep(-0.25, 0.4, nl) * (kind == 0 ? 0.08 : 0.75);
      cover = smoothstep(-edge, edge, disc);
    }
    // ореол атмосферы снаружи диска
    if (kind != 0) {
      float d = sqrt(max(1.0 - b * b, 0.0));
      float halo = smoothstep(r * 1.09, r, d) * (1.0 - cover);
      vec3 atm = kind == 2 ? vec3(0.32, 0.55, 1.0) : mix(uBodyA[k].rgb, vec3(1), 0.35);
      c += atm * halo * halo * 0.45 * veil * saturate(dot(normalize(rd - D * b), ssun) + 0.55);
    }
    c = mix(c, body * veil + c * (1.0 - veil), cover);
    if (ringK > 0.0) {
      float den = dot(rd, axis);
      if (abs(den) > 1e-4) {
        float t = dot(D, axis) / den;
        if (t > 0.0 && (cover < 0.5 || t < tHit)) {
          vec3 p = rd * t - D; float rr = length(p) / r;
          if (rr > 1.28 && rr < 2.35) {
            float bands = vn3(vec3(rr * 24.0, 0.5, 0.5)) * 0.7 + vn3(vec3(rr * 83.0, 1.5, 0.5)) * 0.3;
            float al = smoothstep(1.28, 1.4, rr) * smoothstep(2.35, 2.15, rr) * smoothstep(0.25, 0.6, bands) * ringK;
            float proj = dot(p, ssun); float shadow = (proj < 0.0 && length(p - ssun * proj) < r) ? 0.08 : 1.0;
            vec3 rc = mix(uBodyB[k].rgb, vec3(0.75, 0.68, 0.55), 0.6) * (0.35 + 0.65 * abs(dot(ssun, axis))) * shadow;
            c = mix(c, rc * veil + c * (1.0 - veil), al * 0.85);
          }
        }
      }
    }
  }
  return c;
}
vec3 spaceSky(vec3 rd, bool sunDisk) {
  vec3 c = vec3(0.0012, 0.0016, 0.0032) + galaxyGlow(rd);
  if (sunDisk) c += starField(rd) * uStars.x;
  float sc = dot(rd, uSunDir.xyz), sz = max(uGroundHor.w, 0.006);
  vec3 sl = uSunCol.rgb / PI;
  c += sl * (pow(saturate(sc), 900.0) * 1.4 + pow(saturate(sc), 40.0) * 0.07 + pow(saturate(sc), 6.0) * 0.012);
  c = skyBodies(rd, c, 1.0);
  if (sunDisk) c += sl * smoothstep(cos(sz * 1.2), cos(sz * 0.8), sc) * 60.0;
  return c;
}
// sunDisk: рисовать диск солнца (для фона да, для кубкарты отражений — нет: блик даёт прямой свет)
vec3 skyColor(vec3 rd, bool sunDisk) {
  int mode = int(uSkyTop.w + 0.5); float E = uSkyHor.w;
  if (mode == 2) return uClear.rgb * E;
  if (mode == 3) return spaceSky(rd, sunDisk) * E;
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
  if (rd.y >= -0.02 && sunDisk && uSunCol.w > 0.0) {
    // звёзды видны там, где небо тёмное; тела — сквозь дымку атмосферы
    float dark = saturate(1.0 - luma(sky) * 4.0);
    sky += (starField(rd) + galaxyGlow(rd) * 0.6) * uStars.x * dark;
    float veil = mix(0.38, 0.95, dark) * smoothstep(-0.02, 0.09, rd.y);
    sky = skyBodies(rd, sky, veil);
  }
  return (rd.y >= 0.0 ? sky : ground) * E;
}
