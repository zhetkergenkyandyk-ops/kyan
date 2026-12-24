-- Игрок: нагрудная камера, оружие, раны.
local G = require("core")
local P = {}; P.__index = P
local V, C = Vector3, Color
local PI = math.pi
local function clamp(x, a, b) return math.max(a, math.min(b, x)) end
local function damp(a, b, k, dt) return a + (b - a) * (1 - math.exp(-k * dt)) end
-- ---------- оружие ----------
-- hip/ads — разброс, rec — отдача, pel — число дробин, one — одиночный огонь, tail — суффикс модели рук
local GUNS = {
  ak = {name = "АК-74", tail = "", cap = 30, cd = .092, dmg = 34, hip = .010, ads = .0016, rec = 1, snd = "ak", rl = 2.5, len = 1.02, tr = 4},
  sg = {name = "ДРОБОВИК", tail = "_sg", cap = 8, cd = .24, dmg = 21, hip = .040, ads = .030, rec = 3.1, snd = "sg", rl = 2.5, len = 1.04, pel = 10, one = true, flash = 1.7, far = 45},
  rpk = {name = "РПК-74", tail = "_rpk", cap = 45, cd = .1, dmg = 38, hip = .013, ads = .0013, rec = .68, snd = "rpk", rl = 2.9, len = 1.25, tr = 3, slow = .9, flash = 1.25}}
P.GUNS = GUNS
-- o: side "ru"/"ua", pos, yaw, armed, wounded, guns = {{"sg", запас}, …} — второе и третье оружие
function P.new(world, o)
  local s = setmetatable({}, P); s.side = o.side or "ru"
  local n = CharacterBody3D.new(); n.name = "Player"; n.collision_layer = 2; n.collision_mask = 1; n.floor_max_angle = math.rad(56); n.floor_snap_length = .35
  local cs = CollisionShape3D.new(); cs.shape = "CapsuleShape3D"; cs.radius = .28; cs.height = 1.72; cs.position = V(0, .86, 0); n:add_child(cs)
  world:add_child(n); s.n, s.cs = n, cs; n.position = o.pos; s.yaw, s.pitch = o.yaw or 0, 0
  local cam = Camera3D.new(); cam.fov = G.fov or 72; cam.near = .02; cam.far = 1500; world:add_child(cam); cam.current = true; s.cam = cam; G.cam = cam
  local pivot = Node3D.new(); world:add_child(pivot); s.pivot = pivot
  local fp = MeshInstance3D.new(); fp.mesh = "Файл glTF"; fp.animation = "idle"; s.wet = o.wounded and s.side == "ru"; s.gun = "ak"; s.guns = {"ak"}; s.stock = {}; s.g = GUNS.ak; fp.mesh_file = P.handsFile(s); fp.animation_blend = .12; fp.rotation = V(0, PI, 0); fp.position = V(0, -1.67, .10); fp.cast_shadow = false; pivot:add_child(fp); s.fp = fp
  s.hold = "idle"; s.armed = o.armed ~= false; s.eye = 1.62; s.h = 1.72; s.vel = V(0, 0, 0); s.hp = 100; s.max = 100; s.bleed = 0; s.mag = 30; s.ammo = o.ammo or 180; s.nades = o.nades or 2; s.tq = o.tq or 3; s.stam = 1; s.lean = 0; s.ads = 0
  s.ox, s.oy = 0, 0; s.sx, s.sy = 0, 0; s.rec = 0; s.kick = 0; s.cd = 0; s.bob = 0; s.head = 1.45; s.busy = 0; s.can = {move = true, look = true, fire = true, sprint = true}; s.roll = 0; s.stance = 0; s.step = 0; s.walk = 1
  s.light = SpotLight3D.new(); s.light.spot_range = 22; s.light.spot_angle = math.rad(26); s.light.light_energy = 0; s.light.light_color = C(1, .95, .85); cam:add_child(s.light)
  s.cs3 = cs; G.pl = s; for _, g in ipairs(o.guns or {}) do s:give(g[1], g[2]) end; s:cameraUpdate(0.016); return s
