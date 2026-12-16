-- Общие функции: звук, эффекты попаданий, следы пуль, поиск объектов.
local L = {}

-- корень текущей сцены (у любого объекта)
function L.root(node) return node:get_tree().root end

-- Звук. opts: vol (дБ), pitch, pos (Vector3 — тогда 3D), unit (расстояние полной громкости),
-- maxd (дальность), life (через сколько удалить, с), parent (к кому прикрепить вместо корня)
function L.snd(node, file, opts)
  opts = opts or {}
  local p
  if opts.pos then
    p = AudioStreamPlayer3D.new()
    p.unit_size = opts.unit or 6
    p.max_distance = opts.maxd or 220
  else
    p = AudioStreamPlayer.new()
  end
  p.stream = file
  p.volume_db = opts.vol or 0
  p.pitch_scale = opts.pitch or randf_range(0.96, 1.04)
  local parent = opts.parent or L.root(node)
  parent:add_child(p)
  if opts.pos then p.global_position = opts.pos end
  local lt = Lifetime.new(); lt.time = opts.life or 6; p:add_child(lt)
  p:play()
  return p
end

-- постоянный звук-петля (ветер, дрон, рация)
function L.loop(parent, file, vol, is3d)
  local p = is3d and AudioStreamPlayer3D.new() or AudioStreamPlayer.new()
  p.stream = file; p.volume_db = vol or 0; p.loop = true
  if is3d then p.unit_size = 8; p.max_distance = 160 end
  parent:add_child(p); p:play()
  return p
end

-- облачко пыли/крови/искр в точке попадания
-- kind: "dust" | "blood" | "spark" | "smoke"
function L.puff(node, pos, normal, kind)
  local g = GPUParticles3D.new()
  g.one_shot = true; g.explosiveness = 0.95; g.emitting = true
  g.direction = normal; g.spread = 30
  if kind == "blood" then
    g.amount = 26; g.lifetime = 0.6; g.draw_mode = 1
    g.initial_velocity_min = 0.6; g.initial_velocity_max = 2.4; g.gravity = Vector3(0, -6, 0)
    g.scale_start = 0.09; g.scale_end = 0.22
    g.color_start = Color(0.32, 0.02, 0.02, 0.95); g.color_end = Color(0.2, 0.01, 0.01, 0)
  elseif kind == "spark" then
    g.amount = 14; g.lifetime = 0.35; g.draw_mode = 0
    g.initial_velocity_min = 2; g.initial_velocity_max = 7; g.gravity = Vector3(0, -9, 0)
    g.scale_start = 0.025; g.scale_end = 0.005; g.stretch = 0.6
    g.color_start = Color(1, 0.75, 0.35, 1); g.color_end = Color(1, 0.3, 0.05, 0); g.emission_energy = 6
  elseif kind == "smoke" then
    g.amount = 40; g.lifetime = 3.5; g.draw_mode = 1; g.explosiveness = 0.8
    g.initial_velocity_min = 0.5; g.initial_velocity_max = 3; g.gravity = Vector3(0, 0.4, 0)
    g.scale_start = 0.8; g.scale_end = 3.0; g.spread = 70; g.turbulence = 0.6
    g.color_start = Color(0.22, 0.2, 0.18, 0.8); g.color_end = Color(0.3, 0.28, 0.26, 0)
  else
    g.amount = 22; g.lifetime = 1.1; g.draw_mode = 1
    g.initial_velocity_min = 0.4; g.initial_velocity_max = 2.2; g.gravity = Vector3(0, -2.5, 0)
    g.scale_start = 0.07; g.scale_end = 0.35; g.turbulence = 0.3
    g.color_start = Color(0.36, 0.31, 0.25, 0.85); g.color_end = Color(0.4, 0.36, 0.3, 0)
  end
  L.root(node):add_child(g)
  g.global_position = pos + normal * 0.03
  local lt = Lifetime.new(); lt.time = (kind == "smoke") and 5 or 2.5; g:add_child(lt)
  g:restart()
  return g
end

-- след пули: тёмный квадрат по нормали поверхности; не больше 80 штук
local decals = {}
function L.decal(node, pos, normal, size, col)
  local q = MeshInstance3D.new()
  q.mesh = "QuadMesh"; q.plane_size = Vector2(size or 0.07, size or 0.07)
  q.albedo_color = col or Color(0.03, 0.025, 0.02, 1); q.roughness = 1; q.cast_shadow = false
  L.root(node):add_child(q)
  q.global_position = pos + normal * 0.006
  if math.abs(normal.y) > 0.95 then q:look_at(pos - normal, Vector3(0, 0, 1)) else q:look_at(pos - normal) end
  q:rotate_object_local(Vector3(0, 0, 1), randf_range(0, 6.28))
  decals[#decals + 1] = q
  if #decals > 80 then local old = table.remove(decals, 1); if is_instance_valid(old) then old:queue_free() end end
end

-- вспышка выстрела у противника/союзника: короткая лампа
function L.flash(node, pos)
  local l = OmniLight3D.new(); l.light_color = Color(1, 0.7, 0.35, 1); l.light_energy = 3.5; l.omni_range = 6
  L.root(node):add_child(l); l.global_position = pos
  local lt = Lifetime.new(); lt.time = 0.05; l:add_child(lt)
end

-- случайный элемент массива
function L.pick(t) return t[randi_range(1, #t)] end

-- направление с разбросом (угол в радианах)
function L.spread(dir, ang)
  local up = math.abs(dir.y) > 0.9 and Vector3(1, 0, 0) or Vector3(0, 1, 0)
  local r = dir:cross(up):normalized()
  local u = r:cross(dir):normalized()
  local a = randf_range(0, 6.2832); local m = math.sqrt(randf()) * ang
  return (dir + r * (math.cos(a) * m) + u * (math.sin(a) * m)):normalized()
end

-- видно ли точку b из точки a (без препятствий); except — кого не учитывать
function L.los(a, b, except)
  local hit = Physics.raycast(a, b, except)
  if not hit then return true end
  return hit.distance >= (b - a):length() - 0.6, hit
end

-- плавное приближение (не зависит от частоты кадров)
function L.damp(a, b, rate, dt) return lerp(a, b, 1 - math.exp(-rate * dt)) end

return L
