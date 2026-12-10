-- Персонаж: сборка из сегментов (assets/chars/<имя>) и процедурная анимация.
-- Движок не проигрывает скелетную анимацию glTF, поэтому каждый сегмент тела —
-- отдельный узел в суставе, а позы считаются здесь (ходьба, бег, присед, сидя,
-- танец, разговор, оружие, тело на полу, волочение и т.д.).
local U = require("res://scripts/core/util.lua")

local H = {}
H.__index = H

local SEGS = { "hips", "torso", "head", "uarm_L", "farm_L", "hand_L", "uarm_R", "farm_R", "hand_R",
  "thigh_L", "shin_L", "foot_L", "thigh_R", "shin_R", "foot_R" }

local rigs = {}
local function rig_of(name)
  if not rigs[name] then rigs[name] = require("res://assets/chars/" .. name .. "/rig.lua") end
  return rigs[name]
end

-- parent: узел-родитель; char: имя персонажа; head_from: чья голова (для маскировки игрока)
function H.new(parent, char, head_from)
  local self = setmetatable({}, H)
  self.char = char
  self.root = Node3D.new()
  self.root.name = "Модель"
  parent:add_child(self.root)
  self.skel = Node3D.new()
  self.skel.name = "Скелет"
  self.root:add_child(self.skel)
  self.t = math.random() * 10
  self.phase = math.random() * 6.28
  self.state = "idle"
  self.speed = 0
  self.rot = {}
  self.cur = {}
  self.items = {}
  self:set_outfit(char, head_from)
  return self
end

function H:set_outfit(char, head_from)
  for _, n in pairs(self.nodes or {}) do n:queue_free() end
  self.char = char
  local rig = rig_of(char)
  self.rig = rig
  self.height = rig.height
  self.nodes, self.base, self.meshes = {}, {}, {}
  local hrig = head_from and rig_of(head_from) or nil
  for _, s in ipairs(rig.segments) do
    local seg, par, x, y, z = s[1], s[2], s[3], s[4], s[5]
    local n = Node3D.new()
    n.name = seg
    n.position = Vector3(x, y, z)
    local p = par and self.nodes[par] or self.skel
    p:add_child(n)
    local m = MeshInstance3D.new()
    m.mesh = 9
    local src = (seg == "head" and head_from) and head_from or char
    m.mesh_file = "res://assets/chars/" .. src .. "/" .. seg .. ".glb"
    n:add_child(m)
    self.nodes[seg] = n
    self.meshes[seg] = m
    self.base[seg] = Vector3(x, y, z)
    self.cur[seg] = { 0, 0, 0 }
  end
  self.hip_y = self.base.hips.y
  -- предметы в руке переносим на новую кисть
  for slot, it in pairs(self.items) do
    if it and is_instance_valid(it) then
      it:reparent(self.nodes[slot == "L" and "hand_L" or "hand_R"], false)
    end
  end
end

-- предмет в руке: модель Poly Haven или узел
function H:hold(slot, node, offset, rot)
  local old = self.items[slot]
  if old and is_instance_valid(old) then old:queue_free() end
  self.items[slot] = nil
  if not node then return end
  local hand = self.nodes[slot == "L" and "hand_L" or "hand_R"]
  hand:add_child(node)
  node.position = offset or Vector3(0, -0.08, -0.02)
  node.rotation = rot or Vector3(0, 0, 0)
  self.items[slot] = node
end

function H:set_visible(v) self.root.visible = v end

-- ===================================================================== позы
-- Поза — таблица сегмент -> {x, y, z} (радианы), плюс смещение бёдер.
local sin, cos, abs, max, min = math.sin, math.cos, math.abs, math.max, math.min

local function walk(p, ph, amp, knee, arm, lean)
  local s, c = sin(ph), cos(ph)
  p.thigh_L = { amp * s, 0, 0 }
  p.thigh_R = { -amp * s, 0, 0 }
  p.shin_L = { -knee * max(0, sin(ph - 1.3)) - 0.06, 0, 0 }
  p.shin_R = { -knee * max(0, sin(ph + 1.84)) - 0.06, 0, 0 }
  p.foot_L = { -0.25 * amp * c + 0.05, 0, 0 }
  p.foot_R = { 0.25 * amp * c + 0.05, 0, 0 }
  p.uarm_L = { -arm * s, 0, -0.06 }
  p.uarm_R = { arm * s, 0, 0.06 }
  p.farm_L = { 0.25 + arm * 0.5 * max(0, -s), 0, 0 }
  p.farm_R = { 0.25 + arm * 0.5 * max(0, s), 0, 0 }
  p.hips = { 0, 0.08 * s * amp, 0 }
  p.torso = { -(lean or 0.04), -0.1 * s * amp, 0 }
  p.head = { (lean or 0.04) * 0.5, 0.05 * s * amp, 0 }
  p._dy = -0.035 * abs(c) * amp * 1.6
