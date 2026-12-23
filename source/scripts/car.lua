-- Машина: двигатель (кривая момента), автомат КПП, руль с помощью при заносе, прижимная сила, сопротивление воздуха,
-- торможение двигателем, ручник, звук мотора и шин, дым при заносе. Шины — модель по углу увода (движок, tire_peak_slip).
-- Управляют ей извне: race.lua задаёт throttle / brakev / steer_in / hand.
local S = require("res://scripts/state.lua")
local DEBRIS = require("res://scripts/debris.lua")

driver = "none"          -- player / ai / remote / none
throttle = 0; brakev = 0; steer_in = 0; hand = false
gear = 1; rpm = 900; kmh = 0; skid = 0; airborne = false; in_reverse = false; slip_angle = 0
car_id = ""
paint_col = Color(0.6, 0.6, 0.62, 1)   -- цвет кузова (для обломков)
v_old, v_new, stamp = Vector3(0, 0, 0), Vector3(0, 0, 0), -1   -- скорость до и после шага физики (кто кого толкнул)
shove_t = 0              -- машину толкнули: шины держат хуже, стабилизация выключена
pushed = nil             -- мы толкнули соперника: {victim, speed} (для наград)
hit_count = 0            -- сильные удары за гонку (чистый круг, идеальный заезд)
prestart = false

local GEARS = {3.25, 2.2, 1.65, 1.3, 1.06, 0.88}
local FINAL, REDLINE, IDLE = 3.7, 7600, 950
local st = nil
local W = {}
local radius = 0.33
local Tpeak, drag = 300, 0.4
local shift_t = 0
local reverse = false
local steer_cur = 0
local last_v = nil
local hit_cd = 0
local push_cd = 0
local broken = {}        -- разбитые фары
local smoke = nil
local ready_ok = false
local remote = nil

-- покрытие под колесом: асфальт держит, поребрик чуть хуже, трава и земля — заметно хуже и тормозят машину
local SURF = {Road = 1.0, Curbs = 0.9, Ground = 0.6, Terrain = 0.6}
BASE = {}
OFFROAD_CAR = false
off_road = 0   -- доля колёс не на асфальте (для звука и интерфейса)
local function surface()
  local n = 0
  for k, w in pairs(W) do
    local b = w:get_contact_body(); local f = 1.0
    if b then f = SURF[b.name] or 0.7 end
    if OFFROAD_CAR then f = 1 - (1 - f) * 0.3 end   -- внедорожник на грунте почти не теряет сцепления
    if f < 0.95 then n = n + 1 end
    w.friction_slip = BASE[k] * f
    w.rolling_resistance = 0.015 + (1 - f) * 0.11
  end
  off_road = n / 4
end

local function torque_curve(x)   -- x = rpm / REDLINE
  if x < 0.2 then return 0.55 + x end
  if x < 0.62 then return 0.75 + (x - 0.2) / 0.42 * 0.25 end
  if x < 0.9 then return 1.0 - (x - 0.62) * 0.25 end
  return math.max(0.93 - (x - 0.9) * 4, 0.2)
end

function setup(id, stats)
  car_id = id
  st = stats or S.stats(id)
  mass = st.mass
  for _, k in ipairs({"fl", "fr", "rl", "rr"}) do W[k] = get_node("W_" .. k); BASE[k] = st.grip * (k:sub(1, 1) == "r" and 1.04 or 0.98); W[k].friction_slip = BASE[k] end
  OFFROAD_CAR = (id == "trophy")
  radius = W.rl.wheel_radius
  local vmax = st.vmax / 3.6
  FINAL = (REDLINE / 60 * 2 * math.pi * radius) / (vmax * GEARS[6])
  local P = st.hp * 745.7
  Tpeak = P / (0.82 * REDLINE * 2 * math.pi / 60)
  drag = 0.8 * P / (vmax ^ 3)
  ready_ok = true
end

function set_lights(on)
  local e = on and 9.0 or 0.0
  get_node("Head0").light_energy = broken[0] and 0 or e; get_node("Head1").light_energy = broken[1] and 0 or e
