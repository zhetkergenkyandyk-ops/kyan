-- Правила боя: птицы, стаи, вышки-гнёзда, урон, состояния, полёт. Ничего не знает об интерфейсе — только шлёт события в S.on.
local W = require("res://scripts/world.lua")
local F = require("res://scripts/fx.lua")
local G = require("res://scripts/blood.lua")
local BIRDS = require("res://scripts/birds.lua")
local UP = require("res://scripts/upgrades.lua")
local S = {}
local sqrt, max, min, abs, floor, exp = math.sqrt, math.max, math.min, math.abs, math.floor, math.exp
local sin, cos, atan, pi, rnd = math.sin, math.cos, math.atan, math.pi, math.random
local V, C = Vector3, Color

-- стаи: 0 — дикие (лес, аргентавис), 1 и 2 — «Рассвет» и «Закат», в режимах «Пары» и «Каждый сам за себя» их до десяти
local WILD = {name = "Дикие", col = C(.75, .85, .45)}
S.FLOCKS = {{name = "Рассвет", col = C(1.0, .70, .28)}, {name = "Закат", col = C(.38, .72, 1.0)}}
S.RING = {{name = "Янтарь", col = C(1, .72, .22)}, {name = "Лазурь", col = C(.35, .72, 1)}, {name = "Клевер", col = C(.45, .88, .36)}, {name = "Рябина", col = C(1, .36, .28)}, {name = "Вереск", col = C(.78, .52, 1)},
  {name = "Иней", col = C(.82, .95, 1)}, {name = "Мак", col = C(1, .52, .70)}, {name = "Мята", col = C(.36, .92, .78)}, {name = "Охра", col = C(.80, .58, .32)}, {name = "Туман", col = C(.66, .70, .74)}}
S.TEAM = {[0] = WILD, S.FLOCKS[1], S.FLOCKS[2]}; S.NT = 2
-- умение плавать: скорость под водой и запас воздуха в секундах
S.SWIM = {puffin = {1.15, 26}, pelican = {.85, 12}, kingfisher = {.95, 12}, osprey = {.80, 10}, albatross = {.78, 11}, mute_swan = {.70, 14}, flamingo = {.60, 9}, bald_eagle = {.55, 7}}
local SWIM0 = {.48, 6}
S.SPAN = {peregrine = 2.02, hummingbird = .85, golden_eagle = 2.76, bald_eagle = 2.73, eagle_owl = 2.50, barn_owl = 1.91, snowy_owl = 2.37, raven = 2.23, magpie = 1.57, albatross = 3.30, harpy = 2.68, osprey = 2.47, kingfisher = 1.12,
  toco_toucan = 1.70, scarlet_macaw = 2.04, flamingo = 2.37, peacock = 2.30, mute_swan = 2.79, pelican = 3.17, swift = 1.39, woodpecker = 1.35, red_crane = 2.86, condor = 3.22, puffin = 1.59, lyrebird = 1.78,
  sparrow = 1.10, starling = 1.35, jay = 1.56, argentavis = 11}
S.WILD = {}; for k, v in pairs(S.SPAN) do S.WILD[k] = v; S.SPAN[k] = k == "argentavis" and 13.5 or 1.15 + v * .98 end      -- в бою птицы крупнее, чем просто летящие мимо: иначе в них не попасть
S.HPK, S.HEALK = 1.65, 1.5                                                             -- запас здоровья героев и сила лечения
S.ABK = 1.75                                                                           -- сила способностей: одна для всех, дальше растёт с характеристикой
S.MAXLV = 15
S.UP = UP

-- состав стай на бой: list — {name, col}, bases — {x, y, z}
function S.teams(list, bases)
  S.TEAM = {[0] = WILD}; for i, t in ipairs(list) do S.TEAM[i] = t end; S.NT = #list; S.bases = bases
  for _, b in ipairs(bases) do b.f = math.atan(b.x, b.z); b.ax, b.az = -math.sin(b.f), -math.cos(b.f) end      -- лицом к середине поля
end

local function ev(n, ...) local f = S.on[n]; if f then f(...) end; f = S.tap; if f then f(n, ...) end end      -- S.tap: хозяин сетевого боя пересылает события гостям
S.ev = ev

function S.reset(root)
  S.root = root; S.units, S.heroes, S.projs, S.zones, S.jobs, S.pool = {}, {}, {}, {}, {}, {}
  S.t, S.uid, S.over, S.last, S.score, S.on = 0, 0, nil, {}, {}, {}; for i = 1, S.NT do S.score[i] = 0 end
  S.ids, S.tap, S.mirror = setmetatable({}, {__mode = "v"}), nil, nil                   -- птица по номеру: для сетевого боя
  S.fish, S.bases, S.mode = {}, S.bases or {}, S.mode or {}
  S.bots_k = S.bots_k or 1
end

-- ===== поиск =====
local function dist(a, b) local x, y, z = a.x - b.x, a.y - b.y, a.z - b.z; return sqrt(x * x + y * y + z * z) end
S.dist = dist
function S.struct(u) return u.kind == "tower" or u.kind == "nest" end
local struct = S.struct
function S.seen(u, team) return not (u.st.invis and u.team ~= team) end            -- видна ли команде
function S.can_hit(a, u) return not u.dead and u.team ~= a.team and not u.st.invis and not u.st.hidden and not u.locked end

-- враги в шаре: fn(u, расстояние)
function S.each_enemy(team, x, y, z, r, fn, structs)
  local L = S.units
  for i = #L, 1, -1 do
    local u = L[i]
    if u and not u.dead and u.team ~= team and not u.st.hidden and not u.locked and (structs or not struct(u)) and not (u.kind == "jungle" and u.sleep and team == 0) then
      local a, b, c = u.x - x, u.y - y, u.z - z; local R = r + u.r; local d = a * a + b * b + c * c
      if d < R * R then fn(u, sqrt(d)) end
    end
  end
end
function S.each_ally(u, r, fn)
  for _, h in ipairs(S.heroes) do if not h.dead and h.team == u.team then local d = dist(h, u); if d <= r then fn(h, d) end end end
end
-- лучшая цель в конусе взгляда; герои важнее
function S.aim(u, range, cone, only, structs)
  local best, bs
  for _, t in ipairs(S.units) do
    if S.can_hit(u, t) and (structs or not struct(t)) and (not only or t.kind == only) then
      local x, y, z = t.x - u.x, t.y - u.y, t.z - u.z; local d = sqrt(x * x + y * y + z * z)
      if d - t.r < range then
        local c = d < .1 and 1 or (x * u.ax + y * u.ay + z * u.az) / d
        if d < 4 then c = max(c, cone) end                                          -- вплотную промахнуться взглядом нельзя
        if c >= cone then
          local s = (1 - c) * 70 + d * .35 - (t.kind == "hero" and 9 or 0)
          if t == u.focus then s = s - (u.human and 60 or 5) end
          if not best or s < bs then best, bs = t, s end
        end
      end
    end
  end
  return best
