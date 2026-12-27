-- Предметы, враги и опасности. Каждый объект: {x,y,z, update(e,g,dt), hit(e,g,kind)}.
local U = require("res://scripts/util.lua")
local World = require("res://scripts/world.lua")
local TAU = U.TAU
local E = {}

local function add(w, e)
  w.ents[#w.ents + 1] = e
  return e
end

local function kill(e)
  e.dead = true
  if e.node then e.node:queue_free() e.node = nil end
end

local function touching(g, e, r, h)
  local p = g.player
  local dy = e.y - (p.y + 0.6)
  return math.abs(dy) < (h or r) and U.dist2(e.x, e.z, p.x, p.z) < r
end

-- ───────────── предметы ─────────────
local function sparkUpdate(e, g, dt)
  local p = g.player
  local dx, dy, dz = p.x - e.x, p.y + 0.7 - e.y, p.z - e.z
  local d2 = dx * dx + dy * dy + dz * dz
  if d2 < 7 then
    local k = math.min(1, dt * (e.pull or 6))
    e.pull = (e.pull or 6) + dt * 30
    e.x, e.y, e.z = e.x + dx * k, e.y + dy * k, e.z + dz * k
    e.node.position = Vector3(e.x, e.y, e.z)
    if d2 < 0.8 then
      g.collect("spark", e)
      kill(e)
      return
    end
  end
  e.node.rotation = Vector3(0, g.time * 3 + e.phase, 0)
end

function E.spark(w, x, y, z)
  w.sparkTotal = w.sparkTotal + 1
  local n = U.model(w:chunk(x, z), "spark", x, y, z)
  return add(w, { x = x, y = y, z = z, node = n, phase = (x + z) % TAU, update = sparkUpdate, range = 14 })
end

function E.sparkLine(w, s0, s1, side, up, n)
  for i = 0, n - 1 do
    local s = n == 1 and s0 or s0 + (s1 - s0) * i / (n - 1)
    local x, y, z = w:at(s, side, up)
    E.spark(w, x, y, z)
  end
end

function E.sparkArc(w, len, height, n, rise)
  for i = 1, n do
    local t = i / (n + 1)
    local x, y, z = w:at(len * t, 0, 1 + math.sin(t * math.pi) * height + (rise or 0) * t)
    E.spark(w, x, y, z)
  end
end

function E.firefly(w, x, y, z)
  w.fireflyTotal = w.fireflyTotal + 1
  local id = w.fireflyTotal
  local n = U.model(w:chunk(x, z), "firefly", x, y, z, 1.4)
  local a = U.model(n, "wing", 0.1, 0.1, -0.05)
  local b = U.model(n, "wing", -0.1, 0.1, -0.05, nil, nil, nil, math.pi)
  return add(w, {
    x = x, y = y, z = z, node = n, range = 40, kind = "firefly", id = id,
    update = function(e, g, dt)
      local bob = math.sin(g.time * 2.4 + id) * 0.18
      e.node.position = Vector3(e.x, e.y + bob, e.z)
      e.node.rotation = Vector3(0, math.atan(g.player.x - e.x, g.player.z - e.z), 0)
      local flap = math.sin(g.time * 40) * 0.7
      a.rotation = Vector3(0, 0, flap)
      b.rotation = Vector3(0, math.pi, flap)
      if touching(g, e, 1.2, 1.4) then
        g.collect("firefly", e)
        kill(e)
      end
    end,
  })
end

function E.page(w, x, y, z)
  w.pageTotal = w.pageTotal + 1
  local n = U.model(w:chunk(x, z), "page", x, y, z, 1.3)
  return add(w, {
    x = x, y = y, z = z, node = n, range = 40, kind = "page",
    update = function(e, g, dt)
      e.node.position = Vector3(e.x, e.y + math.sin(g.time * 2) * 0.15, e.z)
      e.node.rotation = Vector3(0, g.time * 1.5, 0)
      if touching(g, e, 1.2, 1.5) then
        g.collect("page", e)
        kill(e)
      end
    end,
  })
end

-- ───────────── враги ─────────────
local function enemyDie(e, g)
  g.fx.burst(e.x, e.y + 0.5, e.z, "poof")
  g.sfx("pop")
  for i = 1, 3 do
    local a = i * TAU / 3
    E.spark(g.world, e.x + math.cos(a) * 0.9, e.y + 0.8, e.z + math.sin(a) * 0.9)
    g.world.sparkTotal = g.world.sparkTotal - 1
  end
  kill(e)
  if e.onDie then e.onDie() end
end

-- контакт с врагом: сверху — прыжок на голову, сбоку — урон
local function contact(e, g, r, top, stompable)
  local p = g.player
  if U.dist2(e.x, e.z, p.x, p.z) > r + 0.4 then return end
  local dy = p.y - e.y
  if dy > top or dy < -1.3 then return end
  if p.pounding or (stompable and p.vy < -1 and dy > top * 0.45) then
    p:bounce(p.jumpHeld and 12.5 or 9)
    g.sfx("stomp")
    enemyDie(e, g)
  elseif p.dashing > 0 then
    enemyDie(e, g)
  else
    p:hurt(g, e.x, e.z)
  end
end

local function walkPatrol(e, g, dt, speed)
  local d = e.dirSign
  e.s = e.s + d * dt * speed
  if e.s > e.len then e.s, e.dirSign = e.len, -1 elseif e.s < -e.len then e.s, e.dirSign = -e.len, 1 end
  e.x, e.z = e.ox + e.px * e.s, e.oz + e.pz * e.s
  e.yawT = math.atan(e.px * e.dirSign, e.pz * e.dirSign)
  e.yaw = U.lerpAngle(e.yaw or e.yawT, e.yawT, dt * 8)
end

-- walker: bug (можно топтать) и spiky (только вихрь или удар сверху)
local function walker(w, name, x, y, z, px, pz, len, speed, stompable)
  local n = U.model(w:chunk(x, z), name, x, y, z)
  return add(w, {
    x = x, y = y, z = z, ox = x, oz = z, px = px, pz = pz, len = len, s = 0, dirSign = 1, node = n, range = 35, enemy = true,
    update = function(e, g, dt)
      walkPatrol(e, g, dt, speed)
      e.node.position = Vector3(e.x, e.y + math.abs(math.sin(g.time * 9)) * 0.06, e.z)
      e.node.rotation = Vector3(0, e.yaw, math.sin(g.time * 9) * 0.07)
      contact(e, g, 0.65, 1.05, stompable)
    end,
    hit = function(e, g, kind) enemyDie(e, g) end,
  })
end

function E.bug(w, x, y, z, px, pz, len) return walker(w, "bug", x, y, z, px, pz, len or 2.5, 1.8, true) end
function E.spiky(w, x, y, z, px, pz, len) return walker(w, "spiky", x, y, z, px, pz, len or 2.5, 1.4, false) end

local function orbShot(w, x, y, z, vx, vy, vz)
  local n = U.model(w:chunk(x, z), "orb", x, y, z, 0.7)
  return add(w, {
    x = x, y = y, z = z, node = n, range = 60, life = 3.5, enemy = true, projectile = true,
    update = function(e, g, dt)
      e.life = e.life - dt
      e.x, e.y, e.z = e.x + vx * dt, e.y + vy * dt, e.z + vz * dt
      e.node.position = Vector3(e.x, e.y, e.z)
      if touching(g, e, 0.75, 0.9) then
        g.player:hurt(g, e.x - vx, e.z - vz)
        kill(e)
      elseif e.life <= 0 then
        kill(e)
      end
    end,
    hit = function(e, g) g.fx.burst(e.x, e.y, e.z, "poof") kill(e) end,
  })
end

function E.spitter(w, x, y, z)
  local n = U.model(w:chunk(x, z), "spitter", x, y, z)
  return add(w, {
    x = x, y = y, z = z, node = n, range = 35, enemy = true, t = 1.5,
    update = function(e, g, dt)
      local p = g.player
      local dx, dz = p.x - e.x, p.z - e.z
      local d = math.sqrt(dx * dx + dz * dz)
      e.node.rotation = Vector3(0, math.atan(dx, dz), 0)
      if d < 14 then
        e.t = e.t - dt
        local k = e.t < 0.45 and 1 + (0.45 - e.t) * 0.6 or 1
        e.node.scale = Vector3(k, 2 - k, k)
        if e.t <= 0 and d > 1.5 then
          e.t = 2.4
          local sp = 8
          orbShot(g.world, e.x + dx / d * 0.6, e.y + 1.2, e.z + dz / d * 0.6, dx / d * sp, (p.y + 0.6 - e.y - 1.2) / (d / sp), dz / d * sp)
          g.sfx("spit")
        end
      end
      contact(e, g, 0.55, 1.7, true)
    end,
    hit = function(e, g) enemyDie(e, g) end,
  })
end

function E.wasp(w, x, y, z)
  local n = U.model(w:chunk(x, z), "wasp", x, y, z)
  local wl = U.model(n, "wing", 0.1, 0.85, 0, 1.5)
  local wr = U.model(n, "wing", -0.1, 0.85, 0, 1.5, nil, nil, math.pi)
  return add(w, {
    x = x, y = y, z = z, ox = x, oz = z, node = n, range = 35, enemy = true, phase = x % TAU,
    update = function(e, g, dt)
      local p = g.player
      local dx, dz = p.x - e.ox, p.z - e.oz
      local tx, tz = e.ox, e.oz
      if math.sqrt(dx * dx + dz * dz) < 6 then tx, tz = p.x, p.z end
      local ex, ez = tx - e.x, tz - e.z
      local d = math.sqrt(ex * ex + ez * ez)
      if d > 0.1 then
        local st = math.min(d, dt * 2.3)
        e.x, e.z = e.x + ex / d * st, e.z + ez / d * st
      end
      local yy = e.y + math.sin(g.time * 3 + e.phase) * 0.25
      e.node.position = Vector3(e.x, yy, e.z)
      e.node.rotation = Vector3(0, math.atan(p.x - e.x, p.z - e.z), 0)
      local flap = math.sin(g.time * 55) * 0.8
      wl.rotation = Vector3(0, 0, flap)
      wr.rotation = Vector3(0, math.pi, flap)
      contact(e, g, 0.55, 1.0, true)
    end,
    hit = function(e, g) enemyDie(e, g) end,
  })
end

-- ───────────── опасности ─────────────
function E.thorns(w, x, y, z, s)
  s = s or 1
  local n = U.model(w:chunk(x, z), "thorns", x, y, z, s)
  return add(w, {
    x = x, y = y, z = z, range = 20,
    update = function(e, g)
      local p = g.player
      if p.y < e.y + 0.7 * s and p.y > e.y - 0.5 and U.dist2(e.x, e.z, p.x, p.z) < 0.85 * s then p:hurt(g, e.x, e.z) end
    end,
  })
end

-- вращающаяся колючая перекладина: надо перепрыгивать
function E.spinner(w, x, y, z, speed, phase)
  local n = U.model(w:chunk(x, z), "spinner", x, y + 0.55, z)
  U.model(w:chunk(x, z), "post", x, y, z)
  return add(w, {
    x = x, y = y, z = z, range = 30, always = true,
    update = function(e, g)
      local a = g.time * speed + (phase or 0)
      n.rotation = Vector3(0, a, 0)
      local p = g.player
      if p.y > e.y + 0.95 or p.y + 1.2 < e.y + 0.2 then return end
      local ux, uz = math.cos(a), -math.sin(a)
      local dx, dz = p.x - e.x, p.z - e.z
      local along = U.clamp(dx * ux + dz * uz, -3.8, 3.8)
      if U.dist2(dx, dz, ux * along, uz * along) < 0.65 then p:hurt(g, p.x - ux, p.z - uz) end
    end,
  })
end

-- каменный пресс
function E.stomper(w, x, y, z, yaw, phase)
  local n = U.model(w:chunk(x, z), "stomper", x, y + 3.6, z, nil, nil, nil, yaw)
  local col = w:collider({ x = x, y = y + 6, z = z, hx = 1.4, hz = 1.4, h = 2.4, yaw = yaw, dynamic = true })
  return add(w, {
    x = x, y = y, z = z, range = 40, always = true,
    update = function(e, g, dt)
      local t = (g.time * 0.42 + phase) % 1
      local h
      if t < 0.5 then h = 3.8
      elseif t < 0.6 then h = 3.8 * (1 - ((t - 0.5) / 0.1) ^ 2)
      elseif t < 0.75 then h = 0
      else h = 3.8 * U.smooth((t - 0.75) / 0.25) end
      local prev = e.h or h
      e.h = h
      n.position = Vector3(x, y + h, z)
      col.y = y + h + 1.2
      local p = g.player
      if h < prev and World.footprint(col, p.x, p.z) < 0.25 and p.y < y + h + 0.1 and p.y + 1.3 > y + h then
        p:hurt(g, x, z)
        local dx, dz = p.x - x, p.z - z
        local rx, rz = math.cos(yaw), -math.sin(yaw)
        local side = (dx * rx + dz * rz) >= 0 and 1 or -1
        p.x, p.z = x + rx * side * 2.2, z + rz * side * 2.2
      end
      if h < 0.05 and prev >= 0.05 then g.shake(0.15, x, z) g.sfx("thud", x, z) end
    end,
  })
end

-- огненный гейзер: горит по расписанию
function E.geyser(w, x, y, z, phase, period)
  U.model(w:chunk(x, z), "vent", x, y, z)
  local glow = U.model(w:chunk(x, z), "vent_glow", x, y, z)
  local fl = U.model(w:chunk(x, z), "flame", x, y, z)
  fl.visible = false
  return add(w, {
    x = x, y = y, z = z, range = 30, phase = phase or 0, period = period or 3,
    update = function(e, g)
      local t = (g.time / e.period + e.phase) % 1
      local on = t > 0.62
      local warn = t > 0.45
      glow.visible = warn or (g.time * 2 % 1) < 0.5
      fl.visible = on
      if on then
        local k = U.smooth((t - 0.62) * 9) * (1 + math.sin(g.time * 30) * 0.08)
        fl.scale = Vector3(1, k, 1)
        local p = g.player
        if p.y < e.y + 3 and p.y + 1 > e.y and U.dist2(e.x, e.z, p.x, p.z) < 1.0 then p:hurt(g, e.x, e.z) end
      end
    end,
  })
end

-- гигантское семя, катящееся по пути pts
function E.boulder(w, pts, speed, trigger)
  local n = U.model(w.root, "boulder_seed", pts[1][1], pts[1][2] + 2, pts[1][3])
  n.visible = false
  local e = { x = pts[1][1], y = pts[1][2], z = pts[1][3], range = 1e9, always = true, active = false, i = 1, t = 0, roll = 0 }
  function e.reset()
    e.active, e.i, e.t, e.done = false, 1, 0, false
    n.visible = false
  end
  function e.update(e, g, dt)
    local p = g.player
    if not e.active then
      if not e.done and U.dist2(p.x, p.z, trigger[1], trigger[2]) < 3.5 then
        e.active = true
        n.visible = true
        g.sfx("rumble")
        g.hint("Беги! Гигантское семя!")
      end
      return
    end
    local a, b = pts[e.i], pts[e.i + 1]
    local len = math.max(U.dist2(a[1], a[3], b[1], b[3]), 0.1)
    local sp = speed
    -- резинка: не отстаёт слишком далеко, но и не давит мгновенно
    if U.dist2(p.x, p.z, e.x, e.z) > 18 then sp = speed * 1.3 end
    e.t = e.t + sp * dt / len
    while e.t >= 1 do
      e.i, e.t = e.i + 1, e.t - 1
      if e.i >= #pts then
        e.active, e.done = false, true
        n.visible = false
        g.fx.burst(e.x, e.y + 2, e.z, "poof")
        g.sfx("thud")
        return
      end
      a, b = pts[e.i], pts[e.i + 1]
    end
    e.x, e.y, e.z = U.lerp(a[1], b[1], e.t), U.lerp(a[2], b[2], e.t), U.lerp(a[3], b[3], e.t)
    e.roll = e.roll + sp * dt / 2.1
    n.position = Vector3(e.x, e.y + 2 + math.abs(math.sin(e.roll * 2)) * 0.2, e.z)
    n.rotation = Vector3(e.roll, math.atan(b[1] - a[1], b[3] - a[3]), 0)
    g.shake(0.05, e.x, e.z)
    if U.dist2(p.x, p.z, e.x, e.z) < 2.3 and p.y < e.y + 4 then g.player:die(g) end
  end
  return add(w, e)
end

-- ───────────── механизмы ─────────────
-- платформа, движущаяся по функции pos(t) → x,y,z
function E.mover(w, model, hx, hz, yaw, pos, scale)
  local x, y, z = pos(0)
  local n = U.model(w.root, model, x, y, z, scale, nil, nil, yaw)
  local c = w:collider({ x = x, y = y, z = z, hx = hx, hz = hz, h = 0.5, yaw = yaw, dynamic = true })
  c.pos = pos
  local e = { x = x, y = y, z = z, range = 60, always = true, col = c }
  function e.update(e, g, dt)
    local nx, ny, nz = pos(g.time)
    c.dx, c.dy, c.dz = nx - c.x, ny - (c.y + c.hy), nz - c.z
    c.x, c.y, c.z = nx, ny - c.hy, nz
    e.x, e.y, e.z = nx, ny, nz
    n.position = Vector3(nx, ny, nz)
  end
  add(w, e)
  return c, e
end

-- доска, которая срывается вниз
function E.falling(w, x, y, z, yaw)
  local n = U.model(w:chunk(x, z), "plank_3x3", x, y, z, nil, nil, nil, yaw)
  local state = { t = -1, fall = 0, v = 0 }
  local col = w:collider({ x = x, y = y, z = z, hx = 1.5, hz = 1.5, h = 0.5, yaw = yaw, dynamic = true })
  col.onStand = function(g) if state.t < 0 then state.t = 0 g.sfx("creak") end end
  local e = { x = x, y = y, z = z, range = 45, always = true }
  function e.reset()
    state.t, state.fall, state.v = -1, 0, 0
    col.on, col.y, col.dy = true, y - 0.25, 0
    n.position = Vector3(x, y, z)
  end
  function e.update(e, g, dt)
    if state.t < 0 then return end
    state.t = state.t + dt
    if state.t < 0.55 then
      n.position = Vector3(x + math.sin(g.time * 60) * 0.06, y, z + math.cos(g.time * 47) * 0.06)
    elseif state.t < 3.6 then
      state.v = state.v + 16 * dt
      state.fall = state.fall + state.v * dt
      local ny = y - state.fall - 0.25
      col.dy = ny - col.y
      col.y = ny
      if state.fall > 3 then col.on = false end
      n.position = Vector3(x, y - state.fall, z)
    else
      e.reset()
    end
  end
  return add(w, e)
end

-- кувшинка: тонет под ногами и всплывает
function E.lily(w, x, y, z, r)
  r = r or 1.4
  local n = U.model(w:chunk(x, z), "lilypad", x, y, z, r / 1.3, 1, r / 1.3, (x + z) % TAU)
  local col = w:collider({ x = x, y = y, z = z, r = r, h = 0.4, dynamic = true })
  local sink, pressed = 0, 0
  col.onStand = function() pressed = 0.12 end
  return add(w, {
    x = x, y = y, z = z, range = 45, always = true,
    update = function(e, g, dt)
      pressed = pressed - dt
      if pressed > 0 then sink = math.min(sink + dt * 0.95, 2.2) else sink = math.max(sink - dt * 1.4, 0) end
      local ny = y - sink + math.sin(g.time * 1.6 + x) * 0.04
      col.dy = ny - (col.y + col.hy)
      col.y = ny - col.hy
      n.position = Vector3(x, ny, z)
    end,
  })
end

-- гриб-батут
function E.mushroom(w, name, x, y, z, power, s)
  s = s or 1
  local n = U.model(w:chunk(x, z), name, x, y, z, s)
  local squash = 0
  local col = w:collider({ x = x, y = y + 1.05 * s, z = z, r = 1.15 * s, h = 1.05 * s })
  col.bounce = power
  col.onBounce = function(g) squash = 1 g.sfx("boing") end
  return add(w, {
    x = x, y = y, z = z, range = 40,
    update = function(e, g, dt)
      if squash > 0 then
        squash = math.max(0, squash - dt * 2.6)
        local k = math.sin(squash * 14) * squash * 0.28
        n.scale = Vector3(s * (1 + k), s * (1 - k), s * (1 + k))
      end
    end,
  })
end

function E.vine(w, x, y, z, len, tx, ty, tz)
  local knot = U.model(w:chunk(x, z), "vine_knot", x, y, z)
  local n = U.model(w:chunk(x, z), "vine", x, y, z, 1, len / 6, 1)
  local v = { x = x, y = y, z = z, len = len, node = n, tx = tx, ty = ty, tz = tz, sway = 0 }
  w.vines = w.vines or {}
  w.vines[#w.vines + 1] = v
  add(w, {
    x = x, y = y, z = z, range = 45,
    update = function(e, g, dt)
      if not v.held then n.rotation = Vector3(math.sin(g.time * 1.3 + x) * 0.06, 0, math.sin(g.time * 1.1 + z) * 0.06) end
    end,
  })
  return v
end

-- цветок-пушка: залезь — и он выстрелит в цель по дуге
function E.cannon(w, x, y, z, tx, ty, tz)
  local yaw = math.atan(tx - x, tz - z)
  local n = U.model(w:chunk(x, z), "cannon", x, y, z)
  n.rotation = Vector3(0.35, yaw, 0)
  w.cannons = w.cannons or {}
  w.cannons[#w.cannons + 1] = { x = x, y = y, z = z, tx = tx, ty = ty, tz = tz, node = n }
end

-- ветка-рельс: скользишь, прыжком перескакиваешь шипы
function E.rail(w, pts, obstacles)
  local r = { pts = pts, len = 0, seg = {}, obstacles = {} }
  for i = 1, #pts - 1 do
    local a, b = pts[i], pts[i + 1]
    local dx, dy, dz = b[1] - a[1], b[2] - a[2], b[3] - a[3]
    local l = math.sqrt(dx * dx + dy * dy + dz * dz)
    r.seg[i] = { start = r.len, len = l }
    r.len = r.len + l
    local m = MeshInstance3D.new("rail")
    m.mesh = 4
    m.top_radius, m.bottom_radius, m.height = 0.2, 0.2, l + 0.1
    m.albedo_texture = "res://assets/tex/bark_brown_02_col.jpg"
    m.normal_texture = "res://assets/tex/bark_brown_02_nor.jpg"
    m.uv1_scale = Vector3(2, l / 2, 1)
    local cx, cy, cz = (a[1] + b[1]) / 2, (a[2] + b[2]) / 2, (a[3] + b[3]) / 2
    m.position = Vector3(cx, cy - 0.2, cz)
    local horiz = math.sqrt(dx * dx + dz * dz)
    m.rotation = Vector3(math.pi / 2 - math.atan(dy, horiz), math.atan(dx, dz), 0)
    w:chunk(cx, cz):add_child(m)
  end
  function r.at(s)
    for i = 1, #r.seg do
      local g = r.seg[i]
      if s <= g.start + g.len or i == #r.seg then
        local t = (s - g.start) / g.len
        local a, b = pts[i], pts[i + 1]
        return U.lerp(a[1], b[1], t), U.lerp(a[2], b[2], t), U.lerp(a[3], b[3], t), (b[1] - a[1]) / g.len, (b[3] - a[3]) / g.len
      end
    end
  end
  for _, s in ipairs(obstacles or {}) do
    local x, y, z = r.at(s)
    r.obstacles[#r.obstacles + 1] = s
    U.model(w:chunk(x, z), "thorns", x, y - 0.1, z, 0.6)
  end
  w.rails = w.rails or {}
  w.rails[#w.rails + 1] = r
  return r
end

-- тотемы открывают лианные ворота
function E.totem(w, x, y, z, yaw, onLit)
  local ch = w:chunk(x, z)
  U.model(ch, "totem", x, y, z, nil, nil, nil, yaw)
  local eyes = U.model(ch, "totem_eyes", x, y, z, nil, nil, nil, yaw)
  eyes.visible = false
  w:collider({ x = x, y = y + 1.9, z = z, r = 0.55, h = 1.9 })
  local e = { x = x, y = y + 0.8, z = z, range = 30, lit = false, totem = true }
  function e.update(e, g) end
  function e.hit(e, g)
    if e.lit then return end
    e.lit = true
    eyes.visible = true
    g.sfx("chime")
    g.fx.burst(x, y + 2, z, "magic")
    onLit(g)
  end
  return add(w, e)
end

-- стена, которая исчезает по команде
function E.gate(w, x, y, z, width, yaw, model)
  local nodes = {}
  local holder = U.node(w:chunk(x, z))
  local rx, rz = math.cos(yaw), -math.sin(yaw)
  local count = math.floor(width / 1.1) + 1
  for i = 0, count do
    local s = -width / 2 + width * i / count
    U.model(holder, model or "thorns", x + rx * s, y, z + rz * s, 1, 3, 1, i)
  end
  local col = w:collider({ x = x, y = y + 7, z = z, hx = width / 2 + 0.5, hz = 0.5, h = 7, yaw = yaw, dynamic = true })
  local gate = {}
  function gate.open(g)
    if not col.on then return end
    col.on = false
    holder.visible = false
    g.fx.burst(x, y + 1.5, z, "magic")
    g.sfx("gate")
  end
  function gate.close()
    col.on = true
    holder.visible = true
  end
  return gate
end

-- кристалл, который разбивается только рывком
function E.crystal(w, x, y, z, yaw)
  local n = U.model(w:chunk(x, z), "crystal", x, y, z, 1.25, nil, nil, yaw)
  local col = w:collider({ x = x, y = y + 5, z = z, hx = 1.3, hz = 0.5, h = 5, yaw = yaw, dynamic = true })
  return add(w, {
    x = x, y = y, z = z, range = 30,
    update = function(e, g)
      local p = g.player
      if p.dashing > 0 and U.dist2(p.x, p.z, x, z) < 2.0 and p.y < y + 3 then
        col.on = false
        g.fx.burst(x, y + 1, z, "crystal")
        g.sfx("crystal")
        kill(e)
        n:queue_free()
      end
    end,
  })
end

-- призрачная платформа: твёрдая, только пока горит свет Мико
function E.ghost(w, x, y, z, yaw)
  local n = MeshInstance3D.new("ghost")
  n.mesh = 1
  n.size = Vector3(3, 0.35, 3)
  n.position = Vector3(x, y - 0.18, z)
  n.rotation = Vector3(0, yaw, 0)
  n.transparency = 1
  n.emission = Color(0.2, 0.9, 0.8)
  n.cast_shadow = false
  w:chunk(x, z):add_child(n)
  local col = w:collider({ x = x, y = y, z = z, hx = 1.5, hz = 1.5, h = 0.35, yaw = yaw, ghost = true })
  local solid = nil
  return add(w, {
    x = x, y = y, z = z, range = 45,
    update = function(e, g)
      local lit = g.player.lightT > 0
      col.on = lit
      local blink = lit and g.player.lightT < 1.2 and (g.time * 8 % 1) < 0.5
      if lit ~= solid or blink ~= e.blink then
        solid, e.blink = lit, blink
        n.albedo_color = Color(0.4, 1.0, 0.9, lit and (blink and 0.4 or 0.85) or 0.12)
        n.emission_energy = lit and 1.4 or 0.25
      end
    end,
  })
end

function E.checkpoint(w, x, y, z, yaw)
  local ch = w:chunk(x, z)
  U.model(ch, "post", x, y, z, 0.6)
  local lamp = U.model(ch, "bubble", x, y + 1.15, z, 0.3)
  local flame = U.model(ch, "orb_light", x, y + 1.15, z, 0.55)
  flame.visible = false
  local e = { x = x, y = y, z = z, range = 30 }
  function e.update(e, g)
    if e.on then
      flame.position = Vector3(x, y + 1.2 + math.sin(g.time * 3) * 0.08, z)
    elseif U.dist2(g.player.x, g.player.z, x, z) < 4 and math.abs(g.player.y - y) < 3 then
      e.on = true
      flame.visible = true
      g.checkpoint(x, y, z, w.h)
      g.sfx("checkpoint")
      g.fx.burst(x, y + 1.3, z, "magic")
    end
  end
  return add(w, e)
end

function E.goal(w, x, y, z, yaw)
  U.model(w:chunk(x, z), "portal", x, y, z, nil, nil, nil, yaw)
  local core = U.model(w:chunk(x, z), "heart_gem", x, y + 1.9, z, 1.2)
  return add(w, {
    x = x, y = y, z = z, range = 40, goal = true,
    update = function(e, g)
      core.rotation = Vector3(0, g.time * 2, 0)
      if U.dist2(g.player.x, g.player.z, x, z) < 1.4 and math.abs(g.player.y - y) < 3 then g.finish() end
    end,
  })
end

E.kill = kill
E.add = add
E.orbShot = orbShot
return E