end

local POSES = {}

POSES.idle = function(p, t, self)
  local b = sin(t * 1.6) * 0.012
  p.torso = { b - 0.02, 0, 0 }
  p.head = { -b + 0.03 + sin(t * 0.37) * 0.04, sin(t * 0.23) * 0.18, 0 }
  p.uarm_L = { 0.02, 0, -0.05 - b }
  p.uarm_R = { 0.02, 0, 0.05 + b }
  p.farm_L = { 0.18, 0, 0 }
  p.farm_R = { 0.18, 0, 0 }
  p.thigh_L = { 0.02, 0.06, -0.03 }
  p.thigh_R = { -0.02, -0.06, 0.03 }
  p.shin_L = { -0.04, 0, 0 }
  p.shin_R = { -0.02, 0, 0 }
  p.hips = { 0, 0, sin(t * 0.3) * 0.02 }
end

POSES.guard = function(p, t, self)          -- охранник: руки сложены спереди
  POSES.idle(p, t, self)
  p.uarm_L = { 0.35, 0, 0.12 }
  p.uarm_R = { 0.35, 0, -0.12 }
  p.farm_L = { 1.25, 0.35, 0 }
  p.farm_R = { 1.25, -0.35, 0 }
  p.head = { 0.02, sin(t * 0.4) * 0.45, 0 }
end

POSES.walk = function(p, t, self) walk(p, self.phase, 0.42, 0.8, 0.32) end
POSES.walk_slow = function(p, t, self) walk(p, self.phase, 0.3, 0.55, 0.18) end
POSES.run = function(p, t, self)
  walk(p, self.phase, 0.75, 1.35, 0.7, 0.16)
  p.farm_L = { 1.2, 0, 0 }
  p.farm_R = { 1.2, 0, 0 }
  p._dy = (p._dy or 0) * 1.5
end

POSES.crouch = function(p, t, self)
  p.hips = { 0, 0, 0 }
  p.torso = { -0.45, 0, 0 }
  p.head = { 0.35, 0, 0 }
  p.thigh_L = { 1.35, 0, -0.08 }
  p.thigh_R = { 0.9, 0, 0.08 }
  p.shin_L = { -1.9, 0, 0 }
  p.shin_R = { -1.7, 0, 0 }
  p.foot_L = { 0.5, 0, 0 }
  p.foot_R = { 0.75, 0, 0 }
  p.uarm_L = { 0.5, 0, -0.1 }
  p.uarm_R = { 0.5, 0, 0.1 }
  p.farm_L = { 0.8, 0, 0 }
  p.farm_R = { 0.8, 0, 0 }
  p._dy = -0.42
end

POSES.crouch_walk = function(p, t, self)
  POSES.crouch(p, t, self)
  local s = sin(self.phase)
  p.thigh_L = { 1.1 + 0.35 * s, 0, -0.08 }
  p.thigh_R = { 1.1 - 0.35 * s, 0, 0.08 }
  p.shin_L = { -1.75 - 0.2 * max(0, -s), 0, 0 }
  p.shin_R = { -1.75 - 0.2 * max(0, s), 0, 0 }
  p.uarm_L = { 0.5 - 0.25 * s, 0, -0.1 }
  p.uarm_R = { 0.5 + 0.25 * s, 0, 0.1 }
end

POSES.talk = function(p, t, self)
  POSES.idle(p, t, self)
  local g = sin(t * 2.3) * 0.5 + 0.5
  p.uarm_R = { 0.4 + 0.25 * g, 0, 0.12 }
  p.farm_R = { 1.0 + 0.35 * sin(t * 3.1), -0.3, 0 }
  p.uarm_L = { 0.15 + 0.2 * sin(t * 1.7), 0, -0.1 }
  p.farm_L = { 0.6 + 0.3 * sin(t * 2.6 + 1), 0.2, 0 }
  p.head = { 0.03 + 0.05 * sin(t * 2.9), 0.15 * sin(t * 0.9), 0.04 * sin(t * 1.3) }
