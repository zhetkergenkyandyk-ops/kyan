-- Солдаты: свои и чужие. Бой, перебежки, ранения, плен, постановочные сцены.
local G = require("core")
local A = {}; A.__index = A
local V, C = Vector3, Color
local PI = math.pi
local id = 0
local DEAD = {die_back = "dead_back", die_front = "dead_front", die_side = "dead_side"}
-- o: side, model, pos, yaw, name, mode ("hold","guard","idle","path","script"), cover (точка), clip, hp, acc
function A.new(o)
  id = id + 1; local s = setmetatable({}, A); s.id = "chr" .. id; s.side = o.side or "ua"
  local m = o.model or (s.side == "ru" and G.pick{"ru_a", "ru_b"} or G.pick{"ua_a", "ua_b"}); s.model = m; s.o = o
  local n = CharacterBody3D.new(); n.name = s.id; n.collision_layer = 4; n.collision_mask = 1; n.floor_max_angle = math.rad(60); n.floor_snap_length = .4
  local cs = CollisionShape3D.new(); cs.shape = "CapsuleShape3D"; cs.radius = .27; cs.height = 1.76; cs.position = V(0, .88, 0); n:add_child(cs); s.cs = cs
  local p = o.pos; if not o.y0 then p = V(p.x, G.gy(p.x, p.z, o.inside and p.y or nil) + .02, p.z) end
  G.world:add_child(n); n.position = p; s.n = n; n.name = s.id
  local ms = MeshInstance3D.new(); ms.mesh = "Файл glTF"; ms.mesh_file = "res://models/" .. m .. ".glb"; ms.rotation = V(0, PI, 0); ms.animation = o.clip or "idle"; ms.animation_blend = .22; ms.animation_offset = G.r(0, 3); n:add_child(ms); s.ms = ms
  s.yaw = o.yaw or 0; n.rotation = V(0, s.yaw, 0); s.hp = o.hp or (s.side == "ua" and 100 or 260); s.mode = o.mode or "guard"; s.name = o.name; s.clip = ms.animation; s.head = 1.48; s.acc = o.acc or 1
  s.stance = "stand"; s.st = G.r(0, 1); s.burst = 0; s.cdn = G.r(.5, 2); s.sup = 0; s.vel = V(0, 0, 0); s.alert = o.alert and 1 or 0; s.speed = 0; s.nade = math.random() < .35 and 1 or 0; s.armed = o.armed ~= false; s.vis = 0; s.key = o.key
  G.chars[s.id] = s; return s
end
function A:free() G.chars[self.id] = nil; if G.alive(self.n) then self.n:queue_free() end end
function A:pos() return self.n.global_position end
function A:center() local p = self.n.global_position; return V(p.x, p.y + (self.low and .35 or self.stance == "crouch" and .75 or 1.15), p.z) end
function A:eye() local p = self.n.global_position; return V(p.x, p.y + (self.stance == "crouch" and 1.05 or 1.55), p.z) end
function A:play(c, loop, blend, rate)
  if self.clip == c and loop ~= false then return end
  self.clip = c; local m = self.ms; m.animation_blend = blend or .22; m.animation = c; m.animation_loop = loop ~= false; m.animation_speed = rate or 1; m.animation_offset = 0; m.animation_rev = m.animation_rev + 1
