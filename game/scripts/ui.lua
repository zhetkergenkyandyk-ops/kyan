-- Милый Офис: весь интерфейс (панели, резюме, магазин, маршруты). Координаты — для экрана 1600x900.
local D = require("scripts/data")
local sim = require("scripts/sim")
local V = require("scripts/view")
local U = {}
local floor, min, max, ceil = math.floor, math.min, math.max, math.ceil

local G                 -- общее состояние из main.lua (режим, выбранный сотрудник…)
local W, H, S = 1600, 900, 1
local slots, order = {}, { "overlay", "goal", "floors", "stock", "order", "top", "right", "card", "popup", "hint", "toast", "modal" }
local toasts = {}
local bars = {}
local building          -- какая часть интерфейса сейчас строится

local INK, SOFT = "#4a3b52", "#8a7b94"
local PAPER, CARD, LINE = "#fffaf3", "#f6ecf0", "#e7d3df"
local PINK, MINT, BLUE, YELLOW, GREY, RED = "#ff85ab", "#6fcf9f", "#6fb2ff", "#ffcf5c", "#d8d2de", "#ff8080"
U.money = sim.money

-- ---------------- мелкие детали ----------------
local function shade(hex, k)
  local c = Color(hex)
  if k < 0 then return Color(c.r * (1 + k), c.g * (1 + k), c.b * (1 + k), c.a) end
  return Color(c.r + (1 - c.r) * k, c.g + (1 - c.g) * k, c.b + (1 - c.b) * k, c.a)
end

local function panel(p, x, y, w, h, color, radius, border)
  local n = Panel.new()
  n.position, n.size = Vector2(x, y), Vector2(w, h)
  n.color = color or PAPER
  n.corner_radius = radius or 14
  if border then n.border_color = border; n.border_width = 2 else n.border_width = 0 end
  p:add_child(n)
  return n
