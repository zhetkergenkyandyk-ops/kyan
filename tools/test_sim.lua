-- Проверка правил игры без графики: lua5.4 tools/test_sim.lua
-- Простой «бот-игрок» нанимает, строит, задаёт маршруты и растит фирму до ракет.
package.path = (arg[0]:match("^(.*)tools[/\\][^/\\]*$") or "./") .. "game/?.lua;" .. package.path
local D = require("scripts/data")
local sim = require("scripts/sim")

local function check(c, msg) if not c then error("ПРОВЕРКА: " .. msg, 2) end end

-- цепочки: какие действия делает один сотрудник по кругу
local CHAINS = {
  [1] = { { "phone", "call" }, { "papers", "sort" }, { "cash", "sell_contract" }, { "coffee", "coffee" } },
  [2] = { { "phone", "call" }, { "papers", "sort" }, { "computer", "code" }, { "tester", "test" }, { "cash", "sell_app" }, { "coffee", "coffee" } },
  [3] = { { "phone", "call" }, { "easel", "draw" }, { "phone", "call" }, { "papers", "sort" }, { "tablet", "design" }, { "cash", "sell_design" }, { "couch", "nap" } },
  [4] = { { "phone", "call" }, { "easel", "draw" }, { "sewing", "sew" }, { "phone", "call" }, { "papers", "sort" }, { "packing", "pack" }, { "truck", "ship" }, { "couch", "nap" } },
  [5] = { { "board", "flyers" }, { "papers", "sort" }, { "computer", "code" }, { "tester", "test" }, { "easel", "draw" }, { "tablet", "design" }, { "lab", "invent" }, { "cash", "sell_invention" }, { "kitchen", "snack" } },
  [6] = { { "board", "flyers" }, { "papers", "sort" }, { "computer", "code" }, { "easel", "draw" }, { "tablet", "design" }, { "gamedesk", "makegame" }, { "cash", "sell_game" }, { "arcade", "play" } },
  [7] = { { "board", "flyers" }, { "papers", "sort" }, { "computer", "code" }, { "tester", "test" }, { "easel", "draw" }, { "tablet", "design" }, { "lab", "invent" }, { "sewing", "sew" }, { "rocketbench", "rocket" }, { "launchpad", "launch" }, { "kitchen", "snack" } },
}

local function freeCell(f)
  for y = 0, D.ROWS - 1 do
    for x = 0, D.COLS - 1 do if sim.canPlace(f, x, y) then return x, y end end
  end
end

local function findStation(f, key, nth)
  local n = 0
  local last
  for _, st in ipairs(sim.S.floors[f].stations) do
    if st.key == key then
      n = n + 1
      last = st
      if n == nth then return st end
    end
  end
  return nil, last, n
end

