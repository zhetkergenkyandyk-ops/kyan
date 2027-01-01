-- Умы стай: боты-герои, стайные птицы, вышки, лесные лагеря и аргентавис.
local S = require("res://scripts/sim.lua")
local W = require("res://scripts/world.lua")
local A = require("res://scripts/abilities.lua")
local F = require("res://scripts/fx.lua")
local AI = A.AI
local B = {}
local sqrt, max, min, abs, rnd, sin, cos, pi = math.sqrt, math.max, math.min, math.abs, math.random, math.sin, math.cos, math.pi
local dist, struct = S.dist, S.struct

-- лететь к точке: обгибает рельеф, держит высоту; near — где остановиться
local function go(u, x, y, z, near, boost)
  local dx, dy, dz = x - u.x, y - u.y, z - u.z; local h = sqrt(dx * dx + dz * dz); local d = sqrt(h * h + dy * dy)
  if d < (near or 2) then u.wx, u.wy, u.wz = 0, 0, 0; u.boosting = false; return d end
  local k = d < 8 and max(.3, d / 8) or 1; u.wx, u.wy, u.wz = dx / d * k, dy / d * k, dz / d * k
  local a = min(h, 13); if h > 1 then
    local gr = u.dive and W.height or W.floor; local f = max(gr(u.x + dx / h * a, u.z + dz / h * a), gr(u.x + dx / h * a * .45, u.z + dz / h * a * .45)) + (u.dive and 1.4 or 2.6)
    if u.y < f then u.wy = max(u.wy, min(1, (f - u.y) / 5 + .35)) end
  end
  -- застрял за деревом: облететь сбоку и сверху
  local v = abs(u.x - (u.px or 0)) + abs(u.z - (u.pz or 0)); u.px, u.pz = u.x, u.z
  if v < .02 and h > 4 then u.stuck = (u.stuck or 0) + 1 else u.stuck = max(0, (u.stuck or 0) - 1) end
  if u.stuck > 12 then local s = (u.id % 2) * 2 - 1; u.wx, u.wz, u.wy = -dz / h * s, dx / h * s, .7; if u.stuck > 60 then u.stuck = 0 end end
  u.boosting = boost and not u.tired and u.stam and u.stam > 5 and d > 10 or false
  return d
end
B.go = go

local function face(u, x, y, z) local dx, dy, dz = x - u.x, y - u.y, z - u.z; local d = max(.1, sqrt(dx * dx + dy * dy + dz * dz)); u.ax, u.ay, u.az = dx / d, dy / d, dz / d end

---------------------------------------------------------------- герои
-- на что бот тратит монеты: по кругу, у каждой роли свой порядок
local BUILD = {["Охотник"] = {"dmg", "hp", "aspd", "speed", "armor", "dmg", "power", "stam"}, ["Ассасин"] = {"dmg", "power", "hp", "speed", "aspd", "armor", "stam"}, ["Боец"] = {"hp", "dmg", "armor", "aspd", "power", "stam", "speed"},
  ["Танк"] = {"hp", "armor", "hp", "power", "dmg", "stam", "speed", "aspd"}, ["Маг"] = {"power", "hp", "stam", "power", "armor", "dmg", "speed", "aspd"}, ["Поддержка"] = {"hp", "power", "stam", "armor", "power", "speed", "dmg", "aspd"}, ["Хитрец"] = {"power", "hp", "speed", "dmg", "stam", "armor", "aspd"}, ["Странник"] = {"hp", "dmg", "power", "stam", "speed", "armor", "aspd"}}
local function shop(u)
  local L = BUILD[u.def.role] or BUILD["Боец"]
  for _ = 1, 3 do local id; for k = 0, #L - 1 do local q = L[(u.ups + k) % #L + 1]; if u.up[q] < S.UP.MAX then id = q break end end; if not id or not S.buy(u, id) then break end end
  if u.seeds < 2 and u.gold > S.UP.SEEDS + 40 and rnd() < .1 then S.buy(u, "seeds") end
end

local function power(u) return (u.hp / 520 + u.hp / u.maxhp * .8) * (.6 + u.lvl * .11 + u.ups * .03) end