end
-- панель верхнего уровня: запоминаем прямоугольник, чтобы клики не проваливались в офис
local function window(slot, anchor, x, y, w, h, color, radius, border)
  local n = panel(slot.box, x, y, w, h, color or PAPER, radius or 18, border or LINE)
  n.anchor = anchor
  slot.rects[#slot.rects + 1] = { a = anchor, x = x, y = y, w = w, h = h }
  return n
end
local function label(p, x, y, w, h, txt, size, color, align)
  local n = Label.new()
  n.position, n.size = Vector2(x, y), Vector2(w, h)
  n.text = txt
  n.font_size = size or 18
  n.font_color = color or INK
  n.outline = false
  n.horizontal_alignment = align or 0
  n.vertical_alignment = 1
  p:add_child(n)
  return n
end
local function para(p, x, y, w, h, txt, size, color)
  local n = label(p, x, y, w, h, txt, size, color)
  n.vertical_alignment = 0
  n.autowrap = true
  return n
end
local function button(p, x, y, w, h, txt, color, fn, size, ink)
  local b = Button.new()
  b.position, b.size = Vector2(x, y), Vector2(w, h)
  b.text = txt
  b.font_size = size or 17
  b.font_color = ink or INK
  b.color_normal = color
  b.color_hover = shade(color, 0.3)
  b.color_pressed = shade(color, -0.15)
  b.border_color = shade(color, -0.18)
  b.border_hover = PINK
  b.border_width = 1.5
  b.corner_radius = 10
  p:add_child(b)
  local owner = building
  b:connect("pressed", function()
    -- движок не заслоняет кнопки окном поверх них, поэтому проверяем сами
    if (G.modal and owner ~= "modal") or (G.choose and owner ~= "popup" and owner ~= "modal") then return end
    G.queue(fn)
  end)
  return b
end
local function rect(p, x, y, w, h, color)
  local n = ColorRect.new()
  n.position, n.size = Vector2(x, y), Vector2(max(0, w), h)
  n.color = color
  p:add_child(n)
  return n
end
local function bar(p, x, y, w, h, value, color)
  panel(p, x, y, w, h, "#eadfe6", h / 2)
  local f = panel(p, x, y, max(h, w * value), h, color, h / 2)
  local last = value
  return function(v)
    v = max(0, min(1, v))
    if math.abs(v - last) > 0.005 then last = v; f.size = Vector2(max(h, w * v), h) end
  end
end

local function upd(slot, fn) slot.upd[#slot.upd + 1] = fn; fn() end
local function setText(n, t) if n.text ~= t then n.text = t end end
local function setDisabled(b, v) v = v and true or false; if b.disabled ~= v then b.disabled = v end end

local function result(ok, err)
  if not ok and err then U.toast(err, "#ffb0a0"); G.sound("oops") end
  if ok then G.changed() end
end

local function workerState(w)
  if w.state == "sleep" then return "спит от усталости", RED end
  if #w.route == 0 then return "стоит без маршрута", "#d68a00" end
  if w.state == "walk" then return "идёт", SOFT end
  if w.state == "work" then return w.msg or "работает", "#2f9a6a" end
  return w.msg or "думает", "#d0605a"
end

local function traitNames(t)
  local r = {}
  for _, k in ipairs(t) do r[#r + 1] = D.traits[k].name end
  return table.concat(r, ", ")
end

local function skillLine(c)
  local s = c.skills
  return "Болт " .. s.talk .. "   Аккур " .. s.tidy .. "   Ум " .. s.brain .. "   Творч " .. s.art .. "   Ноги " .. c.speed
end

local function actionChain(a)
  local A = D.actions[a]
  local parts = {}
  if A.ins then
    for _, g in ipairs(D.goodsOrder) do if A.ins[g] then parts[#parts + 1] = A.ins[g] .. " " .. D.goods[g].one end end
    parts = { table.concat(parts, " + ") }
  end
  local left = parts[1] or ""
  local right = ""
  if A.outs then
    for g, q in pairs(A.outs) do right = q .. " " .. D.goods[g].one end
  elseif A.sell and A.sell ~= "best" then right = sim.money(sim.price(A.sell)) .. " за штуку"
  elseif A.sell then right = "деньги"
  elseif A.special == "subscribe" then right = "доход в секунду"
  elseif A.special == "ship" or A.special == "launch" then right = "деньги"
  elseif A.special == "meeting" then right = "ускорение всем"
  elseif A.special == "sweep" then right = "уют на этаже"
  elseif A.rest then
    local r = {}
    if A.rest.energy then r[#r + 1] = "энергия" end
    if A.rest.mood then r[#r + 1] = "настроение" end
    if A.rest.cost then r[#r + 1] = "-$" .. A.rest.cost end
    right = table.concat(r, ", ")
  end
  if left ~= "" then return left .. "  ->  " .. right end
  return right
end

-- ---------------- уведомления ----------------
function U.toast(txt, color)
  if #toasts > 0 and toasts[#toasts].text == txt then toasts[#toasts].t = 0; return end
  toasts[#toasts + 1] = { text = txt, color = color or "#ffffff", t = 0 }
  if #toasts > 4 then table.remove(toasts, 1) end
  if slots.toast then slots.toast.key = nil end
end

-- ---------------- верхняя панель ----------------
local function buildTop(sl)
  local p = window(sl, 1, 0, 8, 1580, 50)
  local money = label(p, 18, 0, 210, 50, "", 30, "#2f9a6a")
  local inc = label(p, 232, 4, 230, 22, "", 15, SOFT)
  local subs = label(p, 232, 25, 230, 22, "", 15, SOFT)
  local rank = label(p, 470, 4, 260, 22, "", 17, "#c2588a")
  local team = label(p, 470, 25, 300, 22, "", 15, SOFT)
  local day = label(p, 770, 4, 260, 22, "", 16, INK)
  local dayBar = bar(p, 770, 31, 250, 10, 0, YELLOW)
  local pay = label(p, 1040, 0, 230, 50, "", 15, SOFT)
  upd(sl, function()
    local s = sim.S
    setText(money, sim.money(s.money))
    setText(inc, "продажи ~" .. sim.money(s.income) .. " в мин")
    setText(subs, s.subs > 0 and string.format("подписки $%.1f в сек", s.subs) or "")
    setText(rank, sim.rank() .. (s.stars > 0 and ("  (звёзд: " .. s.stars .. ")") or ""))
    setText(team, sim.city() .. " · команда " .. #s.workers .. " из " .. sim.capacity())
    setText(day, "День " .. s.day .. (sim.night() and " · вечер" or " · день") .. (s.boost > 0 and "  УСКОРЕНИЕ" or "") .. (s.promo > 0 and "  ЦЕНЫ x2" or ""))
    dayBar(s.dayT / D.DAY)
    setText(pay, "зарплата в конце дня: " .. sim.money(sim.payroll()))
  end)
  local names = { "Пауза", "x1", "x2", "x3" }
  for i = 0, 3 do
    local x = 1292 + i * 70 + (i > 0 and 8 or 0)
    button(p, x, 8, i == 0 and 72 or 64, 34, names[i + 1], G.speed == i and PINK or GREY, function() G.speed = i; G.dirty = true end, 17)
  end
end

-- ---------------- цель ----------------
local function buildGoal(sl)
  local p = window(sl, 0, 10, 66, 340, 78, "#fff3d6", 16, "#f2d48a")
  label(p, 14, 4, 312, 20, "ЦЕЛЬ " .. min(sim.S.goal, #D.goals) .. " из " .. #D.goals, 14, "#b07d10")
  local g = D.goals[sim.S.goal]
  if not g then
    para(p, 14, 26, 312, 48, "Все цели выполнены. Ты легенда!", 16)
    return
  end
  para(p, 14, 24, 312, 36, g.text, 15)
  local pr = label(p, 14, 58, 312, 16, "", 13, SOFT)
  upd(sl, function()
    local v = sim.stat(g.stat)
    local function f(x) if x >= 10000 then return sim.money(x):sub(2) end return tostring(floor(x)) end
    setText(pr, "сделано " .. f(min(v, g.need)) .. " из " .. f(g.need) .. " · награда " .. sim.money(g.reward))
  end)
end

-- ---------------- этажи ----------------
local function buildFloors(sl)
  local n = #sim.S.floors
  local shown = min(n, 7)
  local first = max(1, min(V.floor - 3, n - shown + 1))
  local h = 34 + shown * 38 + 62
  local p = window(sl, 0, 10, 152, 176, h)
  label(p, 0, 4, 176, 24, "ЭТАЖИ", 14, SOFT, 1)
  for k = 0, shown - 1 do
    local f = first + shown - 1 - k
    local name = D.floorName(f)
    button(p, 8, 30 + k * 38, 160, 34, f .. ". " .. name, V.floor == f and PINK or CARD, function()
      V.floor = f; G.cancel(); G.selStation = nil; G.dirty = true
    end, 14)
  end
  local y = 34 + shown * 38
  local b = button(p, 8, y, 160, 54, "", MINT, function()
    local ok, err = sim.buyFloor()
    if ok then V.floor = #sim.S.floors; G.cancel(); G.selStation = nil end
    result(ok, err)
  end, 15)
  upd(sl, function()
    local c = sim.nextFloorCost()
    setText(b, "+ Этаж " .. sim.money(c))
    setDisabled(b, sim.S.money < c)
  end)
end

-- ---------------- склад ----------------
local function buildStock(sl)
  local list = {}
  for _, g in ipairs(D.goodsOrder) do
    local show = g == "lead" or g == "contract" or (sim.S.stats["made_" .. g] or 0) > 0 or sim.S.stock[g] > 0
    if show then list[#list + 1] = g end
  end
  local p = window(sl, 6, 10, -10, 14 + #list * 96, 58)
  for i, g in ipairs(list) do
    local x = 10 + (i - 1) * 96
    panel(p, x, 6, 90, 46, shade(D.goods[g].color, 0.45), 10, D.goods[g].color)
    label(p, x, 7, 90, 18, D.goods[g].name, 12, INK, 1)
    local v = label(p, x, 25, 90, 24, "", 20, INK, 1)
    upd(sl, function() setText(v, tostring(floor(sim.S.stock[g]))) end)
  end
end

local function buildOrder(sl)
  local o = sim.S.order
  if not o then return end
  local p = window(sl, 6, 10, -76, 430, 74, "#e4f2ff", 16, "#a9d0f5")
  label(p, 14, 4, 300, 20, "ЗАКАЗ: " .. o.client, 14, "#2f6fb0")
  label(p, 14, 26, 300, 22, "нужно " .. o.qty .. " x " .. D.goods[o.good].one .. " — заплатят " .. sim.money(o.reward), 15)
  local t = label(p, 14, 50, 300, 18, "", 13, SOFT)
  local b = button(p, 322, 18, 96, 40, "Сдать", MINT, function() result(sim.completeOrder()) end, 17)
  upd(sl, function()
    local cur = sim.S.order
    if not cur then return end
    setText(t, "на складе " .. floor(sim.S.stock[cur.good]) .. " · осталось " .. ceil(cur.left) .. " сек")
    setDisabled(b, sim.S.stock[cur.good] < cur.qty)
  end)
end

-- ---------------- правая панель ----------------
local function pager(p, y, page, pages, set)
  if pages <= 1 then return end
  button(p, 14, y, 70, 30, "<", CARD, function() set((page - 2) % pages + 1) end)
  label(p, 90, y, 208, 30, page .. " / " .. pages, 15, SOFT, 1)
  button(p, 304, y, 70, 30, ">", CARD, function() set(page % pages + 1) end)
end

local function tabTeam(sl, p)
  local ws = sim.S.workers
  if #ws == 0 then
    para(p, 20, 70, 350, 200, "Пока тут никого.\n\nОткрой вкладку «Резюме» и прими кого-нибудь на работу. Первые двое придут бесплатно.", 17)
    return
  end
  local per = 10
  local pages = ceil(#ws / per)
  G.page.team = min(G.page.team or 1, pages)
  local first = (G.page.team - 1) * per
  for k = 1, per do
    local w = ws[first + k]
    if not w then break end
    local y = 56 + (k - 1) * 70
    local b = button(p, 14, y, 360, 64, "", CARD, function() G.select(w) end)
    label(p, 26, y + 4, 230, 24, w.name .. " · " .. D.species[w.species].name, 17, INK)
    label(p, 250, y + 4, 112, 24, "этаж " .. w.floor .. " · ур." .. w.level, 13, SOFT, 2)
    local st = label(p, 26, y + 28, 200, 20, "", 14, SOFT)
    label(p, 226, y + 28, 20, 20, "Э", 12, SOFT, 2)
    local e = bar(p, 250, y + 34, 110, 8, w.energy / 100, MINT)
    label(p, 226, y + 43, 20, 16, "Н", 12, SOFT, 2)
    local m = bar(p, 250, y + 48, 110, 8, w.mood / 100, PINK)
    upd(sl, function()
      local t, c = workerState(w)
      setText(st, t); st.font_color = c
      e(w.energy / 100); m(w.mood / 100)
    end)
  end
  pager(p, 788, G.page.team, pages, function(n) G.page.team = n; G.dirty = true end)
end

local function workerCard(sl, p, w)
  local sp = D.species[w.species]
  local R = D.rarities[w.rarity]
  panel(p, 14, 54, 54, 54, sp.body, 27, R.color)
  panel(p, 29, 70, 8, 8, "#2b2b36", 4); panel(p, 45, 70, 8, 8, "#2b2b36", 4); panel(p, 30, 83, 22, 14, sp.belly, 7)
  label(p, 78, 52, 220, 28, w.name, 23)
  label(p, 78, 79, 290, 18, sp.name .. " · " .. R.name .. " · уровень " .. w.level, 13, SOFT)
  button(p, 302, 54, 72, 26, "Назад", CARD, function() G.select(nil) end, 14)
  local st = label(p, 78, 96, 296, 18, "", 14)
  label(p, 14, 120, 80, 16, "Энергия", 13, SOFT)
  local e = bar(p, 100, 124, 274, 10, w.energy / 100, MINT)
  label(p, 14, 138, 80, 16, "Настроение", 13, SOFT)
  local m = bar(p, 100, 142, 274, 10, w.mood / 100, PINK)
  upd(sl, function()
    local t, c = workerState(w)
    setText(st, t); st.font_color = c
    e(w.energy / 100); m(w.mood / 100)
  end)
  local vals = { w.skills.talk, w.skills.tidy, w.skills.brain, w.skills.art, w.speed }
  local names = { "Болтливость", "Аккуратность", "Ум", "Творчество", "Ноги" }
  for i = 1, 5 do
    local y = 160 + (i - 1) * 18
    label(p, 14, y, 100, 16, names[i], 13, SOFT)
    bar(p, 118, y + 4, 226, 9, min(1, vals[i] / 15), BLUE)
    label(p, 348, y, 26, 16, tostring(vals[i]), 13, INK, 2)
  end
  local ty = 254
  for _, k in ipairs(w.traits) do
    para(p, 14, ty, 362, 34, D.traits[k].name .. ": " .. D.traits[k].desc, 13, "#7a4f8a")
    ty = ty + 34
  end
  label(p, 14, 356, 362, 18, "Зарплата " .. sim.money(sim.salary(w)) .. " в день · сделано дел: " .. w.done, 13, SOFT)

  label(p, 14, 380, 200, 22, "МАРШРУТ (по кругу)", 14, "#c2588a")
  local lines = {}
  for i = 1, sim.MAX_STEPS do
    local s = w.route[i]
    local y = 404 + (i - 1) * 21
    if s then
      local st2 = sim.stationAt(w.floor, s.x, s.y)
      local place = st2 and D.stations[st2.key].name or "пол"
      lines[i] = label(p, 14, y, 362, 20, i .. ". " .. D.actions[s.a].name .. "  ·  " .. place, 14)
    end
  end
  if #w.route == 0 then
    para(p, 14, 406, 362, 80, "Пусто — сотрудник сам не работает!\nНажми «Задать маршрут» и кликай по клеткам офиса по порядку.", 15, "#d0605a")
  end
  upd(sl, function()
    for i, l in pairs(lines) do
      local col = (w.step == i) and "#e0447c" or INK
      if l.font_color ~= Color(col) then l.font_color = col end
    end
  end)

  button(p, 14, 664, 362, 40, G.mode == "route" and "Готово" or "Задать маршрут", G.mode == "route" and MINT or PINK, function()
    if G.mode == "route" then G.cancel() else G.startRoute(w) end
  end, 19)
  button(p, 14, 710, 178, 30, "Убрать последний", CARD, function() sim.popStep(w); G.changed() end, 14)
  button(p, 196, 710, 178, 30, "Очистить", CARD, function() sim.clearRoute(w); G.changed() end, 14)
  button(p, 14, 744, 178, 30, "Копировать маршрут", CARD, function()
    G.clip = { floor = w.floor, route = sim.copyRoute(w) }
    U.toast("Маршрут скопирован. Открой другого сотрудника и вставь."); G.dirty = true
  end, 14)
  local paste = button(p, 196, 744, 178, 30, "Вставить маршрут", CARD, function()
    if not G.clip then return end
    if G.clip.floor ~= w.floor then U.toast("Этот маршрут с этажа " .. G.clip.floor .. ". Сначала переведи туда сотрудника.", "#ffb0a0"); return end
    sim.pasteRoute(w, G.clip.route); G.changed()
  end, 14)
  setDisabled(paste, not G.clip)
  local function move(d)
    local f = w.floor + d
    local ok, err = sim.moveWorker(w, f)
    if ok then V.floor = f; G.cancel() end
    result(ok, err)
  end
  local down = button(p, 14, 782, 118, 30, "Этажом ниже", CARD, function() move(-1) end, 13)
  local up = button(p, 136, 782, 118, 30, "Этажом выше", CARD, function() move(1) end, 13)
  setDisabled(down, w.floor <= 1); setDisabled(up, w.floor >= #sim.S.floors)
  button(p, 258, 782, 116, 30, "Уволить", "#ffd0d0", function()
    G.confirm("Уволить " .. w.name .. "?", function() sim.fire(w); G.select(nil); G.changed() end)
  end, 14)
end

local function tabResume(sl, p)
  local inbox = sim.S.inbox
  local sb = button(p, 14, 54, 360, 34, "", YELLOW, function() result(sim.search()) end, 16)
  upd(sl, function()
    setText(sb, "Дать объявление: 4 новых за " .. sim.money(sim.searchCost()))
    setDisabled(sb, sim.S.money < sim.searchCost())
  end)
  if #inbox == 0 then para(p, 20, 110, 350, 60, "Писем пока нет. Новое резюме приходит каждые 30 секунд.", 16) end
  local shown = 0
  for i = #inbox, 1, -1 do
    local c = inbox[i]
    if shown >= 4 then break end
    local y = 94 + shown * 182
    shown = shown + 1
    local R = D.rarities[c.rarity]
    panel(p, 14, y, 360, 176, "#ffffff", 14, R.color)
    panel(p, 24, y + 10, 40, 40, D.species[c.species].body, 20, R.color)
    panel(p, 35, y + 22, 6, 6, "#2b2b36", 3); panel(p, 47, y + 22, 6, 6, "#2b2b36", 3); panel(p, 36, y + 33, 16, 9, D.species[c.species].belly, 4)
    label(p, 72, y + 8, 200, 22, c.name .. ", " .. string.lower(D.species[c.species].name), 17)
    label(p, 72, y + 30, 200, 18, R.name, 13, "#8a6ab0")
    label(p, 230, y + 8, 134, 20, "взнос " .. (c.fee == 0 and "0" or sim.money(c.fee)), 13, SOFT, 2)
    label(p, 230, y + 28, 134, 20, "ЗП " .. sim.money(sim.salary(c)) .. "/день", 13, SOFT, 2)
    label(p, 24, y + 54, 342, 18, skillLine(c), 13, "#2f6fb0")
    label(p, 24, y + 72, 342, 18, "Характер: " .. traitNames(c.traits), 13, "#7a4f8a")
    para(p, 24, y + 92, 342, 46, "Опыт: " .. c.exp .. ". " .. c.about .. " Мечта: " .. c.dream .. ".", 12, SOFT)
    local hb = button(p, 24, y + 140, 222, 30, "Принять на работу", MINT, function()
      local ok, res = sim.hire(sim.inboxIndex(c), V.floor)
      if ok then
        V.floor = res.floor
        G.changed()
      else result(ok, res) end
    end, 15)
    button(p, 252, y + 140, 112, 30, "Отклонить", "#ffd9d9", function() sim.reject(sim.inboxIndex(c)); G.changed() end, 15)
    upd(sl, function() setDisabled(hb, sim.S.money < c.fee or #sim.S.workers >= sim.capacity()) end)
  end
end

local function tabShop(sl, p)
  local list = {}
  local nextFloor
  for _, k in ipairs(D.stationOrder) do
    local S_ = D.stations[k]
    if sim.unlocked(k) then list[#list + 1] = k
    elseif not nextFloor or S_.floor == nextFloor then nextFloor = S_.floor; list[#list + 1] = k end
  end
  local per = 8
  local pages = ceil(#list / per)
  G.page.shop = max(1, min(G.page.shop or 1, pages))
  local first = (G.page.shop - 1) * per
  label(p, 14, 50, 360, 20, "Купи предмет и поставь его на клетку этажа " .. V.floor, 13, SOFT, 1)
  for k = 1, per do
    local key = list[first + k]
    if not key then break end
    local St = D.stations[key]
    local y = 76 + (k - 1) * 87
    local open = sim.unlocked(key)
    panel(p, 14, y, 360, 82, open and "#ffffff" or "#eeeaf0", 12, LINE)
    label(p, 24, y + 4, 240, 24, St.name, 17, open and INK or SOFT)
    para(p, 24, y + 30, 236, 48, St.desc, 13, SOFT)
    if open then
      local b = button(p, 266, y + 22, 100, 40, "", G.mode == "place" and G.placeKey == key and PINK or MINT, function()
        G.startPlace(key)
      end, 16)
      upd(sl, function()
        local c = sim.stationCost(key)
        setText(b, sim.money(c))
        setDisabled(b, sim.S.money < c)
      end)
    else
      label(p, 262, y + 24, 106, 36, "этажей: " .. St.floor, 14, "#c2588a", 1)
    end
  end
  pager(p, 782, G.page.shop, pages, function(n) G.page.shop = n; G.dirty = true end)
end

local function tabUp(sl, p)
  for i, k in ipairs(D.upgradeOrder) do
    local Up = D.upgrades[k]
    local y = 54 + (i - 1) * 76
    panel(p, 14, y, 360, 71, "#ffffff", 12, LINE)
    label(p, 24, y + 3, 250, 24, Up.name .. "  " .. sim.up(k) .. "/" .. Up.max, 16)
    para(p, 24, y + 30, 232, 38, Up.desc, 13, SOFT)
    local b = button(p, 262, y + 16, 104, 40, "", YELLOW, function() result(sim.buyUpgrade(k)) end, 15)
    upd(sl, function()
      if sim.up(k) >= Up.max then setText(b, "Макс."); setDisabled(b, true)
      else
        local c = sim.upCost(k)
        setText(b, sim.money(c)); setDisabled(b, sim.S.money < c)
      end
    end)
  end
end

local function tabFirm(sl, p)
  local info = para(p, 20, 56, 350, 250, "", 16)
  upd(sl, function()
    local s = sim.S
    setText(info, "Статус: " .. sim.rank() ..
      "\nГород: " .. sim.city() ..
      "\nВсего заработано: " .. sim.money(s.earned) ..
      "\nСотрудников: " .. #s.workers .. " из " .. sim.capacity() ..
      "\nЭтажей: " .. #s.floors ..
      "\nУют на этом этаже: " .. sim.cozy(V.floor) ..
      "\nЦены: x" .. string.format("%.2f", sim.priceMult()) ..
      "\nЗаказов выполнено: " .. (s.stats.orders or 0) ..
      "\nРакет запущено: " .. (s.stats.launches or 0))
  end)
  label(p, 20, 316, 350, 22, "ФИЛИАЛ В НОВОМ ГОРОДЕ", 15, "#c2588a")
  para(p, 20, 342, 350, 80, "Начни заново в новом городе со звёздами: каждая звезда навсегда даёт +25% к ценам.", 14, SOFT)
  local pb = button(p, 20, 424, 350, 44, "", YELLOW, function()
    G.confirm("Открыть филиал? Офис начнётся заново, звёзды останутся.", function()
      local ok, err = sim.prestige()
      if ok then G.restart() end
      result(ok, err)
    end)
  end, 16)
  upd(sl, function()
    local n = sim.prestigeGain()
    setText(pb, n > 0 and ("Открыть филиал (+" .. n .. " зв.)") or ("Нужно заработать " .. sim.money(D.PRESTIGE_AT)))
    setDisabled(pb, n < 1)
  end)
  button(p, 20, 486, 172, 36, sim.S.sound and "Звуки: вкл" or "Звуки: выкл", CARD, function() sim.S.sound = not sim.S.sound; G.changed() end, 15)
  button(p, 198, 486, 172, 36, sim.S.music and "Музыка: вкл" or "Музыка: выкл", CARD, function() sim.S.music = not sim.S.music; G.changed() end, 15)
  label(p, 20, 540, 350, 22, "КАК ИГРАТЬ", 15, "#c2588a")
  para(p, 20, 566, 350, 200,
    "1. Прими сотрудника по резюме.\n2. Задай ему маршрут: клетки по порядку и что делать на каждой.\n3. Следи за цепочками: заявка -> договор -> деньги.\n4. Добавь в маршрут отдых — он сработает, только когда сотрудник устал.\n5. Покупай станции, этажи и бонусы.\n\nПробел — пауза, 1 2 3 — скорость, Esc — отмена.", 14)
  button(p, 20, 778, 350, 34, "Начать игру заново", "#ffd0d0", function()
    G.confirm("Стереть весь прогресс и начать с нуля?", function() sim.new(0); G.restart() end)
  end, 15)
end

local TABS = { { "team", "Команда" }, { "resume", "Резюме" }, { "shop", "Магазин" }, { "up", "Бонусы" }, { "firm", "Фирма" } }
local function buildRight(sl)
  local p = window(sl, 2, -10, 66, 388, 824)
  for i, t in ipairs(TABS) do
    local name = t[2]
    if t[1] == "resume" and #sim.S.inbox > 0 then name = name .. " " .. #sim.S.inbox end
    button(p, 8 + (i - 1) * 75, 8, 72, 36, name, G.tab == t[1] and PINK or CARD, function()
      if G.tab == t[1] and t[1] == "team" then G.selected = nil end
      G.tab = t[1]; G.cancel(); G.dirty = true
    end, 13)
  end
  if G.tab == "team" then
    if G.selected then workerCard(sl, p, G.selected) else tabTeam(sl, p) end
  elseif G.tab == "resume" then tabResume(sl, p)
  elseif G.tab == "shop" then tabShop(sl, p)
  elseif G.tab == "up" then tabUp(sl, p)
  else tabFirm(sl, p) end
end

-- ---------------- карточка станции ----------------
local function buildCard(sl)
  local st = G.selStation
  if not st or G.mode ~= "none" then return end
  local Sd = D.stations[st.key]
  local p = window(sl, 7, -120, -86, 460, 170, PAPER, 18, PINK)
  label(p, 16, 6, 340, 28, Sd.name .. " · уровень " .. st.level, 20)
  button(p, 420, 8, 30, 28, "X", CARD, function() G.selStation = nil; G.dirty = true end, 15)
  para(p, 16, 38, 430, 40, Sd.desc, 14, SOFT)
  local info = ""
  local first = Sd.actions[1]
  if first and D.actions[first].rest then
    info = "Отдых быстрее: x" .. string.format("%.2f", sim.stationSpeed(st)) .. " · сильнее на " .. (8 * (st.level - 1)) .. "%"
  elseif first then
    info = "Скорость x" .. string.format("%.2f", sim.stationSpeed(st)) .. " · за раз: " .. sim.batch(st) .. " шт."
  else
    info = "Уют: " .. floor((Sd.cozy or 0) * (1 + 0.25 * (st.level - 1)))
  end
  label(p, 16, 80, 430, 20, info, 14, "#2f6fb0")
  local b = button(p, 16, 114, 200, 42, "", MINT, function() result(sim.upgradeStation(st)) end, 16)
  upd(sl, function()
    if st.level >= D.MAX_STATION_LEVEL then setText(b, "Максимум"); setDisabled(b, true)
    else
      local c = sim.upgradeCost(st)
      setText(b, "Улучшить " .. sim.money(c)); setDisabled(b, sim.S.money < c)
    end
  end)
  button(p, 224, 114, 108, 42, "Передвинуть", CARD, function() G.startMove(st) end, 14)
  button(p, 340, 114, 106, 42, "Продать", "#ffd0d0", function()
    G.confirm("Продать «" .. Sd.name .. "» за " .. sim.money(floor(Sd.cost * 0.5)) .. "?", function()
      sim.sellStation(V.floor, st.x, st.y); G.selStation = nil; G.changed()
    end)
  end, 14)
end

-- ---------------- выбор действия на клетке ----------------
local function buildPopup(sl)
  local c = G.choose
  if not c then return end
  local acts = c.actions
  local cols = #acts > 5 and 2 or 1
  local rows = ceil(#acts / cols)
  local bw = 330
  local w, h = cols * (bw + 8) + 20, 54 + rows * 52 + 46
  local p = window(sl, 4, -200, 0, w, h, PAPER, 20, PINK)
  label(p, 0, 8, w, 30, "Что делать здесь? (" .. c.title .. ")", 19, INK, 1)
  for i, a in ipairs(acts) do
    local col = (i - 1) % cols
    local row = floor((i - 1) / cols)
    local x, y = 14 + col * (bw + 8), 48 + row * 52
    button(p, x, y, bw, 46, "", CARD, function() G.pickAction(a) end)
    label(p, x, y + 3, bw, 22, D.actions[a].name, 16, INK, 1)
    label(p, x, y + 24, bw, 18, actionChain(a), 12, SOFT, 1)
  end
  button(p, w / 2 - 70, h - 42, 140, 32, "Отмена", "#ffd9d9", function() G.choose = nil; G.dirty = true end, 15)
end

-- ---------------- подсказка режима ----------------
local function buildHint(sl)
  if G.mode == "none" then return end
  local p = window(sl, 1, -130, 66, 600, 64, "#ffe3ee", 16, PINK)
  local title, sub
  if G.mode == "route" then
    title = "Маршрут для " .. G.selected.name .. ": кликай по клеткам по порядку"
    sub = "правый клик — убрать последний шаг · шагов: " .. #G.selected.route
  elseif G.mode == "place" then
    title = "Куда поставить: " .. D.stations[G.placeKey].name
    sub = "кликни по свободной клетке · правый клик — отмена"
  else
    title = "Новое место для: " .. D.stations[G.moving.key].name
    sub = "кликни по свободной клетке · правый клик — отмена"
  end
  label(p, 16, 8, 450, 24, title, 16)
  label(p, 16, 34, 450, 20, sub, 13, SOFT)
  button(p, 490, 12, 96, 40, "Готово", MINT, function() G.cancel() end, 16)
end

local function buildToast(sl)
  for i, t in ipairs(toasts) do
    local y = 138 + (i - 1) * 46
    local p = panel(sl.box, -130, y, 620, 40, "#3f3350", 12)
    p.anchor = 1
    p.modulate = Color(1, 1, 1, 0.94)
    label(p, 10, 0, 600, 40, t.text, #t.text > 130 and 12 or 15, t.color, 1)
  end
end

local function buildModal(sl)
  local m = G.modal
  if not m then return end
  local dim = ColorRect.new()
  dim.anchor = 9
  dim.color = Color(0.15, 0.1, 0.2, 0.55)
  sl.box:add_child(dim)
  sl.rects[#sl.rects + 1] = { a = 9 }
  local p = window(sl, 4, 0, 0, m.big and 640 or 480, m.big and 400 or 190, PAPER, 22, PINK)
  if m.big then
    label(p, 0, 14, 640, 40, "Милый Офис", 32, "#e0447c", 1)
    para(p, 36, 66, 570, 260,
      "Ты открыл крошечный офис! Пушистые сотрудники шлют резюме, но сами работать не умеют.\n\n" ..
      "1. Прими кого-нибудь на работу (вкладка «Резюме» справа).\n" ..
      "2. Нажми «Задать маршрут» и кликай по клеткам: телефон -> стол с бумагами -> касса.\n" ..
      "3. Зарабатывай, покупай мебель и этажи, дорасти от каморки до космодрома.\n\n" ..
      "Игра сохраняется сама.", 17)
    button(p, 220, 334, 200, 46, "Начинаем!", PINK, function() G.modal = nil; G.dirty = true end, 20)
  else
    local q = para(p, 30, 24, 420, 80, m.text, 18)
    q.horizontal_alignment = 1
    button(p, 60, 126, 170, 44, "Да", MINT, function() G.modal = nil; m.yes(); G.dirty = true end, 18)
    button(p, 250, 126, 170, 44, "Нет", "#ffd9d9", function() G.modal = nil; G.dirty = true end, 18)
  end
end

-- ---------------- полоски над головами ----------------
local function updateOverlay(sl)
  local used = 0
  for _, w in ipairs(sim.S.workers) do
    if w.floor == V.floor and (w.state == "work" or w.state == "sleep") and w.dur and w.dur > 0 then
      used = used + 1
      local b = bars[used]
      if not b then
        b = { back = panel(sl.box, 0, 0, 46, 8, "#4a3b52", 4), fill = panel(sl.box, 0, 0, 10, 6, MINT, 3) }
        bars[used] = b
      end
      local q = V.project(V.wx(w.x), 1.94, V.wz(w.y))
      local x, y = q.x / S - 23, q.y / S - 8
      b.back.visible, b.fill.visible = true, true
      b.back.position = Vector2(x, y)
      b.fill.position = Vector2(x + 1, y + 1)
      b.fill.size = Vector2(max(4, 44 * min(1, w.t / w.dur)), 6)
      b.fill.color = w.state == "sleep" and BLUE or MINT
    end
  end
  for i = used + 1, #bars do bars[i].back.visible, bars[i].fill.visible = false, false end
end

-- ---------------- сборка ----------------
local builders = {
  goal = buildGoal, floors = buildFloors, stock = buildStock, order = buildOrder, top = buildTop, right = buildRight,
  card = buildCard, popup = buildPopup, hint = buildHint, toast = buildToast, modal = buildModal,
}

local function keyOf(name)
  local s = sim.S
  local rev = G.rev
  if name == "goal" then return rev .. ":" .. s.goal end
  if name == "floors" then return rev .. ":" .. #s.floors .. ":" .. V.floor end
  if name == "top" then return rev .. ":" .. G.speed end
  if name == "stock" then
    local k = rev .. ":"
    for _, g in ipairs(D.goodsOrder) do k = k .. (((s.stats["made_" .. g] or 0) > 0 or s.stock[g] > 0) and "1" or "0") end
    return k
  end
  if name == "order" then return rev .. ":" .. tostring(s.order) end
  if name == "right" then
    local k = rev .. ":" .. G.tab .. ":" .. #s.inbox
    if G.tab == "resume" then for _, c in ipairs(s.inbox) do k = k .. tostring(c) end end
    if G.tab == "team" then
      local w = G.selected
      if w then k = k .. w.id .. ":" .. w.level .. ":" .. #w.route .. ":" .. w.floor .. ":" .. w.done // 10 .. G.mode .. #s.floors
      else
        for _, o in ipairs(s.workers) do k = k .. o.id .. "." .. o.level .. "." .. o.floor .. "," end
      end
    end
    if G.tab == "shop" then k = k .. V.floor .. ":" .. #s.floors .. G.mode .. tostring(G.placeKey) end
    if G.tab == "up" then for _, u in ipairs(D.upgradeOrder) do k = k .. sim.up(u) .. "," end end
    return k
  end
  if name == "card" then
    local st = G.selStation
    return rev .. ":" .. tostring(st) .. (st and st.level or "") .. G.mode
  end
  if name == "popup" then return rev .. ":" .. tostring(G.choose) end
  if name == "hint" then return rev .. ":" .. G.mode .. (G.selected and #G.selected.route or "") end
  if name == "toast" then return tostring(#toasts) end
  if name == "modal" then return rev .. ":" .. tostring(G.modal) end
end

local function rebuild(name)
  local sl = slots[name]
  if sl.box then sl.box:queue_free() end
  local box = Control.new()
  box.anchor = 9
  sl.node:add_child(box)
  sl.box, sl.rects, sl.upd = box, {}, {}
  building = name
  builders[name](sl)
end

function U.init(root, state)
  G = state
  toasts, bars, slots = {}, {}, {}
  for _, name in ipairs(order) do
    local c = Control.new()
    c.anchor = 9
    root:add_child(c)
    slots[name] = { node = c, rects = {}, upd = {} }
  end
  local b = Control.new()
  b.anchor = 9
  slots.overlay.node:add_child(b)
  slots.overlay.box = b
end

function U.resize(w, h, s) W, H, S = w / s, h / s, s end

function U.update(dt)
  for i = #toasts, 1, -1 do
    toasts[i].t = toasts[i].t + dt
    if toasts[i].t > 4.5 then table.remove(toasts, i); slots.toast.key = nil end
  end
  for _, name in ipairs(order) do
    if name ~= "overlay" then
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
  updateOverlay(slots.overlay)
end

-- мышь (в пикселях окна) над какой-нибудь панелью?
function U.over(mouse)
  local mx, my = mouse.x / S, mouse.y / S
  if G.modal or G.choose then return true end
  for _, sl in pairs(slots) do
    for _, r in ipairs(sl.rects) do
      if r.a == 9 then return true end
      local ax, ay = (r.a % 3) * 0.5, floor(r.a / 3) * 0.5
      local x = W * ax + r.x - r.w * ax
      local y = H * ay + r.y - r.h * ay
      if mx >= x and my >= y and mx <= x + r.w and my <= y + r.h then return true end
    end
  end
  return false
end

return U