end

-- нас толкнули: скорость вбок и закрутка от точки касания, на секунду-полторы шины «срываются»
function shoved(dir, closing, point)
  if remote or not ready_ok then return end
  local dv = math.max(0.9, math.min(closing * 0.5, 5.5))
  local off = point - global_position
  off = Vector3(off.x, 0, off.z)
  apply_impulse(Vector3(dir.x, 0, dir.z) * (st.mass * dv), off * 0.6)
  shove_t = math.min(1.6, 0.5 + closing * 0.14)
end

function set_remote(on)
  remote = on and {} or nil
  freeze = on and true or false
  driver = on and "remote" or driver
end

-- удалённая машина: целевое состояние из сети
function net_target(p, r, v, s, r_pm, gearv)
  if not remote then return end
  remote.p = p; remote.r = r; remote.v = v; remote.age = 0; remote.steer = s; rpm = r_pm; gear = gearv
end

function respawn(pos, yaw)
  global_position = pos
  rotation = Vector3(0, yaw, 0)
  linear_velocity = Vector3(0, 0, 0); angular_velocity = Vector3(0, 0, 0)
  steer_cur = 0; steering = 0
  reset_physics_interpolation()
end

local function update_audio(dt)
  local eng = get_node("Engine")
  local x = rpm / REDLINE
  eng.pitch_scale = 0.55 + x * 1.45
  eng.volume_db = -10 + 8 * math.max(throttle, 0.25) + S.data.settings.volume
  local sk = get_node("Skid")
  local sv = (skid > 0.35 and kmh > 15) and math.min((skid - 0.35) * 2.5, 1) or 0
  sk.volume_db = sv > 0.02 and (-28 + 24 * sv + S.data.settings.volume) or -80
  get_node("Smoke").emitting = sv > 0.5 and kmh > 25 and not airborne
end

function _process(dt)
  if remote and remote.p then
    remote.age = remote.age + dt
    local a = math.min(remote.age, 0.35)
    local target = remote.p + remote.v * a
    local k = 1 - math.exp(-dt * 14)
    local cur = global_position
    if cur:distance_to(target) > 12 then global_position = target else global_position = cur:lerp(target, k) end
    local gr = global_rotation
    global_rotation = Vector3(lerp_angle(gr.x, remote.r.x, k), lerp_angle(gr.y, remote.r.y, k), lerp_angle(gr.z, remote.r.z, k))
    linear_velocity = remote.v
    kmh = remote.v:length() * 3.6
    -- колёса крутятся и поворачиваются для вида
    local spin = kmh / 3.6 / radius * dt
    for k2, w in pairs(W) do
      local m = w:get_node("M"); local rr = m.rotation
      m.rotation = Vector3(rr.x - spin, (k2 == "fl" or k2 == "fr") and (remote.steer or 0) or 0, 0)
    end
    throttle = 0.6
    update_audio(dt)
    return
  end
  if ready_ok then update_audio(dt) end
end

