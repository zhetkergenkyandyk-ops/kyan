-- деньги и звёзды
local D = require("scripts/data")
local S = require("scripts/save").data
local E = D.ECON
local M = {}

local function own(id) return S["own_" .. id] == 1 end

-- уют: каждое украшение добавляет немного к чаевым и к ценам за столиками
function M.cozy()
  local n = 0
  for _, d in ipairs(D.DECOR) do if own("d_" .. d.id) then n = n + 1 end end
  return 1 + E.cozy * n
end

-- цена напитка у стойки. news — множитель спроса, o = {level, secret, asked, pat}
function M.drink(cost, stars, news, o)
  local p = (cost + E.drink) * E.stars[stars] * math.min(news, E.cap) * D.LEVELS[o.level].bonus
  if own("machine") then p = p * E.machine end
  if o.secret then p = p * E.secret end
  if o.asked and stars == 3 then p = p * E.asked end
  local tip = stars >= 2 and floor(o.pat * E.tip * (own("radio") and E.radio or 1) * M.cozy() + .5) or 0
  return floor(p + .5), tip
end

function M.news(tags, news)
  local m = 1
  for _, n in ipairs(news or {}) do if tags[n.tag] then m = m * (n.up and E.up or E.down) end end
  return m
end

-- что появилось в продаже, пока звёзд стало больше (для подсказки в итогах дня)
function M.unlocked_between(a, b)
  local l = {}
  local function add(name, stars, have) if not have and stars > a and stars <= b then l[#l + 1] = name end end
  for _, x in ipairs(D.SHOP) do add(x.name, x.stars, own(x.id)) end
  for _, g in ipairs(D.ING) do if g.stars then add("товар «" .. g.name .. "»", g.stars, false) end end
  for f = 2, D.TOP do add(D.FLOORS[f].title, D.FLOORS[f].stars, (S.floors or 1) >= f) end
  if (S.floors or 1) >= 2 then for _, x in ipairs(D.BARISTAS) do add("Бариста " .. x.name, x.stars, S["barista_" .. x.id] == 1) end end
  for _, x in ipairs(D.ACC) do add(x.name, x.stars, own("a_" .. x.id)) end
  for _, x in ipairs(D.DECOR) do add(x.name, x.stars, own("d_" .. x.id)) end
  for _, x in ipairs(D.HDECOR) do if (S.floors or 1) >= x.f then add(x.name, x.stars, own("h_" .. x.id)) end end
  return l
end

-- старое сохранение: звёзды считаем по сделанным напиткам
function M.upgrade_save()
  if S.ver >= 2 then return end
  if S.made > 0 and S.stars == 0 then S.stars = S.made * 2 end
  S.ver = 2
end
return M
