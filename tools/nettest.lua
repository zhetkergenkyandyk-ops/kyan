-- lua5.4 tools/nettest.lua <папка игры> <карта> <режим> <зерно> [пинг мс] [потери %] [гостей] [минут] [хозяин грузит, с] — сетевой бой без движка: хозяин и гости в отдельных мирах,
-- между ними выдуманная сеть с задержкой, разбросом и потерями. Меряет, насколько гость видит то же, что хозяин, и сколько это стоит по сети.
local dir, map, mode, seed, ping, loss, guests, mins = arg[1], arg[2], arg[3], tonumber(arg[4]), tonumber(arg[5] or 60) / 1000, tonumber(arg[6] or 2) / 100, tonumber(arg[7] or 2), tonumber(arg[8] or 3)
math.randomseed(seed); local rnd, sqrt, max, min, abs = math.random, math.sqrt, math.max, math.min, math.abs
local now, wire = 0, {}                                                                   -- письма в пути
local function size(v) if type(v) == "string" then return #v + 2 elseif type(v) == "number" then return 5 elseif type(v) == "table" then local n = 2; for k, q in pairs(v) do n = n + size(k) + size(q) end; return n end; return 1 end
local function copy(v) if type(v) ~= "table" then assert(type(v) ~= "function" and type(v) ~= "userdata", "по сети идёт " .. type(v)); return v end; assert(not getmetatable(v), "по сети идёт объект"); local r = {}; for k, q in pairs(v) do r[k] = copy(q) end; return r end
local worlds, traffic, biggest = {}, {}, 0
local function post(from, to, fn, k, a, sure)
  local n = (sure and size(k) + size(a) or #k) + 40; traffic[from] = (traffic[from] or 0) + n; if not sure then biggest = max(biggest, #k); if rnd() < loss then return end end
  local t = now + ping / 2 + rnd() * ping * .25 + (sure and rnd() < loss and ping * 1.3 or 0); local w = worlds[to]; if sure then t = max(t, (w.order[from] or 0)); w.order[from] = t end
  wire[#wire + 1] = {t = t, from = from, to = to, fn = fn, k = k, a = copy(a)}
end
local function world(id)
  local w = {id = id, key = {}, just = {}, order = {}, mouse = {x = 0, y = 0}}; local E = setmetatable({}, {__index = _G}); w.E = E; local vm = {}; vm.__index = vm
  function E.Vector3(x, y, z) return setmetatable({x = x, y = y, z = z}, vm) end; vm.__mul = function(a, b) return type(b) == "number" and E.Vector3(a.x * b, a.y * b, a.z * b) or a end; vm.__add = function(a, b) return E.Vector3(a.x + b.x, a.y + b.y, a.z + b.z) end
  E.Vector2 = function(x, y) return {x = x, y = y} end; E.Color = function(r, g, b, a) return {r = r, g = g, b = b, a = a or 1} end
  local nm = {__index = function(t, k) return function() end end}; E.Node = {new = function() return setmetatable({}, nm) end}; w.nm = nm; E.is_instance_valid = function() return true end; E.tween = function() end
  E.Input = {is_action_pressed = function(a) return w.key[a] or false end, is_action_just_pressed = function(a) local v = w.just[a]; w.just[a] = nil; return v or false end, get_mouse_motion = function() return w.mouse end, get_mouse_wheel = function() return 0 end, set_mouse_mode = function() end}
  local cache = {}; function E.require(p) p = p:gsub("res://", ""); if cache[p] == nil then cache[p] = assert(loadfile(dir .. "/" .. p, "t", E))() end; return cache[p] end
  w.S, w.M, w.P, w.W, w.T, w.F = E.require("scripts/sim.lua"), E.require("scripts/match.lua"), E.require("scripts/player.lua"), E.require("scripts/world.lua"), E.require("scripts/net.lua"), E.require("scripts/fx.lua")
  w.T.bind(function(to, k, a) post(id, to, "msg", k, a, true) end, function(to, s) post(id, to, "fast", s, nil, false) end, function() return ping * 1000 * 1.25 end)
  worlds[id] = w; return w
end
local function begin(w, roster, plan)                                                     -- то же, что делает main.lua, без картинки
  local on = {}; w.seen = {}; for _, n in ipairs({"kill", "tower", "boss", "over", "finish", "hit", "gold", "cast", "buy", "deny", "level", "start", "turn", "note", "name"}) do on[n] = function(a, b, c) w.seen[n] = (w.seen[n] or 0) + 1; if n == "turn" and a == w.me then w.P.yaw, w.P.pitch = math.atan(-b, -c), 0 elseif n == "deny" then w.why = w.why or {}; w.why[a] = (w.why[a] or 0) + 1 end end end
  local root = w.E.Node.new("Node3D"); w.M.start(root, {map = plan.map, mode = plan.mode, diff = plan.diff, roster = roster, on = on}); w.F.init(root, setmetatable({position = {x = 0, y = 0, z = 0}}, w.nm)); w.P.init(root, w.F.cam); w.P.pos = nil; w.me = w.S.player; w.P.face(w.me and w.S.bases[w.me.team].f or 0)
end
local H = world(1); H.T.open({name = "Хозяин", bird = "peregrine", team = 1}, {map = map, mode = mode, diff = 2}); local BIRD = {"golden_eagle", "raven", "hummingbird", "puffin", "scarlet_macaw", "pelican", "swift", "condor", "osprey"}
local function guest(id)
  local w = world(id); w.T.enter({name = "Гость " .. id, bird = BIRD[(id - 2) % #BIRD + 1], team = id % 2 + 1}); w.T.id = id
  w.T.cb.go = function(a) local r = a.roster; w.load = now + .4 + rnd() * .8; w.plan = a end; w.T.cb.stop = function() w.stopped = true end; H.T.joined(id, w.T.mine); return w
end
for i = 2, guests + 1 do guest(i) end
-- «человек»: летит к ближайшему врагу, бьёт, жмёт способности, тратит монеты
local function mind(w, dt)
  local S, P, me = w.S, w.P, w.me; w.key, w.just = {}, {}; if not me then return end
  local b, bs; for _, u in ipairs(S.units) do if S.can_hit(me, u) and (u.team ~= 0 or u.foe == me) then local d = S.dist(me, u) - (u.hero and 35 or 0) + (S.struct(u) and 30 or 0); if not bs or d < bs then b, bs = u, d end end end
  if b and P.pos then local c = P.pos; local dx, dy, dz = b.x - c.x, b.y + b.vy * .1 - c.y, b.z - c.z; local h = sqrt(dx * dx + dz * dz); local yaw = math.atan(-dx, -dz) + math.sin(now * 1.7 + w.id) * .04; local pit = math.atan(dy, h); local q = min(1, dt * 7); P.yaw = P.yaw + ((yaw - P.yaw + math.pi) % (2 * math.pi) - math.pi) * q; P.pitch = P.pitch + (pit - P.pitch) * q
    local hurt = me.hp < me.maxhp * .3; w.key.fwd = not hurt or true; if hurt then local bb = S.bases[me.team]; P.yaw = math.atan(-(bb.x - me.x), -(bb.z - me.z)) end; w.key.boost = (S.dist(me, b) > 30 or hurt) and me.stam > 30; w.key.attack = not hurt and S.dist(me, b) < 45
    if rnd() < dt * .8 and not hurt and S.dist(me, b) < 30 then w.just[rnd() < .5 and "ab1" or "ab2"] = true end end
  if rnd() < dt * .3 then w.just.buyall = true end; if rnd() < dt * .15 then w.just.seeds = true end
end
local st = {own = 0, ownn = 0, rem = 0, remn = 0, remt = 0, far = 0, farn = 0, jump = 0, jumps = 0, hp = 0, hpn = 0}; local started, late, gone; local T = mins * 60; local dt = 1 / 60; local trail = {}
local function pump() local L = wire; wire = {}; table.sort(L, function(a, b) return a.t < b.t end); for _, q in ipairs(L) do if q.t > now then wire[#wire + 1] = q elseif worlds[q.to] and worlds[q.from] then local w = worlds[q.to]; if q.fn == "msg" then w.T.msg(q.from, q.k, q.a) else w.T.fast(q.from, q.k) end end end end
local t0, over_at = os.clock(), nil; local hold, plan = tonumber(arg[9] or 0), nil
while now < T do
  now = now + dt; pump()
  if not plan and now > .5 then plan = H.T.launch(); for t, a in ipairs(plan) do for _, p in ipairs(a) do p.me = p.peer == 1 or nil end end end
  if plan and not started and now >= .5 + hold then started = now; begin(H, plan, H.T.room); H.T.begin() end     -- у медленного хозяина гости успевают загрузиться раньше него
  if started and H.M.phase ~= "end" then mind(H, dt); H.T.air = true; H.P.control(H.me, dt, nil); H.T.drive(dt); H.M.step(dt); H.T.air = false; H.T.cast(dt); H.S.draw(dt); H.P.camera(H.me, dt); local sn = {}; for _, h in ipairs(H.S.heroes) do sn[h.id] = {h.x, h.y, h.z, h.dead} end; trail[#trail + 1] = {t = now, s = sn} end
  for id, w in pairs(worlds) do if id ~= 1 then
    if w.load and now > w.load then w.load = nil; begin(w, w.plan.roster, w.plan); w.T.join_match(); w.T.ready() end
    if w.T.on and w.M.phase ~= "end" then local me = w.me; mind(w, dt); local ox, oy, oz = me.x, me.y, me.z; local was, held = me.dead, me.mo; w.P.control(me, dt, nil); w.T.step(dt); w.S.draw(dt); w.P.camera(me, dt)
      if w.T.live then
        local v = sqrt(me.vx ^ 2 + me.vy ^ 2 + me.vz ^ 2); local mv = sqrt((me.x - ox) ^ 2 + (me.y - oy) ^ 2 + (me.z - oz) ^ 2); local j = mv - v * dt; if not me.dead and not was then st.fr = (st.fr or 0) + 1; if j > .35 then local w2 = (me.mo or held) and ((me.mo or held).far and "far" or (me.mo or held).name or "mo") or "free"; st.why = st.why or {}; st.why[w2] = (st.why[w2] or 0) + 1; st.jumps = st.jumps + 1; st.jump = max(st.jump, j) end end
        for _, h in ipairs(H.S.heroes) do local g = w.S.ids[h.id]; if g and not h.dead and not g.dead then local d = w.S.dist(h, g); if g == me then st.own = st.own + d; st.ownn = st.ownn + 1 else st.rem = st.rem + d; st.remn = st.remn + 1; if d > 4 then st.remt = st.remt + 1 end end; st.hp = st.hp + abs(h.hp - g.hp) / h.maxhp; st.hpn = st.hpn + 1 end end
        for _, u in ipairs(H.S.units) do if u.kind == "creep" and not u.dead and S_near ~= false then local g = w.S.ids[u.id]; if g and not g.dead then st.far = st.far + w.S.dist(u, g); st.farn = st.farn + 1 end end end
      end end end end
  if not late and now > T * .45 and guests < 9 then late = true; guest(guests + 2) end                              -- опоздавший занимает место бота
  if not gone and now > T * .7 and worlds[2] then gone = true; worlds[2] = nil; H.T.left(2) end            -- а этот ушёл
end
-- сверка в конце: бой замирает, последние письма доходят
H.T.slow(); H.T.board(); H.T.acc = .05; local lost = loss; loss = 0; H.T.cast(0); for _ = 1, 90 do now = now + dt; pump() end
local bad = 0; local function check(ok, what) if not ok then bad = bad + 1; print("  НЕТ  " .. what) end end
for id, w in pairs(worlds) do if id ~= 1 then
  check(w.T.live, "гость " .. id .. " в бою"); if w.T.live then
    for t = 1, H.S.NT do check(w.M.points(t) == H.M.points(t) or ping > .2, "очки стаи " .. t .. " у гостя " .. id .. ": " .. w.M.points(t) .. " / " .. H.M.points(t)) end
    local a, b, miss = 0, 0, 0; for _, u in ipairs(H.S.units) do if not u.dead and u.kind ~= "decoy" then a = a + 1; local g = w.S.ids[u.id]; if not g or g.dead then miss = miss + 1 end end end; for _, u in ipairs(w.S.units) do if not u.dead then b = b + 1 end end; check(miss <= 3 and abs(a - b) <= 6, string.format("птиц у хозяина %d, у гостя %d: %d, нет %d", a, id, b, miss))
    for _, h in ipairs(H.S.heroes) do local g = w.S.ids[h.id]; check(g and g.def.id == h.def.id and abs(g.lvl - h.lvl) <= 1 and abs(g.maxhp - h.maxhp) < h.maxhp * .15, "птица " .. h.id .. " у гостя " .. id) end
    check((w.seen.kill or 0) > 0 or (H.seen.kill or 0) == 0 or id == guests + 2, "вести о победах"); check(w.me.peer == id and H.S.ids[w.me.id].peer == id, "своя птица гостя " .. id) end
  local d = ""; for k, v in pairs(w.why or {}) do d = d .. k .. " " .. v .. "  " end
  print(string.format("  гость %d %-14s ур %d, поймал %d, пал %d, ударов дошло %d, способностей %d, покупок %d; поправка своей птицы в среднем %.2f м, наибольшая %.1f%s", id, w.me and w.me.def.id or "?", w.me and w.me.lvl or 0, w.me and w.me.kills or 0, w.me and w.me.deaths or 0, w.seen and w.seen.hit or 0, w.seen and w.seen.cast or 0, w.seen and w.seen.buy or 0, w.T.fix and w.T.fix.sum / max(1, w.T.fix.n) or 0, w.T.fix and w.T.fix.top or 0, d ~= "" and "; отказы: " .. d or "")) end end
local sec = now - started; if os.getenv("WHY") then for k, v in pairs(st.why or {}) do print("  рывки:", k, v, "из", st.fr) end end; print(string.format("%s %s пинг %d мс, потери %d%%, гостей %d: чужие птицы мимо на %.2f м (дальше 4 м — %.1f%%), своя на %.2f м, стайные на %.2f м, здоровье ±%.1f%%, рывков своей птицы %d (до %.1f м); хозяин шлёт %.1f КБ/с, гость %.1f КБ/с, пакет до %d Б; расчёт %.0f с; ошибок %d", map, mode, ping * 1000, lost * 100, guests, st.rem / max(1, st.remn), st.remt / max(1, st.remn) * 100, st.own / max(1, st.ownn), st.far / max(1, st.farn), st.hp / max(1, st.hpn) * 100, st.jumps, st.jump, traffic[1] / sec / 1024, (traffic[3] or traffic[2] or 0) / sec / 1024, biggest, os.clock() - t0, bad))
os.exit(bad == 0 and 0 or 1)
