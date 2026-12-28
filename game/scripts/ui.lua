-- Интерфейс: верхняя строка, нижнее меню, одна боковая панель по запросу, кабинет найма.
-- Координаты — для окна 1600x900, дальше масштабируется.
local D = require("scripts/data")
local G_ = require("scripts/gen")
local GEOM = require("scripts/geom")
local sim = require("scripts/sim")
local V = require("scripts/view")

local U = {}
local floor, min, max, ceil, abs = math.floor, math.min, math.max, math.ceil, math.abs

local BG, CARD, CARD2, LINE = "#20242fee", "#2b303d", "#343a49", "#404759"
local TEXT, MUTED, DIM = "#e4e6eb", "#9aa2b2", "#6d7587"
local ACCENT, GOOD, BAD, GOLD = "#5f7fb0", "#6fa87c", "#b96a62", "#cfae6b"

local G                                   -- общее состояние из main.lua
local W, H, S = 1600, 900, 1
local slots, order = {}, { "bubbles", "top", "tools", "floors", "rotate", "side", "hint", "room_left", "room_right",
  "room_bottom", "toast", "modal" }
local toasts, pops = {}, {}

local money = sim.money

-- ====================================================================== детали
local function shade(hex, k)
  local c = Color(hex)
  if k < 0 then return Color(c.r * (1 + k), c.g * (1 + k), c.b * (1 + k), c.a) end
  return Color(c.r + (1 - c.r) * k, c.g + (1 - c.g) * k, c.b + (1 - c.b) * k, c.a)
end

local function panel(p, x, y, w, h, color, radius, border)
  local n = Panel.new()
  n.position, n.size = Vector2(x, y), Vector2(w, h)
  n.color = color or CARD
  n.corner_radius = radius or 8
  if border then n.border_color = border; n.border_width = 1.5 else n.border_width = 0 end
  p:add_child(n)
  return n
end

