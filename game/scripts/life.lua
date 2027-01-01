-- Жизнь локации: звери, стаи, бабочки, лодки, шары, костры, пыль и листья в воздухе. На бой не влияет.
local W = require("res://scripts/world.lua")
local F = require("res://scripts/fx.lua")
local S = require("res://scripts/sim.lua")
local L = {density = 1}
local sin, cos, atan, sqrt, max, min, abs, floor, exp, pi, rnd = math.sin, math.cos, math.atan, math.sqrt, math.max, math.min, math.abs, math.floor, math.exp, math.pi, math.random
local V, C = Vector3, Color
local A, N = "res://assets/life/", "res://assets/nature/"

-- шаг зверя: м/с на метр длины, скорость анимации, отдых (с), насколько далеко отходит
local WALK = {bighorn = {.75, 1, 6, 13}, boar = {.75, 1, 5, 14}, rabbit = {2.4, 1, 5, 9}, horse = {.42, 1.5, 7, 16}}
local TURNS = {bear = .5, moose = .35, jaguar = .5, capybara = .4, fox = .6, horse2 = .35, croc = .12}      -- стоят на месте, изредка поворачиваются
local SWIM = {dolphin = {9.5, 4.4}, orca = {7, 8.5}, whale = {3.6, 19}, longship = {3.4, 1}}
-- что летает в воздухе вокруг камеры
local AIR = {
  pollen = {amount = 170, lifetime = 9, box = V(46, 16, 46), gravity = V(.25, -.03, .15), vel = .5, turb = 1.2, size = .05, col = C(1, 1, .9, .75), tex = nil, mode = 1, e = 1.1},
  firefly = {amount = 130, lifetime = 6, box = V(40, 12, 40), gravity = V(0, .02, 0), vel = .5, turb = 1.6, size = .055, col = C(1, .93, .45, .9), mode = 0, e = 3},
  spray = {amount = 150, lifetime = 5, box = V(46, 12, 46), gravity = V(1.4, -.12, .8), vel = 1.4, turb = 1.6, size = .045, col = C(1, 1, 1, .5), mode = 1, e = 1},
  dust = {amount = 190, lifetime = 7, box = V(50, 12, 50), gravity = V(1, -.02, .7), vel = 1.2, turb = 1.8, size = .05, col = C(1, .80, .55, .6), mode = 1, e = 1},
  leaves = {amount = 150, lifetime = 8, box = V(44, 14, 44), gravity = V(.7, -.95, .4), vel = .8, turb = 2, size = .30, col = C(1, .72, .25, 1), tex = "res://ui/p_leaf.png", mode = 1, e = .6, spin = 2.4},
}
local st                                                                                 -- всё, что живёт на текущей карте

local function mesh(p, file, x, y, z, s, ry, sh) return F.mk("MeshInstance3D", p, {mesh = 9, mesh_file = file, position = V(x, y, z), scale = V(s, s, s), rotation = V(0, ry or 0, 0), cast_shadow = sh ~= false}) end
local function beast(p, kind, s, anim) return F.mk("MeshInstance3D", p, {mesh = 9, mesh_file = A .. kind .. ".glb", scale = V(s, s, s), animation = anim, animation_autoplay = true, animation_loop = true, animation_blend = .25, animation_speed = .85 + rnd() * .3}) end
local function smoke(p, x, y, z, k, col) return F.mk("GPUParticles3D", p, {position = V(x, y, z), amount = 34, lifetime = 6.5, emission_shape = 1, emission_radius = .12 * k, direction = V(0, 1, 0), spread = .16, initial_velocity_min = 1.1, initial_velocity_max = 1.9,
  gravity = V(.32, .10, .2), turbulence = .5, draw_mode = 1, scale_start = .45 * k, scale_end = 2.6 * k, spin = .4, color_start = col or C(.82, .82, .84, .42), color_end = C(.86, .86, .88, 0), emission_energy = .7, lit = true}) end

