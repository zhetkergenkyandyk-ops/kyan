-- Пятьдесят суперспособностей. Каждая — функция (птица u, сила k, ступень lv — всегда 2); вернула false — цели нет, перезарядка не тратится.
-- AI[птица] = {q={когда, дальность}, e={…}}: hit — есть вражеский герой, self — идёт схватка, heal — раненый союзник, move — погоня или бегство, aoe — рядом несколько врагов.
local S = require("res://scripts/sim.lua")
local W = require("res://scripts/world.lua")
local F = require("res://scripts/fx.lua")
local A, AI = {}, {}
local rnd, sqrt, max, min, pi, sin, cos = math.random, math.sqrt, math.max, math.min, math.pi, math.sin, math.cos
local C, V = Color, Vector3
local add, hit = S.add, S.hit

local function snd(n, u, v, p) F.snd(n, u.x, u.y, u.z, v or .8, p) end
local function cry(u, v, p) snd("call_" .. u.def.call, u, v or .8, p) end
local function dirv(u) return V(u.ax, u.ay, u.az) end
local function col(u) return u.def.color end
local NO = "Нет цели"
-- точка на земле или в воздухе, куда смотрит птица
local function spot(u, range)
  local t = S.aim(u, range, .80); if t then return t.x, t.y, t.z, t end
  for d = 4, range, 3 do local x, y, z = u.x + u.ax * d, u.y + u.ay * d, u.z + u.az * d; if y <= W.floor(x, z) + .5 then return x, W.floor(x, z) + .5, z end end
  return u.x + u.ax * range * .7, u.y + u.ay * range * .7, u.z + u.az * range * .7
end
local function chase(u, t, o) o.to = t; o.t = o.t or 1.5; return S.dash(u, o) end
local function cone_fx(u, kind, c, n, len)
  for i = 1, n do local d = len * i / n; F.burst(kind, u.x + u.ax * d * .5, u.y + u.ay * d * .5, u.z + u.az * d * .5, c, .7 + i * .35, dirv(u)) end
end

