-- Эффекты: частицы, снаряды, волны, звук. Всё берётся из запасов, созданных при загрузке боя, — в бою ничего не создаётся.
local F = {}
local root, cam
local rnd = math.random
local V, C = Vector3, Color

-- вид частиц: свойства GPUParticles3D
local KIND = {
  feathers = {n = 10, amount = 26, lifetime = 1.6, explosiveness = 1, emission_shape = 1, emission_radius = .3, spread = 3.1, initial_velocity_min = 2, initial_velocity_max = 7, gravity = V(0, -3.2, 0), damping = 2.4,
    turbulence = 2.5, draw_mode = 1, texture = "res://ui/p_feather.png", scale_start = .21, scale_end = .16, spin = 5, emission_energy = .25, lit = true},
  spark = {n = 14, amount = 34, lifetime = .5, explosiveness = 1, emission_shape = 1, emission_radius = .15, spread = 3.1, initial_velocity_min = 5, initial_velocity_max = 15, gravity = V(0, -5, 0), damping = 4,
    draw_mode = 0, scale_start = .075, scale_end = .015, emission_energy = 5, stretch = .05},
  burst = {n = 10, amount = 120, lifetime = .9, explosiveness = 1, emission_shape = 1, emission_radius = .8, spread = 3.1, initial_velocity_min = 7, initial_velocity_max = 20, gravity = V(0, -2, 0), damping = 3.2,
    turbulence = 2, draw_mode = 0, scale_start = .15, scale_end = .02, emission_energy = 4.5, stretch = .035},
  smoke = {n = 8, amount = 40, lifetime = 1.6, explosiveness = 1, emission_shape = 1, emission_radius = 1.4, spread = 3.1, initial_velocity_min = 1.5, initial_velocity_max = 5, gravity = V(0, .6, 0), damping = 2,
    turbulence = 1, draw_mode = 1, scale_start = 1.2, scale_end = 3.4, emission_energy = .5, lit = true},
  splash = {n = 6, amount = 160, lifetime = 1.2, explosiveness = .95, emission_shape = 1, emission_radius = 1.2, spread = .9, initial_velocity_min = 6, initial_velocity_max = 19, gravity = V(0, -17, 0), damping = .6,
    draw_mode = 1, scale_start = .22, scale_end = .5, emission_energy = .8, lit = true},
  snow = {n = 5, amount = 320, lifetime = 1.3, explosiveness = .9, emission_shape = 1, emission_radius = 1.4, spread = 3.1, initial_velocity_min = 4, initial_velocity_max = 15, gravity = V(0, -2, 0), damping = 2.4,
    turbulence = 4, draw_mode = 1, texture = "res://ui/p_snow.png", scale_start = .13, scale_end = .07, size_randomness = .7, spin = 4, emission_energy = .9, lit = true},
  leaves = {n = 5, amount = 50, lifetime = 1.8, explosiveness = 1, emission_shape = 1, emission_radius = 1, spread = 3.1, initial_velocity_min = 3, initial_velocity_max = 9, gravity = V(0, -3, 0), damping = 2,
    turbulence = 5, draw_mode = 1, texture = "res://ui/p_leaf.png", scale_start = .42, scale_end = .3, spin = 6, emission_energy = .5, lit = true},
  flame = {n = 6, amount = 130, lifetime = .8, explosiveness = .75, emission_shape = 1, emission_radius = .5, spread = .42, initial_velocity_min = 14, initial_velocity_max = 27, gravity = V(0, 3, 0), damping = 1.6,
    turbulence = 4, draw_mode = 0, scale_start = .25, scale_end = 1.1, emission_energy = 3.5},
  rise = {n = 10, amount = 46, lifetime = 1.3, explosiveness = .55, emission_shape = 1, emission_radius = 1.3, spread = .35, initial_velocity_min = 1.5, initial_velocity_max = 4, gravity = V(0, 1.5, 0),
    draw_mode = 0, scale_start = .17, scale_end = .03, emission_energy = 4},
}

local pools, sounds, ui_sounds, waves, trails, beams = {}, {}, {}, {}, {}, {}
F.volume, F.music = 1, .6

local function mk(t, parent, p)
  local n = Node.new(t, t); for k, v in pairs(p) do n[k] = v end
  parent:add_child(n); return n
end
F.mk = mk

function F.init(r, camera)
  root, cam = mk("Node3D", r, {name = "Эффекты"}), camera; F.cam = camera
  pools, sounds, waves, trails, beams = {}, {}, {}, {}, {}
  for k, d in pairs(KIND) do
    local p = {i = 0}
    for i = 1, d.n do
      local t = {emitting = false, one_shot = true, position = V(0, -200, 0)}
      for a, b in pairs(d) do if a ~= "n" then t[a] = b end end
      p[i] = mk("GPUParticles3D", root, t)
    end
    pools[k] = p
  end
  for i = 1, 26 do sounds[i] = mk("AudioStreamPlayer3D", root, {unit_size = 13, max_distance = 190}) end
  sounds.i = 0
  for i = 1, 14 do                                                                -- расходящиеся кольца
    waves[i] = mk("MeshInstance3D", root, {mesh = 7, inner_radius = .478, outer_radius = .5, visible = false, shading_mode = 0, transparency = 2, cull_mode = 2, cast_shadow = false, emission_energy = 1.5})
  end
  waves.i = 0
  F.live = {}
end

function F.sound_init(r)
  if #ui_sounds > 0 and is_instance_valid(ui_sounds[1]) then return end
  ui_sounds = {i = 0}
  for i = 1, 8 do ui_sounds[i] = mk("AudioStreamPlayer", r, {}) end
