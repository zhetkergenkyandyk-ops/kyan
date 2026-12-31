-- Кровь: брызги по направлению удара, капли долетают до земли и оставляют пятна, раны видны на самой птице, пятна подсыхают.
local W = require("res://scripts/world.lua")
local F = require("res://scripts/fx.lua")
local B = {on = true}
local sin, cos, atan, sqrt, max, min, abs, floor, pi, rnd = math.sin, math.cos, math.atan, math.sqrt, math.max, math.min, math.abs, math.floor, math.pi, math.random
local V, C = Vector3, Color
local D = "res://assets/blood/splat"
-- сколько пятен каждого вида держать: 1–2 обычные, 3 и 7 лужи, 4 и 6 мелкие, 5 косой мазок
local COUNT = {9, 9, 5, 12, 8, 14, 5}
local pool, spray, mist, drip, queue, live, root

local function decal(p, i, size) return F.mk("Decal3D", p, {shape = 0, albedo_texture = D .. i .. ".png", normal_texture = D .. i .. "_n.jpg", size = size, roughness = .6, metallic = 0, change_roughness = true, normal_strength = .3, normal_fade = .12, edge_fade = .25, visible = false}) end

function B.init(r)
  root = F.mk("Node3D", r, {name = "Кровь"}); pool, spray, mist, drip, queue, live = {}, {i = 0}, {i = 0}, {i = 0}, {}, {}
  if not B.on then return end
  for k, n in ipairs(COUNT) do pool[k] = {i = 0}; for i = 1, n do pool[k][i] = {n = decal(root, k, V(1, 3, 1))} end end
  for i = 1, 12 do spray[i] = F.mk("GPUParticles3D", root, {emitting = false, one_shot = true, position = V(0, -200, 0), amount = 60, lifetime = 1.1, explosiveness = .9, emission_shape = 1, emission_radius = .22, spread = .7, initial_velocity_min = 1.5, initial_velocity_max = 11, gravity = V(0, -13, 0), damping = .5,
    draw_mode = 1, texture = "res://ui/p_blood.png", scale_start = .11, scale_end = .06, size_randomness = .9, stretch = .03, spin = 0, color_start = C(.42, .36, .36, 1), color_end = C(.30, .26, .26, .95), emission_energy = .55, lit = true, collide_floor = true, bounce = 0, friction = 10}) end
  for i = 1, 6 do mist[i] = F.mk("GPUParticles3D", root, {emitting = false, one_shot = true, position = V(0, -200, 0), amount = 14, lifetime = .7, explosiveness = 1, emission_shape = 1, emission_radius = .25, spread = 1.1, initial_velocity_min = .6, initial_velocity_max = 3.2, gravity = V(0, -1.6, 0), damping = 2.5, turbulence = 1.5,
    draw_mode = 1, texture = "res://ui/p_bloodmist.png", scale_start = .5, scale_end = 1.5, spin = 1, color_start = C(.42, .34, .34, .30), color_end = C(.34, .28, .28, 0), emission_energy = .5, lit = true}) end
  for i = 1, 8 do drip[i] = F.mk("GPUParticles3D", root, {emitting = false, one_shot = true, position = V(0, -200, 0), amount = 4, lifetime = 2.2, explosiveness = .3, emission_shape = 1, emission_radius = .12, spread = .3, direction = V(0, -1, 0), initial_velocity_min = .1, initial_velocity_max = .8, gravity = V(0, -13, 0),
    draw_mode = 1, texture = "res://ui/p_blood.png", scale_start = .11, scale_end = .09, stretch = .03, color_start = C(.42, .36, .36, 1), color_end = C(.40, .34, .34, 1), emission_energy = .55, lit = true, collide_floor = true, bounce = 0, friction = 10}) end
end

local function take(p) p.i = p.i % #p + 1; return p[p.i] end
local function near(u, r) local c = F.cam and F.cam.position; if not c then return true end; return (c.x - u.x) ^ 2 + (c.y - u.y) ^ 2 + (c.z - u.z) ^ 2 < r * r end

