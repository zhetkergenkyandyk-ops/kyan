-- Освещение трасс: время суток под каждую трассу, низкое тёплое солнце, объёмные лучи света в воздухе,
-- облака с тенями, дымка вдали, сочный тонмаппинг.
local L = {}
local S = require("res://scripts/state.lua")

-- elev — высота солнца (рад), col — цвет солнца, e — энергия, turb — мутность неба, cl — облачность,
-- vd — плотность объёмного тумана (лучи), vi — яркость лучей, va — направленность рассеяния, fog — множитель дымки
L.presets = {
  gp     = {elev = 0.62, col = {1.0, 0.86, 0.68}, e = 1.9,  turb = 2.2, cl = 0.34, vd = 0.0022, vi = 1.8, va = 0.62, fog = 0.8, amb = 1.0},
  coast  = {elev = 0.48, col = {1.0, 0.84, 0.64}, e = 1.85, turb = 2.0, cl = 0.28, vd = 0.0020, vi = 1.8, va = 0.62, fog = 0.8, amb = 1.0},
  canyon = {elev = 0.30, col = {1.0, 0.70, 0.46}, e = 2.0,  turb = 3.2, cl = 0.18, vd = 0.0026, vi = 2.0, va = 0.65, fog = 0.9, amb = 0.95, ex = 0.82},
  alpine = {elev = 0.88, col = {1.0, 0.91, 0.80}, e = 1.95, turb = 1.7, cl = 0.40, vd = 0.0024, vi = 1.8, va = 0.62, fog = 0.8, amb = 1.1},
  autumn = {elev = 0.45, col = {1.0, 0.80, 0.56}, e = 1.9,  turb = 2.8, cl = 0.42, vd = 0.0045, vi = 2.4, va = 0.68, fog = 0.8, amb = 1.0},
  frozen = {elev = 0.45, col = {1.0, 0.88, 0.74}, e = 1.7,  turb = 1.6, cl = 0.28, vd = 0.0020, vi = 1.6, va = 0.62, fog = 0.9, amb = 1.1},
  port   = {elev = 0.17, col = {1.0, 0.66, 0.42}, e = 2.1,  turb = 3.4, fill = {0.42, 0.38, 0.42}, sat = 1.2, cl = 0.38, vd = 0.0030, vi = 2.2, va = 0.7,  fog = 0.9, amb = 0.9},
  pines  = {elev = 0.32, col = {1.0, 0.84, 0.64}, e = 1.85, turb = 2.4, cl = 0.38, vd = 0.0040, vi = 2.3, va = 0.68, fog = 0.9, amb = 1.05},
  dunes  = {elev = 0.85, col = {1.0, 0.9, 0.76},  e = 1.65, turb = 2.6, cl = 0.12, vd = 0.0008, vi = 1.0, va = 0.6,  fog = 0.45, amb = 0.85, ex = 0.7},
  lakes  = {elev = 0.22, col = {1.0, 0.76, 0.5},  e = 1.8,  turb = 2.6, cl = 0.3,  vd = 0.0026, vi = 2.0, va = 0.66, fog = 0.85, amb = 1.1, ex = 0.98},
  jungle = {elev = 0.85, col = {1.0, 0.92, 0.76}, e = 2.0,  turb = 2.8, cl = 0.4,  vd = 0.0030, vi = 2.4, va = 0.72, fog = 0.7, amb = 1.1, fill = {0.88, 0.94, 0.80}},
  sf     = {elev = 0.55, col = {1.0, 0.88, 0.72}, e = 1.85, turb = 2.4, cl = 0.3,  vd = 0.0024, vi = 1.8, va = 0.62, fog = 1.1, amb = 1.05},
  miami  = {elev = 0.17, col = {1.0, 0.66, 0.48},  e = 2.1, turb = 3.2, fill = {0.46, 0.38, 0.46}, sat = 1.25, cl = 0.35, vd = 0.0026, vi = 2.2, va = 0.7,  fog = 0.85, amb = 0.95},
  neon   = {night = true, vd = 0.004, vi = 2.0, va = 0.45},
}


