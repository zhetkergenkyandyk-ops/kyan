-- Милый Офис: правила игры без графики (можно проверять обычным lua5.4).
local D = require("scripts/data")
local sim = {}
local random, floor, min, max = math.random, math.floor, math.min, math.max

sim.S = nil          -- всё, что сохраняется
sim.events = {}      -- что показать на экране в этом кадре

local function emit(e) sim.events[#sim.events + 1] = e end
local function toast(text, color) emit({ kind = "toast", text = text, color = color }) end
local function pick(t) return t[random(#t)] end

function sim.money(n)                          -- красивая сумма
  if n < 0 then return "-" .. sim.money(-n) end
  if n >= 1e12 then return string.format("$%.2f трлн", n / 1e12) end
  if n >= 1e9 then return string.format("$%.2f млрд", n / 1e9) end
  if n >= 1e6 then return string.format("$%.2f млн", n / 1e6) end
  if n >= 1e4 then return string.format("$%.1f тыс", n / 1e3) end
  return "$" .. floor(n)
end

-- ---------------- новая игра ----------------
local function newFloor() return { stations = {}, clean = 0 } end

local function addStation(f, key, x, y)
  local st = { key = key, x = x, y = y, level = 1 }
  local list = sim.S.floors[f].stations
  list[#list + 1] = st
  return st
end

function sim.up(key) return sim.S.up[key] or 0 end

function sim.new(stars)
  stars = stars or 0
  sim.S = {
    version = 1, money = D.START_MONEY, clock = 0, dayT = 0, day = 1,
    stock = {}, floors = { newFloor() }, workers = {}, inbox = {}, up = {}, stats = {},
    nextId = 1, goal = 1, order = false, orderT = 45, eventT = 110, inboxT = 0,
    subs = 0, boost = 0, promo = 0, stars = stars, searches = 0, sound = true, music = true,
    earned = 0, income = 0,
  }
  addStation(1, "phone", 2, 1)
  addStation(1, "papers", 5, 1)
  addStation(1, "cash", 8, 2)
  addStation(1, "coffee", 2, 4)
  addStation(1, "plant", 9, 0)
  for i = 1, 3 do sim.S.inbox[#sim.S.inbox + 1] = sim.candidate(1) end
  -- первые кандидаты идут без взноса, чтобы начать сразу
  sim.S.inbox[1].fee = 0
  sim.S.inbox[2].fee = 0
  -- первый кандидат хорошо подходит для всей цепочки
  local c = sim.S.inbox[1]
  c.skills.talk, c.skills.tidy = 5, 5
  sim.stock0()
  return sim.S
end

function sim.stock0()
  for _, g in ipairs(D.goodsOrder) do sim.S.stock[g] = sim.S.stock[g] or 0 end
end

-- ---------------- кандидаты ----------------
function sim.candidate(forceRarity)
  local S = sim.S
  local r = forceRarity
  if not r then
    local hr = S.up.hr or 0
    local x = random() * 100
    local leg = 0.6 + hr * 0.9 + (#S.floors - 1) * 0.4
    local great = 6 + hr * 3 + (#S.floors - 1) * 1.5
    local good = 30 + hr * 4 + (#S.floors - 1) * 3
    if x < leg then r = 4 elseif x < leg + great then r = 3 elseif x < leg + great + good then r = 2 else r = 1 end
  end
  local R = D.rarities[r]
  local c = { rarity = r, species = random(#D.species), name = pick(D.names), shirt = pick(D.shirts), skills = {}, traits = {} }
  for _, k in ipairs(D.skills) do c.skills[k] = random(R.min, R.max) end
  local best = pick(D.skills)
  c.skills[best] = min(10, c.skills[best] + 2)
  c.speed = random(R.min, R.max)
  local used = {}
  while #c.traits < R.traits do
    local t = pick(D.traitOrder)
    if not used[t] then used[t] = true; c.traits[#c.traits + 1] = t end
  end
  c.exp = pick(D.resumeExp)
  c.about = pick(D.resumeAbout)
  c.dream = pick(D.resumeDream)
  local sum = c.speed
  for _, k in ipairs(D.skills) do sum = sum + c.skills[k] end
  c.salary = floor(4 + sum * 0.5 + (r - 1) ^ 2 * 8)
  c.fee = floor(R.fee * (1 + 0.04 * #S.workers))
  return c
end

local function traitMul(w, field, base)
  local v = base or 1
  for _, t in ipairs(w.traits) do
    local x = D.traits[t] and D.traits[t][field]
    if x then v = v * x end
  end
  return v
end
local function traitSum(w, field)
  local v = 0
  for _, t in ipairs(w.traits) do
    local x = D.traits[t] and D.traits[t][field]
    if x then v = v + x end
  end
  return v
end
local function traitHas(w, field)
  for _, t in ipairs(w.traits) do if D.traits[t] and D.traits[t][field] then return true end end
  return false
end
sim.traitMul = traitMul

function sim.salary(w)
  return max(1, floor(w.salary * traitMul(w, "salary") * (1 - 0.06 * sim.up("accountant")) + 0.5))
end

function sim.capacity() return #sim.S.floors * (6 + sim.up("desks")) end
function sim.countOnFloor(f)
  local n = 0
  for _, w in ipairs(sim.S.workers) do if w.floor == f then n = n + 1 end end
  return n
end
function sim.perFloor() return 6 + sim.up("desks") end

local function resetRuntime(w)
  w.state, w.t, w.dur, w.path, w.busy, w.msg = "idle", 0, 0, nil, nil, nil
end
sim.resetRuntime = resetRuntime

-- есть ли место на этаже f, потом на любом другом
function sim.freeFloor(f)
  if f and sim.countOnFloor(f) < sim.perFloor() then return f end
  for i = 1, #sim.S.floors do if sim.countOnFloor(i) < sim.perFloor() then return i end end
  return nil
end

function sim.hire(i, onFloor)
  local S = sim.S
  local c = S.inbox[i]
  if not c then return false end
  if #S.workers >= sim.capacity() then return false, "Нет мест! Купи этаж или улучшение «Рабочие места»." end
  if S.money < c.fee then return false, "Не хватает денег на взнос." end
  local f = sim.freeFloor(onFloor)
  if not f then return false, "Нет свободных мест." end
  S.money = S.money - c.fee
  table.remove(S.inbox, i)
  c.id = S.nextId
  S.nextId = S.nextId + 1
  c.level, c.xp, c.energy, c.mood, c.done = 1, 0, 100, 80, 0
  c.floor, c.x, c.y, c.route, c.step = f, D.DOOR.x, D.DOOR.y, {}, 1
  resetRuntime(c)
  S.workers[#S.workers + 1] = c
  S.stats.hired = (S.stats.hired or 0) + 1
  emit({ kind = "sound", name = "join" })
  toast(c.name .. " теперь в команде! Задай маршрут, а то так и будет стоять.", "#b6f0a8")
  return true, c
end

-- где сейчас лежит это резюме (пока нажимали кнопку, могло прийти новое)
function sim.inboxIndex(c)
  for i, x in ipairs(sim.S.inbox) do if x == c then return i end end
  return 0
end

function sim.reject(i)
  if sim.S.inbox[i] then table.remove(sim.S.inbox, i) end
end

function sim.searchCost() return floor(30 * (1.25 ^ min(sim.S.searches, 30)) + 10 * #sim.S.workers) end
function sim.search()
  local S = sim.S
  local cost = sim.searchCost()
  if S.money < cost then return false, "Не хватает денег на объявление." end
  S.money = S.money - cost
  S.searches = S.searches + 1
  S.inbox = {}
  for i = 1, 4 do S.inbox[i] = sim.candidate() end
  return true
end

function sim.fire(w)
  local S = sim.S
  for i, o in ipairs(S.workers) do
    if o == w then
      sim.release(w)
      table.remove(S.workers, i)
      toast(w.name .. " уходит домой с коробочкой.")
      return
    end
  end
end

function sim.workerById(id)
  for _, w in ipairs(sim.S.workers) do if w.id == id then return w end end
end

-- ---------------- станции ----------------
function sim.stationAt(f, x, y)
  local F = sim.S.floors[f]
  if not F then return nil end
  for i, st in ipairs(F.stations) do if st.x == x and st.y == y then return st, i end end
end

function sim.unlocked(key) return #sim.S.floors >= D.stations[key].floor end

function sim.stationCost(key)
  local n = 0
  for _, F in ipairs(sim.S.floors) do
    for _, st in ipairs(F.stations) do if st.key == key then n = n + 1 end end
  end
  return floor(D.stations[key].cost * 1.35 ^ n)
end

function sim.canPlace(f, x, y)
  if x < 0 or y < 0 or x >= D.COLS or y >= D.ROWS then return false end
  if x == D.DOOR.x and y == D.DOOR.y then return false end
  return sim.stationAt(f, x, y) == nil
end

function sim.buy(key, f, x, y)
  local S = sim.S
  if not sim.unlocked(key) then return false, "Сначала купи больше этажей." end
  if not sim.canPlace(f, x, y) then return false, "Эта клетка занята." end
  local cost = sim.stationCost(key)
  if S.money < cost then return false, "Не хватает " .. sim.money(cost - S.money) .. "." end
  S.money = S.money - cost
  addStation(f, key, x, y)
  S.stats.bought = (S.stats.bought or 0) + 1
  emit({ kind = "sound", name = "place" })
  return true
end

function sim.upgradeCost(st)
  return floor(D.stations[st.key].cost * 1.2 * 1.75 ^ (st.level - 1))
end

function sim.upgradeStation(st)
  local S = sim.S
  if st.level >= D.MAX_STATION_LEVEL then return false, "Уже максимум." end
  local cost = sim.upgradeCost(st)
  if S.money < cost then return false, "Не хватает " .. sim.money(cost - S.money) .. "." end
  S.money = S.money - cost
  st.level = st.level + 1
  S.stats.stUp = (S.stats.stUp or 0) + 1
  emit({ kind = "sound", name = "level" })
  return true
end

function sim.sellStation(f, x, y)
  local st, i = sim.stationAt(f, x, y)
  if not st then return end
  local back = floor(D.stations[st.key].cost * 0.5)
  table.remove(sim.S.floors[f].stations, i)
  sim.S.money = sim.S.money + back
  emit({ kind = "sound", name = "place" })
  return back
end

-- переносит станцию и вместе с ней шаги маршрутов
function sim.moveStation(f, st, x, y)
  if not sim.canPlace(f, x, y) then return false, "Эта клетка занята." end
  for _, w in ipairs(sim.S.workers) do
    if w.floor == f then
      for _, s in ipairs(w.route) do
        if s.x == st.x and s.y == st.y then s.x, s.y = x, y
        elseif s.x == x and s.y == y then s.x, s.y = st.x, st.y end
      end
      sim.release(w)
      resetRuntime(w)
    end
  end
  st.x, st.y = x, y
  st.user = nil
  return true
end

function sim.batch(st) return 1 + floor(st.level / 3) end
function sim.stationSpeed(st) return 1 + 0.15 * (st.level - 1) end

function sim.cozy(f)
  local c = sim.S.floors[f].clean > 0 and 6 or 0
  for _, st in ipairs(sim.S.floors[f].stations) do
    c = c + (D.stations[st.key].cozy or 0) * (1 + 0.25 * (st.level - 1))
  end
  for _, w in ipairs(sim.S.workers) do if w.floor == f then c = c + traitSum(w, "cozy") end end
  return floor(c)
end

-- ---------------- этажи ----------------
function sim.nextFloorCost() return D.floorCost(#sim.S.floors + 1) end
function sim.buyFloor()
  local S = sim.S
  local cost = sim.nextFloorCost()
  if S.money < cost then return false, "Не хватает " .. sim.money(cost - S.money) .. "." end
  S.money = S.money - cost
  S.floors[#S.floors + 1] = newFloor()
  emit({ kind = "sound", name = "fanfare" })
  local n = #S.floors
  local new = {}
  for _, k in ipairs(D.stationOrder) do if D.stations[k].floor == n then new[#new + 1] = D.stations[k].name end end
  toast("Новый этаж: " .. D.floorName(n) .. (#new > 0 and ". Открыто: " .. table.concat(new, ", ") or ". +10% к ценам"), "#ffe08a")
  return true
end

function sim.moveWorker(w, f)
  if not sim.S.floors[f] then return false end
  if sim.countOnFloor(f) >= sim.perFloor() then return false, "На этом этаже нет мест." end
  sim.release(w)
  w.floor, w.x, w.y, w.route, w.step = f, D.DOOR.x, D.DOOR.y, {}, 1
  resetRuntime(w)
  return true
end

-- ---------------- маршруты ----------------
sim.MAX_STEPS = 12
function sim.actionsAt(f, x, y)
  local st = sim.stationAt(f, x, y)
  if st then return D.stations[st.key].actions, st end
  return D.floorActions, nil
end

function sim.addStep(w, x, y, act)
  if #w.route >= sim.MAX_STEPS then return false, "Маршрут слишком длинный." end
  w.route[#w.route + 1] = { x = x, y = y, a = act }
  if #w.route == 1 then w.step = 1; resetRuntime(w) end
  sim.S.stats.routes = max(sim.S.stats.routes or 0, #w.route >= 1 and 1 or 0)
  return true
end

function sim.clearRoute(w)
  sim.release(w)
  w.route, w.step = {}, 1
  resetRuntime(w)
end

function sim.popStep(w)
  table.remove(w.route)
  sim.release(w)
  w.step = 1
  resetRuntime(w)
end

function sim.copyRoute(w)
  local r = {}
  for i, s in ipairs(w.route) do r[i] = { x = s.x, y = s.y, a = s.a } end
  return r
end

function sim.pasteRoute(w, r)
  sim.release(w)
  w.route = {}
  for i, s in ipairs(r) do w.route[i] = { x = s.x, y = s.y, a = s.a } end
  w.step = 1
  resetRuntime(w)
  if #w.route >= 1 then sim.S.stats.routes = 1 end
end

-- ---------------- путь по клеткам ----------------
local function findPath(f, sx, sy, tx, ty)
  local C, R = D.COLS, D.ROWS
  local blocked = {}
  for _, st in ipairs(sim.S.floors[f].stations) do blocked[st.y * C + st.x] = true end
  local start, goal = sy * C + sx, ty * C + tx
  if start == goal then return {} end
  local prev = { [start] = start }
  local q, head = { start }, 1
  while head <= #q do
    local c = q[head]; head = head + 1
    if c == goal then break end
    local x, y = c % C, floor(c / C)
    for _, d in ipairs({ { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } }) do
      local nx, ny = x + d[1], y + d[2]
      local n = ny * C + nx
      if nx >= 0 and ny >= 0 and nx < C and ny < R and prev[n] == nil and (not blocked[n] or n == goal) then
        prev[n] = c
        q[#q + 1] = n
      end
    end
  end
  if prev[goal] == nil then return { { x = tx, y = ty } } end
  local path = {}
  local c = goal
  while c ~= start do
    table.insert(path, 1, { x = c % C, y = floor(c / C) })
    c = prev[c]
  end
  return path
end
sim.findPath = findPath

-- ---------------- работа ----------------
function sim.release(w)
  if w.busy then
    if w.busy.user == w.id then w.busy.user = nil end
    w.busy = nil
  end
  if w.held then          -- прервали работу: вернуть сырьё на склад
    for g, n in pairs(w.held) do sim.S.stock[g] = sim.S.stock[g] + n end
    w.held = nil
  end
end

function sim.priceMult()
  local S = sim.S
  local m = (1 + 0.10 * sim.up("ads")) * (1 + 0.25 * S.stars)
  if #S.floors > 7 then m = m * (1 + 0.10 * (#S.floors - 7)) end
  if S.promo > 0 then m = m * 2 end
  return m
end
function sim.price(g) return floor(D.goods[g].price * sim.priceMult()) end

local function gain(amount)
  local S = sim.S
  S.money = S.money + amount
  S.earned = S.earned + amount
  S.accum = (S.accum or 0) + amount
end

local function auraOf(w)
  local a = 0
  for _, o in ipairs(sim.S.workers) do
    if o ~= w and o.floor == w.floor then a = a + traitSum(o, "aura") end
  end
  return min(a, 0.3)
end

function sim.night() return sim.S.dayT > D.DAY * 0.65 end

local function moodFactor(w) return 0.75 + w.mood / 200 end           -- 0.75 … 1.25
local function energyFactor(w) return w.energy < 20 and 0.5 or 1 end

function sim.workSpeed(w, act, st)
  local A = D.actions[act]
  local v = moodFactor(w) * energyFactor(w) * (1 + 0.08 * sim.up("speed")) * (1 + auraOf(w))
  if A.skill then
    v = v * (0.6 + w.skills[A.skill] * 0.14)
    for _, t in ipairs(w.traits) do
      local m = D.traits[t] and D.traits[t].mult
      if m and m[A.skill] then v = v * m[A.skill] end
    end
  end
  v = v * traitMul(w, "all")
  if sim.night() then v = v * traitMul(w, "night") end
  if sim.S.boost > 0 then v = v * 1.3 end
  if st then v = v * sim.stationSpeed(st) end
  return v
end

function sim.walkSpeed(w)
  local v = (1.6 + w.speed * 0.16) * (1 + 0.12 * sim.up("shoes")) * traitMul(w, "walk")
  if w.energy < 20 then v = v * 0.55 end
  if sim.S.boost > 0 then v = v * 1.3 end
  return v
end

local function addXp(w, act, n)
  local A = D.actions[act]
  w.xp = w.xp + n * traitMul(w, "xp") * (1 + 0.3 * sim.up("training"))
  local need = 8 + w.level * 6
  if w.level < 30 and w.xp >= need then
    w.xp = w.xp - need
    w.level = w.level + 1
    local k = A.skill or pick(D.skills)
    if w.skills[k] >= 15 then k = pick(D.skills) end
    w.skills[k] = min(15, w.skills[k] + 1)
    if w.level % 4 == 0 then w.speed = min(15, w.speed + 1) end
    w.salary = w.salary + 1
    emit({ kind = "pop", floor = w.floor, x = w.x, y = w.y, text = "Уровень " .. w.level .. "!", color = "#ffe45e" })
    emit({ kind = "sound", name = "level" })
  end
end

local function say(w, text, wait)
  sim.release(w)
  w.msg = text
  w.state, w.t, w.dur = "blocked", 0, wait or 1.2
end

local function advance(w)
  sim.release(w)
  if #w.route > 0 then w.step = w.step % #w.route + 1 end
  w.state, w.t = "idle", 0
end

local function restNeeded(w, A)
  if A.always then return true end
  local r = A.rest
  if r.energy and w.energy < 60 then return true end
  if r.mood and w.mood < 55 then return true end
  return false
end

local function bestSellable()
  local best, bp = nil, 0
  for _, g in ipairs(D.goodsOrder) do
    if g ~= "lead" and sim.S.stock[g] > 0 and D.goods[g].price > bp then best, bp = g, D.goods[g].price end
  end
  return best
end

-- начать действие на клетке; false — пропустить шаг
local function begin(w, step)
  local S = sim.S
  local st = sim.stationAt(w.floor, step.x, step.y)
  local act = step.a
  local A = D.actions[act]
  if not A then return advance(w) end
  local ok = false
  local list = st and D.stations[st.key].actions or D.floorActions
  for _, a in ipairs(list) do if a == act then ok = true end end
  if not ok then return say(w, "тут этого нет", 1.5) end

  if st then
    if st.user and st.user ~= w.id then
      local other = sim.workerById(st.user)
      if other and other.busy == st then
        w.state, w.msg = "queue", "очередь..."
        return
      end
    end
    st.user = w.id
    w.busy = st
  end

  if A.rest and A.rest.cost and S.money < A.rest.cost then return say(w, "нет денег", 1.2) end
  local n = st and sim.batch(st) or 1
  if A.ins then
    for g, q in pairs(A.ins) do n = min(n, floor(S.stock[g] / q)) end
    if n < 1 then
      for _, g in ipairs(D.goodsOrder) do
        local q = A.ins[g]
        if q and S.stock[g] < q then return say(w, "нет: " .. D.goods[g].one, 1.2) end
      end
    end
    w.held = {}
    for g, q in pairs(A.ins) do
      S.stock[g] = S.stock[g] - q * n
      w.held[g] = q * n
    end
  end
  if A.sell then
    local g = A.sell == "best" and bestSellable() or A.sell
    if not g or S.stock[g] < 1 then return say(w, "нечего продать", 1.2) end
  end
  if A.special == "ship" and S.stock.gift < 1 then return say(w, "нет: подарок", 1.2) end
  if A.special == "launch" and S.stock.rocket < 1 then return say(w, "нет: ракета", 1.2) end
  if A.rest and A.rest.cost then S.money = S.money - A.rest.cost end

  w.batch = n
  w.act = act
  w.state, w.t, w.msg = "work", 0, A.short
  w.dur = A.time / max(0.2, sim.workSpeed(w, act, st))
end

local function finish(w)
  local S = sim.S
  local act = w.act
  local A = D.actions[act]
  local st = w.busy
  local n = w.batch or 1
  local color = "#ffffff"

  if A.rest then
    local m = traitMul(w, "restMult") * (1 + 0.15 * sim.up("coffeeUp")) * (st and (1 + 0.08 * (st.level - 1)) or 1)
    if act == "coffee" then m = m * traitMul(w, "coffeeMult") end
    w.energy = min(100, w.energy + (A.rest.energy or 0) * m)
    w.mood = min(100, w.mood + (A.rest.mood or 0) * m)
    emit({ kind = "pop", floor = w.floor, x = w.x, y = w.y, text = A.rest.energy and "бодрость!" or "ура!", color = "#a8f0ff" })
  else
    local drain = (3.2 + A.time * 0.35) * traitMul(w, "drain") * (1 - 0.08 * sim.up("storage")) / (1 + sim.cozy(w.floor) * 0.025)
    w.energy = max(0, w.energy - drain)
  end

  w.held = nil
  if A.outs then
    if random() < traitSum(w, "fail") then
      emit({ kind = "pop", floor = w.floor, x = w.x, y = w.y, text = "ой, уронил!", color = "#ff9a9a" })
      emit({ kind = "sound", name = "oops" })
    else
      if random() < traitSum(w, "double") then n = n * 2 end
      for _, g in ipairs(D.goodsOrder) do
        local q = A.outs[g]
        if q then
          S.stock[g] = S.stock[g] + q * n
          S.stats["made_" .. g] = (S.stats["made_" .. g] or 0) + q * n
          emit({ kind = "pop", floor = w.floor, x = w.x, y = w.y, text = "+" .. q * n .. " " .. D.goods[g].one, color = D.goods[g].color })
        end
      end
      emit({ kind = "sound", name = "pop" })
    end
  end

  if A.sell then
    local g = A.sell == "best" and bestSellable() or A.sell
    if g and S.stock[g] > 0 then
      local q = min(S.stock[g], 3 * (st and sim.batch(st) or 1))
      local total = floor(q * sim.price(g) * traitMul(w, "sellBonus") * (0.9 + w.skills.talk * 0.025))
      S.stock[g] = S.stock[g] - q
      gain(total)
      emit({ kind = "pop", floor = w.floor, x = w.x, y = w.y, text = "+" .. sim.money(total), color = "#9dff8a" })
      emit({ kind = "sound", name = "coin" })
    end
  elseif A.special == "subscribe" then
    local add = 0.9 * sim.priceMult() * (1 + 0.15 * ((st and st.level or 1) - 1)) * n
    S.subs = S.subs + add
    emit({ kind = "pop", floor = w.floor, x = w.x, y = w.y, text = string.format("+$%.1f/сек", add), color = "#9dff8a" })
    emit({ kind = "sound", name = "coin" })
  elseif A.special == "ship" or A.special == "launch" then
    local g = A.special == "ship" and "gift" or "rocket"
    local q = min(S.stock[g], (A.special == "ship" and 8 or 1) * (st and sim.batch(st) or 1))
    if q > 0 then
      local total = floor(q * sim.price(g) * (A.special == "ship" and 1.5 or 2) * traitMul(w, "sellBonus"))
      S.stock[g] = S.stock[g] - q
      gain(total)
      if A.special == "launch" then
        S.stats.launches = (S.stats.launches or 0) + q
        emit({ kind = "launch", floor = w.floor, x = st and st.x or w.x, y = st and st.y or w.y })
        toast("РАКЕТА ПОЛЕТЕЛА! " .. sim.money(total), "#ffe08a")
        emit({ kind = "sound", name = "fanfare" })
      else
        emit({ kind = "sound", name = "coin" })
      end
      emit({ kind = "pop", floor = w.floor, x = w.x, y = w.y, text = "+" .. sim.money(total), color = "#9dff8a" })
    end
  elseif A.special == "meeting" then
    S.boost = 25 + 3 * ((st and st.level or 1) - 1)
    for _, o in ipairs(S.workers) do o.mood = min(100, o.mood + 5) end
    toast("Планёрка! Вся фирма ускорилась.", "#ffd1f0")
  elseif A.special == "sweep" then
    S.floors[w.floor].clean = 30
    emit({ kind = "pop", floor = w.floor, x = w.x, y = w.y, text = "чисто!", color = "#d5f7ff" })
  end

  w.done = w.done + 1
  if not A.rest and A.special ~= "wait" then addXp(w, act, 1) end
  advance(w)
end

local function updateWorker(w, dt)
  -- настроение потихоньку тянется к норме
  if not traitHas(w, "moodKeep") then
    local target = 45 + min(30, sim.cozy(w.floor))
    w.mood = w.mood + (target - w.mood) * dt * 0.004
  else
    w.mood = max(w.mood, 70)
  end

  if w.state == "sleep" then
    w.t = w.t + dt
    w.msg = "уснул..."
    if w.t >= w.dur then
      w.energy = min(100, w.energy + 45)
      w.state = "idle"
    end
    return
  end

  if #w.route == 0 then
    w.msg = "что делать?"
    w.state = "idle"
    return
  end
  if w.energy <= 0 then
    sim.release(w)
    w.state, w.t, w.dur = "sleep", 0, 9
    w.mood = max(0, w.mood - 8)
    emit({ kind = "pop", floor = w.floor, x = w.x, y = w.y, text = "хр-р-р", color = "#b9c4ff" })
    return
  end

  if w.step > #w.route then w.step = 1 end
  local step = w.route[w.step]

  if w.state == "idle" then
    local A = D.actions[step.a]
    -- отдых пропускается, пока сотрудник бодр: туда даже не идём
    if A and A.rest and not restNeeded(w, A) then
      w.skipped = (w.skipped or 0) + 1
      if w.skipped <= #w.route then
        w.step = w.step % #w.route + 1
      else
        w.skipped = 0
        w.msg = "отдыхать рано"
        w.state, w.t, w.dur = "blocked", 0, 1
      end
      return
    end
    w.skipped = 0
    w.path = findPath(w.floor, floor(w.x + 0.5), floor(w.y + 0.5), step.x, step.y)
    w.state = "walk"
  end

  if w.state == "walk" then
    local dist = sim.walkSpeed(w) * dt
    while dist > 0 do
      local p = w.path and w.path[1]
      if not p then
        w.x, w.y = step.x, step.y
        begin(w, step)
        return
      end
      local dx, dy = p.x - w.x, p.y - w.y
      local d = math.sqrt(dx * dx + dy * dy)
      if dx ~= 0 or dy ~= 0 then w.dirx, w.diry = dx, dy end
      if d <= dist then
        w.x, w.y = p.x, p.y
        dist = dist - d
        table.remove(w.path, 1)
      else
        w.x, w.y = w.x + dx / d * dist, w.y + dy / d * dist
        dist = 0
      end
    end
    return
  end

  if w.state == "queue" then
    w.t = w.t + dt
    local st = sim.stationAt(w.floor, step.x, step.y)
    if not st or not st.user or st.user == w.id then
      begin(w, step)
    else
      local other = sim.workerById(st.user)
      if not other or other.busy ~= st then st.user = nil
      elseif w.t > 8 then advance(w) end
    end
    return
  end

  if w.state == "work" then
    w.t = w.t + dt
    if w.t >= w.dur then finish(w) end
    return
  end

  if w.state == "blocked" then
    w.t = w.t + dt
    if w.t >= w.dur then advance(w) end
  end
end

-- ---------------- заказы клиентов ----------------
local function producible()
  local r = { "contract" }
  local n = #sim.S.floors
  local by = { [2] = { "program", "app" }, [3] = { "design", "video" }, [4] = { "toy", "gift" }, [5] = { "invention" }, [6] = { "game" }, [7] = { "rocket" } }
  for i = 2, min(n, 7) do
    for _, g in ipairs(by[i]) do
      -- заказываем только то, что фирма уже хоть раз делала
      if (sim.S.stats["made_" .. g] or 0) > 0 then r[#r + 1] = g end
    end
  end
  return r
end

function sim.newOrder()
  local g = pick(producible())
  local made = sim.S.stats["made_" .. g] or 0
  local qty = max(3, min(floor(3 + made * 0.08), 80))
  if D.goods[g].price >= 1900 then qty = max(1, floor(qty / 8)) end
  qty = random(max(1, floor(qty * 0.7)), qty + 2)
  local clients = { "Бабушка Роза", "ООО «Пирожок»", "Кот Василий", "Школа №7", "Мэр города", "Пекарня «Булка»", "Космическое агентство", "Дядя Ержан" }
  sim.S.order = { client = pick(clients), good = g, qty = qty, reward = floor(qty * sim.price(g) * 2.2 + 50), left = 120 }
  emit({ kind = "sound", name = "ring" })
end

function sim.completeOrder()
  local S = sim.S
  local o = S.order
  if not o then return false end
  if S.stock[o.good] < o.qty then return false, "Пока не хватает товара." end
  S.stock[o.good] = S.stock[o.good] - o.qty
  gain(o.reward)
  S.order = false
  S.orderT = random(30, 60)
  S.stats.orders = (S.stats.orders or 0) + 1
  toast("Заказ выполнен! +" .. sim.money(o.reward), "#9dff8a")
  emit({ kind = "sound", name = "fanfare" })
  return true
end

-- ---------------- случайные события ----------------
local function payroll()
  local s = 0
  for _, w in ipairs(sim.S.workers) do s = s + sim.salary(w) end
  return s
end
sim.payroll = payroll

local events = {
  function(S) for _, w in ipairs(S.workers) do w.energy = min(100, w.energy + 35); w.mood = min(100, w.mood + 10) end
    return "Кто-то принёс пиццу! Все взбодрились.", "#ffd59a" end,
  function(S) S.promo = 25; return "Ваш ролик с котиком стал вирусным! Цены x2 на 25 секунд.", "#ff9ee5" end,
  function(S) local v = floor(50 + payroll() * 2 + #S.floors * 100); gain(v); return "Инвестор поверил в вас: +" .. sim.money(v), "#9dff8a" end,
  function(S) local low = 0
    for i = 1, #S.floors do if sim.cozy(i) < 5 then low = low + 1 end end
    if low > 0 then local v = min(floor(S.money * 0.05), 200 * low); S.money = S.money - v
      return "Проверка: на этаже неуютно! Штраф " .. sim.money(v) .. ". Поставь цветочки.", "#ff9a9a" end
    local v = 300 * #S.floors; gain(v); return "Проверка восхитилась уютом: премия " .. sim.money(v), "#9dff8a" end,
  function(S) if #S.workers == 0 then return nil end
    local w = pick(S.workers); w.energy = max(5, w.energy - 30)
    return w.name .. " полночи смотрел мультики и не выспался.", "#c3ccff" end,
  function(S) if #S.workers == 0 then return nil end
    local w = pick(S.workers); w.mood = 100; w.energy = 100
    return "У " .. w.name .. " день рождения! Настроение на максимум.", "#ffc7dd" end,
  function(S) S.inbox[#S.inbox + 1] = sim.candidate(min(4, 3 + (random() < 0.15 and 1 or 0)))
    while #S.inbox > 5 do table.remove(S.inbox, 1) end
    return "Редкий специалист прислал резюме!", "#9ecbff" end,
  function(S) S.stock.lead = S.stock.lead + 10 + 5 * #S.floors; return "Про фирму написали в газете: пришла куча заявок!", "#9ee0ff" end,
  function(S) S.boost = 30; return "Пятница! Все работают веселее 30 секунд.", "#ffe08a" end,
  function(S) if S.stock.contract < 5 then return nil end
    local n = floor(S.stock.contract * 0.2); S.stock.contract = S.stock.contract - n
    return "Офисный хомяк утащил договоры: -" .. n, "#ffb38a" end,
}

function sim.randomEvent()
  for _ = 1, 4 do
    local text, color = pick(events)(sim.S)
    if text then toast(text, color); emit({ kind = "sound", name = "ring" }); return end
  end
end

local function endDay()
  local S = sim.S
  S.day = S.day + 1
  local total = payroll()
  if #S.workers > 0 then
    if S.money >= total then
      S.money = S.money - total
      for _, w in ipairs(S.workers) do w.mood = min(100, w.mood + 4); w.unpaid = 0 end
      toast("День " .. S.day .. ". Зарплата выплачена: -" .. sim.money(total), "#dfe6ff")
    else
      S.money = 0
      local gone = {}
      for _, w in ipairs(S.workers) do
        w.mood = max(0, w.mood - 25)
        w.unpaid = (w.unpaid or 0) + 1
        if w.unpaid >= 3 then gone[#gone + 1] = w end
      end
      toast("Не хватило на зарплату! Сотрудники грустят.", "#ff9a9a")
      for _, w in ipairs(gone) do if #S.workers > 1 then sim.fire(w) end end
    end
  end
  -- интернет-магазин продаёт излишки
  local lv = sim.up("autosell")
  if lv > 0 then
    local sum = 0
    for _, g in ipairs(D.goodsOrder) do
      if g ~= "lead" and S.stock[g] > 20 then
        local q = floor((S.stock[g] - 20) * 0.1 * lv)
        S.stock[g] = S.stock[g] - q
        sum = sum + q * sim.price(g)
      end
    end
    if sum > 0 then gain(sum); toast("Интернет-магазин продал излишки: +" .. sim.money(sum), "#9dff8a") end
  end
end

-- ---------------- улучшения и цели ----------------
function sim.upCost(k)
  local U = D.upgrades[k]
  return floor(U.cost * U.grow ^ sim.up(k))
end
function sim.buyUpgrade(k)
  local S = sim.S
  local U = D.upgrades[k]
  if sim.up(k) >= U.max then return false, "Уже максимум." end
  local c = sim.upCost(k)
  if S.money < c then return false, "Не хватает " .. sim.money(c - S.money) .. "." end
  S.money = S.money - c
  S.up[k] = sim.up(k) + 1
  emit({ kind = "sound", name = "level" })
  return true
end

function sim.stat(name)
  local S = sim.S
  if name == "workers" then return #S.workers end
  if name == "floors" then return #S.floors end
  if name == "earned" then return S.earned end
  if name == "subs" then return S.subs end
  if name == "stars" then return S.stars end
  return S.stats[name] or 0
end

function sim.rank()
  local r = D.ranks[1][2]
  for _, x in ipairs(D.ranks) do if sim.S.earned >= x[1] then r = x[2] end end
  return r
end

function sim.city() return D.cities[(sim.S.stars % #D.cities) + 1] end
function sim.prestigeGain() return floor(math.sqrt(sim.S.earned / D.PRESTIGE_AT)) end
function sim.prestige()
  local gainStars = sim.prestigeGain()
  if gainStars < 1 then return false, "Сначала заработай " .. sim.money(D.PRESTIGE_AT) .. "." end
  local stars = sim.S.stars + gainStars
  local snd, mus, goal = sim.S.sound, sim.S.music, sim.S.goal
  sim.new(stars)
  sim.S.sound, sim.S.music = snd, mus
  sim.S.goal = goal                       -- цели не начинаются заново и награды не повторяются
  toast("Новый филиал: " .. sim.city() .. "! Звёзд: " .. stars .. " (+" .. stars * 25 .. "% к ценам)", "#ffe08a")
  emit({ kind = "sound", name = "fanfare" })
  return true
end

-- ---------------- главный шаг ----------------
function sim.update(dt)
  local S = sim.S
  S.clock = S.clock + dt
  S.dayT = S.dayT + dt
  if S.dayT >= D.DAY then S.dayT = S.dayT - D.DAY; endDay() end
  S.boost = max(0, S.boost - dt)
  S.promo = max(0, S.promo - dt)
  for _, F in ipairs(S.floors) do F.clean = max(0, F.clean - dt) end
  if S.subs > 0 then gain(S.subs * dt) end
  S.incomeT = (S.incomeT or 0) + dt
  if S.incomeT >= 5 then
    S.income = S.income * 0.7 + (S.accum or 0) / S.incomeT * 60 * 0.3
    S.accum, S.incomeT = 0, 0
  end

  for _, w in ipairs(S.workers) do updateWorker(w, dt) end

  S.inboxT = S.inboxT + dt
  if S.inboxT >= 30 then
    S.inboxT = 0
    if #S.inbox >= 4 then table.remove(S.inbox, 1) end
    S.inbox[#S.inbox + 1] = sim.candidate()
    emit({ kind = "resume" })
  end

  if S.order then
    S.order.left = S.order.left - dt
    if S.order.left <= 0 then
      toast("Клиент не дождался заказа...", "#ffb38a")
      S.order = false
      S.orderT = random(30, 60)
    end
  elseif (S.stats.made_contract or 0) >= 5 then
    S.orderT = S.orderT - dt
    if S.orderT <= 0 then sim.newOrder() end
  end

  if #S.workers >= 2 then
    S.eventT = S.eventT - dt
    if S.eventT <= 0 then
      S.eventT = random(80, 150)
      sim.randomEvent()
    end
  end

  local g = D.goals[S.goal]
  if g and sim.stat(g.stat) >= g.need then
    S.goal = S.goal + 1
    S.money = S.money + g.reward
    toast("Цель выполнена! Награда " .. sim.money(g.reward), "#ffe45e")
    emit({ kind = "sound", name = "fanfare" })
  end
end

-- ---------------- сохранение ----------------
local skip = { busy = true, path = true, user = true, held = true, state = true, t = true, dur = true, msg = true, batch = true, act = true, skipped = true }
local function ser(v, out)
  local t = type(v)
  if t == "number" then
    if math.type(v) == "integer" then out[#out + 1] = "i" .. v .. ";"
    elseif v ~= v or v == math.huge or v == -math.huge then out[#out + 1] = "i0;"
    else out[#out + 1] = "n" .. string.format("%.17g", v) .. ";" end
  elseif t == "string" then out[#out + 1] = "s" .. #v .. ":" .. v
  elseif t == "boolean" then out[#out + 1] = v and "T" or "F"
  elseif t == "table" then
    out[#out + 1] = "{"
    for k, x in pairs(v) do
      if not skip[k] then ser(k, out); ser(x, out) end
    end
    out[#out + 1] = "}"
  else out[#out + 1] = "F" end
end

local function des(s, i)
  local c = s:sub(i, i)
  if c == "i" or c == "n" then
    local e = s:find(";", i, true)
    local n = tonumber(s:sub(i + 1, e - 1))
    if n == nil then error("bad number") end
    return n, e + 1
  elseif c == "s" then
    local e = s:find(":", i, true)
    local len = tonumber(s:sub(i + 1, e - 1))
    return s:sub(e + 1, e + len), e + len + 1
  elseif c == "T" then return true, i + 1
  elseif c == "F" then return false, i + 1
  elseif c == "{" then
    local t = {}
    i = i + 1
    while s:sub(i, i) ~= "}" do
      if i > #s then error("обрыв сохранения") end
      local k, v
      k, i = des(s, i)
      v, i = des(s, i)
      t[k] = v
    end
    return t, i + 1
  end
  error("плохое сохранение")
end

function sim.serialize()
  local S = sim.S
  -- сырьё незаконченной работы возвращаем в копию склада, чтобы не пропало
  local stock = {}
  for g, n in pairs(S.stock) do stock[g] = n end
  for _, w in ipairs(S.workers) do
    if w.held then for g, n in pairs(w.held) do stock[g] = stock[g] + n end end
  end
  local real = S.stock
  S.stock = stock
  local out = {}
  ser(S, out)
  S.stock = real
  return table.concat(out)
end

function sim.deserialize(text)
  local ok, t = pcall(function() return (des(text, 1)) end)
  if not ok or type(t) ~= "table" or t.version ~= 1 then return false end
  sim.S = t
  t.stock = t.stock or {}
  t.order = t.order or false
  t.inbox = t.inbox or {}
  t.workers = t.workers or {}
  t.up = t.up or {}
  t.stats = t.stats or {}
  sim.stock0()
  for _, F in ipairs(t.floors) do F.stations = F.stations or {} end
  for _, w in ipairs(t.workers) do
    w.route = w.route or {}
    w.traits = w.traits or {}
    resetRuntime(w)
  end
  return true
end

return sim
