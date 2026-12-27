-- Бот проходит каждый уровень по подсказкам пути: проверка, что всё проходимо.
-- Урон выключен (god), но падения и гигантское семя убивают по-настоящему.
--   lua5.4 test/bot.lua [ид уровня…] [-v]
package.path = (arg[0]:match("^(.*)/[^/]*$") or ".") .. "/?.lua;" .. package.path
local H = require("harness")
H.game()
local A, g = H.api, H.api.g
local World = H.env.require("res://scripts/world.lua")
local L = H.env.require("res://scripts/levels.lua")

local DT = 1 / 60
local verbose = false

local function dist(ax, az, bx, bz) return math.sqrt((ax - bx) ^ 2 + (az - bz) ^ 2) end

local function setMove(dx, dz)
  local h = A.camS.h + A.camS.yawOff
  local ix = dx * math.cos(h) + dz * math.sin(h)
  local iy = dx * math.sin(h) - dz * math.cos(h)
  H.keys.move_right = math.max(0, ix)
  H.keys.move_left = math.max(0, -ix)
  H.keys.move_forward = math.max(0, iy)
  H.keys.move_back = math.max(0, -iy)
end

local function toward(x, z, stop)
  local p = g.player
  local dx, dz = x - p.x, z - p.z
  local d = math.sqrt(dx * dx + dz * dz)
  if d < (stop or 0.15) then setMove(0, 0) return d end
  local k = math.min(1, d / 1.2)
  if d > 1.2 then k = 1 end
  setMove(dx / d * k, dz / d * k)
  return d, dx / d, dz / d
end

local function tap(a) H.just[a] = true H.keys[a] = true end

local function step()
  H.frame(DT)
  H.keys.jump = H.holdJump or nil
  H.keys.fire, H.keys.pound, H.keys.dash, H.keys.light = nil, nil, nil, nil
end

local function skipTalk()
  local n = 0
  while A.ui:talking() and n < 200 do
    H.press("jump") H.frame(DT) H.release("jump")
    n = n + 1
  end
end

-- есть ли опора чуть впереди
local function groundAhead(dx, dz, d)
  local p = g.player
  local top, c = g.world:groundAt(p.x + dx * d, p.y, p.z + dz * d, 0.5)
  return top and top > p.y - 0.7, c
end

local st = {}

local function jumpNow()
  tap("jump")
  H.holdJump = true
  st.airFor = 0
end

-- прыжковая навигация к точке q. Возвращает расстояние.
local function platform(q, o)
  o = o or {}
  local p = g.player
  local d, dx, dz = toward(q.x, q.z, o.stop or 0.25)
  dx, dz = dx or 0, dz or 0
  local up = q.y - p.y
  if p.ground then
    H.holdJump = false
    if d > 0.7 then
      local need = false
      if not groundAhead(dx, dz, 0.55) then need = true end
      if up > 0.45 and d < math.max(3.6, up * 1.1) then need = true end
      if need then jumpNow() end
    elseif up > 0.45 then jumpNow() end
  else
    st.airFor = (st.airFor or 0) + DT
    H.holdJump = true
    if p.abilities.double and p.airJumps > 0 and p.vy < 0.5 and d > 0.8 and (up > -0.3 or d > 5 or p.hoverT <= 0.05) then
      if up > 0.2 or d > 4 or p.hoverT <= 0.05 then jumpNow() end
    end
    if o.dash and p.abilities.dash and p.airDash and p.dashCd <= 0 and d > 4.5 and p.vy < 1 then tap("dash") end
  end
  return d
end

local function reached(q, r, ry)
  local p = g.player
  return p.ground and dist(p.x, p.z, q.x, q.z) < (r or 1.2) and math.abs(p.y - q.y) < (ry or 1.3)
end

local function nearestIndex(x, y, z, path)
  local best, bd = 1, 1e9
  for i, q in ipairs(path) do
    local d = dist(q.x, q.z, x, z) + math.abs(q.y - y) * 2
    if d < bd then best, bd = i, d end
  end
  return best
end

