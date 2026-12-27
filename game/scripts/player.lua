-- Мико: управление, физика и анимация.
local U = require("res://scripts/util.lua")
local World = require("res://scripts/world.lua")
local TAU = U.TAU

local RADIUS, HEIGHT = 0.4, 1.3
local SPEED, JUMP, GRAVITY = 7.6, 11.5, 30
local HOVER_TIME = 1.35

local P = {}
P.__index = P

-- ───────────── модель ─────────────
function P.buildModel(parent, hat)
  local m = {}
  m.root = U.node(parent)
  m.body = U.node(m.root)
  m.torso = U.model(m.body, "miko_body", 0, 0, 0)
  m.head = U.node(m.body, 0, 0.72, 0)
  U.model(m.head, "miko_head", 0, 0, 0)
  m.eyes, m.lids = {}, {}
  for i, s in ipairs({ -1, 1 }) do
    m.eyes[i] = U.model(m.head, "miko_eye", s * 0.185, 0.335, 0.418, nil, nil, nil, s * 0.2)
    m.lids[i] = U.model(m.head, "miko_eye_closed", s * 0.185, 0.33, 0.47, nil, nil, nil, s * 0.2)
    m.lids[i].visible = false
  end
  m.ears = {}
  m.ears[1] = U.model(m.head, "miko_ear", 0.36, 0.6, -0.04)
  m.ears[2] = U.model(m.head, "miko_ear", -0.36, 0.6, -0.04, nil, nil, nil, math.pi)
  U.model(m.head, "miko_stem", 0, 0.74, -0.02)
  m.rotor = U.node(m.head, 0, 0.99, -0.02)
  U.model(m.rotor, "miko_leaf", 0, 0, 0)
  U.model(m.rotor, "miko_leaf", 0, 0, 0, nil, nil, nil, math.pi)
  m.hat = U.node(m.head, 0, 0.72, 0)
  m.arms = {}
  m.arms[1] = U.model(m.body, "miko_arm", 0.27, 0.64, 0)
  m.arms[2] = U.model(m.body, "miko_arm", -0.27, 0.64, 0, -1, 1, 1)
  m.feet = { U.model(m.body, "miko_foot", 0.17, 0.09, 0), U.model(m.body, "miko_foot", -0.17, 0.09, 0) }
  U.model(m.body, "miko_scarf", 0, 0.75, 0.01)
  m.tail = U.node(m.body, 0, 0.36, -0.24)
  U.model(m.tail, "miko_tail", 0, 0, 0)
  U.model(m.tail, "miko_bulb", 0, 0.17, -0.37)
  m.bubble = U.model(m.root, "bubble", 0, 0.75, 0, 0.95)
  m.bubble.visible = false
  P.setHat(m, hat)
  return m
end

function P.setHat(m, hat)
  if m.hatNode then m.hatNode:queue_free() m.hatNode = nil end
  if hat and hat ~= "none" then
    local y = ({ phones = 0.02, flower = -0.04, mushroom = 0.02 })[hat] or 0
    m.hatNode = U.model(m.hat, "hat_" .. hat, 0, y, 0)
  end
end

function P.new(parent, hat, abilities)
  local p = setmetatable({}, P)
  p.m = P.buildModel(parent, hat)
  p.light = OmniLight3D.new("glow")
  p.light.light_color = Color(1.0, 0.9, 0.5)
  p.light.light_energy = 0.35
  p.light.omni_range = 5
  p.light.position = Vector3(0, 0.9, -0.55)
  p.m.root:add_child(p.light)
  p.abilities = abilities or {}
  p.maxHp = 4
  p:spawn(0, 0, 0, 0)
  return p
end

function P:spawn(x, y, z, h)
  self.x, self.y, self.z = x, y, z
  self.vx, self.vy, self.vz = 0, 0, 0
  self.yaw = math.atan(math.sin(h), -math.cos(h))
  self.ground, self.coyote, self.buffer = nil, 0, 0
  self.airJumps, self.hoverT, self.hovering = 1, HOVER_TIME, false
  self.spinT, self.spinCd, self.pounding, self.poundT = 0, 0, false, 0
  self.dashing, self.dashCd, self.airDash = 0, 0, true
  self.lightT, self.lightCd = 0, 0
  self.hp, self.inv, self.dead = self.maxHp, 1, nil
  self.vine, self.rail, self.flight, self.inCannon = nil, nil, nil, nil
  self.squash, self.jumping, self.walk, self.blink, self.land = 0, false, 0, 2, 0
  self.safeX, self.safeY, self.safeZ = x, y, z
  self.m.root.visible = true
