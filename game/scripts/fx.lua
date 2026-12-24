-- Кровь: брызги, лужи, следы, части тел
local U = load("res://scripts/util.lua")
local F = {}
local G
function F.init(g)
  G = g; F.dec, F.di, F.sp, F.si, F.pools, F.grow = {}, 1, {}, 1, {}, {}; F.track, F.jetT, F.follow = nil, nil, nil
  local function ps(o) local p = GPUParticles3D.new(); for k, v in pairs(o) do p[k] = v end; G.root:add_child(p); return p end
  for i = 1, 7 do
    F.sp[i] = {
      ps { emitting = false, one_shot = true, amount = 420, lifetime = 1.3, explosiveness = .82, randomness = .5, emission_shape = 1, emission_radius = .035, spread = .55, initial_velocity_min = 1.2, initial_velocity_max = 5.2, collide_floor = true, floor_height = .012, bounce = .05, friction = 6, draw_mode = 2, scale_start = .010, scale_end = .005, size_randomness = .8, color_start = Color(.09, .001, .002, 1), color_end = Color(.09, .002, .003, 1), emission_energy = 0 },
      ps { emitting = false, one_shot = true, amount = 46, lifetime = .5, explosiveness = .9, emission_shape = 1, emission_radius = .05, spread = .8, initial_velocity_min = .4, initial_velocity_max = 2.4, gravity = Vector3(0, -3, 0), damping = 3, draw_mode = 1, lit = true, scale_start = .10, scale_end = .34, color_start = Color(.22, .008, .008, .55), color_end = Color(.12, .004, .004, 0), emission_energy = 0 } }
  end
  F.jet = ps { emitting = false, amount = 900, lifetime = 1.1, emission_shape = 1, emission_radius = .02, spread = .16, direction = Vector3(0, 1, 0), initial_velocity_min = 1.8, initial_velocity_max = 3.6, collide_floor = true, floor_height = .012, bounce = .04, friction = 6, draw_mode = 2, scale_start = .011, scale_end = .007, size_randomness = .7, color_start = Color(.10, .001, .002, 1), color_end = Color(.10, .002, .003, 1), emission_energy = 0 }
  F.spark = ps { emitting = false, one_shot = true, amount = 220, lifetime = .8, explosiveness = .9, emission_shape = 1, emission_radius = .05, spread = 1.4, initial_velocity_min = 1, initial_velocity_max = 6, collide_floor = true, floor_height = .01, draw_mode = 0, scale_start = .02, scale_end = .006, stretch = .03, color_start = Color(1, .8, .45, 1), color_end = Color(1, .3, .05, 0), emission_energy = 9 }
  F.dust = ps { emitting = true, amount = 260, lifetime = 9, emission_shape = 2, emission_box = Vector3(9, 2.6, 9), spread = 3.1, initial_velocity_min = .01, initial_velocity_max = .06, gravity = Vector3(0, -.004, 0), turbulence = .04, draw_mode = 1, lit = true, scale_start = .007, scale_end = .007, color_start = Color(.8, .78, .7, .35), color_end = Color(.8, .78, .7, 0), emission_energy = 0 }
end
-- брызги из точки p в сторону d
function F.burst(p, d, k)
  k = k or 1; local s = F.sp[F.si]; F.si = F.si % #F.sp + 1; d = (d or Vector3(0, .6, 0))
  for i, q in ipairs(s) do q.position = p; q.direction = d:normalized(); q.initial_velocity_max = (i == 1 and 5.2 or 2.4) * k; q.scale_start = (i == 1 and .010 or .10) * (.7 + .3 * k); q.visible = true; q:restart(); q.emitting = true end
end
function F.sparks(p) F.spark.position = p; F.spark:restart(); F.spark.emitting = true end
function F.decal(tex, p, rot, w, h, alpha)
  local q = F.dec[F.di]
  if not q then q = MeshInstance3D.new(); q.mesh = 8; q.cast_shadow = false; q.transparency = 1; q.alpha_scissor_threshold = .42; q.roughness = .1; G.root:add_child(q); F.dec[F.di] = q end
  F.di = F.di % 110 + 1
  q.plane_size = Vector2(1, 1); q.albedo_texture = "res://tex/d_" .. tex .. ".png"; q.normal_texture = "res://tex/d_" .. tex .. "_n.jpg"; q.position = p; q.rotation = rot; q.scale = Vector3(w, h, 1); return q
