-- Правила игры. Без функций движка: всё проверяется обычным Lua (tools/test_sim.lua).
-- Координаты — клетки этажа (0.5 м), центр клетки (i, j) = (i + 0.5, j + 0.5).
local D = require("scripts/data")
local G = require("scripts/gen")
local GEOM = require("scripts/geom")

local sim = {}
local floor, ceil, min, max, abs, rnd = math.floor, math.ceil, math.min, math.max, math.abs, math.random

sim.S = nil
sim.events = {}

local function ev(kind, t) t = t or {}; t.kind = kind; sim.events[#sim.events + 1] = t end
local function toast(text, color) ev("toast", { text = text, color = color }) end
local function sound(name) ev("sound", { name = name }) end
local function money(v)
  local neg = v < 0
  local s = tostring(floor(abs(v) + 0.5))
  s = s:reverse():gsub("(%d%d%d)", "%1 "):reverse():gsub("^ ", "")
  return (neg and "-$" or "$") .. s
end
sim.money = money

-- расстановка и маршруты меняются редко, а спрашивают о них каждый кадр: кэшируем до следующего изменения
local version = 0
local usersCache, stopsCache, keepCache = {}, setmetatable({}, { __mode = "k" }), {}
local NONE = {}
local function touch() version = version + 1 end

-- ====================================================================== геометрия
local footCache = {}
-- размеры предмета при повороте rot (0..3): W, H, клетки корпуса, клетка сотрудника
function sim.foot(id, rot)
  local key = id .. ":" .. rot
  local f = footCache[key]
  if f then return f end
  local g = GEOM[id]
  local w, d = g.w, g.d
  local function turn(c, r)
    if rot == 1 then return r, w - 1 - c
    elseif rot == 2 then return w - 1 - c, d - 1 - r
    elseif rot == 3 then return d - 1 - r, c end
    return c, r
  end
  f = { W = (rot % 2 == 1) and d or w, H = (rot % 2 == 1) and w or d, body = {} }
  for i, b in ipairs(g.body) do f.body[i] = { turn(b[1], b[2]) } end
  if g.use then f.use = { turn(g.use[1], g.use[2]) } end
  footCache[key] = f
  return f
end

-- клетка, на которой стоит/сидит сотрудник у предмета
function sim.useCell(it)
  local f = sim.foot(it.id, it.rot)
  if not f.use then return nil end
  return it.x + f.use[1], it.y + f.use[2]
end

function sim.sizeOf(f)
  local F = sim.S.floors[f]
  local s = D.sizes[F.size]
  return s[1], s[2]
end

sim.ENTRY = { x = 0, y = 5 }
local function reserved(x, y) return x == 0 and (y == 4 or y == 5) end

-- что стоит в клетке: предмет (корпус), ковёр
function sim.itemAt(f, x, y)
  local rug
  for _, it in ipairs(sim.S.floors[f].items) do
    local fp = sim.foot(it.id, it.rot)
    for _, b in ipairs(fp.body) do
      if it.x + b[1] == x and it.y + b[2] == y then
        if D.items[it.id].flat then rug = it else return it end
      end
    end
  end
  return rug
end

-- предметы, у которых рабочее место в этой клетке
function sim.usersAt(f, x, y)
  local c = usersCache[f]
  if not c or c.version ~= version then
    c = { version = version, map = {} }
    usersCache[f] = c
    for _, it in ipairs(sim.S.floors[f].items) do
      local ux, uy = sim.useCell(it)
      if ux then
        local k = uy * 1000 + ux
        c.map[k] = c.map[k] or {}
        table.insert(c.map[k], it)
      end
    end
  end
  return c.map[y * 1000 + x] or NONE
end

local function blockedMap(f, ignore)
  local W = sim.sizeOf(f)
  local m = {}
  for _, it in ipairs(sim.S.floors[f].items) do
    if it ~= ignore and not D.items[it.id].flat then
      for _, b in ipairs(sim.foot(it.id, it.rot).body) do m[(it.y + b[2]) * W + it.x + b[1]] = true end
    end
  end
  return m
end

function sim.walkable(f, x, y)
  local W, H = sim.sizeOf(f)
  if x < 0 or y < 0 or x >= W or y >= H then return false end
  local it = sim.itemAt(f, x, y)
  return it == nil or D.items[it.id].flat == true
end

function sim.canPlace(f, id, x, y, rot, ignore)
  local W, H = sim.sizeOf(f)
  local fp = sim.foot(id, rot)
  if x < 0 or y < 0 or x + fp.W > W or y + fp.H > H then return false, "Не помещается на этаже" end
  local flat = D.items[id].flat
  local mine = {}
  for _, b in ipairs(fp.body) do
    local cx, cy = x + b[1], y + b[2]
    if reserved(cx, cy) then return false, "Нельзя загораживать вход" end
    mine[cy * W + cx] = true
  end
  local ux, uy
  if fp.use then
    ux, uy = x + fp.use[1], y + fp.use[2]
    if ux < 0 or uy < 0 or ux >= W or uy >= H then return false, "Креслу не хватает места" end
    if reserved(ux, uy) then return false, "Нельзя загораживать вход" end
  end
  for _, it in ipairs(sim.S.floors[f].items) do
    if it ~= ignore then
      local other = D.items[it.id].flat
      local ofp = sim.foot(it.id, it.rot)
      if (flat and other) or (not flat and not other) then
        for _, b in ipairs(ofp.body) do
          if mine[(it.y + b[2]) * W + it.x + b[1]] then return false, "Здесь уже что-то стоит" end
        end
      end
      if not flat and ofp.use and mine[(it.y + ofp.use[2]) * W + it.x + ofp.use[1]] then
        return false, "Загораживает чьё-то рабочее место"
      end
      if ux and not other then
        for _, b in ipairs(ofp.body) do
          if it.x + b[1] == ux and it.y + b[2] == uy then return false, "Креслу мешает мебель" end
        end
      end
      if ux and ofp.use and it.x + ofp.use[1] == ux and it.y + ofp.use[2] == uy then
        return false, "Два кресла в одной клетке"
      end
    end
  end
  return true
end

-- кратчайший путь по свободным клеткам (без начальной клетки); nil, если не пройти
function sim.route(f, ax, ay, bx, by)
  local W, H = sim.sizeOf(f)
  if bx < 0 or by < 0 or bx >= W or by >= H then return nil end
  local m = blockedMap(f)
  if m[by * W + bx] then return nil end
  local start, goal = ay * W + ax, by * W + bx
  local from = { [start] = start }
  local q, head = { start }, 1
  while q[head] do
    local c = q[head]; head = head + 1
    if c == goal then break end
    local cx, cy = c % W, c // W
    local function try(nx, ny)
      if nx >= 0 and ny >= 0 and nx < W and ny < H then
        local n = ny * W + nx
        if not from[n] and not m[n] then from[n] = c; q[#q + 1] = n end
      end
    end
    try(cx + 1, cy); try(cx - 1, cy); try(cx, cy + 1); try(cx, cy - 1)
  end
  if not from[goal] then return nil end
  local r, c = {}, goal
  while c ~= start do
    table.insert(r, 1, { x = c % W, y = c // W })
    c = from[c]
  end
  return r
end

-- ====================================================================== новая игра
local function newFloor(finish) return { size = 1, items = {}, finish = finish or "oak", paint = {} } end

local function nextId()
  sim.S.nextId = sim.S.nextId + 1
  return sim.S.nextId
end

-- чтобы в команде и среди кандидатов не было тёзок
local function uniqueName(p)
  for _ = 1, 30 do
    local taken = false
    for _, list in ipairs({ sim.S.workers, sim.S.candidates }) do
      for _, o in ipairs(list) do if o ~= p and o.name == p.name then taken = true end end
    end
    if not taken then return end
    p.name, p.surname = G.petName(p.sex)
  end
end

local function addCandidate(bonus)
  local S = sim.S
  local c = G.candidate(nextId(), S.level, (S.up.hr or 0) + (bonus or 0))
  uniqueName(c)
  c.expires = S.day + 3
  S.candidates[#S.candidates + 1] = c
  return c
end

function sim.new()
  sim.events = {}
  touch()
  local S = {
    version = 2, money = D.START_MONEY, day = 1, dayT = 0, rep = 0, level = 1, goal = 1,
    floors = { newFloor() }, workers = {}, candidates = {}, stock = {}, market = {}, nosell = {},
    orders = {}, subs = 0, support = 0, loan = 0, up = {}, stats = {}, history = {}, raises = {},
    nextId = 0, boost = 0, audited = false, over = false,
    today = { sales = 0, orders = 0, subs = 0, spent = 0 },
    sound = true, music = true,
  }
  sim.S = S
  for _, g in ipairs(D.goodsOrder) do S.stock[g] = 0; S.market[g] = 1 end
  for _ = 1, 3 do addCandidate() end
  return S
end

-- ====================================================================== статистика, цели, уровень
local function stat(key, n)
  local S = sim.S
  S.stats[key] = (S.stats[key] or 0) + (n or 1)
end

function sim.goalStat(key)
  local S = sim.S
  if key == "workers" then return #S.workers end
  if key == "level" then return S.level end
  if key == "subs" then return S.subs end
  if key == "floors" then return #S.floors end
  if key == "size" then
    local m = 1
    for _, F in ipairs(S.floors) do m = max(m, F.size) end
    return m
  end
  local id = key:match("^item_(.+)$")
  if id then
    local n = 0
    for _, F in ipairs(S.floors) do
      for _, it in ipairs(F.items) do if it.id == id then n = n + 1 end end
    end
    return n
  end
  return S.stats[key] or 0
end

local function checkGoals()
  local S = sim.S
  local g = D.goals[S.goal]
  if g and sim.goalStat(g.stat) >= g.need then
    S.money = S.money + g.reward
    S.goal = S.goal + 1
    toast("Цель выполнена! +" .. money(g.reward), "#cfae6b")
    sound("fanfare")
  end
end

local function addRep(v)
  local S = sim.S
  S.rep = max(0, S.rep + v)
  while S.level < #D.levels and S.rep >= D.levels[S.level + 1] do
    S.level = S.level + 1
    toast("Новый уровень фирмы: " .. D.levelNames[S.level] .. "! В стройке появилось новое.", "#cfae6b")
    sound("level")
    ev("level")
  end
end

function sim.capacity()
  local caps, n = { 6, 10, 15, 22 }, 0
  for _, F in ipairs(sim.S.floors) do n = n + caps[F.size] end
  return n
end

-- ====================================================================== мебель
function sim.itemCost(id) return D.items[id].cost end

function sim.place(f, id, x, y, rot)
  local S, def = sim.S, D.items[id]
  if def.level > S.level then return nil, "Откроется на уровне «" .. D.levelNames[def.level] .. "»" end
  if S.money < def.cost then return nil, "Не хватает денег" end
  local ok, err = sim.canPlace(f, id, x, y, rot)
  if not ok then return nil, err end
  S.money = S.money - def.cost
  S.today.spent = S.today.spent + def.cost
  local it = { uid = nextId(), id = id, x = x, y = y, rot = rot, level = 1, broken = false }
  local items = S.floors[f].items
  items[#items + 1] = it
  touch()
  sound("place")
  return it
end

local function releaseItem(uid)
  for _, w in ipairs(sim.S.workers) do
    if w.item == uid then sim.stopWork(w) end
  end
end

function sim.move(f, it, x, y, rot)
  local ok, err = sim.canPlace(f, it.id, x, y, rot, it)
  if not ok then return false, err end
  releaseItem(it.uid)
  it.x, it.y, it.rot = x, y, rot
  touch()
  sound("place")
  return true
end

function sim.refund(it)
  local def = D.items[it.id]
  local paid = def.cost
  for l = 1, it.level - 1 do paid = paid + floor(def.cost * 0.8 * l) end
  return floor(paid * 0.6)
end

function sim.sell(f, it)
  local items = sim.S.floors[f].items
  for i, x in ipairs(items) do
    if x == it then
      releaseItem(it.uid)
      sim.S.money = sim.S.money + sim.refund(it)
      table.remove(items, i)
      touch()
      sound("coin")
      return true
    end
  end
  return false
end

function sim.upgradeCost(it) return floor(D.items[it.id].cost * 0.8 * it.level) end

function sim.upgradeItem(it)
  local S = sim.S
  if D.items[it.id].cat ~= "work" then return false, "Это нельзя улучшить" end
  if it.level >= D.MAX_ITEM_LEVEL then return false, "Уже максимум" end
  local c = sim.upgradeCost(it)
  if S.money < c then return false, "Не хватает денег" end
  S.money = S.money - c
  S.today.spent = S.today.spent + c
  it.level = it.level + 1
  sound("level")
  return true
end

function sim.repairCost(it) return max(20, floor(D.items[it.id].cost * 0.15)) end

function sim.repair(it)
  local S = sim.S
  local c = sim.repairCost(it)
  -- ремонт дают и в долг, иначе сломанный стол при пустой кассе остановил бы фирму навсегда
  if S.money - c < D.BANKRUPT / 2 then return false, "Долг слишком велик даже для ремонта" end
  S.money = S.money - c
  S.today.spent = S.today.spent + c
  it.broken = false
  sound("place")
  return true
end

-- ====================================================================== этажи и полы
function sim.expandCost(f) return D.expandCost[sim.S.floors[f].size] end

function sim.expand(f)
  local S, F = sim.S, sim.S.floors[f]
  local c = sim.expandCost(f)
  if not c then return false, "Этаж уже максимального размера" end
  if S.money < c then return false, "Не хватает денег" end
  local oldW = sim.sizeOf(f)
  S.money = S.money - c
  S.today.spent = S.today.spent + c
  F.size = F.size + 1
  touch()
  local W = sim.sizeOf(f)
  local paint = {}
  for k, v in pairs(F.paint) do paint[(k // oldW) * W + k % oldW] = v end
  F.paint = paint
  sound("fanfare")
  return true
end

function sim.floorCost() return D.floorCost[#sim.S.floors + 1] end

function sim.buyFloor()
  local S = sim.S
  local c = sim.floorCost()
  if not c then return false, "Здание больше не вырастет" end
  if S.money < c then return false, "Не хватает денег" end
  S.money = S.money - c
  S.today.spent = S.today.spent + c
  S.floors[#S.floors + 1] = newFloor(S.floors[1].finish)
  sound("fanfare")
  toast("Открыт этаж " .. #S.floors .. "!", "#cfae6b")
  return true
end

function sim.finishAt(f, x, y)
  local F = sim.S.floors[f]
  local W = sim.sizeOf(f)
  return F.paint[y * W + x] or F.finish
end

function sim.paint(f, x, y, finish)
  local S, F = sim.S, sim.S.floors[f]
  local W, H = sim.sizeOf(f)
  if x < 0 or y < 0 or x >= W or y >= H or sim.finishAt(f, x, y) == finish then return false end
  local c = D.finishes[finish].cost
  if S.money < c then return false, "Не хватает денег" end
  S.money = S.money - c
  S.today.spent = S.today.spent + c
  F.paint[y * W + x] = finish ~= F.finish and finish or nil
  return true
end

function sim.paintAll(f, finish)
  local S, F = sim.S, sim.S.floors[f]
  local W, H = sim.sizeOf(f)
  local n = 0
  for y = 0, H - 1 do
    for x = 0, W - 1 do if sim.finishAt(f, x, y) ~= finish then n = n + 1 end end
  end
  local c = n * D.finishes[finish].cost
  if S.money < c then return false, "Не хватает денег: нужно " .. money(c) end
  S.money = S.money - c
  S.today.spent = S.today.spent + c
  F.finish, F.paint = finish, {}
  sound("place")
  return true
end

-- ====================================================================== сотрудники
function sim.workerById(id)
  for _, w in ipairs(sim.S.workers) do if w.id == id then return w end end
end

local function say(w, text, t)
  w.say, w.sayT = text, t or 2.5
end

-- свободная клетка возле входа
local function spawnCell(f)
  local taken = {}
  for _, w in ipairs(sim.S.workers) do
    if w.floor == f and w.px then taken[floor(w.px) .. ":" .. floor(w.py)] = true end
  end
  local W, H = sim.sizeOf(f)
  for r = 1, W + H do
    for dy = -r, r do
      local dx = r - abs(dy)
      local x, y = sim.ENTRY.x + dx, sim.ENTRY.y + dy
      if dx >= 1 and y >= 0 and y < H and x < W and sim.walkable(f, x, y) and not taken[x .. ":" .. y]
        and #sim.usersAt(f, x, y) == 0 and (x + y) % 2 == 0 then
        return x, y
      end
    end
  end
  return sim.ENTRY.x, sim.ENTRY.y
end

function sim.stopWork(w)
  if w.held then
    for g, n in pairs(w.held) do sim.S.stock[g] = sim.S.stock[g] + n end
    w.held = nil
  end
  if w.state == "work" then w.state = "pause"; w.t = 0.5 end
  w.act, w.item = nil, nil
end

function sim.hire(c, salary, f)
  local S = sim.S
  if #S.workers >= sim.capacity() then return nil, "Нет мест. Расширь офис или купи этаж." end
  local w = {
    id = c.id, name = c.name, surname = c.surname, sex = c.sex, age = c.age, look = c.look, traits = c.traits,
    skills = c.skills, salary = salary, about = c.about, hobby = c.hobby, dream = c.dream, known = c.known,
    xp = {}, energy = 100, mood = 72, floor = f, state = "idle", path = {}, pidx = 1, pdir = 1, face = 0,
    unhappy = 0, days = 0, done = 0,
  }
  local x, y = spawnCell(f)
  w.px, w.py = x + 0.5, y + 0.5
  S.workers[#S.workers + 1] = w
  touch()
  for i, x2 in ipairs(S.candidates) do
    if x2 == c then table.remove(S.candidates, i) break end
  end
  stat("hired")
  sound("join")
  return w
end

function sim.dismiss(c)
  for i, x in ipairs(sim.S.candidates) do
    if x == c then table.remove(sim.S.candidates, i) break end
  end
end

function sim.fire(w)
  sim.stopWork(w)
  for i, x in ipairs(sim.S.workers) do
    if x == w then table.remove(sim.S.workers, i) break end
  end
  touch()
  for i = #sim.S.raises, 1, -1 do
    if sim.S.raises[i].id == w.id then table.remove(sim.S.raises, i) end
  end
  toast(w.name .. " " .. G.g("{ушёл|ушла}", w.sex) .. " из фирмы.", "#99a1b0")
end

function sim.isLoop(path)
  local n = #path
  if n < 2 then return true end
  local a, b = path[1], path[n]
  return n > 2 and abs(a.x - b.x) + abs(a.y - b.y) <= 1
end

-- остановки маршрута: у каких предметов и что делает сотрудник
function sim.stops(w)
  local cached = stopsCache[w]
  if cached and cached.version == version and cached.floor == w.floor and cached.path == w.path then return cached.list end
  local r = {}
  for i, c in ipairs(w.path) do
    for _, it in ipairs(sim.usersAt(w.floor, c.x, c.y)) do
      local acts = D.items[it.id].acts
      if acts then
        local act = c.act
        local ok = false
        for _, a in ipairs(acts) do if a == act then ok = true end end
        r[#r + 1] = { i = i, item = it, acts = acts, act = ok and act or acts[1], skip = c.act == "skip" }
      end
    end
  end
  stopsCache[w] = { version = version, floor = w.floor, path = w.path, list = r }
  return r
end

-- щелчок по остановке: следующее дело предмета или «пройти мимо»
function sim.cycleStop(w, stop)
  local c = w.path[stop.i]
  if stop.skip then c.act = nil
  else
    local k = 1
    for i, a in ipairs(stop.acts) do if a == stop.act then k = i end end
    c.act = stop.acts[k + 1] or "skip"
  end
  touch()
  if w.act then sim.stopWork(w) end
end

-- задать маршрут: cells — список соседних клеток, нарисованных игроком
function sim.setPath(w, f, cells)
  sim.stopWork(w)
  local path = {}
  for i = 1, min(#cells, D.MAX_PATH) do path[i] = { x = cells[i].x, y = cells[i].y, act = cells[i].act } end
  if w.floor ~= f then
    w.floor = nil
    local x, y = spawnCell(f)
    w.floor, w.px, w.py = f, x + 0.5, y + 0.5
  end
  w.path, w.pidx, w.pdir = path, 1, 1
  touch()
  w.go, w.tx, w.ty = nil, nil, nil
  if #path == 0 then w.state = "idle"; return true end
  local sx, sy = floor(w.px), floor(w.py)
  local first = path[1]
  if sx == first.x and sy == first.y then
    w.go = {}
  else
    w.go = sim.route(f, sx, sy, first.x, first.y)
    if not w.go then
      w.px, w.py = first.x + 0.5, first.y + 0.5
      w.go = {}
    end
  end
  w.state, w.t = "walk", 0
  w.tx, w.ty = floor(w.px) + 0.5, floor(w.py) + 0.5
  stat("paths")
  sound("click")
  return true
end

-- ====================================================================== скорость работы
local function has(w, key)
  for _, t in ipairs(w.traits) do if t == key then return D.traits[t] end end
end

local function traitValue(w, field, default)
  local v = default
  for _, t in ipairs(w.traits) do
    local x = D.traits[t][field]
    if x then v = v * x end
  end
  return v
end

-- уют и шум вокруг клетки
function sim.ambience(f, x, y, own)
  local comfort, noise, shield, printer = 0, 0, 0, false
  for _, it in ipairs(sim.S.floors[f].items) do
    local def = D.items[it.id]
    local fp = sim.foot(it.id, it.rot)
    local dist = max(abs(it.x + (fp.W - 1) / 2 - x), abs(it.y + (fp.H - 1) / 2 - y))
    if def.comfort and dist <= 6 then comfort = comfort + def.comfort end
    if def.noise and it ~= own and dist <= 4 then noise = noise + def.noise end
    if it.id == "partition" and dist <= 2.5 then shield = shield + 2 end
    if it.id == "printer" and dist <= 4 and not it.broken then printer = true end
  end
  return min(30, comfort), max(0, noise - shield), printer
end

local function aura(f, self)
  local v = 0
  for _, w in ipairs(sim.S.workers) do
    if w ~= self and w.floor == f then
      for _, t in ipairs(w.traits) do v = v + (D.traits[t].aura or 0) end
    end
  end
  return max(-0.15, min(0.2, v))
end

function sim.speedOf(w, act, it)
  local S, A = sim.S, D.actions[act]
  local k = 1
  if A.skill then k = 0.55 + w.skills[A.skill] * 0.095 end
  if it then k = k * (1 + 0.12 * (it.level - 1)) end
  k = k * (1 + 0.06 * (S.up.tools or 0))
  k = k * (0.72 + w.mood / 220)
  if w.energy < 20 then k = k * 0.65 end
  local x, y = floor(w.px), floor(w.py)
  local comfort, noise, printer = sim.ambience(w.floor, x, y, it)
  k = k * (1 + comfort / 200)
  if A.quiet then
    noise = noise * traitValue(w, "noise", 1)
    k = k * max(0.65, 1 - noise * 0.045)
  end
  if act == "papers" and printer then k = k * 1.25 end
  k = k * (1 + aura(w.floor, w))
  if S.boost > 0 then k = k * 1.2 end
  return k, comfort, noise, printer
end

-- ====================================================================== рынок, склад, заказы
function sim.price(g)
  local S = sim.S
  return D.goods[g].price * S.market[g] * (1 + 0.06 * (S.up.brand or 0))
end

function sim.marketCap(g)
  local S = sim.S
  return D.goods[g].cap * (1 + 0.2 * (S.up.ads or 0)) * (1 + 0.15 * (S.level - 1))
end

-- сколько штук продажник оставляет на складе: запас для тех, кто из этого работает
function sim.keep(g)
  if keepCache.version ~= version then
    keepCache = { version = version }
    for _, w in ipairs(sim.S.workers) do
      for _, s in ipairs(sim.stops(w)) do
        local ins = not s.skip and D.actions[s.act].ins
        for good, n in pairs(ins or NONE) do keepCache[good] = max(keepCache[good] or 0, n * 2) end
      end
    end
  end
  return keepCache[g] or 0
end

local function earn(v, kind)
  local S = sim.S
  S.money = S.money + v
  S.today[kind] = S.today[kind] + v
  stat("earned", v)
end

local function completeOrder(o)
  local S = sim.S
  earn(o.reward, "orders")
  addRep(o.reward / 40)
  stat("orders")
  for i, x in ipairs(S.orders) do
    if x == o then table.remove(S.orders, i) break end
  end
  toast("Заказ " .. o.firm .. " выполнен! +" .. money(o.reward), "#cfae6b")
  sound("fanfare")
end

-- отдать товар со склада в принятый заказ
function sim.deliver(o, limit)
  local S = sim.S
  local n = min(limit or o.need, o.need - o.have, S.stock[o.good])
  if n <= 0 then return 0 end
  S.stock[o.good] = S.stock[o.good] - n
  o.have = o.have + n
  if o.have >= o.need then completeOrder(o) end
  return n
end

local function doSell(w, it)
  local S = sim.S
  local talk = w.skills.talk
  local units = 1 + (talk >= 5 and 1 or 0) + (talk >= 8 and 1 or 0) + (it and it.level >= 3 and 1 or 0)
  local active = {}
  for _, o in ipairs(S.orders) do if o.taken then active[#active + 1] = o end end
  table.sort(active, function(a, b) return a.until_ < b.until_ end)
  for _, o in ipairs(active) do
    local n = sim.deliver(o, units)
    if n > 0 then return "в заказ " .. n .. " " .. D.goods[o.good].one end
  end
  local total, sold, what = 0, 0, nil
  for _ = 1, units do
    local best, bv = nil, 0
    for _, g in ipairs(D.goodsOrder) do
      if not S.nosell[g] and S.stock[g] > sim.keep(g) and sim.price(g) > bv then best, bv = g, sim.price(g) end
    end
    if not best then break end
    local p = bv * (0.85 + talk * 0.03) * traitValue(w, "sell", 1)
    S.stock[best] = S.stock[best] - 1
    S.market[best] = max(0.25, S.market[best] - 0.4 / sim.marketCap(best))
    total = total + p
    sold = sold + 1
    what = best
    stat("sold_" .. best)
    addRep(D.goods[best].price / 25)
  end
  if sold == 0 then return nil end
  total = floor(total + 0.5)
  earn(total, "sales")
  sound("coin")
  return "+" .. money(total), what
end

local ORDER_N = { lead = { 12, 25 }, contract = { 4, 9 }, design = { 3, 6 }, module = { 3, 6 }, campaign = { 2, 4 },
  site = { 2, 4 }, app = { 2, 3 }, game = { 1, 2 } }
local MAKER = { lead = "phone", contract = "papers", design = "design", module = "dev", campaign = "marketing",
  site = "dev", app = "testlab", game = "studio" }

local function newOrder()
  local S = sim.S
  local can = {}
  for _, g in ipairs(D.goodsOrder) do
    if (S.stats["made_" .. g] or 0) > 0 then can[#can + 1] = g end
  end
  if #can == 0 then can = { "lead", "contract" } end
  -- чаще заказывают то, что дороже
  local g = can[max(rnd(#can), rnd(#can))]
  local n = rnd(ORDER_N[g][1], ORDER_N[g][2])
  n = floor(n * (1 + 0.25 * (S.level - 1)) + 0.5)
  local reward = floor(n * D.goods[g].price * (1.4 + rnd() * 0.4) / 10) * 10
  local days = rnd(2, 3) + (n > 8 and 1 or 0)
  S.orders[#S.orders + 1] = { id = nextId(), firm = G.company(), good = g, need = n, have = 0, reward = reward,
    days = days, expires = S.day + 2, taken = false }
end

function sim.acceptOrder(o)
  local n = 0
  for _, x in ipairs(sim.S.orders) do if x.taken then n = n + 1 end end
  if n >= 3 then return false, "Сразу можно вести не больше трёх заказов" end
  o.taken = true
  o.until_ = sim.S.day + o.days
  sound("click")
  return true
end

function sim.rejectOrder(o)
  for i, x in ipairs(sim.S.orders) do
    if x == o then table.remove(sim.S.orders, i) break end
  end
end

-- ====================================================================== покупки
function sim.upCost(k)
  local u = D.upgrades[k]
  local n = sim.S.up[k] or 0
  if n >= u.max then return nil end
  return floor(u.cost * u.grow ^ n)
end

function sim.buyUpgrade(k)
  local S = sim.S
  local c = sim.upCost(k)
  if not c then return false, "Уже максимум" end
  if S.money < c then return false, "Не хватает денег" end
  S.money = S.money - c
  S.today.spent = S.today.spent + c
  S.up[k] = (S.up[k] or 0) + 1
  sound("level")
  return true
end

sim.LOAN_STEP = 2000
function sim.loanLimit() return 2000 + 4000 * (sim.S.level - 1) end

function sim.takeLoan()
  local S = sim.S
  if S.loan + sim.LOAN_STEP > sim.loanLimit() then return false, "Банк больше не даёт" end
  S.loan = S.loan + sim.LOAN_STEP
  S.money = S.money + sim.LOAN_STEP
  sound("coin")
  return true
end

function sim.repay()
  local S = sim.S
  local v = min(S.loan, sim.LOAN_STEP)
  if v <= 0 then return false end
  if S.money < v then return false, "Не хватает денег" end
  S.loan = S.loan - v
  S.money = S.money - v
  sound("coin")
  return true
end

-- ====================================================================== работа
local function need(ins)
  for _, g in ipairs(D.goodsOrder) do
    if ins[g] and sim.S.stock[g] < ins[g] then return g end
  end
end

local function busy(it, w)
  for _, o in ipairs(sim.S.workers) do
    if o ~= w and o.item == it.uid then return true end
  end
  return false
end

-- попробовать начать дело; false — пройти дальше
local function startAct(w, stop)
  local S, act, it = sim.S, stop.act, stop.item
  local A = D.actions[act]
  if it.broken then say(w, "Сломано!", 2); return false end
  if A.rest then
    local r = A.rest
    local tired = r.energy and w.energy < 100 - r.energy * 0.7
    local sad = r.mood and r.mood >= 8 and w.mood < 68 - (r.energy and 10 or 0)
    if not (tired or sad) then return false end
  end
  if busy(it, w) then say(w, "Занято", 1.5); return false end
  if A.ins then
    local g = need(A.ins)
    if g then say(w, "Нет: " .. D.goods[g].one, 2); return false end
    w.held = {}
    for g2, n in pairs(A.ins) do S.stock[g2] = S.stock[g2] - n; w.held[g2] = n end
  end
  if act == "sell" then
    local any = false
    for _, o in ipairs(S.orders) do if o.taken and S.stock[o.good] > 0 then any = true end end
    for _, g in ipairs(D.goodsOrder) do if not S.nosell[g] and S.stock[g] > sim.keep(g) then any = true end end
    if not any then say(w, "Нечего продавать", 2); return false end
  end
  if act == "support" and S.subs == 0 then say(w, "Нет подписчиков", 2); return false end
  w.state, w.act, w.item, w.progress = "work", act, it.uid, 0
  w.dur = A.time / sim.speedOf(w, act, it)
  local ux, uy = sim.useCell(it)
  w.px, w.py = ux + 0.5, uy + 0.5
  if act == "call" or act == "support" then ev("ring", { id = w.id }) end
  return true
end

local function gainXp(w, skill, amount)
  if not skill or w.skills[skill] >= 10 then return end
  w.xp[skill] = (w.xp[skill] or 0) + amount * traitValue(w, "xp", 1) * (1 + 0.3 * (sim.S.up.training or 0))
  local goal = 6 + w.skills[skill] * 4
  if w.xp[skill] >= goal then
    w.xp[skill] = w.xp[skill] - goal
    w.skills[skill] = w.skills[skill] + 1
    say(w, D.skillNames[skill] .. " +1", 3)
    ev("pop", { id = w.id, text = D.skillNames[skill] .. " +1", color = "#cfae6b" })
  end
end

local function itemByUid(f, uid)
  for _, it in ipairs(sim.S.floors[f].items) do if it.uid == uid then return it end end
end

local function finishAct(w)
  local S, act = sim.S, w.act
  local A = D.actions[act]
  local it = itemByUid(w.floor, w.item)
  w.held = nil
  w.act, w.item = nil, nil
  w.done = w.done + 1
  if A.rest then
    local r = A.rest
    w.energy = min(100, w.energy + (r.energy or 0))
    w.mood = min(100, w.mood + (r.mood or 0))
    if r.cost then S.money = S.money - r.cost; S.today.spent = S.today.spent + r.cost end
    return
  end
  gainXp(w, A.skill, A.time / 5)
  local fail = 0
  for _, t in ipairs(w.traits) do fail = fail + (D.traits[t].fail or 0) end
  if fail > 0 and rnd() < fail then
    say(w, "Ой, испортил" .. (w.sex == "f" and "а" or ""), 2.5)
    ev("pop", { id = w.id, text = "брак", color = "#d38379" })
    return
  end
  if A.outs then
    local mult = 1
    for _, t in ipairs(w.traits) do if D.traits[t].double and rnd() < D.traits[t].double then mult = 2 end end
    for g, n in pairs(A.outs) do
      n = n * mult
      if act == "call" and w.skills.talk >= 7 and rnd() < 0.5 then n = n + 1 end
      S.stock[g] = S.stock[g] + n
      stat("made_" .. g, n)
      ev("pop", { id = w.id, text = "+" .. n .. " " .. D.goods[g].one, color = D.goods[g].color })
    end
    sound("pop")
  end
  if A.special == "sell" then
    local text = doSell(w, it)
    if text then ev("pop", { id = w.id, text = text, color = "#7fb68b" }) end
  elseif A.special == "promote" then
    addRep(14)
    for _, g in ipairs(D.goodsOrder) do S.market[g] = min(1.3, S.market[g] + 0.15) end
    ev("pop", { id = w.id, text = "О фирме говорят!", color = "#cfae6b" })
  elseif A.special == "deploy" then
    S.subs = S.subs + 1
    addRep(6)
    ev("pop", { id = w.id, text = "+1 подписчик", color = "#8f9fe0" })
    sound("coin")
  elseif A.special == "support" then
    S.support = S.support + 1
    addRep(0.5)
    ev("pop", { id = w.id, text = "помог", color = "#7fb68b" })
  elseif A.special == "meeting" then
    S.boost = 30 + w.skills.talk * 3 + (it and it.level * 5 or 0)
    ev("pop", { id = w.id, text = "Все ускорились!", color = "#cfae6b" })
    sound("level")
  elseif A.special == "recruit" then
    if #S.candidates < 6 then
      addCandidate(1)
      ev("pop", { id = w.id, text = "новое резюме", color = "#7fb0d8" })
      sound("ring")
    else
      ev("pop", { id = w.id, text = "резюме некуда класть", color = "#99a1b0" })
    end
  elseif A.special == "audit" then
    S.audited = true
    ev("pop", { id = w.id, text = "налог меньше", color = "#7fb68b" })
  end
end

local function advance(w)
  local n = #w.path
  if n <= 1 then w.pidx = 1; return end
  if sim.isLoop(w.path) then
    w.pidx = w.pidx % n + 1
  else
    if w.pidx + w.pdir < 1 or w.pidx + w.pdir > n then w.pdir = -w.pdir end
    w.pidx = w.pidx + w.pdir
  end
end

-- идти к следующей клетке маршрута
local function goNext(w)
  advance(w)
  local c = w.path[w.pidx]
  local x, y = floor(w.px), floor(w.py)
  -- мебель переставили прямо на маршрут: обходим и идём к следующей свободной клетке
  local tries = 0
  while not sim.walkable(w.floor, c.x, c.y) and tries < #w.path do
    advance(w)
    c = w.path[w.pidx]
    tries = tries + 1
  end
  if not sim.walkable(w.floor, c.x, c.y) then
    w.state, w.t = "blocked", 2
    say(w, "Путь перегорожен", 3)
    return
  end
  if abs(c.x - x) + abs(c.y - y) > 1 then
    local r = sim.route(w.floor, x, y, c.x, c.y)
    if not r then
      w.state, w.t = "blocked", 2
      say(w, "Не могу пройти", 3)
      return
    end
    local first = table.remove(r, 1)
    w.go = r
    c = first
  end
  w.state = "walk"
  w.tx, w.ty = c.x + 0.5, c.y + 0.5
end

local function atCell(w)
  local x, y = floor(w.px), floor(w.py)
  if w.go then
    local c = table.remove(w.go, 1)
    if c then
      if not sim.walkable(w.floor, c.x, c.y) then
        sim.setPath(w, w.floor, w.path)
        return
      end
      w.tx, w.ty = c.x + 0.5, c.y + 0.5
      w.state = "walk"
      return
    end
    w.go = nil
  end
  for _, stop in ipairs(sim.stops(w)) do
    if stop.i == w.pidx and not stop.skip and startAct(w, stop) then return end
  end
  if #w.path <= 1 then
    w.state, w.t = "pause", 1.5
    if #sim.usersAt(w.floor, x, y) == 0 then say(w, "Тут нечего делать", 2) end
    return
  end
  goNext(w)
end

local function updateWorker(w, dt)
  local S = sim.S
  if w.sayT and w.sayT > 0 then
    w.sayT = w.sayT - dt
    if w.sayT <= 0 then w.say = nil end
  end
  if w.energy <= 0 and w.state ~= "sleep" then
    sim.stopWork(w)
    w.state, w.t = "sleep", 9
    say(w, "Zzz…", 9)
    w.mood = max(0, w.mood - 6)
  end
  if w.state == "sleep" then
    w.t = w.t - dt
    w.energy = w.energy + dt * 4
    if w.t <= 0 then
      if w.go then w.state = "walk"
      elseif #w.path > 0 then w.state, w.t = "pause", 0.2
      else w.state = "idle" end
    end
    return
  end

  -- настроение тянется к тому, насколько тут приятно
  local comfort, noise = sim.ambience(w.floor, floor(w.px), floor(w.py))
  local target = 52 + comfort * 1.3 - noise * 2 - (w.energy < 25 and 18 or 0)
  target = max(5, min(95, target))
  local rate = 0.006
  if target < w.mood then rate = rate * traitValue(w, "mood", 1) end
  w.mood = w.mood + (target - w.mood) * rate * dt

  local drain = traitValue(w, "drain", 1) * max(0.3, 1 - 0.08 * (S.up.chairs or 0))
  if w.state == "walk" then
    w.energy = max(0, w.energy - 0.35 * drain * dt)
    if not w.tx then w.tx, w.ty = floor(w.px) + 0.5, floor(w.py) + 0.5 end
    local speed = D.WALK / D.TILE * traitValue(w, "walk", 1) * (1 + 0.08 * (S.up.shoes or 0))
    local left = speed * dt
    local dx, dy = w.tx - w.px, w.ty - w.py
    local dist = math.sqrt(dx * dx + dy * dy)
    if dist > 0.001 then w.face = math.atan(dx, dy) end
    if dist <= left then
      w.px, w.py = w.tx, w.ty
      atCell(w)
    else
      w.px, w.py = w.px + dx / dist * left, w.py + dy / dist * left
    end
  elseif w.state == "work" then
    local A = D.actions[w.act]
    if not A.rest then w.energy = max(0, w.energy - 1.25 * drain * dt) end
    w.progress = w.progress + dt / w.dur
    if w.progress >= 1 then
      finishAct(w)
      w.state, w.t = "pause", 0.25
    end
  elseif w.state == "pause" or w.state == "blocked" then
    w.t = w.t - dt
    if w.t <= 0 then
      if #w.path == 0 then w.state = "idle"
      elseif w.state == "blocked" then goNext(w)
      elseif #w.path <= 1 then
        local c = w.path[1]
        if abs(w.px - c.x - 0.5) + abs(w.py - c.y - 0.5) > 0.1 then sim.setPath(w, w.floor, w.path)
        else atCell(w) end
      else goNext(w) end
    end
  else
    w.state = "idle"
  end
end

-- ====================================================================== конец дня
function sim.dailyCosts()
  local S = sim.S
  local salaries, tiles, power = 0, 0, 0
  for _, w in ipairs(S.workers) do salaries = salaries + w.salary end
  for f, F in ipairs(S.floors) do
    local W, H = sim.sizeOf(f)
    tiles = tiles + W * H
    for _, it in ipairs(F.items) do power = power + (D.items[it.id].power or 0) end
  end
  return salaries, floor(tiles * D.RENT_TILE + 0.5), power, ceil(S.loan * 0.015)
end

function sim.fairSalary(w)
  local sum, best = 0, 0
  for _, k in ipairs(D.skills) do sum = sum + w.skills[k]; best = max(best, w.skills[k]) end
  local v = 16 + sum * 1.7 + best * 2.2
  return floor(v * traitValue(w, "salary", 1))
end

function sim.answerRaise(r, yes)
  local S = sim.S
  for i, x in ipairs(S.raises) do if x == r then table.remove(S.raises, i) break end end
  local w = sim.workerById(r.id)
  if not w then return end
  if yes then
    w.salary = r.salary
    w.mood = min(100, w.mood + 15)
    say(w, "Спасибо!", 3)
  else
    w.mood = max(0, w.mood - 25)
    say(w, "Жаль…", 3)
  end
end

local function endDay()
  local S = sim.S
  -- подписки
  if S.subs > 0 then
    local care = min(1, S.support / S.subs)
    local lost = 0
    for _ = 1, S.subs do if rnd() < max(0.01, 0.12 - care * 0.4) then lost = lost + 1 end end
    if lost > 0 then S.subs = S.subs - lost; toast("Отписались: " .. lost .. ". Поможет техподдержка.", "#d38379") end
    local v = S.subs * 28
    earn(v, "subs")
  end
  local salaries, rent, power, interest = sim.dailyCosts()
  local income = S.today.sales + S.today.orders + S.today.subs
  local base = income - salaries - rent - power - interest
  local tax = base > 0 and floor(base * D.TAX * (S.audited and 0.5 or 1)) or 0
  S.money = S.money - salaries - rent - power - interest - tax
  local rep = { day = S.day, sales = S.today.sales, orders = S.today.orders, subs = S.today.subs, salaries = salaries,
    rent = rent, power = power, tax = tax, interest = interest, spent = S.today.spent,
    profit = income - salaries - rent - power - interest - tax, money = S.money }
  S.history[#S.history + 1] = rep
  while #S.history > 14 do table.remove(S.history, 1) end
  ev("report", { report = rep })

  S.day = S.day + 1
  S.today = { sales = 0, orders = 0, subs = 0, spent = 0 }
  S.audited, S.support = false, 0

  if S.money < D.BANKRUPT then S.over = true; ev("over"); return end
  if S.money < 0 then toast("Денег меньше нуля! Продавай больше или возьми кредит.", "#d38379") end

  -- люди
  for i = #S.workers, 1, -1 do
    local w = S.workers[i]
    w.days = w.days + 1
    w.energy = 100
    w.mood = min(100, w.mood + 6)
    if S.money < 0 then w.mood = max(0, w.mood - 12) end
    if w.mood < 24 then
      w.unhappy = w.unhappy + 1
      if w.unhappy >= 2 then sim.fire(w)
      else toast(w.name .. " на грани увольнения: настроение совсем плохое.", "#d38379") end
    else w.unhappy = 0 end
  end
  for _, w in ipairs(S.workers) do
    local fair = sim.fairSalary(w)
    local asked = false
    for _, r in ipairs(S.raises) do if r.id == w.id then asked = true end end
    if not asked and w.days >= 3 and fair > w.salary * 1.15 and rnd() < 0.2 * traitValue(w, "raise", 1) then
      S.raises[#S.raises + 1] = { id = w.id, salary = floor((w.salary + fair) / 2) + 2 }
      toast(w.name .. " просит прибавку (открой «Команда»).", "#cfae6b")
      sound("ring")
    end
  end

  -- поломки
  for _, F in ipairs(S.floors) do
    for _, it in ipairs(F.items) do
      local def = D.items[it.id]
      if def.cat == "work" and not it.broken and S.day > 4 and rnd() < 0.018 / it.level then
        it.broken = true
        releaseItem(it.uid)
        toast("Сломалось: " .. def.name .. ". Щёлкни по нему и почини.", "#d38379")
      end
    end
  end

  -- кандидаты и заказы
  for i = #S.candidates, 1, -1 do
    if S.candidates[i].expires <= S.day then table.remove(S.candidates, i) end
  end
  local want = 2 + rnd(1, 2)
  local added = 0
  while #S.candidates < want and added < 2 do addCandidate(); added = added + 1 end
  if added > 0 then toast("Пришли новые резюме: " .. added, "#7fb0d8") end

  for i = #S.orders, 1, -1 do
    local o = S.orders[i]
    if o.taken and S.day > o.until_ then
      addRep(-o.reward / 80)
      toast("Заказ " .. o.firm .. " сорван. Репутация упала.", "#d38379")
      table.remove(S.orders, i)
    elseif not o.taken and S.day > o.expires then
      table.remove(S.orders, i)
    end
  end
  local offers = 0
  for _, o in ipairs(S.orders) do if not o.taken then offers = offers + 1 end end
  if S.day >= 2 and offers < 3 then newOrder() end
end

-- ====================================================================== шаг времени
function sim.update(dt)
  local S = sim.S
  if S.over then return end
  S.dayT = S.dayT + dt
  if S.boost > 0 then S.boost = max(0, S.boost - dt) end
  for _, g in ipairs(D.goodsOrder) do S.market[g] = S.market[g] + (1 - S.market[g]) * dt / D.DAY end
  for _, w in ipairs(S.workers) do updateWorker(w, dt) end
  if S.dayT >= D.DAY then
    S.dayT = S.dayT - D.DAY
    endDay()
  end
  checkGoals()
end

-- ====================================================================== сохранение
local skip = { say = true, sayT = true }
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
      if i > #s then error("обрыв") end
      local k, v
      k, i = des(s, i)
      v, i = des(s, i)
      t[k] = v
    end
    return t, i + 1
  end
  error("мусор в сохранении")
end

function sim.serialize()
  local out = {}
  ser(sim.S, out)
  return table.concat(out)
end

function sim.deserialize(text)
  local ok, t = pcall(function() return (des(text, 1)) end)
  if not ok or type(t) ~= "table" or t.version ~= 2 then return false end
  sim.S = t
  sim.events = {}
  touch()
  for _, k in ipairs({ "orders", "workers", "candidates", "history", "raises", "up", "stats", "nosell" }) do t[k] = t[k] or {} end
  for _, F in ipairs(t.floors) do F.items = F.items or {}; F.paint = F.paint or {} end
  for _, w in ipairs(t.workers) do
    w.path = w.path or {}
    w.traits = w.traits or {}
    w.xp = w.xp or {}
    w.known = w.known or {}
  end
  for _, c in ipairs(t.candidates) do
    c.known = c.known or {}; c.asked = c.asked or {}; c.jobs = c.jobs or {}
  end
  -- сохранения из версии с людьми: команда и кандидаты превращаются в зверят, прогресс остаётся
  for _, list in ipairs({ t.workers, t.candidates }) do
    for _, p in ipairs(list) do
      if not (p.look and p.look.species) then
        p.look = G.look(p.sex, p.age)
        p.name, p.surname = G.petName(p.sex)
        uniqueName(p)
      end
    end
  end
  return true
end

return sim