end

function P:hurt(g, fx, fz, dmg)
  if self.inv > 0 or self.dead or self.flight or g.god then return end
  self.hp = self.hp - (dmg or 1)
  self.inv = 1.5
  g.sfx("hurt")
  g.shake(0.25)
  g.fx.burst(self.x, self.y + 0.8, self.z, "hurt")
  if self.hp <= 0 then self:die(g) return end
  if not self.rail then
    local dx, dz = self.x - (fx or self.x), self.z - (fz or self.z)
    local d = math.sqrt(dx * dx + dz * dz)
    if d < 0.01 then dx, dz, d = -math.sin(self.yaw), -math.cos(self.yaw), 1 end
    self.vx, self.vz, self.vy = dx / d * 7, dz / d * 7, 7
    self.ground, self.pounding, self.dashing, self.knock = nil, false, 0, 0.25
    if self.vine then self.vine.held = false self.vine = nil end
  end
end

function P:die(g)
  if self.dead then return end
  self.dead = 1.3
  self.hp = 0
  g.sfx("die")
  g.fx.burst(self.x, math.max(self.y, g.world.killY + 1) + 0.6, self.z, "poof")
  self.m.root.visible = false
  if self.vine then self.vine.held = false self.vine = nil end
  self.rail, self.flight, self.inCannon = nil, nil, nil
end

function P:bounce(v)
  self.vy = v
  self.ground, self.pounding, self.jumping = nil, false, false
  self.airJumps, self.hoverT, self.airDash = 1, HOVER_TIME, true
  self.squash = -0.25
end

-- параболический перелёт (лиана, цветок-пушка)
function P:fly(tx, ty, tz, T, height)
  self.flight = { t = 0, T = T, x = self.x, y = self.y, z = self.z, tx = tx, ty = ty, tz = tz, h = height }
  self.yaw = math.atan(tx - self.x, tz - self.z)
  self.ground, self.pounding, self.dashing, self.jumping = nil, false, 0, false
  self.airJumps, self.hoverT, self.airDash = 1, HOVER_TIME, true
end

-- ───────────── столкновения ─────────────
function P:collide(g, h)
  local w = g.world
  local list, n = w:query(self.x, self.z, 2)
  -- по вертикали
  local oldY = self.y
  self.y = self.y + self.vy * h
  local landed = nil
  for i = 1, n do
    local c = list[i]
    local top, bottom = c.y + c.hy, c.y - c.hy
    if self.y < top and self.y + HEIGHT > bottom and World.footprint(c, self.x, self.z) < RADIUS * 0.75 then
      local moved = math.abs(c.dy or 0)
      if self.vy <= 0 and oldY >= top - 0.3 - moved then
        self.y, landed = top, c
      elseif self.vy > 0 and oldY + HEIGHT <= bottom + 0.25 + moved then
        self.y, self.vy = bottom - HEIGHT, 0
      end
    end
  end
  -- по горизонтали
  self.x, self.z = self.x + self.vx * h, self.z + self.vz * h
  for i = 1, n do
    local c = list[i]
    local top, bottom = c.y + c.hy, c.y - c.hy
    if self.y < top - 0.02 and self.y + HEIGHT > bottom + 0.02 then
      local d, nx, nz = World.footprint(c, self.x, self.z)
      if d < RADIUS then
        if top - self.y <= 0.45 and (self.ground or self.vy <= 0) then
          self.y, landed = top, c
          if self.vy < 0 then self.vy = 0 end
        else
          self.x, self.z = self.x + nx * (RADIUS - d), self.z + nz * (RADIUS - d)
        end
      end
    end
  end
  -- прилипание к опоре, уезжающей вниз
  if not landed and self.ground and self.vy <= 0 then
    local top, c = w:groundAt(self.x, self.y, self.z, 0.1)
    if top and self.y - top < 0.35 then self.y, landed = top, c end
  end
  return landed
