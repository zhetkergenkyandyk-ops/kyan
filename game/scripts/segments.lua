-- «Кубики», из которых собраны уровни. Курсор стоит у ближнего края следующей секции.
local U = require("res://scripts/util.lua")
local E = require("res://scripts/entities.lua")
local TAU = U.TAU

local S = {}
local PLANK_Y = 0

-- сплошной участок w×len; o.sparks, o.bugs, o.spikies, o.wasps, o.spitters
function S.ground(w, width, len, o)
  o = o or {}
  local x, y, z = w:at(len / 2)
  w:island(x, y, z, width, len, w:yaw())
  w:wayAt(math.min(1.2, len / 4), 0, 0)
  if len > 5 then w:wayAt(len / 2, 0, 0) end
  w:wayAt(len - 0.8, 0, 0)
  if o.sparks then E.sparkLine(w, 2, len - 2, o.side or 0, 0.8, math.floor(len / 2)) end
  local rx, rz = w:right()
  local fx, fz = w:dir()
  local function place(n, fn, across)
    for i = 1, n or 0 do
      local s = len * i / (n + 1)
      local side = (i % 2 == 0 and -1 or 1) * width * 0.12
      local ex, ey, ez = w:at(s, side)
      fn(ex, ey, ez, i, across)
    end
  end
  place(o.bugs, function(ex, ey, ez) E.bug(w, ex, ey, ez, rx, rz, width * 0.25) end)
  place(o.spikies, function(ex, ey, ez) E.spiky(w, ex, ey, ez, rx, rz, width * 0.25) end)
  place(o.wasps, function(ex, ey, ez) E.wasp(w, ex, ey + 0.7, ez) end)
  for i = 1, o.spitters or 0 do
    local side = (i % 2 == 0 and -1 or 1) * (width / 2 - 1)
    local ex, ey, ez = w:at(len * i / ((o.spitters or 1) + 1) + 1, side)
    E.spitter(w, ex, ey, ez)
  end
  w:advance(len)
end

function S.start(w)
  w.spawnX, w.spawnY, w.spawnZ = w:at(3)
  w.spawnH = w.h
  S.ground(w, 10, 10)
end

function S.gap(w, d, up)
  up = up or 0
  E.sparkArc(w, d, 2, math.max(2, math.floor(d / 1.6)), up)
  w:advance(d, up)
end

-- каменные столбики: {{вперёд, вбок, вверх, радиус}, …}; расстояния — от предыдущего
function S.stones(w, list)
  for i, st in ipairs(list) do
    local d, side, up, r = st[1], st[2] or 0, st[3] or 0, st[4] or 1.8
    w:advance(d, up)
    local x, y, z = w:at(r, side)
    w:round(x, y, z, r, true)
    w:way(x, y, z)
    E.spark(w, x, y + 1.3, z)
    w:advance(r * 2)
  end
end

-- платформы: kind = "side" (вбок), "lift" (вверх-вниз), "fwd" (вперёд-назад)
function S.movers(w, kind, n, o)
  o = o or {}
  local period = o.period or 4.5
  w:wayAt(-0.7, 0, 0, "walk", { hold = true })
  for i = 1, n do
    w:advance(kind == "fwd" and 1.5 or 2.2)
    local bx, by, bz = w:at(2)
    local rx, rz = w:right()
    local fx, fz = w:dir()
    local ph = (i - 1) * 0.37 + 0.1
    local pos, travel
    if kind == "side" then
      local amp = o.amp or 3
      pos = function(t) local a = math.sin((t / period + ph) * TAU) * amp return bx + rx * a, by, bz + rz * a end
    elseif kind == "lift" then
      local rise = o.rise or 2.5
      pos = function(t) local a = 0.5 - math.cos((t / period + ph) * TAU) * 0.5 return bx, by + a * rise, bz end
    else
      travel = o.travel or 5
      pos = function(t) local a = (0.5 - math.cos((t / period + ph) * TAU) * 0.5) * travel return bx + fx * a, by, bz + fz * a end
    end
    local col = E.mover(w, "plank_4x4", 2, 2, w:yaw(), pos)
    w:way(bx, by, bz, "ride", { col = col, kind = kind, travel = travel })
    E.spark(w, bx, by + 1.4, bz)
    if kind == "fwd" then w:advance(4 + travel)
    elseif kind == "lift" then w:advance(4, o.rise or 2.5)
    else w:advance(4) end
  end
  w:advance(kind == "fwd" and 1.5 or 2.2)
