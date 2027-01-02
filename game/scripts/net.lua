-- Игра по сети без сервера: один игрок — хозяин, он считает бой; остальные шлют ему управление и повторяют мир у себя.
-- Свою птицу гость ведёт сразу, не дожидаясь ответа, а потом незаметно подправляет по словам хозяина.
local S = require("res://scripts/sim.lua")
local W = require("res://scripts/world.lua")
local F = require("res://scripts/fx.lua")
local G = require("res://scripts/blood.lua")
local M = require("res://scripts/match.lua")
local B = require("res://scripts/bots.lua")
local P = require("res://scripts/player.lua")
local BIRDS = require("res://scripts/birds.lua")
local UP = S.UP
local T = {PORT = 7787, MAX = 10, role = nil, id = 1, peers = {}, cb = {}, on = false}
local V, C = Vector3, Color
local floor, max, min, abs, sqrt, exp, sin, cos, asin, atan, pi = math.floor, math.max, math.min, math.abs, math.sqrt, math.exp, math.sin, math.cos, math.asin, math.atan, math.pi
local pack, unpack = string.pack, string.unpack
local function cl(v, a, b) if v ~= v then return 0 end; return v < a and a or v > b and b or v end
local function num(v) return type(v) == "number" and v == v and v > -1e6 and v < 1e6 and v or 0 end

-- всё, что гости видят и слышат, нумеруется: номер короче слова
local ST = {"stun", "root", "silence", "slow", "fear", "blind", "confuse", "burn", "weak", "held", "haste", "amp", "aspd", "armor", "regen", "shield", "steal", "reflect", "invis", "evade", "invuln", "hidden", "tough", "guard", "reveal", "sight", "eye", "scav", "ambush", "free", "wind", "snack"}
local FXK = {"feathers", "spark", "burst", "smoke", "splash", "snow", "leaves", "flame", "rise"}
local SN = {"boom", "buff", "coin", "crit", "dash", "death", "debuff", "dive", "fire", "flap", "flap_big", "heal", "hit", "hit_heavy", "horn", "ice", "invis", "kill", "level", "rune", "shield", "shot", "sonic", "splash", "stun", "tower_fall", "tower_shot", "wind"}
local ANIM = {"attack", "cast"}
local function index(t) local r = {}; for i, v in ipairs(t) do r[v] = i end; return r end
local STI, FXI, SNI, ANI = index(ST), index(FXK), index(SN), index(ANIM)
local PHASE = {"prep", "play", "over", "end"}; local PHI = index(PHASE)
local function i2(v) return floor(cl(v, -32767, 32767) + .5) end
local function pos(x, y, z) return pack("<i2i2i2", i2(x * 80), i2(y * 80), i2(z * 80)) end
local function b8(v) return floor(cl(v, 0, 255) + .5) end
local function rgb(c) return pack("BBB", b8(c.r * 200), b8(c.g * 200), b8(c.b * 200)) end
local function vel(v) return floor(cl(v / .75, -127, 127) + .5) end

---------------------------------------------------------------- связь
-- send(кому, вид, данные) — надёжно и по порядку; fast(кому, строка) — быстро, может потеряться
function T.bind(send, fast, ping) T.send, T.quick, T.ping = send, fast, ping end
function T.all(k, a) for id in pairs(T.peers) do T.send(id, k, a) end end
local function changed() if T.cb.changed then T.cb.changed() end end

---------------------------------------------------------------- комната
local function clean(s, d) s = type(s) == "string" and s:gsub("[%c]", "") or ""; if not utf8.len(s) then s = "" end; if utf8.len(s) > 16 then s = s:sub(1, utf8.offset(s, 17) - 1) end; return s:match("%S") and s or d end
local function seat(id, a) a = type(a) == "table" and a or {}; return {id = id, name = clean(a.name, "Птица " .. id), bird = BIRDS.by[a.bird] and a.bird or "raven", team = floor(cl(num(a.team), 0, 10))} end

function T.open(me, room) T.role, T.id, T.peers, T.on, T.err = "host", 1, {}, false, nil; T.room = {map = room.map, mode = room.mode, diff = room.diff, list = {seat(1, me)}} end
function T.enter(me) T.role, T.id, T.peers, T.on, T.room, T.mine, T.err = "guest", 0, {}, false, nil, me, nil end
function T.close() T.role, T.room, T.peers, T.on = nil, nil, {}, false; T.stop() end
function T.seat(id) for i, p in ipairs(T.room and T.room.list or {}) do if p.id == id then return p, i end end end
local function tell_room() T.room.play = T.on; T.all("room", T.room); changed() end
T.tell_room = tell_room
-- поменять птицу, стаю или имя
function T.me(a)
  if T.role == "host" then local p, i = T.seat(1); for k, v in pairs(a) do p[k] = v end; T.room.list[i] = seat(1, p); tell_room()
  elseif T.role == "guest" then for k, v in pairs(a) do T.mine[k] = v end; T.send(1, "me", T.mine) end
end
function T.set(a) if T.role == "host" then for k, v in pairs(a) do T.room[k] = v end; tell_room() end end

function T.joined(id, info)                                                              -- вошёл новый игрок
  if T.role ~= "host" or id == 1 then return end
  T.peers[id] = {id = id, buf = {}, n = 0, ev = {}, seq = 0, at = -9, inp = {0, 0, 0, 0, 0, -1, 0, 0}, cx = 0, cy = 20, cz = 0}
  table.insert(T.room.list, seat(id, info)); tell_room(); if T.on then T.settle(id) end
end
function T.left(id)
  if T.role ~= "host" then return end
  local g = T.peers[id]; T.peers[id] = nil; local p, i = T.seat(id); if i then table.remove(T.room.list, i) end
  if g and g.h and T.on then local h = g.h; h.human, h.bot, h.think, h.peer, h.boosting = false, true, B.hero, nil, false; h.wx, h.wy, h.wz = 0, 0, 0; local r = M.roster[h.team][h.slot]; r.human, r.peer = nil, nil; T.note(h.name .. " улетает из боя — птицу ведёт бот") end
  tell_room()
end
function T.note(s) S.ev("note", s) end