local function use(u, foe, d, n)
  local ai = AI[u.def.id]
  for _, s in ipairs(rnd() < .5 and {"q", "e"} or {"e", "q"}) do
    local a, m = u.ab[s], ai[s]
    if a.cd <= 0 and u.stam >= u.def[s].cost then
      local k, r = m[1], m[2]; local ok = false; local low = u.hp < u.maxhp * .5
      if k == "hit" then ok = foe and d < r and d > (r > 60 and 14 or 0) and W.clear(u.x, u.y, u.z, foe.x, foe.y, foe.z)
      elseif k == "siege" then ok = (foe and d < r) or (u.focus and struct(u.focus) and dist(u, u.focus) - u.focus.r < r)
      elseif k == "self" then ok = foe and d < r
      elseif k == "aoe" then ok = foe and d < r and (n >= 2 or rnd() < .35)
      elseif k == "dodge" then ok = foe and d < r and (low or S.t - (u.hurt_t or -9) < .5 and rnd() < .4)
      elseif k == "move" then ok = (foe and d < r and d > 9) or (u.mode == "flee" and foe)
      elseif k == "heal" then S.each_ally(u, r, function(h) if h.hp < h.maxhp * .62 then ok = true end end) end
      if ok then if foe and k ~= "heal" then local e = (foe.player and .16 or .06) / B.skill * d; face(u, foe.x + (rnd() - .5) * e * 2, foe.y + (rnd() - .5) * e, foe.z + (rnd() - .5) * e * 2) end; if A.cast(u, s) then u.next_cast = S.t + 1 + rnd() * 2.2 / B.skill; return true end end
    end
  end
end

-- куда продвинулась линия: самый передний свой стайник
local function front(team, lane)
  local L = W.map.lanes[lane]; local b
  for _, c in ipairs(S.units) do if c.kind == "creep" and c.team == team and c.lane == lane and not c.dead and (not b or (team == 1 and c.wp > b.wp or team == 2 and c.wp < b.wp)) then b = c end end
  return b, L
end
local function tower_at(team, x, y, z, m) for _, t in ipairs(S.units) do if struct(t) and t.team ~= team and not t.dead and not t.locked then local a, b, c = t.x - x, t.y - y, t.z - z; if a * a + b * b + c * c < (t.range + m) ^ 2 then return t end end end end

-- Зрение: бот видит как птица, а не как радар — только перед собой, не сквозь скалы и не сразу. Вплотную и того, кто ударил, замечает и спиной.
B.sight, B.react, B.miss, B.hunters = 40, .6, .28, 2
local function notice(u, h, d)
  local m = u.mem; if not m then m = {}; u.mem = m end
  local q = m[h]; if not q then q = {s = 0, t = -99}; m[h] = q end
  local now = S.t; local gap = min(.5, now - (q.at or now)); q.at = now
  local see = (u.st.sight or h.st.reveal) and d < 90
  if not see and d < (h.wet and not u.wet and 14 or B.sight + (h.boosting and 6 or 0)) then             -- ушедшего под воду сверху почти не видно
    local front = ((h.x - u.x) * u.ax + (h.y - u.y) * u.ay + (h.z - u.z) * u.az) / max(d, .1) > .25
    see = (front or d < 13) and W.clear(u.x, u.y, u.z, h.x, h.y, h.z)
  end
  if u.foe == h and now - (u.foe_t or -99) < 2 then see = true; q.s = max(q.s, B.react) end    -- больно — значит, враг здесь
  if see then q.s = q.s + gap; q.t = now else q.s = max(0, q.s - gap * .5) end
  return q.s >= B.react * (h.player and 1 or .5) and now - q.t < 1.6                              -- рассмотрел и ещё помнит, где видел
end
-- сколько ботов уже охотится на эту птицу
local function hunters(h, me) local n = 0; for _, b in ipairs(S.heroes) do if b ~= me and b.team ~= h.team and not b.dead and b.mode == "fight" and b.focus == h then n = n + 1 end end; return n end