end

POSES.listen = function(p, t, self)
  POSES.idle(p, t, self)
  p.head = { 0.06 + 0.04 * sin(t * 1.1), 0.08 * sin(t * 0.5), 0.06 }
  p.uarm_L = { 0.25, 0, 0.1 }
  p.farm_L = { 1.3, 0.4, 0 }
end

POSES.drink = function(p, t, self)          -- бокал в правой руке
  POSES.idle(p, t, self)
  local k = max(0, sin(t * 0.5)) ^ 6
  p.uarm_R = { 0.5 + 0.5 * k, 0, 0.15 }
  p.farm_R = { 1.6 + 0.5 * k, -0.2, 0 }
  p.head = { 0.03 - 0.25 * k, 0.1 * sin(t * 0.4), 0 }
end

POSES.tray = function(p, t, self)           -- официант с подносом
  POSES.idle(p, t, self)
  p.uarm_L = { 0.25, 0, -0.25 }
  p.farm_L = { 1.55, 0, 0 }
  p.hand_L = { 0, 0, -0.2 }
end
POSES.tray_walk = function(p, t, self)
  walk(p, self.phase, 0.36, 0.7, 0.25)
  p.uarm_L = { 0.25, 0, -0.25 }
  p.farm_L = { 1.55, 0, 0 }
end

POSES.dance = function(p, t, self)
  local k = t * (self.dance_speed or 5.2) + (self.dance_off or 0)
  local s = sin(k)
  local style = self.dance_style or 1
  p.hips = { 0, 0.25 * sin(k * 0.5), 0.08 * s }
  p.torso = { -0.08 + 0.06 * sin(k * 2), 0.2 * sin(k * 0.5 + 1), -0.1 * s }
  p.head = { 0.1 * sin(k * 2), 0.2 * sin(k * 0.5), 0.1 * s }
  p.thigh_L = { 0.25 + 0.2 * s, 0, -0.05 }
  p.thigh_R = { 0.25 - 0.2 * s, 0, 0.05 }
  p.shin_L = { -0.5 - 0.3 * max(0, s), 0, 0 }
  p.shin_R = { -0.5 - 0.3 * max(0, -s), 0, 0 }
  if style == 1 then
    p.uarm_L = { 0.6 + 0.4 * s, 0, -0.3 }
    p.uarm_R = { 0.6 - 0.4 * s, 0, 0.3 }
    p.farm_L = { 1.4, 0, 0 }
    p.farm_R = { 1.4, 0, 0 }
  elseif style == 2 then                      -- руки вверх
    p.uarm_L = { 2.6 + 0.2 * s, 0, -0.3 }
    p.uarm_R = { 2.6 - 0.2 * s, 0, 0.3 }
    p.farm_L = { 0.4 + 0.3 * s, 0, 0 }
    p.farm_R = { 0.4 - 0.3 * s, 0, 0 }
  else
    p.uarm_L = { 0.3, 0, -0.6 - 0.4 * s }
    p.uarm_R = { 0.3, 0, 0.6 - 0.4 * s }
    p.farm_L = { 1.0 + 0.5 * s, 0, 0 }
    p.farm_R = { 1.0 - 0.5 * s, 0, 0 }
  end
  p._dy = -0.08 - 0.05 * abs(sin(k))
end

POSES.waltz = function(p, t, self)
  local k = t * 2.2 + (self.dance_off or 0)
  walk(p, k * 1.5, 0.22, 0.35, 0)
  p.uarm_L = { 1.2, 0, -0.9 }
  p.farm_L = { 0.6, 0, 0 }
  p.uarm_R = { 0.6, 0, 0.5 }
  p.farm_R = { 1.2, 0, 0 }
  p.torso = { -0.04, 0, 0 }
end