end
function S.cone(u, range, ang, fn, structs)
  local c = cos(ang)
  S.each_enemy(u.team, u.x, u.y, u.z, range, function(t, d)
    if d < 3 or ((t.x - u.x) * u.ax + (t.y - u.y) * u.ay + (t.z - u.z) * u.az) / d >= c then fn(t, d) end
  end, structs)
end

-- ===== состояния =====
local BAD = {stun = 1, root = 1, silence = 1, slow = 1, fear = 1, blind = 1, confuse = 1, burn = 1, weak = 1, held = 1}
local GOOD = {haste = 1, amp = 1, aspd = 1, armor = 1, regen = 1, shield = 1, steal = 1, reflect = 1}
S.BAD, S.GOOD = BAD, GOOD
local HARD = {stun = 1, root = 1, silence = 1, fear = 1, confuse = 1, held = 1}
function S.add(u, name, t, v, src)
  if u.dead or struct(u) then return end
  if BAD[name] and src and src.team ~= u.team then
    if u.st.invuln or u.st.evade then return end
    if HARD[name] and (u.st.tough or u.kind == "boss") then if u.kind == "boss" and name ~= "held" then t = t * .35 else return end end
    if u.st.invis and HARD[name] then u.st.invis = nil end
  end
  if (name == "shield" or name == "regen") and v then v = v * S.HEALK end
  local s = u.st[name]
  if s and s.t > t and (s.v or 0) >= (v or 0) then return end
  u.st[name] = {t = t, v = v, src = src, full = t}
  if u.hero and HARD[name] then ev("status", u, name, t) end
end
function S.cleanse(u) for k in pairs(BAD) do if k ~= "held" then u.st[k] = nil end end end
local function stunned(u) local s = u.st; return s.stun or s.held end
S.stunned = stunned

-- ===== урон =====
function S.heal(u, v, src, raw)
  if u.dead or v <= 0 or struct(u) then return end
  if not raw then v = v * S.HEALK end
  local h = min(v, u.maxhp - u.hp); u.hp = u.hp + h
  if h > 4 then ev("heal", u, h, src) end
end

function S.hit(src, u, dmg, o)
  if u.dead or u.locked or S.over or S.mirror then return 0 end                            -- у гостя сетевого боя урон считает хозяин
  o = o or {}
  local st, ss = u.st, src and src.st or {}
  if st.invuln or st.evade or (o.basic and ss.blind and rnd() < .7) then ev("miss", u, src); return 0 end
  if ss.amp then dmg = dmg * (1 + ss.amp.v) end
  if ss.scav and u.hp < u.maxhp * .45 then dmg = dmg * 1.6 end
  local s = struct(u)
  if s and not o.basic and not o.siege then dmg = dmg * .30 end
  if u.wet and src and not src.wet and not o.burn then dmg = dmg * .5 end                 -- вода гасит удар сверху
  if u.kind == "nest" then for _, t in ipairs(S.units) do if t.kind == "tower" and t.team == u.team and not t.dead then dmg = dmg * .5; break end end end   -- пока стоит хоть одна вышка, гнездо держится вдвое крепче
  if s then dmg = dmg * (1 + S.t / 700) end                                            -- чем дольше бой, тем слабее держатся гнёзда
  if u.kind == "boss" and not o.basic then dmg = dmg * .75 end
  local a = u.armor + (st.armor and st.armor.v or 0) - (st.weak and st.weak.v or 0) - (o.pierce or 0) - (o.basic and src and src.pierce or 0)
  if not o.basic then a = a * .5 end
  dmg = dmg * (a >= 0 and 1 / (1 + a * .06) or min(1.6, 1 - a * .06))
  if st.guard then dmg = dmg * (1 - st.guard.v) end
  if src and src.bot and u.hero then dmg = dmg * (u.human and S.bots_k or .88) end
  if src and src.hero and u.hero then dmg = dmg * (S.mode.goal == "kills" and 1.3 or 1.08) end
  local taken = dmg
  if st.shield then
    local v = st.shield.v; if v > dmg then st.shield.v = v - dmg; dmg = 0 else dmg = dmg - v; st.shield = nil end
  end
  if st.reflect and src and not o.back and not struct(src) then S.hit(u, src, taken * st.reflect.v, {back = true}) end
  u.hp = u.hp - dmg; u.hurt_t = S.t
  if src then
    if src.hero or src.owner then local h = src.owner or src; u.by[h] = S.t; h.dealt = h.dealt + taken; if u.hero then h.herodmg = h.herodmg + taken end end
    if o.basic then
      local ls = (src.steal or 0) + (ss.steal and ss.steal.v or 0); if ls > 0 and not s then S.heal(src, taken * ls, nil, true) end
    end
    if src.hero and u.hero then u.foe, u.foe_t = src, S.t; src.fight_t = S.t end
    if u.sleep then u.sleep = false; u.foe, u.foe_t = src, S.t end
    if not u.hero then u.foe, u.foe_t = src, S.t end
  end
  if st.sleepy then st.stun = nil end
  if not s and not S.fast then G.hit(u, src, taken, o) end
  ev("hit", u, src, taken, o)
  if u.hp <= 0 then S.kill(u, src) end
  return taken
end

local function gold(h, n) h.gold = h.gold + n; h.earned = h.earned + n; ev("gold", h, n) end
S.gold = gold
function S.need(l) return 110 + l * 62 end
function S.xp(h, n)
  if h.lvl >= S.MAXLV then return end
  h.xp = h.xp + n
  while h.lvl < S.MAXLV and h.xp >= S.need(h.lvl) do
    h.xp = h.xp - S.need(h.lvl); h.lvl = h.lvl + 1
    local a = h.hp / h.maxhp; S.recalc(h); h.hp = min(h.maxhp, h.maxhp * a + h.maxhp * .1)
    F.burst("rise", h.x, h.y, h.z, C(1, .85, .4), 1.4); F.snd("level", h.x, h.y, h.z, .5); ev("level", h)
  end
end