-- режимы без линий: искать соперника, руну, лагерь или рыбу — стоять на месте нельзя
local function roam(u, hp, foe)
  for _, r in ipairs(S.runes or {}) do if r.on and (r.x - u.x) ^ 2 + (r.z - u.z) ^ 2 < 90 ^ 2 then u.mode, u.px2, u.py2, u.pz2 = "goto", r.x, r.y, r.z; return end end
  if hp < .65 and u.swim >= .7 then for _, q in ipairs(S.fish) do if q.t <= S.t and (q.x - u.x) ^ 2 + (q.z - u.z) ^ 2 < 120 ^ 2 then u.mode, u.px2, u.py2, u.pz2, u.dive = "goto", q.x, q.y, q.z, true; return end end end
  for _, t in ipairs(S.units) do if t.kind == "jungle" and not t.dead and hp > .5 and dist(u, t) < 60 then u.mode, u.focus = "siege", t; return end end
  if not u.rx or S.t > u.rt or (u.rx - u.x) ^ 2 + (u.rz - u.z) ^ 2 < 15 ^ 2 then
    local p; if rnd() < .7 then local n = 0; for _, h in ipairs(S.heroes) do if h.team ~= u.team and not h.dead then n = n + 1; if rnd(n) == 1 then p = h end end end end
    if not p then local c = W.map.camps[rnd(#W.map.camps)]; p = {x = c[1], z = c[3]} end
    u.rx, u.rz, u.rt = p.x + (rnd() - .5) * 50, p.z + (rnd() - .5) * 50, S.t + 14 + rnd() * 8
  end
  u.mode, u.px2, u.py2, u.pz2 = "goto", u.rx, W.floor(u.rx, u.rz) + 12 + (u.id % 5) * 2.5, u.rz
end

local function brain(u)
  u.dive = nil; shop(u)
  local home = S.home(u)
  local hp = u.hp / u.maxhp; local foe, fd, n, mine = nil, 99, 0, 0
  for _, h in ipairs(S.heroes) do if not h.dead then
    if h.team ~= u.team then local d = dist(u, h); if d < 96 and S.can_hit(u, h) and notice(u, h, d) then n = n + (d < 45 and power(h) or 0); local s = d + h.hp / h.maxhp * 14; if h.player and hunters(h, u) >= B.hunters then s = s + 60 end; if s < fd + 14 and (not foe or s < foe[2]) then foe = {h, s}; fd = d end end
    elseif h ~= u and dist(u, h) < 42 then mine = mine + power(h) end end end
  -- приманки ворона обманывают
  for _, t in ipairs(S.units) do if t.kind == "decoy" and t.team ~= u.team and not t.dead and dist(u, t) < 26 and rnd() < .7 then foe = {t, 1}; fd = dist(u, t) end end
  u.foe_h = foe and foe[1] or nil; u.fd = fd
  if hp < .55 and u.seeds > 0 and S.t - (u.hurt_t or -99) < 6 then S.seeds(u) end
  if u.mode == "flee" then if hp > .86 or (hp > .6 and not home and not foe) then u.mode = nil end
  elseif S.mode.goal == "kills" then if hp < .17 and (u.deaths * 7 + u.id * 3) % 10 < 3 then u.mode = "flee" end                -- здесь чаще бьются до конца
  elseif hp < .20 or (foe and hp < .34 and n > (mine + power(u)) * 1.6) then u.mode = "flee" end
  if u.mode == "flee" then u.focus = nil; return end
  local plan = B.plan[u.team]; u.mode = nil; u.focus = nil
  local tw = tower_at(u.team, u.x, u.y, u.z, 3)
  if foe and fd < 46 and (mine + power(u) * 1.12 > n * .95 or fd < 14 or S.mode.goal == "kills") and not (tw and hp < .5) then
    local t2 = tower_at(u.team, foe[1].x, foe[1].y, foe[1].z, -2)
    local crowd = foe[1].player and hunters(foe[1], u) >= B.hunters                        -- на игрока не наваливаются всей стаей
    if not crowd and (not t2 or foe[1].hp < u.dmg * 3.5 or mine > n * .7) then u.mode, u.focus = "fight", foe[1]; return end
  end
  if S.mode.goal == "kills" then if plan.defend then plan.defend = nil end; return roam(u, hp, foe) end
  if plan.defend and (plan.defend.kind == "nest" or dist(u, plan.defend) < 190) then local p = plan.defend; u.mode, u.px2, u.py2, u.pz2 = "goto", p.x, p.y + 2, p.z; if dist(u, p) < 34 then u.mode = "push" end; if u.mode == "goto" then return end end
  if plan.boss and S.boss and not S.boss.dead then u.mode = dist(u, S.boss) < 26 and "siege" or "goto"; u.focus = S.boss; u.px2, u.py2, u.pz2 = S.boss.x, S.boss.y + 3, S.boss.z; return end
  -- руна рядом
  for _, r in ipairs(S.runes or {}) do if r.on and (r.x - u.x) ^ 2 + (r.z - u.z) ^ 2 < 48 ^ 2 and not foe then u.mode, u.px2, u.py2, u.pz2 = "goto", r.x, r.y, r.z; return end end
  -- лес, пока линия пуста
  local lane = plan.lane or u.lane; local c, L = front(u.team, lane)
  if u.jungler and not plan.lane then
    local best, bd; for _, t in ipairs(S.units) do if t.kind == "jungle" and not t.dead then local d = dist(u, t); if (u.team == 1 and t.z > -20 or u.team == 2 and t.z < 20) and (not bd or d < bd) then best, bd = t, d end end end
    if best and hp > .45 then u.mode, u.focus = "siege", best; return end
  end
  u.mode = "push"; u.front = c; u.L = L; u.curlane = lane
  local best, bs
  for _, t in ipairs(S.units) do
    if t.team ~= u.team and t.team ~= 0 and not t.dead and not t.hero and S.can_hit(u, t) then
      local d = dist(u, t) - t.r
      if d < 38 then
        local s = d + t.hp / 40
        if struct(t) then local own = 0; for _, k in ipairs(S.units) do if k.team == u.team and k.kind == "creep" and not k.dead and dist(k, t) < t.range then own = own + 1 end end; s = own > 0 and d + 6 or 999 end
        if s < 999 and (not bs or s < bs) then best, bs = t, s end
      end
    end
  end
  u.focus = best
end

local function act(u, dt)
  if S.stunned(u) then return end
  u.nt = (u.nt or rnd() * .3) - dt; if u.nt <= 0 then u.nt = .25 + rnd() * .15; brain(u) end
  local foe = u.foe_h; if foe and (foe.dead or not S.can_hit(u, foe)) then foe = nil end
  if foe and S.t > (u.next_cast or 0) and rnd() < dt * 5 * B.skill then use(u, foe, dist(u, foe) - foe.r, 1 + (u.foe_n or 0)) elseif S.t > (u.next_cast or 0) and rnd() < dt * 1.2 then use(u, nil, 99, 0) end
  if u.mo then return end
  local m, f = u.mode, u.focus; if f and (f.dead or not S.can_hit(u, f)) then f = nil end
  local w = S.t * 1.3 + u.ph
  if m == "flee" then local b = S.bases[u.team]; go(u, b.x + sin(u.ph) * 8, b.y + 9, b.z + cos(u.ph) * 8, 5, true); if abs(u.wx) + abs(u.wz) > .1 then face(u, u.x + u.wx * 9, u.y + u.wy * 9, u.z + u.wz * 9) end
  elseif f then
    face(u, f.x, f.y, f.z); local d = dist(u, f) - f.r; u.dive = f.wet and u.air > 2.2 and (u.swim > .5 or d > 7)
    local r = u.range < 15 and u.range * .55 or u.range * .72
    if struct(f) then r = u.range < 15 and 3 or 20 end
    if d > r then go(u, f.x + sin(w) * r * .4, f.y + 1.2 + cos(w * .7) * r * .2, f.z + cos(w) * r * .4, r * .5, d > r + 9 and m == "fight")
    else local s = sin(w * .6) > 0 and 1 or -1; u.wx, u.wy, u.wz = -u.az * s * .8 - u.ax * .25 * (d < r * .5 and 1 or 0), sin(w) * .45, u.ax * s * .8 - u.az * .25 * (d < r * .5 and 1 or 0); u.boosting = false
      if u.y < (u.dive and W.height or W.floor)(u.x, u.z) + 3 then u.wy = .7 end end
    if d < S.reach(u) and u.acd <= 0 and rnd() < .5 * B.skill + .3 then
      local wild = false
      if f.hero then local v = sqrt(f.vx * f.vx + f.vy * f.vy + f.vz * f.vz); wild = rnd() < (f.player and B.miss or .12) + (v > f.speed * 1.2 and .2 or v > f.speed * .6 and .08 or 0) end       -- по быстрой цели мажут чаще
      S.attack(u, f, wild); u.acd = u.acd + rnd() * .3 / B.skill
    end
  elseif m == "goto" then go(u, u.px2, u.py2, u.pz2, 2, false); if abs(u.wx) + abs(u.wz) > .1 then face(u, u.x + u.wx * 9, u.y + u.wy * 9, u.z + u.wz * 9) end
  else
    local L = W.map.lanes[u.curlane or u.lane]; local n = #L; local i
    if u.front and not u.front.dead then i = u.front.wp + (u.team == 1 and -1 or 1) else
      i = u.team == 1 and 5 or n - 4
      for _, t in ipairs(S.units) do if t.kind == "tower" and t.team == u.team and not t.dead and t.lane == (u.curlane or u.lane) then local k = t.wp + (u.team == 1 and -1 or 1); if u.team == 1 and k > i or u.team == 2 and k < i then i = k end end end
    end
    -- сначала выйти на линию, потом вдоль неё
    local near, nd = 1, 1e9; for q = 1, n do local p = L[q]; local d = (p[1] - u.x) ^ 2 + (p[3] - u.z) ^ 2; if d < nd then near, nd = q, d end end
    if S.mode.goal ~= "nest" or S.nests[3 - u.team].locked then if (u.curlane or u.lane) == 2 or S.mode.goal ~= "nest" then i = u.team == 1 and min(i, n - 6) or max(i, 7) end end      -- под запертое гнездо не лезть
    i = max(1, min(n, i)); local step = near < i and 2 or near > i and -2 or 0; local q = max(1, min(n, near + step)); if abs(near - i) < 3 then q = i end
    local p = L[q]; go(u, p[1] + sin(u.ph) * 5, p[2] + 1.5 + cos(u.ph * 3) * 2, p[3] + cos(u.ph) * 5, 3, nd > 900 or abs(near - i) > 6); if abs(u.wx) + abs(u.wz) > .1 then face(u, u.x + u.wx * 9, u.y + u.wy * 9, u.z + u.wz * 9) end
  end
end
function B.hero(u, dt)
  act(u, dt); if u.wet and (not u.dive or u.air < 2) then u.wy = 1; u.dive = nil end                  -- воздух кончается: наверх
end

-- общий замысел стаи: линии → общий натиск → аргентавис → защита
function B.reset() B.plan = {}; for i = 1, S.NT do B.plan[i] = {t = 0} end end
B.skill = 1
function B.team(team, dt)
  local p = B.plan[team]; p.t = p.t - dt; if p.t > 0 then return end
  p.t = 5; p.defend, p.boss, p.lane = nil, nil, nil
  for _, s in ipairs(S.units) do if struct(s) and s.team == team and not s.dead and not s.locked and s.hurt_t and S.t - s.hurt_t < 5 and (not p.defend or s.kind == "nest") then p.defend = s end end
  local a, b = 0, 0; for _, h in ipairs(S.heroes) do if not h.dead then if h.team == team then a = a + 1 else b = b + 1 end end end
  if S.t > 300 and S.boss and not S.boss.dead and not p.defend and a >= b and (p.bt or 0) < S.t then if (p.bs or 0) == 0 then p.bs = S.t end; if S.t - p.bs < 55 then p.boss = true else p.bs = 0; p.bt = S.t + 130 end end
  if S.t > 360 and not p.boss then p.g = p.g or 0; if S.t > p.g then p.g = S.t + 70; p.gl = rnd() < .3 and nil or rnd(1, 3); -- линия, где враг слабее всего
      local N = S.nests[3 - team]; local open = S.mode.goal == "nest" and N and not N.locked
      local best, bh; for l = 1, 3 do local h = 0; for _, t in ipairs(S.units) do if t.kind == "tower" and t.team ~= team and t.lane == l and not t.dead then h = h + t.hp end end; if (h > 0 or open) and (not bh or h < bh) then best, bh = l, h end end; if best and (rnd() < .6 or not open) then p.gl = best end end
    p.lane = p.gl end
end

---------------------------------------------------------------- стайные птицы
local function target(u, r, prefer)
  local b, bs
  for _, t in ipairs(S.units) do
    if S.can_hit(u, t) and t.team ~= 0 and (u.kind ~= "tower" or not struct(t)) then
      local d = dist(u, t) - t.r
      if d < r then local s = d + (t.hero and prefer or 0) + (struct(t) and 10 or 0) + (t.kind == "decoy" and -4 or 0); if not bs or s < bs then b, bs = t, s end end
    end
  end
  return b
end
B.target = target

function B.creep(u, dt)
  if S.stunned(u) then return end
  u.nt = (u.nt or rnd() * .4) - dt
  if u.nt <= 0 then u.nt = .35 + rnd() * .15; u.focus = target(u, 19, 7) end
  local L = W.map.lanes[u.lane]; local f = u.focus; if f and (f.dead or not S.can_hit(u, f)) then f = nil; u.focus = nil end
  local w = S.t * 2.2 + u.ph
  if f then
    face(u, f.x, f.y, f.z); local d = dist(u, f) - f.r
    if d > u.range * .8 then go(u, f.x + u.ox * .5, f.y + u.oy * .5, f.z + u.oz * .5, 1) else u.wx, u.wy, u.wz = cos(w) * .5, sin(w * 1.3) * .35, sin(w) * .5; if u.y < W.floor(u.x, u.z) + 2 then u.wy = .8 end end
    if d < u.range and u.acd <= 0 then S.attack(u, f) end
  else
    local p = L[u.wp]; local d = (p[1] + u.ox - u.x) ^ 2 + (p[3] + u.oz - u.z) ^ 2
    if d < 36 then u.wp = max(1, min(#L, u.wp + (u.team == 1 and 1 or -1))) end
    go(u, p[1] + u.ox, p[2] + u.oy, p[3] + u.oz, 1); if abs(u.wx) + abs(u.wz) > .1 then face(u, u.x + u.wx * 9, u.y + u.wy * 9, u.z + u.wz * 9) end
  end
end

---------------------------------------------------------------- вышки и гнёзда
function B.tower(u, dt)
  u.nt = (u.nt or 0) - dt
  if u.nt <= 0 then
    u.nt = .3
    local f = u.focus
    if not f or f.dead or not S.can_hit(u, f) or dist(u, f) - f.r > u.range then f = target(u, u.range, 14) end
    -- вражеский герой бьёт союзного героя рядом — вышка заступается
    for _, h in ipairs(S.heroes) do if h.team == u.team and not h.dead and h.foe and h.foe_t and S.t - h.foe_t < 1.2 and not h.foe.dead and S.can_hit(u, h.foe) and dist(u, h.foe) < u.range and dist(u, h) < u.range + 12 then f = h.foe end end
    if f ~= u.focus then u.heat = 0 end; u.focus = f
  end
  local f = u.focus
  if f and u.acd <= 0 and not f.dead then
    u.acd = u.atk; u.heat = min(4, (u.heat or 0) + 1); local c = S.TEAM[u.team].col
    F.snd("tower_shot", u.x, u.y, u.z, .7)
    local dmg = u.dmg * (1 + .22 * ((f.hero and u.heat or 1) - 1)) * (1 + S.t / 1500)
    S.proj{src = u, x = u.x, y = u.y + 1.6, z = u.z, dx = f.x - u.x, dy = f.y - u.y + .01, dz = f.z - u.z, sp = 38, to = f, r = .6, life = 3, col = c, size = 1.7, hit = function(p, e) S.hit(u, e, dmg, {basic = true}); F.burst("spark", e.x, e.y, e.z, c, 1.4); F.snd("hit", e.x, e.y, e.z, .6) end}
  end
end

---------------------------------------------------------------- лес и аргентавис
function B.wild(u, dt)
  if S.stunned(u) then return end
  local f = u.foe; local boss = u.kind == "boss"; local w = S.t * (boss and .28 or 1.2) + u.ph
  if f and (f.dead or not S.can_hit(u, f) or S.t - (u.foe_t or 0) > 7 or (u.x - u.hx) ^ 2 + (u.z - u.hz) ^ 2 > (boss and 48 or 32) ^ 2) then u.foe = nil; f = nil end
  if f then
    face(u, f.x, f.y, f.z); local d = dist(u, f) - f.r - u.r
    if d > u.range * .6 then go(u, f.x, f.y + (boss and 1 or .6), f.z, 1) else u.wx, u.wy, u.wz = cos(w * 2) * .4, sin(w * 3) * .3, sin(w * 2) * .4 end
    if d < u.range and u.acd <= 0 then
      if boss then
        u.acd = u.atk; S.play(u, "attack", .5); u.n = (u.n or 0) + 1; F.snd("flap_big", u.x, u.y, u.z, 1, .5)
        if u.n % 4 == 0 then F.snd("call_boss", u.x, u.y, u.z, 1); F.wave(u.x, u.y, u.z, 24, Color(1, .6, .3), .8); S.boom(u, u.x, u.y, u.z, 22, u.dmg * .8, function(e) S.knock(e, e.x - u.x, 3, e.z - u.z, 24) end, {})
        else S.after(.2, function() if not u.dead and not f.dead and dist(u, f) < u.range + 12 then S.strike(u, f) end end) end
      else S.attack(u, f) end
    end
  else
    if u.hp < u.maxhp then S.heal_quiet(u, u.maxhp * .06 * dt) end
    local r = boss and 19 or 4.5; go(u, u.hx + sin(w) * r, u.hy + sin(w * .7) * (boss and 3 or 1), u.hz + cos(w) * r, .5); u.wx, u.wy, u.wz = u.wx * .6, u.wy * .6, u.wz * .6; face(u, u.x + u.wx * 9, u.y + u.wy * 3, u.z + u.wz * 9 + .01)
  end
end

return B
