-- Игрок: младший сержант Воронов, позывной «Грач». Вид — с нагрудной камеры ТК-7.
-- Камера закреплена на груди: она отстаёт от поворота, раскачивается от шагов и дыхания,
-- оружие живёт в кадре своей жизнью. Стрельба — мгновенный луч с разбросом, отдачей и
-- подъёмом ствола; магазин 30, перезарядка, бинты, наклоны, присед, фонарь.
local S = require("res://scripts/state.lua")
local L = require("res://scripts/lib.lua")

export { start_reserve = 150 }

-- узлы
local neck, cam, rig, muzzle, flash_l, flash_m, torch, shape, hud
-- взгляд
local yaw, pitch = 0, 0
local lag_x, lag_y, lagv_x, lagv_y = 0, 0, 0, 0     -- отставание камеры (пружина)
local kick, kickv = 0, 0                              -- отдача в кадре
local shake = 0
local phase, last_step = 0, 0
local breath = 0
-- состояние
hp = 100
alive = true
local bleeding = false
local bandages = 3
mag = 30
reserve = 150
local mode = 1                 -- 1 — автоматический, 0 — одиночный
local cooldown = 0
local reloading, reload_t = false, 0
local healing, heal_t = false, 0
local aim_k = 0                -- 0 — от бедра, 1 — прицел
local crouch_k = 0
local crouching = false
local lean = 0
local frozen = false           -- сюжетная сцена: можно смотреть, нельзя ходить и стрелять
local no_fire = false
local flash_t = 0
local dead_t = 0
local regen_wait = 0
local shot_players = {}
local shot_i = 1
local moving = 0

local HIP = Vector3(0.17, -0.235, -0.06)
local ADS = Vector3(0.0, -0.103, 0.03)
local NECK_STAND, NECK_CROUCH = 1.36, 0.9

function _ready()
  add_to_group("player"); add_to_group("friendly")
  neck = get_node("Neck"); cam = get_node("Neck/Cam"); rig = get_node("Neck/Cam/Rig")
  muzzle = get_node("Neck/Cam/Rig/Muzzle"); flash_l = get_node("Neck/Cam/Rig/FlashLight"); flash_m = get_node("Neck/Cam/Rig/FlashMesh")
  torch = get_node("Neck/Cam/Torch"); shape = get_node("Shape")
  hud = get_tree():get_first_node_in_group("hud")
  yaw = rotation.y
  reserve = start_reserve
  cam.fov = S.fov
  flash_m.visible = false; flash_l.light_energy = 0
  for i = 1, 4 do
    local p = AudioStreamPlayer.new(); p.volume_db = -2; add_child(p); shot_players[i] = p
  end
  Input.mouse_mode = Input.MOUSE_MODE_CAPTURED
end

-- ---------- сюжетное управление ----------
function set_frozen(f) frozen = f end
function set_no_fire(f) no_fire = f end
function look_at_point(p)   -- плавно развернуть взгляд (для сюжетных сцен)
  local d = p - cam.global_position
  yaw = math.atan(-d.x, -d.z)
  pitch = clamp(math.atan(d.y, math.sqrt(d.x * d.x + d.z * d.z)), -1.2, 1.2)
end
function respawn(pos, ry)
  global_position = pos; reset_physics_interpolation()
  yaw = ry or yaw; pitch = 0; hp = 100; alive = true; bleeding = false
  bandages = math.max(bandages, 2); mag = 30; reserve = math.max(reserve, 120)
  neck.position = Vector3(0, NECK_STAND, 0); neck.rotation = Vector3(0, 0, 0)
  velocity = Vector3(0, 0, 0); dead_t = 0
  if hud then hud:revive(); hud:set_low(0); hud:fade(0, 1.5) end
end
function add_ammo(n) reserve = reserve + n; if hud then hud:show_ammo(mag, reserve, mode) end end
function add_bandage() bandages = bandages + 1 end
function get_bandages() return bandages end
function is_crouching() return crouching end
function speed_now() return moving end
function eye() return cam.global_position end

-- ---------- урон ----------
function take_damage(d, from)
  if not alive or S.godmode then return end
  local k = ({0.55, 0.8, 1.15})[S.difficulty] or 0.8
  hp = hp - d * k
  regen_wait = 6
  shake = math.min(shake + 0.5, 1.2)
  if from then   -- камеру дёргает в сторону удара
    local loc = to_local(from)
    lagv_x = lagv_x + (loc.x > 0 and -3 or 3); lagv_y = lagv_y + 2
  end
  if hud then hud:hurt(0.35 + d * 0.01) end
  L.snd(self, L.pick({"res://snd/hit_body0.wav", "res://snd/hit_body1.wav"}), {vol = -4})
  if hp < 55 and randf() < 0.5 then bleeding = true end
  if hp <= 0 then die() end
