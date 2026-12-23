-- Освещение трасс: у каждой трассы своё время суток и своя палитра. Небо — нарисованное (зенит, горизонт), а не физическое:
-- насыщенная синева днём, персиковые и розовые закаты. Свет тёплый, тени чуть холодные, дымка — цвета горизонта.
local L = {}
local S = require("res://scripts/state.lua")

-- elev — высота солнца (рад), col — цвет солнца, e — энергия
-- top, hor — цвет зенита и горизонта, curve — как быстро горизонт переходит в зенит (больше — шире полоса горизонта), sky — яркость неба
-- cl — облачность, fog — плотность дымки (множитель), fogc — её цвет (нет — цвет горизонта)
-- vd, vi, va — лучи света в воздухе: плотность, яркость, направленность
-- amb — сила света неба в тенях, ex — экспозиция
-- sh, hi — оттенок теней и светов; vib — сочность; con — S-контраст
L.presets = {
  gp     = {elev = 0.66, col = {1.0, 0.93, 0.80}, e = 2.5, top = {0.06, 0.30, 0.78}, hor = {0.62, 0.82, 0.98}, curve = 0.30, sky = 1.15, cl = 0.42, fog = 0.7,
            vd = 0.0018, vi = 1.6, va = 0.62, amb = 1.15, ex = 0.95, sh = {0.96, 0.99, 1.05}, hi = {1.04, 1.01, 0.95}, vib = 0.34, con = 0.24},
  coast  = {elev = 0.52, col = {1.0, 0.90, 0.72}, e = 2.5, top = {0.02, 0.30, 0.76}, hor = {0.55, 0.86, 0.96}, curve = 0.32, sky = 1.15, cl = 0.34, fog = 0.7,
            vd = 0.0018, vi = 1.7, va = 0.62, amb = 1.15, ex = 0.95, sh = {0.94, 1.0, 1.05}, hi = {1.05, 1.01, 0.93}, vib = 0.40, con = 0.24},
  canyon = {elev = 0.34, col = {1.0, 0.74, 0.46}, e = 2.6, top = {0.06, 0.34, 0.72}, hor = {0.98, 0.80, 0.62}, curve = 0.24, sky = 1.05, cl = 0.24, fog = 0.65, fogc = {0.92, 0.74, 0.60},
            vd = 0.0024, vi = 2.0, va = 0.66, amb = 1.6, ex = 0.92, sh = {0.98, 0.97, 1.05}, hi = {1.07, 1.0, 0.90}, vib = 0.32, con = 0.26},
  alpine = {elev = 0.80, col = {1.0, 0.95, 0.86}, e = 2.35, top = {0.03, 0.24, 0.72}, hor = {0.58, 0.80, 0.98}, curve = 0.26, sky = 1.15, cl = 0.46, fog = 0.7, fogc = {0.55, 0.74, 0.95},
            vd = 0.0018, vi = 1.6, va = 0.62, amb = 1.2, ex = 0.92, sh = {0.95, 0.99, 1.06}, hi = {1.03, 1.01, 0.96}, vib = 0.38, con = 0.26},
  autumn = {elev = 0.36, col = {1.0, 0.76, 0.46}, e = 2.5, top = {0.16, 0.38, 0.74}, hor = {1.0, 0.82, 0.60}, curve = 0.40, sky = 1.05, cl = 0.36, fog = 0.75, fogc = {0.98, 0.78, 0.56},
            vd = 0.0030, vi = 2.2, va = 0.70, amb = 1.5, ex = 0.92, sh = {0.96, 0.94, 1.10}, hi = {1.07, 1.0, 0.89}, vib = 0.38, con = 0.24},
  frozen = {elev = 0.42, col = {1.0, 0.86, 0.74}, e = 2.3, top = {0.10, 0.36, 0.80}, hor = {0.88, 0.84, 0.94}, curve = 0.30, sky = 1.2, cl = 0.30, fog = 0.8, fogc = {0.76, 0.84, 0.98},
            vd = 0.0018, vi = 1.6, va = 0.62, amb = 1.2, ex = 0.95, sh = {0.93, 0.98, 1.09}, hi = {1.04, 0.99, 0.98}, vib = 0.28, con = 0.2},
  port   = {elev = 0.20, col = {1.0, 0.64, 0.36}, e = 2.7, top = {0.14, 0.28, 0.64}, hor = {1.0, 0.66, 0.48}, curve = 0.36, sky = 1.05, cl = 0.40, fog = 0.8, fogc = {0.96, 0.66, 0.54},
            vd = 0.0028, vi = 2.1, va = 0.70, amb = 1.6, ex = 1.0, sh = {0.96, 0.97, 1.08}, hi = {1.08, 0.99, 0.88}, vib = 0.34, con = 0.22},
  pines  = {elev = 0.40, col = {1.0, 0.86, 0.60}, e = 2.7, top = {0.08, 0.34, 0.70}, hor = {0.82, 0.92, 0.92}, curve = 0.36, sky = 1.1, cl = 0.34, fog = 0.8, fogc = {0.74, 0.86, 0.84},
            vd = 0.0030, vi = 2.2, va = 0.70, amb = 1.65, ex = 1.05, sh = {0.96, 1.0, 1.04}, hi = {1.06, 1.02, 0.90}, vib = 0.36, con = 0.24},
  dunes  = {elev = 0.62, col = {1.0, 0.88, 0.66}, e = 2.2, top = {0.02, 0.34, 0.74}, hor = {0.74, 0.90, 0.96}, curve = 0.32, sky = 1.2, cl = 0.14, fog = 0.35, fogc = {0.90, 0.86, 0.78},
            vd = 0.0008, vi = 1.0, va = 0.60, amb = 1.1, ex = 0.9, sh = {0.96, 0.98, 1.06}, hi = {1.05, 1.0, 0.92}, vib = 0.34, con = 0.26},
  lakes  = {elev = 0.26, col = {1.0, 0.74, 0.46}, e = 2.6, top = {0.14, 0.30, 0.68}, hor = {1.0, 0.76, 0.62}, curve = 0.46, sky = 1.05, cl = 0.36, fog = 0.75, fogc = {0.96, 0.72, 0.64},
            vd = 0.0024, vi = 2.0, va = 0.68, amb = 1.9, ex = 1.06, sh = {0.92, 0.95, 1.14}, hi = {1.07, 1.0, 0.90}, vib = 0.38, con = 0.22},
  jungle = {elev = 0.95, col = {1.0, 0.94, 0.70}, e = 2.6, top = {0.06, 0.38, 0.70}, hor = {0.70, 0.92, 0.84}, curve = 0.34, sky = 1.3, cl = 0.34, fog = 0.6, fogc = {0.56, 0.82, 0.70},
            vd = 0.0022, vi = 2.4, va = 0.72, amb = 1.9, ex = 1.25, sh = {0.92, 1.03, 1.02}, hi = {1.05, 1.03, 0.88}, vib = 0.42, con = 0.24},
  sf     = {elev = 0.56, col = {1.0, 0.90, 0.76}, e = 2.2, top = {0.05, 0.32, 0.76}, hor = {0.78, 0.86, 0.96}, curve = 0.34, sky = 1.15, cl = 0.38, fog = 0.9, fogc = {0.72, 0.82, 0.94},
            vd = 0.0020, vi = 1.7, va = 0.62, amb = 1.1, ex = 0.90, sh = {0.96, 0.99, 1.06}, hi = {1.05, 1.0, 0.94}, vib = 0.38, con = 0.26},
  miami  = {elev = 0.20, col = {1.0, 0.60, 0.44}, e = 2.6, top = {0.12, 0.30, 0.70}, hor = {1.0, 0.64, 0.58}, curve = 0.36, sky = 1.1, cl = 0.42, fog = 0.75, fogc = {0.98, 0.64, 0.62},
            vd = 0.0024, vi = 2.0, va = 0.70, amb = 2.1, ex = 1.1, sh = {1.0, 0.98, 1.04}, hi = {1.07, 0.98, 0.92}, vib = 0.26, con = 0.22},
  neon   = {night = true, vd = 0.004, vi = 2.0, va = 0.45},
}