end

-- ───────────── обновление ─────────────
function P:update(g, dt, ctl)
  local w = g.world
  if self.dead then
    self.dead = self.dead - dt
    if self.dead <= 0 then g.respawn() end
    return
  end
  self.inv = math.max(0, self.inv - dt)
  self.spinT = math.max(0, self.spinT - dt)
  self.spinCd = math.max(0, self.spinCd - dt)
  self.dashCd = math.max(0, self.dashCd - dt)
  self.lightT = math.max(0, self.lightT - dt)
  self.knock = math.max(0, (self.knock or 0) - dt)
  self.jumpHeld = ctl.jumpHeld

  if ctl.spin and self.spinCd <= 0 and not self.pounding and not self.inCannon then
    self.spinT, self.spinCd = 0.36, 0.5
    g.sfx("spin")
  end
  if self.spinT > 0.1 then g.attack("spin", self.x, self.y + 0.6, self.z, 1.85) end
  if ctl.light and self.abilities.light and self.lightT <= 0 then
    self.lightT = 6
    g.sfx("light")
    g.fx.burst(self.x, self.y + 1, self.z, "magic")
  end

  if self.inCannon then
    local c = self.inCannon
    c.t = c.t - dt
    if c.t <= 0 then
      self.inCannon = nil
      self.m.root.visible = true
      local d = U.dist2(c.cn.tx, c.cn.tz, self.x, self.z)
      self:fly(c.cn.tx, c.cn.ty + 0.1, c.cn.tz, d / 20 + 0.55, 5 + d * 0.08)
      g.sfx("cannon")
      g.fx.burst(self.x, self.y + 1, self.z, "poof")
    end
  elseif self.flight then
    local f = self.flight
    f.t = math.min(f.t + dt, f.T)
    local k = f.t / f.T
    local px, py, pz = self.x, self.y, self.z
    self.x, self.z = U.lerp(f.x, f.tx, k), U.lerp(f.z, f.tz, k)
    self.y = U.lerp(f.y, f.ty, k) + math.sin(k * math.pi) * f.h
    self.vx, self.vy, self.vz = (self.x - px) / dt, (self.y - py) / dt, (self.z - pz) / dt
    if k >= 1 then
      self.flight = nil
      self.vx, self.vz, self.vy = self.vx * 0.3, self.vz * 0.3, -2
    end
    self:grabVine(g)
  elseif self.vine then
    self:swing(g, dt, ctl)
  elseif self.rail then
    self:ride(g, dt, ctl)
  else
    self:move(g, dt, ctl)
  end

  if self.y < w.killY then
    g.sfx("splash")
    self:die(g)
  end
  self:animate(g, dt, ctl)
end