local function window(sl, anchor, x, y, w, h, color)
  local n = panel(sl.box, x, y, w, h, color or BG, 12, LINE)
  n.anchor = anchor
  sl.rects[#sl.rects + 1] = { a = anchor, x = x, y = y, w = w, h = h }
  return n
end

local function label(p, x, y, w, h, text, size, color, align)
  local n = Label.new()
  n.position, n.size = Vector2(x, y), Vector2(w, h)
  n.text = text
  n.font_size = size or 16
  n.font_color = color or TEXT
  n.outline = false
  n.horizontal_alignment = align or 0
  n.vertical_alignment = 1
  p:add_child(n)
  return n
end

local function para(p, x, y, w, h, text, size, color, align)
  local n = label(p, x, y, w, h, text, size, color, align)
  n.vertical_alignment = 0
  n.autowrap = true
  return n
end

local function button(p, x, y, w, h, text, color, fn, size, ink, align)
  local b = Button.new()
  b.position, b.size = Vector2(x, y), Vector2(w, h)
  b.text = text
  b.font_size = size or 15
  b.font_color = ink or TEXT
  b.color_normal = color or CARD2
  b.color_hover = shade(color or CARD2, 0.12)
  b.color_pressed = shade(color or CARD2, -0.18)
  b.border_color = shade(color or CARD2, 0.08)
  b.border_hover = "#8ea6cc"
  b.border_width = 1
  b.corner_radius = 8
  if align then b.horizontal_alignment = align end
  p:add_child(b)
  b:connect("pressed", function() G.queue(fn) end)
  return b
end

local function image(p, x, y, w, h, path, tint)
  local n = TextureRect.new()
  n.position, n.size = Vector2(x, y), Vector2(w, h)
  n.texture = path
  n.stretch_mode = 1
  if tint then n.modulate = Color(tint) end
  p:add_child(n)
  return n
end

local function bar(p, x, y, w, h, v, color)
  panel(p, x, y, w, h, "#1a1e27", h / 2)
  local f = panel(p, x, y, max(h, w * v), h, color, h / 2)
  local last = v
  return function(nv, c)
    nv = max(0, min(1, nv))
    if abs(nv - last) > 0.004 then last = nv; f.size = Vector2(max(h, w * nv), h) end
    if c then f.color = c end
  end
end

-- портрет из слоёв той же внешности, что и 3D-модель
local function portrait(p, x, y, w, h, look, bg)
  panel(p, x, y, w, h, bg or "#46506a", 8)
  local parts = {}
  for _, part in ipairs(G_.parts(look)) do if part.photo then parts[#parts + 1] = part end end
  table.sort(parts, function(a, b) return a.order < b.order end)
  for _, part in ipairs(parts) do image(p, x, y, w, h, "res://ui/face/" .. part.photo .. ".png", part.color) end
end

local function upd(sl, fn) sl.upd[#sl.upd + 1] = fn; fn() end
local function setText(n, t) if n.text ~= t then n.text = t end end
local function result(ok, err) if not ok and err then U.toast(err, BAD) else G.changed() end end

local function closeButton(p, w) button(p, w - 40, 8, 32, 30, "x", CARD2, function() G.cancel(true) end, 16) end
local function title(p, w, text, sub)
  label(p, 16, 8, w - 70, 28, text, 20)
  if sub then label(p, 16, 34, w - 32, 18, sub, 13, MUTED) end
  closeButton(p, w)
end

-- ====================================================================== уведомления
function U.toast(text, color)
  if #toasts > 0 and toasts[#toasts].text == text then toasts[#toasts].t = 0; return end
  toasts[#toasts + 1] = { text = text, color = color or TEXT, t = 0 }
  if #toasts > 3 then table.remove(toasts, 1) end
  if slots.toast then slots.toast.key = nil end
end

function U.pop(id, text, color)
  if #pops < 24 then pops[#pops + 1] = { id = id, text = text, color = color, t = 0 } end
end

-- ====================================================================== верхняя строка
local function buildTop(sl)
  local p = window(sl, 1, 0, 8, 1580, 52)
  local cash = label(p, 18, 0, 190, 52, "", 28, "#9fd3a8")
  local day = label(p, 214, 5, 150, 20, "", 14, TEXT)
  local dayBar = bar(p, 214, 32, 140, 8, 0, ACCENT)
  local lvl = label(p, 386, 5, 240, 20, "", 14, GOLD)
  local lvlBar = bar(p, 386, 32, 220, 8, 0, GOLD)
  local g = D.goals[sim.S.goal]
  panel(p, 646, 6, 626, 40, CARD, 8)
  label(p, 660, 6, 70, 40, "ЦЕЛЬ", 12, DIM)
  local gt = label(p, 712, 6, 470, 40, g and g.text or "Все цели выполнены. Ты легенда!", 15)
  label(p, 1186, 6, 76, 40, g and ("+" .. money(g.reward)) or "", 14, GOLD, 2)
  upd(sl, function()
    local s = sim.S
    setText(cash, money(s.money))
    cash.font_color = s.money < 0 and "#e29a92" or "#9fd3a8"
    setText(day, "День " .. s.day .. " · команда " .. #s.workers .. "/" .. sim.capacity())
    dayBar(s.dayT / D.DAY)
    local lo, hi = D.levels[s.level], D.levels[s.level + 1]
    setText(lvl, D.levelNames[s.level] .. " · ур. " .. s.level)
    lvlBar(hi and (s.rep - lo) / (hi - lo) or 1)
    if g and g.need > 1 then setText(gt, g.text .. "  (" .. floor(min(sim.goalStat(g.stat), g.need)) .. "/" .. g.need .. ")") end
  end)
  local names = { [0] = "II", "1x", "2x", "3x" }
  for i = 0, 3 do
    button(p, 1290 + i * 48, 10, 44, 32, names[i], G.speed == i and ACCENT or CARD2, function() G.speed = i end, 14)
  end
  button(p, 1490, 10, 80, 32, "Меню", CARD2, function() G.openPanel("menu") end, 14)
end

-- ====================================================================== нижнее меню
local TOOLS = { { "build", "Стройка" }, { "hire", "Найм" }, { "team", "Команда" }, { "orders", "Заказы" },
  { "stock", "Склад" }, { "firm", "Фирма" } }

local function badge(key)
  if key == "hire" then return #sim.S.candidates end
  if key == "team" then return #sim.S.raises end
  if key == "orders" then
    local n = 0
    for _, o in ipairs(sim.S.orders) do if not o.taken then n = n + 1 end end
    return n
  end
  return 0
end

local function buildTools(sl)
  local p = window(sl, 7, 0, -10, 852, 60)
  for i, t in ipairs(TOOLS) do
    local key, name = t[1], t[2]
    local n = badge(key)
    button(p, 8 + (i - 1) * 140, 8, 136, 44, n > 0 and (name .. "  " .. n) or name, G.panel == key and ACCENT or CARD2,
      function() if key == "hire" then G.openRoom() else G.openPanel(key) end end, 17)
  end
end

local function buildFloors(sl)
  local p = window(sl, 6, 10, -10, 220, 60)
  button(p, 8, 8, 44, 44, "<", CARD2, function() G.setFloor(V.floor - 1) end, 18)
  label(p, 56, 0, 108, 60, "Этаж " .. V.floor .. " из " .. #sim.S.floors, 15, TEXT, 1)
  button(p, 168, 8, 44, 44, ">", CARD2, function() G.setFloor(V.floor + 1) end, 18)
end

local function buildRotate(sl)
  local p = window(sl, 8, -10, -10, 220, 60)
  button(p, 8, 8, 44, 44, "<", CARD2, function() V.rotate(-1) end, 18)
  label(p, 56, 0, 108, 60, "Камера\nQ / E", 13, MUTED, 1)
  button(p, 168, 8, 44, 44, ">", CARD2, function() V.rotate(1) end, 18)
end

-- ====================================================================== боковая панель: стройка
local SW, SH = 400, 750
local PER_PAGE = 12

local function itemCard(p, x, y, id)
  local def = D.items[id]
  local locked = def.level > sim.S.level
  local sel = G.mode == "build" and G.placeId == id
  button(p, x, y, 120, 126, "", sel and ACCENT or CARD, function()
    if locked then U.toast("Откроется на уровне «" .. D.levelNames[def.level] .. "»", GOLD)
    else G.startBuild(id) end
  end)
  image(p, x + 8, y + 4, 104, 76, "res://ui/item_" .. id .. ".png", locked and "#5a5f6c" or nil)
  local name = para(p, x + 4, y + 80, 112, 28, def.name, 12, locked and DIM or TEXT, 1)
  name.line_spacing = 1.05
  local price = label(p, x + 4, y + 106, 112, 16, locked and ("ур. " .. def.level) or money(def.cost), 13, GOLD, 1)
  return price, def, locked
end

local BUILD_TABS = { { "work", "Работа" }, { "rest", "Отдых" }, { "decor", "Декор" }, { "floor", "Этаж и полы" } }

local function buildBuild(sl)
  local p = window(sl, 2, -10, 68, SW, SH)
  title(p, SW, "Стройка")
  local widths, x = { 76, 76, 76, 140 }, 12
  for i, t in ipairs(BUILD_TABS) do
    button(p, x, 46, widths[i], 32, t[2], G.buildTab == t[1] and ACCENT or CARD2,
      function() G.buildTab, G.buildPage = t[1], 1; G.cancel() end, 14)
    x = x + widths[i] + 3
  end
  if G.buildTab == "floor" then
    local F = sim.S.floors[V.floor]
    local w, h = sim.sizeOf(V.floor)
    panel(p, 12, 90, SW - 24, 118, CARD)
    label(p, 24, 96, 340, 22, "Этаж " .. V.floor .. ": " .. w .. " x " .. h .. " клеток", 16)
    local c = sim.expandCost(V.floor)
    button(p, 24, 122, SW - 48, 34, c and ("Расширить этаж · " .. money(c)) or "Этаж максимального размера", c and ACCENT or CARD2,
      function() result(sim.expand(V.floor)) end)
    local fc = sim.floorCost()
    button(p, 24, 162, SW - 48, 34, fc and ("Купить этаж " .. (#sim.S.floors + 1) .. " · " .. money(fc)) or "Все этажи куплены",
      fc and GOOD or CARD2, function() result(sim.buyFloor()); G.setFloor(#sim.S.floors) end)
    label(p, 16, 218, 360, 22, "Полы: выбери и красить по клеткам мышью", 14, MUTED)
    for i, key in ipairs(D.finishOrder) do
      local f = D.finishes[key]
      local y = 244 + (i - 1) * 66
      panel(p, 12, y, SW - 24, 60, (G.mode == "paint" and G.paintFin == key) and "#3c4a66" or CARD)
      image(p, 20, y + 6, 48, 48, "res://tex/floor_" .. key .. ".png")
      label(p, 78, y + 6, 160, 24, f.name, 15)
      label(p, 78, y + 32, 160, 20, money(f.cost) .. " за клетку", 12, MUTED)
      button(p, 222, y + 13, 70, 34, "Кисть", CARD2, function() G.startPaint(key) end, 13)
      button(p, 298, y + 13, 82, 34, "Весь этаж", CARD2, function() result(sim.paintAll(V.floor, key)) end, 13)
    end
    return
  end
  local list = D.itemOrder[G.buildTab]
  local pagesN = ceil(#list / PER_PAGE)
  G.buildPage = max(1, min(G.buildPage, pagesN))
  local prices = {}
  for i = 1, PER_PAGE do
    local id = list[(G.buildPage - 1) * PER_PAGE + i]
    if id then
      local cx, cy = 12 + ((i - 1) % 3) * 128, 88 + floor((i - 1) / 3) * 132
      prices[#prices + 1] = { itemCard(p, cx, cy, id) }
    end
  end
  if pagesN > 1 then
    button(p, 12, 620, 90, 30, "< назад", CARD2, function() G.buildPage = G.buildPage - 1; G.changed() end, 13)
    label(p, 108, 620, 184, 30, "стр. " .. G.buildPage .. " из " .. pagesN, 13, MUTED, 1)
    button(p, 298, 620, 90, 30, "дальше >", CARD2, function() G.buildPage = G.buildPage + 1; G.changed() end, 13)
  end
  panel(p, 12, 660, SW - 24, 78, CARD)
  local def = G.placeId and D.items[G.placeId]
  local text = "Выбери предмет и щёлкни по полу.\nЩелчок по мебели на этаже — улучшить, передвинуть или продать."
  if def then
    text = def.name .. ". " .. (def.desc or ("Уют +" .. (def.comfort or 0) .. " рядом."))
    if (def.power or 0) > 0 then text = text .. " Электричество " .. money(def.power) .. " в день." end
  end
  para(p, 22, 668, SW - 44, 64, text, 13, MUTED)
  upd(sl, function()
    for _, t in ipairs(prices) do
      local price, d, locked = table.unpack(t)
      if not locked then price.font_color = sim.S.money >= d.cost and GOLD or "#c4786f" end
    end
  end)
end

-- ====================================================================== команда и сотрудник
local function workerStatus(w)
  if w.state == "sleep" then return "спит от усталости", "#e29a92" end
  if #w.path == 0 then return "без маршрута", GOLD end
  if w.state == "walk" then return "идёт", MUTED end
  if w.state == "work" then return D.actions[w.act].name:lower(), "#9fd3a8" end
  return w.say or "думает", MUTED
end

local function moodColor(v) return v < 30 and BAD or v < 55 and GOLD or GOOD end

local function buildTeam(sl)
  local p = window(sl, 2, -10, 68, SW, SH)
  local list = sim.S.workers
  title(p, SW, "Команда", "Зарплаты в день: " .. money((sim.dailyCosts())))
  local y = 58
  for i = 1, min(2, #sim.S.raises) do
    local r = sim.S.raises[i]
    local w = sim.workerById(r.id)
    if w then
      panel(p, 12, y, SW - 24, 66, "#4a4232", 8, GOLD)
      para(p, 22, y + 6, 360, 22, w.name .. " просит " .. money(r.salary) .. " (сейчас " .. money(w.salary) .. ")", 14)
      button(p, 22, y + 30, 170, 28, "Дать прибавку", GOOD, function() sim.answerRaise(r, true); G.changed() end, 13)
      button(p, 200, y + 30, 170, 28, "Отказать", BAD, function() sim.answerRaise(r, false); G.changed() end, 13)
      y = y + 72
    end
  end
  if #list == 0 then
    para(p, 20, y + 10, 360, 80, "Пока никого. Нажми «Найм» внизу и пригласи кандидата на собеседование.", 15, MUTED)
    return
  end
  local per = floor((SH - y - 46) / 66)
  local pagesN = ceil(#list / per)
  G.teamPage = max(1, min(G.teamPage, pagesN))
  local rows = {}
  for i = 1, per do
    local w = list[(G.teamPage - 1) * per + i]
    if w then
      local ry = y + (i - 1) * 66
      button(p, 12, ry, SW - 24, 60, "", CARD, function() G.selectWorker(w) end)
      portrait(p, 18, ry + 4, 46, 52, w.look)
      label(p, 74, ry + 6, 170, 22, w.name, 15)
      local st = label(p, 74, ry + 30, 190, 20, "", 12, MUTED)
      label(p, 270, ry + 6, 50, 18, "силы", 11, DIM)
      local e = bar(p, 308, ry + 12, 68, 7, w.energy / 100, ACCENT)
      label(p, 270, ry + 32, 50, 18, "настр.", 11, DIM)
      local m = bar(p, 308, ry + 38, 68, 7, w.mood / 100, moodColor(w.mood))
      rows[#rows + 1] = function()
        local t, c = workerStatus(w)
        setText(st, "эт. " .. w.floor .. " · " .. t)
        st.font_color = c
        e(w.energy / 100)
        m(w.mood / 100, moodColor(w.mood))
      end
    end
  end
  if pagesN > 1 then
    button(p, 12, SH - 40, 90, 30, "< назад", CARD2, function() G.teamPage = G.teamPage - 1; G.changed() end, 13)
    label(p, 108, SH - 40, 184, 30, G.teamPage .. " / " .. pagesN, 13, MUTED, 1)
    button(p, 298, SH - 40, 90, 30, "дальше >", CARD2, function() G.teamPage = G.teamPage + 1; G.changed() end, 13)
  end
  upd(sl, function() for _, f in ipairs(rows) do f() end end)
end

local function buildWorker(sl)
  local w = sim.workerById(G.selW)
  if not w then return end
  local p = window(sl, 2, -10, 68, SW, SH)
  closeButton(p, SW)
  portrait(p, 14, 14, 112, 126, w.look)
  label(p, 138, 12, 200, 24, w.name, 19)
  label(p, 138, 36, 220, 18, w.surname .. " · " .. G_.speciesName(w.look):lower() .. ", " .. w.age, 13, MUTED)
  label(p, 138, 58, 220, 20, "Зарплата " .. money(w.salary) .. " в день", 13, GOLD)
  local st = label(p, 138, 80, 244, 18, "", 13, MUTED)
  label(p, 138, 102, 50, 16, "силы", 12, DIM)
  local e = bar(p, 196, 106, 180, 8, w.energy / 100, ACCENT)
  label(p, 138, 122, 58, 16, "настрой", 12, DIM)
  local m = bar(p, 196, 126, 180, 8, w.mood / 100, moodColor(w.mood))
  local y = 150
  for i, k in ipairs(D.skills) do
    local x = 14 + ((i - 1) % 2) * 188
    local yy = y + floor((i - 1) / 2) * 26
    label(p, x, yy, 100, 20, D.skillNames[k], 13, MUTED)
    bar(p, x + 100, yy + 7, 58, 7, w.skills[k] / 10, "#8f9fd0")
    label(p, x + 162, yy, 20, 20, tostring(w.skills[k]), 13, TEXT, 2)
  end
  y = 206
  for _, t in ipairs(w.traits) do
    local tr = D.traits[t]
    label(p, 14, y, 130, 18, tr.name, 13, tr.good and "#9fd3a8" or "#e0a49c")
    label(p, 146, y, 250, 18, tr.desc, 12, MUTED)
    y = y + 20
  end
  y = max(y + 6, 250)
  panel(p, 12, y, SW - 24, 1, LINE)
  -- «пройти мимо» показываем только для мест, где сотрудник нигде не останавливается
  local all, stops, used = sim.stops(w), {}, {}
  for _, st in ipairs(all) do if not st.skip then used[st.item.uid] = true end end
  for _, st in ipairs(all) do
    if not st.skip then stops[#stops + 1] = st
    elseif not used[st.item.uid] then used[st.item.uid] = true; stops[#stops + 1] = st end
  end
  label(p, 14, y + 6, 370, 22, #w.path == 0 and "Маршрут не задан" or
    ("Маршрут: " .. #w.path .. " кл., " .. (sim.isLoop(w.path) and "по кругу" or "туда и обратно")), 15)
  button(p, 14, y + 32, 244, 38, #w.path == 0 and "Нарисовать маршрут" or "Нарисовать заново", ACCENT,
    function() G.startDraw(w) end, 15)
  button(p, 264, y + 32, 122, 38, "Стереть", CARD2, function() sim.setPath(w, w.floor, {}); G.changed() end, 14)
  y = y + 78
  if #stops > 0 then
    label(p, 14, y, 372, 18, "Остановки (щелчок меняет дело):", 12, DIM)
    y = y + 22
  elseif #w.path > 0 then
    para(p, 14, y, 372, 40, "На маршруте нет ни одного рабочего места. Проведи его через кресла у столов.", 13, "#e0a49c")
  end
  local fit = floor((SH - 56 - y) / 34)
  for n, s in ipairs(stops) do
    if n > fit then
      label(p, 14, y, 372, 18, "…и ещё " .. (#stops - fit), 12, DIM)
      break
    end
    local def = D.items[s.item.id]
    local what = s.skip and "пройти мимо" or D.actions[s.act].name
    button(p, 14, y, 372, 30, n .. ".  " .. def.name .. " — " .. what, s.skip and CARD or CARD2,
      function() sim.cycleStop(w, s); G.changed() end, 13, s.skip and DIM or TEXT, 0)
    y = y + 34
  end
  button(p, 264, SH - 44, 122, 32, "Уволить", BAD,
    function() G.confirm("Уволить сотрудника " .. w.name .. "?", function() sim.fire(w); G.cancel(true) end) end, 13)
  local info = label(p, 14, SH - 44, 244, 32, "", 12, DIM)
  upd(sl, function()
    local t, c = workerStatus(w)
    setText(st, "эт. " .. w.floor .. " · " .. t)
    st.font_color = c
    e(w.energy / 100)
    m(w.mood / 100, moodColor(w.mood))
    local k = w.act and sim.speedOf(w, w.act) or nil
    setText(info, "сделано дел: " .. w.done .. (k and ("  ·  скорость " .. floor(k * 100) .. "%") or ""))
  end)
end

-- ====================================================================== предмет
local function findItem()
  for _, it in ipairs(sim.S.floors[V.floor].items) do if it.uid == G.selItem then return it end end
end

local function buildItem(sl)
  local it = findItem()
  if not it then return end
  local def = D.items[it.id]
  local p = window(sl, 2, -10, 68, SW, 420)
  title(p, SW, def.name, def.cat == "work" and ("уровень " .. it.level .. " из " .. D.MAX_ITEM_LEVEL) or nil)
  panel(p, 90, 62, 220, 170, CARD)
  image(p, 100, 66, 200, 164, "res://ui/item_" .. it.id .. ".png")
  local text = def.desc or ""
  if def.comfort and def.comfort > 0 then text = text .. " Уют +" .. def.comfort .. " тем, кто работает рядом." end
  if def.noise then text = text .. " Шумит." end
  if (def.power or 0) > 0 then text = text .. " Электричество: " .. money(def.power) .. " в день." end
  if def.acts then
    local t = {}
    for _, a in ipairs(def.acts) do t[#t + 1] = D.actions[a].name:lower() end
    text = text .. "\nЗдесь можно: " .. table.concat(t, ", ") .. "."
  end
  para(p, 16, 240, SW - 32, 70, text, 13, MUTED)
  local y = 314
  if it.broken then
    button(p, 14, y, SW - 28, 34, "Починить · " .. money(sim.repairCost(it)), BAD, function() result(sim.repair(it)) end)
    y = y + 40
  elseif def.cat == "work" and it.level < D.MAX_ITEM_LEVEL then
    button(p, 14, y, SW - 28, 34, "Улучшить · " .. money(sim.upgradeCost(it)) .. "  (+12% скорости)", GOOD,
      function() result(sim.upgradeItem(it)) end)
    y = y + 40
  end
  button(p, 14, y, 182, 34, "Передвинуть", CARD2, function() G.startMove(it) end)
  button(p, 204, y, 182, 34, "Продать · +" .. money(sim.refund(it)), CARD2,
    function() sim.sell(V.floor, it); G.cancel(true); G.changed() end)
end

-- ====================================================================== заказы, склад, фирма
local function buildOrders(sl)
  local p = window(sl, 2, -10, 68, SW, SH)
  title(p, SW, "Заказы клиентов", "Продажник сам несёт товар в принятые заказы")
  local y, shown = 58, 0
  local rows = {}
  for _, o in ipairs(sim.S.orders) do
    if shown >= 6 then break end
    shown = shown + 1
    local gd = D.goods[o.good]
    panel(p, 12, y, SW - 24, 102, o.taken and "#2f3a4e" or CARD, 8, o.taken and ACCENT or nil)
    label(p, 24, y + 6, 240, 22, o.firm, 15)
    label(p, 264, y + 6, 112, 22, money(o.reward), 16, GOLD, 2)
    local need = label(p, 24, y + 32, 350, 18, "", 13, MUTED)
    local pr = bar(p, 24, y + 56, SW - 48, 6, o.have / o.need, gd.color)
    if o.taken then
      button(p, 24, y + 68, 170, 28, "Отдать со склада", CARD2, function()
        if sim.deliver(o) == 0 then U.toast("На складе нет: " .. gd.one, BAD) end
        G.changed()
      end, 13)
      rows[#rows + 1] = function()
        setText(need, gd.name .. ": " .. o.have .. " из " .. o.need .. " · на складе " .. sim.S.stock[o.good] ..
          " · дней: " .. max(0, o.until_ - sim.S.day + 1))
        pr(o.have / o.need)
      end
    else
      button(p, 24, y + 68, 170, 28, "Принять", GOOD, function() result(sim.acceptOrder(o)) end, 13)
      button(p, 204, y + 68, 172, 28, "Не надо", CARD2, function() sim.rejectOrder(o); G.changed() end, 13)
      rows[#rows + 1] = function() setText(need, gd.name .. ": " .. o.need .. " шт. · срок " .. o.days .. " дн.") end
    end
    y = y + 108
  end
  if shown == 0 then
    para(p, 20, 70, 360, 60, "Пока предложений нет. Они приходят в конце дня, начиная со второго.", 15, MUTED)
  end
  upd(sl, function() for _, f in ipairs(rows) do f() end end)
end

local function buildStock(sl)
  local p = window(sl, 2, -10, 68, SW, SH)
  title(p, SW, "Склад и рынок", "Чем больше продаёшь одного, тем ниже цена")
  local rows = {}
  for i, g in ipairs(D.goodsOrder) do
    local gd = D.goods[g]
    local y = 58 + (i - 1) * 72
    panel(p, 12, y, SW - 24, 66, CARD)
    panel(p, 22, y + 12, 10, 10, gd.color, 5)
    label(p, 40, y + 6, 130, 22, gd.name, 15)
    local n = label(p, 170, y + 6, 60, 22, "", 18, TEXT, 2)
    local price = label(p, 22, y + 36, 130, 20, "", 13, GOLD)
    local demand = bar(p, 150, y + 43, 80, 6, 1, GOOD)
    local keep = label(p, 240, y + 40, 140, 18, "", 11, DIM, 1)
    button(p, 250, y + 8, 128, 30, sim.S.nosell[g] and "Не продавать" or "Продавать", sim.S.nosell[g] and CARD2 or "#3e5a48",
      function() sim.S.nosell[g] = not sim.S.nosell[g] or nil; G.changed() end, 13)
    rows[#rows + 1] = function()
      setText(n, tostring(sim.S.stock[g]))
      setText(price, money(sim.price(g)) .. " за штуку")
      local m = sim.S.market[g]
      demand(min(1, m), m < 0.55 and BAD or m < 0.8 and GOLD or GOOD)
      local k = sim.keep(g)
      setText(keep, k > 0 and ("запас для команды: " .. k) or "полоса — спрос")
    end
  end
  para(p, 16, 640, SW - 32, 90, "Продают за столом продаж. Запас, нужный коллегам для работы, продажник не трогает. " ..
    "Цена восстанавливается со временем; реклама и уровень фирмы расширяют рынок.", 13, MUTED)
  upd(sl, function() for _, f in ipairs(rows) do f() end end)
end

local function buildFirm(sl)
  local p = window(sl, 2, -10, 68, SW, SH)
  local s = sim.S
  title(p, SW, "Фирма")
  panel(p, 12, 46, SW - 24, 154, CARD)
  local r = s.history[#s.history]
  local sal, rent, power, interest = sim.dailyCosts()
  if r then
    label(p, 24, 52, 240, 20, "Итог дня " .. r.day, 14, MUTED)
    label(p, 250, 52, 126, 20, (r.profit >= 0 and "+" or "") .. money(r.profit), 17, r.profit >= 0 and "#9fd3a8" or "#e29a92", 2)
    local lines = { { "Продажи", r.sales }, { "Заказы", r.orders }, { "Подписки", r.subs }, { "Зарплаты", -r.salaries },
      { "Аренда и свет", -(r.rent + r.power) }, { "Налог и проценты", -(r.tax + r.interest) } }
    for i, l in ipairs(lines) do
      label(p, 24, 58 + i * 20, 220, 20, l[1], 13, MUTED)
      label(p, 250, 58 + i * 20, 126, 20, money(l[2]), 13, TEXT, 2)
    end
  else
    para(p, 24, 54, 352, 100, "Первый день ещё идёт. В конце дня платятся зарплаты (" .. money(sal) .. "), аренда (" ..
      money(rent) .. ") и электричество (" .. money(power) .. ").", 14, MUTED)
  end
  label(p, 16, 206, 200, 26, "Подписчиков: " .. s.subs .. "   Долг: " .. money(s.loan), 13, MUTED)
  button(p, 14, 236, 182, 30, "Взять кредит " .. money(sim.LOAN_STEP), CARD2, function() result(sim.takeLoan()) end, 13)
  button(p, 204, 236, 182, 30, "Вернуть " .. money(min(s.loan, sim.LOAN_STEP)), CARD2, function() result(sim.repay()) end, 13)
  label(p, 16, 274, 370, 22, "Развитие", 16)
  local costs = {}
  for i, k in ipairs(D.upgradeOrder) do
    local u = D.upgrades[k]
    local y = 300 + (i - 1) * 62
    panel(p, 12, y, SW - 24, 56, CARD)
    label(p, 22, y + 5, 240, 22, u.name .. "  " .. (s.up[k] or 0) .. "/" .. u.max, 14)
    label(p, 22, y + 30, 250, 18, u.desc, 12, MUTED)
    local c = sim.upCost(k)
    local b = button(p, 278, y + 12, 100, 32, c and money(c) or "макс.", c and ACCENT or CARD2,
      function() result(sim.buyUpgrade(k)) end, 14)
    if c then costs[#costs + 1] = { b, c } end
  end
  upd(sl, function() for _, t in ipairs(costs) do t[1].font_color = sim.S.money >= t[2] and TEXT or "#d9968e" end end)
end

local function buildMenu(sl)
  local p = window(sl, 2, -10, 68, SW, 430)
  title(p, SW, "Меню")
  button(p, 14, 54, 372, 36, "Звуки: " .. (sim.S.sound and "включены" or "выключены"), CARD2,
    function() sim.S.sound = not sim.S.sound; G.changed() end)
  button(p, 14, 96, 372, 36, "Музыка: " .. (sim.S.music and "включена" or "выключена"), CARD2,
    function() sim.S.music = not sim.S.music; G.changed() end)
  button(p, 14, 138, 372, 36, "Начать заново", BAD,
    function() G.confirm("Начать новую фирму? Текущая пропадёт.", function() G.newGame() end) end)
  para(p, 16, 188, 368, 230,
    "Управление\nЛевая кнопка — выбрать, поставить, рисовать маршрут\nПравая кнопка или Esc — отмена\nR — повернуть мебель\n" ..
    "Q / E — повернуть камеру\nКолесо — приблизить\nWASD или стрелки — двигать камеру\nПробел — пауза, 1-3 — скорость", 14, MUTED)
end

local SIDE = { build = buildBuild, team = buildTeam, orders = buildOrders, stock = buildStock, firm = buildFirm,
  menu = buildMenu, worker = buildWorker, item = buildItem }

-- ====================================================================== подсказка внизу
local function buildHint(sl)
  local text, buttons = nil, {}
  if G.mode == "build" then
    text = D.items[G.placeId].name .. ": щёлкни по полу. R — повернуть."
    buttons = { { "Повернуть", function() G.rotateItem() end }, { "Отмена", function() G.cancel() end } }
  elseif G.mode == "move" then
    text = "Куда передвинуть? R — повернуть."
    buttons = { { "Повернуть", function() G.rotateItem() end }, { "Отмена", function() G.cancel() end } }
  elseif G.mode == "paint" then
    text = "Веди по полу с зажатой кнопкой: " .. D.finishes[G.paintFin].name:lower() .. "."
    buttons = { { "Готово", function() G.cancel() end } }
  elseif G.mode == "draw" then
    text = #G.draw == 0 and "Щёлкай по столам по порядку или веди мышью по клеткам." or
      ("Клеток: " .. #G.draw .. ". Замкни на начало — будет круг.")
    buttons = { { "Готово", function() G.finishDraw() end, GOOD }, { "Шаг назад", function() G.undoDraw() end },
      { "Отмена", function() G.cancel() end } }
  else
    return
  end
  local bw = #buttons * 108
  local p = window(sl, 7, 0, -78, 760, 46)
  label(p, 16, 0, 736 - bw, 46, text, 14)
  for i, b in ipairs(buttons) do button(p, 752 - bw + (i - 1) * 108, 7, 102, 32, b[1], b[3] or CARD2, b[2], 14) end
end

-- ====================================================================== кабинет найма
local function buildRoomLeft(sl)
  local c = G.room
  local p = window(sl, 0, 14, 14, 420, 872)
  label(p, 16, 8, 300, 26, "Резюме", 19)
  for i, o in ipairs(sim.S.candidates) do
    if i > 6 then break end
    local x = 14 + (i - 1) * 66
    button(p, x, 40, 60, 68, "", o == c and ACCENT or CARD, function() G.openRoom(o) end)
    portrait(p, x + 4, 44, 52, 60, o.look)
  end
  if not c then return end
  portrait(p, 16, 120, 148, 166, c.look)
  label(p, 176, 122, 230, 24, c.name, 20)
  label(p, 176, 146, 230, 20, c.surname, 16)
  label(p, 176, 172, 230, 18, G_.speciesName(c.look) .. ", " .. c.age .. " лет", 13, MUTED)
  label(p, 176, 196, 230, 18, "Хочет: " .. money(c.ask) .. " в день", 14, GOLD)
  para(p, 176, 222, 232, 62, "«" .. c.about .. "»", 13, MUTED)
  label(p, 16, 296, 390, 20, "Навыки (как написано в резюме):", 13, DIM)
  for i, k in ipairs(D.skills) do
    local y = 320 + (i - 1) * 24
    local known = c.known[k]
    label(p, 16, y, 120, 20, D.skillNames[k], 14)
    bar(p, 140, y + 6, 170, 8, (known and c.skills[k] or c.claimed[k]) / 10,
      known and (c.skills[k] < c.claimed[k] and BAD or GOOD) or "#8f9fd0")
    label(p, 318, y, 90, 20, known and ("на деле " .. c.skills[k]) or tostring(c.claimed[k]), 13, known and TEXT or MUTED)
  end
  local y = 422
  label(p, 16, y, 390, 20, "Характер:", 13, DIM)
  y = y + 22
  for i, t in ipairs(c.traits) do
    local tr = D.traits[t]
    if c.known["trait" .. i] then
      label(p, 16, y, 150, 18, tr.name, 13, tr.good and "#9fd3a8" or "#e0a49c")
      label(p, 168, y, 244, 18, tr.desc, 12, MUTED)
    else
      label(p, 16, y, 390, 18, "??? — узнаешь на собеседовании", 13, DIM)
    end
    y = y + 20
  end
  y = y + 10
  label(p, 16, y, 390, 20, "Образование: " .. c.school, 13, MUTED)
  y = y + 28
  label(p, 16, y, 390, 20, "Опыт работы:", 13, DIM)
  y = y + 22
  if #c.jobs == 0 then
    label(p, 16, y, 390, 20, "без опыта", 13, MUTED); y = y + 24
  end
  for _, j in ipairs(c.jobs) do
    label(p, 16, y, 390, 18, j.from .. "–" .. j.to .. "  " .. j.title .. ", " .. j.firm, 13)
    para(p, 30, y + 19, 376, 34, j.did, 12, MUTED)
    y = y + 56
  end
  y = y + 4
  para(p, 16, y, 390, 36, "Увлечения: " .. c.hobby .. ".", 13, MUTED)
  para(p, 16, y + 40, 390, 36, "Мечта: " .. c.dream .. ".", 13, MUTED)
end

local function buildRoomRight(sl)
  local c = G.room
  local p = window(sl, 2, -14, 14, 380, 640)
  label(p, 16, 8, 250, 26, "Собеседование", 19)
  button(p, 252, 8, 114, 30, "В офис", CARD2, function() G.closeRoom() end, 14)
  if not c then
    para(p, 16, 60, 350, 120, "Резюме закончились. Новые приходят в конце дня — или их приносит кадровик.", 15, MUTED)
    return
  end
  local asked = 0
  for _ in pairs(c.asked) do asked = asked + 1 end
  local left = G_.QUESTION_LIMIT - asked
  label(p, 16, 42, 350, 20, "Можно задать вопросов: " .. max(0, left), 13, MUTED)
  for i, q in ipairs(G_.QUESTIONS) do
    local done = c.asked[q.id]
    button(p, 14, 68 + (i - 1) * 42, 352, 36, q.text, done and CARD or CARD2, function() G.roomAsk(q.id) end, 14,
      (done or left <= 0) and DIM or TEXT)
  end
  label(p, 16, 410, 350, 20, "Что выяснилось:", 13, DIM)
  local y = 434
  for i = max(1, #G.notes - 5), #G.notes do
    para(p, 16, y, 352, 34, G.notes[i], 13, TEXT)
    y = y + 34
  end
end

local function buildRoomBottom(sl)
  local c = G.room
  if not c then return end
  local p = window(sl, 7, 0, -14, 660, 212)
  label(p, 18, 8, 400, 22, c.name .. " · " .. G_.temperNames[c.temper], 13, DIM)
  para(p, 18, 34, 624, 72, G.say, 17)
  if G.hired then
    button(p, 180, 156, 300, 40, "Отлично! Вернуться в офис", GOOD, function() G.closeRoom(true) end, 16)
    return
  end
  panel(p, 14, 112, 632, 1, LINE)
  label(p, 18, 118, 300, 22, "Твоё предложение, в день:", 13, MUTED)
  button(p, 18, 156, 44, 40, "-", CARD2, function() G.offer = max(5, G.offer - 5); G.changed() end, 20)
  label(p, 68, 156, 96, 40, money(G.offer), 22, GOLD, 1)
  button(p, 170, 156, 44, 40, "+", CARD2, function() G.offer = G.offer + 5; G.changed() end, 20)
  button(p, 226, 156, 210, 40, "Нанять за " .. money(G.offer), GOOD, function() G.roomOffer() end, 16)
  button(p, 448, 156, 196, 40, "Отказать", BAD, function() G.roomReject() end, 15)
end

-- ====================================================================== окна поверх
local function buildModal(sl)
  local m = G.modal
  if not m then return end
  if m.kind == "welcome" then
    local p = window(sl, 4, 0, 0, 640, 440, "#232836f8")
    label(p, 30, 22, 580, 36, "Милый Офис", 30, TEXT, 1)
    para(p, 40, 72, 560, 50, "Маленькая комнатка, немного денег и большие планы. Сотрудники сами не знают, что делать — это решаешь ты.", 16, MUTED, 1)
    local steps = { "Стройка: расставь столы, как тебе нравится.", "Найм: позови кандидата в кабинет и расспроси его.",
      "Выбери сотрудника и нарисуй ему маршрут по клеткам.", "Цепочка: звонки, оформление, продажи. Дальше — больше." }
    for i, t in ipairs(steps) do
      panel(p, 50, 134 + (i - 1) * 54, 540, 44, CARD)
      label(p, 68, 134 + (i - 1) * 54, 30, 44, tostring(i), 20, GOLD)
      label(p, 104, 134 + (i - 1) * 54, 470, 44, t, 15)
    end
    button(p, 220, 368, 200, 46, "Начать", GOOD, function() G.modal = nil end, 18)
  elseif m.kind == "over" then
    local p = window(sl, 4, 0, 0, 520, 240, "#232836f8")
    label(p, 30, 24, 460, 36, "Фирма закрылась", 28, "#e29a92", 1)
    para(p, 40, 76, 440, 70, "Долги оказались слишком большими. Ничего: в следующий раз следи за зарплатами и спросом.", 16, MUTED, 1)
    button(p, 160, 170, 200, 44, "Начать заново", GOOD, function() G.newGame() end, 17)
  else
    local p = window(sl, 4, 0, 0, 480, 180, "#232836f8")
    para(p, 30, 30, 420, 60, m.text, 18, TEXT, 1)
    button(p, 60, 112, 170, 42, "Да", BAD, function() G.modal = nil; m.yes(); G.changed() end, 16)
    button(p, 250, 112, 170, 42, "Нет", CARD2, function() G.modal = nil end, 16)
  end
end

local function buildToast(sl)
  for i, t in ipairs(toasts) do
    local p = panel(sl.box, 0, (G.room and 14 or 68) + (i - 1) * 40, 560, 34, "#20242fee", 8, LINE)
    p.anchor = 1
    label(p, 12, 0, 536, 34, t.text, 14, t.color, 1)
  end
end

-- ====================================================================== над головами
local pool = {}
local function bubble(sl, i)
  local b = pool[i]
  if b then return b end
  b = {}
  b.panel = panel(sl.box, 0, 0, 10, 20, "#1d212bdd", 6)
  b.label = label(b.panel, 0, 0, 10, 20, "", 12, TEXT, 1)
  b.track = panel(sl.box, 0, 0, 36, 5, "#1d212bcc", 2)
  b.fill = panel(sl.box, 0, 0, 1, 5, GOOD, 2)
  pool[i] = b
  return b
end

local function updateBubbles(sl, dt)
  local used = 0
  local function show(x, y, text, color, progress)
    used = used + 1
    local b = bubble(sl, used)
    local has = text ~= nil
    b.panel.visible = has
    if has then
      local n = 0
      for _ in text:gmatch("[^\128-\191]") do n = n + 1 end
      local w = 12 + n * 6.6
      setText(b.label, text)
      b.label.font_color = color
      b.panel.position = Vector2(x - w / 2, y - 20)
      b.panel.size = Vector2(w, 20)
      b.label.size = Vector2(w, 20)
    end
    b.track.visible = progress ~= nil
    b.fill.visible = progress ~= nil
    if progress then
      b.track.position = Vector2(x - 18, y + 3)
      b.fill.position = Vector2(x - 18, y + 3)
      b.fill.size = Vector2(max(3, 36 * min(1, progress)), 5)
    end
  end
  if not G.room and not G.modal then
    local limit = G.panel and (W - SW - 30) or W
    for _, w in ipairs(sim.S.workers) do
      if w.floor == V.floor then
        local q = V.headScreen(w.id, 1.66)
        if q then
          local x, y = q.x / S, q.y / S
          if x > 0 and x < limit and y > 70 and y < H - 80 then
            local text, color = w.say, TEXT
            if not text and #w.path == 0 and w.state ~= "sleep" then text, color = "Жду маршрут", GOLD end
            if not text and G.selW == w.id then text = w.name end
            show(x, y, text, color, w.state == "work" and w.progress or nil)
          end
        end
      end
    end
    -- номера остановок выбранного или рисуемого маршрута
    local list = G.stopMarks
    if list then
      for _, m in ipairs(list) do
        local q = V.stopScreen(m.x, m.y)
        if q.x / S < limit then show(q.x / S, q.y / S + 8, m.text, GOLD, nil) end
      end
    end
    if G.hoverName then
      local mp = Input.get_mouse_position()
      show(mp.x / S, mp.y / S - 14, G.hoverName, TEXT, nil)
    end
    for i = #pops, 1, -1 do
      local o = pops[i]
      o.t = o.t + dt
      local q = V.headScreen(o.id, 1.86)
      if o.t > 1.3 or not q then table.remove(pops, i)
      elseif q.x / S < limit then show(q.x / S, q.y / S - o.t * 34, o.text, o.color, nil) end
    end
  end
  for i = used + 1, #pool do
    pool[i].panel.visible, pool[i].track.visible, pool[i].fill.visible = false, false, false
  end
end

-- ====================================================================== сборка
local BUILDERS = { top = buildTop, tools = buildTools, floors = buildFloors, rotate = buildRotate, hint = buildHint,
  room_left = buildRoomLeft, room_right = buildRoomRight, room_bottom = buildRoomBottom, toast = buildToast,
  modal = buildModal, side = function(sl) if SIDE[G.panel] then SIDE[G.panel](sl) end end }

local function sig(list, f)
  local t = {}
  for _, x in ipairs(list) do t[#t + 1] = f(x) end
  return table.concat(t, ",")
end

local function keyOf(name)
  local s = sim.S
  if name == "toast" then return sig(toasts, function(t) return t.text end) .. (G.room and "r" or "") end
  if name == "modal" then return tostring(G.modal) end
  if G.modal then return "hidden" end
  local room = name:sub(1, 5) == "room_"
  if room ~= (G.room ~= nil) then return "hidden" end
  local r = G.rev
  if name == "room_left" or name == "room_right" or name == "room_bottom" then
    return r .. "|" .. tostring(G.room and G.room.id) .. "|" .. #s.candidates .. "|" .. #G.notes .. "|" .. G.offer .. "|" .. tostring(G.hired)
  end
  if name == "top" then return r .. "|" .. G.speed .. "|" .. s.level .. "|" .. s.goal end
  if name == "tools" then return r .. "|" .. badge("hire") .. "," .. badge("team") .. "," .. badge("orders") .. "|" .. tostring(G.panel) end
  if name == "floors" then return r .. "|" .. V.floor .. "|" .. #s.floors end
  if name == "rotate" then return "1" end
  if name == "hint" then return r .. "|" .. G.mode .. "|" .. tostring(G.placeId) .. "|" .. (G.draw and #G.draw or 0) end
  -- боковая панель
  local k = r .. "|" .. tostring(G.panel) .. "|" .. V.floor
  local pn = G.panel
  if pn == "build" then return k .. "|" .. G.buildTab .. G.buildPage .. "|" .. s.level .. "|" .. tostring(G.placeId) .. "|" .. G.mode end
  if pn == "team" then return k .. "|" .. #s.workers .. "|" .. #s.raises .. "|" .. G.teamPage end
  if pn == "orders" then return k .. "|" .. sig(s.orders, function(o) return o.id .. (o.taken and "t" or "") end) end
  if pn == "firm" then return k .. "|" .. s.day .. "|" .. s.subs end
  if pn == "worker" then
    local w = sim.workerById(G.selW)
    if not w then return "none" end
    local t = { k, w.id, w.salary }
    for _, sk in ipairs(D.skills) do t[#t + 1] = w.skills[sk] end
    for _, st in ipairs(sim.stops(w)) do t[#t + 1] = st.item.uid .. (st.skip and "s" or st.act) end
    t[#t + 1] = #w.path
    return table.concat(t, "|")
  end
  if pn == "item" then
    local it = findItem()
    return k .. "|" .. (it and (it.uid .. ":" .. it.level .. tostring(it.broken)) or "none")
  end
  return k
end

local function rebuild(name)
  local sl = slots[name]
  if sl.holder then sl.holder:queue_free() end
  local b = Control.new()
  b.anchor = 9
  sl.node:add_child(b)
  sl.holder, sl.box = b, b
  sl.rects, sl.upd = {}, {}
  if sl.key ~= "hidden" then BUILDERS[name](sl) end
end

function U.init(root, state)
  G = state
  slots, toasts, pops, pool = {}, {}, {}, {}
  for _, name in ipairs(order) do
    local c = Control.new()
    c.anchor = 9
    root:add_child(c)
    slots[name] = { node = c, rects = {}, upd = {} }
  end
end

function U.resize(w, h, s) W, H, S = w / s, h / s, s end

function U.update(dt)
  for i = #toasts, 1, -1 do
    toasts[i].t = toasts[i].t + dt
    if toasts[i].t > 4.5 then table.remove(toasts, i) end
  end
  for _, name in ipairs(order) do
    if name ~= "bubbles" then
      local sl = slots[name]
      local k = keyOf(name)
      if k ~= sl.key then
        sl.key = k
        rebuild(name)
      else
        for _, f in ipairs(sl.upd) do f() end
      end
    end
  end
  local b = slots.bubbles
  if not b.box then b.box = b.node end
  updateBubbles(b, dt)
end

-- мышь (в пикселях окна) над какой-нибудь панелью?
function U.over(mouse)
  local mx, my = mouse.x / S, mouse.y / S
  if G.modal or G.room ~= nil then return true end
  for _, sl in pairs(slots) do
    for _, r in ipairs(sl.rects) do
      local ax, ay = (r.a % 3) * 0.5, floor(r.a / 3) * 0.5
      local x = W * ax + r.x - r.w * ax
      local y = H * ay + r.y - r.h * ay
      if mx >= x and my >= y and mx <= x + r.w and my <= y + r.h then return true end
    end
  end
  return false
end

return U