end

local function db(v) return v <= .001 and -80 or 20 * math.log(v, 10) end
F.db = db

function F.ui(name, vol, pitch)
  if #ui_sounds == 0 or F.volume <= 0 then return end
  ui_sounds.i = ui_sounds.i % 8 + 1; local s = ui_sounds[ui_sounds.i]
  s.stream = "res://audio/" .. name .. ".ogg"; s.volume_db = db((vol or .6) * F.volume); s.pitch_scale = pitch or 1; s:play()
end

function F.snd(name, x, y, z, vol, pitch)
  if #sounds == 0 or F.volume <= 0 or F.mute then return end
  local c = cam and cam.position
  if c then local dx, dy, dz = c.x - x, c.y - y, c.z - z; if dx * dx + dy * dy + dz * dz > 150 * 150 then return end end
  sounds.i = sounds.i % 26 + 1; local s = sounds[sounds.i]
  s.stream = "res://audio/" .. name .. ".ogg"; s.position = V(x, y, z); s.volume_db = db((vol or .8) * F.volume * (F.deaf and .45 or 1)); s.pitch_scale = (pitch or 1) * (.94 + rnd() * .12) * (F.deaf and .72 or 1); s:play()
end

local function far(x, y, z)
  local c = cam and cam.position; if not c then return false end
  local dx, dy, dz = c.x - x, c.y - y, c.z - z; return dx * dx + dy * dy + dz * dz > 170 * 170
end

-- вспышка частиц: вид, место, цвет, размер, направление
function F.burst(kind, x, y, z, col, scale, dir)
  local p = pools[kind]; if not p or far(x, y, z) then return end
  p.i = p.i % #p + 1; local n, d = p[p.i], KIND[kind]; scale = scale or 1; col = col or C(1, .85, .5)
  if kind == "feathers" then local g = (col.r + col.g + col.b) / 3; col = C((col.r * .35 + g * .65) * .8, (col.g * .35 + g * .65) * .76, (col.b * .35 + g * .65) * .72) end   -- настоящий пух неяркий
  n.position = V(x, y, z); n.scale_start = d.scale_start * scale; n.scale_end = d.scale_end * scale
  n.initial_velocity_max = d.initial_velocity_max * (.5 + .5 * scale)
  n.color_start = C(col.r, col.g, col.b, .95); n.color_end = C(col.r * .8, col.g * .8, col.b * .8, 0)
  if dir then n.direction = dir end
  n:restart(); n.emitting = true
end

-- расходящееся кольцо до радиуса r, лицом к камере; flat — лежит вдоль земли
function F.wave(x, y, z, r, col, sec, flat)
  if #waves == 0 or far(x, y, z) then return end
  waves.i = waves.i % #waves + 1; local n = waves[waves.i]
  F.live[n] = {t = 0, d = sec or .5, r = r, c = col or C(1, .9, .6), flat = flat}
  if flat then n.rotation = V(0, 0, 0)
  else
    local dx, dy, dz = cam.position.x - x, cam.position.y - y, cam.position.z - z; local l = math.sqrt(dx * dx + dy * dy + dz * dz) + .001
    n.rotation = V(math.acos(dy / l), math.atan(dx, dz), 0)
  end
  n.position = V(x, y, z); n.scale = V(.1, .1, .1); n.visible = true
end

function F.update(dt)
  for n, w in pairs(F.live) do
    w.t = w.t + dt; local k = w.t / w.d
    if k >= 1 then n.visible = false; F.live[n] = nil
    else
      local e = 1 - (1 - k) ^ 3; local s = w.r * 2 * e; n.scale = V(s, s, s)
      n.albedo_color = C(w.c.r, w.c.g, w.c.b, (w.r > 9 and .45 or .75) * (1 - k) ^ 1.3); n.emission = C(w.c.r, w.c.g, w.c.b)
    end
  end
end

-- снаряд: светящееся ядро с хвостом частиц
local free = {}
function F.shot(col, size, model)
  local s
  local key = model or "orb"; free[key] = free[key] or {}
  local f = free[key]
  while #f > 0 and not s do s = table.remove(f); if not is_instance_valid(s.n) then s = nil end end
  if not s then
    s = {key = key}; s.n = mk("Node3D", root, {})
    if model then s.m = mk("MeshInstance3D", s.n, {mesh = 9, mesh_file = model})
    else s.m = mk("MeshInstance3D", s.n, {mesh = 2, cast_shadow = false, emission_energy = 4}) end
    s.p = mk("GPUParticles3D", s.n, {amount = 46, lifetime = .45, one_shot = false, emission_shape = 1, emission_radius = .08, spread = 3.1, initial_velocity_min = .2, initial_velocity_max = 1.2, gravity = V(0, 0, 0), draw_mode = 0,
      scale_start = .26, scale_end = .02, emission_energy = 3.5, emitting = false})
  end
  size = size or 1
  if not model then s.m.albedo_color = col; s.m.emission = col; s.m.scale = V(.22, .22, .7) * size end
  s.p.color_start = C(col.r, col.g, col.b, .9); s.p.color_end = C(col.r, col.g, col.b, 0); s.p.scale_start = .26 * size
  s.n.visible = true; s.p.emitting = true; return s
end
function F.unshot(s)
  if not is_instance_valid(s.n) then return end
  s.p.emitting = false; s.n.visible = false; s.n.position = V(0, -300, 0); local f = free[s.key]; f[#f + 1] = s
end
function F.reset() free = {}; F.live = {}; sounds = {}; pools = {} end

return F