function P:move(g, dt, ctl)
  local w = g.world
  local ab = self.abilities
  local grounded = self.ground ~= nil
  -- движущаяся опора несёт с собой
  if grounded then
    local c = self.ground
    if not c.on then self.ground, grounded = nil, false
    elseif c.dynamic then self.x, self.y, self.z = self.x + c.dx, self.y + c.dy, self.z + c.dz end
  end
  if grounded then
    self.coyote = 0.13
    self.airJumps, self.hoverT, self.airDash = 1, HOVER_TIME, true
  else
    self.coyote = self.coyote - dt
  end
  self.buffer = ctl.jump and 0.13 or self.buffer - dt

  local mx, mz = ctl.mx or 0, ctl.mz or 0
  local moving = mx * mx + mz * mz > 0.02
  if self.knock <= 0 and self.dashing <= 0 then
    local acc = grounded and 75 or 40
    local speed = SPEED * (self.spinT > 0 and 1.1 or 1)
    self.vx = U.approach(self.vx, mx * speed, acc * dt)
    self.vz = U.approach(self.vz, mz * speed, acc * dt)
  end
  if moving then self.yaw = U.lerpAngle(self.yaw, math.atan(mx, mz), math.min(1, dt * 14)) end

  if self.buffer > 0 and not self.pounding then
    if self.coyote > 0 then
      self.vy, self.buffer, self.coyote = JUMP, 0, 0
      self.ground, grounded, self.jumping = nil, false, true
      self.squash = -0.3
      g.sfx("jump")
      g.fx.burst(self.x, self.y, self.z, "dust")
    elseif ab.double and self.airJumps > 0 then
      self.airJumps, self.buffer = self.airJumps - 1, 0
      self.vy, self.jumping = JUMP * 0.95, true
      self.hoverT = HOVER_TIME
      self.squash, self.bubbleT = -0.25, 0.45
      g.sfx("bubble")
    end
  end
  if self.jumping and not ctl.jumpHeld and self.vy > 4.5 then self.vy, self.jumping = self.vy * 0.55, false end

  -- рывок
  if ctl.dash and ab.dash and self.dashCd <= 0 and (grounded or self.airDash) and not self.pounding then
    self.dashing, self.dashCd = 0.24, 0.55
    if not grounded then self.airDash = false end
    local fx, fz = math.sin(self.yaw), math.cos(self.yaw)
    if moving then
      local l = math.sqrt(mx * mx + mz * mz)
      fx, fz = mx / l, mz / l
      self.yaw = math.atan(fx, fz)
    end
    self.vx, self.vz = fx * 21, fz * 21
    g.sfx("dash")
  end

  -- удар сверху
  if ctl.pound and not grounded and not self.pounding and self.dashing <= 0 then
    self.pounding, self.poundT, self.jumping = true, 0.16, false
    g.sfx("spin")
  end

  self.hovering = false
  if self.dashing > 0 then
    self.dashing = self.dashing - dt
    self.vy = 0
    if math.floor(self.dashing * 40) % 2 == 0 then g.fx.burst(self.x, self.y + 0.5, self.z, "trail") end
    if self.dashing <= 0 then self.vx, self.vz = self.vx * 0.38, self.vz * 0.38 end
  elseif self.pounding then
    self.poundT = self.poundT - dt
    self.vx, self.vz = self.vx * 0.85, self.vz * 0.85
    self.vy = self.poundT > 0 and 1.5 or -27
  else
    self.vy = self.vy - GRAVITY * (self.vy < 0 and 1.15 or 1) * dt
    if self.vy < -24 then self.vy = -24 end
    if not grounded and ctl.jumpHeld and self.vy < -1.7 and self.hoverT > 0 then
      self.vy, self.hovering = -1.7, true
      self.hoverT = self.hoverT - dt
      self.hoverFx = (self.hoverFx or 0) - dt
      if self.hoverFx <= 0 then self.hoverFx = 0.09 g.fx.burst(self.x, self.y - 0.05, self.z, "trail") g.sfx("hover") end
    end
  end

  local fallSpeed = self.vy
  local landed
  local steps = math.max(1, math.ceil(dt / (1 / 120)))
  local h = dt / steps
  for _ = 1, steps do
    local c = self:collide(g, h)
    if c then
      landed = c
      if self.vy < 0 then self.vy = 0 end
      self.ground = c
    else
      self.ground = nil
    end
  end

  if landed then
    if not grounded then
      if fallSpeed < -6 then
        self.squash = math.min(0.35, -fallSpeed * 0.018)
        g.sfx("land")
        g.fx.burst(self.x, self.y, self.z, "dust")
      end
      self.jumping = false
    end
    if landed.bounce then
      local pw = landed.bounce
      if self.pounding then pw = pw * 1.15 end
      self:bounce(pw)
      if landed.onBounce then landed.onBounce(g) end
    else
      if self.pounding then
        self.pounding = false
        g.sfx("thud")
        g.shake(0.3)
        g.fx.ring(self.x, self.y + 0.1, self.z, 2.8)
        g.attack("pound", self.x, self.y + 0.4, self.z, 2.8)
        if landed.onPound then landed.onPound(g) end
      end
      if landed.onStand then landed.onStand(g) end
      if not landed.dynamic and not landed.ghost and self.vy == 0 then self.safeX, self.safeY, self.safeZ = self.x, self.y, self.z end
    end
  end

  self:grabVine(g)
  if w.cannons then
    for _, c in ipairs(w.cannons) do
      if U.dist2(c.x, c.z, self.x, self.z) < 1.35 and self.y < c.y + 2.6 and self.y > c.y - 0.5 then
        self.inCannon = { cn = c, t = 0.65 }
        self.x, self.y, self.z = c.x, c.y + 0.5, c.z
        self.vx, self.vy, self.vz, self.ground = 0, 0, 0, nil
        self.m.root.visible = false
        g.sfx("creak")
        break
      end
    end
  end
  if w.rails then
    for _, r in ipairs(w.rails) do
      local a = r.pts[1]
      if U.dist2(a[1], a[3], self.x, self.z) < 1.5 and math.abs(self.y - a[2]) < 2.2 then
        self.rail = { r = r, s = 0.1, off = math.max(0, self.y - a[2]), v = 0 }
        self.ground, self.pounding, self.dashing = nil, false, 0
        g.sfx("creak")
        g.hint("Пробел — перепрыгнуть колючки")
        break
      end
    end
  end