POSES.sit = function(p, t, self)
  p.hips = { 0, 0, 0 }
  p.torso = { 0.05 + sin(t * 1.4) * 0.01, 0, 0 }
  p.head = { 0.05 + sin(t * 0.3) * 0.05, sin(t * 0.21) * 0.25, 0 }
  p.thigh_L = { 1.55, 0.06, -0.06 }
  p.thigh_R = { 1.55, -0.06, 0.06 }
  p.shin_L = { -1.5, 0, 0 }
  p.shin_R = { -1.5, 0, 0 }
  p.uarm_L = { 0.35, 0, -0.1 }
  p.uarm_R = { 0.35, 0, 0.1 }
  p.farm_L = { 1.0, 0.3, 0 }
  p.farm_R = { 1.0, -0.3, 0 }
  p._dy = -(self.sit_drop or 0.45)
end

POSES.type = function(p, t, self)           -- сидит за компьютером
  POSES.sit(p, t, self)
  p.torso = { 0.12, 0, 0 }
  p.head = { -0.12, 0, 0 }
  p.uarm_L = { 0.55, 0, 0.05 }
  p.uarm_R = { 0.55, 0, -0.05 }
  p.farm_L = { 0.95 + 0.06 * sin(t * 13), 0.2, 0 }
  p.farm_R = { 0.95 + 0.06 * sin(t * 11 + 1), -0.2, 0 }
end

POSES.lean = function(p, t, self)           -- облокотился (бар)
  POSES.idle(p, t, self)
  p.torso = { 0.2, 0, 0 }
  p.uarm_L = { 0.9, 0, 0.1 }
  p.uarm_R = { 0.9, 0, -0.1 }
  p.farm_L = { 0.9, 0.5, 0 }
  p.farm_R = { 0.9, -0.5, 0 }
end

POSES.phone = function(p, t, self)
  POSES.idle(p, t, self)
  p.uarm_R = { 0.3, 0, 0.5 }
  p.farm_R = { 2.4, -0.4, 0 }
  p.head = { 0.03, 0.1 * sin(t * 0.7), 0.12 }
end

POSES.smoke = function(p, t, self)
  POSES.idle(p, t, self)
  local k = max(0, sin(t * 0.35)) ^ 8
  p.uarm_R = { 0.3 + 0.35 * k, 0, 0.12 }
  p.farm_R = { 1.1 + 1.0 * k, -0.4, 0 }
  p.uarm_L = { 0.2, 0, 0.2 }
  p.farm_L = { 1.3, 0.5, 0 }
end

POSES.work = function(p, t, self)           -- работа руками у стола/ящика
  POSES.idle(p, t, self)
  p.torso = { 0.35, 0, 0 }
  p.head = { 0.1, 0, 0 }
  p.uarm_L = { 0.7 + 0.1 * sin(t * 3), 0, 0 }
  p.uarm_R = { 0.7 + 0.1 * sin(t * 3.4 + 2), 0, 0 }
  p.farm_L = { 0.5, 0, 0 }
  p.farm_R = { 0.5, 0, 0 }
end

POSES.play_piano = function(p, t, self)
  POSES.sit(p, t, self)
  p.torso = { 0.1, 0.06 * sin(t * 1.3), 0 }
  p.uarm_L = { 0.6, 0, 0.1 }
  p.uarm_R = { 0.6, 0, -0.1 }
  p.farm_L = { 0.9 + 0.1 * sin(t * 7), 0.2, 0 }
  p.farm_R = { 0.9 + 0.1 * sin(t * 9 + 1), -0.2, 0 }
end

POSES.violin = function(p, t, self)
  POSES.idle(p, t, self)
  p.uarm_L = { 1.3, 0, -0.5 }
  p.farm_L = { 1.6, 0.6, 0 }
  p.uarm_R = { 0.8 + 0.25 * sin(t * 2.5), 0, 0.6 }
  p.farm_R = { 1.2 + 0.3 * sin(t * 2.5), 0, 0 }
  p.head = { 0.1, 0.2, 0.35 }
end

POSES.dj = function(p, t, self)
  POSES.idle(p, t, self)
  local k = t * 5.2
  p.torso = { 0.25 + 0.06 * sin(k), 0, 0 }
  p.head = { 0.15 * sin(k), 0, 0 }
  p.uarm_L = { 0.8, 0, 0.1 }
  p.farm_L = { 0.6 + 0.2 * sin(k * 0.5), 0, 0 }
  p.uarm_R = { 0.8 + 1.4 * max(0, sin(t * 0.7)) ^ 4, 0, -0.1 }
  p.farm_R = { 0.7, 0, 0 }
  p._dy = -0.03 * abs(sin(k))
end