---------------------------------------------------------------- хозяин: начало боя
local function plan_for() local L = {}; for i, p in ipairs(T.room.list) do L[i] = {team = p.team > 0 and p.team or nil, bird = p.bird, name = p.name, peer = p.id} end; return M.plan({mode = T.room.mode, players = L}) end
-- состав для гостя: плоские таблицы, их понимает сеть
local function ticket() return {map = T.room.map, mode = T.room.mode, diff = T.room.diff, roster = T.roster, t = T.on and S.t or 0} end
function T.launch() T.roster = plan_for(); T.all("go", ticket()); return T.roster end

local O                                                                                   -- настоящие функции, пока стоят перехватчики
local function near(g, x, y, z, r) local a, b, c = g.cx - x, g.cy - y, g.cz - z; return a * a + b * b + c * c < r * r end
local function flush(g) if g.n > 0 then T.quick(g.id, "F" .. table.concat(g.buf)); g.buf, g.n = {}, 0 end end
local function put(g, s) if g.n + #s > 1000 then flush(g) end; g.buf[#g.buf + 1] = s; g.n = g.n + #s end
local function cast(x, y, z, r, s) for id, g in pairs(T.peers) do if g.ready and id ~= T.skip and near(g, x, y, z, r) then put(g, s) end end end
local function say(h, ...) local g = h and h.peer and T.peers[h.peer]; if g and g.ready then g.ev[#g.ev + 1] = {...} end end
local function shout(...) for _, g in pairs(T.peers) do if g.ready then g.ev[#g.ev + 1] = {...} end end end
local function id(u) return u and u.id or 0 end

-- какие события боя кому пересылать
local TAP = {
  die = function(u) if S.struct(u) then T.fallen[#T.fallen + 1] = u.id end; shout("die", u.id, S.t) end,
  kill = function(u, k, help) local L = {}; for i, h in ipairs(help or {}) do L[i] = h.id end; shout("kill", u.id, id(k), L, k and k.multi or 0) end,
  tower = function(u, k) shout("tower", u.id, id(k)) end, boss = function(u, t) shout("boss", u.id, t) end, boss_up = function(u) shout("boss_up", u.id) end,
  over = function(t) shout("over", t) end, finish = function(t) T.board(true); shout("finish", t) end, start = function() shout("start") end, extra = function() shout("extra") end, note = function(s) shout("note", s) end,
  heal = function(u, v) if v > 12 then say(u, "heal", u.id, v) end end, gold = function(h, n) if n >= 5 then say(h, "gold", h.id, n) end end, level = function(h) say(h, "level", h.id, h.lvl) end,
  miss = function(u, s) if u.hero then say(u, "miss", u.id, id(s)) end; if s and s ~= u then say(s, "miss", u.id, s.id) end end, status = function(u, n, t) say(u, "status", u.id, n, t) end, say = function(u, t) say(u, "say", u.id, t) end,
  shake = function(u, v) for _, g in pairs(T.peers) do if g.h and S.dist(g.h, u) < 40 then say(g.h, "shake", u.id, v) end end end, crash = function(u, d) say(u, "crash", u.id, d) end, turn = function(u, x, y, z) say(u, "turn", u.id, x, y, z) end,
  rune = function(h, k) local i = 1; for j, q in ipairs(M.RUNE) do if q == k then i = j end end; for _, a in ipairs(S.heroes) do if a.team == h.team then say(a, "rune", h.id, i) end end end,
  fish = function(u) say(u, "fish", u.id) end, thermal = function(u) say(u, "thermal", u.id) end, buy = function(u, i, n) say(u, "buy", u.id, i, n) end, cast = function(u, s) say(u, "cast", u.id, s) end,
  hit = function(u, src, d, o)
    local h = src and (src.owner or src); local s = pack("<BI2I2HB", 7, u.id, id(h), floor(cl(d * 8, 0, 65535)), (o.crit and 1 or 0) + (o.big and 2 or 0) + (o.burn and 4 or 0))
    for _, x in ipairs({h or false, u}) do local g = x and x.peer and T.peers[x.peer]; if g and g.ready then put(g, s) end end
  end,
  spent = function(p) cast(p.x, p.y, p.z, 190, pack("<BI2", 10, p.nid)) end}

local function hook()
  if O then return end; O = {burst = F.burst, snd = F.snd, wave = F.wave, play = S.play, proj = S.proj, hit = G.hit}; T.shots = 0
  F.burst = function(k, x, y, z, c, s, d) O.burst(k, x, y, z, c, s, d); if T.air and FXI[k] then
    local a = pack("B", d and 2 or 1) .. pack("B", FXI[k]) .. pos(x, y, z) .. rgb(c or C(1, .85, .5)) .. pack("B", b8((s or 1) * 32)); if d then a = a .. pack("bbb", floor(cl(d.x, -1, 1) * 127), floor(cl(d.y, -1, 1) * 127), floor(cl(d.z, -1, 1) * 127)) end; cast(x, y, z, 170, a) end end
  F.snd = function(n, x, y, z, v, p) O.snd(n, x, y, z, v, p); if T.air then local i = SNI[n]; local t = pos(x, y, z) .. pack("BB", b8((v or .8) * 100), b8((p or 1) * 80)); cast(x, y, z, 150, i and pack("BB", 3, i) .. t or pack("<Bs1", 4, n) .. t) end end
  F.wave = function(x, y, z, r, c, t, f) O.wave(x, y, z, r, c, t, f); if T.air then cast(x, y, z, 170, pack("B", 5) .. pos(x, y, z) .. pack("B", b8(r * 3)) .. rgb(c or C(1, .9, .6)) .. pack("BB", b8((t or .5) * 100), f and 1 or 0)) end end
  S.play = function(u, a, t) O.play(u, a, t); if T.air and ANI[a] then cast(u.x, u.y, u.z, 170, pack("<BI2BB", 6, u.id, ANI[a], b8((t or .45) * 100))) end end
  S.proj = function(p) O.proj(p); if T.air then T.shots = T.shots % 60000 + 1; p.nid = T.shots
    cast(p.x, p.y, p.z, 190, pack("<BI2", 9, p.nid) .. pos(p.x, p.y, p.z) .. pack("<i2i2i2I2I2I2", i2(p.dx * 32767), i2(p.dy * 32767), i2(p.dz * 32767), floor(cl(p.sp * 100, 0, 65535)), id(p.to), floor(cl((p.life or 1) * 500, 0, 65535))) .. rgb(p.col) .. pack("<Bffs1", b8((p.size or 1) * 25), p.vy or 0, p.g or 0, p.model or "") .. pack("BB", p.ride and 1 or 0, b8((p.soft or 0) * 10))) end; return p end
  G.hit = function(u, s, d, o) O.hit(u, s, d, o); if T.air and d >= 4 and not o.burn and T.now - (u.nbl or -9) > .1 then u.nbl = T.now; cast(u.x, u.y, u.z, 95, pack("<BI2I2HB", 8, u.id, id(s), floor(cl(d * 8, 0, 65535)), o.crit and 1 or 0)) end end
end
local function unhook() if O then F.burst, F.snd, F.wave, S.play, S.proj, G.hit = O.burst, O.snd, O.wave, O.play, O.proj, O.hit; O = nil end end

-- бой начался: M.start уже вызван с составом T.roster
function T.begin()
  T.on, T.now, T.acc, T.k, T.fallen = true, 0, 0, 0, {}; T.base = S.uid; for _, u in ipairs(S.units) do u.nk = true end
  for _, g in pairs(T.peers) do g.ready, g.h, g.ev, g.buf, g.n = false, nil, {}, {}, 0 end
  for _, h in ipairs(S.heroes) do if h.peer and T.peers[h.peer] then T.peers[h.peer].h = h end end
  S.tap = function(n, ...) local f = TAP[n]; if f then f(...) end end; hook(); tell_room()
end
function T.stop() T.on = false; unhook(); S.tap, S.mirror = nil, nil; T.U = nil; T.undo() end
function T.leave() if T.role == "host" and T.on then T.all("stop", 0) end; T.stop(); if T.role == "host" then tell_room() end end      -- хозяин закончил бой: все возвращаются в комнату

-- вошёл посреди боя: занимает место бота в стае, где людей меньше
function T.settle(pid)
  local g = T.peers[pid]; local cnt, best = {}, nil; for t = 1, S.NT do cnt[t] = 0 end; for _, h in ipairs(S.heroes) do if h.human then cnt[h.team] = cnt[h.team] + 1 end end
  for _, h in ipairs(S.heroes) do if h.bot and (not best or cnt[h.team] < cnt[best.team] or cnt[h.team] == cnt[best.team] and best.dead and not h.dead) then best = h end end
  if not best or S.over then return end
  local h = best; h.human, h.bot, h.think, h.peer, h.focus, h.boosting = true, false, nil, pid, nil, false; h.wx, h.wy, h.wz = 0, 0, 0; g.h = h; local p = T.seat(pid); h.name = p.name; if M.mode.n == 1 then S.TEAM[h.team].name = h.name end
  local r = M.roster[h.team][h.slot]; r.human, r.peer, r.name = true, pid, h.name; T.roster = M.roster; T.send(pid, "go", ticket()); shout("name", h.id, h.name); S.ev("name", h, h.name); T.note(h.name .. " вступает в бой")
end

local function rec(u)                                                                     -- новая птица: всё, что нужно, чтобы её нарисовать
  local a = u.vis and u.vis.a or {"", 1, "", false}
  return pack("<I2s1B", u.id, u.kind, u.team) .. pos(u.x, u.y, u.z) .. pack("<ffffffs1s1fs1BI2s1", u.maxhp or 1, u.hp or 1, u.r, u.speed, u.flap or 1.4, u.span or 0, u.name or "", a[1], a[2], tostring(a[3]), a[4] and 1 or 0, id(u.owner), u.def and u.def.id or "")
end
local function sync(g)
  local L, dead = {}, {}; for _, u in ipairs(S.units) do if u.id > T.base then if not u.dead then L[#L + 1] = rec(u) end end end
  for i, v in ipairs(T.fallen) do dead[i] = v end
  g.ready = true; T.send(g.id, "sync", {t = S.t, born = L, dead = dead, down = {M.down[1], M.down[2]}, over = S.over or 0}); T.slow(g); T.board()
end

local function hero_rec(u)
  local m, sh = 0, 0; for k, s in pairs(u.st) do local i = STI[k]; if i then m = m | 1 << (i - 1) end end; if u.st.shield then sh = b8(u.st.shield.v / u.maxhp * 200) end
  local mo = u.mo; local f = (u.dead and 1 or 0) + (u.boosting and 2 or 0) + (u.wet and 4 or 0) + (mo and (mo.name == "lunge" and 8 or mo.name == "stoop" and 16 or 24) or 0) + (u.carry and 32 or 0) + (mo and mo.pose == "fly" and 64 or 0)
  return pack("<I2", u.id) .. pos(u.x, u.y, u.z) .. pack("<bbbBbBI2I4B", vel(u.vx), vel(u.vy), vel(u.vz), floor((atan(-u.ax, -u.az) / (2 * pi) * 256) % 256), floor(asin(cl(u.ay, -1, 1)) / 1.5708 * 127), f, floor(cl(u.dead and (u.respawn or 0) * 20 or u.hp + .99, 0, 65535)), m, sh)
end
local function mine(g)
  local u = g.h; local L, n = {}, 0; for k, s in pairs(u.st) do local i = STI[k]; if i then n = n + 1; L[n] = pack("<BI2f", i, floor(cl(s.t * 50, 0, 65535)), type(s.v) == "number" and s.v or 0) end end
  local up = {}; for i, q in ipairs(UP) do up[i] = string.char(u.up[q.id]) end
  return pack("<BfI2I2BI2I2I2BBB", 77, u.gold, floor(cl(u.xp, 0, 65535)), floor(cl(u.stam * 20, 0, 65535)), b8(u.air * 8), floor(cl(u.ab.q.cd * 100, 0, 65535)), floor(cl(u.ab.e.cd * 100, 0, 65535)), floor(cl(u.acd * 500, 0, 65535)), u.seeds, u.tired and 1 or 0, u.lvl) .. table.concat(up) .. pack("B", n) .. table.concat(L)
end
function T.slow(only)                                                                     -- ход боя: время, очки, руны, рыба
  local fish = 0; for i, q in ipairs(S.fish) do if q.t > S.t then fish = fish | 1 << (i - 1) end end
  local s = {pack("<BBffBI2I4BI2I2", 90, PHI[M.phase] or 1, M.next, M.boss_t, S.over or 0, M.wave, fish, S.NT, M.down[1] or 0, M.down[2] or 0)}; for t = 1, S.NT do s[#s + 1] = pack("<I2", S.score[t]) end
  s[#s + 1] = pack("B", #S.runes); for _, r in ipairs(S.runes) do s[#s + 1] = pack("B", r.on and r.k or 0) end; s = table.concat(s)
  if only then T.quick(only.id, s) else for i, g in pairs(T.peers) do if g.ready then T.quick(i, s) end end end
end
function T.board(sure)                                                                    -- таблица боя; sure — дойдёт наверняка
  local s = {"B"}; for _, h in ipairs(S.heroes) do s[#s + 1] = pack("<I2BBBBI2I2I4B", h.id, h.lvl, min(h.kills, 255), min(h.deaths, 255), min(h.assists, 255), min(h.cs, 65535), floor(min(h.earned, 65535)), floor(h.herodmg), min(h.streak, 255)); for _, q in ipairs(UP) do s[#s + 1] = string.char(h.up[q.id]) end end
  s = table.concat(s); for i, g in pairs(T.peers) do if g.ready then if sure then T.send(i, "board", s) else T.quick(i, s) end end end
end

-- управление гостя → его птица
function T.drive(dt)
  T.now = T.now + dt
  for pid, g in pairs(T.peers) do local h, i = g.h, g.inp
    if h and g.ready and not h.dead and not S.over then
      if T.now - g.at > .8 then h.wx, h.wy, h.wz, h.boosting = 0, 0, 0, false                 -- связь прервалась: птица зависает
      else
        h.wx, h.wy, h.wz, h.ax, h.ay, h.az = i[1], i[2], i[3], i[4], i[5], i[6]; local e = S.ids[i[8]]; if e and not S.can_hit(h, e) then e = nil end; h.focus = e
        h.boosting = i[7] & 1 > 0 and (h.st.free or (not h.tired and h.stam > 1)) and abs(h.wx) + abs(h.wy) + abs(h.wz) > .2 and true or false
        if i[7] & 2 > 0 then local d = e and S.dist(h, e) - e.r or 999; local r = S.reach(h) + 2.5; if d < r or not e or d > P.LOCK * .6 then T.skip = pid; S.attack(h, d < r and e or nil); T.skip = nil end end
      end
    end
  end
end

-- кадр хозяина: drive и M.step уже прошли, теперь рассылка
function T.cast(dt)
  if not next(T.peers) then return end
  local born = {}; for i = #S.units, 1, -1 do local u = S.units[i]; if u.nk then break end; u.nk = true; if u.vis or u.kind ~= "creep" then born[#born + 1] = rec(u) end end      -- новые всегда в конце списка
  if #born > 0 then for i, g in pairs(T.peers) do if g.ready then T.send(i, "born", born) end end end
  T.acc = T.acc + dt; if T.acc < .05 then return end; T.acc = min(T.acc - .05, .05); T.k = T.k + 1; local k = T.k
  local L = {}; for _, h in ipairs(S.heroes) do L[#L + 1] = hero_rec(h) end; L = table.concat(L)
  for i, g in pairs(T.peers) do if g.ready then
    if #g.ev > 0 then T.send(i, "ev", g.ev); g.ev = {} end; flush(g)
    T.quick(i, pack("<BfI2B", 72, S.t, g.seq, b8((T.now - g.at) * 250)) .. L)
    if k % 2 == 0 and g.h then T.quick(i, mine(g)) end
    local c, n = {}, 0; local function out() if n > 0 then T.quick(i, pack("<Bf", 67, S.t) .. table.concat(c)); c, n = {}, 0 end end
    for _, u in ipairs(S.units) do if u.id > T.base and not u.dead then local big = u.kind == "decoy" or u.kind == "boss"; if (k + u.id) % (near(g, u.x, u.y, u.z, 130) and (big and 1 or 3) or 12) == 0 then
      n = n + 1; c[n] = pack("<I2", u.id) .. pos(u.x, u.y, u.z) .. pack("bbbB", vel(u.vx), vel(u.vy), vel(u.vz), b8(u.hp / u.maxhp * 255)); if n == 80 then out() end end end end; out()
  end end
  if k % 5 == 0 then local s = {"S"}; for _, u in ipairs(S.units) do if u.id > T.base and not u.hero then break end; if S.struct(u) and not u.dead then s[#s + 1] = pack("<I2I2BI2", u.id, floor(u.hp + .99), u.locked and 1 or 0, id(u.focus)) end end; s = table.concat(s); for i, g in pairs(T.peers) do if g.ready then T.quick(i, s) end end end
  if k % 10 == 0 then T.slow() end; if k % 20 == 0 then T.board() end
end

---------------------------------------------------------------- гость
local HIST = 90
function T.join_match() T.gen, T.ask = (T.gen or 0) + 1, 0                                                                   -- M.start у гостя прошёл: дальше бой ведёт хозяин
  T.on, T.now, T.sent, T.h, T.hi, T.ax, T.ay, T.az, T.rx, T.ry, T.rz = true, 0, {}, {}, 0, 0, 0, 0, 0, 0, 0; T.seq, T.out, T.pt, T.hitat, T.castat, T.last = 0, 0, -1, -9, -9, 0; S.mirror = true; T.base = S.uid; S.tap = nil; T.fix = {n = 0, sum = 0, top = 0}
  for _, u in ipairs(S.units) do u.think = nil end
  T.act = T.act or S.act; local A = T.act
  S.act = {
    attack = function(u, e) if u.acd > 0 then return false end; local r = S.attack(u, e); if r then T.hitat = T.now end; return r end,             -- бросок виден сразу, урон посчитает хозяин
    cast = function(u, s) local ok, why = S.can_cast(u, s); if not ok then return false, why end; local e = u.focus; T.send(1, "cast", {s, u.ax, u.ay, u.az, id(e)}); u.ab[s].cd = .35; T.castat = T.now; if u.mo then u.mo = nil end; S.play(u, "cast", .4); return true end,
    buy = function(u, i) local full = i == "seeds" and u.seeds >= 5 or i == "all" and u.ups >= UP.MAX * #UP or UP.by[i] and u.up[i] >= UP.MAX; if full then return false, i == "seeds" and "Больше пяти не унести" or "Уже лучше некуда" end; local p = S.price(u, i); if u.gold < p then return false, "Не хватает монет: нужно " .. p end; T.send(1, "buy", i); return true end,
    seeds = function(u) if u.seeds <= 0 or u.dead or u.st.snack then return false end; T.send(1, "seeds", 0); return true end}
end
function T.undo() if T.act then S.act = T.act; T.act = nil end end

local NOMO, DIVE, FLY = nil, {pose = "dive", far = true}, {pose = "fly", far = true}; local STOOP = {pose = "dive", name = "stoop", far = true}
local function snap(u) local n = u.n; u.x, u.y, u.z, u.vx, u.vy, u.vz = n.x, n.y, n.z, n.vx, n.vy, n.vz end
local function fall(u) u.dead, u.hp, u.died, u.landed, u.mo, u.st = true, 0, S.t, nil, nil, {}; u.streak = 0 end
local function rise(u) u.dead, u.landed, u.st, u.by, u.mo, u.dying = false, nil, {}, {}, nil, nil; if u.n then snap(u) end; if u.vis then u.vis.root.visible = true; u.vis.shown = true; u.vis.anim = "" end; if u == S.player then T.ax, T.ay, T.az, T.rx, T.ry, T.rz, T.h, T.hi = 0, 0, 0, 0, 0, 0, {}, 0 end end
local function recalc(u) local a = u.hp; S.recalc(u); u.hp = min(a, u.maxhp) end

-- где своя птица была в момент c (по часам гостя), без накопленных поправок
local function past(c)
  for k = 0, HIST - 2 do local a, b = T.h[(T.hi - k - 1) % HIST], T.h[(T.hi - k) % HIST]; if not a or not b then return end
    if a[1] <= c and c <= b[1] then local q = b[1] > a[1] and (c - a[1]) / (b[1] - a[1]) or 1; return a[2] + (b[2] - a[2]) * q, a[3] + (b[3] - a[3]) * q, a[4] + (b[4] - a[4]) * q end end
end

local R = {}                                                                              -- разбор быстрых сообщений по первой букве
R[72] = function(s, p)                                                                    -- H: все герои
  local t, ack, age; t, ack, age, p = unpack("<fI2B", s, p); if t < T.pt then return end; T.pt = t; T.last = T.now; local me = S.player
  local est = t + min(.25, (T.ping and T.ping(1) or 0) * .0005); local d = est - S.t; S.t = abs(d) > .6 and est or S.t + d * .06
  while p <= #s do
    local i, x, y, z, vx, vy, vz, yw, pt, f, hp, m, sh; i, x, y, z, vx, vy, vz, yw, pt, f, hp, m, sh, p = unpack("<I2i2i2i2bbbBbBI2I4B", s, p); local u = S.ids[i]
    if u and u.hero then
      local n = u.n or {}; u.n = n; n.x, n.y, n.z, n.vx, n.vy, n.vz, n.t = x / 80, y / 80, z / 80, vx * .75, vy * .75, vz * .75, t; local dead = f & 1 > 0
      if dead then if not u.dead then fall(u) end; u.respawn = hp / 20
      else
        if u.dead and t > u.died + .05 then rise(u) end
        if not u.dead then
          u.hp = min(hp, u.maxhp); local mo = f >> 3 & 3; local held = mo >= 2 or f & 32 > 0 or m & 1 << (STI.held - 1) > 0
          if u ~= me then
            u.boosting, u.wet = f & 2 > 0, f & 4 > 0; u.mo = mo >= 2 and (f & 64 > 0 and FLY or mo == 2 and STOOP or DIVE) or NOMO; local a, b = yw / 256 * 2 * pi, pt / 127 * 1.5708; u.ax, u.ay, u.az = -sin(a) * cos(b), sin(b), -cos(a) * cos(b)
            if m ~= u.mask then u.mask = m; local st = {}; for k = 1, 32 do if m & 1 << (k - 1) > 0 then st[ST[k]] = {t = 1, v = .3} end end; u.st = st end
            if u.st.shield then u.st.shield.v = sh / 200 * u.maxhp end
          else
            if held then u.mo = mo == 2 and STOOP or f & 64 > 0 and FLY or DIVE elseif u.mo and u.mo.far then u.mo = nil; T.h, T.hi, T.ax, T.ay, T.az, T.rx, T.ry, T.rz = {}, 0, 0, 0, 0, 0, 0, 0 end
            local c = T.sent[ack]; if c and not held then local px, py, pz = past(c + age / 250)
              if px then local ex, ey, ez = n.x - px - T.ax, n.y - py - T.ay, n.z - pz - T.az; local e = sqrt(ex * ex + ey * ey + ez * ez); T.fix.n = T.fix.n + 1; T.fix.sum = T.fix.sum + e; T.fix.top = max(T.fix.top, e)
                if e > 14 then snap(u); T.h, T.hi, T.ax, T.ay, T.az, T.rx, T.ry, T.rz = {}, 0, 0, 0, 0, 0, 0, 0 else local k = min(.9, .25 + e * .25); T.rx, T.ry, T.rz = ex * k, ey * k, ez * k end end      -- поправка расходится на несколько кадров: рывка не видно
            elseif not c and not held and S.dist(u, n) > 6 then snap(u) end
          end
        end
      end
    end
  end
end
R[67] = function(s, p)                                                                    -- C: стайные птицы, звери, двойники
  local t; t, p = unpack("<f", s, p)
  while p <= #s do local i, x, y, z, vx, vy, vz, hp; i, x, y, z, vx, vy, vz, hp, p = unpack("<I2i2i2i2bbbB", s, p); local u = S.ids[i]
    if u and not u.dead and (not u.n or t >= u.n.t) then local first = not u.n; local n = u.n or {}; u.n = n; n.x, n.y, n.z, n.vx, n.vy, n.vz, n.t = x / 80, y / 80, z / 80, vx * .75, vy * .75, vz * .75, t; u.hp = max(1, hp / 255 * u.maxhp); u.seen = T.now; if first then snap(u) end end end
end
R[77] = function(s, p)                                                                    -- M: своё — монеты, силы, перезарядка, состояния
  local u = S.player; if not u then return end
  local g, xp, stam, air, q, e, acd, seeds, tired, lv; g, xp, stam, air, q, e, acd, seeds, tired, lv, p = unpack("<fI2I2BI2I2I2BBB", s, p); local lag = (T.ping and T.ping(1) or 0) / 1000 + .15
  u.gold, u.xp, u.stam, u.air, u.seeds, u.tired = g, xp, stam / 20, min(u.maxair, air / 8), seeds, tired == 1
  if T.now - T.castat > lag then u.ab.q.cd, u.ab.e.cd = q / 100, e / 100 end; if T.now - T.hitat > lag then u.acd = acd / 500 end
  local ups, diff = 0, lv ~= u.lvl; for _, c in ipairs(UP) do local v = s:byte(p); p = p + 1; ups = ups + v; if u.up[c.id] ~= v then u.up[c.id] = v; diff = true end end; if diff then u.lvl, u.ups = lv, ups; recalc(u) end
  local n; n, p = unpack("B", s, p); local st = {}; for _ = 1, n do local i, t, v; i, t, v, p = unpack("<BI2f", s, p); local k = ST[i]; if k then local o = u.st[k]; st[k] = {t = t / 50, v = v, full = o and o.full or t / 50, src = o and o.src} end end; if not u.dead then u.st = st end
end
R[83] = function(s, p) while p <= #s do local i, hp, l, f; i, hp, l, f, p = unpack("<I2I2BI2", s, p); local u = S.ids[i]; if u and not u.dead then u.hp, u.locked, u.focus = min(hp, u.maxhp), l == 1, S.ids[f] end end end   -- S: вышки и гнёзда
R[90] = function(s, p)                                                                    -- Z: ход боя
  local ph, nx, bt, over, wv, fish, nt, d1, d2; ph, nx, bt, over, wv, fish, nt, d1, d2, p = unpack("<BffBI2I4BI2I2", s, p); if nt ~= S.NT then return end
  if M.phase ~= "end" then M.phase = PHASE[ph] or "play" end; M.next, M.boss_t, M.wave = nx, bt, wv; if over > 0 then S.over = over end; M.down[1], M.down[2] = d1, d2
  for t = 1, nt do S.score[t], p = unpack("<I2", s, p) end; for i, q in ipairs(S.fish) do q.t = fish & 1 << (i - 1) > 0 and S.t + 5 or 0 end
  local n; n, p = unpack("B", s, p); for i = 1, n do local k; k, p = unpack("B", s, p); local r = S.runes[i]; if r then if k == 0 then if r.on then M.rune(r) end elseif r.k ~= k or not r.on then M.rune(r, k) end end end
end
R[66] = function(s, p)                                                                    -- B: таблица
  while p <= #s do local i, lv, k, d, a, cs, ea, dm, str; i, lv, k, d, a, cs, ea, dm, str, p = unpack("<I2BBBBI2I2I4B", s, p); local h = S.ids[i]; local diff, ups = false, 0
    for _, q in ipairs(UP) do local v = s:byte(p); p = p + 1; ups = ups + v; if h and h ~= S.player and h.up[q.id] ~= v then h.up[q.id] = v; diff = true end end
    if h then h.kills, h.deaths, h.assists, h.cs, h.earned, h.herodmg, h.streak = k, d, a, cs, ea, dm, str; if h ~= S.player then if h.lvl ~= lv then diff = true end; if diff then h.lvl, h.ups = lv, ups; recalc(h) end end end end
end
local function col(r, g, b) return C(r / 200, g / 200, b / 200) end
R[70] = function(s, p)                                                                    -- F: частицы, звуки, снаряды, удары
  while p <= #s do local k; k, p = unpack("B", s, p)
    if k == 1 or k == 2 then local f, x, y, z, r, g, b, sc; f, x, y, z, r, g, b, sc, p = unpack("<Bi2i2i2BBBB", s, p); local d; if k == 2 then local a, c, e; a, c, e, p = unpack("bbb", s, p); d = V(a / 127, c / 127, e / 127) end; if FXK[f] then F.burst(FXK[f], x / 80, y / 80, z / 80, col(r, g, b), sc / 32, d) end
    elseif k == 3 or k == 4 then local n; if k == 3 then n, p = unpack("B", s, p); n = SN[n] else n, p = unpack("s1", s, p) end; local x, y, z, v, q; x, y, z, v, q, p = unpack("<i2i2i2BB", s, p); if n and n:match("^[%w_]+$") then F.snd(n, x / 80, y / 80, z / 80, v / 100, q / 80) end
    elseif k == 5 then local x, y, z, r, cr, cg, cb, t, f; x, y, z, r, cr, cg, cb, t, f, p = unpack("<i2i2i2BBBBBB", s, p); F.wave(x / 80, y / 80, z / 80, r / 3, col(cr, cg, cb), t / 100, f == 1)
    elseif k == 6 then local i, a, t; i, a, t, p = unpack("<I2BB", s, p); local u = S.ids[i]; if u and ANIM[a] then S.play(u, ANIM[a], t / 100) end
    elseif k == 7 then local i, a, d, f; i, a, d, f, p = unpack("<I2I2HB", s, p); local u, h = S.ids[i], S.ids[a]; if u then if h and h.hero and u == S.player then u.foe, u.foe_t = h, S.t end; S.ev("hit", u, h, d / 8, {crit = f & 1 > 0, big = f & 2 > 0, burn = f & 4 > 0}) end
    elseif k == 8 then local i, a, d, f; i, a, d, f, p = unpack("<I2I2HB", s, p); local u = S.ids[i]; if u then G.hit(u, S.ids[a], d / 8, {crit = f == 1}) end
    elseif k == 9 then
      local i, x, y, z, dx, dy, dz, sp, to, life, r, g, b, sz, vy, gr, md, ride, soft; i, x, y, z, dx, dy, dz, sp, to, life, r, g, b, sz, vy, gr, md, ride, soft, p = unpack("<I2i2i2i2i2i2i2I2I2I2BBBBffs1BB", s, p)
      if dx ~= 0 or dy ~= 0 or dz ~= 0 then S.projs[#S.projs + 1] = {nid = i, x = x / 80, y = y / 80, z = z / 80, dx = dx / 32767, dy = dy / 32767, dz = dz / 32767, sp = sp / 100, to = S.ids[to], life = life / 500, vy = vy, g = gr > 0 and gr or nil, soft = soft > 0 and soft / 10 or nil, ride = ride == 1 and 2 or nil, model = md ~= "" and md or nil, vis = F.shot(col(r, g, b), sz / 25, md ~= "" and md or nil)} end
    elseif k == 10 then local i; i, p = unpack("<I2", s, p); for _, q in ipairs(S.projs) do if q.nid == i then q.life = min(q.life, .02) end end
    else return end
  end
end

local function born(s)
  local i, kind, team, x, y, z, mh, hp, r, sp, fl, span, name, mid, ms, mt, mf, own, def = unpack("<I2s1Bi2i2i2ffffffs1s1fs1BI2s1", s)
  if S.ids[i] and not S.ids[i].dead then return end
  local keep = S.uid; S.uid = i - 1; local u = S.base(kind, team, x / 80, y / 80, z / 80); S.uid = max(keep, i); u.maxhp, u.hp, u.r, u.speed, u.flap, u.span, u.name = mh, hp, r, sp, fl, span > 0 and span or nil, name; u.owner = S.ids[own]; u.def = BIRDS.by[def]; u.seen = T.now + 1
  if mid ~= "" then u.vis = S.model(mid, ms, mt, mf == 1) end; if kind == "boss" then S.boss = u end
end
local function die(i, t, quiet) local u = S.ids[i]; if not u or u.dying then return end; u.dying = true; if not u.dead then fall(u) end; u.died = max(S.t, t or 0); if u.fall then u.fall() elseif not quiet and not S.struct(u) then G.kill(u) end end

local EV = {die = function(i, t) die(i, t) end, tower = function(i, k) local u = S.ids[i] or {}; if u.kind then S.ev("tower", u, S.ids[k]) end end,
  kill = function(i, k, help, multi) local u, h = S.ids[i], S.ids[k]; if not u then return end; local L = {}; for n, v in ipairs(help or {}) do L[n] = S.ids[v] end; if h then h.multi = multi end; S.ev("kill", u, h, L) end,
  over = function(t) S.over = t; S.ev("over", t) end, finish = function(t) M.phase = "end"; S.ev("finish", t) end, note = function(s) S.ev("note", s) end, rune = function(h, i) local u = S.ids[h]; if u then S.ev("rune", u, M.RUNE[i]) end end,
  name = function(i, s) local h = S.ids[i]; if h then h.name = s; if M.mode.n == 1 then S.TEAM[h.team].name = s end; S.ev("name", h, s) end end,
  deny = function(why, s) S.ev("deny", why, s); T.castat = -9 end, miss = function(u, s) if S.ids[u] then S.ev("miss", S.ids[u], S.ids[s]) end end, start = function() S.ev("start") end, extra = function() S.ev("extra") end,
  level = function(i, lv) local h = S.ids[i]; if h then h.lvl = lv; recalc(h); S.ev("level", h) end end}
local PLAIN = {boss = 1, boss_up = 1, heal = 1, gold = 1, status = 1, say = 1, shake = 1, crash = 1, turn = 1, fish = 1, thermal = 1, buy = 1, cast = 1}      -- первый довод — птица, остальное как есть

---------------------------------------------------------------- приём
function T.fast(from, s)
  if type(s) ~= "string" or #s < 2 then return end
  if T.role == "host" then local g = T.peers[from]; if g and s:byte() == 73 and #s == 21 then
      local q, f, a, b, c, x, y, z, e, cx, cy, cz = unpack("<I2BbbbI2I2I2I2i2i2i2", s, 2); if (q - g.seq) % 65536 > 32767 then return end
      local i = g.inp; x, y, z = (x - 32768) / 32767, (y - 32768) / 32767, (z - 32768) / 32767; local l = sqrt(x * x + y * y + z * z); if l > .5 then i[4], i[5], i[6] = x / l, y / l, z / l end
      i[1], i[2], i[3], i[7], i[8] = a / 100, b / 100, c / 100, f, e; g.seq, g.at = q, T.now or 0; g.cx, g.cy, g.cz = cx / 80, cy / 80, cz / 80 end; return end
  if T.role == "guest" and from == 1 and T.on and T.live then local f = R[s:byte()]; if f then f(s, 2) end end
end
function T.msg(from, k, a)
  if T.role == "host" then
    local g = T.peers[from]; if not g then return end
    if k == "me" then local p, i = T.seat(from); if i then T.room.list[i] = seat(from, a); tell_room() end
    elseif not T.on then return
    elseif k == "ready" then if g.h and (not g.ready or g.gen ~= a) then g.gen = a; sync(g) elseif not g.ready then T.settle(from) end
    elseif g.h and g.ready and not S.over then local h = g.h; T.air = true
      if k == "cast" and type(a) == "table" and (a[1] == "q" or a[1] == "e") then local x, y, z = num(a[2]), num(a[3]), num(a[4]); local l = sqrt(x * x + y * y + z * z); if l > .5 then h.ax, h.ay, h.az = x / l, y / l, z / l; g.inp[4], g.inp[5], g.inp[6] = h.ax, h.ay, h.az end; local e = S.ids[num(a[5])]; h.focus = e and S.can_hit(h, e) and e or nil
        local ok, why = S.cast(h, a[1]); if not ok then say(h, "deny", why or "", a[1]) end
      elseif k == "buy" and (a == "all" or a == "seeds" or UP.by[a]) then local ok, why = S.buy(h, a); if not ok then say(h, "deny", why) end
      elseif k == "seeds" then S.seeds(h) end; T.air = false end
  elseif T.role == "guest" and from == 1 then
    if k == "room" then T.room = a; for _, p in ipairs(a.list) do if p.id == T.id then for q, v in pairs(p) do T.mine[q] = v end end end; changed()
    elseif k == "go" then T.live = false; for t, r in ipairs(a.roster) do for _, p in ipairs(r) do p.me = p.peer == T.id or nil end end; if T.cb.go then T.cb.go(a) end
    elseif k == "stop" then T.live = false; if T.cb.stop then T.cb.stop() end
    elseif not T.on then return
    elseif k == "sync" then T.live = true; S.t = a.t; for _, s in ipairs(a.born) do born(s) end; for _, i in ipairs(a.dead) do local u = S.ids[i]; if u and u.kind == "nest" then u.dead, u.died = true, S.t else die(i, S.t, true) end end; M.down = {a.down[1], a.down[2]}; if a.over > 0 then S.over = a.over end
    elseif k == "born" then for _, s in ipairs(a) do born(s) end
    elseif k == "board" then R[66](a, 2)
    elseif k == "ev" then for _, e in ipairs(a) do local n = e[1]; if EV[n] then EV[n](e[2], e[3], e[4], e[5]) elseif PLAIN[n] then local u = S.ids[e[2]]; if u then S.ev(n, u, e[3], e[4], e[5]) end end end end
  end
end
function T.ready() T.send(1, "ready", T.gen) end                                          -- гость загрузил локацию; gen — номер загрузки: повтор того же «готов» второй раз мир не шлёт

---------------------------------------------------------------- гость: кадр
local function shots(dt)
  for i = #S.projs, 1, -1 do local p = S.projs[i]; p.life = p.life - dt; local e = p.to; if e and (e.dead or e.st.hidden) then e, p.to = nil, nil end
    if e then local dx, dy, dz = e.x - p.x, e.y - p.y, e.z - p.z; local d = max(.1, sqrt(dx * dx + dy * dy + dz * dz)); local k = p.soft and min(1, dt * p.soft) or 1; dx, dy, dz = p.dx + (dx / d - p.dx) * k, p.dy + (dy / d - p.dy) * k, p.dz + (dz / d - p.dz) * k; local l = max(.01, sqrt(dx * dx + dy * dy + dz * dz)); p.dx, p.dy, p.dz = dx / l, dy / l, dz / l; if p.soft then p.soft = p.soft + dt * 9 end; if d < e.r + p.sp * dt then p.life = 0 end end
    if p.g then p.vy = (p.vy or 0) - p.g * dt; p.y = p.y + p.vy * dt end; p.x, p.y, p.z = p.x + p.dx * p.sp * dt, p.y + p.dy * p.sp * dt, p.z + p.dz * p.sp * dt; if p.ride then p.y = max(p.y, W.floor(p.x, p.z) + p.ride) end
    if p.life <= 0 then F.unshot(p.vis); table.remove(S.projs, i) end end
end
local function follow(u, dt, far)                                                         -- чужая птица: летит по своей скорости и плавно сходится с тем, что сказал хозяин
  local n = u.n; if not n then return end; local a = cl(S.t - n.t, 0, far and .9 or .3); local tx, ty, tz = n.x + n.vx * a, n.y + n.vy * a, n.z + n.vz * a
  local q = 1 - exp(-dt * 15); u.vx, u.vy, u.vz = u.vx + (n.vx - u.vx) * q, u.vy + (n.vy - u.vy) * q, u.vz + (n.vz - u.vz) * q
  u.x, u.y, u.z = u.x + u.vx * dt, u.y + u.vy * dt, u.z + u.vz * dt; local dx, dy, dz = tx - u.x, ty - u.y, tz - u.z; local k = dx * dx + dy * dy + dz * dz > 20 * 20 and 1 or 1 - exp(-dt * (far and 5 or 11)); u.x, u.y, u.z = u.x + dx * k, max(u.y + dy * k, W.height(u.x, u.z) + .25), u.z + dz * k
end
function T.step(dt)
  T.now = T.now + dt; S.t = S.t + dt; local me = S.player
  if not T.live then T.ask = (T.ask or 0) + dt; if T.ask > 1 then T.ask = 0; T.ready() end; return end        -- хозяин ещё грузит локацию и первое «готов» не принял: повторяем, пока не ответит
  for i = #S.jobs, 1, -1 do local j = S.jobs[i]; j.t = j.t - dt; if j.t <= 0 then table.remove(S.jobs, i); j.fn() end end
  for i = #S.units, 1, -1 do local u = S.units[i]
    if u.dead then if u.hero then u.respawn = (u.respawn or 0) - dt elseif S.t - u.died > 2.5 then if u.vis then S.unmodel(u.vis); u.vis = nil end; table.remove(S.units, i) end
    elseif u == me then
      for k, s in pairs(u.st) do s.t = s.t - dt; if s.t <= 0 then u.st[k] = nil end end; if u.acd > 0 then u.acd = u.acd - dt end; local rate = 1 / (1 - u.cdr); for _, a in pairs(u.ab) do if a.cd > 0 then a.cd = max(0, a.cd - dt * rate) end end
      local wet = u.y < -.15 and W.height(u.x, u.z) < -.6; if wet ~= (u.wet or false) then u.wet = wet; S.ev("water", u, wet) end
      if u.mo and u.mo.far then follow(u, dt) else M.lift(u, dt); S.move(u, dt); local q = 1 - exp(-dt * 13); local x, y, z = T.rx * q, T.ry * q, T.rz * q; local l, top = sqrt(x * x + y * y + z * z), (abs(T.rx) + abs(T.ry) + abs(T.rz) > 7 and 24 or 11) * dt; if l > top then local m = top / l; x, y, z = x * m, y * m, z * m end; T.rx, T.ry, T.rz = T.rx - x, T.ry - y, T.rz - z; T.ax, T.ay, T.az = T.ax + x, T.ay + y, T.az + z; u.x, u.y, u.z = u.x + x, u.y + y, u.z + z end
      T.hi = (T.hi + 1) % HIST; T.h[T.hi] = {T.now, u.x - T.ax, u.y - T.ay, u.z - T.az}
    elseif u.hero then follow(u, dt)
    elseif not S.struct(u) then follow(u, dt, true); if T.now - (u.seen or 0) > 4 then if u.vis then S.unmodel(u.vis); u.vis = nil end; S.ids[u.id] = nil; u.dead = true; table.remove(S.units, i) end end      -- о ней давно не слышно: исчезла
  end
  shots(dt); for _, r in ipairs(S.runes) do if r.on and r.node then r.node.rotation = V(0, S.t * 1.4, 0) end end
  T.out = T.out + dt; if T.out >= 1 / 30 then T.out = min(T.out - 1 / 30, 1 / 30); T.seq = (T.seq + 1) % 65536; T.sent[T.seq] = T.now; T.sent[(T.seq - 120) % 65536] = nil
    local c = P.pos or V(me.x, me.y, me.z); local function w(v) return floor(cl(v, -1.27, 1.27) * 100) end; local function d(v) return floor(cl(v, -1, 1) * 32767) + 32768 end
    T.quick(1, pack("<BI2BbbbI2I2I2I2", 73, T.seq, (me.boosting and 1 or 0) + (P.held and not me.dead and 2 or 0), w(me.wx), w(me.wy), w(me.wz), d(me.ax), d(me.ay), d(me.az), id(P.focus)) .. pos(c.x, c.y, c.z)) end
end
return T