-- один шаг политики для точки path[i]; возвращает следующий индекс
local function policy(path, i)
  local p = g.player
  local w = g.world
  local q = path[i]
  local act = q.act
  local nxt = path[i + 1]

  if p.flight or p.inCannon then
    st.flew = true
    if nxt and (act == "cannon" or act == "vine") then toward(q.act == "cannon" and nxt.x or p.x, q.act == "cannon" and nxt.z or p.z) end
    H.holdJump = true
    return i
  end

  if p.vine then
    st.flew = true
    if st.vine and st.vine ~= p.vine and act == "vine" then st.vine = p.vine return i + 1 end
    st.vine = p.vine
    setMove(0, 0)
    st.hang = (st.hang or 0) + DT
    H.holdJump = false
    if st.hang > 0.3 then tap("jump") st.hang = 0 end
    return i
  end

  if p.rail then
    st.flew = true
    local r = p.rail.r
    H.holdJump = false
    for _, s in ipairs(r.obstacles) do
      if s > p.rail.s and s - p.rail.s < 2.6 and p.rail.off <= 0.01 then tap("jump") end
    end
    return i
  end

  if act == "vine" then
    if st.flew and not p.vine then
      if p.ground and dist(p.x, p.z, q.x, q.z) > 2 then return i + 1 end
      -- летим к следующей лиане или площадке
      if nxt then toward(nxt.x, nxt.z) end
      H.holdJump = true
      if p.ground then return i + 1 end
      return i
    end
    local d, dx, dz = toward(q.x, q.z)
    if p.ground then
      H.holdJump = false
      if (dx and not groundAhead(dx, dz, 0.6)) or d < 2.5 then jumpNow() end
    else H.holdJump = true end
    return i
  end

  if act == "cannon" then
    if st.flew then
      if nxt then platform(nxt) end
      if p.ground then return i + 1 end
      return i
    end
    platform(q, { stop = 0.05 })
    return i
  end

  if act == "rail" then
    if st.flew and not p.rail then
      if nxt then platform(nxt) end
      if p.ground then return i + 1 end
      return i
    end
    platform(q, { stop = 0.05 })
    return i
  end

  if act == "bounce" then
    if not st.bounced then
      if p.vy > 12.6 and not p.ground then st.bounced = true end
      local d = toward(q.x, q.z)
      if p.ground then
        H.holdJump = false
        if d < 3.2 then jumpNow() end
      else H.holdJump = false end
      return i
    end
    -- на взлёте держим курс к следующей точке
    if nxt then
      if p.y < nxt.y + 0.3 and p.vy > 0 and (q.rise or 0) > 1 then toward(q.x, q.z) else platform(nxt) end
      if reached(nxt) then return i + 2 end
      if nxt.act == "bounce" and p.vy > 12.6 and st.airFor and st.airFor > 0.4 and dist(p.x, p.z, nxt.x, nxt.z) < 1.8 then return i + 1 end
      st.airFor = (st.airFor or 0) + DT
    end
    return i
  end

  if act == "ride" then
    local c = q.col
    local onIt = p.ground == c
    local top = c.y + c.hy
    if onIt then
      H.holdJump = false
      toward(c.x, c.z, 0.3)
      st.rode = true
      if q.kind == "raft" then return i + 1 end
      -- ждём, пока можно допрыгнуть до следующей точки
      if nxt then
        local nx, ny, nz = nxt.x, nxt.y, nxt.z
        if nxt.col then nx, ny, nz = nxt.col.x, nxt.col.y + nxt.col.hy, nxt.col.z end
        local d = dist(c.x, c.z, nx, nz)
        local reach = 7.3
        if d < reach and ny - top < 1.6 then return i + 1 end
      end
    else
      local d = dist(p.x, p.z, c.x, c.z)
      if p.ground then
        st.rode = false
        H.holdJump = false
        local prev = path[i - 1]
        local ready = true
        if prev and prev.col then
          if p.ground == prev.col then toward(prev.col.x, prev.col.z, 0.3) end
        elseif prev then
          ready = dist(p.x, p.z, prev.x, prev.z) <= 1.6
          if not ready then toward(prev.x, prev.z) else setMove(0, 0) end
        end
        if ready and d < 7 and top - p.y < 1.6 then toward(c.x, c.z) jumpNow() end
      else
        platform({ x = c.x, y = top, z = c.z })
      end
    end
    return i
  end

  if act == "raftEnd" then
    local c = q.col
    if q.state.s >= 0.99 then return i + 1 end
    toward(c.x, c.z, 0.3)
    H.holdJump = false
    if p.ground ~= c and not p.ground then H.holdJump = true end
    return i
  end

  if act == "spin" then
    platform(q, { stop = 0.6 })
    local near = false
    for _, e in ipairs(w.ents) do
      if e.totem and dist(e.x, e.z, q.x, q.z) < 2.5 then
        near = true
        if e.lit then return i + 1 end
        if dist(p.x, p.z, e.x, e.z) < 2.0 then tap("fire") else if reached(q) then toward(e.x, e.z) end end
      end
    end
    assert(near, "нет тотема у точки spin")
    return i
  end

  if act == "fight" then
    local target, bd
    for _, e in ipairs(q.foes) do
      if not e.dead then
        local d = dist(p.x, p.z, e.x, e.z)
        if not bd or d < bd then target, bd = e, d end
      end
    end
    if not target then return i + 1 end
    H.holdJump = false
    toward(target.x, target.z, 0.8)
    if bd < 2.0 then tap("fire") end
    if target.y > p.y + 1.2 and bd < 2.5 and p.ground then jumpNow() end
    return i
  end

  if act == "light" then
    platform(q)
    if reached(q, 1.3) then tap("light") return i + 1 end
    return i
  end

  if act == "ghost" then
    if p.lightT < 2 then tap("light") end
    platform(q)
    if reached(q, 1.4) then return i + 1 end
    return i
  end

  if act == "dash" then
    platform(q)
    for _, e in ipairs(w.ents) do
      if not e.dead and dist(p.x, p.z, e.x, e.z) < 3 and p.dashCd <= 0 and dist(e.x, e.z, q.x, q.z) < 6 and p.ground then tap("dash") end
    end
    if reached(q, 1.4) then return i + 1 end
    return i
  end

  if act == "leap" then
    platform(q, { dash = true })
    if reached(q, 2.5) then return i + 1 end
    return i
  end

  if act == "goal" then
    platform(q, { stop = 0.05 })
    return i
  end

  -- walk / climb / double
  local r = (act == "climb" or act == "double") and 1.3 or 1.3
  platform(q, { stop = 0.2 })
  if reached(q, r, 1.0) then return i + 1 end
  if not p.ground and act == "walk" and not q.hold and nxt and dist(p.x, p.z, q.x, q.z) < 1.2 then
    local top = w:groundAt(p.x, p.y, p.z, 0.1)
    local solid = top and math.abs(top - q.y) < 0.6
    for k = 1, 4 do
      local t = w:groundAt(p.x + (nxt.x - p.x) * k / 4, p.y, p.z + (nxt.z - p.z) * k / 4, 0.1)
      if not t or t < q.y - 0.6 then solid = false end
    end
    if solid then return i + 1 end
  end
  -- точка уже позади (пролетели)
  if p.ground and nxt and nxt.act == "walk" and dist(p.x, p.z, nxt.x, nxt.z) < 1.3 and math.abs(p.y - nxt.y) < 1 then return i + 2 end
  return i