end

function S.planks(w, n)
  for i = 1, n do
    w:advance(1.6)
    local side = (i % 2 == 0 and -0.8 or 0.8)
    local x, y, z = w:at(1.5, side)
    E.falling(w, x, y, z, w:yaw())
    w:way(x, y, z)
    E.spark(w, x, y + 1.2, z)
    w:advance(3)
  end
  w:advance(1.8)
end

-- гриб подбрасывает на высокий уступ
function S.mushroomUp(w, up, name)
  S.ground(w, 8, 8)
  w:advance(-2.4)
  local x, y, z = w:at(0)
  E.mushroom(w, name or w.theme.mush, x, y, z, math.sqrt(2 * 30 * (up + 2.2)))
  w:trimWays(x, z, 2.2)
  w:way(x, y + 1.05, z, "bounce", { rise = up })
  for i = 1, 4 do E.spark(w, x, y + 2 + i * up / 4.5, z) end
  w:advance(2.4)
  w:advance(1.2, up)
end

-- цепочка грибов над пропастью
function S.mushroomHop(w, n, spacing)
  spacing = spacing or 6.5
  for i = 1, n do
    w:advance(i == 1 and 3 or spacing)
    local x, y, z = w:at(0, (i % 2 == 0 and -1 or 1) * 1.2, -1.2)
    E.mushroom(w, w.theme.mush, x, y, z, 13)
    w:way(x, y + 1.05, z, "bounce")
    E.spark(w, x, y + 3.6, z)
  end
  w:advance(5.5)
end

function S.vines(w, n)
  local len = 5
  w:wayAt(-0.6, 0, 0, "walk")
  for i = 1, n do
    local ax, ay, az = w:at(3.6, 0, len + 1.4)
    local landS = i < n and 7.6 or 9
    local tx, ty, tz
    -- с лианы долетают прямо до следующей, с последней — на площадку
    if i < n then tx, ty, tz = w:at(3.6 + landS - 1.4, 0, -0.1) else tx, ty, tz = w:at(9.6, 0, 0.1) end
    E.vine(w, ax, ay, az, len, tx, ty, tz)
    w:wayAt(3.6, 0, 1.2, "vine", { land = i == n })
    for k = 1, 3 do local x, y, z = w:at(1.4 + k * 1.6, 0, 1.2) E.spark(w, x, y, z) end
    w:advance(i < n and landS or 8.8)
  end
  -- площадка приземления задаётся следующей секцией
end

function S.cannon(w, dist, up)
  S.ground(w, 8, 8)
  local x, y, z = w:at(-2.2)
  local tx, ty, tz = w:at(-2.2 + dist + 4, 0, up or 0)
  E.cannon(w, x, y, z, tx, ty, tz)
  w:trimWays(x, z, 2.2)
  w:way(x, y, z, "cannon")
  for i = 1, 6 do
    local k = i / 7
    E.spark(w, U.lerp(x, tx, k), U.lerp(y, ty, k) + math.sin(k * math.pi) * (5 + dist * 0.08) + 0.6, U.lerp(z, tz, k))
  end
  w:advance(dist, up or 0)
end

