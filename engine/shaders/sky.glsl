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
// шум с числом октав по размеру пикселя на поверхности: вблизи — мелкие подробности, вдали без мерцания
float fbmLod(vec3 p, float fw, int maxOct) {
  float a = 0.5, s = 0.0, f = 1.0;
  for (int i = 0; i < maxOct; i++) { float k = 1.0 - smoothstep(0.25, 0.8, fw * f); if (k <= 0.0) { s += a; break; } s += a * mix(0.5, vn3(p), k); p = p * 2.03 + vec3(11.7, 3.1, 7.3); f *= 2.03; a *= 0.52; }
  return s;
}
// кратеры: чаша с приподнятым валом в случайных клетках (8 ближайших)
float craterField(vec3 p) {
  vec3 i = floor(p - 0.5); float h = 0.0;
  for (int k = 0; k < 8; k++) {
    vec3 c = i + vec3(float(k & 1), float((k >> 1) & 1), float((k >> 2) & 1));
    float rnd = hash13(c + 17.0); if (rnd < 0.45) continue;
    vec3 o = c + 0.5 + (vec3(hash13(c + 3.1), hash13(c + 7.7), hash13(c + 13.3)) - 0.5) * 0.7;
    float R = 0.16 + 0.3 * fract(rnd * 7.31), d = length(p - o) / R;
    if (d < 1.6) h += (d < 1.0 ? (d * d - 1.0) * 0.8 : 0.0) * R + exp(-(d - 1.0) * (d - 1.0) * 18.0) * 0.28 * R;
  }
  return h;
}
float rockyHeight(vec3 q, float fw) { return fbmLod(q * 2.4, fw * 2.4, 8) * 0.55 + craterField(q * 3.1) * 0.42 + craterField(q * 9.3 + 5.0) * 0.16 * (1.0 - smoothstep(0.02, 0.06, fw)); }
float landHeight(vec3 q, float fw) {
  vec3 w = vec3(fbmLod(q * 1.7, fw * 1.7, 4), fbmLod(q * 1.7 + 5.2, fw * 1.7, 4), fbmLod(q * 1.7 + 9.7, fw * 1.7, 4)) - 0.5;
  return fbmLod(q * 1.9 + w * 2.6, fw * 1.9, 9);
}
// планеты: луч — сфера на единичном расстоянии; c — то, что за телом
vec3 skyBodies(vec3 rd, vec3 c, float veil) {
  int n = int(uStars.z + 0.5);
  for (int k = 0; k < n; k++) {
    vec3 D = uBody[k].xyz; float r = sin(clamp(uBody[k].w, 0.0, 1.5)); float b = dot(rd, D);
    if (b < 0.0) continue;
    if (int(uBodyA[k].w + 0.5) == 3) {   // второе солнце: раскалённый диск с короной
      float d = length(cross(rd, D)), px = fwidth(d) + 1e-6;
      float disk = 1.0 - smoothstep(r - px, r + px, d), out_ = max(d - r, 0.0) / max(r, 0.004);
      c += uBodyA[k].rgb * (exp(-out_ * 1.3) * 0.55 + exp(-out_ * 0.22) * 0.05) * (1.0 - disk);
      c = mix(c, uBodyA[k].rgb * uBodyB[k].w * (0.7 + 0.3 * sqrt(saturate(1.0 - d * d / (r * r)))), disk);
      continue;
    }
    float ringK = uBodyB[k].w;
    vec3 T = normalize(cross(D, abs(D.y) > 0.95 ? vec3(1, 0, 0) : vec3(0, 1, 0))), U = cross(T, D);
    vec3 axis = normalize(U * 0.93 + T * 0.28 - D * 0.22);
    float disc = b * b - (1.0 - r * r);
    float tHit = 1e9; vec3 body = vec3(0); float cover = 0.0;
    vec3 ssun = normalize(uBodyL[k].w > 0.5 ? uBodyL[k].xyz : uSunDir.xyz);
    int kind = int(uBodyA[k].w + 0.5);
    float edge = fwidth(b * b - (1.0 - r * r)) + 1e-7;
    if (disc > -edge) {
      tHit = b - sqrt(max(disc, 0.0));
      vec3 nr = normalize(rd * tHit - D);
      vec3 q = vec3(dot(nr, T), dot(nr, axis), dot(nr, cross(T, axis))) + float(k) * 7.13 + uStars.y * 0.11;
      float lat = dot(nr, axis);
      vec3 surf; vec3 nl3 = nr; float spec = 0.0, cloud = 0.0, cloudShade = 1.0;
      float fw = max(length(fwidth(nr)), 1e-4);
      vec3 Tq = vec3(dot(ssun, T), dot(ssun, axis), dot(ssun, cross(T, axis)));   // солнце в осях поверхности
      if (kind == 1) {
        float w = fbm3(q * 3.0) * 1.6 + fbmLod(q * 9.0, fw * 9.0, 6) * 0.45;
        float s = sin(lat * 17.0 + w * 3.4) * 0.5 + 0.5;
        float s2 = sin(lat * 53.0 + w * 9.0) * 0.5 + 0.5;
        surf = mix(uBodyA[k].rgb, uBodyB[k].rgb, s) * (0.78 + 0.34 * fbmLod(vec3(lat * 9.0 + w, lat * 23.0, w), fw * 23.0, 5)) * (0.9 + 0.2 * s2);
        float spot = smoothstep(0.82, 0.93, fbm3(q * 2.3 + 40.0)); surf = mix(surf, uBodyA[k].rgb * 1.5, spot * 0.6);
      } else {
        // рельеф: нормаль по разности высот в двух касательных направлениях
        vec3 t1 = normalize(cross(nr, abs(nr.y) > 0.9 ? vec3(1, 0, 0) : vec3(0, 1, 0))), t2 = cross(nr, t1);
        vec3 q1 = vec3(dot(t1, T), dot(t1, axis), dot(t1, cross(T, axis))), q2 = vec3(dot(t2, T), dot(t2, axis), dot(t2, cross(T, axis)));
        float e = max(fw, 0.003);
        if (kind == 2) {
          float h = landHeight(q, fw), sea = 0.505;
          float land = smoothstep(sea - 0.004, sea + 0.004, h);
          float hill = max(h - sea, 0.0);
          if (land > 0.0) nl3 = normalize(nr - (t1 * (max(landHeight(q + q1 * e, fw) - sea, 0.0) - hill) + t2 * (max(landHeight(q + q2 * e, fw) - sea, 0.0) - hill)) / e * 0.22 * land);
          float detail = fbmLod(q * 14.0, fw * 14.0, 6), dry = smoothstep(0.42, 0.62, fbmLod(q * 3.3 + 21.0, fw * 3.3, 5));
          vec3 green = uBodyA[k].rgb * (0.45 + 0.8 * detail);
          vec3 sand = vec3(0.42, 0.30, 0.16) * (0.7 + 0.6 * detail), rock = vec3(0.20, 0.16, 0.13) * (0.6 + 0.8 * detail);
          vec3 ground = mix(green, sand, dry * smoothstep(0.55, 0.15, abs(lat)));
          ground = mix(ground, rock, smoothstep(0.05, 0.12, hill + (detail - 0.5) * 0.05));
          ground = mix(ground, vec3(0.82, 0.84, 0.88), max(smoothstep(0.125, 0.16, hill + (detail - 0.5) * 0.06), smoothstep(0.78, 0.86, abs(lat) + (detail - 0.5) * 0.22)));
          float depth = max(sea - h, 0.0);
          vec3 ocean = mix(uBodyB[k].rgb * 2.0 + vec3(0.0, 0.07, 0.06), uBodyB[k].rgb * 0.55, smoothstep(0.0, 0.07, depth));
          ocean = mix(ocean, vec3(0.75, 0.80, 0.86), smoothstep(0.86, 0.9, abs(lat) + (detail - 0.5) * 0.25));
          surf = mix(ocean, ground, land);
          vec3 H = normalize(ssun - rd); spec = (1.0 - land) * pow(max(dot(nr, H), 0.0), 90.0) * 0.9;
          // облака: закручены вдоль широт, отбрасывают тень
          vec3 cq = q * vec3(1.0, 2.1, 1.0) + vec3(fbm3(q * 2.2) * 1.9, fbm3(q * 3.1 + 4.0) * 0.7, 0.0);
          cloud = smoothstep(0.55, 0.80, fbmLod(cq * 2.7, fw * 4.0, 8) + 0.10 * sin(lat * 11.0 + 1.3));
          cloudShade = 1.0 - 0.55 * smoothstep(0.55, 0.80, fbmLod((cq + Tq * 0.022) * 2.7, fw * 4.0, 7) + 0.10 * sin(lat * 11.0 + 1.3));
        } else {
          float h = rockyHeight(q, fw);
          nl3 = normalize(nr - (t1 * (rockyHeight(q + q1 * e, fw) - h) + t2 * (rockyHeight(q + q2 * e, fw) - h)) / e * 0.16);
          float m = fbmLod(q * 13.0, fw * 13.0, 6), seas = smoothstep(0.42, 0.62, fbmLod(q * 1.6 + 8.0, fw * 1.6, 6));
          surf = mix(uBodyB[k].rgb, uBodyA[k].rgb, smoothstep(0.3, 0.7, fbmLod(q * 4.0, fw * 4.0, 6))) * (0.55 + 0.9 * m) * (1.0 - 0.4 * seas);
        }
      }
      float nl = dot(nr, ssun), nlb = dot(nl3, ssun);
      float lit = smoothstep(-0.10, 0.12, nl) * max(nlb * 0.95 + 0.05, 0.0);
      float fres = pow(1.0 - saturate(dot(nr, -rd)), 3.0);
      body = surf * (lit * 1.45 * cloudShade + 0.004) + vec3(1.0, 0.92, 0.8) * spec * lit * cloudShade;
      body = mix(body, vec3(0.95, 0.96, 1.0) * (smoothstep(-0.14, 0.5, nl) * max(nl * 0.9 + 0.1, 0.0) * 1.35 + 0.004), cloud * 0.93);
      vec3 atm = kind == 2 ? vec3(0.32, 0.55, 1.0) : mix(uBodyA[k].rgb, vec3(1), 0.35);
      if (kind == 2) {   // дымка атмосферы: голубая к краю, рыжая на границе дня и ночи
        float haze = 0.03 + 0.62 * pow(1.0 - saturate(dot(nr, -rd)), 2.2);
        body = mix(body, atm * smoothstep(-0.15, 0.5, nl) * 0.62, haze * smoothstep(-0.2, 0.25, nl));
        body += vec3(1.0, 0.38, 0.12) * exp(-nl * nl * 55.0) * (0.02 + fres * 0.35);
      } else body += atm * fres * smoothstep(-0.25, 0.4, nl) * (kind == 0 ? 0.04 : 0.6);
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
// кольцо своей планеты: наблюдатель на шаре радиуса 1, кольцо в плоскости через его центр — дуга через всё небо
vec3 skyRing(vec3 rd, vec3 c, float dark) {
  if (uRingN.w <= 0.0) return c;
  vec3 n = uRingN.xyz, o = vec3(0, 1, 0);
  float den = dot(rd, n); if (abs(den) < 1e-4) return c;
  float t = -dot(o, n) / den; if (t <= 0.0) return c;
  vec3 p = o + rd * t; float rr = length(p);
  if (rr < 1.45 || rr > 2.6) return c;
  float fr = max(fwidth(rr), 1e-4);   // узкие полосы вблизи горизонта сглаживаются по размеру пикселя
  float bands = mix(vn3(vec3(rr * 34.0, 0.5, 0.5)), 0.5, smoothstep(0.012, 0.03, fr)) * 0.6 + mix(vn3(vec3(rr * 120.0, 1.5, 0.5)), 0.5, smoothstep(0.003, 0.008, fr)) * 0.4;
  float al = smoothstep(1.55, 1.63, rr) * smoothstep(2.45, 2.36, rr) * (0.12 + 0.88 * smoothstep(0.34, 0.68, bands)) * uRingN.w;
  al *= 1.0 - 0.95 * smoothstep(0.035, 0.015, abs(rr - 2.06));   // щель между кольцами
  vec3 s = normalize(uSunDir.xyz);
  float proj = dot(p, s); float shadow = (proj < 0.0 && length(p - s * proj) < 1.0) ? 0.04 : 1.0;   // тень планеты ночью
  vec3 col = uRingC.rgb * (0.25 + 0.75 * sqrt(abs(dot(s, n)))) * shadow * mix(0.9, 1.1, bands);
  al *= smoothstep(-0.02, 0.12, rd.y);
  return mix(c, col + c * 0.35, al * mix(0.45, 0.9, dark));
}
vec3 skyAurora(vec3 rd, float dark) {
  float k = uRingC.w * dark * smoothstep(0.08, -0.14, uSunDir.y);   // только в сумерках и ночью
  if (k <= 0.0 || rd.y < 0.02) return vec3(0);
  float t = uCamPos.w; vec2 h = normalize(rd.xz + vec2(1e-6, 0.0));   // по кругу горизонта, без шва
  vec3 a = vec3(0);
  for (int i = 0; i < 3; i++) {
    float fi = float(i);
    float warp = vn3(vec3(h * 2.3 + fi * 4.0, t * 0.035)) - 0.5;
    float base = 0.13 + 0.13 * fi + 0.16 * warp + 0.04 * sin(atan(h.y, h.x) * 5.0 + t * 0.08 + fi * 2.0);
    float d = rd.y - base;
    float shape = d < 0.0 ? exp(-d * d * 4200.0) : exp(-d * (11.0 - 2.0 * fi)) * (0.35 + 0.65 * exp(-d * d * 900.0));   // резкий нижний край, вверх тает
    vec2 w = h + 0.04 * vec2(vn3(vec3(h * 9.0, t * 0.1 + fi)), 0.0);
    float r1 = vn3(vec3(w * 46.0 + fi * 13.0, t * 0.22)), r2 = vn3(vec3(w * 140.0 + fi * 29.0, t * 0.4));
    float rays = 0.18 + 1.5 * r1 * r1 + 0.5 * r2 * r2;
    float gap = smoothstep(0.30, 0.66, vn3(vec3(h * 1.6 + fi * 11.0, t * 0.02)));
    a += mix(uAurora.rgb, uAurora.bgr, smoothstep(0.01, 0.2, d)) * shape * rays * gap * (1.0 - 0.25 * fi);
  }
  return a * k * 0.34 * smoothstep(0.02, 0.1, rd.y);
}
vec3 spaceSky(vec3 rd, bool sunDisk) {
  vec3 c = vec3(0.0012, 0.0016, 0.0032) + galaxyGlow(rd);
  if (sunDisk) c += starField(rd) * uStars.x;
  float sc = dot(rd, uSunDir.xyz), sz = max(uGroundHor.w, 0.006);
  vec3 sl = uSunCol.rgb / PI;
  c += sl * (pow(saturate(sc), 900.0) * 1.4 + pow(saturate(sc), 40.0) * 0.07 + pow(saturate(sc), 6.0) * 0.012);
  if (sunDisk) c += sl * smoothstep(cos(sz * 1.2), cos(sz * 0.8), sc) * 60.0;
  return skyBodies(rd, c, 1.0);   // тела заслоняют солнце: бывают затмения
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
  if (rd.y >= -0.02 && sunDisk) {
    // звёзды видны там, где небо тёмное; тела — сквозь дымку атмосферы
    float dark = saturate(1.0 - luma(sky) * 4.0);
    sky += (starField(rd) + galaxyGlow(rd) * 0.6) * uStars.x * dark;
    float veil = mix(0.38, 0.95, dark) * smoothstep(-0.02, 0.09, rd.y);
    sky = skyBodies(rd, sky, veil);
    sky = skyRing(rd, sky, dark);
    sky += skyAurora(rd, dark);
  }
  return (rd.y >= 0.0 ? sky : ground) * E;
}
