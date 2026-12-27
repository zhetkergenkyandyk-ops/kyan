-- Проверка правил без графики: lua5.4 tools/test_sim.lua [дней] [зерно]
-- «Бот-игрок» ставит мебель, нанимает, рисует маршруты и растит фирму.
package.path = (arg[0]:match("^(.*)tools[/\\][^/\\]*$") or "./") .. "game/?.lua;" .. package.path
local D = require("scripts/data")
local sim = require("scripts/sim")
local G = require("scripts/gen")

local DAYS = tonumber(arg[1]) or 90
math.randomseed(tonumber(arg[2]) or 7)
local VERBOSE = arg[3] == "v"

local fails = 0
local function check(c, msg) if not c then fails = fails + 1; print("ПРОВАЛ: " .. msg) end end

-- ---------------- базовые проверки ----------------
sim.new()
local S = sim.S
check(#S.candidates == 3, "три кандидата на старте")
for _, c in ipairs(S.candidates) do
  check(c.min <= c.ask, "минимум не больше запроса")
  check(#G.parts(c.look) >= 6, "у кандидата есть детали внешности")
  for _, q in ipairs(G.QUESTIONS) do
    local a = G.ask(c, q.id)
    check(type(a) == "string" and #a > 3 and not a:find("[{}|]"), "ответ на вопрос " .. q.id .. ": " .. tostring(a))
  end
end
for _ = 1, 3000 do
  local c = G.candidate(1, math.random(1, 5), math.random(0, 5))
  for _, q in ipairs(G.QUESTIONS) do
    local a = G.ask(c, q.id)
    if a:find("[{}|]") then check(false, "шаблон не раскрылся: " .. a) break end
  end
  for _, j in ipairs(c.jobs) do if j.did:find("[{}|]") then check(false, j.did) end end
  if c.about:find("[{}|]") then check(false, c.about) end
end
for id in pairs(D.items) do
  for rot = 0, 3 do
    local f = sim.foot(id, rot)
    local seen = {}
    for _, b in ipairs(f.body) do
      check(b[1] >= 0 and b[1] < f.W and b[2] >= 0 and b[2] < f.H, id .. " корпус вне габарита, поворот " .. rot)
      seen[b[1] .. ":" .. b[2]] = true
    end
    if f.use then
      check(f.use[1] >= 0 and f.use[1] < f.W and f.use[2] >= 0 and f.use[2] < f.H, id .. " кресло вне габарита " .. rot)
      check(not seen[f.use[1] .. ":" .. f.use[2]], id .. " кресло внутри стола " .. rot)
    end
  end
end

-- ---------------- бот ----------------
sim.new()
S = sim.S

-- расстановка рядами с проходами (глубина стола 2 клетки + 1 клетка проход)
local function reachable(f)
  for _, it in ipairs(S.floors[f].items) do
    local x, y = sim.useCell(it)
    if x and not (x == 1 and y == 5) and not sim.route(f, 1, 5, x, y) then return false end
  end
  return true
end

local function findSpot(f, id)
  local W, H = sim.sizeOf(f)
  local def = D.items[id]
  for y = 0, H - 1, 3 do
    for x = 1, W - 1 do
      if sim.canPlace(f, id, x, y, 0) then
        local tmp = { id = id, x = x, y = y, rot = 0, level = 1, uid = -1 }
        table.insert(S.floors[f].items, tmp)
        local ok = reachable(f)
        table.remove(S.floors[f].items)
        if ok then return x, y, 0 end
      end
    end
  end
end

local function count(id) return sim.goalStat("item_" .. id) end

local function buy(id)
  if S.money < D.items[id].cost or D.items[id].level > S.level then return nil end
  for f = 1, #S.floors do
    local x, y, rot = findSpot(f, id)
    if x then return sim.place(f, id, x, y, rot) end
  end
  return nil
end

local function itemsOf(f, id)
  local r = {}
  for _, it in ipairs(S.floors[f].items) do if it.id == id then r[#r + 1] = it end end
  return r
end

-- замкнутый маршрут через кресла перечисленных предметов
local function makePath(f, list)
  local cells = {}
  local px, py = sim.useCell(list[1].it)
  cells[1] = { x = px, y = py, act = list[1].act }
  for i = 2, #list + 1 do
    local e = list[i] or list[1]
    local x, y = sim.useCell(e.it)
    local r = sim.route(f, px, py, x, y)
    if not r then return nil end
    for k, c in ipairs(r) do
      if not (i == #list + 1 and k == #r) then
        local act = "skip"
        if k == #r then act = e.act end
        cells[#cells + 1] = { x = c.x, y = c.y, act = act }
      end
    end
    px, py = x, y
  end
  return cells
end

-- роли: кто что делает
local ROLES = {
  { "starter", { "phone:call", "papers", "sales" } },
  { "caller", { "phone:call", "papers" } },
  { "seller", { "sales" } },
  { "designer", { "design" } },
  { "coder", { "dev:module" } },
  { "webmaster", { "dev:site" } },
  { "marketer", { "marketing:campaign" } },
  { "tester", { "testlab" } },
  { "admin", { "server" } },
  { "support", { "support" } },
  { "boss", { "boss" } },
  { "gamer", { "studio" } },
  { "accountant", { "accountant" } },
}
local roleOf = {}

local function roleItems(f, role, taken)
  local list = {}
  for _, spec in ipairs(role) do
    local id, act = spec:match("^([^:]+):?(.*)$")
    local found
    for _, it in ipairs(itemsOf(f, id)) do
      if not taken[it.uid] then found = it break end
    end
    if not found then return nil end
    list[#list + 1] = { it = found, act = act ~= "" and act or nil }
  end
  return list
end

local function assign()
  local taken = {}
  for _, w in ipairs(S.workers) do
    for _, st in ipairs(sim.stops(w)) do
      if st.item.id == "phone" or st.item.id == "papers" or D.items[st.item.id].cat == "work" then taken[st.item.uid] = true end
    end
  end
  for _, w in ipairs(S.workers) do
    if #w.path == 0 and roleOf[w.id] then
      local role = ROLES[roleOf[w.id]][2]
      for f = 1, #S.floors do
        local list = roleItems(f, role, taken)
        if list then
          -- по дороге — отдых
          for _, group in ipairs({ { "coffee", "cooler" }, { "kitchen", "arcade", "sofa" } }) do
            for _, rid in ipairs(group) do
              local r = itemsOf(f, rid)[1]
              if r then list[#list + 1] = { it = r }; break end
            end
          end
          local cells = makePath(f, list)
          if not cells and VERBOSE then print("  нет маршрута для роли " .. roleOf[w.id]) end
          if cells then
            sim.setPath(w, f, cells)
            for _, e in ipairs(list) do if D.items[e.it.id].cat == "work" then taken[e.it.uid] = true end end
            break
          end
        end
      end
    end
  end
end

-- план развития: что строить и кого брать по порядку
local PLAN = {
  { build = { "phone", "papers", "sales", "coffee" }, hire = 2 },
  { build = { "plant", "ficus" }, hire = 3 },
  { build = { "phone", "papers", "lamp", "cooler" }, hire = 2 },
  { level = 2, build = { "design" }, hire = 4 },
  { level = 2, build = { "sofa", "painting", "dev" }, hire = 5 },
  { level = 2, build = { "phone", "papers" }, hire = 2 },
  { level = 2, build = { "dev" }, hire = 6 },
  { level = 2, build = { "sales" }, hire = 3 },
  { level = 3, build = { "kitchen", "design" }, hire = 4 },
  { level = 3, build = { "dev" }, hire = 5 },
  { level = 3, build = { "testlab" }, hire = 8 },
  { level = 3, build = { "marketing" }, hire = 7 },
  { level = 3, build = { "server" }, hire = 9 },
  { level = 3, build = { "support" }, hire = 10 },
  { level = 3, build = { "phone", "papers", "sales", "aquarium" }, hire = 2 },
  { level = 4, build = { "boss" }, hire = 11 },
  { level = 4, build = { "dev", "dev", "design" }, hire = 5 },
  { level = 4, build = { "testlab" }, hire = 8 },
  { level = 4, build = { "accountant" }, hire = 13 },
  { level = 4, build = { "design", "dev", "phone", "papers" }, hire = 4 },
  { level = 4, build = { "studio" }, hire = 12 },
}
local step, built, lastHire = 1, 0, 0

local function develop()
  for _ = 1, 4 do
    local p = PLAN[step]
    if not p or (p.level and S.level < p.level) then return end
    local costs = sim.dailyCosts()
    local reserve = 200 + costs * 2
    while built < #p.build do
      local id = p.build[built + 1]
      if S.money - D.items[id].cost < reserve then return end
      if not buy(id) then
        for f = 1, #S.floors do
          local c = sim.expandCost(f)
          if c and S.money - c > reserve then sim.expand(f); return end
        end
        local fc = sim.floorCost()
        if fc and S.money - fc > reserve then sim.buyFloor() end
        return
      end
      built = built + 1
    end
    if p.hire then
      -- новый человек раз в день и только если есть запас
      if S.day == lastHire and #S.workers >= 2 then return end
      if S.money < reserve + 200 then return end
      if #S.workers >= sim.capacity() then
        local c = sim.expandCost(1)
        if c and S.money > c then sim.expand(1) elseif sim.floorCost() and S.money > sim.floorCost() then sim.buyFloor() end
        return
      end
      local best, bv = nil, -1e9
      local role = ROLES[p.hire][2][1]:match("^[^:]+")
      local skill = D.actions[D.items[role].acts[1]].skill
      for _, c in ipairs(S.candidates) do
        local v = c.skills[skill] * 10 - c.ask * 0.2
        if v > bv then best, bv = c, v end
      end
      if not best then return end
      local w = sim.hire(best, math.max(best.min, math.floor(best.ask * 0.9)), 1)
      if not w then return end
      roleOf[w.id] = p.hire
      lastHire = S.day
    end
    step, built = step + 1, 0
  end
end

local idleSince = {}
local function upkeep()
  -- кого не к чему приставить, того незачем держать на зарплате
  for _, w in ipairs({ table.unpack(S.workers) }) do
    if #w.path > 0 then idleSince[w.id] = nil
    else
      idleSince[w.id] = idleSince[w.id] or S.day
      if S.day - idleSince[w.id] >= 3 then sim.fire(w) end
    end
  end
  local taken = 0
  for _, o in ipairs(S.orders) do if o.taken then taken = taken + 1 end end
  for _, o in ipairs({ table.unpack(S.orders) }) do
    if not o.taken and taken < 1 + math.floor(#S.workers / 4) and o.need <= 4 + #S.workers * 2 then
      sim.acceptOrder(o); taken = taken + 1
    end
  end
  for _, r in ipairs({ table.unpack(S.raises) }) do sim.answerRaise(r, true) end
  for _, F in ipairs(S.floors) do
    for _, it in ipairs(F.items) do
      if it.broken then sim.repair(it) end
    end
  end
  if S.level >= 3 and step > 10 then
    for _, k in ipairs({ "brand", "tools", "ads", "shoes", "chairs", "training" }) do
      local c = sim.upCost(k)
      if c and S.money > c * 3 then sim.buyUpgrade(k) end
    end
  end
  if step > #PLAN then
    for _, F in ipairs(S.floors) do
      for _, it in ipairs(F.items) do
        if D.items[it.id].cat == "work" and it.level < 5 and S.money > sim.upgradeCost(it) * 4 then sim.upgradeItem(it) end
      end
    end
  end
end

local reports = {}
local levelDay = {}
local lastDay = 0
local DT = 0.1
while S.day <= DAYS and not S.over do
  if math.floor(S.dayT * 10) % 30 == 0 then develop(); assign(); upkeep() end
  sim.update(DT)
  for _, e in ipairs(sim.events) do
    if e.kind == "report" then reports[#reports + 1] = e.report
    elseif e.kind == "level" then levelDay[S.level] = S.day end
    if VERBOSE and e.kind == "toast" then print("  день " .. S.day .. ": " .. e.text) end
  end
  sim.events = {}
  if S.day ~= lastDay then
    lastDay = S.day
    local r = reports[#reports]
    if r and (S.day <= 12 or S.day % 5 == 0) then
      print(string.format("день %3d  доход %6d (заказы %5d, подписки %4d)  зарплаты %5d  прочее %4d  прибыль %6d  деньги %7d  ур.%d  людей %2d  шаг %d",
        r.day, r.sales + r.orders + r.subs, r.orders, r.subs, r.salaries, r.rent + r.power + r.tax + r.interest, r.profit,
        math.floor(r.money), S.level, #S.workers, step))
    end
  end
  for _, g in ipairs(D.goodsOrder) do check(S.stock[g] >= 0, "склад ушёл в минус: " .. g) end
  if fails > 10 then break end
end

print(string.format("итог: день %d, деньги %d, уровень %d, репутация %d, людей %d, этажей %d, цель %d из %d, шаг плана %d из %d",
  S.day, math.floor(S.money), S.level, math.floor(S.rep), #S.workers, #S.floors, S.goal - 1, #D.goals, step - 1, #PLAN))
io.write("уровни по дням:")
for l = 2, 5 do io.write(" " .. l .. "->" .. tostring(levelDay[l])) end
print()
io.write("сделано:")
for _, g in ipairs(D.goodsOrder) do io.write(string.format(" %s %d", g, S.stats["made_" .. g] or 0)) end
print(" | заказов", S.stats.orders or 0, "подписчиков", S.subs)
local moods = {}
for _, w in ipairs(S.workers) do moods[#moods + 1] = math.floor(w.mood) end
print("настроение:", table.concat(moods, " "))

-- сохранение и загрузка
local text = sim.serialize()
if os.getenv('SAVE_TO') then local f = io.open(os.getenv('SAVE_TO'), 'w'); f:write(text); f:close() end
local before = S.money
check(sim.deserialize(text), "сохранение читается")
check(sim.S.money == before and #sim.S.workers == #S.workers, "сохранение не теряет данные")
for _ = 1, 3000 do sim.update(DT) end
check(sim.deserialize("мусор") == false, "мусор не грузится")
check(not S.over, "фирма не разорилась")
print(fails == 0 and "ВСЕ ПРОВЕРКИ ПРОШЛИ" or ("ПРОВАЛОВ: " .. fails))
