-- Частицы: вспышки, кольца ударов и атмосфера вокруг игрока.
local U = require("res://scripts/util.lua")

local Fx = {}
Fx.__index = Fx

local KINDS = {
  --        кол-во, жизнь, скорость,   грав.,  размер,       цвет начала,          цвет конца,              свечение, копий
  poof =    { 18, 0.55, 2.0, 5.0, -1.0, 0.24, 0.02, { 1, 0.98, 0.9, 1 }, { 0.6, 0.55, 0.5, 0 }, 0.4, 5 },
  magic =   { 28, 0.9, 1.5, 4.5, -2.0, 0.11, 0.01, { 0.7, 1, 0.75, 1 }, { 0.3, 0.8, 1, 0 }, 3.0, 4 },
  spark =   { 8, 0.35, 1.2, 2.8, -3.0, 0.07, 0.01, { 1, 0.92, 0.45, 1 }, { 1, 0.6, 0.1, 0 }, 3.0, 5 },
  crystal = { 40, 0.9, 3.0, 8.0, -12.0, 0.16, 0.03, { 0.7, 0.9, 1, 1 }, { 0.4, 0.5, 1, 0 }, 2.0, 2 },
  dust =    { 8, 0.45, 0.6, 1.8, -0.5, 0.16, 0.02, { 0.82, 0.76, 0.62, 0.8 }, { 0.6, 0.55, 0.45, 0 }, 0.0, 6 },
  trail =   { 6, 0.4, 0.2, 0.8, -0.3, 0.11, 0.01, { 0.8, 1, 0.7, 0.9 }, { 0.4, 0.9, 0.6, 0 }, 1.8, 8 },
  hurt =    { 14, 0.5, 2.5, 4.5, -6.0, 0.14, 0.02, { 1, 0.35, 0.45, 1 }, { 1, 0.1, 0.2, 0 }, 2.0, 2 },
}

local function emitter(root, amount, life)
  local e = GPUParticles3D.new("fx")
  e.emitting = false
  e.amount = amount
  e.lifetime = life
  root:add_child(e)
  return e
end

function Fx.new(root)
  local f = setmetatable({ pools = {}, rings = {}, ringI = 0 }, Fx)
  for name, k in pairs(KINDS) do
    local pool = { i = 0 }
    for c = 1, k[11] do
      local e = emitter(root, k[1], k[2])
      e.one_shot = true
      e.explosiveness = 1
      e.emission_shape = 1
      e.emission_radius = name == "dust" and 0.35 or 0.2
      e.spread = 3.14
      e.initial_velocity_min = k[3]
      e.initial_velocity_max = k[4]
      e.gravity = Vector3(0, k[5], 0)
      e.scale_start = k[6]
      e.scale_end = k[7]
      e.color_start = Color(k[8][1], k[8][2], k[8][3], k[8][4])
      e.color_end = Color(k[9][1], k[9][2], k[9][3], k[9][4])
      e.emission_energy = k[10]
      pool[c] = e
    end
    f.pools[name] = pool
  end
  for i = 1, 4 do
    local m = MeshInstance3D.new("ring")
    m.mesh = 7
    m.inner_radius, m.outer_radius = 0.86, 1.0
    m.albedo_color = Color(1, 0.95, 0.7, 0.8)
    m.emission = Color(1, 0.9, 0.55)
    m.emission_energy = 2
    m.transparency = 1
    m.cast_shadow = false
    m.visible = false
    root:add_child(m)
    f.rings[i] = { n = m, t = 0 }
  end
  local a = emitter(root, 130, 7)
  a.emission_shape = 2
  a.emission_box = Vector3(34, 9, 34)
  a.spread = 3.14
  a.initial_velocity_min, a.initial_velocity_max = 0.05, 0.4
  a.scale_start, a.scale_end = 0.055, 0.01
  a.emission_energy = 2.5
  f.motes = a
  return f
end

function Fx:burst(x, y, z, kind)
  local pool = self.pools[kind] or self.pools.poof
  pool.i = pool.i % #pool + 1
  local e = pool[pool.i]
  e.position = Vector3(x, y, z)
  e:restart()
end

function Fx:ring(x, y, z, radius)
  self.ringI = self.ringI % #self.rings + 1
  local r = self.rings[self.ringI]
  r.t, r.r = 0.35, radius
  r.n.position = Vector3(x, y, z)
  r.n.visible = true
end

function Fx:ambient(color, lava)
  local a = self.motes
  a.color_start = Color(color[1], color[2], color[3], 0.95)
  a.color_end = Color(color[1], color[2], color[3], 0)
  a.gravity = Vector3(0, lava and 0.55 or 0.02, 0)
  a:restart()
end

function Fx:clear()
  for _, r in ipairs(self.rings) do r.n.visible = false r.t = 0 end
end

function Fx:update(dt, x, y, z)
  self.motes.position = Vector3(x, y + 3, z)
  for _, r in ipairs(self.rings) do
    if r.t > 0 then
      r.t = r.t - dt
      local k = 1 - math.max(0, r.t) / 0.35
      local s = U.lerp(0.4, r.r, k)
      r.n.scale = Vector3(s, 1.6 * (1 - k) + 0.2, s)
      if r.t <= 0 then r.n.visible = false end
    end
  end
end

return Fx