POSES.aim = function(p, t, self)            -- пистолет двумя руками
  POSES.idle(p, t, self)
  local pitch = self.aim_pitch or 0
  p.uarm_R = { 1.5 + pitch, 0, -0.2 }
  p.farm_R = { 0.05, 0, 0 }
  p.uarm_L = { 1.4 + pitch, 0, 0.35 }
  p.farm_L = { 0.35, -0.4, 0 }
  p.torso = { 0, 0.15, 0 }
  p.head = { -pitch * 0.5, -0.1, 0 }
end
POSES.aim_walk = function(p, t, self)
  walk(p, self.phase, 0.32, 0.6, 0)
  local q = {}
  POSES.aim(q, t, self)
  p.uarm_R, p.farm_R, p.uarm_L, p.farm_L, p.torso = q.uarm_R, q.farm_R, q.uarm_L, q.farm_L, q.torso
end

POSES.pistol_low = function(p, t, self)
  POSES.idle(p, t, self)
  p.uarm_R = { 0.35, 0, 0.1 }
  p.farm_R = { 0.6, 0, 0 }
end

POSES.surrender = function(p, t, self)
  POSES.idle(p, t, self)
  p.uarm_L = { 2.7, 0, -0.5 }
  p.uarm_R = { 2.7, 0, 0.5 }
  p.farm_L = { 0.6, 0, 0 }
  p.farm_R = { 0.6, 0, 0 }
end

POSES.cower = function(p, t, self)
  POSES.crouch(p, t, self)
  p.uarm_L = { 2.2, 0, 0.4 }
  p.uarm_R = { 2.2, 0, -0.4 }
  p.farm_L = { 2.0, 0, 0 }
  p.farm_R = { 2.0, 0, 0 }
  p.head = { 0.6, 0, 0 }
  p.torso = { -0.2 + 0.03 * sin(t * 18), 0, 0 }
end

POSES.dead = function(p, t, self)           -- лежит на спине
  p.hips = { 0, 0, 0 }
  p.torso = { 0.05, 0, 0.05 }
  p.head = { -0.1, 0.6, 0 }
  p.uarm_L = { 0.1, 0, -0.55 }
  p.uarm_R = { -0.1, 0, 0.75 }
  p.farm_L = { 0.5, 0, 0 }
  p.farm_R = { 0.2, 0, 0 }
  p.thigh_L = { 0.1, 0, -0.12 }
  p.thigh_R = { 0.3, 0, 0.08 }
  p.shin_L = { -0.15, 0, 0 }
  p.shin_R = { -0.5, 0, 0 }
  p.foot_L = { -0.6, 0, 0 }
  p.foot_R = { -0.5, 0, 0 }
  p._lie = 1
end

POSES.dragged = function(p, t, self)
  POSES.dead(p, t, self)
  p.uarm_L = { -2.6, 0, -0.3 }
  p.uarm_R = { -2.6, 0, 0.3 }
  p.head = { 0.3, 0.2 * sin(t * 3), 0 }
  p._lie = 1
end

POSES.drag = function(p, t, self)           -- игрок тащит тело
  walk(p, self.phase, 0.25, 0.5, 0, 0.35)
  p.uarm_L = { -0.4, 0, -0.1 }
  p.uarm_R = { -0.4, 0, 0.1 }
  p.farm_L = { 0.3, 0, 0 }
  p.farm_R = { 0.3, 0, 0 }
  p.torso = { 0.35, 0, 0 }
end

POSES.strangle = function(p, t, self)       -- удушающий захват сзади
  POSES.idle(p, t, self)
  p.uarm_L = { 1.3, 0, 0.35 }
  p.uarm_R = { 1.3, 0, -0.35 }
  p.farm_L = { 1.5, 0.5, 0 }
  p.farm_R = { 1.5, -0.5, 0 }
  p.torso = { 0.15, 0.05 * sin(t * 20), 0 }
  p.thigh_L = { 0.4, 0, 0 }
  p.shin_L = { -0.6, 0, 0 }
  p._dy = -0.08
end

