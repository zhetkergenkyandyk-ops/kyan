-- Боец «Кордона». Видит в секторе 140° и по прямой видимости, слышит выстрелы, реагирует
-- с задержкой, стреляет очередями (точность падает с дистанцией, если цель двигается или
-- пригнулась), переходит с места на место, рашеры сближаются. Смерть — падение тела.
local S = require("res://scripts/state.lua")
local L = require("res://scripts/lib.lua")

export {
  role = "guard",       -- guard: держит позицию; rusher: идёт на сближение; sniper: далеко и метко
  health = 100,
  view = 70,            -- дальность зрения, м
  dormant = false,      -- спрятан до вызова activate() (волны)
  roam = 2.5,           -- радиус перемещения вокруг своей точки
}

local body, shape
local home
local state = "idle"     -- idle / alert / combat / dead
local target = nil
local last_seen = nil
local react = 0
local think = 0
local burst, burst_t, pause_t = 0, 0, 0
local move_to = nil
local move_t = 0
local unseen = 0
local yaw_target
local fall_t = -1
local fall_side = 1
local flinch = 0
local idle_t = 0
local active = true

function _ready()
  add_to_group("enemy")
  body = get_node("Body"); shape = get_node("Shape")
  home = global_position:copy()
  yaw_target = rotation.y
  think = randf_range(0, 0.3)
  idle_t = randf_range(0, 10)
  if dormant then set_active(false) end
end

function set_active(on)
  active = on; visible = on; shape.disabled = not on
  if on then remove_from_group("dormant") else add_to_group("dormant") end
end
function activate() set_active(true); state = "alert"; last_seen = nil end
function is_dead() return state == "dead" end

local function eye_pos() return global_position + Vector3(0, 1.58, 0) end
local function aim_point(t) return t.global_position + Vector3(0, t:is_in_group("player") and (t:is_crouching() and 0.85 or 1.25) or 1.25, 0) end

local function sees(t)
  if not is_instance_valid(t) then return false end
  if t:is_in_group("player") and not t.alive then return false end
  local e = eye_pos(); local p = aim_point(t)
  local d = p - e; local dist = d:length()
  if dist > view then return false end
  if state == "idle" and dist > 5 then   -- спокойный боец смотрит только перед собой
    local fwd = -basis.z
    if fwd:dot(d / dist) < math.cos(1.22) then return false end
  end
  local h = Physics.raycast(e, p, self)
  return h == nil or h.collider == t or h.distance > dist - 0.5
end

-- услышал выстрел
function hear_shot(pos)
  if not active or state == "dead" then return end
  local d = (pos - global_position):length()
  if d < 55 and state == "idle" then
    state = "alert"; last_seen = pos:copy(); react = randf_range(0.4, 1.0)
  end
end

function take_damage(d, pos, dir, head)
  if state == "dead" or not active then return end
  health = health - d
  L.puff(self, pos, dir * -1, "blood")
  L.snd(self, L.pick({"res://snd/hit_body0.wav", "res://snd/hit_body1.wav"}), {pos = pos, vol = -6, unit = 4})
  flinch = 1
  if health <= 0 then die(dir, head)
  else
    if state ~= "combat" then state = "alert"; react = 0.3 end
    local pl = get_tree():get_first_node_in_group("player")
    if pl then last_seen = pl.global_position:copy() end
    get_tree():call_group("enemy", "hear_shot", global_position)
  end
end

function die(dir, head)
  state = "dead"; remove_from_group("enemy"); add_to_group("dead_enemy")
  S.kills = S.kills + 1
  shape.disabled = true
  body.animation = 1; body.face_motion = false
  fall_t = 0
  -- падает от выстрела: назад, если пуля прилетела спереди
  local loc = dir and basis.z:dot(dir) or 1
  fall_side = loc > 0 and 1 or -1
  if head then L.snd(self, "res://snd/hit_body1.wav", {pos = global_position + Vector3(0, 1.6, 0), vol = -2}) end
  local root = get_tree().root
  if root:has_method("enemy_killed") then root:enemy_killed(self) end
end

local function pick_target()
  local best, bd = nil, 1e9
  for _, t in ipairs(get_tree():get_nodes_in_group("friendly")) do
    if sees(t) then
      local d = (t.global_position - global_position):length()
      if t:is_in_group("player") then d = d * 0.8 end   -- игрок — приоритет
      if d < bd then best, bd = t, d end
    end
  end
  return best
end