end

function P:grabVine(g)
  local w = g.world
  if not w.vines or self.vine then return end
  for _, v in ipairs(w.vines) do
    if v ~= self.lastVine then
      local dx, dy, dz = self.x - v.x, self.y + 0.9 - (v.y - v.len * 0.9), self.z - v.z
      if dx * dx + dz * dz < 6.8 and dy > -2.6 and dy < 2.6 then
        local tx, tz = v.tx - v.x, v.tz - v.z
        local l = math.sqrt(tx * tx + tz * tz)
        self.vine = v
        v.held = true
        v.fx, v.fz = tx / l, tz / l
        v.ang, v.av = -0.62, 0
        v.release = false
        self.flight, self.pounding, self.dashing, self.ground = nil, false, 0, nil
        self.airJumps, self.hoverT, self.airDash = 1, HOVER_TIME, true
        g.sfx("creak")
        return
      end
    end
  end
end

function P:swing(g, dt, ctl)
  local v = self.vine
  v.av = v.av - (20 / v.len) * math.sin(v.ang) * dt
  v.ang = v.ang + v.av * dt
  local L = v.len * 0.92
  self.x = v.x + v.fx * math.sin(v.ang) * L
  self.z = v.z + v.fz * math.sin(v.ang) * L
  self.y = v.y - math.cos(v.ang) * L - 0.9
  self.yaw = math.atan(v.fx, v.fz)
  self.vx, self.vy, self.vz = 0, 0, 0
  -- лиана наклоняется вместе с Мико
  v.node.rotation = Vector3(-v.fz * v.ang, 0, v.fx * v.ang)
  if ctl.jump then v.release = true end
  if v.release and v.ang > 0.12 then
    v.held = false
    self.vine, self.lastVine = nil, v
    local d = U.dist2(v.tx, v.tz, self.x, self.z)
    self:fly(v.tx, v.ty, v.tz, d / 15 + 0.35, 1.6 + d * 0.07)
    g.sfx("jump")
  end
end

function P:ride(g, dt, ctl)
  local rd = self.rail
  local r = rd.r
  local prev = rd.s
  rd.s = rd.s + 11 * dt
  if ctl.jump and rd.off <= 0.01 then rd.v = 10.5 g.sfx("jump") end
  rd.v = rd.v - GRAVITY * dt
  rd.off = math.max(0, rd.off + rd.v * dt)
  if rd.off == 0 then rd.v = 0 end
  if rd.s >= r.len then
    local x, y, z, dx, dz = r.at(r.len)
    self.x, self.y, self.z = x, y + rd.off, z
    self.vx, self.vz, self.vy = dx * 9, dz * 9, 9
    self.rail = nil
    return
  end
  local x, y, z, dx, dz = r.at(rd.s)
  self.x, self.y, self.z = x, y + rd.off, z
  self.vx, self.vy, self.vz = 0, 0, 0
  self.yaw = math.atan(dx, dz)
  for _, s in ipairs(r.obstacles) do
    if prev < s + 0.6 and rd.s > s - 0.6 and rd.off < 0.75 then self:hurt(g) end
  end
  if math.floor(rd.s * 3) % 2 == 0 then g.fx.burst(x, y, z, "dust") end
end

