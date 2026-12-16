-- Боец отделения (Батя, Студент, Лис). Идёт за игроком или по точкам из сценария,
-- замечает противника, кричит целеуказание, стреляет (наносит урон, но реже игрока).
-- Не погибает сам — только по сценарию (die_scripted).
local S = require("res://scripts/state.lua")
local L = require("res://scripts/lib.lua")

export {
  callsign = "Батя",
  follow_offset = Vector3(1.8, 0, 2.5),   -- где держаться относительно игрока (в осях игрока)
  accuracy = 0.22,
}

local body, shape
local mode = "follow"          -- follow / goto / hold
local goal = nil
local run = false
local target = nil
local think = 0
local burst, burst_t, pause_t = 0, 0, 1
local yaw_target = 0
local call_cd = 0
local ff_cd = 0
local fall_t = -1
local dead = false

local CALLS = {"Контакт! Вижу противника!", "Работаю по цели!", "Есть движение — на десять часов!", "Прикрываю!", "Огонь, огонь!", "Он там, за укрытием!", "Перезаряжаюсь, прикрой!"}
local FF = {"Грач, ты куда лупишь?!", "Свои! Свои, Грач!", "Смотри куда стреляешь!"}

function _ready()
  add_to_group("ally"); add_to_group("friendly")
  body = get_node("Body"); shape = get_node("Shape")
  yaw_target = rotation.y
  think = randf_range(0, 0.4)
end

-- сценарий
function go_to(p, running) mode = "goto"; goal = p:copy(); run = running or false end
function follow() mode = "follow"; goal = nil end
function hold() mode = "hold"; goal = nil end
function arrived() return mode ~= "goto" or goal == nil end
function face(p) local d = p - global_position; yaw_target = math.atan(-d.x, -d.z) end
function teleport(p) global_position = p; reset_physics_interpolation(); goal = nil; mode = "hold" end
function is_dead() return dead end

function take_damage(d, from) if not dead then body.rotation = Vector3(-0.12, 0, 0.08) end end
function friendly_fire()
  if ff_cd > 0 then return end
  ff_cd = 6
  local hud = get_tree():get_first_node_in_group("hud")
  if hud then hud:say(callsign, L.pick(FF)) end
end

function die_scripted()
  dead = true; remove_from_group("friendly"); shape.disabled = true
  body.animation = 1; fall_t = 0
  L.snd(self, "res://snd/hit_body0.wav", {pos = global_position + Vector3(0, 1.3, 0), vol = 0})
  L.puff(self, global_position + Vector3(0, 1.3, 0), Vector3(0, 0.3, 1), "blood")
end

local function eye() return global_position + Vector3(0, 1.58, 0) end

local function sees(t)
  local e = eye(); local p = t.global_position + Vector3(0, 1.3, 0)
  local dist = (p - e):length()
  if dist > 80 then return false end
  local h = Physics.raycast(e, p, self)
  return h == nil or h.collider == t or h.distance > dist - 0.5
end

local function shoot(t)
  local e = eye() + (-basis.z) * 0.5
  local p = t.global_position + Vector3(0, 1.25, 0)
  local dist = (p - e):length()
  L.flash(self, e)
  L.snd(self, dist < 1000 and L.pick({"res://snd/shot0.wav", "res://snd/shot1.wav", "res://snd/shot2.wav"}),
    {pos = e, vol = -4, unit = 6, maxd = 300, pitch = randf_range(0.9, 1.0)})
  if randf() < accuracy * clamp(1.2 - dist / 60, 0.2, 1) then
    t:take_damage(randf_range(25, 40), p, (p - e):normalized(), false)
  else
    local miss = p + Vector3(randf_range(-1, 1), randf_range(-0.8, 0.6), randf_range(-1, 1))
    local h = Physics.raycast(e, e + (miss - e):normalized() * (dist + 5), self)
    if h and not (h.collider and h.collider:is_in_group("friendly")) then L.puff(self, h.position, h.normal, "dust") end
  end
end

function _process(dt)
  if fall_t >= 0 then
    fall_t = math.min(fall_t + dt * 1.3, 1)
    local e = fall_t * fall_t
    body.rotation = Vector3(-1.5 * e, 0, 0.1 * e); body.position = Vector3(0, -0.04 * e, 0.1 * e)
    if fall_t >= 1 then fall_t = -2 end
  elseif not dead then
    body.rotation = L.damp(body.rotation, Vector3(0, 0, 0), 6, dt)
  end
end

function _physics_process(dt)
  if not is_on_floor() then velocity.y = velocity.y - 9.8 * dt end
  if dead then velocity = Vector3(0, velocity.y, 0); move_and_slide(); return end
  call_cd = call_cd - dt; ff_cd = ff_cd - dt

  think = think - dt
  if think <= 0 then
    think = 0.3
    target = nil
    local bd = 1e9
    for _, e in ipairs(get_tree():get_nodes_in_group("enemy")) do
      if e.visible then
        local d = (e.global_position - global_position):length()
        if d < bd and sees(e) then target, bd = e, d end
      end
    end
    if target and call_cd <= 0 and not S.no_callouts then
      call_cd = randf_range(9, 16)
      local hud = get_tree():get_first_node_in_group("hud")
      if hud and not hud:busy() then hud:say(callsign, L.pick(CALLS), 2) end
    end
  end

  if target and is_instance_valid(target) and target:is_in_group("enemy") then
    face(target.global_position)
    if burst > 0 then
      burst_t = burst_t - dt
      if burst_t <= 0 then shoot(target); burst = burst - 1; burst_t = randf_range(0.1, 0.16)
        if burst == 0 then pause_t = randf_range(0.9, 2.2) end end
    else
      pause_t = pause_t - dt
      if pause_t <= 0 then burst = randi_range(2, 4); burst_t = 0 end
    end
  end

  -- куда идти
  local want, spd = nil, 0
  local pl = get_tree():get_first_node_in_group("player")
  if mode == "goto" and goal then
    want = goal; spd = run and 4.6 or 2.6
    if (goal - global_position):length() < 0.6 then goal = nil; mode = "hold" end
  elseif mode == "follow" and pl then
    local b = pl.basis
    local spot = pl.global_position + b.x * follow_offset.x + b.z * follow_offset.z
    local d = (spot - global_position); d.y = 0
    if d:length() > 1.2 then want = spot; spd = d:length() > 6 and 4.8 or 2.7 end
  end
  if want then
    local d = want - global_position; d.y = 0
    if d:length() > 0.3 then
      local v = d:normalized() * spd
      velocity.x = L.damp(velocity.x, v.x, 7, dt); velocity.z = L.damp(velocity.z, v.z, 7, dt)
      if not target then yaw_target = math.atan(-d.x, -d.z) end
    end
  else
    velocity.x = L.damp(velocity.x, 0, 8, dt); velocity.z = L.damp(velocity.z, 0, 8, dt)
    if not target and pl and mode == "follow" then
      local b = pl.basis; local f = -b.z
      yaw_target = math.atan(-f.x, -f.z)
    end
  end
  rotation = Vector3(0, lerp_angle(rotation.y, yaw_target, 1 - math.exp(-5 * dt)), 0)
  move_and_slide()
end