end
function P:handsFile() return "res://models/fp_" .. self.side .. (self.side == "ru" and self.g.tail or "") .. (self.wet and "_w" or "") .. ".glb" end
-- выдать оружие: в руках остаётся прежнее, если не сказано now
function P:give(id, ammo, now)
  if not self.stock[id] and id ~= self.gun then local w = GUNS[id]; self.guns[#self.guns + 1] = id; self.stock[id] = {w.cap, ammo or w.cap * 3}; local m = MeshInstance3D.new(); m.mesh = "Файл glTF"; local g = self.g; self.g = w; m.mesh_file = self:handsFile(); self.g = g; m.visible = false; self.pivot:add_child(m) -- греет кэш, чтобы смена не подвисала
  elseif id == self.gun then self.ammo = self.ammo + (ammo or 0) else self.stock[id][2] = self.stock[id][2] + (ammo or 0) end
  if now and id ~= self.gun then self:draw(id) end
end
function P:draw(id)
  if id == self.gun or self.busy > 0 or not self.armed or self.dead then return end
  self.stock[self.gun] = {self.mag, self.ammo}; self.gun = id; self.nextMesh = true; self.swap = 0; self.busy = .62; G.snd("gear", .7)
  self.after = function() self:anim("idle", true) end; if G.hud and G.hud.gun then G.hud.gun(GUNS[id].name) end
end
function P:cycle(d) if #self.guns < 2 then return end; local k = 1; for i, g in ipairs(self.guns) do if g == self.gun then k = i end end; self:draw(self.guns[(k - 1 + d) % #self.guns + 1]) end
function P:free() for _, k in ipairs{"n", "cam", "pivot"} do if G.alive(self[k]) then self[k]:queue_free() end end if G.pl == self then G.pl = nil end end
function P:center() local p = self.n.global_position; return V(p.x, p.y + self.h * .62, p.z) end
function P:pos() return self.n.global_position end
function P:teleport(p, yaw) self.n.position = p; self.n.velocity = V(0, 0, 0); if yaw then self.yaw = yaw; self.pitch = 0 end; self.sy1 = nil; self.n:reset_physics_interpolation() end
function P:suppress(k) G.sup = math.min(1, G.sup + k * .28) end
function P:hit(dmg, d, zone, who)
  if self.dead or self.god or G.auto then return end
  dmg = dmg * G.diff * (self.soft or 1) * (zone == "blast" and 1 or .62); if G.time - (self.lastHit or -9) < .12 and zone ~= "blast" then dmg = dmg * .3 end
  self.lastHit = G.time; self.hp = self.hp - dmg; G.hurt = math.min(1, G.hurt + .35 + dmg / 90); G.shake = math.min(2, G.shake + .5 + dmg / 60); self.roll = self.roll + G.r(-.09, .09)
  G.snd("pl_hit", .9); if dmg > 9 then G.snd("pain", .8) end
  if dmg > 7 and math.random() < .75 then self.bleed = math.min(3, self.bleed + (dmg > 30 and 2 or 1)); if G.hud then G.hud.tip("Кровотечение. Держите H — жгут", 5, "bleed") end end
  if G.hud and d then G.hud.dir(d) end
  if self.hp <= 0 then self.hp = 0; self.dead = true; if G.onDeath then G.onDeath(who, zone) end end
end
function P:anim(clip, loop, t) local f = self.fp; f.animation = clip; f.animation_loop = loop or false; f.animation_rev = f.animation_rev + 1; if t then self.busy = t end end
function P:setHold(h) self.hold = h; self.armed = h == "idle"; self:anim(h, true); end
function P:reload()
  if self.busy > 0 or not self.armed or self.mag >= self.g.cap or self.ammo <= 0 then return end
  self:anim("reload", false, self.g.rl); G.snd("reload", .8)
  self.after = function() local k = math.min(self.g.cap - self.mag, self.ammo); self.mag = self.mag + k; self.ammo = self.ammo - k; self:anim("idle", true) end
end
function P:heal()
  if self.busy > 0 or self.tq <= 0 or (self.bleed <= 0 and self.hp > 70) then return end
  local back = self.hold; self:anim("tourniquet", false, 3.9); G.snd("cloth", .9); G.snd("pain_low", .6)
  self.after = function() self.tq = self.tq - 1; self.bleed = 0; self.hp = math.max(self.hp, math.min(100, self.hp + 45)); self.wet = self.side == "ru"; self.fp.mesh_file = self:handsFile(); self:anim(back, true) end
end
function P:grenade()
  if self.busy > 0 or self.nades <= 0 or not self.armed then return end
  self.nades = self.nades - 1; self:anim("throw", false, .95); G.snd("pin", .8)
  G.task(function()
    G.W(.55); local d = self:aimDir(); local b = RigidBody3D.new(); b.mass = .5; b.collision_layer = 8; b.collision_mask = 1; b.angular_damp = 1.5; b.linear_damp = .1; b.friction = .8; b.bounce = .25
    local s = CollisionShape3D.new(); s.shape = "SphereShape3D"; s.radius = .05; b:add_child(s); local m = MeshInstance3D.new(); m.mesh = "Файл glTF"; m.mesh_file = "res://models/grenade.glb"; b:add_child(m)
    G.world:add_child(b); b.global_position = self.cam.global_position + d * .5 + V(0, .1, 0); b.linear_velocity = d * 14 + V(0, 3.4, 0); b.angular_velocity = V(6, 3, 9); G.snd("throw", .7)
    G.W(2.9); if G.alive(b) then local p = b.global_position; b:queue_free(); G.boom(p, .75, {dmg = 210, radius = 9, by = self}) end
  end)
  self.after = function() self:anim("idle", true) end
end
function P:aimDir(spread)
  local y, p = self.yaw + self.ox * (1 - self.ads), self.pitch + self.oy * (1 - self.ads); if spread then y = y + G.r(-1, 1) * spread; p = p + G.r(-1, 1) * spread end
  return V(-math.sin(y) * math.cos(p), math.sin(p), -math.cos(y) * math.cos(p))
end
function P:fire()
  if self.mag <= 0 then if self.cd <= 0 then G.snd("dry", .7); self.cd = .35; if self.ammo > 0 then self:reload() end end return end
  local w = self.g; self.mag = self.mag - 1; self.cd = w.cd; self.shots = (self.shots or 0) + 1; self.held = true; local on = self.ads > .8
  local a = self.cam.global_position; local d = self:aimDir(on and w.ads + G.sup * .008 or w.hip + self.rec * .012 + G.sup * .01)
  if w.pel then for i = 1, w.pel do local q, u = G.r(0, 6.28), w.ads * math.sqrt(math.random()); local e = V(math.cos(q), math.sin(q), 0); local r = V(math.cos(self.yaw), 0, -math.sin(self.yaw)); G.shoot(self, a, (d + r * (e.x * u) + V(0, e.y * u, 0)):normalized(), w.dmg, false, self.side, {far = w.far, light = i > 4}) end
  else G.shoot(self, a, d, w.dmg, self.shots % w.tr == 0, self.side) end; G.snd(w.snd, 1)
  local r = V(math.cos(self.yaw), 0, -math.sin(self.yaw)); local mz = a + d * w.len + r * (.10 * (1 - self.ads)) - V(0, .07 + .03 * (1 - self.ads), 0); G.muzzle(mz, d, w.flash, on)
  G.casing(a + d * .40 + r * (.12 * (1 - self.ads) + .02) - V(0, .06, 0), r * G.r(1.9, 2.9) + V(0, G.r(1.4, 2.3), 0) + self.vel - d * .3, w.pel)
  self.rec = math.min(1.4, self.rec + .22 * w.rec); self.kick = math.min(2.6, w.rec); local m = (on and .75 or 1.1) * w.rec
  self.pitch = clamp(self.pitch + .0085 * m * G.r(.7, 1.2), -1.45, 1.45); self.yaw = self.yaw + G.r(-.0055, .0050) * m; self.roll = self.roll + G.r(-.006, .006) * w.rec; G.shake = math.min(2, G.shake + .05 * w.rec)
  for _, c in pairs(G.chars) do if c.side ~= self.side and c.alertTo then c:alertTo(a, 70) end end
end
function P:mantle() -- уступ впереди от 0,45 до 2,2 м: бруствер, подоконник, ящик
  local n = self.n; local p = n.global_position; local f = V(-math.sin(self.yaw), 0, -math.cos(self.yaw)); if self.vel:length() > .6 then f = self.vel:normalized() end; local ex = G.bodies(); if self.busy > 0 then return end
  for _, r in ipairs{.5, .8, 1.1, 1.4, 1.7} do local q = p + f * r; local h = Physics.raycast(V(q.x, p.y + 2.45, q.z), V(q.x, p.y + .4, q.z), ex)
    if h and h.normal.y > .6 then local y = h.position.y; local up = y - p.y
      if up > .45 and up < 2.2 and not Physics.raycast(V(p.x, p.y + .5, p.z), V(p.x, y + .75, p.z), ex) and not Physics.raycast(V(p.x, y + .5, p.z), V(q.x + f.x * .3, y + .5, q.z + f.z * .3), ex) and not Physics.raycast(V(q.x, y + .1, q.z), V(q.x, y + 1.2, q.z), ex) then
        local tight = Physics.raycast(V(q.x, y + .1, q.z), V(q.x, y + 1.78, q.z), ex); if tight then self.stance = 1; self.h = math.min(self.h, 1.12); self.cs.height = self.h; self.cs.position = V(0, self.h / 2, 0) end
        self.mnt = {a = p, b = V(q.x + f.x * .12, y + .04, q.z + f.z * .12), t = 0, d = .45 + up * .35}; G.snd("gear", .6); self.stam = math.max(0, self.stam - .12); return true
      end end end
end
function P:physics(dt)
  local n = self.n; if not G.alive(n) then return end
  local I = Input; local mv = V(0, 0, 0); local spd = 0; local on = n:is_on_floor()
  if self.can.move and not self.dead and not G.paused and not self.frozen then
    local v = I.get_vector("move_left", "move_right", "move_forward", "move_back"); local s, c = math.sin(self.yaw), math.cos(self.yaw)
    mv = V(v.x * c + v.y * s, 0, -v.x * s + v.y * c); if G.bot then mv = G.bot.mv or mv end
    self.sprint = self.can.sprint and (I.is_action_pressed("sprint") and v.y < -.3 or G.bot and G.bot.run) and self.stance == 0 and self.stam > .05 and self.busy <= 0 and self.hp > 25
    spd = ({[0] = 3.1, 1.7, .85})[self.stance] * (self.sprint and 1.85 or 1) * (1 - .4 * self.ads) * (self.hp < 40 and .72 or 1) * self.walk * (self.g.slow or 1)
  end
  self.stam = clamp(self.stam + (self.sprint and mv:length() > .1 and -dt / 9 or dt / 7), 0, 1)
  local vy = n.velocity.y; local vx = self.vel; local want = mv * spd; vx = vx + (want - vx) * (1 - math.exp(-(on and 11 or 2) * dt)); self.vel = vx
  vy = on and -1.2 or vy - 12 * dt
  if self.jump and on and not self:mantle() then vy = 3.6 end self.jump = false
  if self.mnt then -- залезание: сначала вверх, потом вперёд
    local m = self.mnt; m.t = m.t + dt / m.d; local k = math.min(1, m.t); local a, b = math.min(1, k / .62), math.max(0, (k - .45) / .55); a = a * a * (3 - 2 * a); b = b * b * (3 - 2 * b)
    n.global_position = V(m.a.x + (m.b.x - m.a.x) * b, m.a.y + (m.b.y - m.a.y) * a, m.a.z + (m.b.z - m.a.z) * b); n.velocity = V(0, 0, 0); self.vel = V(0, 0, 0); self.pitch = self.pitch - math.sin(k * 6.28) * dt * .35; self.roll = self.roll + math.sin(k * 3.14) * dt * .12
    if k >= 1 then self.mnt = nil; G.snd((G.floor or "mud") .. "_step", .5) end; return
  end
  n.velocity = V(vx.x, vy, vx.z); if self.fly then n.velocity = V(0, 0, 0) else n:move_and_slide() end
  -- рост: стоя, присев, лёжа
  local H = ({[0] = 1.72, 1.12, .62})[self.stance]; if H > self.h + .01 then local p = n.global_position; if Physics.raycast(V(p.x, p.y + .3, p.z), V(p.x, p.y + H + .06, p.z), n) then H = self.h end end
  if math.abs(H - self.h) > .004 then self.h = damp(self.h, H, 9, dt); self.cs.height = math.max(self.h, .6); self.cs.position = V(0, math.max(self.h, .6) / 2, 0) end
  self.head = self.h - .30
  local sp = math.sqrt(vx.x * vx.x + vx.z * vx.z); self.speed = sp
  if on and sp > .4 then self.step = self.step + sp * dt; if self.step > (self.sprint and 1.25 or .82) then self.step = 0; G.snd((G.floor or "mud") .. "_step", (self.sprint and .55 or .32) * (self.stance > 0 and .45 or 1)); if self.sprint then G.snd("gear", .25) end end end
end
function P:cameraUpdate(dt)
  local I = Input; local n = self.n; if not G.alive(n) or self.cut then return end
  -- прицел живёт отдельно от камеры: ствол ведёт, корпус догоняет
  if self.can.look and not G.paused and not self.dead then
    local m = I.get_mouse_motion(); local k = .0021 * G.sens * (1 - .45 * self.ads); local dx, dy = -m.x * k, -m.y * k
    dx = dx - (I.get_action_strength("look_right") - I.get_action_strength("look_left")) * 2.6 * dt; dy = dy - (I.get_action_strength("look_down") - I.get_action_strength("look_up")) * 1.9 * dt
    if self.ads < .5 and self.armed then
      self.ox = self.ox + dx * .55; self.oy = self.oy + dy * .55; self.yaw = self.yaw + dx * .45; self.pitch = self.pitch + dy * .45
      local L = .13; if self.ox > L then self.yaw = self.yaw + self.ox - L; self.ox = L elseif self.ox < -L then self.yaw = self.yaw + self.ox + L; self.ox = -L end
      if self.oy > .1 then self.pitch = self.pitch + self.oy - .1; self.oy = .1 elseif self.oy < -.1 then self.pitch = self.pitch + self.oy + .1; self.oy = -.1 end
      local mx = self.ox * (1 - math.exp(-1.7 * dt)); self.yaw = self.yaw + mx; self.ox = self.ox - mx; local my = self.oy * (1 - math.exp(-1.7 * dt)); self.pitch = self.pitch + my; self.oy = self.oy - my
    else self.yaw = self.yaw + dx + self.ox * math.min(1, dt * 12); self.pitch = self.pitch + dy + self.oy * math.min(1, dt * 12); self.ox = self.ox * (1 - math.min(1, dt * 12)); self.oy = self.oy * (1 - math.min(1, dt * 12)) end
    if self.look then local L = self.look; self.yaw = L.yaw + clamp(G.angd(L.yaw, self.yaw), -L.w, L.w); self.pitch = clamp(self.pitch, L.p0 or -.9, L.p1 or .7) end
    self.pitch = clamp(self.pitch, -1.42, 1.42)
    self.sx = damp(self.sx, clamp(dx / math.max(dt, .004) * .012, -.05, .05), 9, dt); self.sy = damp(self.sy, clamp(dy / math.max(dt, .004) * .012, -.05, .05), 9, dt)
  end
  local ctl = self.can.move and not G.paused and not self.dead
  local wantAds = ctl and self.armed and self.busy <= 0 and not self.sprint and I.is_action_pressed("aim"); self.ads = clamp(self.ads + (wantAds and dt or -dt) / .2, 0, 1); if G.testAds then self.ads = 1 end
  local ln = ctl and (I.is_action_pressed("lean_left") and -1 or I.is_action_pressed("lean_right") and 1 or 0) or 0; self.lean = damp(self.lean, ln, 9, dt)
  local sp = self.speed or 0; self.bob = self.bob + dt * (2.2 + sp * 2.35); local b = math.min(1, sp / 3); local t = G.time
  local bx, by = math.sin(self.bob) * .022 * b * (self.sprint and 2.2 or 1), math.abs(math.cos(self.bob)) * .030 * b * (self.sprint and 1.9 or 1)
  local br = (1 + (1 - self.stam) * 3 + G.sup * 3 + (self.hp < 45 and 2 or 0)); local brx, bry = math.sin(t * 1.3) * .0016 * br, math.sin(t * 2.1 + 1) * .0021 * br
  G.shake = math.max(0, G.shake - dt * (1.1 + G.shake)); local q = G.shake * G.shake * .02 + G.shake * .006; local jx, jy, jr = (math.random() - .5) * q * 2, (math.random() - .5) * q * 2, (math.random() - .5) * q
  self.roll = damp(self.roll, self.rollTo or 0, 5, dt); self.rec = math.max(0, self.rec - dt * 2.4); self.kick = math.max(0, self.kick - dt * (6 + 6 * self.kick))
  local p = n.global_position; self.sy1 = self.sy1 and damp(self.sy1, p.y, 16, dt) or p.y; if math.abs(self.sy1 - p.y) > 1 then self.sy1 = p.y end
  local rgt = V(math.cos(self.yaw), 0, -math.sin(self.yaw)); local e = self.eyeOverride or self.h - .10
  local lp = self.lean * .38; if math.abs(self.lean) > .05 then local a = V(p.x, self.sy1 + e, p.z); local h = Physics.raycast(a, a + rgt * (lp + (lp > 0 and .2 or -.2)), n); if h then lp = clamp(h.distance - .2, 0, .38) * (lp > 0 and 1 or -1) end end
  local cp = V(p.x, self.sy1 + e - by - math.abs(self.lean) * .06, p.z) + rgt * (bx + lp)
  self.cam.position = cp
  local swayY, swayP = brx + bx * .25 + jx, bry - by * .22 + jy
  self.cam.rotation = V(clamp(self.pitch + swayP, -1.5, 1.5), self.yaw + swayY, self.roll - self.lean * .16 - bx * .35 + jr + self.sx * .4)
  -- оружие
  local a = self.ads; a = a * a * (3 - 2 * a); local low = (self.sprint and 1 or 0); self.low = damp(self.low or 0, low, 9, dt); local L = self.low * (1 - a)
  local k = self.kick; local w = 1 - a
  self.pivot.position = cp
  self.pivot.rotation = V(self.pitch + swayP * .5 + self.oy * w + self.sy * w * .6 + k * .010 * (1 + w) - L * .42 + math.sin(t * 1.7) * .003 * br * w, self.yaw + swayY * .5 + self.ox * w + self.sx * w * .8 + L * .55 + math.sin(t * 1.1) * .003 * br * w, self.roll - self.lean * .16 + self.sx * w + L * .25)
  local hx, hy, hz = .015, -.055, -.02; if self.hold ~= "idle" then hx, hy, hz = 0, 0, 0 end
  local ax, ay, az = -.105, .036, .05
  local sw = 0; if self.swap then self.swap = self.swap + dt / .62; if self.swap > .45 and self.nextMesh then self.nextMesh = nil; self.g = GUNS[self.gun]; local q = self.stock[self.gun]; self.mag, self.ammo = q[1], q[2]; self.fp.mesh_file = self:handsFile(); self:anim("idle", true) end; sw = math.sin(math.min(1, self.swap) * PI); if self.swap >= 1 then self.swap = nil end; self.pivot.rotation = self.pivot.rotation + V(-sw * .75, 0, sw * .25) end
  self.fp.position = V(hx * w + ax * a + bx * .35 * w, -1.67 + hy * w + ay * a - by * .5 * w - L * .05 - sw * .16, .10 + hz * w + az * a + k * (.026 * w + .012 * a))
  local f = G.fov or 72; self.cam.fov = damp(self.cam.fov, f * (1 - .26 * a) + (self.sprint and 4 or 0), 14, dt)
end
function P:update(dt)
  if self.busy > 0 then self.busy = self.busy - dt; if self.busy <= 0 then self.busy = 0; local f = self.after; self.after = nil; if f then f() end end end
  self.cd = self.cd - dt
  if self.can.fire and self.armed and self.busy <= 0 and self.cd <= 0 and not self.dead and not G.paused and not self.sprint then
    if Input.is_action_pressed("fire") or G.bot and G.bot.fire then if not (self.g.one and self.held) or G.bot then self:fire() end else self.held = false end end
  if self.can.fire and self.can.move and not self.dead and not G.paused then local wh = Input.get_mouse_wheel(); if wh and wh ~= 0 then self:cycle(wh > 0 and 1 or -1) end end
  -- кровь и дыхание
  if self.bleed > 0 and not self.dead and not self.god then self.hp = self.hp - self.bleed * .85 * dt * G.diff; self.drip = (self.drip or 0) - dt; if self.drip < 0 then self.drip = 1.1; local p = self:pos(); G.decal("blood", V(p.x + G.r(-.2, .2), G.gy(p.x, p.z, p.y) + .01, p.z + G.r(-.2, .2)), V(0, 1, 0), G.r(.1, .3)) end; if self.hp <= 0 then self.hp = 0; self.dead = true; if G.onDeath then G.onDeath(nil, "bleed") end end
  elseif self.hp < 60 and G.time - (self.lastHit or -99) > 6 then self.hp = math.min(60, self.hp + dt * 2.5) end
  self:cameraUpdate(dt)
end
function P:input(e)
  if G.paused or self.dead or not self.can.move then return end
  if e.type == "key" and e.pressed and not (G.S and G.S.choosing) then local n = tonumber(e.keycode); if n and self.guns[n] and self.can.fire then self:draw(self.guns[n]); return end end
  if e:is_action_pressed("reload") then self:reload() elseif e:is_action_pressed("heal") then self:heal() elseif e:is_action_pressed("grenade") and self.can.fire then self:grenade()
  elseif e:is_action_pressed("crouch") then self.stance = self.stance == 1 and 0 or 1; G.snd("cloth", .3) elseif e:is_action_pressed("prone") then self.stance = self.stance == 2 and 0 or 2; G.snd("cloth", .5)
  elseif e:is_action_pressed("jump") then if self.stance > 0 then self.stance = 0 else self.jump = true end
  elseif e:is_action_pressed("light") then self.lit = not self.lit; self.light.light_energy = self.lit and 7 or 0; G.snd("click", .5) end
end
return P
