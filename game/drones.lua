-- Дроны: вражеские FPV-камикадзе, «мавик» со сбросом, управление своим FPV и разведчиком.
local G = require("core")
local D = {}
local V, C = Vector3, Color
local id = 0
local function model(parent, f, p, r) local m = MeshInstance3D.new(); m.mesh = "Файл glTF"; m.mesh_file = "res://models/" .. f .. ".glb"; if p then m.position = p end if r then m.rotation = r end parent:add_child(m); return m end
local function build(kind)
  id = id + 1; local n = StaticBody3D.new(); n.name = "drone" .. id; n.collision_layer = 16; local cs = CollisionShape3D.new(); cs.shape = "SphereShape3D"; cs.radius = kind == "fpv" and .34 or .3; n:add_child(cs); G.world:add_child(n)
  local b = Node3D.new(); n:add_child(b); model(b, kind); local props = {}
  local P = kind == "fpv" and {{.128, .045, .120}, {-.128, .045, .120}, {.128, .045, -.120}, {-.128, .045, -.120}} or {{.170, .045, -.153}, {-.170, .045, -.153}, {.170, .017, .168}, {-.170, .017, .168}}
  for i, q in ipairs(P) do props[i] = model(b, "prop", V(q[1], q[2], q[3])); if kind ~= "fpv" then props[i].scale = V(1.15, 1, 1.15) end; props[i].cast_shadow = false end
  return n, b, props
end
D.build = build
local function spin(d, dt) d.sp = (d.sp or 0) + dt * 90; for i, p in ipairs(d.props) do p.rotation = V(0, d.sp * (i % 2 == 0 and 1 or -1) + i, 0) end end
local B = {}; B.__index = B
function B:free() G.drones[self.node.name] = nil; if G.alive(self.node) then self.node:queue_free() end self.gone = true end
function B:pos() return self.node.position end
function B:hit(dmg) if self.gone then return end self.hp = self.hp - dmg; if self.hp <= 0 then local p = self:pos(); if self.kind == "fpv" then G.boom(p, .7, {dmg = 90, radius = 6, air = true}) else G.sparks(p, V(0, 1, 0)); G.at("crash", p, .8, 6, 90) end; self.shot = true; self:free(); if self.onDown then self.onDown(true) end end end
-- FPV-охотник: ищет игрока, пикирует. Можно сбить или спрятаться под накатом.
function D.hunter(from, o)
  o = o or {}; local n, b, pr = build("fpv"); n.position = from; local d = setmetatable({node = n, body = b, props = pr, kind = "fpv", hp = 30, v = V(0, 0, 0), st = "search", t = 0, o = o, spd = o.speed or 13}, B); d.snd = G.loop(n, "fpv", 1, 7, 260); G.drones[n.name] = d; if G.hud then G.hud.tip("Дрон! Сбейте или спрячьтесь под накат", 5, "drone") end return d
