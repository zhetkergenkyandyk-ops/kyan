-- FPV-дрон камикадзе. Взлетает в стороне, идёт к игроку змейкой, жужжит всё громче.
-- Сбить — одно попадание. Долетел — взрыв: тяжёлый урон, звон в ушах, дым.
local S = require("res://scripts/state.lua")
local L = require("res://scripts/lib.lua")

export { speed = 13.0, delay = 0.0 }

local t = 0
local buzz
local dead = false
local fall_v = nil
local started = false
local wob = 0

function _ready()
  add_to_group("drone")
  wob = randf_range(0, 6)
  visible = false
end

local function boom(at, big)
  if dead and not fall_v then return end
  dead = true; fall_v = nil
  L.snd(self, "res://snd/explosion.wav", {pos = at, vol = big and 2 or -2, unit = 12, maxd = 500})
  L.puff(self, at, Vector3(0, 1, 0), "smoke")
  L.puff(self, at, Vector3(0, 1, 0), "spark")
  local fl = OmniLight3D.new(); fl.light_color = Color(1, 0.6, 0.3, 1); fl.light_energy = 30; fl.omni_range = 14
  get_tree().root:add_child(fl); fl.global_position = at + Vector3(0, 1, 0)
  local lt = Lifetime.new(); lt.time = 0.12; fl:add_child(lt)
  local pl = get_tree():get_first_node_in_group("player")
  if pl then
    local d = (pl.global_position - at):length()
    if d < 6 then pl:take_damage((6 - d) * 17 + 10, at); L.snd(self, "res://snd/tinnitus.wav", {vol = -4}) end
  end
  for _, e in ipairs(get_tree():get_nodes_in_group("enemy")) do
    if (e.global_position - at):length() < 4 then e:take_damage(200, e.global_position + Vector3(0, 1, 0), Vector3(0, 0, 1), false) end
  end
  if buzz then buzz:stop() end
  local root = get_tree().root
  if root:has_method("drone_done") then root:drone_done(self) end
  queue_free()
end

function take_damage(d)
  if dead then return end
  dead = true
  L.snd(self, "res://snd/drone_hit.wav", {pos = global_position, vol = -2, unit = 8})
  L.puff(self, global_position, Vector3(0, 1, 0), "spark")
  fall_v = Vector3(randf_range(-2, 2), 1.5, randf_range(-2, 2))
  if buzz then buzz.pitch_scale = 0.6 end
end

function _process(dt)
  if S.paused then return end
  t = t + dt
  if t < delay then return end
  if not started then
    started = true; visible = true
    buzz = L.loop(self, "res://snd/drone.wav", 4, true); buzz.unit_size = 10; buzz.max_distance = 260
  end
  if fall_v then   -- сбит: падает и взрывается на земле
    fall_v.y = fall_v.y - 12 * dt
    global_position = global_position + fall_v * dt
    rotation = rotation + Vector3(dt * 6, dt * 9, 0)
    local g = Physics.raycast(global_position + Vector3(0, 0.3, 0), global_position - Vector3(0, 0.4, 0), self)
    if g or global_position.y < -1 then boom(global_position, false) end
    return
  end
  if dead then return end
  local pl = get_tree():get_first_node_in_group("player")
  if not pl then return end
  local goal = pl.global_position + Vector3(0, 1.2, 0)
  local d = goal - global_position
  local dist = d:length()
  local dir = d / dist
  -- змейка и подъём в начале
  local side = Vector3(-dir.z, 0, dir.x)
  local w = math.sin(t * 2.3 + wob) * clamp(dist / 30, 0, 1) * 0.6
  local climb = clamp((dist - 25) / 40, 0, 1) * 0.25
  local v = (dir + side * w + Vector3(0, climb, 0)):normalized() * speed * (dist < 20 and 1.2 or 1)
  global_position = global_position + v * dt
  look_at(global_position + v)
  rotation = rotation + Vector3(0, 0, math.sin(t * 9) * 0.25)
  if buzz then buzz.pitch_scale = 1 + clamp((30 - dist) / 60, 0, 0.35) end
  if dist < 1.6 then boom(global_position, true) end
end
