-- lua5.4 tools/human.lua <папка игры> <карта> <птица> <зерно> [сложность] [минут] [отказы] [режим] — бой, где за игрока «человек»:
-- реагирует с задержкой, мышь дрожит, видит только то, что на экране и не за горой. Считает, играбелен ли бой.
local dir, map, bird, seed, diff, mins = arg[1], arg[2], arg[3], tonumber(arg[4]), tonumber(arg[5] or 2), tonumber(arg[6] or 8)
local vm = {}; vm.__index = vm
vm.__mul = function(a, b) return type(b) == "number" and Vector3(a.x * b, a.y * b, a.z * b) or a end
vm.__add = function(a, b) return Vector3(a.x + b.x, a.y + b.y, a.z + b.z) end
function Vector3(x, y, z) return setmetatable({x = x, y = y, z = z}, vm) end
function Vector2(x, y) return {x = x, y = y} end
Color = function(r, g, b, a) return {r = r, g = g, b = b, a = a or 1} end
local nm = {}; nm.__index = function(t, k) return function() end end
Node = {new = function() return setmetatable({}, nm) end}
function is_instance_valid() return true end
function tween() end
local cache = {}
function require(p) p = p:gsub("res://", ""); if cache[p] == nil then cache[p] = assert(loadfile(dir .. "/" .. p))() end; return cache[p] end
math.randomseed(seed)
local key, just, mouse = {}, {}, {x = 0, y = 0}
Input = {is_action_pressed = function(a) return key[a] or false end, is_action_just_pressed = function(a) local v = just[a]; just[a] = nil; return v or false end, get_mouse_motion = function() return mouse end, get_mouse_wheel = function() return 0 end, set_mouse_mode = function() end}
local S, M, W, P = require("scripts/sim.lua"), require("scripts/match.lua"), require("scripts/world.lua"), require("scripts/player.lua")
local sin, cos, atan, asin, sqrt, abs, max, min, pi, rnd = math.sin, math.cos, math.atan, math.asin, math.sqrt, math.abs, math.max, math.min, math.pi, math.random
local n = {hits = 0, dmg = 0, cast = 0, casthit = 0, taken = 0, near = 0, seen = 0, air = 0, swings = 0, focus = 0, foct = 0, deny = {}}
local me
local on = {
  hit = function(u, src, d, o) local h = src and (src.owner or src); if h == me then if o.basic then n.hits = n.hits + 1 end; n.dmg = n.dmg + d; if u.hero then n.hero = (n.hero or 0) + d end elseif u == me then n.taken = n.taken + d; if src and src.hero then n.th = (n.th or 0) + d end end end,
  cast = function(u) if u == me then n.cast = n.cast + 1 end end, deny = function(w) n.deny[w] = (n.deny[w] or 0) + 1 end,
  turn = function(u, x, y, z) if u == me then P.yaw, P.pitch = atan(-x, -z), asin(max(-1, min(1, y))) end end}
me = M.start(Node.new("Node3D"), {map = map, bird = bird, team = 1, mode = arg[8] or "war", diff = diff, fast = true, on = on})
P.init(Node.new("Node3D"), setmetatable({}, nm)); P.sens = 1; P.pos = nil; if P.face then P.face(0, -.05) end
local raw = S.attack; S.attack = function(u, e) local ok = raw(u, e); if u == me and ok then n.swings = n.swings + 1; if not e then n.air = n.air + 1 end end; return ok end
-- «глаза»: цель на экране, ближе 90 м и не закрыта рельефом
local function onscreen(t) local c = P.pos; if not c then return false end; local x, y, z = t.x - c.x, t.y - c.y, t.z - c.z; local d = sqrt(x * x + y * y + z * z); local fx, fy, fz = -sin(P.yaw) * cos(P.pitch), sin(P.pitch), -cos(P.yaw) * cos(P.pitch)
  return (x * fx + y * fy + z * fz) / d > .62 and d < 90 and not t.st.invis and not t.st.hidden and W.clear(c.x, c.y, c.z, t.x, t.y, t.z), d end