end
function D.mavic(at, o) o = o or {}; local n, b, pr = build("mavic"); n.position = at; local d = setmetatable({node = n, body = b, props = pr, kind = "mavic", hp = 25, v = V(0, 0, 0), t = 0, o = o, drop = o.drop or 3, cd = o.first or 6}, B); d.snd = G.loop(n, "mavic", .8, 5, 120); G.drones[n.name] = d; return d end
-- учебная мишень: летает восьмёркой и никого не трогает
function D.dummy(at, k) local n, b, pr = build("fpv"); n.position = at; local d = setmetatable({node = n, body = b, props = pr, kind = "dummy", hp = 15, v = V(0, 0, 0), t = k or 0, o = {}, at = at}, B); d.snd = G.loop(n, "fpv", .8, 6, 160); G.drones[n.name] = d; return d end
function D.update(dt)
  for _, d in pairs(G.drones) do
    if not d.gone and G.alive(d.node) then
      spin(d, dt); d.t = d.t + dt; local p = d:pos(); local tg = d.o.target and d.o.target() or (G.pl and G.pl:center()) or p
      if d.kind == "dummy" then local a = d.t * .9; local q = d.at + V(math.sin(a) * 5, math.sin(a * 2.1) * 1.1, math.sin(a * 2) * 2); d.v = (q - p) / math.max(dt, .001); d.node.position = q; d.body.rotation = V(-.2, math.atan(-d.v.x, -d.v.z), math.sin(a) * .2)
      elseif d.kind == "fpv" then
        local to = tg - p; local L = to:length(); local see = Physics.raycast(p, tg, G.bodies()) == nil and L < 90 and not (G.pl and G.pl.ghost)
        if d.st == "search" then
          local a = d.t * .5; local w = tg + V(math.cos(a) * 16, 11 + math.sin(d.t) * 2, math.sin(a) * 16); if L > 40 then w = tg + V(0, 14, 0) end
          local q = w - p; d.v = d.v + (q:normalized() * d.spd * .8 - d.v) * math.min(1, dt * 1.6); if see and L < 38 and d.t > (d.o.wait or 3) then d.look = (d.look or 0) + dt; if d.look > 1.1 then d.st = "dive"; d.dt = 0; G.at("fpv_dive", p, 1, 12, 300) end else d.look = 0 end
          if d.t > (d.o.life or 55) then d.st = "leave" end
        elseif d.st == "dive" then
          d.dt = d.dt + dt; if see then d.aim = tg end; local q = (d.aim or tg) - p; d.v = d.v + (q:normalized() * d.spd * 1.35 - d.v) * math.min(1, dt * 2.6)
          local h = Physics.raycast(p, p + d.v:normalized() * (d.v:length() * dt + .5), {d.node}); if q:length() < 1.1 or h or d.dt > 7 then G.boom(p, .85, {dmg = d.o.dmg or 150, radius = 6.5}); d:free(); if d.onDown then d.onDown(false) end end
        else d.v = d.v + (V(0, 6, -14) - d.v) * dt; if d.t > (d.o.life or 55) + 8 then d:free() end end
        if not d.gone then local np = p + d.v * dt; local g = G.gh(np.x, np.z) or -99; if np.y < g + .35 then np.y = g + .35 end; d.node.position = np; local y = math.atan(-d.v.x, -d.v.z); d.body.rotation = V(math.max(-.9, -d.v:length() * .045), y, math.sin(d.t * 3) * .08) end
      else
        local w = V(tg.x + math.sin(d.t * .35) * 2.2, tg.y + (d.o.alt or 24), tg.z + math.cos(d.t * .27) * 2.2); local q = w - p; local L = q:length(); d.v = d.v + ((L > .01 and q / L or q) * math.min(9, L * .8) - d.v) * math.min(1, dt * 1.2); d.node.position = p + d.v * dt; d.body.rotation = V(d.v.z * .03, 0, -d.v.x * .03)
        d.cd = d.cd - dt; local hz = math.sqrt(q.x * q.x + q.z * q.z)
        if d.cd < 0 and hz < 4 and d.drop > 0 then d.drop = d.drop - 1; d.cd = G.r(7, 11); D.vog(p - V(0, .25, 0), V(d.v.x * .4, 0, d.v.z * .4)); if d.drop == 0 then d.cd = 1e9 end end
        if d.drop <= 0 then d.o.target = function() return V(p.x, p.y, p.z - 40) end; d.out = (d.out or 0) + dt; if d.out > 9 then d:free(); if d.onDown then d.onDown(false) end end end
      end
    end
  end
  for i = #D.falling, 1, -1 do local f = D.falling[i]; f.v = f.v - V(0, 9.8 * dt, 0); local p = f.n.position; local q = p + f.v * dt; local h = Physics.raycast(p, q, G.bodies()); if h or q.y < -40 then f.n:queue_free(); table.remove(D.falling, i); if h then G.boom(h.position, .62, {dmg = 150, radius = 7, by = f.by}); if f.cb then f.cb(h.position) end end else f.n.position = q; f.n.rotation = V(f.v.z * .02, 0, 0) end end
