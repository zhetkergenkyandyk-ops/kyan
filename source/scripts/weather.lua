-- Погода и природные явления: тёплый свет, облака, дождь, гроза с молниями и громом, туман, снегопад, ветер,
-- мокрый асфальт и лужи (движок: WorldEnvironment.wetness / puddles), брызги из-под колёс.
local W = {}
W.ids = {"clear", "cloudy", "rain", "storm", "fog", "snow", "random"}
W.names = {clear = "Ясно", cloudy = "Облачно", rain = "Дождь", storm = "Гроза", fog = "Туман", snow = "Снегопад", random = "Случайно"}
W.grip = {clear = 1.0, cloudy = 1.0, rain = 0.86, storm = 0.8, fog = 0.97, snow = 0.78}

function W.index(id) for i, v in ipairs(W.ids) do if v == id then return i end end return 1 end
function W.resolve(id, track)
  if id ~= "random" and id then return id end
  local pool = {"clear", "clear", "cloudy", "rain", "storm", "fog"}
  if track == "frozen" or track == "alpine" then pool[#pool + 1] = "snow"; pool[#pool + 1] = "snow" end
  if track == "canyon" then pool = {"clear", "clear", "cloudy", "storm", "fog"} end
  return pool[math.random(1, #pool)]
end

local st = {}   -- текущее состояние

local function mulc(c, r, g, b, k) k = k or 1; return Color(c.r * r * k, c.g * g * k, c.b * b * k, c.a) end
local function lerpc(a, b, t) return Color(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, 1) end

local function particles(parent, props)
  local p = GPUParticles3D.new()
  for k, v in pairs(props) do p[k] = v end
  parent:add_child(p); return p
end
local function sound(parent, file, vol)
  local a = AudioStreamPlayer.new(); a.stream = file; a.loop = true; a.volume_db = vol; a.autoplay = false
  parent:add_child(a); a:play(); return a
end

-- root — узел гонки, track — сцена трассы (Env, Sun), kind — вид погоды, night — ночная трасса
function W.setup(root, track, kind, night, sfx_db)
  st = {kind = kind, night = night, t = 0, flash = 0, next_strike = 6 + math.random() * 6, thunder_at = -1, root = root}
  local env = track:get_node_or_null("Env"); local sun = track:get_node_or_null("Sun")
  st.env, st.sun = env, sun
  if not env or not sun then return end
  sfx_db = sfx_db or -6
  st.sun_e = sun.light_energy
  local fogd = env.fog_density
  env.wetness = 0; env.puddles = 0
  if kind == "cloudy" then
    env.clouds_enabled = true; env.clouds_coverage = 0.78; env.clouds_density = 0.8
    if not night then sun.light_energy = st.sun_e * 0.6 end
    env.fog_density = fogd * 1.5; env.ambient_light_energy = env.ambient_light_energy * 1.25
  elseif kind == "rain" or kind == "storm" then
    local storm = kind == "storm"
    env.clouds_enabled = true; env.clouds_coverage = storm and 1.0 or 0.92; env.clouds_density = storm and 1.4 or 1.0
    if not night then
      sun.light_energy = st.sun_e * (storm and 0.3 or 0.45); sun.light_color = Color(0.9, 0.9, 0.95, 1)
      -- за тучами закатное солнце не видно: поднимаем его, иначе небо, облака и дымка красятся в рыжий
      local r = sun.rotation; if r.x > -0.75 then sun.rotation = Vector3(-0.75, r.y, r.z) end
      env.background_mode = 2; env.sky_type = 0
      local k = storm and 0.85 or 1.1
      env.sky_top_color = Color(0.20 * k, 0.31 * k, 0.46 * k, 1); env.sky_horizon_color = Color(0.56 * k, 0.68 * k, 0.78 * k, 1); env.sky_curve = 0.35
      env.ground_horizon_color = Color(0.3 * k, 0.3 * k, 0.31 * k, 1); env.ground_bottom_color = Color(0.1, 0.1, 0.1, 1)
      env.fog_light_color = Color(0.46 * k, 0.59 * k, 0.70 * k, 1)
      env.ambient_light_source = 2; env.ambient_light_color = Color(0.46 * k, 0.52 * k, 0.60 * k, 1)
      -- под тучами свет только рассеянный: сильнее окружение, цвет — холодный синий, иначе тёмный мокрый асфальт уходит в чёрное
      env.ambient_light_energy = storm and 2.4 or 2.1
      env.tonemap_exposure = 1.15
      env.grade_shadows = Color(0.93, 0.99, 1.08, 1); env.grade_highlights = Color(0.99, 1.0, 1.03, 1); env.grade_vibrance = 0.4; env.grade_contrast = 0.16
      env.ssao_intensity = 1.3
    end
    env.fog_enabled = true; env.fog_density = math.max(fogd * 5, storm and 0.0028 or 0.0018); env.fog_sun_scatter = 0.1
    env.wetness = storm and 1.0 or 0.85; env.puddles = storm and 0.85 or 0.6
    env.wind_strength = storm and 3.0 or 1.8; env.wind_speed = storm and 3.0 or 2.0
    env.ssr_enabled = true
    local slant = storm and 4.5 or 1.5
    st.rain = particles(root, {amount = storm and 42000 or 28000, lifetime = 1.1, randomness = 0.1, emission_shape = 2, emission_box = Vector3(70, 16, 70),
      direction = Vector3(0, -1, 0), spread = 0.03, initial_velocity_min = 13, initial_velocity_max = 16, gravity = Vector3(slant, -9.8, slant * 0.4),
      draw_mode = 1, stretch = 0.055, scale_start = 0.022, scale_end = 0.022, size_randomness = 0.3, color_start = Color(0.72, 0.78, 0.86, 0.42),
      color_end = Color(0.72, 0.78, 0.86, 0.35), emission_energy = night and 0.35 or 0.0, lit = true, softness = 0.05})
    st.rain_snd = sound(root, "res://audio/rain.wav", sfx_db + (storm and 2 or -2))
    if storm then
      st.wind_snd = sound(root, "res://audio/wind.wav", sfx_db - 6)
      st.storm = true
      st.thunder = {}
      for i = 1, 2 do local a = AudioStreamPlayer.new(); a.stream = "res://audio/thunder" .. i .. ".wav"; a.volume_db = sfx_db + 4; root:add_child(a); st.thunder[i] = a end
      st.base_amb = env.ambient_light_energy; st.base_top = env.sky_top_color; st.base_hor = env.sky_horizon_color; st.base_sun = sun.light_energy; st.base_sunc = sun.light_color
    end
  elseif kind == "fog" then
    env.fog_enabled = true; env.fog_density = math.max(fogd * 8, 0.0042); env.fog_sun_scatter = 0.6
    env.volumetric_fog_enabled = true; env.volumetric_fog_density = 0.03; env.volumetric_fog_length = 64; env.volumetric_fog_intensity = 1.3
    if not night then sun.light_energy = st.sun_e * 0.55; env.fog_light_color = Color(0.86, 0.76, 0.66, 1) end
    env.wetness = 0.25; env.puddles = 0.0
  elseif kind == "snow" then
    env.clouds_enabled = true; env.clouds_coverage = 0.88; env.clouds_density = 0.9
    if not night then sun.light_energy = st.sun_e * 0.6; env.ambient_light_energy = env.ambient_light_energy * 1.4; env.tonemap_exposure = env.tonemap_exposure * 1.12; env.fog_light_color = Color(0.74, 0.84, 0.96, 1) end
    env.fog_enabled = true; env.fog_density = math.max(fogd * 4, 0.0018)
    env.wind_strength = 2.0
    st.snow = particles(root, {amount = 40000, lifetime = 8, randomness = 0.2, emission_shape = 2, emission_box = Vector3(60, 16, 60), direction = Vector3(0, -1, 0),
      spread = 0.4, initial_velocity_min = 0.8, initial_velocity_max = 1.6, gravity = Vector3(0.6, -1.4, 0.2), turbulence = 1.4, turbulence_size = 3,
      draw_mode = 1, scale_start = 0.13, scale_end = 0.11, size_randomness = 0.5, color_start = Color(1, 1, 1, 1), color_end = Color(1, 1, 1, 0.85),
      emission_energy = 0.45, lit = true})
    st.wind_snd = sound(root, "res://audio/wind.wav", sfx_db - 4)
  end
  st.wet = env.wetness
end

-- брызги из-под колёс на мокрой дороге
function W.add_spray(car, length)
  if not st.wet or st.wet < 0.5 then return end
  local p = GPUParticles3D.new()
  p.position = Vector3(0, 0.25, length / 2 + 0.2); p.emitting = false; p.amount = 1100; p.lifetime = 0.5; p.emission_shape = 2; p.emission_box = Vector3(1.6, 0.2, 0.3)
  p.direction = Vector3(0, 0.35, 1); p.spread = 0.45; p.initial_velocity_min = 3; p.initial_velocity_max = 7; p.gravity = Vector3(0, -6, 0); p.damping = 1.5
  p.draw_mode = 1; p.stretch = 0.03; p.scale_start = 0.012; p.scale_end = 0.02; p.size_randomness = 0.6; p.color_start = Color(0.8, 0.86, 0.94, 0.3); p.color_end = Color(0.8, 0.86, 0.94, 0); p.emission_energy = 0.15; p.lit = true
  car:add_child(p); st.sprays = st.sprays or {}; st.sprays[#st.sprays + 1] = {car = car, p = p}
end

-- cam_pos — где камера, vel — скорость машины игрока (чтобы дождь шёл впереди)
function W.update(dt, cam_pos, vel)
  st.t = st.t + dt
  local lead = vel and vel * 0.9 or Vector3(0, 0, 0)
  if st.rain then st.rain.global_position = cam_pos + lead + Vector3(0, 9, 0) end
  if st.snow then st.snow.global_position = cam_pos + lead * 1.5 + Vector3(0, 8, 0) end
  if st.sprays then
    for _, s in ipairs(st.sprays) do
      if is_instance_valid(s.car) then local sp = s.car.linear_velocity:length(); s.p.emitting = sp > 9; s.p.initial_velocity_max = 3 + sp * 0.12 end
    end
  end
  -- гроза: вспышки молний и гром с задержкой (звук идёт медленнее света)
  if st.storm then
    st.next_strike = st.next_strike - dt
    if st.next_strike <= 0 then
      st.flash = 1; st.flash_t = 0; st.next_strike = 7 + math.random() * 14
      st.thunder_at = st.t + 0.4 + math.random() * 2.2
    end
    if st.flash > 0 then
      st.flash_t = st.flash_t + dt
      local f = st.flash_t
      -- 2–3 мерцания за 0.5 с
      local e = (f < 0.08 and 1 or 0) + (f > 0.16 and f < 0.22 and 0.7 or 0) + (f > 0.3 and f < 0.42 and 0.9 * (1 - (f - 0.3) / 0.12) or 0)
      st.sun.light_energy = st.base_sun + e * 5; st.sun.light_color = lerpc(st.base_sunc, Color(0.8, 0.86, 1.0, 1), e)
      st.env.ambient_light_energy = st.base_amb + e * 3
      if not st.night then st.env.sky_top_color = lerpc(st.base_top, Color(0.7, 0.72, 0.85, 1), e); st.env.sky_horizon_color = lerpc(st.base_hor, Color(0.8, 0.82, 0.9, 1), e) end
      if f > 0.5 then st.flash = 0; st.sun.light_energy = st.base_sun; st.sun.light_color = st.base_sunc; st.env.ambient_light_energy = st.base_amb
        if not st.night then st.env.sky_top_color = st.base_top; st.env.sky_horizon_color = st.base_hor end end
    end
    if st.thunder_at > 0 and st.t >= st.thunder_at then st.thunder_at = -1; st.thunder[math.random(1, 2)]:play() end
  end
end

function W.set_paused(p)
  for _, s in ipairs({st.rain_snd, st.wind_snd}) do if s then if p then s:stop() else s:play() end end end
end

return W