end

local function runLevel(lv)
  A.closeMenu()
  -- способности, которые у игрока будут к этой главе
  local sv = A.save()
  sv.bosses = {}
  if lv.ch >= 2 then sv.bosses.drummer = true end
  if lv.ch >= 3 then sv.bosses.frog = true end
  if lv.ch >= 4 then sv.bosses.beetle = true end
  A.startLevel(lv)
  skipTalk()
  g.god = true
  st = {}
  H.holdJump = false
  local w = g.world
  local path = w.path
  local i, stuck, total, deaths = 1, 0, 0, 0
  local wasDead = false
  local got = {}
  while true do
    if A.mode() == "results" then
      return true, total, deaths, nil, A.run()
    end
    if g.player.dead then
      if not wasDead then
        deaths = deaths + 1
        wasDead = true
        if verbose then print(string.format("   падение у точки %d (%s) pos %.1f %.1f %.1f", i, path[math.min(i, #path)].act, g.player.x, g.player.y, g.player.z)) end
        if deaths > 8 then return false, total, deaths, "слишком много падений у точки " .. i .. " (" .. path[math.min(i, #path)].act .. ")" end
      end
      setMove(0, 0)
      step()
    else
      if wasDead then
        wasDead = false
        local c = g.check
        i = nearestIndex(c[1], c[2], c[3], path)
        st, stuck = {}, 0
      end
      if A.ui:talking() then skipTalk() end
      local q = path[math.min(i, #path)]
      if verbose and i >= (tonumber(H.watch) or 1e9) then
        local b
        for _, e in ipairs(w.ents) do if e.roll then b = e break end end
        print(string.format("   i=%d p %.2f %.2f %.2f v %.1f b %s %.1f %.1f hp=%d dead=%s", i, g.player.x, g.player.y, g.player.z, g.player.vy, b and tostring(b.active), b and b.x or 0, b and b.z or 0, g.player.hp, tostring(g.player.dead)))
      end
      local ni = policy(path, math.min(i, #path))
      step()
      if ni ~= i then
        if verbose then print(string.format("  %6.1f c  %d→%d (%s)  pos %.1f %.1f %.1f", total, i, ni, q.act, g.player.x, g.player.y, g.player.z)) end
        i, stuck, st = ni, 0, {}
      else
        stuck = stuck + DT
        if stuck > 25 then
          local p = g.player
          return false, total, deaths, string.format("застрял у точки %d/%d (%s): игрок %.1f %.1f %.1f, цель %.1f %.1f %.1f, ground=%s",
            i, #path, q.act, p.x, p.y, p.z, q.x, q.y, q.z, tostring(p.ground ~= nil))
        end
      end
    end
    total = total + DT
    if total > 600 then return false, total, deaths, "слишком долго" end
  end
end

local ids = {}
for _, a in ipairs(arg) do if a == "-v" then verbose = true elseif a:match("^@") then H.watch = a:sub(2) verbose = true else ids[#ids + 1] = a end end
local failed = 0
for _, lv in ipairs(L.list) do
  local pick = #ids == 0
  for _, id in ipairs(ids) do if id == lv.id then pick = true end end
  if pick then
    local ok, t, deaths, err, run = runLevel(lv)
    if ok then
      print(string.format("%-4s OK   %5.1f c  падений %d  искр %d/%d", lv.id, t, deaths, run.sparks, g.world.sparkTotal))
    else
      failed = failed + 1
      print(string.format("%-4s FAIL %5.1f c  падений %d  %s", lv.id, t, deaths, err))
    end
    io.stdout:flush()
  end
end
print(failed == 0 and "BOT OK" or ("не пройдено: " .. failed))
os.exit(failed == 0 and 0 or 1)