function S.kill(u, src)
  if u.dead then return end
  u.dead, u.hp, u.died = true, 0, S.t; u.landed = nil; ev("die", u)
  if not struct(u) and not S.fast then G.kill(u) end
  local killer = src and (src.owner or src)
  if killer and not killer.hero then                                                -- добили вышка или стая: заслуга последнего обидчика
    local b, bt; for h, t in pairs(u.by) do if S.t - t < 8 and (not bt or t > bt) then b, bt = h, t end end
    if u.hero then killer = b or killer end
  end
  for _, h in ipairs(S.heroes) do
    if not h.dead and h.st.scav and dist(h, u) < 45 then S.heal(h, h.maxhp * (u.hero and .22 or .07), nil, true) end
  end
  if u.hero then
    u.deaths = u.deaths + 1; u.respawn = 5 + u.lvl * 1.7; u.st = {}; u.mo = nil; u.carry = nil
    u.respawn = u.respawn * (S.mode.respawn or 1)
    if killer and killer.team ~= u.team and S.score[killer.team] then S.score[killer.team] = S.score[killer.team] + 1 elseif S.NT == 2 then S.score[3 - u.team] = S.score[3 - u.team] + 1 end
    local help = {}
    for h, t in pairs(u.by) do if h ~= killer and S.t - t < 12 and h.team ~= u.team then help[#help + 1] = h; h.assists = h.assists + 1; gold(h, 90 + u.lvl * 6) end end
    if killer and killer.hero then
      killer.kills = killer.kills + 1; killer.streak = killer.streak + 1; gold(killer, 210 + u.lvl * 14 + min(u.streak, 6) * 45)
      killer.multi = (S.t - (killer.multi_t or -99) < 14) and (killer.multi or 1) + 1 or 1; killer.multi_t = S.t
    end
    local n = 0; for _, h in ipairs(S.heroes) do if h.team ~= u.team and not h.dead and dist(h, u) < 60 then n = n + 1 end end
    for _, h in ipairs(S.heroes) do if h.team ~= u.team and not h.dead and dist(h, u) < 60 then S.xp(h, (90 + u.lvl * 34) / n) end end
    u.streak = 0; F.burst("feathers", u.x, u.y, u.z, u.def.color, 1.6); F.snd("death", u.x, u.y, u.z, .7); F.snd("call_" .. u.def.call, u.x, u.y, u.z, .5, .8); ev("kill", u, killer, help)
  elseif u.kind == "creep" or u.kind == "jungle" then
    if killer and killer.hero then gold(killer, u.bounty); killer.cs = killer.cs + 1; if killer == S.player then F.ui("coin", .35) end end
    local n = 0; for _, h in ipairs(S.heroes) do if h.team ~= u.team and not h.dead and dist(h, u) < 48 then n = n + 1 end end
    for _, h in ipairs(S.heroes) do if h.team ~= u.team and not h.dead and dist(h, u) < 48 then S.xp(h, u.xpv / n * (n > 1 and 1.25 or 1)) end end
    F.burst("feathers", u.x, u.y, u.z, u.kind == "jungle" and C(.45, .7, 1) or C(.75, .6, .42), .7)
    if u.camp then u.camp.n = u.camp.n - 1; if u.camp.n <= 0 then u.camp.t = S.t + 55 end end
  elseif u.kind == "tower" then
    for _, h in ipairs(S.heroes) do if h.team ~= u.team then gold(h, 170); S.xp(h, 120) end end
    F.burst("smoke", u.x, u.y - 4, u.z, C(.6, .55, .45), 2.4); F.burst("leaves", u.x, u.y, u.z, S.TEAM[u.team].col, 1.6); F.snd("tower_fall", u.x, u.y, u.z, 1); ev("tower", u, killer); if u.fall then u.fall() end
  elseif u.kind == "boss" then
    local tm = killer and killer.team or 1; if tm == 0 then tm = 1 end
    for _, h in ipairs(S.heroes) do if h.team == tm then gold(h, 280); S.xp(h, 260); if not h.dead then S.add(h, "amp", 100, .2); S.add(h, "armor", 100, 4) end end end
    F.burst("feathers", u.x, u.y, u.z, C(.3, .25, .22), 3); F.burst("burst", u.x, u.y, u.z, C(1, .7, .3), 2); F.snd("call_boss", u.x, u.y, u.z, 1, .8); ev("boss", u, tm)
  elseif u.kind == "nest" then
    F.burst("burst", u.x, u.y, u.z, S.TEAM[u.team].col, 3); F.burst("smoke", u.x, u.y, u.z, C(.6, .5, .4), 3); F.wave(u.x, u.y, u.z, 45, S.TEAM[u.team].col, 1.6); F.snd("tower_fall", u.x, u.y, u.z, 1, .7)
    S.finish(3 - u.team)
  end
end

function S.finish(team) if not S.over then S.over = team; ev("over", team) end end

-- ===== создание =====
local ZERO = V(0, 0, 0)
local function base(kind, team, x, y, z)
  S.uid = S.uid + 1; local b = S.bases[team] or {f = 0, ax = 0, az = -1}
  local u = {id = S.uid, kind = kind, team = team, x = x, y = y, z = z, vx = 0, vy = 0, vz = 0, kx = 0, ky = 0, kz = 0, wx = 0, wy = 0, wz = 0, ax = b.ax, ay = 0, az = b.az,
    yaw = b.f, pitch = 0, roll = 0, st = {}, by = {}, acd = 0, armor = 0, r = .9, turn = 1, speed = 10, range = 7, dmg = 10, atk = 1, dealt = 0, herodmg = 0, anim = "", lock = 0, ph = rnd() * 6.28}
  S.units[#S.units + 1] = u; S.ids[u.id] = u; return u
end
S.base = base

-- узел птицы: из запаса или новый. full: подробная модель вблизи и лёгкая вдали, иначе только лёгкая, без тени
function S.model(id, scale, team, full)
  local key = id .. (team or 0) .. (full and "f" or "") .. (scale or 1); local p = S.pool[key]
  if p and #p > 0 then local n = table.remove(p); n.root.visible = true; n.anim = ""; return n end
  local r = F.mk("Node3D", S.root, {}); local s = (S.SPAN[id] or 1.5) * (scale or 1)
  local function mesh(tail, shadow) return F.mk("MeshInstance3D", r, {mesh = 9, mesh_file = "res://assets/birds/" .. id .. tail .. ".glb", scale = V(s, s, s), animation = "fly", animation_autoplay = true, animation_loop = true, animation_blend = .18, cast_shadow = shadow}) end
  local one = id == "argentavis"; local n = {root = r, m = mesh((full or one) and "" or "_lo", full or one), key = key, anim = "fly", span = s, a = {id, scale or 1, team or 0, full or false}}
  if full and not one then n.far = mesh("_lo", false); n.far.visible = false; n.near = n.m end
  return n
end
-- вдали герой рисуется лёгкой моделью: разницы не видно, а кадр быстрее
local function detail(u, v)
  local c = F.cam and F.cam.position; if not c or not v.far then return end
  local x, y, z = c.x - u.x, c.y - u.y, c.z - u.z; local d = x * x + y * y + z * z; local far = not u.player and d > (v.m == v.far and 30 * 30 or 36 * 36)
  local want = far and v.far or v.near; if v.m ~= want then v.m.visible = false; v.m = want; want.visible = true; v.anim, v.as = "", nil end
end
function S.unmodel(n) if not n then return end; n.root.visible = false; n.root.position = V(0, -400, 0); S.pool[n.key] = S.pool[n.key] or {}; table.insert(S.pool[n.key], n) end

-- место птицы у своего гнезда: дугой перед ним
function S.perch(team, slot)
  local b = S.bases[team]; local n = S.mode.n or 5; local a = b.f + (slot - (n + 1) / 2) * min(.55, 2.8 / n); local r = 15 + (slot % 2) * (n > 5 and 5 or 0)
  local x, z = b.x - sin(a) * r, b.z - cos(a) * r; return x, W.floor(x, z) + 9 + (n > 5 and slot % 3 * 1.5 or 0), z
end

function S.hero(id, team, slot, name, bot)
  local d = BIRDS.by[id]; local x, y, z = S.perch(team, slot); local u = base("hero", team, x, y, z)
  u.hero, u.def, u.name, u.bot, u.slot = true, d, name, bot, slot
  u.lvl, u.xp, u.gold, u.earned, u.seeds = 1, 0, 600, 600, 0; u.up, u.ups = {}, 0; for _, q in ipairs(UP) do u.up[q.id] = 0 end
  u.kills, u.deaths, u.assists, u.cs, u.streak = 0, 0, 0, 0, 0
  u.ab = {q = {cd = 0}, e = {cd = 0}}                                                   -- обе способности открыты с первой секунды, уровней у них нет
  u.span = S.SPAN[id]; u.r = .55 + u.span * .28; u.stam = d.stam
  u.vis = S.model(id, 1, "h" .. S.uid, true); u.flap = max(.8, min(2.6, (2.3 / S.WILD[id]) ^ 1.1)); if id == "hummingbird" then u.flap = 6 end
  local w = S.SWIM[id] or SWIM0; u.swim, u.maxair, u.air = w[1], w[2], w[2]
  S.recalc(u); u.hp, u.stam = u.maxhp, u.maxstam
  S.heroes[#S.heroes + 1] = u; return u
end

function S.recalc(u)
  local d, l = u.def, u.lvl - 1
  local b = {hp = 0, armor = 0, dmg = 0, aspd = 0, speed = 0, stam = 0, sreg = 0, cdr = 0, power = 0}
  for _, q in ipairs(UP) do local lv = u.up[q.id]; if lv > 0 then for k, v in pairs(q.add) do b[k] = b[k] + v * lv end end end
  u.maxhp = floor(d.hp * S.HPK * (1 + .085 * l) * (1 + b.hp)); u.armor = d.armor + l * .35 + b.armor; u.dmg = d.dmg * (1 + .055 * l) * (1 + b.dmg); u.atk = d.atk / (1 + b.aspd + l * .015)
  u.range, u.turn, u.speed = d.range, d.turn, d.speed * 1.1 * (1 + b.speed); u.crit, u.steal, u.pierce = 0, 0, 0; u.regen = 4 + l * .6 + u.maxhp * .0015
  u.maxstam = floor((d.stam + l * 4) * (1 + b.stam)); u.sreg = 15 + l * .4 + b.sreg; u.cdr = b.cdr; u.power = b.power + l * .02
  u.hp = min(u.hp or u.maxhp, u.maxhp)
end

-- приказы игрока: в сетевом бою гостя net.lua подменяет их отправкой хозяину
S.act = {attack = function(u, e) return S.attack(u, e) end, seeds = function(u) return S.seeds(u) end, buy = function(u, id) return S.buy(u, id) end, cast = function(u, s) return S.cast(u, s) end}

-- купить ступень характеристики, "all" — разложить монеты поровну: по ступени туда, где их меньше, "seeds" — семена
function S.price(u, id)
  if id == "seeds" then return UP.SEEDS end
  if id ~= "all" then return UP.price(u.up[id]) end
  local p; for _, q in ipairs(UP) do local lv = u.up[q.id]; if lv < UP.MAX and (not p or UP.price(lv) < p) then p = UP.price(lv) end end; return p or 0      -- самая дешёвая ступень
end
local function grow(u, id) u.gold = u.gold - UP.price(u.up[id]); u.up[id] = u.up[id] + 1; u.ups = u.ups + 1 end
function S.buy(u, id)
  if id == "seeds" then
    if u.seeds >= 5 then return false, "Больше пяти не унести" end
    if u.gold < UP.SEEDS then return false, "Не хватает монет: нужно " .. UP.SEEDS end
    u.gold = u.gold - UP.SEEDS; u.seeds = u.seeds + 1; ev("buy", u, id, 1); return true
  end
  if id ~= "all" and not UP.by[id] then return false, "Нет такого" end
  if id ~= "all" and u.up[id] >= UP.MAX or u.ups >= UP.MAX * #UP then return false, "Уже лучше некуда" end
  local p = S.price(u, id); if u.gold < p then return false, "Не хватает монет: нужно " .. p end
  local n = 0
  if id == "all" then
    for _ = 1, #UP do local b; for _, q in ipairs(UP) do local lv = u.up[q.id]; if lv < UP.MAX and (not b or lv < u.up[b]) then b = q.id end end
      if not b or u.gold < UP.price(u.up[b]) then break end; grow(u, b); n = n + 1 end
  else grow(u, id); n = 1 end
  local a = u.hp / u.maxhp; S.recalc(u); if not u.dead then u.hp = max(u.hp, u.maxhp * a) end
  ev("buy", u, id, n); return true
end
function S.seeds(u)
  if u.seeds <= 0 or u.dead or u.st.snack then return false end
  u.seeds = u.seeds - 1; S.add(u, "regen", 6, 50); S.add(u, "snack", 6); F.snd("buff", u.x, u.y, u.z, .4); F.burst("rise", u.x, u.y, u.z, C(.5, 1, .45), 1); return true
end
function S.home(u) local b = S.bases[u.team]; if not b then return false end; local x, z = u.x - b.x, u.z - b.z; local r = S.mode.homer or 36; return x * x + z * z < r * r end

-- ===== движение =====
-- Принудительное движение (рывок, захват). o: sp, t, dir={x,y,z} или to=цель, r, hit=fn(u,e), done=fn(u,e), pierce, name
function S.dash(u, o)
  if o.dir then local l = sqrt(o.dir[1] ^ 2 + o.dir[2] ^ 2 + o.dir[3] ^ 2); if l < .01 then l = 1 end; o.dx, o.dy, o.dz = o.dir[1] / l, o.dir[2] / l, o.dir[3] / l end
  o.t = o.t or .4; o.seen = {}; o.r = o.r or 2; u.mo = o; u.st.invis = u.st.invis and not o.loud and u.st.invis or nil
  return true
end

local function speed_mul(u)
  local s, k = u.st, 1
  if s.haste then k = k + s.haste.v end
  if s.wind then k = k + s.wind.v end
  if s.slow then k = k * (1 - s.slow.v) end
  return k
end
S.speed_mul = speed_mul

local function end_dash(u, e) local o = u.mo; u.mo = nil; if o and o.done then o.done(u, e) end end
S.end_dash = end_dash

function S.move(u, dt)
  local st, o = u.st, u.mo
  local x, y, z = u.x, u.y, u.z
  if st.held then
    local h = st.held.src
    if h and not h.dead and st.held.t > 0 then u.x, u.y, u.z = h.x + h.ax * 1.2, h.y - 1.1 - u.r * .4, h.z + h.az * 1.2; u.vx, u.vy, u.vz = 0, 0, 0; return end
    st.held = nil
  end
  if o then
    o.t = o.t - dt
    if o.to then
      local e = o.to; local dx, dy, dz = e.x - x, e.y - y, e.z - z; local d = sqrt(dx * dx + dy * dy + dz * dz)
      if (e.dead or e.st.hidden) and not o.free then end_dash(u); return end
      if d < o.r + e.r or d < o.sp * dt then
        if o.stick then local k = min(1, dt * 14); u.x, u.y, u.z = x + dx * k * (d > o.r and 1 or 0), y + dy * k * (d > o.r and 1 or 0), z + dz * k * (d > o.r and 1 or 0); if o.tick then o.tick(u, e, dt) end
          if o.t <= 0 or (u.mo == o and stunned(u)) then end_dash(u, e) end; return end
        end_dash(u, e); return
      end
      o.dx, o.dy, o.dz = dx / d, dy / d, dz / d
    end
    if o.follow then o.dx, o.dy, o.dz = u.ax, u.ay, u.az end
    u.vx, u.vy, u.vz = o.dx * o.sp, o.dy * o.sp, o.dz * o.sp
    local n = max(1, floor(o.sp * dt / 1.5)); local h = dt / n
    for _ = 1, n do
      x, y, z = x + u.vx * h, y + u.vy * h, z + u.vz * h
      local nx, ny, nz; x, y, z, nx, ny, nz = W.collide(x, y, z, u.r * .6, u.hero)
      if nx and o.ground and ny > .5 then u.x, u.y, u.z = x, y, z; end_dash(u); return end
    end
    u.x, u.y, u.z = x, y, z
    if o.hit then S.each_enemy(u.team, x, y, z, o.r, function(e) if not o.seen[e] and u.mo == o then o.seen[e] = true; o.hit(u, e); if not o.pierce and u.mo == o then end_dash(u, e) end end end, o.structs) end
    if u.mo == o and (o.t <= 0 or (not o.free and stunned(u))) then end_dash(u) end
    return
  end
  local wx, wy, wz = u.wx, u.wy, u.wz
  if st.fear and st.fear.src then local s = st.fear.src; local dx, dz = x - s.x, z - s.z; local d = max(.1, sqrt(dx * dx + dz * dz)); wx, wy, wz = dx / d, .15, dz / d end
  if st.confuse then local a = S.t * 2.1 + u.ph; local m = max(.6, sqrt(wx * wx + wy * wy + wz * wz)); wx, wy, wz = sin(a) * m, sin(a * 1.7) * .4, cos(a) * m end
  local l = sqrt(wx * wx + wy * wy + wz * wz); if l > 1 then wx, wy, wz = wx / l, wy / l, wz / l end
  local sp = u.speed * speed_mul(u); if u.boosting then sp = sp * 1.5 end
  if u.wet then sp = sp * u.swim * .8; wy = wy + .16 end                                 -- в воде медленнее, и она понемногу выталкивает
  if stunned(u) then wx, wy, wz = 0, -.12, 0 elseif st.root then wx, wy, wz = 0, 0, 0 end
  local k = 1 - exp(-dt * (u.wet and 2.1 or 2.7 * u.turn) * (l > .1 and 1 or .75))
  u.vx, u.vy, u.vz = u.vx + (wx * sp - u.vx) * k, u.vy + (wy * sp - u.vy) * k, u.vz + (wz * sp - u.vz) * k
  local kx, ky, kz = u.kx, u.ky, u.kz
  x, y, z = x + (u.vx + kx) * dt, y + (u.vy + ky) * dt, z + (u.vz + kz) * dt
  if kx ~= 0 or ky ~= 0 or kz ~= 0 then local f = exp(-dt * 3.2); u.kx, u.ky, u.kz = kx * f, ky * f, kz * f; if abs(kx) + abs(ky) + abs(kz) < .3 then u.kx, u.ky, u.kz = 0, 0, 0 end end
  if y > S.ceil then y = y + (S.ceil - y) * min(1, dt * 4) end
  local nx, ny, nz; x, y, z, nx, ny, nz = W.collide(x, y, z, u.r * .75, u.hero)
  if nx then
    local vn = u.vx * nx + u.vy * ny + u.vz * nz
    if vn < 0 then
      if vn < -15 and u.hero and not u.wet and not u.bot and not S.mirror and not st.evade and not st.invuln and ny < .8 then     -- с размаху в скалу или ствол
        local d = (-vn - 15) * 5; F.burst("leaves", x, y, z, C(.5, .7, .3), .8); F.burst("feathers", x, y, z, u.def.color, .7); F.snd("hit_heavy", x, y, z, .7); ev("crash", u, d); S.hit(nil, u, d, {crash = true}); vn = vn * 1.35
      end
      u.vx, u.vy, u.vz = u.vx - nx * vn, u.vy - ny * vn, u.vz - nz * vn
    end
  end
  u.x, u.y, u.z = x, y, z
end

function S.knock(u, dx, dy, dz, v) if struct(u) or u.st.tough or u.st.evade or u.st.invuln then return end; if u.kind == "boss" then v = v * .1 end
  local l = max(.01, sqrt(dx * dx + dy * dy + dz * dz)); u.kx, u.ky, u.kz = u.kx + dx / l * v, u.ky + dy / l * v, u.kz + dz / l * v end

-- ===== обычная атака =====
function S.play(u, a, t) u.lock = t or .45; u.want = a; if u.vis then u.vis.anim = "" end end

function S.strike(u, e, mult, o)
  if u.dead or not e or e.dead or S.mirror then return end
  o = o or {}; o.basic = true
  local d = u.dmg * (mult or 1) * (.94 + rnd() * .12); local st = u.st
  if st.eye then st.eye.v = st.eye.v - 1; o.crit = true; if st.eye.v <= 0 then st.eye = nil end elseif u.crit and u.crit > 0 and rnd() < u.crit then o.crit = true end
  if o.crit then d = d * 2 end
  if st.ambush then d = d * 3; o.crit = true; st.ambush = nil end
  if struct(e) and u.hero then d = d * .75 end
  S.hit(u, e, d, o)
  if struct(e) or not G.on then F.burst("spark", e.x, e.y, e.z, o.crit and C(1, .5, .15) or C(1, .9, .7), o.crit and 1.4 or .8) end   -- у живых вместо искр кровь
  if not struct(e) and rnd() < .6 then F.burst("feathers", e.x, e.y, e.z, e.def and e.def.color or C(.7, .6, .5), .45) end
  F.snd(o.crit and "crit" or (u.dmg > 60 and "hit_heavy" or "hit"), e.x, e.y, e.z, o.crit and .8 or .5)
end

-- Докуда достаёт удар. Когтистые птицы бросаются на цель сами: игрок — издалека, боты — только вблизи.
function S.reach(u) if u.range < 15 then return u.human and 27 or u.range + (u.hero and 6 or 0) end; return u.range + (u.human and 9 or 0) end

-- Удар. e — цель (nil — рывок с ударом вперёд), wild — промах: бросок мимо, выстрел в сторону.
function S.attack(u, e, wild)
  local st = u.st
  if u.acd > 0 or stunned(u) or st.fear or u.mo or u.carry or u.dead or st.hidden then return false end
  local sp = 1; if st.aspd then sp = sp + st.aspd.v end
  u.acd = u.atk / sp; S.play(u, "attack", .38); st.invis = nil
  if u.range < 15 then
    F.snd("flap", u.x, u.y, u.z, .35, 1.2)
    if e then
      local dx, dy, dz = e.x - u.x, e.y - u.y, e.z - u.z; local d = max(.1, sqrt(dx * dx + dy * dy + dz * dz)); local gap = d - e.r - u.r
      if wild then S.knock(u, dx + (rnd() - .5) * d, dy + (rnd() - .5) * d, dz + (rnd() - .5) * d, min(24, 8 + gap * 2)); S.after(.15, function() ev("miss", e, u) end)
      elseif not u.hero or struct(e) or gap < 2.2 or st.root then                          -- уже вплотную
        if not struct(e) and gap > .3 and not st.root then local v = min(26, gap * 5); u.kx, u.ky, u.kz = u.kx + dx / d * v, u.ky + dy / d * v, u.kz + dz / d * v end
        S.after(.1, function() if not u.dead and dist(u, e) - e.r < u.range * 1.7 + 3 then S.strike(u, e) end end)
      else                                                                                 -- бросок: догоняет и бьёт
        S.play(u, "attack", .3 + gap / 46)
        S.dash(u, {to = e, sp = 46 + sqrt(e.vx * e.vx + e.vy * e.vy + e.vz * e.vz) * .6, t = .25 + gap / 30, r = u.r + .7, name = "lunge", pose = "attack", done = function(b, h) b.vx, b.vy, b.vz = b.vx * .22, b.vy * .22, b.vz * .22; if h then S.strike(b, h) end end})
      end
    elseif u.human then                                                                    -- цели нет: короткий рывок, бьёт первого встречного
      S.dash(u, {dir = {u.ax, u.ay, u.az}, sp = 40, t = .24, r = 3, name = "lunge", pose = "attack", structs = true, hit = function(b, h) S.strike(b, h) end, done = function(b) b.vx, b.vy, b.vz = b.vx * .5, b.vy * .5, b.vz * .5 end})
    end
  else
    F.snd("shot", u.x, u.y, u.z, .4); if S.mirror then return true end; local dx, dy, dz, to = u.ax, u.ay, u.az, e
    if wild and e then local l = max(.1, dist(u, e)); local a = .10 + rnd() * .12; dx, dy, dz, to = (e.x - u.x) / l + (rnd() < .5 and -a or a), (e.y - u.y) / l + (rnd() - .5) * a * 2, (e.z - u.z) / l + (rnd() < .5 and -a or a), nil
    elseif e then dx, dy, dz = e.x - u.x, e.y - u.y, e.z - u.z end
    S.proj{src = u, x = u.x + u.ax, y = u.y + u.ay, z = u.z + u.az, dx = dx, dy = dy, dz = dz, sp = u.hero and 62 or 46, to = to, r = wild and .3 or u.human and 1.5 or .8, life = to and 1.6 or (S.reach(u) / 50), col = u.def and u.def.color or S.TEAM[u.team].col, size = u.hero and .95 or .5, structs = true,
      hit = function(p, t) S.strike(u, t) end}
  end
  return true
end

-- ===== снаряды, зоны, отложенные действия =====
function S.after(t, fn) S.jobs[#S.jobs + 1] = {t = t, fn = fn} end
function S.every(n, gap, fn) for i = 0, n - 1 do S.after(i * gap, function() fn(i + 1) end) end end

function S.proj(p)
  local l = sqrt(p.dx ^ 2 + p.dy ^ 2 + p.dz ^ 2); p.dx, p.dy, p.dz = p.dx / l, p.dy / l, p.dz / l
  p.team = p.team or p.src.team; p.seen = {}; if not S.fast then p.vis = F.shot(p.col, p.size, p.model) end
  S.projs[#S.projs + 1] = p; return p
end
local function step_proj(p, dt)
  p.life = p.life - dt; if p.life <= 0 then return true end
  if p.to then
    local e = p.to
    if e.dead or e.st.hidden then p.to = nil
    else local dx, dy, dz = e.x - p.x, e.y - p.y, e.z - p.z; local d = max(.1, sqrt(dx * dx + dy * dy + dz * dz))
      local k = p.soft and min(1, dt * p.soft) or 1; dx, dy, dz = p.dx + (dx / d - p.dx) * k, p.dy + (dy / d - p.dy) * k, p.dz + (dz / d - p.dz) * k
      local l = max(.01, sqrt(dx * dx + dy * dy + dz * dz)); p.dx, p.dy, p.dz = dx / l, dy / l, dz / l; if p.soft then p.soft = p.soft + dt * 9 end
      if d < p.r + e.r + p.sp * dt then
        if e.st.evade then ev("miss", e, p.src); return true end
        p.x, p.y, p.z = e.x, e.y, e.z; p.hit(p, e); return true
      end end
  end
  local ox, oy, oz = p.x, p.y, p.z
  if p.g then p.vy = (p.vy or 0) - p.g * dt; p.y = p.y + p.vy * dt end
  p.x, p.y, p.z = p.x + p.dx * p.sp * dt, p.y + p.dy * p.sp * dt, p.z + p.dz * p.sp * dt
  if not p.to and not p.ghost then
    local mx, my, mz = (ox + p.x) / 2, (oy + p.y) / 2, (oz + p.z) / 2; local got
    S.each_enemy(p.team, mx, my, mz, p.r + p.sp * dt * .5, function(e) if not p.seen[e] and not e.st.evade and (p.pierce or not got) then p.seen[e] = true; got = e; p.hit(p, e) end end, p.structs)
    if got and not p.pierce then return true end
  end
  if p.y < (p.src.wet and W.height or W.floor)(p.x, p.z) + .2 and not (p.to and not p.g) and not p.ride then if p.land then p.land(p) end; return true end
  if p.ride then p.y = max(p.y, W.floor(p.x, p.z) + p.ride) end
  if p.tick then p.tick(p, dt) end
end

-- зона: x,y,z,r,t, every, fn(zone) ; follow = птица, за которой движется
function S.zone(z) z.n = 0; z.every = z.every or .5; S.zones[#S.zones + 1] = z; return z end

function S.boom(src, x, y, z, r, dmg, fn, o)
  S.each_enemy(src.team, x, y, z, r, function(e, d) S.hit(src, e, dmg, o); if fn and not e.dead then fn(e, d) end end, true)
end

-- ===== анимация и поза =====
local function pose(u, dt)
  local v = u.vis; if not v then return end
  local st = u.st
  if u.dead then
    local t = S.t - u.died
    if t > (u.hero and 6 or 2.4) then if v.root.visible then v.root.visible = false end; return end
    local low = .02 + (u.span or u.kind == "boss" and 6 or 1.2) * .075
    if u.landed then u.vx, u.vy, u.vz = 0, 0, 0; u.y = W.floor(u.x, u.z) + low; local q = min(1, dt * 9); u.pitch, u.roll = u.pitch - u.pitch * q, u.roll - u.roll * q        -- лежит, где упала
    else u.vy = max(-24, (u.vy or 0) - 20 * dt); u.x, u.y, u.z = u.x + u.vx * dt * .6, max(W.floor(u.x, u.z) + low, u.y + u.vy * dt), u.z + u.vz * dt * .6; u.yaw = u.yaw + dt * 3
      if u.y <= W.floor(u.x, u.z) + low + .02 then u.landed = true; G.land(u) end end
    if v.anim ~= "death" then v.anim = "death"; v.m.animation_loop = false; v.m.animation = "death"; v.m.animation_speed = 1 end
    v.root.position = V(u.x, u.y, u.z); v.root.rotation = V(u.pitch, u.yaw, u.roll); return
  end
  local hs = sqrt(u.vx * u.vx + u.vz * u.vz); local sp = sqrt(hs * hs + u.vy * u.vy)
  local ty = (u.player or sp < 3 or u.lock > 0) and atan(-u.ax, -u.az) or atan(-u.vx, -u.vz)
  if u.mo then ty = atan(-u.vx, -u.vz) end
  local dy = (ty - u.yaw + pi) % (2 * pi) - pi; local k = 1 - exp(-dt * (u.player and 11 or 6)); local turn = dy * k / max(dt, .001)
  u.yaw = u.yaw + dy * k
  local tp = sp > 2 and atan(u.vy, max(hs, .5)) or 0; if u.lock > 0 and not u.mo then tp = tp * .3 + math.asin(max(-1, min(1, u.ay))) * .7 end
  tp = max(-1.45, min(1.1, tp)) * (sp < 6 and .4 or .9); u.pitch = u.pitch + (tp - u.pitch) * (1 - exp(-dt * 7))
  local side = (u.vx * cos(u.yaw) - u.vz * sin(u.yaw)) / max(u.speed, 1)
  local tr = max(-1.15, min(1.15, turn * .28 - side * .55)); u.roll = u.roll + (tr - u.roll) * (1 - exp(-dt * 5))
  local bob = sin(S.t * 2.1 + u.ph) * .12 * min(1, 4 / (sp + 1)) * (u.wet and .4 or 1)
  v.root.position = V(u.x, u.y + bob, u.z); v.root.rotation = V(u.pitch, u.yaw, u.roll + (u.spin or 0))
  local me = S.player; local show = not (st.hidden or (st.invis and me and u.team ~= me.team))
  if v.shown ~= show then v.shown = show; v.root.visible = show end
  -- какая анимация
  local a, as = "fly", u.flap or 1.4
  if u.lock > 0 then u.lock = u.lock - dt; a = u.want or "attack"; as = 1.25
  elseif u.mo and (u.mo.pose or "dive") == "dive" then a, as = "dive", 1.6
  elseif u.wet then a, as = sp > 4 and "fly" or "glide", (u.flap or 1.4) * .7                   -- под водой гребёт крыльями
  elseif sp > 7 and u.vy < -sp * .5 then a, as = "dive", 1
  elseif u.hero and sp > u.speed * .55 and not u.boosting and abs(turn) < 1.4 and u.vy < 2 and (S.t * .23 + u.ph) % 1 > .38 and u.def.id ~= "hummingbird" then a, as = "glide", 1
  else if u.boosting then as = as * 1.5 end; if u.vy > 4 then as = as * 1.25 end end
  if st.stun then as = as * .3 end
  if v.anim ~= a then v.anim = a; v.m.animation_loop = not (a == "attack" or a == "cast"); v.m.animation = a; v.as = nil end
  if v.as ~= as then v.as = as; v.m.animation_speed = as end
  if u.hero and a == "fly" and (u.player or u.boosting) then u.fl = (u.fl or 0) + dt * as; if u.fl > 1 then u.fl = 0; if S.t - (u.fls or 0) > .28 then u.fls = S.t; F.snd(u.span > 2.3 and "flap_big" or "flap", u.x, u.y, u.z, u.player and .16 or .3, 1.6 / (.6 + u.span * .35)) end end end
end
S.pose = pose

-- ===== шаг =====
local function tick_status(u, dt)
  local st = u.st
  for k, s in pairs(st) do s.t = s.t - dt; if s.t <= 0 then st[k] = nil; if s.done then s.done(u) end end end
  if st.regen then S.heal_quiet(u, st.regen.v * dt) end
  if st.burn then local b = st.burn; b.acc = (b.acc or 0) + dt; if b.acc >= .5 then b.acc = b.acc - .5; S.hit(b.src, u, b.v * .5, {burn = true}); F.burst("spark", u.x, u.y, u.z, C(1, .45, .1), .6) end end
end
function S.heal_quiet(u, v) if not u.dead then u.hp = min(u.maxhp, u.hp + v) end end

-- вода: всплеск, запас воздуха, рыба
local function water(u, dt)
  local wet = u.y < -.15 and W.height(u.x, u.z) < -.6
  if wet ~= (u.wet or false) then
    u.wet = wet; local v = abs(u.vy) + (abs(u.vx) + abs(u.vz)) * .3
    if v > 4 and S.t - (u.splash_t or -9) > .35 then u.splash_t = S.t; F.burst("splash", u.x, .1, u.z, C(.82, .93, 1), min(1.7, .35 + v * .035 + u.r * .25)); F.wave(u.x, .12, u.z, 2.5 + min(6, v * .16), C(.8, .95, 1), .9, true); F.snd("splash", u.x, 0, u.z, min(1, .35 + v * .02)) end
    if wet then u.st.burn = nil end; ev("water", u, wet)
  end
  if wet then
    u.air = u.air - dt * (u.boosting and 1.4 or 1)
    if u.air <= 0 then u.air = 0; u.gasp = (u.gasp or 0) + dt; if u.gasp > .5 then u.gasp = 0; S.hit(nil, u, u.maxhp * .05, {drown = true}) end end
    for _, q in ipairs(S.fish) do if q.t <= S.t and (q.x - u.x) ^ 2 + (q.y - u.y) ^ 2 + (q.z - u.z) ^ 2 < 30 then                       -- поймал рыбу
      q.t = S.t + 40; S.heal(u, u.maxhp * .16, nil, true); u.stam = u.maxstam; S.gold(u, 60); S.xp(u, 45); F.burst("rise", u.x, u.y, u.z, C(.5, .9, 1), 1); F.snd("coin", u.x, u.y, u.z, .8); ev("fish", u) end end
  elseif u.air < u.maxair then u.air = min(u.maxair, u.air + dt * u.maxair / 2.5) end
end

local function hero_tick(u, dt)
  water(u, dt)
  local home = S.home(u); local quiet = S.t - (u.hurt_t or -99) > 5
  local rg = u.regen * (quiet and 2 or 1) + (home and u.maxhp * .13 or 0); S.heal_quiet(u, rg * dt)
  local moving = abs(u.wx) + abs(u.wy) + abs(u.wz) > .2; local free = u.st.free
  if u.boosting and moving and not free then u.stam = max(0, u.stam - 20 * dt); if u.stam <= 0 then u.tired = true end
  else u.stam = min(u.maxstam, u.stam + (home and 60 or u.sreg) * dt * (u.st.wind and 3 or 1)); if u.stam > 22 then u.tired = false end end
  local rate = 1 / (1 - u.cdr); for _, a in pairs(u.ab) do if a.cd > 0 then a.cd = max(0, a.cd - dt * rate) end end
  local g = S.mode.income or 1.7; u.gold = u.gold + g * dt; u.earned = u.earned + g * dt; if S.mode.xp then S.xp(u, S.mode.xp * dt) end
end

function S.step(dt)
  S.t = S.t + dt
  for i = #S.jobs, 1, -1 do local j = S.jobs[i]; j.t = j.t - dt; if j.t <= 0 then table.remove(S.jobs, i); j.fn() end end
  for i = #S.units, 1, -1 do
    local u = S.units[i]
    if u.dead then
      if u.hero then
        u.respawn = u.respawn - dt
        if u.respawn <= 0 and not S.over then S.revive(u) end
      elseif S.t - u.died > 2.5 then if u.vis then S.unmodel(u.vis); u.vis = nil end; table.remove(S.units, i) end
    else
      tick_status(u, dt); if u.acd > 0 then u.acd = u.acd - dt end
      if u.hero then hero_tick(u, dt) end
      if u.think then u.think(u, dt) end
      if not u.dead and not struct(u) then S.move(u, dt) end
    end
  end
  for i = #S.projs, 1, -1 do local p = S.projs[i]; if step_proj(p, dt) then if p.nid then ev("spent", p) end; if p.vis then F.unshot(p.vis) end; table.remove(S.projs, i) end end
  for i = #S.zones, 1, -1 do
    local z = S.zones[i]; z.t = z.t - dt; z.n = z.n + dt
    if z.follow then if z.follow.dead then z.t = 0 else z.x, z.y, z.z = z.follow.x, z.follow.y, z.follow.z end end
    if z.frame then z.frame(z, dt) end
    if z.n >= z.every and z.t > -z.every then z.n = z.n - z.every; z.fn(z) end
    if z.t <= 0 then if z.done then z.done(z) end; table.remove(S.zones, i) end
  end
end

function S.revive(u)
  local b = S.bases[u.team]; u.x, u.y, u.z = S.perch(u.team, u.slot); u.wet, u.air = false, u.maxair; u.vx, u.vy, u.vz, u.kx, u.ky, u.kz = 0, 0, 0, 0, 0, 0
  u.dead, u.st, u.by, u.mo, u.foe = false, {}, {}, nil, nil; S.recalc(u); u.hp, u.stam = u.maxhp, u.maxstam; u.ax, u.ay, u.az = b.ax, 0, b.az
  if u.vis then u.vis.root.visible = true; u.vis.shown = true; u.vis.anim = "" end; S.add(u, "invuln", 2); F.burst("rise", u.x, u.y, u.z, S.TEAM[u.team].col, 1.6); ev("revive", u)
end

-- кадр: позы и снаряды
function S.draw(dt)
  S.lod = (S.lod or 0) + 1; for i, u in ipairs(S.units) do if u.hero and u.vis and (i + S.lod) % 12 == 0 then detail(u, u.vis) end; pose(u, dt) end
  for _, p in ipairs(S.projs) do if p.vis then
    local n = p.vis.n; n.position = V(p.x, p.y, p.z); n.rotation = V(math.asin(max(-1, min(1, p.dy))), atan(-p.dx, -p.dz), p.model and S.t * 6 or 0) end end
end

return S