local tgt, seen_at, hist, think, nx, ny = nil, 0, {}, 0, 0, 0
local dt = 1 / 60; local T = mins * 60
while S.t < T and M.phase ~= "end" do
  local t = S.t; just = {}; key = {fwd = false}
  think = think - dt
  if think <= 0 then think = .2; local b, bs
    for _, u in ipairs(S.units) do if not u.dead and u.team ~= 1 and not u.locked and (u.team ~= 0 or u.foe == me) then local v, d = onscreen(u); if v then local s = d - (u.hero and 25 or 0) - (u == tgt and 12 or 0) + (S.struct(u) and 40 or 0); if not bs or s < bs then b, bs = u, s end end end end
    if b ~= tgt then tgt = b; seen_at = t; hist = {} end
    nx, ny = (rnd() - .5) * .16, (rnd() - .5) * .12                                      -- рука ошибается на несколько градусов
    if me.gold >= S.price(me, "all") and me.ups < S.UP.MAX * #S.UP then just.buyall = true end
  end
  if not me.dead then
    local low = me.hp < me.maxhp * .28; if low then me.hide = true elseif me.hp > me.maxhp * .8 then me.hide = nil end
    local gx, gy, gz
    if me.hide then local b = S.bases[1]; gx, gy, gz = b.x, b.y + 12, b.z; key.boost = true
    elseif tgt and not tgt.dead then hist[#hist + 1] = {t, tgt.x, tgt.y, tgt.z}; while hist[2] and hist[2][1] < t - .22 do table.remove(hist, 1) end; if t - seen_at > .25 then gx, gy, gz = hist[1][2], hist[1][3], hist[1][4] end end
    if not gx then local L = W.map.lanes[1]; local f; for _, c in ipairs(S.units) do if c.kind == "creep" and c.team == 1 and c.lane == 1 and not c.dead and (not f or c.wp > f.wp) then f = c end end
      if f then gx, gy, gz = f.x, f.y + 3, f.z + 4 else if S.NT > 2 then gx, gy, gz = sin(t * .05) * 90, 0, cos(t * .05) * 90; gy = W.floor(gx, gz) + 20 else local p = L[4]; gx, gy, gz = p[1], p[2] + 4, p[3] end end end
    local c = P.pos or me; local dx, dy, dz = gx - c.x, gy - c.y, gz - c.z; local d = max(.1, sqrt(dx * dx + dy * dy + dz * dz)); local wy, wp = atan(-dx, -dz) + nx, asin(max(-1, min(1, dy / d))) + ny
    local ey = (wy - P.yaw + pi) % (2 * pi) - pi; local ep = wp - P.pitch; local k = .0021 * (P.fov / 74); local mx = 5.5 * dt                -- мышь: не быстрее 5,5 рад/с и с запаздыванием
    mouse = {x = -max(-mx, min(mx, ey * .16)) / k, y = -max(-mx, min(mx, ep * .16)) / k}
    local live = tgt and not tgt.dead and not me.hide; local dd = live and S.dist(me, tgt) or 99
    key.fwd = not live or dd > 5; key.right = live and dd < 12 and sin(t * 1.1) > .2; key.left = live and dd < 12 and sin(t * 1.1) < -.2; key.boost = key.boost or (live and dd > 22)
    local z = floor; if me.y < W.floor(me.x, me.z) + 3 then key.up = true end
    if live and dd < 34 and t - seen_at > .25 then key.attack = true; n.near = n.near + dt end
    if live and dd < 24 and (t * 1.3) % 1 < dt * 1.3 then just[rnd() < .5 and "ab1" or "ab2"] = true end
  end
  P.control(me, dt, nil); M.step(dt); P.camera(me, dt)
  local f = 0; for _, h in ipairs(S.heroes) do if h.team ~= 1 and not h.dead and h.mode == "fight" and h.focus == me then f = f + 1 end end; n.focus = n.focus + f * dt; if f > 0 then n.foct = n.foct + dt end
end
print(string.format("%-7s %-13s ур%-2d  поймал %2d, пал %2d, помощь %2d | ударов %3d, попало %3.0f%%, в пустоту %2.0f%% | урон птицам %5.0f, получено от птиц %5.0f | способностей %2d | за игроком охотятся %.2f бота | бой %3.0f с | счёт %d:%d",
  map, bird, me.lvl, me.kills, me.deaths, me.assists, n.swings, n.hits / max(1, n.swings) * 100, n.air / max(1, n.swings) * 100, n.hero or 0, n.th or 0, n.cast, n.foct > 0 and n.focus / n.foct or 0, n.near, M.points(1), M.points(2)))
if arg[7] then for k, v in pairs(n.deny) do print("   отказ:", k, v) end end