-- каждым трём сотрудникам этажа — свой комплект станций
local function setupRoute(w)
  local chain = CHAINS[math.min(w.floor, 7)]
  local idx = 0
  for _, o in ipairs(sim.S.workers) do if o.floor == w.floor then idx = idx + 1 end if o == w then break end end
  local set = (idx - 1) // 3 + 1
  local route = {}
  for _, step in ipairs(chain) do
    local key, act = step[1], step[2]
    local st, last = findStation(w.floor, key, set)
    if not st then
      local x, y = freeCell(w.floor)
      if x and sim.S.money > sim.stationCost(key) * 1.2 and sim.buy(key, w.floor, x, y) then
        st = sim.stationAt(w.floor, x, y)
      else
        st = last
      end
    end
    if not st then return false end
    route[#route + 1] = { x = st.x, y = st.y, a = act }
  end
  sim.pasteRoute(w, route)
  return true
end

local function botTurn()
  local S = sim.S
  if S.order then sim.completeOrder() end
  -- этаж
  local perFloor = sim.countOnFloor(#S.floors)
  if #S.floors < 9 and S.money > sim.nextFloorCost() * 1.15 and perFloor >= 3 then sim.buyFloor() end
  -- найм
  if #S.workers < sim.capacity() and #S.inbox > 0 then
    local f = #S.floors
    while f > 1 and sim.countOnFloor(f) >= 6 do f = f - 1 end
    if sim.countOnFloor(f) < 6 then
      local c = S.inbox[#S.inbox]
      if S.money >= c.fee + 40 and sim.payroll() < math.max(60, S.income * 0.5 + S.money * 0.05) then sim.hire(#S.inbox, f) end
    end
  end
  for _, w in ipairs(S.workers) do
    if #w.route == 0 then setupRoute(w) end
  end
  -- улучшения: самое дешёвое, если денег с запасом
  for _, k in ipairs(D.upgradeOrder) do
    if sim.up(k) < D.upgrades[k].max and S.money > sim.upCost(k) * 4 then sim.buyUpgrade(k) end
  end
  for _, F in ipairs(S.floors) do
    for _, st in ipairs(F.stations) do
      if st.level < D.MAX_STATION_LEVEL and S.money > sim.upgradeCost(st) * 6 then sim.upgradeStation(st) end
    end
  end
end

math.randomseed(12345)
sim.new(0)
local t, dt = 0, 0.1
local reached = {}
local function mm(s) return string.format("%d:%02d", s // 60, math.floor(s % 60)) end
local limit = tonumber(arg[1]) or 4 * 3600
while t < limit do
  sim.update(dt)
  t = t + dt
  if math.floor(t * 10) % 20 == 0 then botTurn() end
  sim.events = {}
  local S = sim.S
  check(S.money >= -1e-6, "деньги ушли в минус: " .. S.money)
  check(S.money == S.money, "деньги стали NaN")
  for g, n in pairs(S.stock) do check(n >= 0, "склад в минусе: " .. g .. " " .. n) end
  if not reached[#S.floors] then
    reached[#S.floors] = true
    print(string.format("этажей %d — на %s, команда %d, заработано %s, доход %s/мин", #S.floors, mm(t), #S.workers, sim.money(S.earned), sim.money(S.income)))
  end
  if S.stats.launches and not reached.launch then reached.launch = true; print("первая ракета — на " .. mm(t)) end
end

local S = sim.S
print(string.format("\nитог за %s: этажей %d, команда %d, цель %d/%d, всего %s, ракет %d", mm(limit), #S.floors, #S.workers, S.goal - 1, #D.goals, sim.money(S.earned), S.stats.launches or 0))
local parts = {}
for _, g in ipairs(D.goodsOrder) do parts[#parts + 1] = D.goods[g].one .. "=" .. (S.stats["made_" .. g] or 0) end
print(table.concat(parts, "  "))

if arg[2] then
  local f = assert(io.open(arg[2], "wb"))
  f:write(sim.serialize())
  f:close()
  print("сохранение записано: " .. arg[2])
end

-- сохранение и загрузка
local text = sim.serialize()
local money, workers, floors = S.money, #S.workers, #S.floors
local stationsBefore = #S.floors[1].stations
check(sim.deserialize(text), "сохранение не загрузилось")
check(math.abs(sim.S.money - money) < 1e-6, "деньги после загрузки")
check(#sim.S.workers == workers and #sim.S.floors == floors, "команда/этажи после загрузки")
check(#sim.S.floors[1].stations == stationsBefore, "станции после загрузки")
check(not sim.deserialize("мусор"), "мусор принят за сохранение")
check(not sim.deserialize(text:sub(1, #text // 2)), "обрезанное сохранение принято")
for _ = 1, 600 do sim.update(0.1) end

-- перенос станции уносит с собой маршрут; продажа не ломает маршрут
local w = sim.S.workers[1]
local step = w.route[1]
local st = sim.stationAt(w.floor, step.x, step.y)
local x, y = freeCell(w.floor)
if st and x then
  check(sim.moveStation(w.floor, st, x, y), "перенос")
  check(w.route[1].x == x and w.route[1].y == y, "маршрут не переехал вместе со станцией")
  sim.sellStation(w.floor, x, y)
  for _ = 1, 600 do sim.update(0.1) end
end
-- филиал
if sim.prestigeGain() >= 1 then
  local stars = sim.prestigeGain()
  check(sim.prestige(), "филиал")
  check(sim.S.stars == stars and #sim.S.floors == 1 and sim.S.money == D.START_MONEY, "состояние после филиала")
end
print("все проверки пройдены")
