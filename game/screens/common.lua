-- общее для экранов меню: ночь, свет, камера
local U = require("scripts/util")

local C = {}

function C.night(root, o)
  o = o or {}
  local e = Node.new("WorldEnvironment")
  e.background_mode = 1
  e.background_color = o.sky or Color(0.012, 0.016, 0.028)
  e.ambient_light_source = 2
  e.ambient_light_color = Color(0.45, 0.55, 0.8)
  e.ambient_light_energy = (o.amb or 0.2) * 6
  e.tonemap_mode = 3
  e.ssao_enabled = true
  e.glow_enabled = true
  e.fog_enabled = true
  e.fog_light_color = o.fog or Color(0.03, 0.04, 0.06)
  e.fog_density = o.fogd or 0.02
  e.volumetric_fog_enabled = true
  e.volumetric_fog_density = (o.vfog or 0.012) * 0.5
  e.vignette = 0.45
  e.film_grain = 0.2
  e.adjustment_enabled = true
  e.adjustment_contrast = 1.08
  e.adjustment_saturation = 0.9
  root:add_child(e)
  return e
end

function C.camera(root, pos, target, fov)
  local c = Node.new("Camera3D")
  c.fov = fov or 55
  c.position = pos
  root:add_child(c)
  c:look_at(target)
  c.current = true
  return c
end

function C.moon(root, energy)
  local m = Node.new("DirectionalLight3D")
  m.rotation = Vector3(-0.7, 0.8, 0)
  m.light_color = Color(0.55, 0.65, 0.95)
  m.light_energy = (energy or 0.5) * 1.3
  m.shadow_enabled = true
  root:add_child(m)
end

return C
