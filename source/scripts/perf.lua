-- Автоподстройка под видеокарту: следит за временем кадра в гонке и, если 60 к/с не держатся, по одному убирает самое незаметное,
-- и только в конце трогает чёткость. Запас появился — возвращает обратно. Найденный уровень запоминается для следующей гонки.
local P = {}
local S = require("res://scripts/state.lua")

local BUDGET = 1000 / 60
local env, sun, base, lv, t, n, gs, fs, cs, calm, hold, warm, on, key, maxlv, cpu_done
local tick = 0

-- ступени: что меняется на уровне L (накапливается). Для режимов с лучами главное — масштаб.
local SCALE    = {[0] = 1, 1, 1, 1, 0.87, 0.87, 0.76, 0.67}
local SCALE_RT = {[0] = 1, 0.87, 0.76, 0.67, 0.6}

local function apply()
  local st = S.data.settings; local q = st.quality
  if q >= 4 then
    Engine.render_scale = math.max(st.render_scale * SCALE_RT[lv], 0.5)
    env.clouds_shadows = base.cs and lv < 2; env.volumetric_fog_enabled = base.vf and (lv < 2 or base.foggy)
    Engine.grass_scale = lv >= 3 and 0.75 or 1
    return
  end
  env.contact_shadows = base.ct and lv < 1; env.clouds_shadows = base.cs and lv < 1
  env.volumetric_fog_enabled = base.vf and (lv < 2 or base.foggy); env.ssil_enabled = base.il and lv < 2
  sun.directional_shadow_max_distance = lv < 2 and base.sd or math.min(base.sd, lv < 5 and 120 or 90)
  Engine.grass_scale = lv < 3 and 1 or (lv < 5 and 0.75 or 0.6)
  Engine.lod_scale = S.lod_scale() * (lv < 3 and 1 or 0.8)
  Engine.quality = lv >= 5 and math.min(q, 1) or (lv >= 3 and math.min(q, 2) or q)
  Engine.render_scale = math.max(st.render_scale * SCALE[lv], 0.5)
end

-- вызывать после L.apply и погоды: запоминает исходный вид, от него и отнимает
function P.setup(e, s, foggy)
  env, sun = e, s; on = false
  local st = S.data.settings
  if not env or not sun or st.auto_perf == false then return end
  base = {ct = env.contact_shadows, cs = env.clouds_shadows, vf = env.volumetric_fog_enabled, il = env.ssil_enabled, sd = sun.directional_shadow_max_distance, foggy = foggy}
  maxlv = st.quality >= 4 and #SCALE_RT or #SCALE
  key = "q" .. st.quality .. "_" .. math.floor(st.render_scale * 100)
  st.perf = type(st.perf) == "table" and st.perf or {}
  lv = math.min(math.floor(tonumber(st.perf[key]) or 0), maxlv)
  t, n, gs, fs, cs, calm, hold, warm = 0, 0, 0, 0, 0, 0, 0, 4
  on = true; apply()
end

local function set(l)
  lv = math.max(0, math.min(l, maxlv)); S.data.settings.perf[key] = lv; apply()
  warm = 1.5; calm = 0   -- первые кадры после переключения не считаются
end

function P.update()
  if not on then return end
  local f = Engine.frame_ms; if not f or f <= 0 or f > 400 then return end   -- подгрузка и сворачивание окна — не нагрузка
  local dt = f / 1000
  if warm > 0 then warm = warm - dt; return end
  t = t + dt; n = n + 1; gs = gs + Engine.gpu_ms; fs = fs + f; cs = cs + Engine.cpu_ms
  if t < 1 or n < 8 then return end
  local g, fr, c = gs / n, fs / n, cs / n; t, n, gs, fs, cs = 0, 0, 0, 0, 0
  if g <= 0 then g = fr end   -- нет счётчиков времени видеокарты
  hold = math.max(hold - 1, 0)
  if fr > BUDGET * 1.06 and g > BUDGET * 0.88 then
    if lv < maxlv then if hold > 0 then hold = 1e9 end; set(lv + (g > BUDGET * 1.7 and 2 or 1)) end   -- подняли и снова не тянет — больше в этой гонке не поднимаем
  elseif lv > 0 and g < BUDGET * 0.55 then
    calm = calm + 1
    if calm >= 8 and hold <= 0 then set(lv - 1); hold = 25 end
  else calm = 0 end
end

function P.stop() if on then on = false; Engine.grass_scale = 1; S.apply_settings(); S.save() end end
function P.level() return on and lv or 0 end
return P