function _physics_process(dt)
  if not ready_ok or remote then return end
  local v = linear_velocity
  v_old, v_new, stamp = v_new, v, Engine.get_physics_frames()
  shove_t = math.max(0, shove_t - dt); push_cd = math.max(0, push_cd - dt)
  -- страховка от «катапульты» (удары о машины и поребрики на скорости): вверх не быстрее 7 м/с
  if v.y > 7 then v = Vector3(v.x, 7, v.z); linear_velocity = v end
  local speed = get_speed()
  local av = math.abs(speed)
  kmh = av * 3.6
  local B = global_basis
  -- сцепление с землёй
  local contacts = 0; skid = 0
  for _, w in pairs(W) do if w:is_in_contact() then contacts = contacts + 1 end; skid = math.max(skid, w:get_skidinfo()) end
  surface()
  airborne = contacts == 0
  -- обороты и передача
  local wheel_rpm = av / (2 * math.pi * radius) * 60
  local ratio = GEARS[gear] * FINAL
  local target_rpm = math.max(IDLE, wheel_rpm * ratio)
  if contacts < 2 or prestart or (throttle > 0.1 and skid > 0.6) then target_rpm = math.max(target_rpm, IDLE + throttle * (REDLINE - IDLE) * 0.85) end
  rpm = rpm + (math.min(target_rpm, REDLINE * 1.02) - rpm) * math.min(dt * 14, 1)
  if shift_t > 0 then shift_t = shift_t - dt
  elseif not reverse then
    if rpm > REDLINE * 0.93 and gear < #GEARS and contacts > 0 then gear = gear + 1; shift_t = 0.16
    elseif gear > 1 and wheel_rpm * GEARS[gear - 1] * FINAL < REDLINE * 0.62 then gear = gear - 1; shift_t = 0.1 end
  end
  -- задний ход: тормоз на месте
  if brakev > 0.3 and throttle < 0.1 and speed < 1.0 then reverse = true end
  if throttle > 0.1 then reverse = false end
  in_reverse = reverse
  -- сила на колёсах
  local F = 0
  if reverse then
    F = -st.mass * 3.2 * brakev; gear = 1
  elseif throttle > 0 and shift_t <= 0 then
    local T = Tpeak * torque_curve(rpm / REDLINE)
    if rpm >= REDLINE then T = 0 end
    F = T * ratio * 0.88 / radius * throttle
    local cap = st.grip * st.mass * 9.8 * (st.drive == "AWD" and 1.1 or 0.7)   -- антипробуксовка: тяга не больше сцепления ведущих колёс
    F = math.min(F, cap)
  elseif speed > 2 and contacts > 0 then
    -- торможение двигателем: на высокой передаче слабее
    F = -st.mass * (0.9 + 1.6 * (rpm / REDLINE)) * (GEARS[gear] / GEARS[1]) - st.mass * 0.35
  end
  if prestart then F = 0; reverse = false end
  engine_force = F
  -- тормоз (с ABS — не срывает колёса в юз) и ручник
  local br = (reverse and 0 or brakev) * st.mass * 9.0
  if speed < -0.5 and throttle > 0.1 then br = math.max(br, st.mass * 8) end
  local loose = shove_t > 0 and 0.55 or 1.0
  for _, k in ipairs({"rl", "rr"}) do W[k].lateral_grip = (hand and 0.45 or 1.0) * loose end
  for _, k in ipairs({"fl", "fr"}) do W[k].lateral_grip = loose * 1.1 > 1 and 1.0 or loose * 1.1 end
  if hand then br = math.max(br, st.mass * 4.5); W.fl.use_as_brake = false; W.fr.use_as_brake = false
  else W.fl.use_as_brake = true; W.fr.use_as_brake = true end
  brake = br
  -- угол заноса: между носом машины и направлением движения
  local fwd = -B.z
  local side = B.x
  local vl = v:dot(fwd); local vs = v:dot(side)
  slip_angle = (av > 4) and math.atan(vs, math.max(math.abs(vl), 0.1)) or 0
  -- руль: чем быстрее, тем меньше угол; при заносе — подсказка контрруля (половина угла заноса)
  local maxs = 0.6 / (1 + av / 26)
  local target = -steer_in * maxs
  if not airborne and av > 6 and math.abs(slip_angle) > 0.05 and (driver == "player" or driver == "ai") then
    target = target - slip_angle * (driver == "ai" and 0.7 or 0.5) * (1 - math.abs(steer_in) * 0.5)
  end
  target = math.max(-0.62, math.min(0.62, target))
  local rate = (math.abs(target) < math.abs(steer_cur) and 5.5 or 3.6)
  steer_cur = steer_cur + math.max(-rate * dt, math.min(rate * dt, target - steer_cur))
  steering = steer_cur
  -- аэродинамика: прижим и сопротивление
  local v2 = v:length_squared()
  if v2 > 1 then
    apply_central_force(B.y * (-st.down * 0.85 * v2))
    apply_central_force(v:normalized() * (-drag * v2))
  end
  -- в воздухе: выравнивание
  if airborne then
    local up = B.y
    local corr = up:cross(Vector3(0, 1, 0))
    apply_torque(corr * (st.mass * 6))
  else
    -- лёгкая стабилизация рыскания на скорости (шины уже держат машину сами), почти нет при ручнике — для дрифта
    local w = angular_velocity
    local k = ((hand or shove_t > 0) and 0.05 or 0.22) * math.min(av / 20, 1)
    apply_torque(Vector3(0, -w.y * st.mass * k, 0))
    -- на земле: держать кузов ровно, когда он сильно накренился (касание соседа бортом опрокидывало лёгкие машины)
    local up = B.y
    if up.y < 0.94 then apply_torque(up:cross(Vector3(0, 1, 0)) * (st.mass * 18)) end
  end
  -- крен и тангаж не быстрее 2.2 рад/с: от удара машину качнёт, но не закрутит кувырком
  do
    local w = angular_velocity; local up = B.y
    local wu = up * w:dot(up); local wr = w - wu; local l = wr:length()
    if l > 2.2 then angular_velocity = wu + wr * (2.2 / l) end
  end
  -- удары
  hit_cd = math.max(0, hit_cd - dt)
  if last_v then
    local dv = (v - last_v):length()
    if dv > 4.5 and hit_cd <= 0 then
      local h = get_node("Hit"); h.volume_db = math.min(-14 + dv * 1.4, 4) + S.data.settings.volume; h.pitch_scale = 0.8 + math.random() * 0.4; h:play(); hit_cd = 0.3
    end
  end
  last_v = v
  hits(dt, v)