-- скоростной спуск по ветке
function S.rail(w, len, drop, curve, nObst)
  local x0, y0, z0 = w:at(-1.5, 0, 0.6)
  local pts = { { x0, y0, z0 } }
  local n = 6
  for i = 1, n do
    local k = i / n
    local x, y, z = w:at(len * k, math.sin(k * math.pi * 2) * (curve or 3), 0.6 - drop * k)
    pts[#pts + 1] = { x, y, z }
  end
  local obst = {}
  for i = 1, nObst or 0 do obst[#obst + 1] = 9 + (len - 16) * (i - 0.5) / nObst end
  local r = E.rail(w, pts, obst)
  w:trimWays(x0, z0, 2.2)
  w:way(x0, y0 - 0.6, z0, "rail")
  for s = 5, r.len - 3, 3 do
    local x, y, z = r.at(s)
    E.spark(w, x, y + 1.0, z)
  end
  w:advance(len + 3, -drop)
end

function S.spinners(w, n, o)
  o = o or {}
  local len = n * 8 + 2 >= 20 and 20 or 16
  local x, y, z = w:at(len / 2)
  w:island(x, y, z, len == 20 and 10 or 8, len, w:yaw(), true)
  w:wayAt(1, 0, 0)
  for i = 1, n do
    local sx, sy, sz = w:at(len * i / (n + 1))
    E.spinner(w, sx, sy, sz, (i % 2 == 0 and -1 or 1) * (o.speed or 1.7), i * 1.3)
    local px, py, pz = w:at(len * i / (n + 1), 2.4, 1.6)
    E.spark(w, px, py, pz)
  end
  w:wayAt(len - 0.8, 0, 0)
  w:advance(len)
end

function S.thornRun(w, rows)
  local len = rows * 5 + 3
  len = len <= 16 and 16 or 20
  local x, y, z = w:at(len / 2)
  w:island(x, y, z, len == 16 and 8 or 10, len, w:yaw(), true)
  w:wayAt(0.8, 0, 0)
  local width = len == 16 and 8 or 10
  for i = 1, rows do
    local s = len * i / (rows + 1)
    for side = -width / 2 + 0.8, width / 2 - 0.8, 1.45 do
      local tx, ty, tz = w:at(s, side)
      E.thorns(w, tx, ty, tz, 0.8)
    end
    local px, py, pz = w:at(s, 0, 2.3)
    E.spark(w, px, py, pz)
  end
  w:wayAt(len - 0.8, 0, 0)
  w:advance(len)
end

function S.stompers(w, n)
  local len = 20
  local x, y, z = w:at(len / 2)
  w:island(x, y, z, 10, 20, w:yaw(), true)
  w:wayAt(1, 0, 0)
  for i = 1, n do
    local s = len * i / (n + 1)
    local px, py, pz = w:at(s)
    E.stomper(w, px, py, pz, w:yaw(), i * 0.23)
    for side = -1, 1, 2 do
      local bx, by, bz = w:at(s, side * 3.3)
      U.model(w:chunk(bx, bz), "column", bx, by, bz)
      w:collider({ x = bx, y = by + 5, z = bz, r = 0.7, h = 5 })
    end
    E.spark(w, px, py + 0.9, pz)
  end
  w:wayAt(len - 0.8, 0, 0)
  w:advance(len)
end

function S.geysers(w, n)
  w:advance(1.8)
  for i = 1, n do
    local side = (i % 2 == 0 and -1 or 1) * 1.3
    local x, y, z = w:at(2.5, side)
    w:round(x, y, z, 2.5, true)
    w:way(x, y, z)
    local gx, gy, gz = w:at(2.5, side + (i % 2 == 0 and 0.9 or -0.9))
    E.geyser(w, gx, gy, gz, i * 0.31, 3)
    E.spark(w, x, y + 1.2, z)
    w:advance(7.2)
  end
end

function S.lilies(w, n)
  for i = 1, n do
    w:advance(i == 1 and 2.6 or 3.6)
    local x, y, z = w:at(0.8, math.sin(i * 1.9) * 2, -0.1)
    E.lily(w, x, y, z, 1.5)
    w:way(x, y, z)
    E.spark(w, x, y + 1.3, z)
  end
  w:advance(3.6)
end

-- плот из листа: отчаливает, когда на него встали
function S.raft(w, len, o)
  o = o or {}
  local x0, y0, z0 = w:at(3.4)
  local x1, y1, z1 = w:at(len - 3.4)
  local state = { s = 0, go = false, idle = 0 }
  local L = U.dist2(x0, z0, x1, z1)
  local col = E.mover(w, "lilypad", 2.6, 2.6, w:yaw(), function() local k = state.s return U.lerp(x0, x1, k), y0, U.lerp(z0, z1, k) end, 2.4)
  local standing = 0
  col.onStand = function() standing = 0.25 end
  E.add(w, {
    x = x0, y = y0, z = z0, range = 1e9, always = true,
    reset = function() state.s, state.go = 0, false end,
    update = function(e, g, dt)
      standing = standing - dt
      if standing > 0 then state.go, state.idle = true, 0 else state.idle = state.idle + dt end
      if state.go and state.s < 1 then
        if state.idle > 4 then state.go, state.s = false, 0
        else state.s = math.min(1, state.s + dt * 6 / L) end
      elseif state.s >= 1 and state.idle > 3 then state.s, state.go = 0, false end
    end,
  })
  w:wayAt(-0.8, 0, 0, "walk", { hold = true })
  w:way(x0, y0, z0, "ride", { col = col, kind = "raft" })
  w:way(x1, y1, z1, "raftEnd", { col = col, state = state })
  local rx, rz = w:right()
  for i = 1, o.wasps or 2 do
    local x, y, z = w:at(len * i / ((o.wasps or 2) + 1), (i % 2 == 0 and -1.5 or 1.5), 0.9)
    E.wasp(w, x, y, z)
  end
  for s = 6, len - 6, 2.5 do
    local x, y, z = w:at(s, 0, 1)
    E.spark(w, x, y, z)
  end
  w:advance(len)
end

-- погоня: гигантское семя катится следом по извилистой дороге
function S.chase(w, pieces, speed)
  S.ground(w, 8, 8, { sparks = true })
  local cpx, cpy, cpz = w:at(-4)
  E.checkpoint(w, cpx + 2.6, cpy, cpz, w:yaw())
  w:advance(2.5)
  local back = { w:at(-9) }
  local pts = { back }
  local trig = { w:at(3.5) }
  for i = 1, pieces do
    local x, y, z = w:at(8)
    w:island(x, y, z, 8, 16, w:yaw(), true)
    pts[#pts + 1] = { w:at(1) }
    w:wayAt(2, 0, 0)
    local kind = i % 3
    if kind == 1 then
      local tx, ty, tz = w:at(8, -2.3) E.thorns(w, tx, ty, tz)
      tx, ty, tz = w:at(11, 2.3) E.thorns(w, tx, ty, tz)
    elseif kind == 2 then
      local bx, by, bz = w:at(9, 1.8) U.model(w:chunk(bx, bz), "column", bx, by, bz) w:collider({ x = bx, y = by + 5, z = bz, r = 0.7, h = 5 })
    else
      local bx, by, bz = w:at(10, -1.8) E.bug(w, bx, by, bz, 1, 0, 0.8)
    end
    w:wayAt(14.5, 0, 0)
    E.sparkLine(w, 3, 13, 0, 0.8, 5)
    pts[#pts + 1] = { w:at(15) }
    w:advance(16)
    if i < pieces then
      E.sparkArc(w, 3.4, 1.6, 2)
      w:advance(3.4, -0.6)
      if i % 2 == 1 then w:turn(i % 4 == 1 and 35 or -35) end
    end
  end
  pts[#pts + 1] = { w:at(1) }
  E.boulder(w, pts, speed or 6.4, { trig[1], trig[3] })
  w:advance(4, 0)
  -- семя срывается в пропасть; дальше — спасительный берег
  local x, y, z = w:at(5)
  w:island(x, y, z, 10, 10, w:yaw())
  w:wayAt(3, 0, 0)
  E.checkpoint(w, x, y, z, w:yaw())
  w:advance(10)
end

-- башня: спиральный подъём, снизу поднимается лава
function S.climb(w, steps, noFirefly)
  S.ground(w, 8, 8)
  w:advance(3)
  local cx, cy, cz = w:at(7)
  local h0 = w.h
  U.model(w:chunk(cx, cz), "trunk1", cx, cy - 12, cz, 1.25, (steps * 1.45 + 24) / 40, 1.25)
  w:collider({ x = cx, y = cy + steps * 1.45 + 1, z = cz, r = 2.6, h = steps * 1.45 + 12 })
  local base = math.atan(-math.sin(h0) * 1, math.cos(h0) * 1)
  local R = 6
  local rising = { y = cy - 9, on = false }
  local plane = MeshInstance3D.new("rising")
  plane.mesh = 5
  plane.plane_size = Vector2(44, 44)
  plane.position = Vector3(cx, rising.y, cz)
  plane.albedo_color = Color(1.0, 0.35, 0.05, 1)
  plane.emission = Color(1.0, 0.3, 0.02)
  plane.emission_energy = 2.2
  w.root:add_child(plane)
  local topY = cy + steps * 1.45
  for i = 1, steps do
    local a = base + i * 0.62
    local x, z = cx + math.cos(a) * R, cz + math.sin(a) * R
    local y = cy + i * 1.45
    w:round(x, y, z, 1.8, true)
    w:way(x, y, z, "climb")
    if i % 2 == 0 then E.spark(w, x, y + 1.3, z) end
    if i % 7 == 4 then E.bug(w, x, y, z, -math.sin(a), math.cos(a), 0.7) end
    if i == math.floor(steps / 2) and not noFirefly then E.firefly(w, x + math.cos(a) * 3.2, y + 1.2, z + math.sin(a) * 3.2) w:round(x + math.cos(a) * 3.2, y, z + math.sin(a) * 3.2, 1.2, true) end
  end
  local a = base + steps * 0.62
  E.add(w, {
    x = cx, y = cy, z = cz, range = 1e9, always = true,
    reset = function() rising.y, rising.on = cy - 9, false end,
    update = function(e, g, dt)
      local p = g.player
      if not rising.on and p.y > cy + 2 and U.dist2(p.x, p.z, cx, cz) < 12 and p.y < topY then
        rising.on = true
        g.sfx("rumble")
        g.hint("Лава поднимается! Вверх!")
      end
      if rising.on then
        rising.y = math.min(rising.y + dt * 0.75, topY - 3.5)
        if p.y < rising.y and U.dist2(p.x, p.z, cx, cz) < 22 then p:die(g) end
      end
      plane.position = Vector3(cx, rising.y + math.sin(g.time * 2) * 0.1, cz)
    end,
  })
  -- выход с вершины: продолжаем по касательной
  local lx, lz = cx + math.cos(a) * R, cz + math.sin(a) * R
  local tx, tz = -math.sin(a), math.cos(a)
  w.h = math.atan(tx, -tz)
  w.cx, w.cy, w.cz = lx + tx * 2.6, topY, lz + tz * 2.6
  w:advance(0, 0)
  S.ground(w, 8, 8)
  local px, py, pz = w:at(-4)
  E.checkpoint(w, px, py, pz, w:yaw())
end

-- площадь с тремя тотемами: зажги все вихрем — ворота откроются
function S.totems(w)
  local x, y, z = w:at(10)
  w:island(x, y, z, 16, 16, w:yaw(), true)
  x, y, z = w:at(10)
  w:wayAt(3, 0, 0)
  local gx, gy, gz = w:at(17.4)
  local gate = E.gate(w, gx, gy, gz, 8, w:yaw())
  local left = 3
  local function lit(g)
    left = left - 1
    if left == 0 then gate.open(g) g.hint("Ворота открыты!") else g.hint("Тотем проснулся. Осталось: " .. left) end
  end
  local spots = { { 6, -6 }, { 14, 6 }, { 15, -5.5 } }
  for _, s in ipairs(spots) do
    local tx, ty, tz = w:at(s[1], s[2])
    E.totem(w, tx, ty, tz, w:yaw() + (s[2] < 0 and math.pi / 2 or -math.pi / 2) + math.pi, lit)
    local bx, by, bz = w:at(s[1], s[2] + (s[2] < 0 and 1.6 or -1.6))
    w:way(bx, by, bz, "spin")
  end
  local ex, ey, ez = w:at(9, 0)
  E.wasp(w, ex, ey + 0.7, ez)
  w:wayAt(16, 0, 0)
  w:advance(18)
  local hx, hy, hz = w:at(3)
  w:island(hx, hy, hz, 8, 8, w:yaw())
  w:advance(8)
end

-- засада: ворота откроются, когда все враги побеждены
function S.arena(w, foes)
  local x, y, z = w:at(10)
  w:island(x, y, z, 16, 16, w:yaw(), true)
  local gx, gy, gz = w:at(17.4)
  local gate = E.gate(w, gx, gy, gz, 8, w:yaw())
  w:wayAt(3, 0, 0)
  local left = #foes
  local list = {}
  for i, kind in ipairs(foes) do
    local a = i / #foes * TAU
    local px, py, pz = w:at(10 + math.cos(a) * 4.5, math.sin(a) * 4.5)
    local e
    if kind == "bug" then e = E.bug(w, px, py, pz, math.sin(a), math.cos(a), 1.5)
    elseif kind == "spiky" then e = E.spiky(w, px, py, pz, math.cos(a), -math.sin(a), 1.5)
    elseif kind == "wasp" then e = E.wasp(w, px, py + 0.7, pz)
    else e = E.spitter(w, px, py, pz) end
    list[#list + 1] = e
    e.onDie = function()
      left = left - 1
      if left == 0 then w.pendingOpen = gate end
    end
  end
  local mx, my, mz = w:at(10)
  w:way(mx, my, mz, "fight", { foes = list })
  w:wayAt(16, 0, 0)
  w:advance(18)
  local hx, hy, hz = w:at(3)
  w:island(hx, hy, hz, 8, 8, w:yaw())
  w:advance(8)
end

-- мост из призрачных платформ (нужен Свет)
function S.ghosts(w, n, o)
  o = o or {}
  S.ground(w, 8, 8)
  w:wayAt(-1, 0, 0, "light")
  for i = 1, n do
    w:advance(2.2, o.rise or 0)
    local x, y, z = w:at(1.5, math.sin(i * 1.7) * (o.sway or 2))
    E.ghost(w, x, y, z, w:yaw())
    w:way(x, y, z, "ghost")
    E.spark(w, x, y + 1.2, z)
    w:advance(3)
  end
  w:advance(2.4)
end

function S.crystals(w)
  local x, y, z = w:at(6)
  w:island(x, y, z, 8, 12, w:yaw(), true)
  w:island(x, y, z, 8, 12, w:yaw(), true)
  local gx, gy, gz = w:at(6)
  for side = -1, 1 do
    local cx, cy, cz = w:at(6, side * 2.7)
    E.crystal(w, cx, cy, cz, w:yaw())
  end
  w:wayAt(2.5, 0, 0)
  w:wayAt(8, 0, 0, "dash")
  w:wayAt(11, 0, 0)
  for i = 1, 4 do local px, py, pz = w:at(6.5 + i, 0, 0.8) E.spark(w, px, py, pz) end
  w:advance(12)
end

-- высокие уступы: двойной прыжок
function S.bubbles(w, n, o)
  o = o or {}
  for i = 1, n do
    w:advance(2.5, o.rise or 3.1)
    local x, y, z = w:at(2.5, (i % 2 == 0 and -1 or 1) * 1.5)
    w:round(x, y, z, 2.5, i % 2 == 0)
    w:way(x, y, z, "double")
    for k = 1, 3 do E.spark(w, x, y + 0.6 + k * 0.5, z) end
    w:advance(5)
  end
  w:advance(1)
end

-- широкая пропасть: прыжок + рывок
function S.dashGap(w, d)
  w:wayAt(-0.6, 0, 0)
  E.sparkArc(w, d, 2.2, 6)
  w:advance(d)
  local x, y, z = w:at(4)
  w:island(x, y, z, 8, 8, w:yaw())
  w:wayAt(2.5, 0, 0, "leap")
  w:advance(8)
end

function S.checkpoint(w)
  local x, y, z = w:at(-2.6, 2.4)
  E.checkpoint(w, x, y, z, w:yaw())
end

function S.firefly(w, s, side, up)
  local x, y, z = w:at(s, side, up or 1.2)
  E.firefly(w, x, y, z)
end

function S.page(w, s, side, up)
  local x, y, z = w:at(s, side, up or 1.2)
  E.page(w, x, y, z)
end

-- тайный островок в стороне от тропы: kind = "firefly" | "page"; high — через гриб
function S.secret(w, side, kind, o)
  o = o or {}
  local s, dist = o.s or -4, o.dist or 12
  local sign = side < 0 and -1 or 1
  local x, y, z = w:at(s, sign * dist, o.up or 0)
  w:round(x, y, z, 2.5)
  if o.up and o.up > 2 then
    local mx, my, mz = w:at(s, sign * 6.2, -1)
    E.mushroom(w, w.theme.mush, mx, my, mz, math.sqrt(60 * (o.up + 3)))
  else
    local mx, my, mz = w:at(s, sign * 6.8, -0.3)
    E.lily(w, mx, my, mz, 1.3)
  end
  if kind == "page" then E.page(w, x, y + 1.2, z) else E.firefly(w, x, y + 1.2, z) end
  E.spark(w, x + 1, y + 1, z)
  E.spark(w, x - 1, y + 1, z)
end

function S.goal(w)
  local x, y, z = w:at(5)
  w:island(x, y, z, 10, 10, w:yaw())
  local gx, gy, gz = w:at(7)
  E.goal(w, gx, gy, gz, w:yaw())
  w:wayAt(2, 0, 0)
  w:way(gx, gy, gz, "goal")
  w:advance(10)
end

function S.turn(w, deg)
  -- поворот на круглой площадке
  local x, y, z = w:at(4)
  w:round(x, y, z, 4)
  w:way(x, y, z)
  w:turn(deg)
  w.cx, w.cz = x + math.sin(w.h) * 4, z - math.cos(w.h) * 4
  w:wayAt(-0.7, 0, 0)
end

return S