local PROP = {}                                                                          -- что ещё нужно предмету, кроме модели
function PROP.cabin(p, x, y, z, yaw) local c, s = cos(yaw), sin(yaw); local a, b = -3.68, -.67; smoke(p, x + a * c + b * s, y + 9.5, z - a * s + b * c, 1); F.mk("OmniLight3D", p, {position = V(x, y + 3, z), light_color = C(1, .68, .34), light_energy = 5, omni_range = 9, shadow_enabled = false}) end
function PROP.campfire(p, x, y, z)
  smoke(p, x, y + 1.3, z, .7, C(.6, .6, .62, .3))
  F.mk("GPUParticles3D", p, {position = V(x, y + .25, z), amount = 70, lifetime = .8, emission_shape = 1, emission_radius = .30, direction = V(0, 1, 0), spread = .2, initial_velocity_min = .8, initial_velocity_max = 1.9, gravity = V(0, 1.2, 0), turbulence = 1.5, draw_mode = 0,
    scale_start = .42, scale_end = .05, color_start = C(1, .55, .16, .9), color_end = C(1, .18, .03, 0), emission_energy = 3.2})
  F.mk("GPUParticles3D", p, {position = V(x, y + .6, z), amount = 16, lifetime = 1.8, emission_shape = 1, emission_radius = .25, direction = V(0, 1, 0), spread = .4, initial_velocity_min = 1.4, initial_velocity_max = 3.2, gravity = V(.2, .3, .1), turbulence = 3, draw_mode = 0,
    scale_start = .05, scale_end = .01, color_start = C(1, .7, .3, 1), color_end = C(1, .3, .05, 0), emission_energy = 6})
  st.fires[#st.fires + 1] = {l = F.mk("OmniLight3D", p, {position = V(x, y + 1.1, z), light_color = C(1, .52, .2), light_energy = 8, omni_range = 11, shadow_enabled = false}), p = rnd() * 9}
end
function PROP.windpump(p, x, y, z, yaw, n) n.animation = "spin"; n.animation_autoplay = true; n.animation_loop = true end
for _, b in ipairs({"boat", "boat2", "canoe"}) do PROP[b] = function(_, x, y, z, yaw, n) st.boats[#st.boats + 1] = {n = n, x = x, z = z, yaw = yaw, p = rnd() * 6.28} end end

function L.build(node, id)
  st = nil; local ok, d = pcall(require, "res://maps/" .. id .. "_life.lua"); if not ok or type(d) ~= "table" then return end
  local p = F.mk("Node3D", node, {name = "Жизнь"}); st = {root = p, d = d, t = 0, cyc = 0, fires = {}, boats = {}, beasts = {}, fly = {}, perch = {}, sea = {}, flocks = {}, sky = {}, weeds = {}, devils = {}, skim = {}, bub = {}}
  for i = 1, 3 do st.bub[i] = F.mk("GPUParticles3D", p, {amount = 46, lifetime = 1.5, emission_shape = 1, emission_radius = .5, direction = V(0, 1, 0), spread = .8, initial_velocity_min = .4, initial_velocity_max = 1.6, gravity = V(0, 3.2, 0), turbulence = 1.5, draw_mode = 0, scale_start = .035, scale_end = .09, size_randomness = .7, color_start = C(.85, .97, 1, .55), color_end = C(.9, 1, 1, .1), emission_energy = .9, emitting = false}) end
  if not d.wired then d.wired = true; for _, o in ipairs(d.obs) do W.add_obs(o[1], o[2], o[3], o[4], o[5]) end end
  local k = L.density; local some = function(n) return n > 0 and max(1, floor(n * k + .5)) or 0 end
  for i, q in ipairs(d.still) do if k >= 1 or i % 2 == 0 or q[7] == 1 then mesh(p, N .. q[1] .. ".glb", q[2], q[3], q[4], q[6], q[5], q[7] == 1) end end
  for _, q in ipairs(d.things) do local n = mesh(p, A .. q[1] .. ".glb", q[2], q[3], q[4], q[6], q[5]); if PROP[q[1]] then PROP[q[1]](p, q[2], q[3], q[4], q[5], n) end end
  for _, h in ipairs(d.herds) do for _, q in ipairs(h[2]) do
    local n = beast(p, h[1], q[4], "idle"); st.beasts[#st.beasts + 1] = {n = n, k = h[1], x = q[1], z = q[2], hx = q[1], hz = q[2], yaw = q[3], s = q[4], t = 1 + rnd() * 9, m = "idle", a = "idle", sp = 0, vis = true}
  end end
  for _, q in ipairs(d.perch) do st.perch[#st.perch + 1] = {n = mesh(p, A .. "parrot.glb", q[1], q[2] - .12, q[3], 1.15, q[4]), yaw = q[4], to = q[4], t = rnd() * 6} end
  for _, q in ipairs(d.fly) do for i = 1, some(q[2]) do st.fly[#st.fly + 1] = {n = beast(p, q[1], q[1] == "morpho" and .85 or .72, "fly"), t = -1, ph = rnd() * 6.28, x = 0, y = 0, z = 0, yaw = 0, far = true} end end
  for _, q in ipairs(d.loops) do for i = 1, q[2] do local w = SWIM[q[1]]; local s = w[2] * (.88 + rnd() * .24)
    local n = q[1] == "longship" and mesh(p, A .. "longship.glb", 0, 0, 0, 1) or beast(p, q[1], s, "swim"); st.sea[#st.sea + 1] = {n = n, k = q[1], q = q, i = i, s = s, v = w[1], u = rnd() * .1 - i * s * 1.15 / q[5], off = (i % 2) * s * .55, ph = i * .9 + rnd() * .4, up = false} end end
  local by = max(W.map.bases[1].y, 10)
  for j, q in ipairs(d.flocks) do local f = {k = q[1], b = {}, a = j * 2.3 + rnd() * 6, r = 170 + j * 62, cx = (rnd() - .5) * 120, cz = (rnd() - .5) * 200, h = q[3], v = 10 + rnd() * 4, dir = j % 2 == 0 and 1 or -1, v_shape = q[1] == "mute_swan" or q[1] == "red_crane" or q[1] == "flamingo" or q[1] == "albatross", y = by + q[3]}
    local sp = S.WILD[q[1]] or 2; for i = 1, some(q[2]) do local s = sp * (.88 + rnd() * .2)
      local n = F.mk("MeshInstance3D", p, {mesh = 9, mesh_file = "res://assets/birds/" .. q[1] .. "_lo.glb", cast_shadow = false, scale = V(s, s, s), animation = "fly", animation_autoplay = true, animation_loop = true, animation_blend = .3, animation_speed = max(.8, min(2.4, (2.3 / sp) ^ 1.1)) * (.9 + rnd() * .2)})
      f.b[i] = {n = n, ph = rnd() * 6.28, ox = f.v_shape and (i // 2) * sp * 1.05 * (i % 2 == 0 and 1 or -1) or (rnd() - .5) * sp * 7, oy = f.v_shape and 0 or (rnd() - .5) * 6, oz = f.v_shape and (i // 2) * sp * 1.15 or (rnd() - .5) * sp * 7, px = 0, py = 0, pz = 0, yaw = 0, roll = 0} end
    st.flocks[j] = f end
  for i = 1, d.balloons do local a = i / d.balloons * 6.283 + rnd() * .5; local r = i % 3 == 0 and 80 + rnd() * 90 or 430 + rnd() * 160
    st.sky[i] = {n = mesh(p, A .. ({"balloon", "balloon2", "balloon3"})[i % 3 + 1] .. ".glb", 0, 0, 0, 1), a = a, r = r, h = r < 200 and by + 92 + rnd() * 25 or by + 45 + rnd() * 60, ph = rnd() * 6.28, yaw = rnd() * 6} end
  for i = 1, some(d.weeds) do st.weeds[i] = {n = mesh(p, A .. "tumbleweed.glb", 0, -90, 0, .8 + rnd() * .7), far = true, r = 0, ph = rnd() * 6.28, v = 4 + rnd() * 4} end
  for i = 1, d.devils do st.devils[i] = {x = 0, z = 0, far = true, ph = rnd() * 6, n = F.mk("GPUParticles3D", p, {amount = 150, lifetime = 3, emission_shape = 3, emission_radius = 1.2, direction = V(0, 1, 0), spread = .16, initial_velocity_min = 3, initial_velocity_max = 7, gravity = V(0, 1.2, 0), turbulence = 3.5,
    turbulence_size = 4, draw_mode = 1, scale_start = .9, scale_end = 3.4, spin = 2.4, color_start = C(.80, .52, .32, .30), color_end = C(.86, .62, .42, 0), emission_energy = .7, lit = true})} end
  local a = AIR[d.air]; if a then local t = {amount = floor(a.amount * max(.4, k)), lifetime = a.lifetime, emission_shape = 2, emission_box = a.box, spread = 3.1, initial_velocity_min = a.vel * .3, initial_velocity_max = a.vel, gravity = a.gravity, damping = .4, turbulence = a.turb, turbulence_size = 5, draw_mode = a.mode,
    scale_start = a.size, scale_end = a.size, size_randomness = .6, spin = a.spin or 0, color_start = a.col, color_end = C(a.col.r, a.col.g, a.col.b, 0), emission_energy = a.e, lit = a.mode == 1}; if a.tex then t.texture = a.tex end; st.air = F.mk("GPUParticles3D", p, t) end
  for i = 1, 4 do st.skim[i] = F.mk("GPUParticles3D", p, {amount = 70, lifetime = .8, emission_shape = 2, emission_box = V(1.1, .1, 1.1), direction = V(0, 1, 0), spread = .5, initial_velocity_min = 1.5, initial_velocity_max = 4.6, gravity = V(0, -9, 0), draw_mode = 1, scale_start = .10, scale_end = .34,
    color_start = C(1, 1, 1, .7), color_end = C(1, 1, 1, 0), emission_energy = .9, lit = true, emitting = false}) end
end

-- пузыри за птицей под водой и рыбьи косяки
local function under(dt)
  local k = 0
  for _, h in ipairs(S.heroes or {}) do if k < 3 and h.wet and not h.dead and h.y < -.6 then k = k + 1; local n = st.bub[k]; n.position = V(h.x, h.y, h.z); if not n.emitting then n.emitting = true end end end
  for i = k + 1, 3 do local n = st.bub[i]; if n.emitting then n.emitting = false end end
  for i, q in ipairs(S.fish or {}) do if q.n then local on = q.t <= S.t; if on ~= q.on then q.on = on; q.n.visible = on end; if on then q.a = (q.a or i) - dt * .42; q.n.rotation = V(0, q.a, 0); q.n.position = V(q.x + sin(st.t * .21 + i) * 2, q.y + sin(st.t * .5 + i * 2) * .35, q.z + cos(st.t * .17 + i) * 2) end end end
end

local function clear(x, z, r) local ax, _, az = W.collide(x, W.height(x, z) + 1.2, z, r); return abs(ax - x) + abs(az - z) < .05 end        -- нет камня или ствола
local function anim(b, a) if b.a ~= a then b.a = a; b.n.animation = a end end
local function place(b) local x, z = b.x, b.z; local y = W.height(x, z); local e = b.s * .36; local f = W.height(x - sin(b.yaw) * e, z - cos(b.yaw) * e) - W.height(x + sin(b.yaw) * e, z + cos(b.yaw) * e); b.n.position = V(x, y - .03 * b.s, z); b.n.rotation = V(atan(f, 2 * e), b.yaw, 0) end

local function beasts(dt, cx, cz)
  st.cyc = st.cyc + 1; local heroes = L.fight and S.heroes or {}
  for i, b in ipairs(st.beasts) do
    local dx, dz = b.x - cx, b.z - cz; local d2 = dx * dx + dz * dz
    if (i + st.cyc) % 5 == 0 or not b.set then local v = d2 < 190 * 190; if v ~= b.vis then b.vis = v; b.n.visible = v end; if not b.set then b.set = true; place(b) end end
    if d2 < 130 * 130 then
      local w = WALK[b.k]; b.t = b.t - dt
      if w and (i + st.cyc) % 6 == 0 then                                                  -- испуг: рядом низко пролетела птица
        for _, h in ipairs(heroes) do if not h.dead then local ex, ez = b.x - h.x, b.z - h.z; local r = ex * ex + ez * ez; if r < 170 and h.y - W.height(b.x, b.z) < 9 then b.m = "run"; b.t = 2.4 + rnd() * 1.6; b.ty = atan(-ex, -ez) + (rnd() - .5) * .7; break end end end
      end
      if b.m == "idle" then
        if b.t <= 0 then
          if w then b.m = "walk"; b.t = 3 + rnd() * 5; local a = rnd() * 6.28; local gx, gz = b.hx + sin(a) * w[4] * rnd(), b.hz + cos(a) * w[4] * rnd(); b.ty = atan(b.x - gx, b.z - gz)
          else b.t = 4 + rnd() * 9; b.ty = b.yaw + (rnd() - .5) * 2 * (TURNS[b.k] or 0); if b.k == "fox" then anim(b, rnd() < .35 and "sleep" or "idle") end end
        end
        if b.ty and not w then local q = (b.ty - b.yaw + pi) % (2 * pi) - pi; if abs(q) > .01 and b.a == "idle" then b.yaw = b.yaw + q * min(1, dt * .8); place(b) end end
      else
        local run = b.m == "run"; local v = b.s * w[1] * (run and 2.8 or 1); b.sp = b.sp + (v - b.sp) * min(1, dt * 4)
        local q = (b.ty - b.yaw + pi) % (2 * pi) - pi; b.yaw = b.yaw + q * min(1, dt * (run and 6 or 2.2)); local x, z = b.x - sin(b.yaw) * b.sp * dt, b.z - cos(b.yaw) * b.sp * dt
        local ah = W.height(x - sin(b.yaw) * b.s * .7, z - cos(b.yaw) * b.s * .7)
        if ah > .5 and abs(ah - W.height(x, z)) < b.s * .55 and clear(x, z, b.s * .3) then b.x, b.z = x, z else b.ty = b.yaw + 1.8 + rnd() end
        anim(b, "walk"); local as = w[2] * (run and 2.1 or 1); if b.as ~= as then b.as = as; b.n.animation_speed = as end; place(b)
        if b.t <= 0 then b.m = "idle"; b.t = w[3] * (.5 + rnd()); b.sp = 0; anim(b, "idle"); b.n.animation_speed = 1; b.as = nil; if run then b.hx, b.hz = b.x, b.z end end
      end
    end
  end
end

local function butterflies(dt, cx, cy, cz)
  local dr = W.floor(cx, cz)
  for _, b in ipairs(st.fly) do
    b.t = b.t - dt; local dx, dz = b.x - cx, b.z - cz
    if b.far or dx * dx + dz * dz > 46 * 46 then                                             -- улетела далеко: новая рядом с камерой
      if b.t <= 0 then b.t = .5 + rnd(); for _ = 1, 4 do local a, r = rnd() * 6.28, 9 + rnd() * 30; local x, z = cx + sin(a) * r, cz + cos(a) * r; if W.height(x, z) > .6 and abs(x) < W.LIMIT and abs(z) < W.LIMIT then b.x, b.z, b.hx, b.hz, b.far = x, z, x, z, false; b.y = W.height(x, z) + 1.5; b.n.visible = true; break end end
        if b.far then b.n.visible = false end end
    else
      local t = st.t + b.ph * 7; local a = sin(t * .7 + b.ph) * 1.6 + sin(t * 1.9) * 1.1; local hx, hz = b.hx - b.x, b.hz - b.z; if hx * hx + hz * hz > 60 then a = 0; b.ty = atan(-hx, -hz) else b.ty = (b.ty or b.yaw) + a * dt end
      local q = (b.ty - b.yaw + pi) % (2 * pi) - pi; b.yaw = b.yaw + q * min(1, dt * 5); local v = 1.7 + sin(t * 1.3) * .7; b.x, b.z = b.x - sin(b.yaw) * v * dt, b.z - cos(b.yaw) * v * dt
      local gy = W.floor(b.x, b.z) + 1.5 + sin(t * .8) * .9 + sin(t * 5.1) * .16; b.y = b.y + (gy - b.y) * min(1, dt * 3); local s = b.n.scale.x; b.n.position = V(b.x, b.y - .5 * s, b.z); b.n.rotation = V(.15 + sin(t * 5.1) * .15, b.yaw, sin(t * 2.3) * .25)
    end
  end
end

local function sea(dt, cx, cz)
  for _, b in ipairs(st.sea) do
    local q = b.q; local xc, zc, a, bb, t, dir = q[3], q[4], q[5], q[6], q[7], q[8]; local u = b.u; local du = sqrt((a * sin(u)) ^ 2 + (bb * cos(u)) ^ 2); b.u = u + b.v * dt / du; b.ph = b.ph + dt * (b.k == "dolphin" and 1.75 or b.k == "orca" and .75 or .32)
    local w = u * dir; local x, z = xc + a * cos(w) * cos(t) - bb * sin(w) * sin(t), zc + a * cos(w) * sin(t) + bb * sin(w) * cos(t); local vx, vz = (-a * sin(w) * cos(t) - bb * cos(w) * sin(t)) * dir, (-a * sin(w) * sin(t) + bb * cos(w) * cos(t)) * dir; local l = sqrt(vx * vx + vz * vz); vx, vz = vx / l, vz / l
    x, z = x + vz * b.off, z - vx * b.off; local yaw = atan(-vx, -vz); local s = b.s; local near = (x - cx) ^ 2 + (z - cz) ^ 2 < 200 * 200
    if b.k == "longship" then local k = st.t * .8; b.n.position = V(x, sin(k) * .18 - .1, z); b.n.rotation = V(sin(k * .9) * .035, yaw, sin(k * .7) * .05)
      if not b.w then b.w = F.mk("GPUParticles3D", st.root, {amount = 60, lifetime = 3, emission_shape = 2, emission_box = V(2.4, .1, 2.4), direction = V(0, 1, 0), spread = 1.4, initial_velocity_min = .2, initial_velocity_max = .8, gravity = V(0, -.3, 0), draw_mode = 1, scale_start = .5, scale_end = 1.6, color_start = C(1, 1, 1, .35), color_end = C(1, 1, 1, 0), emission_energy = .8, lit = true}) end
      b.w.position = V(x - vx * 6, .1, z - vz * 6)
    else
      local o = sin(b.ph); local hi, lo = b.k == "dolphin" and 2.7 or b.k == "orca" and 1.1 or .25, b.k == "dolphin" and 1.6 or b.k == "orca" and 2.2 or 4.5; local y = o > 0 and o * hi or o * lo; local rate = b.k == "dolphin" and 1.75 or b.k == "orca" and .75 or .32
      local p = atan(cos(b.ph) * rate * (o > 0 and hi or lo), b.v) * 1.15; b.n.position = V(x - sin(yaw) * sin(p) * .5 * s, y - .5 * s * cos(p), z - cos(yaw) * sin(p) * .5 * s); b.n.rotation = V(p, yaw, 0)
      if near then local up = o > 0; if up ~= b.up then b.up = up; if b.k == "whale" then if up then b.blow = .5 end else local e = s * .4; F.burst("splash", x + vx * (up and -e or e), .1, z + vz * (up and -e or e), C(.95, 1, 1), b.k == "dolphin" and .6 or 1); if (x - cx) ^ 2 + (z - cz) ^ 2 < 70 * 70 then F.snd("splash", x, 0, z, .35) end end end
        if b.blow then b.blow = b.blow - dt; if b.blow <= 0 then b.blow = nil; F.burst("splash", x + vx * s * .32, 1.2, z + vz * s * .32, C(1, 1, 1), 1.2); F.burst("smoke", x + vx * s * .32, 4, z + vz * s * .32, C(.95, .98, 1), .9) end end end
    end
  end
end

local function flocks(dt)
  local me = L.fight and S.player
  for _, f in ipairs(st.flocks) do
    f.a = f.a + f.v * dt / f.r * f.dir; local x, z = f.cx + cos(f.a) * f.r, f.cz + sin(f.a) * f.r * 1.15; local vx, vz = -sin(f.a) * f.dir, cos(f.a) * 1.15 * f.dir; local l = sqrt(vx * vx + vz * vz); vx, vz = vx / l, vz / l; local yaw = atan(-vx, -vz)
    f.g = f.g or f.y; local g = max(f.y, W.floor(x + vx * 25, z + vz * 25) + 26); f.g = f.g + (g - f.g) * min(1, dt * .5)
    for _, b in ipairs(f.b) do
      local t = st.t + b.ph * 3; local ox, oy, oz = b.ox, b.oy, b.oz; if not f.v_shape then ox, oy, oz = ox + sin(t * .55) * 4.5, oy + sin(t * .7 + 1) * 2.4, oz + cos(t * .43) * 4.5 else oy = sin(t * .8) * .5 end
      local px, py, pz = x - vx * oz - vz * ox + b.px, f.g + oy + b.py, z - vz * oz + vx * ox + b.pz
      if me and not me.dead then local dx, dy, dz = px - me.x, py - me.y, pz - me.z; local d = dx * dx + dy * dy + dz * dz; if d < 150 then d = sqrt(d) + .1; local k = (12.3 - d) * 2.6 * dt / d; b.px, b.py, b.pz = b.px + dx * k, b.py + dy * k, b.pz + dz * k end end
      local e = exp(-dt * .5); b.px, b.py, b.pz = b.px * e, b.py * e, b.pz * e; py = max(py, W.floor(px, pz) + 4)
      local mx, my, mz = px - (b.lx or px), py - (b.ly or py), pz - (b.lz or pz); b.lx, b.ly, b.lz = px, py, pz; local h = sqrt(mx * mx + mz * mz); local ty = h > .001 and atan(-mx, -mz) or yaw; local q = (ty - b.yaw + pi) % (2 * pi) - pi; b.yaw = b.yaw + q * min(1, dt * 5); b.roll = b.roll + (max(-.8, min(.8, q * 2.5)) - b.roll) * min(1, dt * 3)
      b.n.position = V(px, py, pz); b.n.rotation = V(h > .001 and max(-.5, min(.5, atan(my, h))) or 0, b.yaw, b.roll)
    end
  end
end

function L.step(dt, cam, fight)
  if not st or not is_instance_valid(st.root) then st = nil; return end
  L.fight = fight; local c = cam.position; local cx, cy, cz = c.x, c.y, c.z; st.t = st.t + dt; local t = st.t
  beasts(dt, cx, cz); butterflies(dt, cx, cy, cz); sea(dt, cx, cz); flocks(dt)
  for _, f in ipairs(st.fires) do f.l.light_energy = 7.5 + sin(t * 11 + f.p) * 1.3 + sin(t * 23 + f.p * 2) * .9 end
  for _, b in ipairs(st.boats) do b.n.position = V(b.x + sin(t * .21 + b.p) * .7, sin(t * .9 + b.p) * .07, b.z + cos(t * .17 + b.p) * .7); b.n.rotation = V(sin(t * .8 + b.p) * .03, b.yaw + sin(t * .13 + b.p) * .25, sin(t * 1.1 + b.p) * .05) end
  for _, b in ipairs(st.sky) do b.a = b.a + dt * 1.6 / b.r; b.n.position = V(cos(b.a) * b.r, b.h + sin(t * .13 + b.ph) * 5, sin(b.a) * b.r); b.n.rotation = V(sin(t * .4 + b.ph) * .02, b.yaw + t * .03, sin(t * .33 + b.ph) * .025) end
  for _, b in ipairs(st.perch) do b.t = b.t - dt; if b.t <= 0 then b.t = 1.5 + rnd() * 5; b.to = b.yaw + (rnd() - .5) * 1.6 end; local r = b.n.rotation; b.n.rotation = V(sin(t * 1.4 + b.yaw) * .05, r.y + (b.to - r.y) * min(1, dt * 9), 0) end
  for _, b in ipairs(st.weeds) do
    if b.far or (b.x - cx) ^ 2 + (b.z - cz) ^ 2 > 75 * 75 then local a = rnd() * 6.28; local r = 25 + rnd() * 45; local x, z = cx + sin(a) * r, cz + cos(a) * r; if abs(x) < W.LIMIT and abs(z) < W.LIMIT and W.height(x, z) > .5 then b.x, b.z, b.far, b.y, b.vy = x, z, false, W.height(x, z) + .5, 0 end
    else
      local g = .75 + .45 * sin(t * .37) + .25 * sin(t * 1.1 + b.ph); local v = b.v * g; local x, z = b.x + .82 * v * dt, b.z + (.57 + sin(t * .5 + b.ph) * .3) * v * dt; local h = W.height(x, z)
      if h > .3 and h - W.height(b.x, b.z) < v * dt * 1.4 and clear(x, z, .5) then b.x, b.z = x, z else b.x = b.x - .3 * v * dt; b.z = b.z + (b.ph > 3 and 1 or -1) * v * dt end
      b.vy = b.vy - 9 * dt; b.y = b.y + b.vy * dt; local gy = W.height(b.x, b.z) + .52; if b.y < gy then b.y = gy; b.vy = rnd() < .25 and 1.5 + rnd() * 2 * g or 0 end; b.r = b.r + v * dt * 1.6
      b.n.position = V(b.x, b.y, b.z); b.n.rotation = V(-b.r, .96 + pi, 0)
    end
  end
  for _, b in ipairs(st.devils) do
    if b.far or (b.x - cx) ^ 2 + (b.z - cz) ^ 2 > 130 * 130 then local a = rnd() * 6.28; local r = 45 + rnd() * 60; b.x, b.z = cx + sin(a) * r, cz + cos(a) * r; b.far = false; b.n:restart() end
    b.x, b.z = b.x + (2.2 + sin(t * .3 + b.ph) * 1.5) * dt, b.z + (1.4 + cos(t * .23 + b.ph) * 2) * dt; b.n.position = V(b.x + sin(t * 1.7) * .5, W.floor(b.x, b.z) + .3, b.z + cos(t * 1.7) * .5)
  end
  if st.air then st.air.position = V(cx, max(cy, W.floor(cx, cz) + 4), cz) end
  -- брызги за птицей, летящей над самой водой
  local k = 0
  if fight then under(dt); for _, h in ipairs(S.heroes or {}) do
    if k < 4 and not h.dead and h.y < 3 and h.y > -.1 and W.height(h.x, h.z) < -.3 and h.vx * h.vx + h.vz * h.vz > 70 then k = k + 1; local n = st.skim[k]; n.position = V(h.x - h.vx * .06, .1, h.z - h.vz * .06); if not n.emitting then n.emitting = true end; h.rip = (h.rip or 0) - dt; if h.rip <= 0 then h.rip = .3; F.wave(h.x, .08, h.z, 2.2 + h.span * .5, C(.9, .97, 1), .9, true) end end
  end end
  for i = k + 1, 4 do local n = st.skim[i]; if n.emitting then n.emitting = false end end
end

return L