-- ───────────── анимация ─────────────
function P:animate(g, dt, ctl)
  local m = self.m
  local t = g.time
  m.root.position = Vector3(self.x, self.y, self.z)
  local yaw = self.yaw
  if self.spinT > 0 then yaw = yaw + (1 - self.spinT / 0.36) * TAU * 2 end
  m.root.rotation = Vector3(0, yaw, 0)
  local speed = math.sqrt(self.vx * self.vx + self.vz * self.vz)
  local grounded = self.ground ~= nil
  local run = grounded and U.clamp(speed / SPEED, 0, 1) or 0
  self.walk = self.walk + dt * (6 + speed * 1.25)
  local sw = math.sin(self.walk) * run

  self.squash = U.approach(self.squash, 0, dt * 1.6)
  local breathe = grounded and run < 0.1 and math.sin(t * 2.6) * 0.018 or 0
  local sq = self.squash
  m.body.scale = Vector3(1 + sq * 0.6 - breathe, 1 - sq + breathe, 1 + sq * 0.6 - breathe)

  local lean = run * 0.13 + (self.dashing > 0 and 0.6 or 0)
  local tilt = 0
  if self.pounding then tilt = self.poundT > 0 and (0.16 - self.poundT) / 0.16 * TAU or 0 end
  if self.rail then lean = 0.2 end
  if self.vine then lean = -self.vine.ang * 0.6 end
  m.body.rotation = Vector3(lean + tilt, 0, 0)
  m.body.position = Vector3(0, grounded and math.abs(math.cos(self.walk)) * run * 0.07 or 0, 0)

  for i = 1, 2 do
    local s = i == 1 and 1 or -1
    local foot, arm = m.feet[i], m.arms[i]
    if grounded then
      foot.position = Vector3(0.17 * s, 0.09 + math.max(0, sw * s) * 0.14, math.cos(self.walk) * s * run * 0.17)
    else
      foot.position = Vector3(0.17 * s, 0.14, -0.04 + s * 0.04)
    end
    local ax, az = -sw * s * 0.9, 0.12 * s
    if self.vine then ax, az = 0, 2.7 * s
    elseif self.spinT > 0 then az = 1.55 * s
    elseif not grounded then az = (self.hovering and 1.3 or 0.8) * s + math.sin(t * 12) * 0.1 * s end
    arm.rotation = Vector3(ax, 0, az)
    local droop = U.clamp(self.vy * 0.035, -0.45, 0.4)
    m.ears[i].rotation = Vector3(0, i == 1 and 0 or math.pi, 0.62 - droop + math.sin(t * 2.2 + i) * 0.06 + math.abs(sw) * 0.12)
  end

  self.rotorA = (self.rotorA or 0) + dt * (self.hovering and 34 or self.spinT > 0 and 20 or 0)
  if not self.hovering and self.spinT <= 0 then self.rotorA = U.lerpAngle(self.rotorA % TAU, math.sin(t * 1.7) * 0.25, math.min(1, dt * 6)) end
  m.rotor.rotation = Vector3(0, self.rotorA, 0)
  local rs = self.hovering and 1.45 or 1
  m.rotor.scale = Vector3(rs, rs, rs)
  m.tail.rotation = Vector3(-U.clamp(self.vy * 0.03, -0.4, 0.4), math.sin(t * 4 + self.walk * run) * 0.35, 0)

  -- голова чуть следит за движением, в покое Мико осматривается
  local idleLook = (run < 0.05 and grounded) and math.sin(t * 0.55) * math.max(0, math.sin(t * 0.21)) * 0.6 or 0
  m.head.rotation = Vector3(self.hovering and -0.12 or 0, idleLook, -sw * 0.05)

  self.blink = self.blink - dt
  local closed = self.blink < 0.11 or self.inv > 1.25
  if self.blink < 0 then self.blink = 2 + (t * 7.3) % 2.5 end
  for i = 1, 2 do m.eyes[i].visible = not closed m.lids[i].visible = closed end

  self.bubbleT = math.max(0, (self.bubbleT or 0) - dt)
  m.bubble.visible = self.bubbleT > 0
  if not self.inCannon then m.root.visible = self.inv <= 0 or (t * 12 % 1) < 0.65 or self.dead ~= nil end
  self.light.light_energy = self.lightT > 0 and 3.2 or 0.35
  self.light.omni_range = self.lightT > 0 and 14 or 5
end

return P