POSES.climb = function(p, t, self)
  local k = self.climb_k or 0
  p.uarm_L = { 2.8 - 1.8 * k, 0, -0.2 }
  p.uarm_R = { 2.8 - 1.8 * k, 0, 0.2 }
  p.farm_L = { 0.3 + 0.8 * k, 0, 0 }
  p.farm_R = { 0.3 + 0.8 * k, 0, 0 }
  p.thigh_L = { 1.2 * k, 0, 0 }
  p.thigh_R = { 0.6 * (1 - k), 0, 0 }
  p.shin_L = { -1.6 * k, 0, 0 }
  p.shin_R = { -0.8, 0, 0 }
  p.torso = { 0.25, 0, 0 }
end

POSES.vault = function(p, t, self)
  local k = self.climb_k or 0
  p.thigh_L = { 1.4, 0, -0.5 }
  p.thigh_R = { 1.1, 0, 0.6 }
  p.shin_L = { -0.4, 0, 0 }
  p.shin_R = { -0.6, 0, 0 }
  p.uarm_L = { 0.6, 0, -0.9 * (1 - k) }
  p.uarm_R = { 0.2, 0, 0.4 }
  p.torso = { 0.15, 0, -0.2 }
end

POSES.lockpick = function(p, t, self)
  POSES.crouch(p, t, self)
  p.torso = { -0.1, 0, 0 }
  p.uarm_L = { 1.1, 0, 0.1 }
  p.uarm_R = { 1.1 + 0.05 * sin(t * 9), 0, -0.1 }
  p.farm_L = { 0.6, 0, 0 }
  p.farm_R = { 0.6 + 0.08 * sin(t * 13), 0, 0 }
end

POSES.ladder = function(p, t, self)
  local s = sin(self.phase)
  p.uarm_L = { 2.4 + 0.3 * s, 0, -0.15 }
  p.uarm_R = { 2.4 - 0.3 * s, 0, 0.15 }
  p.farm_L = { 0.6, 0, 0 }
  p.farm_R = { 0.6, 0, 0 }
  p.thigh_L = { 0.6 + 0.5 * s, 0, 0 }
  p.thigh_R = { 0.6 - 0.5 * s, 0, 0 }
  p.shin_L = { -1.0, 0, 0 }
  p.shin_R = { -1.0, 0, 0 }
end

H.POSES = POSES

-- плавное смешивание текущих углов к позе
function H:update(dt, state, speed, cam_dist)
  self.t = self.t + dt
  state = state or self.state
  self.state = state
  speed = speed or 0
  -- фаза шага привязана к скорости — ноги не «скользят»
  local stride = (state == "run") and 1.55 or ((state == "crouch_walk") and 0.85 or 1.15)
  self.phase = self.phase + dt * (speed / stride) * math.pi
  if cam_dist and cam_dist > 45 then
    -- дальний НПС: обновляем реже
    self.skip = ((self.skip or 0) + 1) % 4
    if self.skip ~= 0 then return end
    dt = dt * 4
  end
  local pose = {}
  local fn = POSES[state] or POSES.idle
  fn(pose, self.t, self)
  local k = 1 - math.exp(-dt * (self.blend_rate or 12))
  for _, s in ipairs(SEGS) do
    local tgt = pose[s] or { 0, 0, 0 }
    local c = self.cur[s]
    c[1] = c[1] + (tgt[1] - c[1]) * k
    c[2] = c[2] + (tgt[2] - c[2]) * k
    c[3] = c[3] + (tgt[3] - c[3]) * k
    local n = self.nodes[s]
    if n then n.rotation = Vector3(c[1], c[2], c[3]) end
  end
  -- высота бёдер и положение «лёжа»
  local dy = pose._dy or 0
  self.cur_dy = (self.cur_dy or 0) + (dy - (self.cur_dy or 0)) * k
  self.nodes.hips.position = Vector3(self.base.hips.x, self.hip_y + self.cur_dy, self.base.hips.z)
  local lie = pose._lie or 0
  self.cur_lie = (self.cur_lie or 0) + (lie - (self.cur_lie or 0)) * (1 - math.exp(-dt * 6))
  if self.cur_lie > 0.001 then
    -- переворачиваем скелет на спину: поворот вокруг X, опускаем к полу
    local a = -math.pi * 0.5 * self.cur_lie
    self.skel.rotation = Vector3(a, 0, 0)
    self.skel.position = Vector3(0, 0.12 * self.cur_lie, -self.hip_y * 0.0)
  else
    self.skel.rotation = Vector3(0, 0, 0)
    self.skel.position = Vector3(0, 0, 0)
  end
end

return H