function L.apply(track, id, night)
  local env = track:get_node_or_null("Env"); local sun = track:get_node_or_null("Sun")
  if not env or not sun then return end
  local p = L.presets[id] or L.presets.gp
  -- общее: тени, контактные тени, резкость, объёмные лучи
  -- чёткость: без хроматической аберрации, размытие движения — только если включено в настройках, резкость RCAS после TAA
  local stg = S.data.settings
  env.chromatic_aberration = 0; env.film_grain = 0; env.motion_blur = (stg.motion_blur and 0.2 or 0)
  env.contact_shadows = true; env.sharpen = 0.55; env.ssao_enabled = true; env.ssao_intensity = 1.25; env.ssao_radius = 1.1
  env.volumetric_fog_enabled = true; env.volumetric_fog_density = p.vd * 0.5; env.volumetric_fog_intensity = p.vi * 0.7
  env.volumetric_fog_anisotropy = p.va; env.volumetric_fog_length = 140
  env.glow_enabled = true; env.glow_intensity = 0.7
  -- непрямой свет по экрану (отражённый свет от земли и стен)
  env.ssil_enabled = true; env.ssil_intensity = 1.15; env.gi_method = 0
  -- производительность: тяжёлые эффекты — по качеству. «Высокое» (по умолчанию) — без SSIL, тени и лучи покороче;
  -- «Среднее» и «Низкое» — ещё и трава реже, тени ближе
  local q = stg.quality or 2
  if q <= 2 then
    env.ssil_enabled = false; env.volumetric_fog_length = 80
    sun.directional_shadow_max_distance = math.min(sun.directional_shadow_max_distance or 400, q == 2 and 190 or 130)
    if q == 2 then for _, ch in ipairs(track:get_children()) do
      if ch:is_class("Grass3D") then ch.density = ch.density * 0.75; ch.lod_distance = ch.lod_distance * 0.85 end
    end end
  end
  if q <= 1 then
    env.contact_shadows = false; env.clouds_shadows = false
    env.ssr_enabled = false; env.volumetric_fog_enabled = false
    for _, ch in ipairs(track:get_children()) do
      if ch:is_class("Grass3D") then ch.density = ch.density * (q == 0 and 0.35 or 0.6); ch.lod_distance = ch.lod_distance * 0.7 end
    end
  end
  if p.night or night then
    env.tonemap_mode = 4; env.tonemap_exposure = (env.tonemap_exposure or 1) * 1.2
    -- зарево большого города: фиолетовый горизонт и мягкая подсветка, чтобы дорога и стены не проваливались в чёрное
    env.sky_top_color = Color(0.012, 0.014, 0.05, 1); env.sky_horizon_color = Color(0.17, 0.075, 0.2, 1)
    env.ambient_light_source = 2; env.ambient_light_color = Color(0.3, 0.26, 0.44, 1); env.ambient_light_energy = 1.0
    env.adjustment_enabled = true; env.adjustment_saturation = 1.12; env.adjustment_contrast = 1.0
    return
  end
  -- солнце: низкое и тёплое — длинные тени, золотой свет, лучи сквозь листву
  local r = sun.rotation
  sun.rotation = Vector3(-p.elev, r.y, r.z)
  sun.light_color = Color(p.col[1], p.col[2], p.col[3], 1); sun.light_energy = p.e
  sun.shadow_enabled = true
  env.background_mode = 2; env.sky_type = 1; env.turbidity = p.turb
  env.clouds_enabled = true; env.clouds_coverage = p.cl; env.clouds_shadows = (stg.quality or 2) >= 3
  env.ambient_light_source = 0; env.ambient_light_energy = p.amb * 1.1; env.reflected_light_energy = 1.0
  if p.fill then   -- закат: небо даёт только багровый свет, тени уходили в тёмно-красное — ровная холодная подсветка
    env.ambient_light_source = 2; env.ambient_light_color = Color(p.fill[1], p.fill[2], p.fill[3], 1); env.ambient_light_energy = 1.0
  end
  -- воздушная перспектива: тёплая дымка вдали
  env.fog_enabled = true; env.fog_density = (env.fog_density or 0.0003) * p.fog * 0.6; env.fog_sun_scatter = 0.2
  env.fog_light_color = Color(0.78 * p.col[1], 0.74 * p.col[2] + 0.1, 0.66 * p.col[3] + 0.2, 1)
  -- плёночный тонмаппинг AgX (обычный, не «сочный»): естественные цвета без кислотности, контраст — коррекцией
  env.tonemap_mode = 4; env.tonemap_exposure = p.ex or 0.88; env.tonemap_white = 8
  env.adjustment_enabled = true; env.adjustment_saturation = p.sat or 1.06; env.adjustment_contrast = p.fill and 1.03 or 1.11; env.adjustment_brightness = 1.0
  env.vignette = 0.2
end

return L