local function shoot(t)
  local e = eye_pos() + (-basis.z) * 0.5
  local p = aim_point(t)
  local dist = (p - e):length()
  local diff = ({0.55, 0.8, 1.0})[S.difficulty] or 0.8
  local acc = (role == "sniper" and 0.55 or 0.3) * diff * clamp(1.15 - dist / 75, 0.15, 1)
  if t:is_in_group("player") then
    acc = acc * (1 - clamp(t:speed_now(), 0, 1) * 0.35) * (t:is_crouching() and 0.7 or 1)
  else acc = acc * 0.6 end
  L.flash(self, e)
  local pl = get_tree():get_first_node_in_group("player")
  local pd = pl and (pl.global_position - global_position):length() or 99
  L.snd(self, pd < 22 and "res://snd/enemy_shot_near.wav" or L.pick({"res://snd/enemy_shot0.wav", "res://snd/enemy_shot1.wav", "res://snd/enemy_shot2.wav"}),
    {pos = e, vol = pd < 22 and -3 or 0, unit = 10, maxd = 400})
  if randf() < acc then
    if t:is_in_group("player") then t:take_damage(randf_range(9, 16) * (role == "sniper" and 2.2 or 1), e)
    elseif t:has_method("take_damage") then t:take_damage(10, e) end
  else
    -- промах: пыль рядом с целью, щелчок пролетающей пули у игрока
    local miss = p + Vector3(randf_range(-1.2, 1.2), randf_range(-1.1, 0.8), randf_range(-1.2, 1.2))
    local h = Physics.raycast(e, e + (miss - e):normalized() * (dist + 6), self)
    if h and not (h.collider and (h.collider:is_in_group("friendly"))) then
      L.puff(self, h.position, h.normal, (h.collider and h.collider:is_in_group("metal")) and "spark" or "dust")
      L.decal(self, h.position, h.normal)
    end
    if t:is_in_group("player") and dist > 6 and randf() < 0.6 then
      L.snd(self, "res://snd/crack.wav", {pos = t.global_position + Vector3(randf_range(-2, 2), 1.5, randf_range(-2, 2)), vol = -6, unit = 3})
    end
  end
end

function _process(dt)
  if fall_t >= 0 then
    -- падение тела: поворот вокруг ступней и оседание
    fall_t = math.min(fall_t + dt * 1.6, 1)
    local e = fall_t * fall_t
    body.rotation = Vector3(fall_side * 1.5 * e, 0, math.sin(fall_t * 3) * 0.12)
    body.position = Vector3(0, -0.05 * e, fall_side * -0.12 * e)
    if fall_t >= 1 then fall_t = -2 end
  elseif flinch > 0 and state ~= "dead" then
    flinch = math.max(flinch - dt * 4, 0)
    body.rotation = Vector3(-flinch * 0.15, 0, flinch * 0.1)
  end
end

function _physics_process(dt)
  if not is_on_floor() then velocity.y = velocity.y - 9.8 * dt end
  if state == "dead" or not active then velocity = Vector3(0, velocity.y, 0); if active then move_and_slide() end return end

  think = think - dt
  if think <= 0 then
    think = 0.22
    local t = pick_target()
    if t then
      if state ~= "combat" then
        react = randf_range(0.55, 1.15) * (S.difficulty == 3 and 0.7 or 1)
        if role == "sniper" then react = react + 0.6 end
      end
      state = "combat"; target = t; last_seen = t.global_position:copy(); unseen = 0
    elseif state == "combat" then
      unseen = unseen + 0.22
      if unseen > 3.5 then state = "alert" end
    end
  end

  local spd = 0
  local want = nil
  if state == "idle" then
    idle_t = idle_t + dt
    yaw_target = yaw_target + math.sin(idle_t * 0.3) * 0.002   -- осматривается
  elseif state == "alert" then
    if last_seen then
      local d = last_seen - global_position; d.y = 0
      yaw_target = math.atan(-d.x, -d.z)
      if (role == "rusher" or role == "guard" and (last_seen - home):length() < 18) and d:length() > 6 then want = last_seen; spd = 2.2 end
    end
  elseif state == "combat" and target and is_instance_valid(target) then
    local d = target.global_position - global_position; d.y = 0
    yaw_target = math.atan(-d.x, -d.z)
    react = react - dt
    if react <= 0 then
      if burst > 0 then
        burst_t = burst_t - dt
        if burst_t <= 0 then
          if unseen < 0.3 then shoot(target) end
          burst = burst - 1; burst_t = role == "sniper" and 1.2 or randf_range(0.09, 0.14)
          if burst == 0 then pause_t = randf_range(0.7, 1.8) * (role == "sniper" and 2 or 1) end
        end
      else
        pause_t = pause_t - dt
        if pause_t <= 0 then burst = role == "sniper" and 1 or randi_range(2, 5); burst_t = 0 end
      end
    end
    -- перемещение в бою
    move_t = move_t - dt
    if move_t <= 0 then
      move_t = randf_range(2.0, 4.5)
      if role == "rusher" and d:length() > 7 then
        move_to = global_position + d:normalized() * math.min(5, d:length() - 6)
      elseif role ~= "sniper" then
        local side = Vector3(-d.z, 0, d.x):normalized() * randf_range(-roam, roam)
        move_to = home + side
      else move_to = nil end
    end
    if move_to then want = move_to; spd = role == "rusher" and 3.2 or 1.9 end
  end

  -- поворот (тело смотрит на цель)
  rotation = Vector3(0, lerp_angle(rotation.y, yaw_target, 1 - math.exp(-6 * dt)), 0)
  if want then
    local d = want - global_position; d.y = 0
    if d:length() > 0.4 then
      local v = d:normalized() * spd
      velocity.x = L.damp(velocity.x, v.x, 8, dt); velocity.z = L.damp(velocity.z, v.z, 8, dt)
    else want = nil end
  end
  if not want then velocity.x = L.damp(velocity.x, 0, 8, dt); velocity.z = L.damp(velocity.z, 0, 8, dt) end
  move_and_slide()
end