end

function die()
  alive = false; hp = 0; dead_t = 0; S.deaths = S.deaths + 1
  reloading = false; healing = false
  if hud then hud:death(); hud:fade(1, 3.5) end
  L.snd(self, "res://snd/tinnitus.wav", {vol = -6})
  go(function()
    wait(4.2)
    local root = get_tree().root
    if root:has_method("player_died") then root:player_died() else get_tree():reload_current_scene() end
  end)
end

-- ---------- стрельба ----------
local function play_shot()
  local p = shot_players[shot_i]; shot_i = shot_i % #shot_players + 1
  p.stream = L.pick({"res://snd/shot0.wav", "res://snd/shot1.wav", "res://snd/shot2.wav"})
  p.pitch_scale = randf_range(0.95, 1.05); p:play()
end

local function fire()
  if mag <= 0 then
    L.snd(self, "res://snd/dryfire.wav", {vol = -6}); cooldown = 0.25
    if hud then hud:hint_long("Магазин пуст — R", 1.5) end
    return
  end
  mag = mag - 1; S.shots = S.shots + 1
  cooldown = 0.095
  play_shot()
  flash_t = 0.05; flash_l.light_energy = 9; flash_m.visible = true
  flash_m.rotation = Vector3(0, 0, randf_range(0, 6.28))
  local s = randf_range(0.8, 1.25); flash_m.scale = Vector3(s, s, s * randf_range(0.8, 1.4))
  -- отдача
  kickv = kickv + 3.2 + aim_k * -1.2
  pitch = pitch + (0.0075 - aim_k * 0.003) * (crouching and 0.7 or 1)
  yaw = yaw + randf_range(-0.0045, 0.0045)
  lagv_x = lagv_x + randf_range(-0.6, 0.6)
  -- луч
  local o = cam.global_position
  local f = -cam.global_basis.z
  local spread = lerp(0.03, 0.0035, aim_k) + moving * 0.012 * (1 - aim_k * 0.6)
  if crouching then spread = spread * 0.7 end
  local dir = L.spread(f, spread)
  local hit = Physics.raycast(o, o + dir * 450, self)
  get_tree():call_group("enemy", "hear_shot", global_position)
  if hit then
    local col = hit.collider
    if col and col:is_in_group("enemy") then
      local head = (hit.position.y - col.global_position.y) > 1.43
      col:take_damage(head and 180 or randf_range(30, 42), hit.position, dir, head)
      S.hits = S.hits + 1
    elseif col and col:is_in_group("drone") then
      col:take_damage(100)
    elseif col and col:is_in_group("ally") then
      -- по своим: пуля просто проходит мимо (союзники ругаются)
      if col:has_method("friendly_fire") then col:friendly_fire() end
    else
      local metal = col and col:is_in_group("metal")
      L.puff(self, hit.position, hit.normal, metal and "spark" or "dust")
      L.decal(self, hit.position, hit.normal)
      if hit.distance < 40 then
        L.snd(self, metal and "res://snd/hit_hard.wav" or L.pick({"res://snd/hit_dirt0.wav", "res://snd/hit_dirt1.wav"}),
          {pos = hit.position, vol = -10, unit = 3})
      end
      if col and col:has_method("bullet_hit") then col:bullet_hit(hit.position) end
    end
  end
  if mag % 6 == 0 then L.puff(self, muzzle.global_position, f, "smoke") end
end

local function start_reload()
  if reloading or mag >= 31 or reserve <= 0 or healing then return end
  reloading = true; reload_t = 2.35
  L.snd(self, "res://snd/reload.wav", {vol = -3, pitch = 1})
end

local function finish_reload()
  reloading = false
  local need = (mag > 0 and 31 or 30) - mag   -- патрон в патроннике
  local take = math.min(need, reserve)
  mag = mag + take; reserve = reserve - take
  if hud then hud:show_ammo(mag, reserve, mode) end
end