local function C(c, k) k = k or 1; return Color(math.min(c[1] * k, 4), math.min(c[2] * k, 4), math.min(c[3] * k, 4), 1) end

function L.apply(track, id, night)
  local env = track:get_node_or_null("Env"); local sun = track:get_node_or_null("Sun")
  if not env or not sun then return end
  local p = L.presets[id] or L.presets.gp
  -- общее: тени, контактные тени, резкость, объёмные лучи
  -- чёткость: без хроматической аберрации, размытие движения — только если включено в настройках, резкость RCAS после TAA
  local stg = S.data.settings
  env.chromatic_aberration = 0; env.film_grain = 0; env.motion_blur = (stg.motion_blur and 0.2 or 0)
  env.contact_shadows = true; env.sharpen = 0.5; env.ssao_enabled = true; env.ssao_intensity = 1.25; env.ssao_radius = 1.1
  env.volumetric_fog_enabled = true; env.volumetric_fog_density = p.vd * 0.5; env.volumetric_fog_intensity = p.vi * 0.7
  env.volumetric_fog_anisotropy = p.va; env.volumetric_fog_length = 140
  env.glow_enabled = true; env.glow_intensity = 1.1
  -- непрямой свет по экрану (отражённый свет от земли и стен)
  env.ssil_enabled = true; env.ssil_intensity = 1.15; env.gi_method = 0
  -- производительность: тяжёлые эффекты — по качеству. «Высокое» (по умолчанию) — без SSIL, тени и лучи покороче;
  -- «Среднее» и «Низкое» — ещё и трава реже, тени ближе
  local q = stg.quality or 2
  if q <= 2 then
    env.ssil_enabled = false; env.volumetric_fog_length = 80
    sun.directional_shadow_max_distance = math.min(sun.directional_shadow_max_distance or 400, q == 2 and 170 or 120)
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
  -- «гоночный» тонмаппинг: глубокие тени, чистые цвета, мягкие света
  env.tonemap_mode = 7; env.vignette = 0.25
  env.adjustment_enabled = true; env.adjustment_contrast = 1.0; env.adjustment_brightness = 1.0; env.adjustment_saturation = 1.0
  if p.night or night then
    env.tonemap_exposure = (env.tonemap_exposure or 1) * 1.25
    -- зарево большого города: пурпурный горизонт и синяя подсветка, чтобы дорога и стены не проваливались в чёрное
    env.sky_top_color = Color(0.02, 0.025, 0.12, 1); env.sky_horizon_color = Color(0.34, 0.12, 0.42, 1); env.sky_curve = 0.4
    env.ambient_light_source = 2; env.ambient_light_color = Color(0.40, 0.38, 0.62, 1); env.ambient_light_energy = 2.2
    env.glow_intensity = 1.8
    env.grade_shadows = Color(0.97, 0.95, 1.10, 1); env.grade_highlights = Color(1.03, 0.99, 1.0, 1); env.grade_vibrance = 0.42; env.grade_contrast = 0.14
    return
  end
  -- солнце: тёплый свет, длинные тени
  local r = sun.rotation
  sun.rotation = Vector3(-p.elev, r.y, r.z)
  sun.light_color = C(p.col); sun.light_energy = p.e
  sun.shadow_enabled = true
  -- небо: свой цвет зенита и горизонта; земля внизу — тёплая, чтобы отражения и тени снизу не чернели
  env.background_mode = 2; env.sky_type = 0; env.background_energy = p.sky
  env.sky_top_color = C(p.top); env.sky_horizon_color = C(p.hor); env.sky_curve = p.curve
  env.ground_horizon_color = C(p.hor, 0.72); env.ground_bottom_color = Color(0.34, 0.31, 0.28, 1)
  env.clouds_enabled = true; env.clouds_coverage = p.cl; env.clouds_density = 1.0; env.clouds_shadows = q >= 3
  env.ambient_light_source = 0; env.ambient_light_energy = p.amb; env.reflected_light_energy = 1.0
  -- воздушная перспектива: даль уходит в цвет горизонта
  env.fog_enabled = true; env.fog_density = (env.fog_density or 0.0003) * p.fog * 0.6; env.fog_sun_scatter = 0.16
  env.fog_light_color = C(p.fogc or p.hor)
  env.tonemap_exposure = p.ex
  -- с лучами свет неба доходит честно, и в тени (лес, узкие улицы) он слабее, чем у приближения: возвращаем светлоту
  if q >= 4 then env.ambient_light_energy = p.amb * (id == "jungle" and 2.4 or 1.7); env.tonemap_exposure = p.ex * (id == "jungle" and 1.2 or 1.06) end
  env.grade_shadows = C(p.sh); env.grade_highlights = C(p.hi); env.grade_vibrance = p.vib; env.grade_contrast = p.con
end

return L