-- стая спутников: модели кружат вокруг хозяина и пикируют на врагов
local function flock(u, model, n, t, r, dmg, scale)
  local L = {}
  if not S.fast then for i = 1, n do L[i] = S.model(model, scale or .6, "f" .. u.id .. i) end end
  local tm = {}
  S.zone{x = u.x, y = u.y, z = u.z, r = r, t = t, every = .45, follow = u,
    fn = function(z)
      local e = {}; S.each_enemy(u.team, u.x, u.y, u.z, r, function(x) if not x.st.invis then e[#e + 1] = x end end)
      if #e > 0 then table.sort(e, function(a, b) return (a.hero and 0 or 1) < (b.hero and 0 or 1) end)
        local x = e[rnd(1, min(2, #e))]; local i = rnd(1, n); tm[i] = {x, .4}
        S.after(.2, function() if not x.dead then hit(u, x, dmg, {}); F.burst("feathers", x.x, x.y, x.z, C(.15, .15, .2), .4); F.snd("hit", x.x, x.y, x.z, .4) end end) end
    end,
    frame = function(z, dt)
      for i, v in ipairs(L) do local a = S.t * 3.1 + i * 2 * pi / n; local px, py, pz = u.x + sin(a) * 3.6, u.y + 1 + sin(a * 1.7) * .9, u.z + cos(a) * 3.6; local yaw = a + pi / 2 + pi
        local g = tm[i]; if g then g[2] = g[2] - dt; local k = sin(max(0, min(1, g[2] / .4)) * pi); local e = g[1]; px, py, pz = px + (e.x - px) * k, py + (e.y - py) * k, pz + (e.z - pz) * k; if g[2] <= 0 then tm[i] = nil end end
        v.root.position = V(px, py, pz); v.root.rotation = V(0, yaw, .5) end
    end,
    done = function() for _, v in ipairs(L) do S.unmodel(v) end end}
end

-- самонаводящиеся помощники: врагов ранят, союзников лечат
local function helpers(u, n, dmg, heal, c, model, range)
  local T = {}
  S.each_enemy(u.team, u.x, u.y, u.z, range, function(e) if S.can_hit(u, e) then T[#T + 1] = e end end)
  table.sort(T, function(a, b) return (a.hero and 0 or 1) * 100 + S.dist(a, u) < (b.hero and 0 or 1) * 100 + S.dist(b, u) end)
  local H = {}; S.each_ally(u, range, function(h) if h.hp < h.maxhp * .93 then H[#H + 1] = h end end)
  table.sort(H, function(a, b) return a.hp / a.maxhp < b.hp / b.maxhp end)
  if #T + #H == 0 then return false, NO end
  for i = 1, n do
    local t; if #H > 0 and (i % 2 == 0 or #T == 0) then t = H[(i // 2) % #H + 1] else t = T[(i - 1) % #T + 1] end
    local a = i / n * 2 * pi
    S.after(i * .07, function()
      if u.dead then return end
      S.proj{src = u, x = u.x, y = u.y + .5, z = u.z, dx = sin(a), dy = .7, dz = cos(a), sp = 27, to = t, soft = 2, r = .9, life = 3.5, col = c, size = .9, model = model,
        hit = function(p, e) if e.team == u.team then S.heal(e, heal, u); F.burst("rise", e.x, e.y, e.z, C(.4, 1, .5), .8) else hit(u, e, dmg, {}); F.burst("spark", e.x, e.y, e.z, c, 1) end end}
      F.snd("shot", u.x, u.y, u.z, .35, 1.3)
    end)
  end
  return true
end

---------------------------------------------------------------- Сапсан
AI.peregrine = {q = {"hit", 88}, e = {"self", 45}}
A.peregrine = {
  q = function(u, k, lv)
    local t = S.aim(u, 95, .86, "hero") or S.aim(u, 95, .90)
    local from, y0 = u.x and {u.x, u.y, u.z}, u.y; snd("dive", u, 1); cry(u, .7)
    local function bang(u, e)
      if not e or not e.r then F.wave(u.x, u.y, u.z, 5, col(u), .4); return end
      local d = sqrt((u.x - from[1]) ^ 2 + (u.y - from[2]) ^ 2 + (u.z - from[3]) ^ 2); local dmg = (95 + min(d, 95) * 1.5 + max(0, y0 - e.y) * 3) * k
      hit(u, e, dmg, {big = true}); add(e, "stun", .9 + .15 * lv, 1, u); S.knock(e, u.vx, u.vy - 10, u.vz, 15)
      F.burst("burst", e.x, e.y, e.z, col(u), 1.2); F.burst("feathers", e.x, e.y, e.z, e.def and col(e) or col(u), 1.6); F.wave(e.x, e.y, e.z, 7, C(.8, .92, 1), .45); snd("boom", e, .9); S.ev("shake", e, 1)
    end
    if t then return chase(u, t, {sp = 74, t = 2, r = 1.6, done = bang, name = "stoop", loud = true}) end
    return S.dash(u, {dir = {u.ax, u.ay, u.az}, sp = 74, t = .75, r = 2.2, hit = function() end, done = bang, name = "stoop", loud = true})
  end,
  e = function(u, k, lv)
    cry(u); add(u, "eye", 9, 2 + lv); add(u, "sight", 9)
    S.each_enemy(u.team, u.x, u.y, u.z, 130, function(e) if e.hero then add(e, "reveal", 9, 1, u); e.st.invis = nil end end)
    F.wave(u.x, u.y, u.z, 60, C(1, .85, .3), .9); snd("buff", u, .7)
  end}
---------------------------------------------------------------- Колибри
AI.hummingbird = {q = {"move", 40}, e = {"dodge", 26}}
A.hummingbird = {
  q = function(u, k, lv) add(u, "haste", 3.4 + lv * .3, 1.6); add(u, "free", 3.4 + lv * .3); add(u, "aspd", 3.4 + lv * .3, .3 + .15 * lv); snd("dash", u); cry(u); F.burst("burst", u.x, u.y, u.z, col(u), .8)
    S.zone{x = 0, y = 0, z = 0, t = 3.4 + lv * .3, every = .12, follow = u, fn = function() F.burst("spark", u.x, u.y, u.z, col(u), .8) end} end,
  e = function(u, k, lv) add(u, "evade", 2.6 + lv * .4); S.cleanse(u); snd("invis", u, .7, 1.4); cry(u); F.wave(u.x, u.y, u.z, 3.5, C(.5, 1, .7), .5) end}
---------------------------------------------------------------- Беркут
AI.golden_eagle = {q = {"hit", 30}, e = {"self", 28}}
A.golden_eagle = {
  q = function(u, k, lv)
    local t = S.aim(u, 34, .72, "hero") or S.aim(u, 34, .78); if not t then return false, NO end
    snd("dash", u); cry(u)
    return chase(u, t, {sp = 46, r = 1.4, done = function(u, e)
      if not e or e.dead or e.st.evade or e.st.invuln then return end
      hit(u, e, 45 * k, {}); snd("hit_heavy", e)
      if e.kind == "boss" then hit(u, e, 90 * k, {}); return end
      add(e, "held", 1.6, 1, u); add(u, "wind", 1.6, .25); u.carry = e
      S.after(1.6, function() u.carry = nil; if not e.dead then e.st.held = nil; S.knock(e, u.ax, min(u.ay, -.2) - .5, u.az, 34); hit(u, e, 95 * k, {}); add(e, "stun", .6, 1, u); F.wave(e.x, e.y, e.z, 5, col(u), .4); snd("boom", e, .6) end end)
    end})
  end,
  e = function(u, k, lv) cry(u, 1); snd("shield", u, .7); F.wave(u.x, u.y, u.z, 30, col(u), .8); S.each_ally(u, 30, function(h) add(h, "armor", 8, 3 + lv * 1.5); add(h, "amp", 8, .10 + .05 * lv); F.burst("rise", h.x, h.y, h.z, col(u), 1.2) end) end}
---------------------------------------------------------------- Белоголовый орлан
AI.bald_eagle = {q = {"hit", 25}, e = {"aoe", 24}}
A.bald_eagle = {
  q = function(u, k, lv)
    local t = S.aim(u, 28, .74, "hero") or S.aim(u, 28, .78); if not t then return false, NO end
    snd("dash", u); return chase(u, t, {sp = 48, r = 1.4, done = function(u, e) if not e or e.dead then return end
      hit(u, e, 100 * k, {}); snd("hit_heavy", e); F.burst("spark", e.x, e.y, e.z, C(1, .85, .3), 1.5)
      if e.hero and not e.st.evade then local g = min(e.gold, 45 + 20 * lv); e.gold = e.gold - g; S.gold(u, g); local m = min(e.stam, 30 + 10 * lv); e.stam = e.stam - m; u.stam = min(u.maxstam, u.stam + m); snd("coin", u) else S.gold(u, 12 + 4 * lv) end end})
  end,
  e = function(u, k, lv) cry(u, 1); snd("sonic", u); F.wave(u.x, u.y, u.z, 26, C(1, .95, .8), .7); S.each_enemy(u.team, u.x, u.y, u.z, 26, function(e) hit(u, e, 50 * k, {}); add(e, "silence", 2 + .25 * lv, 1, u); add(e, "slow", 1.5, .25, u) end); S.each_ally(u, 30, function(h) add(h, "haste", 4, .25 + .05 * lv) end) end}
---------------------------------------------------------------- Филин
AI.eagle_owl = {q = {"move", 50}, e = {"aoe", 34}}
A.eagle_owl = {
  q = function(u, k, lv) add(u, "invis", 4 + lv * .5); add(u, "haste", 4 + lv * .5, .25); add(u, "ambush", 5 + lv * .5); snd("invis", u, .5); F.burst("smoke", u.x, u.y, u.z, C(.2, .18, .16), .7) end,
  e = function(u, k, lv)
    local x, y, z = spot(u, 36); cry(u, 1, .8); snd("wind", {x = x, y = y, z = z}, .7, .6)
    S.zone{x = x, y = y, z = z, r = 18, t = 6, every = .5, fn = function(q)
      F.burst("smoke", x + (rnd() - .5) * 18, y + (rnd() - .3) * 9, z + (rnd() - .5) * 18, C(.03, .03, .07), 3); if q.t % 1 < .5 then F.wave(x, y, z, 18, C(.10, .08, .25), 1) end
      S.each_enemy(u.team, x, y, z, 18, function(e) hit(u, e, 13 * k, {}); add(e, "blind", .8, 1, u); add(e, "slow", .8, .35, u) end) end}
  end}
---------------------------------------------------------------- Сипуха
AI.barn_owl = {q = {"hit", 55}, e = {"aoe", 17}}
A.barn_owl = {
  q = function(u, k, lv)
    S.each_enemy(u.team, u.x, u.y, u.z, 75, function(e) if e.hero then add(e, "reveal", 6, 1, u); e.st.invis = nil end end); F.wave(u.x, u.y, u.z, 60, C(.95, .85, .6), .9); snd("sonic", u, .5, 1.6)
    local t = S.aim(u, 62, .70, "hero") or S.aim(u, 45, .75); if not t then return true end
    S.proj{src = u, x = u.x, y = u.y, z = u.z, dx = u.ax, dy = u.ay, dz = u.az, sp = 44, to = t, r = 1, life = 3, col = col(u), size = 1.4, hit = function(p, e) hit(u, e, u.dmg * 1.4 + 65 * k, {big = true}); F.burst("burst", e.x, e.y, e.z, col(u), .7); snd("hit_heavy", e) end}
  end,
  e = function(u, k, lv) cry(u, 1); F.wave(u.x, u.y, u.z, 20, C(.9, .8, 1), .7); S.each_enemy(u.team, u.x, u.y, u.z, 20, function(e) hit(u, e, 60 * k, {}); add(e, "fear", 1.4 + .25 * lv, 1, u) end) end}
---------------------------------------------------------------- Белая сова
AI.snowy_owl = {q = {"hit", 23}, e = {"aoe", 18}}
A.snowy_owl = {
  q = function(u, k, lv) snd("ice", u); cone_fx(u, "snow", C(.75, .92, 1), 3, 30); S.cone(u, 27, .62, function(e) hit(u, e, 85 * k, {}); add(e, "slow", 2.5, .38 + .05 * lv, u); F.burst("snow", e.x, e.y, e.z, C(.8, .95, 1), .7) end) end,
  e = function(u, k, lv) cry(u); snd("wind", u, 1, 1.2)
    S.zone{x = 0, y = 0, z = 0, r = 20, t = 6, every = .4, follow = u, fn = function(q) local a, r = rnd() * 6.3, 4 + rnd() * 14; F.burst("snow", u.x + sin(a) * r, u.y + (rnd() - .4) * 8, u.z + cos(a) * r, C(.85, .95, 1), 1.6); if q.t % 1.2 < .4 then F.wave(u.x, u.y, u.z, 20, C(.7, .88, 1), .9); snd("ice", u, .35) end
      S.each_enemy(u.team, u.x, u.y, u.z, 20, function(e) hit(u, e, 15 * k, {}); add(e, "slow", .8, .30 + .04 * lv, u) end) end} end}
---------------------------------------------------------------- Ворон
AI.raven = {q = {"dodge", 22}, e = {"self", 24}}
A.raven = {
  q = function(u, k, lv)
    F.burst("smoke", u.x, u.y, u.z, C(.05, .05, .09), 1.4); snd("invis", u); cry(u, .6)
    for s = -1, 1, 2 do local d = S.base("decoy", u.team, u.x + u.az * s * 2.4, u.y, u.z - u.ax * s * 2.4)
      d.owner, d.def, d.name = u, u.def, u.name; d.maxhp = u.maxhp * (.25 + .08 * lv); d.hp = d.maxhp; d.armor, d.speed, d.r, d.span, d.flap = u.armor, u.speed * .9, u.r, u.span, u.flap; d.ax, d.ay, d.az = u.ax, u.ay, u.az
      d.vis = S.model(u.def.id, 1, "d" .. u.team, true); local a = rnd() * 6
      d.think = function(q) q.life = (q.life or 6 + lv * .5) - 1 / 60; a = a + .02; q.wx, q.wy, q.wz = u.ax * .6 + sin(a), sin(a * 2) * .2, u.az * .6 + cos(a); if q.life <= 0 then q.dead = true; q.died = S.t - 3; F.burst("smoke", q.x, q.y, q.z, C(.05, .05, .09), 1) end end end
    for _, e in ipairs(S.units) do if e.focus == u then e.focus = nil end end
    add(u, "invis", 1.2); add(u, "haste", 1.5, .4); u.kx, u.ky, u.kz = u.kx - u.ax * 36, u.ky + 8, u.kz - u.az * 36
  end,
  e = function(u, k, lv) cry(u, 1); snd("call_raven", u, .8, 1.2); flock(u, "raven", 4, 9, 24, 21 * k, .55) end}
---------------------------------------------------------------- Сорока
AI.magpie = {q = {"hit", 27}, e = {"hit", 20}}
A.magpie = {
  q = function(u, k, lv)
    local t = S.aim(u, 30, .72, "hero") or S.aim(u, 30, .78); if not t then return false, NO end
    snd("dash", u); return chase(u, t, {sp = 50, r = 1.3, done = function(u, e) if not e or e.dead or e.st.evade then return end
      hit(u, e, 78 * k, {}); snd("coin", u, 1); F.burst("spark", e.x, e.y, e.z, C(1, .9, .4), 1.7)
      if e.hero then local g = min(e.gold, 26 + 14 * lv); e.gold = e.gold - g; S.gold(u, g) else S.gold(u, 9 + 3 * lv) end
      for b in pairs(S.GOOD) do local s = e.st[b]; if s then e.st[b] = nil; add(u, b, max(3, s.t), s.v) end end
      u.kx, u.ky, u.kz = -u.ax * 22, 12, -u.az * 22 end})
  end,
  e = function(u, k, lv) snd("stun", u, 1); F.burst("burst", u.x + u.ax * 3, u.y + u.ay * 3, u.z + u.az * 3, C(1, 1, .9), 1.5, dirv(u)); F.wave(u.x + u.ax * 9, u.y + u.ay * 9, u.z + u.az * 9, 13, C(1, 1, .85), .4)
    S.cone(u, 24, .75, function(e) hit(u, e, 55 * k, {}); add(e, "stun", .6 + .15 * lv, 1, u); add(e, "blind", 2.5 + .3 * lv, 1, u) end) end}
---------------------------------------------------------------- Альбатрос
AI.albatross = {q = {"move", 55}, e = {"hit", 34}}
A.albatross = {
  q = function(u, k, lv) local t = 5.5 + lv * .5; add(u, "haste", t, .6); add(u, "free", t); snd("wind", u); cry(u)
    S.zone{x = 0, y = 0, z = 0, t = t, every = .28, follow = u, fn = function() local x, y, z = u.x, u.y, u.z; F.burst("rise", x, y, z, C(.75, .92, 1), .9)
      S.zone{x = x, y = y, z = z, r = 5, t = 2, every = .5, fn = function() S.each_enemy(u.team, x, y, z, 5, function(e) hit(u, e, 15 * k, {}) end) end} end} end,
  e = function(u, k, lv) snd("splash", u, 1, .7); cry(u)
    S.proj{src = u, x = u.x, y = u.y, z = u.z, dx = u.ax, dy = min(u.ay, .1), dz = u.az, sp = 27, r = 8.5, life = 1.7, col = C(.45, .8, 1), size = 3, pierce = true, ride = 2, ghost = false,
      hit = function(p, e) hit(u, e, 100 * k, {}); S.knock(e, p.dx, .35, p.dz, 27); add(e, "slow", 1.2, .3, u); snd("splash", e, .6) end,
      tick = function(p, dt) p.f = (p.f or 0) + dt; if p.f > .13 then p.f = 0; local s = (rnd() - .5) * 13; F.burst("splash", p.x - p.dz * s, p.y - 1, p.z + p.dx * s, C(.82, .95, 1), 1.4) end end} end}
---------------------------------------------------------------- Гарпия
AI.harpy = {q = {"hit", 15}, e = {"hit", 36}}
A.harpy = {
  q = function(u, k, lv)
    local t = S.aim(u, 17, .60, "hero") or S.aim(u, 17, .66, nil, true); if not t then return false, NO end
    snd("dash", u); return chase(u, t, {sp = 46, r = 1.3, done = function(u, e) if not e or e.dead then return end; S.play(u, "attack", .4); hit(u, e, 135 * k, {big = true, siege = true}); add(e, "weak", 6, 4 + lv, u); F.burst("feathers", e.x, e.y, e.z, e.def and col(e), 1.5); F.burst("spark", e.x, e.y, e.z, C(1, .3, .15), 1.8); snd("crit", e, 1); S.ev("shake", e, .7) end})
  end,
  e = function(u, k, lv)
    local t = S.aim(u, 40, .72, "hero"); if not t then return false, NO end
    F.burst("leaves", u.x, u.y, u.z, C(.35, .65, .2), 1.6); snd("invis", u); u.x, u.y, u.z = t.x - t.ax * 3.2, t.y + .8, t.z - t.az * 3.2; u.vx, u.vy, u.vz = 0, 0, 0
    local dx, dy, dz = t.x - u.x, t.y - u.y, t.z - u.z; local d = max(.1, sqrt(dx * dx + dy * dy + dz * dz)); if u.bot then u.ax, u.ay, u.az = dx / d, dy / d, dz / d else S.ev("turn", u, dx / d, dy / d, dz / d) end
    hit(u, t, 55 * k, {}); add(t, "root", 1.1 + .25 * lv, 1, u); F.burst("leaves", t.x, t.y, t.z, C(.3, .6, .18), 2); cry(u)
  end}
---------------------------------------------------------------- Скопа
AI.osprey = {q = {"hit", 22}, e = {"hit", 38}}
A.osprey = {
  q = function(u, k, lv)
    local x, y, z = spot(u, 34); snd("dive", u, .8, 1.3); cry(u, .6); local d = max(1, sqrt((x - u.x) ^ 2 + (y - u.y) ^ 2 + (z - u.z) ^ 2))
    return S.dash(u, {dir = {x - u.x, y - u.y, z - u.z}, sp = 52, t = d / 52, r = 2, ground = true, done = function(u) snd("splash", u, 1); snd("boom", u, .8); F.burst("splash", u.x, u.y, u.z, C(.8, .92, 1), 2.4); F.wave(u.x, u.y, u.z, 13, C(.6, .85, 1), .5, true); S.ev("shake", u, 1)
      S.boom(u, u.x, u.y, u.z, 13, 105 * k, function(e) add(e, "stun", .7 + .15 * lv, 1, u) end, {big = true}) end})
  end,
  e = function(u, k, lv) snd("shot", u, 1, .7)
    S.proj{src = u, x = u.x, y = u.y, z = u.z, dx = u.ax, dy = u.ay, dz = u.az, sp = 62, r = 1.7, life = .7, col = C(.9, .85, .6), size = 1.6, hit = function(p, e)
      hit(u, e, 70 * k, {}); snd("hit_heavy", e); if e.kind == "boss" or e.dead or e.st.tough then return end
      add(e, "stun", .7, 1, u); S.dash(e, {to = u, sp = 48, t = 1, r = 2.6, free = true, pose = "fly"}); F.burst("spark", e.x, e.y, e.z, C(1, .9, .6), 1.3) end} end}
---------------------------------------------------------------- Зимородок
AI.kingfisher = {q = {"hit", 24}, e = {"dodge", 26}}
A.kingfisher = {
  q = function(u, k, lv) snd("dash", u, .9, 1.4); cry(u, .5)
    return S.dash(u, {dir = {u.ax, u.ay, u.az}, sp = 92, t = .32, r = 2.3, pierce = true, hit = function(u, e) hit(u, e, 98 * k, {}); F.burst("spark", e.x, e.y, e.z, col(u), 1.5); snd("hit", e); if e.dead and (e.hero or rnd() < .5) then u.ab.q.cd = 0; F.burst("rise", u.x, u.y, u.z, col(u), 1) end end}) end,
  e = function(u, k, lv) add(u, "shield", 6, 120 * k); add(u, "reflect", 6, .4 + .05 * lv); snd("shield", u); F.wave(u.x, u.y, u.z, 3.4, C(.4, .85, 1), .6); F.burst("splash", u.x, u.y, u.z, C(.7, .92, 1), .7) end}
---------------------------------------------------------------- Тукан
AI.toco_toucan = {q = {"hit", 19}, e = {"hit", 30}}
A.toco_toucan = {
  q = function(u, k, lv) snd("fire", u, 1); S.play(u, "cast", .6); F.burst("flame", u.x + u.ax, u.y + u.ay, u.z + u.az, C(1, .5, .12), 1, dirv(u)); S.after(.12, function() F.burst("flame", u.x + u.ax, u.y + u.ay, u.z + u.az, C(1, .62, .2), 1.1, dirv(u)) end)
    S.cone(u, 23, .48, function(e) hit(u, e, 72 * k, {}); add(e, "burn", 3, 20 * k, u) end) end,
  e = function(u, k, lv) local x, y, z = spot(u, 34); cry(u)
    for i = 1, 6 do S.after(i * .11, function() if u.dead then return end
      local a, r = i * 1.05, i == 1 and 0 or 5.5; local tx, tz = x + sin(a) * r, z + cos(a) * r; local ty = y; local d = max(4, sqrt((tx - u.x) ^ 2 + (tz - u.z) ^ 2)); local t = d / 30; local g = 24
      snd("shot", u, .6, .8); S.proj{src = u, x = u.x, y = u.y, z = u.z, dx = (tx - u.x) / d, dy = 0, dz = (tz - u.z) / d, sp = 30, vy = (ty - u.y) / t + g * t / 2, g = g, r = 1.2, life = t, col = ({C(1, .3, .1), C(1, .75, .1), C(.6, .9, .2)})[i % 3 + 1], size = 2.2, ghost = true,
        tick = function(p) if p.life <= .02 then p.land(p) end end, land = function(p) if p.gone then return end; p.gone = true; p.life = 0; F.burst("splash", p.x, p.y, p.z, p.col, .9); snd("hit_heavy", p, .7)
          S.boom(u, p.x, p.y, p.z, 6, 46 * k, nil, {}); for _, h in ipairs(S.heroes) do if h.team == u.team and not h.dead and S.dist(h, p) < 7 then S.heal(h, 34 * k, u) end end end} end) end end}
---------------------------------------------------------------- Красный ара
AI.scarlet_macaw = {q = {"hit", 24}, e = {"heal", 26}}
A.scarlet_macaw = {
  q = function(u, k, lv) cry(u, 1); snd("sonic", u, .8); for i = 1, 3 do S.after(i * .07, function() local d = i * 8; F.wave(u.x + u.ax * d, u.y + u.ay * d, u.z + u.az * d, 3 + i * 2.4, C(1, .35, .25), .45) end) end; S.cone(u, 28, .55, function(e) hit(u, e, 80 * k, {}); add(e, "silence", 1.4 + .25 * lv, 1, u); S.knock(e, u.ax, .1, u.az, 9) end) end,
  e = function(u, k, lv) snd("heal", u, 1); F.wave(u.x, u.y, u.z, 28, C(.5, 1, .5), .8); S.each_ally(u, 28, function(h) S.heal(h, 115 * k, u); S.cleanse(h); F.burst("rise", h.x, h.y, h.z, C(.45, 1, .5), 1.5) end) end}
---------------------------------------------------------------- Фламинго
AI.flamingo = {q = {"hit", 11}, e = {"self", 34}}
A.flamingo = {
  q = function(u, k, lv) snd("wind", u); cry(u, .6); S.zone{x = 0, y = 0, z = 0, r = 13, t = 2.2, every = .4, follow = u, frame = function() u.spin = (S.t * 13) % (2 * pi) end, done = function() u.spin = nil end,
    fn = function() for i = 1, 2 do local a = rnd() * 6.3; F.burst("snow", u.x + sin(a) * 8, u.y + (rnd() - .5) * 4, u.z + cos(a) * 8, C(1, .72, .8), 1.3) end; F.wave(u.x, u.y, u.z, 13, C(1, .6, .7), .4, true); S.each_enemy(u.team, u.x, u.y, u.z, 13, function(e) hit(u, e, 24 * k, {}); add(e, "weak", 4, 3 + lv, u) end) end} end,
  e = function(u, k, lv) cry(u, 1); snd("buff", u); F.wave(u.x, u.y, u.z, 35, col(u), .9); S.each_ally(u, 35, function(h) add(h, "haste", 7, .18 + .04 * lv); add(h, "aspd", 7, .2 + .06 * lv); add(h, "regen", 7, 12 * k); F.burst("rise", h.x, h.y, h.z, col(u), 1.4) end) end}
---------------------------------------------------------------- Павлин
AI.peacock = {q = {"hit", 19}, e = {"self", 26}}
A.peacock = {
  q = function(u, k, lv) cry(u, 1); snd("stun", u, .8, .7); S.play(u, "cast", .7); for i = 0, 8 do local a = -1.2 + i * .3; F.wave(u.x + (u.ax * cos(a) - u.az * sin(a)) * 7, u.y + 1.5 + cos(a) * 2, u.z + (u.az * cos(a) + u.ax * sin(a)) * 7, 1.7, i % 2 == 0 and C(.1, .8, .7) or C(.9, .75, .2), .8) end
    S.cone(u, 22, .95, function(e) hit(u, e, 45 * k, {}); add(e, "stun", 1.2 + .2 * lv, 1, u); F.burst("rise", e.x, e.y, e.z, C(.1, .9, .75), 1.2) end) end,
  e = function(u, k, lv) snd("shield", u); local L = {}; S.each_ally(u, 35, function(h, d) L[#L + 1] = {h, d} end); table.sort(L, function(a, b) return a[2] < b[2] end)
    for i = 1, min(3, #L) do local h = L[i][1]; add(h, "shield", 6, 135 * k); F.wave(h.x, h.y, h.z, 3.6, ({C(.2, .9, .8), C(.9, .8, .2), C(.6, .4, 1)})[i], .8); F.burst("rise", h.x, h.y, h.z, C(.3, .9, .9), 1) end end}
---------------------------------------------------------------- Лебедь
AI.mute_swan = {q = {"hit", 11}, e = {"heal", 42}}
A.mute_swan = {
  q = function(u, k, lv) snd("flap_big", u, 1, .7); snd("boom", u, .7); cry(u, .7); S.play(u, "attack", .5); F.wave(u.x, u.y, u.z, 13, C(1, 1, 1), .4); F.burst("feathers", u.x, u.y, u.z, C(1, 1, 1), 1.4); S.each_enemy(u.team, u.x, u.y, u.z, 13, function(e) hit(u, e, 95 * k, {}); add(e, "stun", .5 + .15 * lv, 1, u); S.knock(e, e.x - u.x, e.y - u.y + 2, e.z - u.z, 26) end); S.ev("shake", u, .6) end,
  e = function(u, k, lv) local b; S.each_ally(u, 48, function(h) if h ~= u and h.hp < h.maxhp and (not b or h.hp / h.maxhp < b.hp / b.maxhp) then b = h end end); snd("heal", u, 1); S.heal(u, 120 * k, u); F.burst("rise", u.x, u.y, u.z, C(1, 1, .8), 1.5)
    local h = b or u; if b then S.heal(b, 165 * k, u); F.burst("rise", b.x, b.y, b.z, C(1, 1, .8), 1.8) end; add(h, "invuln", b and 1.5 or .8); F.wave(h.x, h.y, h.z, 4, C(1, .95, .7), .7) end}
---------------------------------------------------------------- Пеликан
AI.pelican = {q = {"hit", 15}, e = {"hit", 30}}
A.pelican = {
  q = function(u, k, lv)
    local t = S.aim(u, 17, .60, "hero") or S.aim(u, 17, .66); if not t then return false, NO end
    if t.kind == "boss" then return false, "Не поместится" end
    snd("dash", u, .8, .8); return chase(u, t, {sp = 44, r = 1.4, done = function(u, e) if not e or e.dead or e.st.evade or e.st.invuln then return end
      add(e, "held", 2.2, 1, u); if not e.st.held then return end; snd("splash", u, .6, .6); cry(u); add(e, "hidden", 2.2); u.carry = e; u.belly = 2.2
      S.after(2.15, function() u.carry = nil; e.st.held, e.st.hidden = nil, nil; if e.dead then return end; e.x, e.y, e.z = u.x + u.ax * 2, u.y + u.ay * 2, u.z + u.az * 2; hit(u, e, 135 * k, {big = true}); S.knock(e, u.ax, u.ay, u.az, 40); add(e, "slow", 2, .4, u); snd("splash", u, 1); F.burst("splash", u.x, u.y, u.z, C(.8, .95, 1), 1.4, dirv(u)) end) end})
  end,
  e = function(u, k, lv) local x, y, z = spot(u, 36); snd("shot", u, 1, .6); local d = max(3, sqrt((x - u.x) ^ 2 + (z - u.z) ^ 2)); local t = max(.35, d / 34); local g = 26
    S.proj{src = u, x = u.x, y = u.y - .5, z = u.z, dx = (x - u.x) / d, dy = 0, dz = (z - u.z) / d, sp = d / t, vy = (y - u.y) / t + g * t / 2, g = g, r = 1, life = t, ghost = true, col = C(.4, .8, 1), size = 4, tick = function(p) if p.life <= .02 then p.land(p) end end,
      land = function(p) if p.gone then return end; p.gone = true; p.life = 0; F.burst("splash", p.x, p.y, p.z, C(.85, .95, 1), 2.4); F.wave(p.x, p.y, p.z, 10, C(.5, .85, 1), .5); snd("splash", p, 1); S.boom(u, p.x, p.y, p.z, 10, 98 * k, function(e) add(e, "slow", 2.5, .35 + .04 * lv, u) end, {}) end} end}
---------------------------------------------------------------- Стриж
AI.swift = {q = {"hit", 15}, e = {"self", 20}}
A.swift = {
  q = function(u, k, lv) snd("dash", u, .8, 1.5); return S.dash(u, {dir = {u.ax, u.ay, u.az}, sp = 84, t = .21, r = 2.3, pierce = true, hit = function(u, e) hit(u, e, 58 * k, {}); F.burst("spark", e.x, e.y, e.z, C(.8, .8, 1), 1.2); snd("hit", e, .7) end}) end,
  e = function(u, k, lv) local t = 5 + lv * .5; cry(u, 1); snd("buff", u); add(u, "aspd", t, .8 + .1 * lv); add(u, "free", t); add(u, "steal", t, .18 + .03 * lv); add(u, "haste", t, .15); F.wave(u.x, u.y, u.z, 4, C(.8, .8, 1), .5) end}
---------------------------------------------------------------- Дятел
AI.woodpecker = {q = {"siege", 13}, e = {"dodge", 20}}
A.woodpecker = {
  q = function(u, k, lv)
    local t = S.aim(u, 15, .60, "hero") or S.aim(u, 15, .66, nil, true); if not t then return false, NO end
    local n = 0; cry(u, .9); add(u, "guard", 1.7, .3)
    return chase(u, t, {sp = 44, r = 1.2, t = 2, stick = true, siege = true, tick = function(u, e, dt) n = n + dt; S.play(u, "attack", .3); if n > .1 then n = n - .1; hit(u, e, 14.5 * k * (S.struct(e) and 2 or 1), {siege = true}); F.burst("spark", e.x, e.y + .4, e.z, C(1, .8, .5), .7); snd("hit", e, .5, 1.5) end end})
  end,
  e = function(u, k, lv) add(u, "guard", 3.4 + lv * .3, .5 + .04 * lv); add(u, "tough", 3.4 + lv * .3); S.cleanse(u); snd("shield", u, .9, .7); F.wave(u.x, u.y, u.z, 3.2, C(.8, .55, .3), .6) end}
---------------------------------------------------------------- Журавль
AI.red_crane = {q = {"hit", 20}, e = {"hit", 36}}
A.red_crane = {
  q = function(u, k, lv)
    local L = {}; S.each_enemy(u.team, u.x, u.y, u.z, 24, function(e) if S.can_hit(u, e) then L[#L + 1] = e end end); if #L == 0 then return false, NO end
    table.sort(L, function(a, b) return (a.hero and 0 or 1) < (b.hero and 0 or 1) end); local heroes = 0; for _, e in ipairs(L) do if e.hero then heroes = heroes + 1 end end
    cry(u, 1); add(u, "invuln", 1.35); add(u, "tough", 1.35); local n = heroes > 0 and heroes or #L
    S.every(5, .24, function(i) local e = L[(i - 1) % n + 1]; if e.dead or u.dead then e = nil; for _, x in ipairs(L) do if not x.dead then e = x; break end end end; if not e or u.dead then return end
      local a = i * 2.51; u.x, u.y, u.z = e.x + sin(a) * 2.4, e.y + .8, e.z + cos(a) * 2.4; u.vx, u.vy, u.vz = 0, 0, 0; S.play(u, "attack", .24); hit(u, e, 52 * k, {}); F.burst("feathers", e.x, e.y, e.z, C(1, 1, 1), .8); F.wave(e.x, e.y, e.z, 3, C(1, .3, .25), .3); snd("hit_heavy", e, .7, 1.2) end)
  end,
  e = function(u, k, lv) cry(u, .7); return helpers(u, 7, 40 * k, 34 * k, C(1, .95, .9), nil, 42) end}
---------------------------------------------------------------- Кондор
AI.condor = {q = {"self", 16}, e = {"self", 24}}
A.condor = {
  q = function(u, k, lv) local x, z = u.x + u.ax * 6, u.z + u.az * 6; local y = u.y; snd("wind", u, 1, .8)
    S.each_enemy(u.team, x, y, z, 14, function(e) S.knock(e, 0, 1, 0, 30); add(e, "stun", .5 + .1 * lv, 1, u) end)
    S.zone{x = x, y = y, z = z, r = 14, t = 6, every = .5, fn = function() for i = 1, 2 do local a = rnd() * 6.3; F.burst("rise", x + sin(a) * 8, y - 5, z + cos(a) * 8, C(.95, .9, .7), 2.4) end; F.wave(x, y, z, 14, C(.95, .9, .65), .8, true)
      S.each_enemy(u.team, x, y, z, 14, function(e) hit(u, e, 13 * k, {}); S.knock(e, 0, 1, 0, 5) end)
      for _, h in ipairs(S.heroes) do if h.team == u.team and not h.dead and (h.x - x) ^ 2 + (h.z - z) ^ 2 < 196 then add(h, "haste", .8, .2 + .03 * lv); add(h, "regen", .8, 22 * k) end end end} end,
  e = function(u, k, lv) cry(u, 1); add(u, "scav", 7 + lv); add(u, "amp", 7 + lv, .06 * lv); F.wave(u.x, u.y, u.z, 8, C(.7, .1, .1), .6); snd("buff", u, .8, .7) end}
---------------------------------------------------------------- Тупик
AI.puffin = {q = {"hit", 21}, e = {"heal", 34}}
A.puffin = {
  q = function(u, k, lv) snd("splash", u, .8, 1.3); cry(u, .7); add(u, "invuln", .45); return S.dash(u, {dir = {u.ax, u.ay, u.az}, sp = 54, t = .44, r = 2.4, pierce = true, free = true, hit = function(u, e) hit(u, e, 42 * k, {}) end,
    done = function(u) snd("splash", u, 1); F.burst("splash", u.x, u.y, u.z, C(.8, .95, 1), 1.8); F.wave(u.x, u.y, u.z, 9, C(.5, .85, 1), .45); S.boom(u, u.x, u.y, u.z, 9, 66 * k, function(e) add(e, "slow", 1.8, .35, u) end, {}) end}) end,
  e = function(u, k, lv) cry(u, .8); return helpers(u, 5, 46 * k, 46 * k, C(.6, .85, 1), nil, 40) end}
---------------------------------------------------------------- Лирохвост
AI.lyrebird = {q = {"hit", 24}, e = {"aoe", 20}}
A.lyrebird = {
  q = function(u, k, lv)
    local l; for t, q in pairs(S.last) do if t ~= u.team and (not l or q.t > l.t) then l = q end end; cry(u, 1)
    if l and A[l[1]] and l[1] ~= "lyrebird" and rnd() < .999 then
      local ok, msg = A[l[1]][l[2]](u, k, lv); if ok == false then return false, msg end
      S.ev("say", u, "Пересмешник: «" .. S.BIRD[l[1]][l[2]].name .. "»"); F.burst("rise", u.x, u.y, u.z, S.BIRD[l[1]].color, 1.3); return ok
    end
    snd("sonic", u); for i = 1, 3 do F.wave(u.x + u.ax * i * 7, u.y + u.ay * i * 7, u.z + u.az * i * 7, 2 + i * 2, col(u), .5) end; S.cone(u, 26, .5, function(e) hit(u, e, 85 * k, {}); add(e, "slow", 1.5, .3, u) end)
  end,
  e = function(u, k, lv) cry(u, 1); snd("call_macaw", u, .4); snd("call_owl", u, .5); snd("call_eagle", u, .4); for i = 1, 3 do F.wave(u.x, u.y, u.z, 7 * i, C(.8, .6, 1), .3 + .2 * i) end
    S.each_enemy(u.team, u.x, u.y, u.z, 22, function(e) hit(u, e, 45 * k, {}); add(e, "confuse", 2 + .3 * lv, 1, u); add(e, "blind", 2 + .3 * lv, 1, u) end) end}

S.BIRD = require("res://scripts/birds.lua").by

-- применить способность: проверки, расход выносливости, перезарядка, память для Пересмешника
function A.can(u, s)
  local a = u.ab[s]; local d = u.def[s]
  if u.dead then return false end
  if a.cd > 0 then return false, "Перезарядка" end
  if u.stam < d.cost then return false, "Не хватает выносливости" end
  if S.stunned(u) or u.st.fear or u.mo and u.mo.name ~= "lunge" then return false, "Сейчас нельзя" end
  if u.st.silence then return false, "Немота" end
  return true
end
function A.cast(u, s)
  local good, why = A.can(u, s); if not good then return false, why end
  local a = u.ab[s]; local d = u.def[s]; if u.mo then u.mo = nil end                       -- способность прерывает обычный бросок
  local inv = u.st.invis
  local ok, msg = A[u.def.id][s](u, S.ABK * (1 + u.power), 2)
  if ok == false then return false, msg end
  if inv and not (u.def.id == "eagle_owl" and s == "q") and u.st.invis == inv then u.st.invis = nil end
  u.stam = u.stam - d.cost; if a.cd == 0 then a.cd = d.cd end
  if not u.mo and u.lock <= 0 then S.play(u, "cast", .45) end
  u.fight_t = S.t; if u.def.id ~= "lyrebird" then S.last[u.team] = {u.def.id, s, t = S.t} end
  S.ev("cast", u, s); return true
end
A.AI = AI; S.cast, S.can_cast = A.cast, A.can
return A
