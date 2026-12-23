-- Общее состояние игры (один экземпляр на всю игру: require кэширует модуль)
local J = require("res://scripts/json.lua")
local CAT = require("res://scripts/catalog.lua")
local MODS = require("res://scripts/mods.lua")
MODS.apply(CAT)
local S = {}
S.mods = MODS
S.cat = CAT
S.version = 1
S.data = {
  money = 25000, owned = {komar = true}, car = "komar", colors = {}, upgrades = {},
  name = "Гонщик", wins = 0, races = 0, best = {},
  settings = {quality = 2, render_scale = 1.0, dynamic_res = false, auto_perf = true, motion_blur = false, fullscreen = false, vsync = true, volume = 0, music = -10, camera = 1, laps = 3, bots = 5, difficulty = 2, track = "gp", port = 47800, last_ip = ""},
}
-- режим следующей гонки: single / net
S.race = {mode = "single", track = "gp", laps = 3, bots = 5, difficulty = 2}
do local rt = Save.read("race_test"); if rt then local tr, w = rt:match("(%a+)%s+(%a+)"); if tr then S.race.track = tr; S.race.weather = w end; local nb = rt:match("%a+%s+%a+%s+(%d+)"); if nb then S.race.bots = tonumber(nb) end end end   -- для проверки при сборке
do local ct = Save.read("career_test"); if ct then   -- проверка карьерного заезда при сборке
  local CR = require("res://scripts/career.lua"); local id, lp, easy = ct:match("(%S+)%s*(%d*)%s*(%a*)"); local e, ch = CR.find(id)
  if e then S.race = {mode = "career", event = e.id, track = e.track, laps = tonumber(lp) or e.laps, opponents = CR.opponents(S, e, ch), bots = e.bots, difficulty = 2, weather = e.weather or "clear"}
    if easy == "easy" then S.race.player_first = true; for _, o in ipairs(S.race.opponents) do o.skill = o.skill * 0.6 end end end
end end
S.net = nil   -- состояние сетевой сессии (global.lua)
S.last_result = nil

local function merge(dst, src) for k, v in pairs(src) do if type(v) == "table" and type(dst[k]) == "table" then merge(dst[k], v) else dst[k] = v end end end

function S.load()
  local txt = Save.read("quanta_racing.json")
  if txt then local t = J.decode(txt); if type(t) == "table" then merge(S.data, t) end end
  S.data.owned.komar = true
  S.data.modmoney = S.data.modmoney or {}
  for name, sum in pairs(MODS.money) do if not S.data.modmoney[name] then S.data.modmoney[name] = true; S.data.money = (S.data.money or 0) + sum; S.save() end end
  -- обновление настроек со старых версий: авто-разрешение «мылило» картинку — выключено, качество не выше «Высокого»
  if (S.data.cfgver or 1) < 2 then local st = S.data.settings; st.dynamic_res = false; st.motion_blur = false; st.quality = math.min(st.quality or 2, 2); st.render_scale = math.max(st.render_scale or 1, 1); S.data.cfgver = 2 end
  if S.data.cfgver < 3 then local st = S.data.settings; st.auto_perf = true; st.dynamic_res = false; S.data.cfgver = 3 end   -- авто-разрешение заменено автоподстройкой (perf.lua)
  local CAT = require("res://scripts/catalog.lua")
  -- машины, убранные из автосалона (старые концепты), — деньги за них возвращаются
  for id, price in pairs({aero = 35000, vortex = 95000, classic = 120000}) do
    if S.data.owned[id] then S.data.owned[id] = nil; S.data.money = (S.data.money or 0) + price end
  end
  if not S.data.owned[S.data.car] or not CAT.car_by_id[S.data.car] then S.data.car = "komar" end
  S.apply_settings()
end
function S.save() Save.write("quanta_racing.json", J.encode(S.data)) end

-- деревья вдали: проще на слабых, подробнее на мощных
function S.lod_scale() local q = S.data.settings.quality; return q <= 1 and 0.65 or (q >= 3 and 1.2 or 0.85) end
function S.apply_settings()
  local st = S.data.settings
  Engine.lod_scale = S.lod_scale()
  Engine.quality = st.quality; Engine.render_scale = st.render_scale; Engine.vsync = st.vsync; Engine.dynamic_res = st.dynamic_res == true
  if Engine.fullscreen ~= st.fullscreen then Engine.fullscreen = st.fullscreen end
end

function S.car_info(id) return CAT.car_by_id[id or S.data.car] end
-- сцена машины (машины из модов могут брать модель у другой)
function S.car_scene(id) local c = CAT.car_by_id[id]; return "res://cars/" .. (c and c.model or id) .. "/car.tscn" end
function S.track_info(id) return CAT.track_by_id[id] end
function S.upgrades(id) local u = S.data.upgrades[id]; if not u then u = {engine = 0, tires = 0, weight = 0}; S.data.upgrades[id] = u end return u end
function S.color(id)
  local c = S.data.colors[id]; local info = S.car_info(id)
  if c then return c end return info.color
end

-- характеристики с учётом улучшений
function S.stats(id)
  local c = S.car_info(id); local u = S.upgrades(id)
  return {hp = c.hp * (1 + 0.08 * u.engine), grip = c.grip * (1 + 0.05 * u.tires), mass = c.mass * (1 - 0.04 * (u.weight or 0)), down = c.down,
          vmax = c.vmax * (1 + 0.025 * u.engine), drive = c.drive}
end
S.UPGRADE_PRICE = {engine = {6000, 14000, 30000}, tires = {4000, 9000, 20000}, weight = {5000, 12000, 26000}}

function S.fmt_money(v)
  local s = tostring(math.floor(v)); local out = s:reverse():gsub("(%d%d%d)", "%1 "):reverse()
  return (out:gsub("^ ", "")) .. " CR"
end
function S.fmt_time(t)
  if not t or t <= 0 then return "--:--.---" end
  local m = math.floor(t / 60); local s = t - m * 60
  return string.format("%d:%06.3f", m, s)
end
function S.place_reward(place, n, track_len, laps)
  local base = ({12000, 7000, 4500, 3000, 2200, 1800, 1500, 1200})[place] or 1000
  local k = (track_len / 5000) * (laps / 3) * (0.6 + 0.4 * math.min(n, 8) / 8)
  return math.floor(base * math.max(k, 0.4) / 50 + 0.5) * 50
end

return S