-- ---------- ввод и камера (каждый кадр) ----------
function _process(dt)
  if S.paused then return end
  if not alive then
    dead_t = dead_t + dt
    -- камера падает на землю вместе с телом
    neck.position = L.damp(neck.position, Vector3(0.1, 0.25, 0), 3, dt)
    neck.rotation = L.damp(neck.rotation, Vector3(-0.3, 0, 1.3), 2.5, dt)
    return
  end

  local m = Input.get_mouse_motion()
  local sens = 0.0021 * S.sens * (1 - aim_k * 0.45)
  yaw = yaw - m.x * sens
  pitch = clamp(pitch - m.y * sens, -1.4, 1.4)
  -- камера на груди отстаёт от поворота и догоняет с лёгким перелётом
  lag_x = lag_x + m.x * sens * 0.22; lag_y = lag_y + m.y * sens * 0.22
  local k, c = 160, 18
  lagv_x = lagv_x + (-k * lag_x - c * lagv_x) * dt; lagv_y = lagv_y + (-k * lag_y - c * lagv_y) * dt
  lag_x = clamp(lag_x + lagv_x * dt, -0.12, 0.12); lag_y = clamp(lag_y + lagv_y * dt, -0.1, 0.1)
  kickv = kickv + (-220 * kick - 22 * kickv) * dt; kick = kick + kickv * dt
  shake = math.max(shake - dt * 1.5, 0)

  rotation = Vector3(0, yaw, 0)

  -- присед и наклон
  if Input.is_action_just_pressed("crouch") and not frozen then
    if crouching then
      local up = Physics.raycast(global_position + Vector3(0, 1.0, 0), global_position + Vector3(0, 1.9, 0), self)
      if not up then crouching = false end
    else crouching = true end
  end
  crouch_k = L.damp(crouch_k, crouching and 1 or 0, 9, dt)
  local lt = 0
  if not frozen and Input.is_action_pressed("lean_left") then lt = -1 end
  if not frozen and Input.is_action_pressed("lean_right") then lt = 1 end
  lean = L.damp(lean, lt, 8, dt)

  -- шаг, дыхание, тряска
  local hs = Vector3(velocity.x, 0, velocity.z):length()
  moving = clamp(hs / 3, 0, 1.6)
  breath = breath + dt * (1 + (100 - hp) * 0.01)
  if is_on_floor() and hs > 0.3 then
    phase = phase + dt * (3.2 + hs * 1.15)
    local st = math.floor(phase / math.pi)
    if st ~= last_step then
      last_step = st
      local g = Physics.raycast(global_position + Vector3(0, 0.3, 0), global_position - Vector3(0, 0.5, 0), self)
      local wood = g and g.collider and g.collider:is_in_group("wood")
      local f = wood and L.pick({"res://snd/step_wood0.wav", "res://snd/step_wood1.wav", "res://snd/step_wood2.wav"})
        or L.pick({"res://snd/step0.wav", "res://snd/step1.wav", "res://snd/step2.wav", "res://snd/step3.wav"})
      L.snd(self, f, {vol = (crouching and -22 or -13) + hs * 1.2})
    end
  end
  local amp = clamp(hs / 2.7, 0, 1.9) * (1 - aim_k * 0.6) * (1 - crouch_k * 0.4)
  local bob_y = math.sin(phase * 2) * 0.016 * amp
  local bob_x = math.sin(phase) * 0.022 * amp
  local roll = math.sin(phase) * 0.018 * amp
  local br = math.sin(breath * 1.6) * 0.004 * (1 + (100 - hp) * 0.02)
  local sh = shake * shake
  local jx, jy = randf_range(-1, 1) * sh * 0.03, randf_range(-1, 1) * sh * 0.03

  neck.position = Vector3(lean * 0.34, lerp(NECK_STAND, NECK_CROUCH, crouch_k), 0)
  neck.rotation = Vector3(pitch, 0, -lean * 0.2)
  cam.position = Vector3(bob_x, bob_y + br, 0.03)
  cam.rotation = Vector3(-lag_y + kick * 0.02 + jy + br * 0.6, -lag_x + jx, roll + lag_x * 0.6)

  -- прицеливание
  local aiming = not frozen and not reloading and not healing and Input.is_action_pressed("aim")
  aim_k = L.damp(aim_k, aiming and 1 or 0, 11, dt)
  cam.fov = lerp(S.fov, S.fov * 0.72, aim_k)

  -- оружие: от бедра/прицел, покачивание обратно взгляду, опускание при беге и перезарядке
  local sprinting = Input.is_action_pressed("sprint") and hs > 3.5 and not crouching
  local low = 0
  if reloading then low = math.sin(clamp(1 - reload_t / 2.35, 0, 1) * math.pi) end
  if healing then low = math.min(low + 1.4, 1.4) end
  local base = HIP:lerp(ADS, aim_k)
  local sway = Vector3(lag_x * 0.6 - bob_x * 0.6, lag_y * 0.4 - bob_y * 0.7 - low * 0.18, kick * 0.06)
  rig.position = base + sway + Vector3(sprinting and 0.05 or 0, sprinting and -0.05 or 0, 0)
  rig.rotation = Vector3(-lag_y * 1.5 + kick * 0.09 - low * 0.5 - (sprinting and 0.35 or 0), lag_x * 1.8 + (1 - aim_k) * 0.045 + (sprinting and 0.5 or 0), lag_x * 1.2 + low * 0.4 + roll * 0.5)

  -- вспышка
  if flash_t > 0 then flash_t = flash_t - dt; if flash_t <= 0 then flash_l.light_energy = 0; flash_m.visible = false end end

  -- огонь
  cooldown = cooldown - dt
  if not frozen and not no_fire and not reloading and not healing and not sprinting then
    local want = mode == 1 and Input.is_action_pressed("fire") or Input.is_action_just_pressed("fire")
    if want and cooldown <= 0 then fire() end
  end
  if not frozen and Input.is_action_just_pressed("reload") then start_reload() end
  if reloading then reload_t = reload_t - dt; if reload_t <= 0 then finish_reload() end end
  if not frozen and Input.is_action_just_pressed("firemode") then
    mode = 1 - mode; L.snd(self, "res://snd/dryfire.wav", {vol = -12, pitch = 1.3})
    if hud then hud:show_ammo(mag, reserve, mode) end
  end
  if Input.is_action_just_pressed("ammo_check") and hud then hud:show_ammo(mag, reserve, mode) end
  if Input.is_action_just_pressed("flashlight") then torch.visible = not torch.visible; L.snd(self, "res://snd/dryfire.wav", {vol = -14, pitch = 1.6}) end

  -- бинт
  if not frozen and Input.is_action_just_pressed("heal") and not healing and not reloading then
    if bandages > 0 and (hp < 100 or bleeding) then healing = true; heal_t = 3.2; L.snd(self, "res://snd/reload.wav", {vol = -14, pitch = 0.6})
    elseif hud then hud:hint_long(bandages > 0 and "Ранений нет" or "Бинтов не осталось", 1.5) end
  end
  if healing then heal_t = heal_t - dt
    if heal_t <= 0 then healing = false; bandages = bandages - 1; bleeding = false; hp = math.min(100, hp + 45)
      if hud then hud:hint_long("Перевязка: осталось бинтов — " .. bandages, 2) end end
  end

  -- кровотечение и медленное восстановление (до 40, если не истекаешь кровью)
  if bleeding then hp = hp - dt * 1.2; if hud and math.floor(breath * 2) % 6 == 0 then hud:hint("Кровотечение — H, перевязка") end
    if hp <= 0 then die() return end
  else
    regen_wait = regen_wait - dt
    if regen_wait < 0 and hp < 40 then hp = math.min(40, hp + dt * 3) end
  end
  if hud then hud:set_low(clamp((45 - hp) / 45, 0, 1)) end

  -- взаимодействие
  local o = cam.global_position; local f = -cam.global_basis.z
  local r = Physics.raycast(o, o + f * 2.6, self)
  if r and r.collider and r.collider:has_method("interact") then
    local pr = r.collider.prompt
    if pr and pr ~= "" and hud then hud:hint("[F] " .. pr) end
    if not frozen and Input.is_action_just_pressed("interact") then r.collider:interact(self) end
  end
