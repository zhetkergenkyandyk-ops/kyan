-- Общее состояние игры (один экземпляр на всю игру: require кэширует модуль)
local J = require("res://scripts/json.lua")
local CAT = require("res://scripts/catalog.lua")
local S = {}
S.cat = CAT
S.version = 1
S.data = {
  money = 25000, owned = {komar = true}, car = "komar", colors = {}, upgrades = {},
  name = "Гонщик", wins = 0, races = 0, best = {},
  settings = {quality = 3, render_scale = 1.0, fullscreen = false, vsync = true, volume = 0, music = -10, camera = 1, laps = 3, bots = 5, difficulty = 2, track = "gp", port = 47800, last_ip = ""},
}
-- режим следующей гонки: single / net
S.race = {mode = "single", track = "gp", laps = 3, bots = 5, difficulty = 2}
do local rt = Save.read("race_test"); if rt then local tr, w = rt:match("(%a+)%s+(%a+)"); if tr then S.race.track = tr; S.race.weather = w end end end   -- для проверки при сборке
S.net = nil   -- состояние сетевой сессии (global.lua)
S.last_result = nil

local function merge(dst, src) for k, v in pairs(src) do if type(v) == "table" and type(dst[k]) == "table" then merge(dst[k], v) else dst[k] = v end end end

function S.load()
  local txt = Save.read("quanta_racing.json")
  if txt then local t = J.decode(txt); if type(t) == "table" then merge(S.data, t) end end
  S.data.owned.komar = true
  local CAT = require("res://scripts/catalog.lua")
  if not S.data.owned[S.data.car] or not CAT.car_by_id[S.data.car] then S.data.car = "komar" end
  S.apply_settings()
end
function S.save() Save.write("quanta_racing.json", J.encode(S.data)) end

function S.apply_settings()
  local st = S.data.settings
  Engine.quality = st.quality; Engine.render_scale = st.render_scale; Engine.vsync = st.vsync; Engine.dynamic_res = st.dynamic_res ~= false
  if Engine.fullscreen ~= st.fullscreen then Engine.fullscreen = st.fullscreen end
end

function S.car_info(id) return CAT.car_by_id[id or S.data.car] end
function S.track_info(id) return CAT.track_by_id[id] end
function S.upgrades(id) local u = S.data.upgrades[id]; if not u then u = {engine = 0, tires = 0, nitro = 0}; S.data.upgrades[id] = u end return u end
function S.color(id)
  local c = S.data.colors[id]; local info = S.car_info(id)
  if c then return c end return info.color
end

-- характеристики с учётом улучшений
function S.stats(id)
  local c = S.car_info(id); local u = S.upgrades(id)
  return {hp = c.hp * (1 + 0.08 * u.engine), grip = c.grip * (1 + 0.05 * u.tires), nitro = 1 + 0.35 * u.nitro, mass = c.mass, down = c.down,
          vmax = c.vmax * (1 + 0.025 * u.engine), drive = c.drive}
end
S.UPGRADE_PRICE = {engine = {6000, 14000, 30000}, tires = {4000, 9000, 20000}, nitro = {5000, 11000, 24000}}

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