end
function A:face(p, dt, k) local y = G.yawTo(self:pos(), p); self.yaw = self.yaw + G.angd(self.yaw, y) * math.min(1, (dt or 1) * (k or 7)); self.n.rotation = V(0, self.yaw, 0) end
function A:go(points, speed, after) -- идти по точкам {x,z} или Vector3
  local P = {}; for _, q in ipairs(points) do P[#P + 1] = type(q) == "table" and V(q[1], 0, q[2]) or q end
  self.route = P; self.ri = 1; self.rs = speed or 1.5; self.after = after; self.stuck = 0
end
function A:stop() self.route = nil; self.speed = 0 end
function A:suppress(k) self.sup = math.min(3, self.sup + k); if self.alert < 1 then self.alert = 1 end end
function A:alertTo(p, r) if self:pos():distance_to(p) < r then self.alert = 1; self.last = p end end
function A:say(v, d) if G.time > (self.vt or 0) then self.vt = G.time + (d or 4); G.at(v, self:center(), .9, 5, 70) end end
function A:setLow(h) self.low = true; self.cs.height = h or .6; self.cs.radius = .28; self.cs.position = V(0, .32, 0); self.head = .5 end
function A:hit(dmg, d, zone, who)
  if self.dead or self.god or (self.side == "ru" and self.o.name and zone ~= "blast") then self:suppress(1); return end
  if zone == "head" then dmg = dmg * 4 elseif zone == "leg" then dmg = dmg * .7; self.legs = (self.legs or 0) + 1 end
  self.hp = self.hp - dmg; self.alert = 1; if who and who.pos then self.last = who:pos() end
  if self.state == "wounded" or self.state == "surrender" then if self.hp < -40 or zone == "head" or zone == "blast" then self:die(d, "wound", who) end return end
  if self.hp <= 0 then
    local w = zone ~= "head" and math.random() < (zone == "blast" and .35 or .45) and self.side == "ua" and not self.o.nowound
    if w then self:wound(d, zone) else self:die(d, zone, who) end
  else self:say(self.side == "ua" and "ua_pain" or "painz", 1.5); self.cdn = G.r(.8, 1.6); self.sup = 2 end
end
function A:kill_count(who) if self.counted then return end self.counted = true; if G.onKill and who == G.pl then G.onKill(self) end end
function A:bloody() local f = "res://models/" .. self.model .. "w.glb"; if self.model:sub(-1) ~= "w" and self.model ~= "ru_b" and self.model ~= "ru_d" then self.ms.mesh_file = f; self.model = self.model .. "w" end end
function A:die(d, zone, who)
  self.dead = true; self.state = "dead"; self:stop(); self:bloody()
  local c; if self.low then c = nil else local f = V(-math.sin(self.yaw), 0, -math.cos(self.yaw)); local k = d and f:dot(d) or 0; c = zone == "sit" and "sit_die" or k > .35 and "die_front" or k < -.35 and "die_back" or "die_side" end
  if zone == "blast" and d and not self.low then self.vel = V(d.x * 4, 3.2, d.z * 4); self.fly = .5 end
  if c then self:play(c, false, .1, zone == "head" and 1.35 or 1.1) elseif self.clip ~= "hurt_side" then self:play("dead_back", true, .5) end
  if self.silent == nil then G.at(self.side == "ua" and "ua_die" or "die", self:center(), .8, 4, 50) end; G.at("bodyfall", self:pos(), .7, 3, 30)
  self:setLow(.6); self.n.collision_layer = 0; local p = self:pos(); G.task(function() G.W(1.4); if G.alive(self.n) then local q = self:pos(); G.pool(V(q.x, q.y + .3, q.z), G.r(.9, 1.5)) end end); self:kill_count(who)
end
function A:wound(d, zone)
  self.state = "wounded"; self:stop(); self:bloody(); self.hp = 30; self.wt = G.r(24, 60); self.armed = false
  local back = math.random() < .5; self:play(back and "fall_back_hurt" or "fall_hurt", false, .12); self:setLow(.62); self:say("ua_pain", 2)
  G.task(function() G.W(1.5); if self.state == "wounded" and G.alive(self.n) then self:play(back and "hurt_back" or "hurt_side", true, .3); local q = self:pos(); G.pool(V(q.x, q.y + .3, q.z), 1.3) end end); self:kill_count(G.pl)
end
function A:surrender() if self.state then return end self.state = "surrender"; self.armed = false; self:stop(); self:play("drop_surrender", false, .2); self:say("ua_giveup", 3); G.task(function() G.W(1.6); if self.state == "surrender" and not self.dead then self:play("surrender", true, .3) end end); self:kill_count(nil); if G.onSurrender then G.onSurrender(self) end end
function A:foes() local t = {}; for _, c in pairs(G.chars) do if c.side ~= self.side and not c.dead and not c.state and c.armed then t[#t + 1] = c end end if G.pl and G.pl.side ~= self.side and not G.pl.dead and not G.pl.ghost then t[#t + 1] = G.pl end return t end
function A:sees(c) local a, b = self:eye(), c:center(); if c == G.pl then b = G.cam.global_position - V(0, .12, 0) end; return Physics.raycast(a, b, G.bodies()) == nil, b end
function A:think()
  local best, bd = nil, 1e9; local p = self:pos()
  for _, c in ipairs(self:foes()) do local d = c:pos():distance_to(p); if c == G.pl then d = d * .8 end; if d < bd and d < (self.o.range or 95) then local see = self:sees(c); if see then best, bd = c, d end end end
  if best then
    local det = 1; if best == G.pl and self.alert < 1 then det = (G.pl.stance == 0 and 1 or G.pl.stance == 1 and .45 or .2) * math.max(.12, 1.25 - bd / 70) * (G.dark and .35 or 1) end
    self.vis = self.vis + det * .3; if self.vis > .55 then if self.alert < 1 then self.alert = 1; self:say(self.side == "ua" and "ua_contact" or "contact", 5); for _, c in pairs(G.chars) do if c.side == self.side then c:alertTo(p, 26) end end end; self.tgt = best; self.last = best:pos(); self.seen = G.time end
  else self.vis = math.max(0, self.vis - .06); if self.tgt and G.time - (self.seen or 0) > 1.2 then self.tgt = nil end end
end
function A:shootAt(c, dt)
  local a = self:eye(); local _, b = nil, c == G.pl and G.cam.global_position - V(0, .25, 0) or c:center(); local d = b - a; local L = d:length(); d = d / L
  local base = self.side == "ua" and .021 or .017; if G.pl and c == G.pl then base = base * (1.15 - .22 * G.diff) * (G.pl.speed and G.pl.speed > 3 and 1.6 or 1) * (G.pl.stance > 0 and 1.15 or 1); local ex = G.time - (self.first or G.time); if not self.first or G.time - (self.lastShot or 0) > 5 then self.first = G.time; ex = 0 end; base = base * math.max(1, 2.6 - ex * .55) end
  base = base * (1 + self.sup * .7) / self.acc; self.lastShot = G.time
  local rt = V(-d.z, 0, d.x); local g = function() return (math.random() + math.random() + math.random() - 1.5) * .8 end; d = (d + rt * g() * base * 2 + V(0, 1, 0) * g() * base * 1.5):normalized()
  local mz = a + V(-math.sin(self.yaw), 0, -math.cos(self.yaw)) * .75 - V(0, .12, 0); G.muzzle(mz, d)
  if self:pos():distance_to(G.cam.global_position) < 90 then G.at("akz", mz, .95, 9, 420) else G.at("ak_far", mz, .9, 30, 700) end
  G.shoot(self, a, d, self.side == "ua" and 15 or 26, math.random() < .35, self.side)
end
function A:throwNade(c)
  self.nade = 0; self:play("wave", false, .15, 1.6); self:say(self.side == "ua" and "ua_nade" or "contact", 5)
  G.task(function() G.W(.6); if self.dead or not G.alive(self.n) then return end; local a = self:eye() + V(0, .3, 0); local b = c:pos(); local d = G.flat(b - a); local L = d:length(); local v = d / math.max(L, .1) * (L / 1.5)
    local r = RigidBody3D.new(); r.mass = .5; r.collision_layer = 8; r.collision_mask = 1; r.friction = .8; r.angular_damp = 2; local s = CollisionShape3D.new(); s.shape = "SphereShape3D"; s.radius = .05; r:add_child(s); local m = MeshInstance3D.new(); m.mesh = "Файл glTF"; m.mesh_file = "res://models/grenade.glb"; r:add_child(m); G.world:add_child(r); r.global_position = a; r.linear_velocity = V(v.x, (b.y - a.y) / 1.5 + 7.3, v.z)
    if G.hud and G.pl and G.pl:pos():distance_to(b) < 9 then G.hud.tip("ГРАНАТА!", 2.5, "nade") end
    G.W(3.4); if G.alive(r) then local p = r.global_position; r:queue_free(); G.boom(p, .7, {dmg = 120, radius = 8, by = self}) end end)
end
function A:move(dt)
  local n = self.n; local want = V(0, 0, 0)
  if self.route and not self.state then
    local q = self.route[self.ri]; local p = self:pos(); local d = V(q.x - p.x, 0, q.z - p.z); local L = d:length()
    if L < (self.ri < #self.route and .7 or .35) then self.ri = self.ri + 1; self.stuck = 0; if self.ri > #self.route then self.route = nil; self.speed = 0; local f = self.after; self.after = nil; if f then f(self) end end
    else want = d / L * self.rs; local y = math.atan(-d.x, -d.z); if not (self.tgt and self.rs < 2) then self.yaw = self.yaw + G.angd(self.yaw, y) * math.min(1, dt * 9); n.rotation = V(0, self.yaw, 0) end
      self.stuck = (self.stuck or 0) + dt * (self.moved and self.moved < .3 and 1 or -.5); if self.stuck > 2 then self.stuck = 0; self.ri = math.min(self.ri + 1, #self.route); local r = self.route[self.ri]; n.position = V(q.x, G.gy(q.x, q.z, p.y + .5) + .05, q.z) end end
  end
  local v = self.vel; local k = 1 - math.exp(-8 * dt)
  if self.fly then self.fly = self.fly - dt; if self.fly < 0 then self.fly = nil end else v = V(v.x + (want.x - v.x) * k, v.y, v.z + (want.z - v.z) * k) end
  if n:is_on_floor() and not self.fly then v = V(v.x, -1, v.z) else v = V(v.x, v.y - 11 * dt, v.z) end
  local moving = want:length() > .05 or self.fly or not n:is_on_floor()
  if moving then n.velocity = v; local a = self:pos(); n:move_and_slide(); local b = self:pos(); self.moved = math.sqrt((a.x - b.x) ^ 2 + (a.z - b.z) ^ 2) / dt else self.moved = 0; v = V(0, -1, 0) end
  self.vel = v; self.speed = math.sqrt(v.x * v.x + v.z * v.z)
end
function A:physics(dt)
  if not G.alive(self.n) then return end
  if self.dead then if self.fly or not self.rest then self:move(dt); self.restT = (self.restT or 0) + dt; if self.restT > 3 then self.rest = true end end return end
  if not self.frozen then self:move(dt) end
end
function A:update(dt)
  if not G.alive(self.n) or self.dead or self.frozen then return end
  self.sup = math.max(0, self.sup - dt * .55)
  if self.state == "wounded" then
    self.wt = self.wt - dt; if math.random() < dt * .22 then self:say(self.side == "ua" and "ua_moan" or "moan", 5) end
    if self.wt < 0 and not self.o.keep then self.silent = true; self:die(nil, "wound") end return
  end
  if self.state then return end
  if self.speed > .3 then self.stp = (self.stp or 0) + self.speed * dt; if self.stp > 1.1 then self.stp = 0; if self:pos():distance_to(G.cam.global_position) < 22 then G.at((G.floor or "mud") .. "_step", self:pos(), .55, 2, 25) end end end
  if self.mode == "script" then if self.route and self.auto ~= false then local s = self.speed; self:play(self.wclip or (s > 2.6 and (self.armed and "run" or "run_hurt") or s > .25 and (self.armed and "walk" or "walk_slung") or self.idle or "idle")) elseif self.idle and not self.once then self:play(self.idle) end return end
  if G.hold and not self.o.fight then return end
  self.st = self.st - dt; if self.st <= 0 then self.st = .3; self:think() end
  self.cdn = self.cdn - dt; local t = self.tgt; if t and (t.dead or t.state) then self.tgt = nil; t = nil end
  local running = self.route and self.rs > 2.4
  if t and not running and self.armed then
    self:face(t:pos(), dt, 8)
    if self.sup > 1.7 then self.stance = "crouch"; self:play("crouch", true); self.cdn = math.max(self.cdn, .3)
    else
      self.stance = (self.o.stand or (self.mode ~= "hold" and self.id:byte(-1) % 3 == 0)) and "stand" or "crouch"
      if self.stance == "crouch" and self.st > .25 then local a = self:pos() + V(0, 1.0, 0); if Physics.raycast(a, t:center(), G.bodies()) then self.stance = "stand" end; self.stand1 = self.stance == "stand" elseif self.stand1 then self.stance = "stand" end
      self:play(self.route and "walk_aim" or self.stance == "crouch" and "crouch_aim" or "aim")
      if self.cdn <= 0 then
        if self.burst <= 0 then self.burst = math.random(2, 6) end
        self:shootAt(t, dt); self.burst = self.burst - 1; self.cdn = self.burst > 0 and .1 or G.r(.7, 2.1)
        local d = t:pos():distance_to(self:pos()); if self.burst <= 0 and self.nade > 0 and d > 9 and d < 26 and math.random() < .12 and G.time - (G.lastNade or -20) > 14 then G.lastNade = G.time; self:throwNade(t); self.cdn = 2.2 end
      end
    end
  elseif self.route then self:play(running and "run" or self.alert > 0 and "walk_aim" or "walk"); self.stance = "stand"
  elseif self.alert > 0 then
    if self.last and not self.route then self:face(self.last, dt, 3) end
    self:play(self.sup > .8 and "crouch" or "crouch_aim"); self.stance = "crouch"
    -- поиск и обход: сближается с последним местом, где видел врага
    if self.mode == "guard" and G.time - (self.seen or G.time) > 5 and self.last and math.random() < dt * .22 then local p = self:pos(); local d = G.flat(self.last - p); local L = d:length(); if L > 8 then d = d / L; local sd = math.random() < .5 and 1 or -1; local q = p + d * math.min(L * .4, 9) + V(-d.z, 0, d.x) * sd * 3; if not Physics.raycast(p + V(0, .6, 0), V(q.x, G.gy(q.x, q.z, p.y) + .6, q.z), G.bodies()) then self:go({q}, 3.6) end end end
  else self:play(self.o.clip or "look") end
  if self.side == "ua" and not self.o.brave and self.hp < 45 and self.alert > 0 and math.random() < dt * .18 and G.pl and self:pos():distance_to(G.pl:pos()) < 16 then local left = 0; for _, c in pairs(G.chars) do if c ~= self and c.side == self.side and not c.dead and not c.state and c.armed and c:pos():distance_to(self:pos()) < 24 then left = left + 1 end end if left == 0 then self:surrender() end end
end
-- тело: сразу мёртвый (для сцен)
function A.body(model, x, z, yaw, clip, y) local s = A.new{side = model:sub(1, 2), model = model, pos = V(x, y or 0, z), yaw = yaw, mode = "script", clip = clip or "dead_back", inside = y ~= nil}; s.dead = true; s.rest = true; s.silent = true; s:setLow(.6); s.n.collision_layer = 0; local p = s:pos(); G.decal("blood", V(p.x, p.y + .01, p.z), V(0, 1, 0), 1.3, true); return s end
return A
