-- Моды: каждая папка mods/<имя> рядом с игрой. Любой файл из неё заменяет файл игры с тем же путём (это делает движок),
-- а mod.lua (необязателен) возвращает таблицу: изменить машины и трассы, добавить свои машины, выдать деньги.
local M = {}
M.list, M.errors, M.money = {}, {}, {}

local CAR_DEFAULTS = {name = "Моя машина", price = 0, desc = "Машина из мода."}

local function patch(dst, src)
  for k, v in pairs(src) do
    if k ~= "id" and k ~= "base" and k ~= "index" and (dst[k] == nil or type(dst[k]) == type(v)) then dst[k] = v end
  end
end

local function car_add(CAT, def)
  if type(def.id) ~= "string" or not def.id:match("^[%w_%-]+$") or CAT.car_by_id[def.id] then return end
  local base = CAT.car_by_id[def.base or "komar"] or CAT.cars[1]
  local c = {}
  for k, v in pairs(base) do c[k] = v end
  for k, v in pairs(CAR_DEFAULTS) do c[k] = v end
  patch(c, def)
  c.id = def.id
  c.model = def.model or base.model or base.id   -- чья модель: папка cars/<model> (своя — из мода, или базовой машины)
  CAT.cars[#CAT.cars + 1] = c; c.index = #CAT.cars; CAT.car_by_id[c.id] = c
end

local function apply_one(CAT, name, t)
  for id, ch in pairs(t.cars or {}) do local c = CAT.car_by_id[id]; if c and type(ch) == "table" then patch(c, ch) end end
  for _, def in ipairs(t.new_cars or {}) do car_add(CAT, def) end
  for id, ch in pairs(t.tracks or {}) do local tr = CAT.track_by_id[id]; if tr and type(ch) == "table" then patch(tr, ch) end end
  if type(t.money) == "number" then M.money[name] = t.money end
end

function M.apply(CAT)
  for _, name in ipairs(Engine.mods or {}) do
    M.list[#M.list + 1] = name
    local path = "res://mods/" .. name .. "/mod.lua"
    local ok, t = pcall(require, path)
    if ok and type(t) == "table" then
      local ok2, err = pcall(apply_one, CAT, name, t)
      if not ok2 then M.errors[#M.errors + 1] = name .. ": " .. tostring(err); print("мод " .. name .. ": " .. tostring(err)) end
    elseif not ok and not tostring(t):find("нет файла") then
      M.errors[#M.errors + 1] = name .. ": " .. tostring(t); print("мод " .. name .. ": " .. tostring(t))
    end
  end
end

return M
