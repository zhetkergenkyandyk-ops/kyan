-- склад: сколько чего на полках, заказы и поставки
local D = require("scripts/data")
local S = require("scripts/save").data
local K = {timer = 0}
local PACK = 5

local function own(id) return S["own_" .. id] == 1 end
function K.cap() return own("pantry") and 40 or 20 end
function K.have(id) return S["st_" .. id] or 0 end
function K.coming(id) return S["pn_" .. id] or 0 end
function K.open(g) return not g.need or own(g.need) end
function K.add(id, n) S["st_" .. id] = math.min(K.cap(), K.have(id) + n) end
function K.take(id) S["st_" .. id] = math.max(0, K.have(id) - 1) end

-- новая игра (или старое сохранение): полки заполнены
function K.init()
  if S.st_init == 1 then return end
  for _, g in ipairs(D.ING) do S["st_" .. g.id] = K.open(g) and (g.need and 6 or 8) or 0 end
  S.st_init = 1
end
-- купили новое оборудование: к нему кладут запас
function K.gift(need) for _, g in ipairs(D.ING) do if g.need == need then K.add(g.id, 6) end end end
-- каждое утро молочник бесплатно доливает самое простое: без запасов игра не встанет
function K.morning() for _, g in ipairs(D.ING) do if not g.need and K.have(g.id) < 2 then K.add(g.id, 2 - K.have(g.id)) end end end

-- то, что сегодня все скупают, в полтора раза дороже и у поставщика
function K.hot(id, news)
  for _, n in ipairs(news or {}) do if n.up then for _, k in ipairs(D.BY[id].tags) do if k == n.tag then return true end end end end
  return false
end
function K.room(id) return K.cap() - K.have(id) - K.coming(id) end
function K.price(id, news, n) return floor(D.BY[id].cost * (K.hot(id, news) and 1.5 or 1) * (n or math.min(PACK, math.max(1, K.room(id)))) + .5) end

-- instant: вне рабочего дня поставка уже ждёт на пороге
function K.order(id, news, instant)
  local n = math.min(PACK, K.room(id))
  if n <= 0 then return false, "full" end
  local cost = K.price(id, news, n)
  if S.coins < cost then return false, "money" end
  S.coins = S.coins - cost
  if instant then K.add(id, n)
  else
    if K.total() == 0 then K.timer = own("courier") and 6 or 20 end
    S["pn_" .. id] = K.coming(id) + n
  end
  return true, cost
end
function K.total() local n = 0; for _, g in ipairs(D.ING) do n = n + K.coming(g.id) end; return n end
function K.arrive()
  local n = 0
  for _, g in ipairs(D.ING) do local k = K.coming(g.id); if k > 0 then K.add(g.id, k); S["pn_" .. g.id] = 0; n = n + k end end
  K.timer = 0; return n
end
-- возвращает число доставленных штук, когда курьер приехал
function K.update(dt)
  if K.total() == 0 then return 0 end
  K.timer = K.timer - dt
  if K.timer > 0 then return 0 end
  return K.arrive()
end
-- кот-завхоз: всё, чего осталось меньше четырёх, дозаказывает сам
function K.auto(news)
  if not own("manager") or S.auto == 0 then return end
  for _, g in ipairs(D.ING) do if K.open(g) and K.have(g.id) + K.coming(g.id) < 4 and S.coins >= K.price(g.id, news) + 20 then K.order(g.id, news, false) end end
end
-- ни продуктов, ни денег: соседи выручат, чтобы игра не встала
function K.rescue()
  if K.total() > 0 then return false end
  for _, g in ipairs(D.ING) do if K.have(g.id) > 0 or (K.open(g) and S.coins >= K.price(g.id)) then return false end end
  K.morning(); return true
end
function K.low() for _, g in ipairs(D.ING) do if K.open(g) and K.have(g.id) + K.coming(g.id) <= 1 then return true end end; return false end
return K
