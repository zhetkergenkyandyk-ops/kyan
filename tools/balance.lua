-- lua5.4 tools/balance.lua <папка игры> <карта> <зерно> <сколько матчей> [подробно]  (MODE=war|big|pairs|siege|ffa) — бои ботов без движка: ошибки, длительность, баланс птиц.
local dir, map, seed, count, verbose = arg[1], arg[2], tonumber(arg[3]), tonumber(arg[4]), arg[5]
local vm = {}; vm.__index = vm
vm.__mul = function(a, b) return a end; vm.__add = function(a, b) return a end
function Vector3(x, y, z) return setmetatable({x = x, y = y, z = z}, vm) end
Color = function(r, g, b, a) return {r = r, g = g, b = b, a = a or 1} end
local nm = {}; nm.__index = function(t, k) return function() end end
Node = {new = function(t) return setmetatable({}, nm) end}
function is_instance_valid() return true end
function tween() end
local cache = {}; local raw = require
function require(p) p = p:gsub("res://", ""); if cache[p] == nil then cache[p] = assert(loadfile(dir .. "/" .. p))() end; return cache[p] end
math.randomseed(seed)
local S, M = require("res://scripts/sim.lua"), require("res://scripts/match.lua"); local A = require("res://scripts/abilities.lua")
local st = {}; local function rec(id) st[id] = st[id] or {g = 0, w = 0, k = 0, d = 0, a = 0, hd = 0, q = 0, e = 0}; return st[id] end
local sum = 0
for m = 1, count do
  local tw, casts, fails = {0, 0}, 0, {}
  M.start(Node.new("Node3D"), {map = map, mode = os.getenv("MODE"), fast = true, auto = true, diff = 2, on = {cast = function(u, s) rec(u.def.id)[s] = rec(u.def.id)[s] + 1; casts = casts + 1 end, tower = function(u) tw[3 - u.team] = tw[3 - u.team] + 1; if verbose then print(string.format("  %5.0f с: пала %s команды %d (линия %d)", S.t, u.name, u.team, u.lane)) end end, boss = function(u, t) if verbose then print(string.format("  %5.0f с: аргентавис → %d", S.t, t)) end end}})
  local t0 = os.clock(); local peak = 0
  while M.phase ~= "end" and S.t < 2400 do M.step(1 / 30); if #S.units > peak then peak = #S.units end
    for _, u in ipairs(S.units) do if u.x ~= u.x or u.y ~= u.y then error("NaN у " .. tostring(u.name) .. " " .. (u.def and u.def.id or u.kind)) end end end
  sum = sum + S.t; local lv = 0; for _, h in ipairs(S.heroes) do lv = lv + h.lvl; local r = rec(h.def.id); r.g = r.g + 1; r.w = r.w + (S.over == h.team and 1 or 0); r.k = r.k + h.kills; r.d = r.d + h.deaths; r.a = r.a + h.assists; r.hd = r.hd + h.herodmg end
  print(string.format("%s #%d: победа %s за %d:%02d, счёт %d:%d, вышки %d:%d, ур. %.1f, способностей %d, предел птиц %d, расчёт %.1f с", map, m, tostring(S.over), math.floor(S.t) // 60, math.floor(S.t) % 60, S.score[1], S.score[2], tw[1], tw[2], lv / 10, casts, peak, os.clock() - t0))
  if verbose then for _, h in ipairs(S.heroes) do print(string.format("    %d %-14s ур%-2d %2d/%2d/%2d стая %3d зёрен %5d урон %6d", h.team, h.def.id, h.lvl, h.kills, h.deaths, h.assists, h.cs, math.floor(h.earned), math.floor(h.herodmg))) end end
end
local L = {}; for id, r in pairs(st) do L[#L + 1] = id end; table.sort(L)
for _, id in ipairs(L) do local r = st[id]; print(string.format("B %s %d %d %d %d %d %d %d %d", id, r.g, r.w, r.k, r.d, r.a, math.floor(r.hd), r.q, r.e)) end
