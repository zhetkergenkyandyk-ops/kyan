-- сохранение: монеты, день, покупки, рецепты, настройки
local S = {coins = 30, stars = 0, ver = 0, wear_head = "", wear_face = "", wear_neck = "", day = 1, level = 1, hat = "", sound = 1, music = 1, gfx = 1, seed = 0, made = 0, total = 0, floors = 1, tables_2 = 0, tables_3 = 0, tables_4 = 0, tables_5 = 0, tables_6 = 0, tables_7 = 0, auto = 1, dtimer = 0, tut = 0}
local function parse(t)
  for k, v in string.gmatch(t or "", "([%w_]+)=([^\n]*)") do S[k] = tonumber(v) or v end
end
local M = {data = S}
function M.load() parse(load_text("save")) end
function M.store()
  local keys, o = {}, {}
  for k in pairs(S) do keys[#keys + 1] = k end
  table.sort(keys)
  for _, k in ipairs(keys) do o[#o + 1] = k .. "=" .. tostring(S[k]) end
  save_text("save", table.concat(o, "\n") .. "\n")
end
return M
