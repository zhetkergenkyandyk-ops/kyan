-- склад: сколько чего на полках, заказы и поставки
local D = require("scripts/data")
local S = require("scripts/save").data
local K = {}
local PACK = 5
local WAIT, FAST = 60, 20            -- секунд едет поставка: обычный курьер и кот на самокате

local function own(id) return S["own_" .. id] == 1 end
function K.cap() return own("pantry") and 40 or 20 end
function K.target() return own("pantry") and 12 or 8 end      -- до скольких доводит «Пополнить всё»
function K.delivery() return own("courier") and FAST or WAIT end
function K.have(id) return S["st_" .. id] or 0 end
function K.coming(id) return S["pn_" .. id] or 0 end
function K.open(g) return (not g.need or own(g.need)) and (not g.stars or S.stars >= g.stars) end
function K.used(g) return g.free or S["used_" .. g.id] == 1 end
function K.add(id, n) S["st_" .. id] = math.min(K.cap(), K.have(id) + n) end
function K.take(id) S["st_" .. id] = math.max(0, K.have(id) - 1); S["used_" .. id] = 1 end

-- всё, что только что открылось, появляется на полке с запасом; возвращает названия новинок
function K.refresh()
  local new = {}
  for _, g in ipairs(D.ING) do
    if S["got_" .. g.id] ~= 1 and K.open(g) then
      S["got_" .. g.id] = 1
      if K.have(g.id) == 0 then S["st_" .. g.id] = g.free and 8 or g.need and 6 or 4; new[#new + 1] = g end
    end
  end
  return new
end
-- каждое утро молочник бесплатно доливает самое простое: без запасов игра не встанет
function K.morning() for _, g in ipairs(D.ING) do if g.free and K.have(g.id) < 2 then K.add(g.id, 2 - K.have(g.id)) end end end

-- то, что сегодня все скупают, в полтора раза дороже и у поставщика
function K.hot(id, news)
  for _, n in ipairs(news or {}) do if n.up then for _, k in ipairs(D.BY[id].tags) do if k == n.tag then return true end end end end
  return false
end
function K.room(id) return K.cap() - K.have(id) - K.coming(id) end
function K.price(id, news, n) return floor(D.BY[id].cost * (K.hot(id, news) and 1.5 or 1) * (n or math.min(PACK, math.max(1, K.room(id)))) + .5) end

function K.total() local n = 0; for _, g in ipairs(D.ING) do n = n + K.coming(g.id) end; return n end
function K.eta() return math.max(1, math.ceil(S.dtimer or 0)) end
-- заказ едет минуту (с самокатом — 20 секунд); всё заказанное по пути приезжает вместе
function K.order(id, news, n)
  n = math.min(n or PACK, K.room(id))
  if n <= 0 then return false, "full" end
  local cost = K.price(id, news, n)
  if S.coins < cost then return false, "money" end
  S.coins = S.coins - cost
  if K.total() == 0 then S.dtimer = K.delivery() end
  S["pn_" .. id] = K.coming(id) + n
  return true, cost
end

-- что купит кнопка «Пополнить всё» на имеющиеся монеты: всем понемногу, сначала ходовое и пустое
function K.plan(news)
  local l, goal = {}, K.target()
  for _, g in ipairs(D.ING) do if K.open(g) and K.have(g.id) + K.coming(g.id) < goal then l[#l + 1] = g end end
  table.sort(l, function(a, b)
    local x, y = K.used(a) and 0 or 1, K.used(b) and 0 or 1
    if x ~= y then return x < y end
    if a.cost ~= b.cost then return a.cost < b.cost end
    return a.order < b.order
  end)
  local n, paid, cost, count, short = {}, {}, 0, 0, 0
  for level = 1, goal do
    for _, g in ipairs(l) do
      local id = g.id
      if K.have(id) + K.coming(id) + (n[id] or 0) < level then
        local p = K.price(id, news, (n[id] or 0) + 1)
        if cost - (paid[id] or 0) + p <= S.coins then cost = cost - (paid[id] or 0) + p; paid[id] = p; n[id] = (n[id] or 0) + 1; count = count + 1
        else short = short + 1 end
      end
    end
  end
  return n, cost, count, short
end
function K.restock(news)
  local n = K.plan(news)
  local spent, count = 0, 0
  for _, g in ipairs(D.ING) do
    if n[g.id] then local ok, c = K.order(g.id, news, n[g.id]); if ok then spent = spent + c; count = count + n[g.id] end end
  end
  return spent, count
end

function K.arrive()
  local n = 0
  for _, g in ipairs(D.ING) do local k = K.coming(g.id); if k > 0 then K.add(g.id, k); S["pn_" .. g.id] = 0; n = n + k end end
  S.dtimer = 0; return n
end
-- возвращает число доставленных штук, когда курьер приехал
function K.update(dt)
  if (S.dtimer or 0) <= 0 then return 0 end
  S.dtimer = S.dtimer - dt
  if S.dtimer > 0 then return 0 end
  return K.arrive()
end
-- кот-завхоз: ходовое, чего осталось меньше четырёх, дозаказывает сам
function K.auto(news)
  if not own("manager") or S.auto == 0 then return end
  for _, g in ipairs(D.ING) do if K.open(g) and K.used(g) and K.have(g.id) + K.coming(g.id) < 4 and S.coins >= K.price(g.id, news) + 20 then K.order(g.id, news) end end
end
-- ни продуктов, ни денег: соседи выручат, чтобы игра не встала
function K.rescue()
  if K.total() > 0 then return false end
  for _, g in ipairs(D.ING) do if K.open(g) and (K.have(g.id) > 0 or S.coins >= K.price(g.id)) then return false end end
  K.morning(); return true
end
function K.low() for _, g in ipairs(D.ING) do if K.used(g) and K.open(g) and K.have(g.id) + K.coming(g.id) <= 1 then return true end end; return false end
return K
