-- звук: эффекты (в т.ч. объёмные) и зацикленный фон
local A = {}
local holder
local looped = {}

function A.init(root)
  holder = Node.new("Node3D")
  root:add_child(holder)
end

local function path(name) return "res://assets/audio/" .. name .. ".wav" end

local function later(sec, node)
  holder:get_tree():create_timer(sec, function()
    if is_instance_valid(node) then node:queue_free() end
  end)
end

function A.play(name, vol, pitch)
  local p = Node.new("AudioStreamPlayer")
  p.stream = path(name)
  p.volume_db = vol or 0
  p.pitch_scale = pitch or 1
  holder:add_child(p)
  p:play()
  later(6, p)
  return p
end

function A.at(name, pos, vol, pitch, far)
  local p = Node.new("AudioStreamPlayer3D")
  p.stream = path(name)
  p.volume_db = vol or 0
  p.pitch_scale = pitch or 1
  p.unit_size = 4
  p.max_distance = far or 40
  holder:add_child(p)
  p.global_position = pos
  p:play()
  later(6, p)
  return p
end

function A.loop(key, name, vol, pitch)
  local p = looped[key]
  if p and is_instance_valid(p) then
    if not name then p:stop() p:queue_free() looped[key] = nil return end
    p.volume_db = vol or 0
    return p
  end
  if not name then return end
  p = Node.new("AudioStreamPlayer")
  p.stream = path(name)
  p.volume_db = vol or 0
  p.pitch_scale = pitch or 1
  p.loop = true
  holder:add_child(p)
  p:play()
  looped[key] = p
  return p
end

function A.stop_all()
  for k in pairs(looped) do A.loop(k, nil) end
end

return A