end

-- удары: искры (скольжение по стене — поток, сильный удар — сноп), вмятины, обломки, разбитые фары, дым
local spark, burst, spark_t = nil, nil, 0
local DMG = {}          -- до 4 зон: {p = Vector3 в координатах кузова, w = сила 0…1}
damage_total = 0
local function emitter(one)
  local p = GPUParticles3D.new()
  p.amount = one and 140 or 260; p.lifetime = 0.5; p.randomness = 0.6; p.one_shot = one; p.explosiveness = one and 1 or 0; p.emitting = false
  p.emission_shape = 1; p.emission_radius = 0.1; p.spread = one and 1.2 or 0.7; p.gravity = Vector3(0, -12, 0); p.damping = 1.2
  p.initial_velocity_min = 3; p.initial_velocity_max = 10; p.draw_mode = 0; p.scale_start = 0.045; p.scale_end = 0.008; p.size_randomness = 0.6
  p.color_start = Color(1.0, 0.86, 0.55, 1); p.color_end = Color(1.0, 0.32, 0.04, 0); p.emission_energy = 7; p.stretch = 0.035; p.softness = 0.05
  p.collide_floor = true; p.bounce = 0.3; p.friction = 0.6
  get_parent():add_child(p); return p
end
local function engine_smoke()
  if smoke then return end
  smoke = GPUParticles3D.new()
  smoke.amount = 70; smoke.lifetime = 1.6; smoke.emission_shape = 1; smoke.emission_radius = 0.25; smoke.direction = Vector3(0, 1, 0.3); smoke.spread = 0.4
  smoke.initial_velocity_min = 0.6; smoke.initial_velocity_max = 1.4; smoke.gravity = Vector3(0, 0.5, 0); smoke.damping = 0.8; smoke.draw_mode = 1
  smoke.scale_start = 0.18; smoke.scale_end = 1.1; smoke.color_start = Color(0.09, 0.09, 0.1, 0.34); smoke.color_end = Color(0.25, 0.25, 0.27, 0)
  smoke.emission_energy = 0; smoke.position = Vector3(0, 0.8, -1.4); smoke.local_coords = false
  add_child(smoke); smoke.emitting = true