-- пятно на земле: вид, место, размер, поворот
local function splat(k, x, z, s, yaw)
  local h = W.height(x, z)
  if h < .02 then F.wave(x, .06, z, s * .8, C(.55, .06, .05), 1.4, true); return end                  -- на воде — расходящийся красный круг
  local p = pool[k]; if not p or #p == 0 then return end
  local q = take(p); local n = q.n; q.t, q.s, q.grow = 0, s, (k == 3 or k == 7) and 1.6 or .12; q.x, q.y, q.z = x, h, z; live[q] = true
  -- проекция тонкая: пятно ложится на землю и не заливает птицу или зверя, что стоит на нём; на склоне толще
  local sl = max(abs(W.height(x + s * .5, z) - W.height(x - s * .5, z)), abs(W.height(x, z + s * .5) - W.height(x, z - s * .5))); q.hh = .36 + sl * 1.3 + s * .08
  n.position = V(x, h - .06, z); n.rotation = V(0, yaw or rnd() * 6.28, 0); n.opacity = 1; n.roughness = .6; n.modulate = C(.40, .13, .08, 1); n.size = V(s * .3, q.hh, s * .3); n.visible = true
end

-- капля летит от раны и падает: где и когда — считаем сразу
local function fly(x, y, z, vx, vy, vz, k, s)
  local t, h = 0, .05
  while t < 2.6 do
    vy = vy - 13 * h; x, y, z = x + vx * h, y + vy * h, z + vz * h; t = t + h
    if y <= W.floor(x, z) then queue[#queue + 1] = {t = t, k = k, x = x, z = z, s = s, yaw = k == 5 and atan(vx, vz) - pi / 2 or nil}; return end
  end
end

local function stain(u, n)                                                                 -- раны на птице: наклейки едут вместе с ней
  local v = u.vis; if not v then return end; v.stains = v.stains or {}
  local w = u.span or 1.6
  for i = 1, 3 do
    local d = v.stains[i]
    if i <= n and not d then
      d = decal(v.root, ({5, 2, 1})[i], V(w * ({.36, .30, .34})[i], w * .4, w * ({.36, .30, .34})[i])); d.position = V(w * ({.10, -.13, .22})[i], w * .05, w * ({-.06, .02, .05})[i]); d.rotation = V(0, i * 2.1, ({-.5, .6, .1})[i]); d.normal_fade = 0; d.edge_fade = .1; d.roughness = .6; d.modulate = C(.55, .2, .14, 1); v.stains[i] = d
    end
    if d and d.visible ~= (i <= n) then d.visible = i <= n end
  end
end

local function burst(u, dx, dy, dz, k)
  local n = take(spray); n.position = V(u.x, u.y, u.z); n.direction = V(dx, dy + .25, dz); n.scale_start = .11 * (.6 + k * .5); n.scale_end = .06 * (.6 + k * .5); n.initial_velocity_max = 7 + 5 * k; n.floor_height = W.floor(u.x, u.z) + .04; n:restart(); n.emitting = true
  if k > .45 then n = take(mist); n.position = V(u.x, u.y, u.z); n.direction = V(dx, dy + .2, dz); n.scale_start = .45 * (.5 + k * .6); n.scale_end = 1.3 * (.5 + k * .6); n:restart(); n.emitting = true end
end

function B.hit(u, src, dmg, o)
  if not B.on or not pool or #spray == 0 or o.burn or dmg < 4 then return end
  local now = B.t or 0; if now - (u.bld or -9) < .1 or not near(u, 95) then return end; u.bld = now
  local dx, dy, dz = 0, .3, 0; if src then dx, dy, dz = u.x - src.x, u.y - src.y, u.z - src.z; local l = sqrt(dx * dx + dy * dy + dz * dz) + .01; dx, dy, dz = dx / l, dy / l, dz / l end
  local k = min(1.7, .35 + dmg / 90 + (o.crit and .5 or 0)); burst(u, dx, dy, dz, k)
  for i = 1, k > 1 and 4 or k > .6 and 3 or 2 do local v = 2 + rnd() * 7 * k; fly(u.x, u.y, u.z, dx * v + (rnd() - .5) * 3 + (u.vx or 0) * .35, dy * v * .5 + rnd() * 2, dz * v + (rnd() - .5) * 3 + (u.vz or 0) * .35, i == 1 and (k > .8 and 5 or 2) or (i == 2 and 4 or 6), (i == 1 and 1.05 or .75) * (.55 + k * .5) * (.8 + rnd() * .5)) end
end

function B.kill(u)
  if not B.on or not pool or #spray == 0 or not near(u, 130) then return end
  local k = u.kind == "boss" and 3 or u.hero and 1.7 or .9
  burst(u, 0, .6, 0, k); if u.hero or u.kind == "boss" then burst(u, sin(u.yaw), .3, cos(u.yaw), k); burst(u, -sin(u.yaw), .3, -cos(u.yaw), k); u.stn = 3; stain(u, 3) end
  for i = 1, u.hero and 8 or u.kind == "boss" and 12 or 3 do local a, v = rnd() * 6.28, 1 + rnd() * 6 * k; fly(u.x, u.y, u.z, sin(a) * v + (u.vx or 0) * .4, rnd() * 5, cos(a) * v + (u.vz or 0) * .4, ({2, 4, 1, 6, 5, 4, 6})[i % 7 + 1], (.8 + rnd() * .9) * (.6 + k * .5)) end
end

function B.land(u) if B.on and pool and #spray > 0 and near(u, 130) then local s = (u.span or 1.4) * (u.kind == "boss" and .8 or 1.25); splat(1, u.x, u.z, s * 1.3); queue[#queue + 1] = {t = .35, k = u.hero and 7 or 3, x = u.x, z = u.z, s = s} end end        -- тело упало: брызги и лужа

function B.clean(u) if u.vis and u.vis.stains then for _, d in pairs(u.vis.stains) do d.visible = false end end end

function B.update(dt, S)
  B.t = (B.t or 0) + dt; if not pool then return end
  if B.on and #spray > 0 then
    for i = #queue, 1, -1 do local q = queue[i]; q.t = q.t - dt; if q.t <= 0 then table.remove(queue, i); splat(q.k, q.x, q.z, q.s, q.yaw) end end
    for _, h in ipairs(S.heroes or {}) do if not h.dead then
      local r = h.hp / h.maxhp; local n = r < .28 and 3 or r < .5 and 2 or r < .72 and 1 or 0; if h.stn ~= n then h.stn = n; stain(h, n) end
      if r < .4 then h.drip = (h.drip or .5) - dt; if h.drip <= 0 then h.drip = .22 + r * 1.3 * (.6 + rnd()); if near(h, 70) and h.y - W.floor(h.x, h.z) < 45 then                  -- тяжело ранена: капает на лету
        local p = take(drip); p.position = V(h.x, h.y - .2, h.z); p.floor_height = W.floor(h.x, h.z) + .04; p:restart(); p.emitting = true; fly(h.x, h.y - .2, h.z, h.vx * .3, h.vy * .3, h.vz * .3, 6, .5 + rnd() * .5) end end end end end
  end
  for q in pairs(live) do                                                                   -- растекается, сохнет, темнеет, исчезает
    q.t = q.t + dt; local n, t = q.n, q.t
    if t < q.grow + .2 then local g = min(1, .3 + .7 * (t / q.grow) ^ .5); n.size = V(q.s * g, q.hh, q.s * g)
    elseif t > 46 then n.visible = false; live[q] = nil
    elseif t - (q.u or 0) > .5 or t < (q.u or 0) then q.u = t; local d = min(1, t / 22); n.roughness = .6 + .3 * d; local c = .40 - .18 * d; n.modulate = C(c, c * (.33 + .25 * d), c * (.2 + .2 * d), 1); n.opacity = t > 40 and max(0, 1 - (t - 40) / 6) or 1 end
  end
end

function B.reset() pool, queue, live = nil, {}, {} end
return B