end
F.n = 0
function F.floor(tex, x, z, w, rot, h) F.n = (F.n + 1) % 9; return F.decal(tex, Vector3(x, .012 + F.n * .0011, z), Vector3(-math.pi / 2, rot or randf_range(0, 6.28), 0), w, h or w) end
-- лужа, которая растёт
function F.pool(x, z, r, t) local q = F.floor("pool", x, z, .05); F.grow[#F.grow + 1] = { q = q, t = 0, T = t or 9, r = r }; F.pools[#F.pools + 1] = { x, z, r * .42, G.t }; if #F.pools > 30 then table.remove(F.pools, 1) end end
-- след на стене: луч из раны
function F.wall(p, d, w)
  local h = Physics.raycast(p, p + d:normalized() * 2.4, G.chars); if not h then return false end
  local n = h.normal; if math.abs(n.y) > .5 then return false end
  if n.x * n.x + n.z * n.z < .5 then return false end
  F.n = (F.n + 1) % 9; F.decal("wall", h.position + n * (.008 + F.n * .0012), Vector3(0, math.atan(n.x, n.z), 0), w or 1.1, w or 1.1); return true
end
-- полный удар: брызги + пол + стена
function F.hit(p, d, k)
  if F.splash then F.splash(p, d, k) end
  F.burst(p, d + Vector3(0, .35, 0), k); local f = Vector3(d.x, 0, d.z); f = f:length() > .01 and f:normalized() or Vector3(0, 0, 1)
  F.floor(U.pick("splat1", "splat2", "splat3", "splat4"), p.x + f.x * randf_range(.1, .7) * k, p.z + f.z * randf_range(.1, .7) * k, randf_range(.35, .7) * k)
  if k >= .8 then F.wall(p, Vector3(f.x + randf_range(-.4, .4), .05, f.z + randf_range(-.4, .4)), randf_range(.6, 1.1) * math.min(k, 1.5)) end
end
-- твёрдый кусок: голова, рука, мясо
function F.gib(file, p, vel, spin, r, rot)
  local b = RigidBody3D.new(); b.mass = 3; b.friction = 1; b.rolling_friction = .3; b.bounce = .12; b.angular_damp = 1.2; b.collision_layer = 8; b.collision_mask = 3
  local c = CollisionShape3D.new(); c.shape = 1; c.radius = r; b:add_child(c); local m = MeshInstance3D.new(); m.mesh = 9; m.mesh_file = file; b:add_child(m)
  b.position = p; if rot then b.rotation = rot end; G.root:add_child(b); b.linear_velocity = vel; b.angular_velocity = spin or Vector3(randf_range(-5, 5), randf_range(-5, 5), randf_range(-5, 5)); F.track = F.track or {}; F.track[#F.track + 1] = { b = b, t = 0, n = 0, r = r }; return b, m
end
function F.gibs(p, n, k) for i = 1, n do F.gib("res://models/gib" .. randi_range(1, 4) .. ".glb", p + Vector3(randf_range(-.05, .05), randf_range(-.05, .05), randf_range(-.05, .05)), Vector3(randf_range(-1.6, 1.6), randf_range(.6, 2.6), randf_range(-1.6, 1.6)) * (k or 1), nil, .025) end end
function F.fountain(p, t) F.jet.position = p; F.jet.visible = true; F.jet.emitting = true; F.jetT = t or 2.4 end
function F.step(dt, pp)
  for i = #F.grow, 1, -1 do local g = F.grow[i]; g.t = g.t + dt; local k = math.min(g.t / g.T, 1); local s = g.r * (1 - (1 - k) ^ 2.4); g.q.scale = Vector3(s, s, 1); if k >= 1 then table.remove(F.grow, i) end end
  if F.jetT then F.jetT = F.jetT - dt; F.jet.initial_velocity_max = 1.4 + 2.6 * math.abs(math.sin(G.t * 5.2)) * clamp(F.jetT, .2, 1); if F.follow then local q = F.follow(); if q then F.jet.position = q end end; if F.jetT <= 0 then F.jetT = nil; F.jet.emitting = false; F.follow = nil end end
  if F.track then for i = #F.track, 1, -1 do local g = F.track[i]; g.t = g.t + dt; g.n = g.n - dt; if is_instance_valid(g.b) and g.t < 3 then if g.n <= 0 and g.b.position.y < g.r + .06 and g.b.linear_velocity:length() > .4 then g.n = .13; F.floor(U.pick("splat1", "splat4"), g.b.position.x, g.b.position.z, randf_range(.12, .3)) end else if g.r > .05 and is_instance_valid(g.b) then F.pool(g.b.position.x, g.b.position.z, .5, 6) end; table.remove(F.track, i) end end end
  F.dust.position = Vector3(pp.x, 1.4, pp.z)
end
function F.in_pool(x, z) for _, p in ipairs(F.pools) do if (p[1] - x) ^ 2 + (p[2] - z) ^ 2 < p[3] ^ 2 and G.t - p[4] > 1.5 then return true end end end
return F
