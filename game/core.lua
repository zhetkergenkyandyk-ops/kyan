-- Общее: задачи-сопрограммы, звук, эффекты, взрывы.
local G = {cam = nil, world = nil, chars = {}, drones = {}, vol = 1, time = 0, auto = false, sup = 0, shake = 0, hurt = 0, sens = 1, diff = 1}
G.auto = (get_env("AUTO") or "") ~= ""
G.trace = {}; G.decals = {}
local rnd = math.random
function G.r(a, b) return a + (b - a) * rnd() end
function G.pick(t) return t[rnd(#t)] end
function G.flat(v) return Vector3(v.x, 0, v.z) end
function G.yawTo(a, b) return math.atan(-(b.x - a.x), -(b.z - a.z)) end
function G.gh(x, z) -- рельеф; у скрытого мира (тест без отрисовки) высоты нет, поэтому показываем его на время запроса
  local r = G.lvroot; if not r or not is_instance_valid(r) or r.visible then return ground_height(x, z) end
  r.visible = true; local h = ground_height(x, z); r.visible = false; return h
end
function G.gy(x, z, y) -- высота пола: луч вниз (дом, настил) или рельеф
  if y then local h = Physics.raycast(Vector3(x, y + 1.2, z), Vector3(x, y - 6, z), G.bodies()); if h then return h.position.y end end
  local g = G.gh(x, z); if not g or y then return g or 0 end
  -- точка внутри дома: пол приподнят над рельефом. Пол — это широкая ровная площадка, ящик или стол не считаются
  local h = Physics.raycast(Vector3(x, g + 2.1, z), Vector3(x, g + .06, z), G.bodies()); if h and h.normal.y > .9 then local n = 0
    for _, o in ipairs{{.5, 0}, {-.5, 0}, {0, .5}, {0, -.5}} do local q = Physics.raycast(Vector3(x + o[1], h.position.y + .4, z + o[2]), Vector3(x + o[1], h.position.y - .4, z + o[2]), G.bodies()); if q and math.abs(q.position.y - h.position.y) < .12 then n = n + 1 end end
    if n >= 3 then return h.position.y end end
  return g
end
function G.angd(a, b) local d = (b - a) % (2 * math.pi); if d > math.pi then d = d - 2 * math.pi end return d end
local function alive(n) return n ~= nil and is_instance_valid(n) end
G.alive = alive

-- ---------- задачи ----------
local tasks = {}
function G.task(f, ...) local a = {...}; local t = {co = coroutine.create(function() f(table.unpack(a)) end), t = 0}; tasks[#tasks + 1] = t; return t end
function G.W(s) coroutine.yield(s or 0) end
function G.until_(f, limit) local t = 0; while not f() do G.W(0); t = t + G.dt; if limit and t > limit then return false end end return true end
function G.killTasks() for _, t in ipairs(tasks) do t.dead = true end tasks = {} end
function G.runTasks(dt)
  G.dt = dt
  local list = tasks
  for _, t in ipairs(list) do
    if not t.dead then
      t.t = t.t - dt
      if t.t <= 0 then
        local ok, w = coroutine.resume(t.co)
        if not ok then print("ОШИБКА задачи: " .. tostring(w)); t.dead = true; G.failed = true
        elseif coroutine.status(t.co) == "dead" then t.dead = true
        else t.t = w or 0 end
      end
    end
  end
  if list == tasks then local k = {}; for _, t in ipairs(tasks) do if not t.dead then k[#k + 1] = t end end tasks = k end
end

-- ---------- звук ----------
local sfx = require("sfx/index")
local pool3, pool2, i3, i2 = {}, {}, 0, 0
function G.initAudio(root)
  for i = 1, 28 do local a = AudioStreamPlayer3D.new(); root:add_child(a); pool3[i] = a end
  for i = 1, 14 do local a = AudioStreamPlayer.new(); root:add_child(a); pool2[i] = a end
end
local function file(n) local v = sfx[n]; if not v then print("нет звука " .. n); return nil end return "res://sfx/" .. n .. (v > 1 and rnd(v) or "") .. ".wav" end
local function db(v) return 20 * math.log(math.max(v * G.vol, 0.0001), 10) end
G.db = db
function G.snd(n, v, p)
  local f = file(n); if not f then return end
  i2 = i2 % #pool2 + 1; local a = pool2[i2]; a.stream = f; a.volume_db = db(v or 1); a.pitch_scale = (p or 1) * G.r(.96, 1.04); a:play(); return a
end
function G.at(n, pos, v, unit, far, p)
  local f = file(n); if not f then return end
  i3 = i3 % #pool3 + 1; local a = pool3[i3]; a.position = pos; a.stream = f; a.volume_db = db(v or 1); a.unit_size = unit or 4; a.max_distance = far or 120; a.pitch_scale = (p or 1) * G.r(.94, 1.06); a:play(); return a
end
function G.loop(parent, n, v, unit, far)
  local a = unit and AudioStreamPlayer3D.new() or AudioStreamPlayer.new(); a.stream = file(n); a.loop = true; a.volume_db = db(v or 1); if unit then a.unit_size = unit; a.max_distance = far or 150 end
  parent:add_child(a); a:play(); return a
end

-- ---------- эффекты ----------
local fxroot
local temp = {}
function G.initFx(world) fxroot = Node3D.new(); fxroot.name = "FX"; world:add_child(fxroot); temp = {}; G.decals = {}; G.trace = {}; G.bits = {} end
function G.later(node, t) temp[#temp + 1] = {n = node, t = t} end
local function part(p, o)
  local g = GPUParticles3D.new(); g.position = p
  for k, v in pairs(o) do g[k] = v end
  return g
end
local function burst(pos, o, life) o.one_shot = true; o.explosiveness = o.explosiveness or 1; local g = part(pos, o); fxroot:add_child(g); G.later(g, (life or o.lifetime) + .4); return g end
G.burst, G.part = burst, part
local V, C = Vector3, Color
function G.dust(pos, n, k, col)
  burst(pos + n * .05, {amount = 14, lifetime = .9 * k, draw_mode = "Спрайты: дым и пыль", direction = n, spread = .5, initial_velocity_min = .8 * k, initial_velocity_max = 3.2 * k, gravity = V(0, -1.2, 0), damping = 2.5, scale_start = .08 * k, scale_end = .55 * k, color_start = col or C(.36, .30, .23, .55), color_end = C(.36, .31, .25, 0), emission_radius = .03, emission_energy = 1, softness = .3})
  burst(pos + n * .05, {amount = 8, lifetime = .7, draw_mode = "Спрайты: дым и пыль", softness = 0, direction = n, spread = .6, initial_velocity_min = 1.5 * k, initial_velocity_max = 5 * k, gravity = V(0, -9.8, 0), scale_start = .035 * k, scale_end = .02, color_start = C(.18, .14, .10), color_end = C(.18, .14, .10), emission_radius = .03, emission_energy = 0})
end
function G.blood(pos, n, k)
  k = k or 1
  burst(pos, {amount = 20, lifetime = .55, draw_mode = "Спрайты: дым и пыль", direction = n, spread = .55, initial_velocity_min = .5, initial_velocity_max = 3.2 * k, gravity = V(0, -6, 0), damping = 1.5, scale_start = .045, scale_end = .22 * k, color_start = C(.22, .01, .008, .85), color_end = C(.14, .005, .005, 0), emission_radius = .03, emission_energy = 0})
  burst(pos, {amount = 12, lifetime = .8, draw_mode = "Спрайты: дым и пыль", softness = 0, direction = n, spread = .7, initial_velocity_min = .8, initial_velocity_max = 3.5 * k, gravity = V(0, -9.8, 0), scale_start = .026, scale_end = .014, color_start = C(.18, .005, .005), color_end = C(.16, .0, .0), emission_radius = .03, emission_energy = 0})
end
function G.sparks(pos, n) burst(pos, {amount = 12, lifetime = .35, direction = n, spread = .7, initial_velocity_min = 3, initial_velocity_max = 9, gravity = V(0, -9.8, 0), scale_start = .018, scale_end = .004, color_start = C(1, .75, .35), color_end = C(1, .3, .05), emission_energy = 6, stretch = .04, emission_radius = .01}) end
-- пятна: воронки, пробоины, кровь на земле
function G.decal(tex, pos, n, size, keep)
  local m = MeshInstance3D.new(); m.mesh = "PlaneMesh"; m.plane_size = Vector2(size, size); m.albedo_texture = "res://tex/fx_" .. tex .. ".png"; m.transparency = 1; m.alpha_scissor_threshold = .45; m.roughness = tex == "blood" and .25 or .95; m.cast_shadow = false; m.cull_mode = "Выключено"
  m.position = pos + n * .015
  if n.y > .9 then m.rotation = V(0, rnd() * 6.28, 0) else local yaw = math.atan(n.x, n.z); m.rotation = V(math.acos(math.max(-1, math.min(1, n.y))), yaw, 0) end
  fxroot:add_child(m); local d = G.decals; d[#d + 1] = m; if #d > 70 and not keep then local o = table.remove(d, 1); if alive(o) then o:queue_free() end end
  return m
end
function G.pool(pos, size) local y = G.gy(pos.x, pos.z, pos.y); local m = G.decal("blood", V(pos.x, y, pos.z), V(0, 1, 0), size or .9); m.scale = V(.15, 1, .15); tween(m, "scale", V(1, 1, 1), 14, "out"); return m end
function G.tracer(a, b, green)
  local d = b - a; local L = d:length(); if L < 4 then return end d = d / L
  local m = MeshInstance3D.new(); m.mesh = "BoxMesh"; m.size = V(.018, .018, 2.6); m.shading_mode = "Без освещения"; m.albedo_color = green and C(.5, 1, .45) or C(1, .72, .38); m.emission = m.albedo_color; m.emission_energy = 7; m.cast_shadow = false
  m.position = a + d * 2; fxroot:add_child(m); m:look_at(b, V(0, 1, 0)); G.trace[#G.trace + 1] = {m = m, p = a, d = d, L = L - 2.6, s = 0}
end
function G.flash(pos, col, e, range, t) local l = OmniLight3D.new(); l.position = pos; l.light_color = col; l.light_energy = e; l.omni_range = range; fxroot:add_child(l); tween(l, "light_energy", 0, t or .08); G.later(l, (t or .08) + .02) end
function G.muzzle(pos, dir, k, aim) -- k — размер вспышки, aim — целимся: дым не должен закрывать прицел
  k = k or 1; G.flash(pos, C(1, .72, .4), 6 * k, 9, .05)
  burst(pos, {amount = 7, lifetime = .05, direction = dir, spread = .18, initial_velocity_min = 2, initial_velocity_max = 9, gravity = V(0, 0, 0), scale_start = .10 * k, scale_end = .03, color_start = C(1, .8, .5), color_end = C(1, .4, .1), emission_energy = 9, emission_radius = .01}, .1)
  burst(pos, {amount = 3, lifetime = .5, draw_mode = "Спрайты: дым и пыль", direction = dir, spread = .3, initial_velocity_min = .5, initial_velocity_max = 2, gravity = V(0, .5, 0), damping = 2, scale_start = .05, scale_end = .4 * k, color_start = C(.6, .6, .6, aim and .07 or .16), color_end = C(.6, .6, .6, 0), emission_radius = .01, emission_energy = 0})
end
function G.smoke(pos, k, col, parent)
  local g = part(pos, {amount = 90, lifetime = 7, draw_mode = "Спрайты: дым и пыль", direction = V(.25, 1, .05), spread = .16, initial_velocity_min = 1.2 * k, initial_velocity_max = 2.6 * k, gravity = V(.35, .1, .1), turbulence = 1.4, turbulence_size = 3, scale_start = .7 * k, scale_end = 4.2 * k, color_start = col or C(.045, .04, .038, .62), color_end = C(.16, .16, .16, 0), emission_radius = .5 * k, emission_energy = 0, softness = .8, spin = .4}); (parent or fxroot):add_child(g); return g
end
function G.fire(pos, k, parent)
  local n = Node3D.new(); n.position = pos; (parent or fxroot):add_child(n)
  n:add_child(part(V(0, 0, 0), {amount = 70, lifetime = .9, direction = V(0, 1, 0), spread = .22, initial_velocity_min = .8 * k, initial_velocity_max = 2.2 * k, gravity = V(0, 1.5, 0), turbulence = 2, turbulence_size = .8, scale_start = .36 * k, scale_end = .05, color_start = C(1, .52, .16, .8), color_end = C(.9, .12, .02, 0), emission_radius = .4 * k, emission_energy = 3.2}))
  local l = OmniLight3D.new(); l.position = V(0, .8 * k, 0); l.light_color = C(1, .5, .2); l.light_energy = 3 * k; l.omni_range = 9 * k; n:add_child(l); local f = LightFlicker3D.new(); l:add_child(f)
  G.smoke(V(0, .8 * k, 0), k * .8, nil, n); G.loop(n, "fire", .7, 3, 35); return n
end
-- ---------- обломки и гильзы: летят по баллистике, отскакивают, лежат, потом исчезают ----------
G.bits = {}
function G.bit(kind, pos, vel, size, life, snd)
  local m = MeshInstance3D.new(); m.mesh = "Файл glTF"; m.mesh_file = "res://models/" .. kind .. ".glb"; m.position = pos; m.rotation = V(G.r(0, 6), G.r(0, 6), G.r(0, 6)); m.scale = V(size, size, size); m.cast_shadow = size > .12; fxroot:add_child(m)
  local b = G.bits; b[#b + 1] = {m = m, p = pos, v = vel, w = V(G.r(-9, 9), G.r(-9, 9), G.r(-9, 9)), t = life or 8, s = size, snd = snd, f = 0}; if #b > 110 then local o = table.remove(b, 1); if alive(o.m) then o.m:queue_free() end end
end
function G.casing(p, v, shell) G.bit(shell and "hull" or "casing", p, v, 1, 9, true) end
local function bitsUpdate(dt)
  for i = #G.bits, 1, -1 do local b = G.bits[i]; b.t = b.t - dt
    if b.t <= 0 or not alive(b.m) then if alive(b.m) then b.m:queue_free() end; table.remove(G.bits, i)
    elseif not b.rest then
      b.v = V(b.v.x * (1 - .25 * dt), b.v.y - 9.8 * dt, b.v.z * (1 - .25 * dt)); local q = b.p + b.v * dt; b.f = b.f + 1
      if b.v.y < 0 and (b.s > .5 or b.f % 2 == 0 or b.v.y < -6) then local h = Physics.raycast(b.p + V(0, .05, 0), q - V(0, .02 + b.v.y * -dt, 0), G.bodies())
        if h then q = h.position + h.normal * .008; if b.v:length() > 1.6 and not b.hop then b.hop = true; b.v = V(b.v.x * .35, math.abs(b.v.y) * .25, b.v.z * .35); b.w = b.w * .5; if b.snd and G.floor == "conc" and G.cam and q:distance_to(G.cam.global_position) < 6 then G.at("casing", q, .35, 1.5, 12) end else b.rest = true end end end
      b.p = q; b.m.position = q; local r = b.m.rotation; if not b.rest then b.m.rotation = r + b.w * dt end; if q.y < -60 then b.t = 0 end end
  end
end
-- ---------- взрыв ----------
function G.boom(pos, power, opt)
  opt = opt or {}; local k = power
  local cp = G.cam and G.cam.global_position or pos; local d = cp:distance_to(pos)
  G.flash(pos + V(0, .6, 0), C(1, .7, .4), 60 * k, 26 * k, .16)
  local up = V(0, 1, 0); local air = opt.air; local dirt = opt.dirt or G.dirt or C(.105, .078, .055, 1); local function dc(k2, al) return C(dirt.r * k2, dirt.g * k2, dirt.b * k2, al) end; local snow = G.snowy
  -- вспышка: белое ядро и оранжевый огонь, быстро гаснет
  burst(pos + V(0, .3, 0), {amount = 10, lifetime = .09, direction = up, spread = 1, initial_velocity_min = 1, initial_velocity_max = 5 * k, gravity = V(0, 0, 0), scale_start = 1.5 * k, scale_end = .7 * k, color_start = C(1, .93, .78), color_end = C(1, .6, .25, 0), emission_radius = .2 * k, emission_energy = 16})
  burst(pos + V(0, .3, 0), {amount = 40, lifetime = .34, direction = up, spread = 1, initial_velocity_min = 3 * k, initial_velocity_max = 13 * k, gravity = V(0, 1, 0), damping = 5, scale_start = .85 * k, scale_end = .2, color_start = C(1, .66, .30), color_end = C(.55, .08, .01, 0), emission_radius = .3 * k, emission_energy = 7})
  if not air then k = k * 1.15 -- земляной столб: узкий, высокий, опадает комьями
    burst(pos + V(0, .1, 0), {amount = 70, lifetime = 2.3, draw_mode = "Спрайты: дым и пыль", direction = up, spread = .20, initial_velocity_min = 5 * k, initial_velocity_max = 17 * k, gravity = V(.2, -9, 0), damping = .5, scale_start = .35 * k, scale_end = 1.5 * k, size_randomness = .6, color_start = dc(1.15, .96), color_end = dc(1.8, 0), emission_radius = .35 * k, emission_energy = 0, softness = .3, spin = .8})
    burst(pos + V(0, .1, 0), {amount = 60, lifetime = 1.7, draw_mode = "Спрайты: дым и пыль", direction = up, spread = .62, initial_velocity_min = 5 * k, initial_velocity_max = 13 * k, gravity = V(0, -11, 0), damping = .3, scale_start = .16 * k, scale_end = .75 * k, size_randomness = .7, color_start = dc(.95, .97), color_end = dc(1.5, 0), emission_radius = .3 * k, emission_energy = 0, softness = .15, spin = 1})
    burst(pos + V(0, .2, 0), {amount = 80, lifetime = 2.2, draw_mode = "Спрайты: дым и пыль", direction = up, spread = .5, initial_velocity_min = 5 * k, initial_velocity_max = 18 * k, gravity = V(0, -9.8, 0), damping = .2, scale_start = .10 * k, scale_end = .07, size_randomness = .85, color_start = dc(.8, 1), color_end = dc(.8, .9), emission_radius = .4 * k, emission_energy = 0, softness = 0})
    if d < 60 then for i = 1, math.floor(16 * math.min(1.3, k)) do local a, e = G.r(0, 6.28), G.r(.12, .75); local sp = G.r(5, 15) * k; G.bit(G.pick(opt.bits or G.bitKinds or {"clod", "clod", "stone"}), pos + V(math.cos(a) * .3, .25, math.sin(a) * .3), V(math.cos(a) * e, 1, math.sin(a) * e) * sp, G.r(.05, .19) * k, G.r(5, 11)) end end
  end
  -- дым: сначала чёрный, потом бурый, долго висит и сносится ветром
  burst(pos + V(0, .4, 0), {amount = 46, lifetime = air and 3.2 or 6.5, draw_mode = "Спрайты: дым и пыль", direction = up, spread = .5, initial_velocity_min = 1.2 * k, initial_velocity_max = 8 * k, gravity = V(.45, .12, .1), damping = 1.9, turbulence = .8, turbulence_size = 3, scale_start = .7 * k, scale_end = 4.6 * k, size_randomness = .4, color_start = air and C(.05, .05, .052, .85) or C(.17, .145, .12, .86), color_end = C(.26, .24, .21, 0), emission_radius = .5 * k, emission_energy = 0, softness = .8, spin = .35})
  -- ударная волна: тонкое кольцо пыли по земле
  burst(pos + V(0, .08, 0), {amount = 54, lifetime = 1.9, draw_mode = "Спрайты: дым и пыль", direction = V(0, .12, 0), spread = 1, initial_velocity_min = 9 * k, initial_velocity_max = 17 * k, gravity = V(0, .1, 0), damping = 4.2, scale_start = .3 * k, scale_end = 2.4 * k, color_start = snow and C(.8, .83, .87, .5) or C(.34, .29, .23, .42), color_end = snow and C(.8, .83, .87, 0) or C(.40, .36, .31, 0), emission_radius = .4 * k, emission_energy = 0, softness = .8})
  burst(pos + V(0, .3, 0), {amount = 46, lifetime = .6, direction = up, spread = 1, initial_velocity_min = 10 * k, initial_velocity_max = 36 * k, gravity = V(0, -9.8, 0), scale_start = .035, scale_end = .01, color_start = C(1, .8, .4), color_end = C(1, .25, .05), emission_energy = 9, stretch = .06})
  if not opt.air then local g = G.gy(pos.x, pos.z, pos.y); if math.abs(g - pos.y) < 1.2 then G.decal("scorch", V(pos.x, g + .02, pos.z), V(0, 1, 0), 3.4 * k) end end
  G.task(function() G.W(d / 340); G.at(k > .8 and "boom_big" or "boom", pos, 1, 14 * k, 700); if d > 60 then G.at("boom_far", pos, .8, 60, 900) end end)
  G.shake = math.min(2.2, G.shake + 7 * k / (3 + d)); if d < 9 * k then G.ring = math.max(G.ring or 0, 1 - d / (10 * k)) end
  if opt.nodmg then return end
  local R = (opt.radius or 7) * k
  local hits = {}; for _, c in pairs(G.chars) do hits[#hits + 1] = c end; if G.pl then hits[#hits + 1] = G.pl end
  for _, c in ipairs(hits) do
    local p = c:center(); local q = p:distance_to(pos)
    if q < R and not c.dead then
      local h = Physics.raycast(pos + V(0, .35, 0), p, G.bodies()); local cover = h ~= nil and q > 1.6
      local dmg = (opt.dmg or 170) * (1 - q / R) ^ 1.2 * (cover and .12 or 1); if dmg > 4 then c:hit(dmg, (p - pos):normalized(), "blast", opt.by) end
    end
    if q < 25 and c.suppress then c:suppress(2.2 - q * .08) end
  end
  Physics.explode(pos, R, 260 * k, .5)
end
function G.bodies() if G._bt ~= G.time then G._bt = G.time; local t = {}; for _, c in pairs(G.chars) do if alive(c.n) then t[#t + 1] = c.n end end if G.pl and alive(G.pl.n) then t[#t + 1] = G.pl.n end G._b = t end return G._b end
-- обстрел: count разрывов вокруг центра (c — точка или функция)
function G.barrage(c, rad, count, gap, power, opt)
  return G.task(function()
    for i = 1, count do
      local p = type(c) == "function" and c() or c; local a, r = rnd() * 6.28, rad * math.sqrt(rnd()); if opt and opt.min then r = math.max(r, opt.min) end
      local x, z = p.x + math.cos(a) * r, p.z + math.sin(a) * r; local y = G.gh(x, z) or p.y
      G.task(function() G.at("whistle", V(x, y + 6, z), .8, 12, 160); G.W(1.15); G.boom(V(x, y + .1, z), power or 1.1, opt) end)
      G.W(gap * G.r(.5, 1.5))
    end
  end)
end
function G.updateFx(dt)
  G.time = G.time + dt
  for i = #temp, 1, -1 do local e = temp[i]; e.t = e.t - dt; if e.t <= 0 then if alive(e.n) then e.n:queue_free() end table.remove(temp, i) end end
  bitsUpdate(dt)
  for i = #G.trace, 1, -1 do local t = G.trace[i]; t.s = t.s + dt * 420; if t.s > t.L then t.m:queue_free(); table.remove(G.trace, i) else t.m.position = t.p + t.d * t.s end end
end
-- выстрел пулей: от a по направлению d; who — кто стрелял
function G.shoot(who, a, d, dmg, tracer, side, o) -- o: far — дальность, light — без пыли и пятен (дробь)
  o = o or {}; local far = a + d * (o.far or 400); local excl = {}; if who and who.n then excl[1] = who.n end
  if G.pl and side == G.pl.side and who ~= G.pl then excl[#excl + 1] = G.pl.n end
  local h = Physics.raycast(a, far, excl); local e = h and h.position or far
  if tracer then G.tracer(a, e, side == "ua") end
  -- свист мимо игрока
  if G.pl and who ~= G.pl and G.cam then
    local c = G.cam.global_position; local ab = e - a; local L2 = ab:length_squared(); if L2 > 1 then local t = math.max(0, math.min(1, (c - a):dot(ab) / L2)); local q = a + ab * t; local dd = q:distance_to(c); if t > .02 and dd < 2.2 then G.sup = math.min(1, G.sup + .16 * (1.4 - dd * .5) * (side == G.pl.side and .3 or 1)); G.at("whiz", q, .9, 2, 30) end end
  end
  if not h then return nil end
  local n = h.collider and G.chars[h.collider.name] or nil
  if G.pl and h.collider == G.pl.n then n = G.pl end
  if n then
    if n.side == side and n ~= G.pl then return h, n end
    G.blood(h.position, d * .5 - d * .9 + h.normal * .6); G.at("hit_flesh", h.position, .8, 2.5, 40)
    local rel = h.position.y - n.n.global_position.y; n:hit(dmg, d, rel > n.head and "head" or rel < .75 and "leg" or "body", who); return h, n
  end
  for _, dr in pairs(G.drones) do if dr.node == h.collider then dr:hit(dmg); return h, dr end end
  local tg = h.collider and G.targets and G.targets[h.collider.name]; if tg and tg.node == h.collider then G.dust(h.position, h.normal, .5, C(.5, .42, .3, .5)); G.at("hit_dirt", h.position, .5, 3, 60); tg:hit(dmg); return h, tg end
  local y = h.normal.y
  if o.light then return h, nil end
  G.dust(h.position, h.normal, .8); if y < .6 and rnd() < .5 then G.sparks(h.position, h.normal) end
  if h.position:distance_to(a) < 60 then G.decal("hole", h.position, h.normal, .09) end
  G.at(rnd() < .3 and "ricochet" or "hit_dirt", h.position, .7, 2.5, 50)
  for _, c in pairs(G.chars) do if c.side ~= side and c.suppress and c:center():distance_to(h.position) < 2.4 then c:suppress(.8) end end
  return h, nil
end
return G