end

-- ---------- движение (шаг физики) ----------
function _physics_process(dt)
  if not is_on_floor() then velocity.y = velocity.y - 9.8 * dt end
  if not alive or frozen or S.paused then
    velocity.x = L.damp(velocity.x, 0, 8, dt); velocity.z = L.damp(velocity.z, 0, 8, dt)
    move_and_slide(); return
  end
  local inp = Input.get_vector("move_left", "move_right", "move_forward", "move_back")
  local b = basis
  local wish = b.x * inp.x + b.z * inp.y
  local spd = 2.7
  if Input.is_action_pressed("sprint") and inp.y < -0.3 and not crouching and aim_k < 0.5 then spd = 5.4 end
  if crouching then spd = 1.5 end
  spd = spd * (1 - aim_k * 0.4) * (hp < 30 and 0.8 or 1) * (healing and 0.5 or 1)
  local acc = is_on_floor() and 9 or 1.5
  velocity.x = L.damp(velocity.x, wish.x * spd, acc, dt)
  velocity.z = L.damp(velocity.z, wish.z * spd, acc, dt)
  if Input.is_action_just_pressed("jump") and is_on_floor() and not crouching then velocity.y = 3.9 end
  -- коллизия приседа
  shape.height = lerp(1.75, 1.15, crouch_k); shape.position = Vector3(0, shape.height * 0.5, 0)
  move_and_slide()
end