end
D.falling = {}
function D.vog(p, v, by, cb) local n = Node3D.new(); G.world:add_child(n); n.position = p; model(n, "vog", nil, V(math.pi, 0, 0)); D.falling[#D.falling + 1] = {n = n, v = v, by = by, cb = cb}; G.at("whistle_low", p, .5, 8, 60) end
function D.clear() for _, d in pairs(G.drones) do d:free() end; G.drones = {}; for _, f in ipairs(D.falling) do if G.alive(f.n) then f.n:queue_free() end end D.falling = {} end

-- ---------- пилот FPV ----------
-- o: from, yaw, base (откуда сигнал), time, targets = {{pos=fn, r=2.5, name=""}}, onEnd(target|nil, pos)
function D.pilot(o)
  local pl = G.pl; pl.frozen = true; pl.cut = true; pl.can.fire = false; pl.pivot.visible = false; local s = {p = o.from, v = V(0, 0, 0), yaw = o.yaw or 0, pitch = -.1, roll = 0, t = 0, time = o.time or 70}
  G.fpv = s; s.snd = G.loop(G.world, "fpv_in", .8); s.fov0 = G.cam.fov; G.cam.fov = 98; G.env.lens_distortion = .85; G.hud.fpv(true, o.title); G.at("fpv", s.p, .4, 8, 60)
  function s.stop() if s.done then return end s.done = true; s.snd:queue_free(); G.hud.fpv(false); G.env.analog_noise = 0; G.env.lens_distortion = G.lens or .3; pl.cut = false; pl.frozen = false; pl.can.fire = true; pl.pivot.visible = true; G.fpv = nil end
  function s.update(dt)
    s.t = s.t + dt; if s.dead then s.deadT = s.deadT + dt; G.env.analog_noise = 1; if s.deadT > 1.5 then s.stop(); if o.onEnd then o.onEnd(s.res, s.p) end end return end
    local m = Input.get_mouse_motion(); if G.paused then m = Vector2(0, 0) end; local k = .0019 * G.sens
    s.yr = (s.yr or 0) + (-m.x * k * 14 - (Input.get_action_strength("look_right") - Input.get_action_strength("look_left")) * 1.6 - (s.yr or 0)) * math.min(1, dt * 9); s.pr = (s.pr or 0) + (-m.y * k * 14 - (Input.get_action_strength("look_down") - Input.get_action_strength("look_up")) * 1.2 - (s.pr or 0)) * math.min(1, dt * 9)
    s.yaw = s.yaw + s.yr * dt * 3.2; s.pitch = math.max(-1.35, math.min(.7, s.pitch + s.pr * dt * 3.2)); local mv = Input.get_vector("move_left", "move_right", "move_forward", "move_back")
    local thr = 11 + (-mv.y) * 9; if Input.is_action_pressed("sprint") then thr = thr + 9 end
    local f = V(-math.sin(s.yaw) * math.cos(s.pitch), math.sin(s.pitch), -math.cos(s.yaw) * math.cos(s.pitch)); local r = V(math.cos(s.yaw), 0, -math.sin(s.yaw))
    local up = (Input.is_action_pressed("jump") and 6 or 0) - (Input.is_action_pressed("crouch") and 6 or 0); local want = f * thr + r * mv.x * 8 + V(0, up, 0)
    if (G.auto or G.bot) and o.targets then local best = o.targets[1]; local q = best.pos() - s.p; want = q:normalized() * 26; s.yaw = math.atan(-q.x, -q.z); s.pitch = math.asin(q:normalized().y) end
    s.v = s.v + (want - s.v) * math.min(1, dt * 2.1); local a = s.p; local b = a + s.v * dt; local h = Physics.raycast(a, b + s.v:normalized() * .25, pl.n)
    s.roll = s.roll + ((-s.yr * .55 - mv.x * .25) - s.roll) * math.min(1, dt * 5)
    local base = o.base or o.from; local dist = b:distance_to(base); local alt = b.y - (G.gh(b.x, b.z) or 0); local sig = math.max(0, 1 - (dist / (o.range or 260)) ^ 2) * math.min(1, .45 + alt / 9); s.sig = s.sig and s.sig + (sig - s.sig) * math.min(1, dt * 3) or 1; local n = .16 + (1 - s.sig) * .7 + (math.random() < .012 * (2 - s.sig) and .6 or 0); s.n = math.max(n, (s.n or 0) - dt * 3); G.env.analog_noise = math.min(1, s.n)
    s.snd.pitch_scale = .82 + s.v:length() / 55
    if s.sig < .06 then s.lost = (s.lost or 0) + dt else s.lost = 0 end
    G.cam.position = b; G.cam.rotation = V(s.pitch + .12 + math.sin(s.t * 60) * .0012, s.yaw, s.roll)
    s.p = b; local tl = s.time - s.t; G.hud.fpvData(tl, s.v:length() * 3.6, alt, s.sig, dist)
    local hitT; for _, tg in ipairs(o.targets or {}) do if tg.pos():distance_to(b) < (tg.r or 2.4) then hitT = tg end end
    if h or hitT or tl <= 0 or s.lost > 2.5 or (o.arm and Input.is_action_just_pressed("fire")) then
      if h and not hitT then for _, tg in ipairs(o.targets or {}) do if tg.pos():distance_to(h.position) < (tg.r or 2.4) + 1.6 then hitT = tg end end end
      s.dead = true; s.deadT = 0; s.res = hitT; s.snd:stop(); G.snd("static", .7); if tl > 0 or h then G.boom(h and h.position or b, 1.05, {dmg = 260, radius = 7.5, by = pl}) end
    end
  end
  return s
end
-- ---------- разведчик: зависание, зум, метки, сбросы ----------
-- o: from, yaw, targets={{pos=fn,name=,found=false}}, drops=n, onMark(t), onDrop(pos)
function D.recon(o)
  local pl = G.pl; pl.frozen = true; pl.cut = true; pl.can.fire = false; pl.pivot.visible = false; local s = {p = o.from, v = V(0, 0, 0), yaw = o.yaw or 0, pitch = -.7, zoom = 1, t = 0, drops = o.drops or 0, bat = o.bat or 240, cd = 0}
  G.fpv = s; s.snd = G.loop(G.world, "mavic_in", .35); G.env.lens_distortion = .05; s.fd = G.env.fog_density; G.env.adjustment_contrast = 1.22; G.hud.recon(true); G.tile(2.8)
  function s.stop() if s.done then return end s.done = true; s.snd:queue_free(); G.hud.recon(false); G.tile(1); G.env.fog_density = s.fd; G.env.adjustment_contrast = G.con or 1.13; G.env.analog_noise = 0; G.env.lens_distortion = G.lens or .3; pl.cut = false; pl.frozen = false; pl.can.fire = true; pl.pivot.visible = true; G.fpv = nil end
  function s.update(dt)
    if s.done then return end s.t = s.t + dt; s.cd = s.cd - dt; local m = Input.get_mouse_motion(); if G.paused then m = Vector2(0, 0) end; local k = .0017 * G.sens / s.zoom
    s.yaw = s.yaw - m.x * k - (Input.get_action_strength("look_right") - Input.get_action_strength("look_left")) * dt / s.zoom; s.pitch = math.max(-1.55, math.min(.1, s.pitch - m.y * k - (Input.get_action_strength("look_down") - Input.get_action_strength("look_up")) * dt / s.zoom))
    local mv = Input.get_vector("move_left", "move_right", "move_forward", "move_back"); local c, sn = math.cos(s.yaw), math.sin(s.yaw); local want = V(mv.x * c + mv.y * sn, (Input.is_action_pressed("jump") and .6 or 0) - (Input.is_action_pressed("crouch") and .6 or 0), -mv.x * sn + mv.y * c) * 13
    if G.auto or G.bot then for _, t in ipairs(o.targets) do if not t.found then local q = t.pos() + V(0, 16, 8) - s.p; want = q:length() > 3 and q:normalized() * 26 or V(0, 0, 0); local w = t.pos() - s.p; s.yaw = math.atan(-w.x, -w.z); s.pitch = math.asin(w:normalized().y); break end end end
    s.v = s.v + (want - s.v) * math.min(1, dt * 1.7); local np = s.p + s.v * dt; local g = (G.gh(np.x, np.z) or 0); np.y = math.max(g + 9, math.min(g + 60, np.y)); local lim = o.lim or {-70, -120, 70, 60}; np.x = math.max(lim[1], math.min(lim[3], np.x)); np.z = math.max(lim[2], math.min(lim[4], np.z)); s.p = np
    local wh = Input.get_mouse_wheel(); if wh and wh ~= 0 then s.zoom = math.max(1, math.min(6, s.zoom * (wh > 0 and 1.25 or .8))) end; if Input.is_action_just_pressed("aim") then s.zoom = s.zoom > 1.5 and 1 or 3.5 end
    s.fz = (s.fz or 1) + (s.zoom - (s.fz or 1)) * math.min(1, dt * 8); G.cam.fov = 62 / s.fz; G.cam.position = np; G.cam.rotation = V(s.pitch + math.sin(s.t * 1.7) * .0015, s.yaw + math.sin(s.t * 1.1) * .0015, 0); G.env.analog_noise = 0; G.env.fog_density = .0018
    local f = V(-math.sin(s.yaw) * math.cos(s.pitch), math.sin(s.pitch), -math.cos(s.yaw) * math.cos(s.pitch)); s.aimT = nil
    for _, t in ipairs(o.targets) do if not t.found then local q = t.pos() - np; local L = q:length(); if f:dot(q / L) > 1 - .0022 / s.fz and L < 110 then s.aimT = t end end end
    if s.aimT and (Input.is_action_just_pressed("fire") or G.auto or G.bot) then s.aimT.found = true; G.snd("beep", .6); if o.onMark then o.onMark(s.aimT) end end
    if s.drops > 0 and s.cd <= 0 and (Input.is_action_just_pressed("grenade") or s.forceDrop) then s.drops = s.drops - 1; s.cd = 1.5; s.forceDrop = nil; D.vog(np - V(0, .4, 0), V(s.v.x * .5, 0, s.v.z * .5), pl, o.onDrop); G.snd("click", .7) end
    G.hud.reconData(s, math.max(1, (1 - s.t / s.bat) * 96), np.y - g)
  end
  return s
end
return D