end
local function add_damage(lp, amt)
  local best, bd = nil, 0.55
  for _, d in ipairs(DMG) do local l = (d.p - lp):length(); if l < bd then best, bd = d, l end end
  if best then best.w = math.min(1, best.w + amt); best.p = best.p:lerp(lp, 0.25)
  elseif #DMG < 4 then DMG[#DMG + 1] = {p = lp, w = math.min(1, amt)}
  else local lo = DMG[1]; for _, d in ipairs(DMG) do if d.w < lo.w then lo = d end end; lo.p = lp; lo.w = math.max(lo.w, math.min(1, amt)) end
  damage_total = 0
  local paint, body = get_node_or_null("Paint"), get_node_or_null("Body")   -- мнутся и крашеные панели, и остальной кузов (бамперы, стёкла)
  for i = 1, 4 do local d = DMG[i]
    local c = d and Color(d.p.x, d.p.y, d.p.z, d.w) or Color(0, 0, 0, 0)
    if paint then paint["damage" .. (i - 1)] = c end
    if body then body["damage" .. (i - 1)] = c end
    if d then damage_total = damage_total + d.w
      if d.w > 0.55 and d.p.z < -1.3 then broken[d.p.x < 0 and 0 or 1] = true; get_node(d.p.x < 0 and "Head0" or "Head1").light_energy = 0 end
    end end
  if damage_total > 1.9 then engine_smoke() end
end

-- удар о другую машину: кто наезжал сильнее — тот и толкнул
local function car_contact(h, n, other)
  if push_cd > 0 or not other.shoved then return end
  local mine = v_old
  local theirs = (other.stamp == Engine.get_physics_frames()) and other.v_old or other.v_new
  local a, b = mine:dot(n), -theirs:dot(n)   -- скорость каждого навстречу другому
  local closing = a + b
  if closing < 0.8 or a < b then return end
  push_cd = 0.5
  other.shoved(n, closing, h.position)
  pushed = {victim = other, speed = closing}
end

function hits(dt, v)
  spark_t = spark_t - dt
  local h = get_hit()
  if h and h.impulse > 0 then
    local dvh = h.impulse / st.mass
    local c = global_position; local n = h.normal
    if (h.position - c):dot(n) < 0 then n = -n end   -- n — от машины к препятствию
    local side = math.abs(n.y) < 0.7
    local sp = v:length()
    local other = h.collider
    local is_car = other and is_instance_valid(other) and other:is_in_group("car")
    if is_car and side then car_contact(h, n, other) end
    if (side and dvh > 0.05 and sp > 5) or dvh > 1.2 then
      if not spark then spark = emitter(false); burst = emitter(true) end
      local vd = sp > 0.5 and v / sp or Vector3(0, 0, 0)
      local dir = (vd * 0.75 - n * 0.45 + Vector3(0, 0.35, 0)):normalized()
      local pos = h.position - n * 0.05
      local vel = math.min(4 + sp * 0.35, 22)
      for _, e in ipairs({spark, burst}) do
        e.global_position = pos; e.direction = dir; e.initial_velocity_min = vel * 0.4; e.initial_velocity_max = vel; e.floor_height = c.y - 0.35
      end
      spark.emitting = true; spark_t = 0.09
      if dvh > 1.5 then burst:restart() end
      -- о машину мнётся сильнее: удар приходится в тонкое железо
      local hard = dvh * (is_car and 1.7 or 1.0)
      if side and hard > 0.3 then add_damage(to_local(h.position), math.min(hard * 0.16, 0.7)) end
      if side and hard > 1.6 and hit_cd <= 0 then
        hit_count = hit_count + 1
        DEBRIS.spawn(get_parent(), h.position - n * 0.1, v, -n, paint_col, math.min((hard - 1.6) / 4, 1), c.y - 0.3)
      end
    end
  end
  if spark and spark_t <= 0 and spark.emitting then spark.emitting = false end
end

-- отладка (проверка физики при сборке): что под колёсами
function dbg_wheels()
  local t = {}
  for k, w in pairs(W) do local b = w:get_contact_body(); t[#t + 1] = k .. "=" .. (b and b.name or "-") end
  table.sort(t); return table.concat(t, ",")
end
