-- Кот-бариста. Состояния: load → menu → news → serve ⇄ (mixing → result) → dayend; lab, book, shop, pause, settings
local D = require("scripts/data")
local W = require("scripts/world")
local U = require("scripts/ui")
local A = require("scripts/sound")
local SV = require("scripts/save")
local S = SV.data
local K = require("scripts/stock")
local H = require("scripts/halls")
local M = require("scripts/econ")
local Paper = require("scripts/paper")
local Tut = require("scripts/tutor")
local function V(x, y, z) return Vector3(x, y, z) end

local G = {}
local st, t = "load", 0
local back = {}                       -- куда вернуться из книги, магазина и настроек
local day = {}                        -- текущий день
local cust = nil                      -- текущий гость
local pot = {ids = {}, ice = false}   -- что в стакане
local lab = false
local last = nil                      -- последний напиток (для карточки результата)
local page = {book = 1, tab = 1, shop = 1, stab = 1, shelf = 1}
local viewf = 1                        -- этаж, на котором сейчас игрок
local bot, dbg = nil, {}
local rnd = math.random

local function own(id) return S["own_" .. id] == 1 end
local function found(id) return S["found_" .. id] == 1 end
local function unlocked(g) return K.open(g) end
local function level() return D.LEVELS[S.level] end

-- ---------- случайность по дню: новости не меняются от перезапуска ----------
local function gen(seed)
  local x = seed % 2147483647; if x <= 0 then x = x + 2147483646 end
  return function(n) x = x * 48271 % 2147483647; return x % n + 1 end
end
local function taste_open()
  local seen, l = {}, {}
  for _, g in ipairs(D.ING) do if unlocked(g) then for _, k in ipairs(g.tags) do seen[k] = true end end end
  for _, k in ipairs(D.TASTES) do if seen[k] then l[#l + 1] = k end end
  return l
end
local function news_for(d)
  local r = gen(S.seed + d * 7919); r(9); r(9)
  local pool = taste_open(); pool[#pool + 1] = "hot"; pool[#pool + 1] = "cold"
  local function take() local i = r(#pool); local k = pool[i]; table.remove(pool, i); return k end
  local a, b, c = take(), take(), take()
  if (a == "hot" and b == "cold") or (a == "cold" and b == "hot") then b, c = c, b end
  local function line(k, dir) local l = D.NEWS[k][dir]; return l[r(#l)] end
  return {{tag = a, up = true, text = line(a, "up")}, {tag = b, up = true, text = line(b, "up")}, {tag = c, up = false, text = line(c, "down")}}, r
end
local function rumor(r)
  local l = {}
  for _, x in ipairs(D.SECRETS) do
    local ok = not found(x.id); for _, id in ipairs(x.ing) do ok = ok and unlocked(D.BY[id]) end
    if ok then l[#l + 1] = x end
  end
  if #l == 0 then return "Шепчутся, что все местные секреты уже у тебя в книге. Котейший!" end
  local x = l[r(#l)]
  local a, b = D.BY[x.ing[1]].name, D.BY[x.ing[2]].name
  return "Слухи: если смешать " .. a .. " + " .. b .. (#x.ing > 2 and " и кое-что ещё" or "") .. (x.t == "hot" and " (горячим)" or x.t == "cold" and " (со льдом)" or "") .. ", выйдет чудо."
end

-- ---------- напиток ----------
local function tags_of(ids, ice)
  local s = {[ice and "cold" or "hot"] = true}
  for _, id in ipairs(ids) do for _, k in ipairs(D.BY[id].tags) do s[k] = true end end
  return s
end
local function same(a, b)
  if #a ~= #b then return false end
  local s = {}; for _, x in ipairs(a) do s[x] = (s[x] or 0) + 1 end
  for _, x in ipairs(b) do if not s[x] or s[x] == 0 then return false end; s[x] = s[x] - 1 end
  return true
end
local function secret_of(ids, ice)
  for _, x in ipairs(D.SECRETS) do
    if same(ids, x.ing) and (not x.t or (x.t == "cold") == ice) then return x end
  end
end
local function funny_name(ids)
  local n = D.ADJ[rnd(#D.ADJ)] .. " " .. D.NOUN[rnd(#D.NOUN)]
  return n
end
local function recipe_key(ids, ice)
  local l = {table.unpack(ids)}; table.sort(l); return table.concat(l, ",") .. "|" .. (ice and 1 or 0)
end
local function my_recipe(i)
  local v = S["my_" .. i]; if not v or v == "" then return nil end
  local name, ing, ice = tostring(v):match("^(.-)|(.-)|(%d)$"); if not name then return nil end
  local ids = {}; for id in ing:gmatch("[^,]+") do if D.BY[id] then ids[#ids + 1] = id end end
  return {name = name, ids = ids, ice = ice == "1"}
end
local function my_count() local n = 0; for i = 1, 30 do if my_recipe(i) then n = i end end; return n end
local function my_find(ids, ice)
  for i = 1, my_count() do local m = my_recipe(i); if m and m.ice == ice and recipe_key(m.ids, m.ice) == recipe_key(ids, ice) then return i, m end end
end

-- ---------- обновление интерфейса ----------
local EQUIP = {whisk = "взбиватель", freezer = "морозильник", magic = "волшебный шкаф", portal = "лунный портал"}
local function lockline(g) if g.need and not own(g.need) then return EQUIP[g.need] end; return floor(g.stars) .. " звёзд" end
-- открылись новые товары: показать, что появилось
local function novelties()
  local new = K.refresh()
  if #new == 0 then return end
  U.float(#new == 1 and ("Новый товар: " .. new[1].name .. "!") or ("Новых товаров на полках: " .. #new .. "!"), U.C.yel, 0, 130); A.play("magic", -9)
end
local function money()
  local c = U.fmt(S.coins); U.m_coins.text = c; U.s_coins.text = c; U.h_coins.text = c; U.a_coins.text = c; U.w_coins.text = c
  local z = U.fmt(S.stars); U.m_stars.text = z; U.s_stars.text = z; U.h_stars.text = z
end
local function any(l) return l[rnd(#l)] end
-- котик одет в то, что выбрано в «Нарядах»; шляпа из «Кафе» и вещь на голову друг друга заменяют
local function dress_cat() W.hat(S.hat); W.wear({head = S.wear_head, face = S.wear_face, neck = S.wear_neck}) end
local function decorate() W.decor(function(id) return own("d_" .. id) end); W.hall_decor(function(id) return own("h_" .. id) end) end
-- на подносе вся полка: сперва открытое, дальше замочки (нажми — скажет, как открыть)
local function tray_list()
  local l, closed = {}, {}
  for _, g in ipairs(D.ON[D.SHELVES[page.shelf].id]) do
    local t = unlocked(g) and l or closed; t[#t + 1] = g
  end
  for _, g in ipairs(closed) do l[#l + 1] = g end
  return l
end
-- чем товар подходит к заказу: цвет вкуса, который просит гость
local function fits(g)
  local w = not lab and cust and cust.shown and cust.wish
  if not w then return end
  if w.recipe then for _, id in ipairs(w.recipe.ing) do if id == g.id then return D.TAGS[g.tags[1]].color end end; return end
  for _, k in ipairs(w.tastes) do for _, x in ipairs(g.tags) do if x == k then return D.TAGS[k].color end end end
end
local function refresh_tray()
  local list = tray_list()
  for i, t in ipairs(U.t_tabs) do
    local any_open = false; for _, g in ipairs(D.ON[D.SHELVES[i].id]) do any_open = any_open or unlocked(g) end
    t.root.visible = any_open; t.bg.color = page.shelf == i and U.C.yel or U.C.sand
  end
  for i, c in ipairs(U.cells) do
    local g = list[i]; c.root.visible = g ~= nil
    if g and not unlocked(g) then
      c.bg.color = Color(.93, .87, .8, .55); c.pic.texture = "res://assets/ui/lock.png"; c.pic.modulate = Color(.45, .3, .45, .4)
      c.lab.text = ""; c.n.text = ""; c.st.visible = false; c.stb.visible = false
    elseif g then
      local k = 0; for _, id in ipairs(pot.ids) do if id == g.id then k = k + 1 end end
      local left = K.have(g.id) - k
      local tag = fits(g)
      c.bg.color = k > 0 and U.rgb(g.color) or tag and Color(.5 + tag[1] * .5, .5 + tag[2] * .5, .5 + tag[3] * .5) or U.C.cream
      c.pic.texture = "res://assets/ui/i_" .. g.id .. ".png"
      c.lab.text = g.name; c.lab.font_size = utf8.len(g.name) > 11 and 13 or 17
      c.pic.modulate = (left <= 0 and k == 0) and Color(.55, .5, .55, .6) or Color(1, 1, 1, 1)
      local dark = k > 0 and g.color[1] * .3 + g.color[2] * .59 + g.color[3] * .11 < .55    -- на тёмной ячейке подпись светлая
      c.lab.font_color = dark and U.C.white or U.C.ink
      c.n.text = k > 0 and ("×" .. k) or ""
      c.st.visible = left <= 2; c.stb.visible = left <= 2; c.st.text = tostring(floor(math.max(0, left))); c.stb.color = left <= 0 and U.C.red or U.C.yel
    end
  end
  U.t_temp.bg.color = pot.ice and U.C.blu or U.C.red; U.t_templab.text = pot.ice and "Со льдом" or "Горячий"
  U.t_temp.icon.texture = "res://assets/ui/" .. (pot.ice and "i_ice" or "i_hot") .. ".png"
  local names = {}
  for _, id in ipairs(pot.ids) do names[#names + 1] = D.BY[id].name end
  U.t_info.text = table.concat(names, " + ")
  U.lift_badge()
  U.t_mix.bg.color = #pot.ids > 0 and U.C.grn or U.C.gray; U.t_mix.label.text = lab and "Смешать!" or "Подать!"
  U.t_clear.root.visible = #pot.ids > 0
end
local function clear_pot() pot.ids = {}; W.cup_clear(); refresh_tray() end

local function clockline()
  U.s_clock.text = lab and "Лаборатория" or ("День " .. S.day .. " · " .. D.PHASES[day.phase].name)
end

-- ---------- гости ----------
local function new_wish()
  local r = rnd
  local pool = taste_open()
  -- иногда просят конкретный открытый рецепт
  local known = {}
  for _, x in ipairs(D.SECRETS) do if found(x.id) then local ok = true; for _, id in ipairs(x.ing) do ok = ok and unlocked(D.BY[id]) end; if ok then known[#known + 1] = x end end end
  if #known >= 2 and rnd() < .16 then
    local x = known[r(#known)]; return {recipe = x, text = "Налей мне «" .. x.name .. "»! Говорят, у тебя есть."}
  end
  local w = {tastes = {}}
  local first = S.day == 1 and day.served == 0
  local function add(k) for _, x in ipairs(w.tastes) do if x == k then return end end; for _, x in ipairs(pool) do if x == k then w.tastes[#w.tastes + 1] = k; return end end end
  if first then add("sweet") else
    for _, n in ipairs(day.news) do if n.up and #w.tastes == 0 and rnd() < .4 then add(n.tag) end end
    if #w.tastes == 0 then add(pool[r(#pool)]) end
    if rnd() < .55 then add(pool[r(#pool)]) end
    if rnd() < .45 then w.temp = rnd() < .5 and "hot" or "cold" end
  end
  local l = {}; if w.temp then l[#l + 1] = D.TAGS[w.temp].name end; for _, k in ipairs(w.tastes) do l[#l + 1] = D.TAGS[k].name end
  w.text = string.format(D.WISH[r(#D.WISH)], table.concat(l, " и "))
  return w
end
local function show_order()
  local w = cust.wish
  U.o_name.text = cust.name; U.o_text.text = w.text
  local l = {}
  if w.recipe then for _, id in ipairs(w.recipe.ing) do l[#l + 1] = {D.BY[id].name, D.BY[id].color} end
  else for _, k in ipairs(w.tastes) do l[#l + 1] = {D.TAGS[k].name, D.TAGS[k].color} end; if w.temp then l[#l + 1] = {D.TAGS[w.temp].name, D.TAGS[w.temp].color} end end
  for i, b in ipairs(U.o_tags) do b.b.visible = l[i] ~= nil; if l[i] then b.t.text = l[i][1]; b.bg.color = U.rgb(l[i][2]); b.t.font_size = (utf8.len(l[i][1]) or 9) > 9 and 15 or 18 end end
  cust.shown = true; U.order.visible = true; U.pop(U.order, -30)
  if st == "serve" then refresh_tray() end
end
local function next_guest()
  if day.left <= 0 then
    if day.phase >= 4 then G.day_end(); return end
    day.phase = day.phase + 1; day.left = level().guests
    local p = D.PHASES[day.phase]
    W.set_phase(day.phase); clockline(); A.music(p.music); U.blink(U.rgb(p.hor), .75); U.say(p.name, day.phase == 4 and "Зажигаем лампы" or nil, U.C.yel, 1)
  end
  day.left = day.left - 1
  local g = D.GUESTS[rnd(#D.GUESTS)]
  while cust and g.id == cust.id do g = D.GUESTS[rnd(#D.GUESTS)] end
  if dbg.guest then for _, x in ipairs(D.GUESTS) do if x.id == dbg.guest then g = x end end end
  cust = {id = g.id, name = g.name, pat = 1, wish = new_wish(), who = g, wear = D.dress(g)}
  S["seen_" .. g.id] = 1
  W.guest(g.base, cust.wear); U.order.visible = false
  local c = cust
  self:get_tree():create_timer(.8, function() if cust == c and st ~= "menu" and st ~= "dayend" and c.wish then show_order(); if st == "serve" then U.bubble(any(c.who.hi), W.screen("guest") + Vector2(215 * U.k, 90 * U.k), 2.4) end; A.play("bell", -10); A.play(({"meow", "meow2", "meow3"})[rnd(3)], -9, .8 + rnd() * .5) end end)
end

local function hint()
  if S.day > 1 or lab or Tut.active() then U.hint.text = ""; return end
  if day.served == 0 then U.hint.text = #pot.ids == 0 and "Гость хочет сладкого: на полке «Сладости» есть мёд и шоколад" or "Теперь жми «Подать!»"
  elseif day.served == 1 then U.hint.text = "Газета на стойке: нажми и посмотри, что скупают"
  elseif day.served == 2 then U.hint.text = "Пробуй сочетания: есть " .. #D.SECRETS .. " секретных рецептов!"
  else U.hint.text = "" end
end

local function lift_show()
  U.lift_set((st == "serve" or st == "hall") and not lab and day.active and H.open(2), viewf, S.floors)
end
local function enter_serve()
  st = "serve"; viewf = 1; W.view(1); U.show("serve"); U.order.visible = not lab and cust ~= nil and cust.shown == true and cust.wish ~= nil
  U.s_book.root.visible = true; clockline(); money(); refresh_tray(); hint(); lift_show()
end

function G.open_day()
  Tut.event("open")
  if day.active then A.play("paper"); st = "news"; G.fill_news(); U.show("news"); return end
  day = {phase = 1, left = 0, served = 0, earned = 0, stars = 0, new = 0, hall = 0, active = true}
  page.news = 1
  day.news, day.rand = news_for(S.day); day.rumor = rumor(day.rand); day.stars0 = S.stars
  K.morning(); novelties(); H.reset()
  cust = nil; lab = false; W.guest_hide(); W.cup_clear(); pot.ids = {}
  W.set_phase(1); st = "news"; G.fill_news(); U.show("news"); U.pop(U.n_panel, 60); A.play("paper"); A.music("m_morning")
end
-- газету можно открыть в любой момент: вне смены это утренний выпуск наступающего дня
local function today()
  if day.active then return day.news, day.rumor end
  local news, r = news_for(S.day); return news, rumor(r)
end
function G.fill_news()
  local news, rum = today()
  local morning = st == "news"            -- выпуск перед открытием: можно идти за стойку
  page.news = page.news or 1
  U.n_day.text = "Выпуск № " .. S.day .. " · «" .. level().name .. "»"
  U.n_go.label.text = morning and "За стойку!" or "Закрыть"
  U.n_box.root.visible = morning; U.n_shop.root.visible = morning
  for i, b in ipairs(U.n_tabs) do b.bg.color = page.news == i and U.C.yel or U.C.gray end
  U.n_demand.visible = page.news == 1
  local items = page.news > 1 and Paper.page(page.news, S, gen(S.seed + S.day * 104729 + page.news)) or nil
  for i, c in ipairs(U.n_cards) do
    c.root.visible = items ~= nil
    if items then c.title.text = items[i][1]; c.text.text = items[i][2] end
  end
  for i, n in ipairs(news) do
    local r = U.n_rows[i]; local tag = D.TAGS[n.tag]
    local pic = "coffee"; if n.tag == "hot" then pic = "hot" elseif n.tag == "cold" then pic = "ice" else for _, g in ipairs(D.ING) do if g.tags[1] == n.tag and unlocked(g) then pic = g.id; break end end end
    r.pic.texture = "res://assets/ui/i_" .. pic .. ".png"; r.t.text = n.text
    r.badge.text = tag.name .. (n.up and "\n×" or "\n×") .. tostring(n.up and D.ECON.up or D.ECON.down):gsub("%.", ","); r.badge.font_size = 17; r.bg.color = n.up and U.C.grn or U.C.gray
  end
  U.n_rumor.text = rum
  local nx = news_for(S.day + 1); U.n_next.text = "Прогноз на завтра: будут скупать " .. D.TAGS[nx[1].tag].name
end
function G.news_tab(i) page.news = i; G.fill_news(); A.play("paper", -8) end
function G.start_day()
  if st == "peek" then G.close_news(); return end
  if st ~= "news" then return end
  Tut.event("start")
  local resume = day.started
  lab = false; enter_serve(); A.music(D.PHASES[day.phase].music); W.set_phase(day.phase)
  if not resume then day.started = true; day.left = level().guests; next_guest(); U.say("Доброе утро!", "Кафе открыто", U.C.yel, 1); A.play("meow", -6)
  elseif cust and cust.wish then W.guest(cust.who.base, cust.wear); show_order() else next_guest() end
  lift_show()
end
function G.peek_news()
  local from = st
  if from ~= "serve" and from ~= "hall" and from ~= "menu" and from ~= "dayend" or from == "serve" and lab then return end
  Tut.event("paper")
  back.peek = from; st = "peek"; page.news = 1; G.fill_news()
  U.show("news")          -- только газета: экраны зала рисуются поверх и перехватывали бы кнопки
  U.lift_set(false); U.pop(U.n_panel, 60); A.play("paper")
end
function G.close_news()
  if st ~= "peek" then return end
  st = back.peek
  if st == "serve" then enter_serve() elseif st == "hall" then U.show("hall"); lift_show() else U.show(st) end
end
function G.lab()
  if st == "serve" then return end
  lab = true; back.lab = day.active and st == "news" and "news" or st == "dayend" and "dayend" or "menu"
  W.guest_hide(); W.cup_clear(); pot.ids = {}; enter_serve(); U.lift_set(false)
  U.order.visible = false; U.hint.text = ""
  U.say("Опыты!", "Новый секретный рецепт = +" .. D.ECON.lab .. " монет", U.C.pink, 1.2); A.play("meow2", -7)
end

function G.shelf(i)
  if st ~= "serve" and st ~= "supply" then return end
  page.shelf = i; A.play("button", -14)
  if st == "serve" then refresh_tray() else G.supply_fill() end
end
function G.ing_cell(i) local g = tray_list()[i]; if g then G.ing(g.id) end end
function G.ing(id)
  if st ~= "serve" then return end
  local g = D.BY[id]
  if not unlocked(g) then
    A.play("meh", -8); U.float(g.name .. (g.need and not own(g.need) and (": нужен " .. EQUIP[g.need] .. " (меню → Кафе)") or (": откроется за " .. floor(g.stars) .. " звёзд")), U.C.white, 0, 40); return
  end
  if not lab and (not cust or not U.order.visible) then return end
  if K.rescue() then U.float("Соседи одолжили продуктов", U.C.yel, 0, 80); refresh_tray() end
  local used = 0; for _, x in ipairs(pot.ids) do if x == id then used = used + 1 end end
  if #pot.ids < 3 and K.have(id) - used <= 0 then          -- пусто: сразу открываем склад на этой полке
    A.play("meh", -8); U.float(g.name .. ": кончилось!", U.C.white, 0, 40); if not lab then G.supply() end; return
  end
  if #pot.ids >= 3 then
    for i, x in ipairs(pot.ids) do if x == id then table.remove(pot.ids, i); W.cup_clear(); for _, y in ipairs(pot.ids) do W.cup_add(D.BY[y].color) end; refresh_tray(); return end end
    A.play("meh", -8); U.float("Стакан полон", U.C.white, 0, 40); return
  end
  pot.ids[#pot.ids + 1] = id; W.cup_temp(pot.ice); W.cup_add(g.color); W.cat("pour", .5); A.play("drop", -5, 1 + #pot.ids * .14); refresh_tray(); hint()
  U.t_info.text = U.t_info.text .. "  ·  " .. D.TAGS[g.tags[1]].name .. (g.tags[2] and (", " .. D.TAGS[g.tags[2]].name) or "")
  Tut.event("ing")
end
function G.temp() if st ~= "serve" then return end; pot.ice = not pot.ice; W.cup_temp(pot.ice); A.play("drop", -8, pot.ice and 1.6 or .7); refresh_tray() end
function G.clear() if st ~= "serve" or #pot.ids == 0 then return end; clear_pot(); A.play("pour", -9, .8); hint() end

function G.mix()
  if st ~= "serve" or #pot.ids == 0 then if st == "serve" then A.play("meh", -8) end; return end
  if not lab and (not cust or not U.order.visible) then return end
  Tut.event("mix")
  st = "mixing"; W.cat("mix", 1.1); W.cup_shake(1.0); A.play("shake", -4); U.hint.text = ""
  self:get_tree():create_timer(1.1, function() G.finish_mix() end)
end
function G.finish_mix()
  if st ~= "mixing" then return end
  local ids, ice = {table.unpack(pot.ids)}, pot.ice
  local sec = secret_of(ids, ice)
  local mine_i, mine = my_find(ids, ice)
  local tags = tags_of(ids, ice)
  local d = {ids = ids, ice = ice, sec = sec, name = sec and sec.name or mine and mine.name or funny_name(ids)}
  local cost = 0; for _, id in ipairs(ids) do cost = cost + D.BY[id].cost end
  local foam = tags.creamy or false
  local new = sec and not found(sec.id)
  if new then S["found_" .. sec.id] = 1; day.new = (day.new or 0) + 1 end
  S.made = S.made + 1
  W.cup_done(foam, sec ~= nil)
  for _, id in ipairs(ids) do K.take(id) end
  local text, stars, earn, calc
  if lab then
    stars = nil; earn = new and D.ECON.lab or 0
    S.coins = S.coins + earn
    if sec then text = sec.text; calc = new and ("Открытие! +" .. D.ECON.lab .. " монет") or "Ингредиенты взяты со склада"
    else text = "Интересно... но это пока не секретный рецепт."; calc = "Ингредиенты взяты со склада" end
    W.cat(sec and "happy" or "idle", 2)
  else
    local w = cust.wish
    local hit, want = 0, 0
    if w.recipe then stars = (sec and sec.id == w.recipe.id) and 3 or 0
    else
      for _, k in ipairs(w.tastes) do want = want + 1; if tags[k] then hit = hit + 1 end end
      if w.temp then want = want + 1; if tags[w.temp] then hit = hit + 1 end end
      local wanted = {}; for _, k in ipairs(w.tastes) do wanted[k] = true end
      local bad = (tags.spicy and not wanted.spicy) or (tags.fishy and not wanted.fishy and cust.id ~= "cat" and cust.id ~= "blackcat")
      if hit == want then stars = bad and 2 or 3 elseif hit * 2 >= want then stars = 1 else stars = 0 end
    end
    local news = M.news(tags, day.news)
    local price, tip = M.drink(cost, stars, news, {level = S.level, secret = sec ~= nil, asked = w.recipe ~= nil, pat = cust.pat})
    local bonus = new and D.ECON.lab or 0
    earn = price + tip
    S.coins = S.coins + earn + bonus; S.stars = S.stars + stars; day.earned = day.earned + earn + bonus; day.stars = day.stars + stars; day.served = day.served + 1
    calc = "цена " .. price .. (tip > 0 and (" + чаевые " .. tip) or "") .. (news > 1 and "  · спрос ×" .. string.format("%.1f", news) or news < 1 and "  · не в моде" or "")
    local say = {[0] = "Фу-у... это не то!", "Ну... пить можно.", "Вкусно! Почти то, что надо.", "Мр-р! Идеально!"}
    local line = "«" .. any(stars >= 2 and cust.who.ok or cust.who.bad) .. "»"
    text = sec and (sec.text .. "\n" .. line) or (line .. "\n" .. say[stars])
    W.cup_serve(); W.guest_react(stars); W.cat(stars >= 2 and "happy" or "sad", 2.2)
    U.order.visible = false; cust.wish = nil
  end
  U.hush(); last = d; st = "result"; SV.store(); money(); U.lift_set(false)
  U.overlay("result", "serve"); U.tray.visible = false; U.hint.text = ""; U.pop(U.r_panel, 50)
  U.r_name.text = d.name; U.set_icons(U.r_icons, ids); U.r_text.text = text; U.r_calc.text = calc
  local n = #ids; for i, ic in ipairs(U.r_icons) do ic.position = Vector2(220 - n * 32 + (i - 1) * 63, 104) end
  U.r_money.text = "+" .. earn
  U.r_money.font_color = earn > 0 and U.C.yel or U.C.gray
  for i, s in ipairs(U.r_stars) do s.visible = stars ~= nil; s.modulate = (stars and i <= stars) and Color(1, .76, .14) or Color(.35, .25, .4, .35) end
  U.r_new.text = new and "СЕКРЕТНЫЙ РЕЦЕПТ ОТКРЫТ!" or sec and "Секретный рецепт" or mine and "Твой рецепт" or "Твоё изобретение"
  U.r_glow.visible = sec ~= nil
  U.r_fav.root.visible = not sec; U.r_rename.root.visible = not sec
  U.r_fav.label.text = mine and "В книге" or "В книгу"
  if new then A.play("magic", -4); U.blink(Color(.8, .6, 1), .45); W.burst("party", V(.8, 2, .3)) elseif stars and stars < 1 then A.play("yuck", -7) elseif not stars or stars >= 2 then A.play("good", -7) else A.play("meh", -7) end
  if earn > 0 then A.play("coin", -8) end
  novelties()
  if stars and stars >= 2 then self:get_tree():create_timer(.5, function() A.play("purr", -5) end) end
end
function G.next()
  if st ~= "result" then return end
  Tut.event("next")
  U.tray.visible = true; clear_pot(); st = "serve"
  if lab then enter_serve(); U.order.visible = false; return end
  W.guest_leave(); enter_serve(); U.order.visible = false
  st = "wait"; self:get_tree():create_timer(.85, function() if st == "wait" then st = "serve"; next_guest(); hint() end end)
end
function G.fav()
  if st ~= "result" or not last or last.sec then return end
  if my_find(last.ids, last.ice) then return end
  local n = my_count() + 1; if n > 30 then U.float("Книга заполнена", U.C.white); return end
  S["my_" .. n] = last.name:gsub("|", "") .. "|" .. table.concat(last.ids, ",") .. "|" .. (last.ice and 1 or 0)
  SV.store(); A.play("buy", -6); U.r_fav.label.text = "В книге"
end
function G.rename()
  if st ~= "result" or not last or last.sec then return end
  last.name = funny_name(last.ids); U.r_name.text = last.name
  local i, m = my_find(last.ids, last.ice)
  if i then S["my_" .. i] = last.name .. "|" .. table.concat(m.ids, ",") .. "|" .. (m.ice and 1 or 0); SV.store() end
end

function G.day_end()
  day.active = false; day.started = false; st = "dayend"; cust = nil; W.guest_hide(); W.cup_clear()
  local wages = math.min(H.wages(), S.coins); S.coins = S.coins - wages
  S.day = S.day + 1; S.total = S.total + day.earned; K.arrive(); H.reset(); SV.store(); money(); viewf = 1; W.view(1); U.lift_set(false)
  U.show("dayend"); U.pop(U.d_panel, 70); A.play("magic", -6); A.play("meow3", -8)
  U.d_money.text = "+" .. U.fmt(day.earned); U.d_sub.text = "монет за день" .. (day.hall > 0 and ("  ·  из залов " .. U.fmt(day.hall)) or "") .. (wages > 0 and ("  ·  зарплата -" .. wages) or "")
  U.d_stats[1].text = tostring(day.served); U.d_stats[2].text = day.served > 0 and string.format("%.1f", day.stars / day.served) or "0"; U.d_stats[3].text = "+" .. (day.new or 0)
  local nx = news_for(S.day)
  local new = M.unlocked_between(day.stars0 or S.stars, S.stars)
  if #new > 0 then U.d_tip.text = "Новое в магазине: " .. new[1] .. (#new > 1 and (" и ещё " .. (#new - 1)) or "") .. "!"
  else U.d_tip.text = "Кот слышал: завтра будут скупать " .. D.TAGS[nx[1].tag].name .. " и " .. D.TAGS[nx[2].tag].name .. "." end
end
function G.next_day() if st == "dayend" then G.open_day() end end

-- ---------- книга ----------
local function book_fill()
  local tab = page.tab
  U.b_tab3.bg.color = tab == 3 and U.C.yel or U.C.gray
  U.b_guests.visible = tab == 3
  U.b_tab1.bg.color = tab == 1 and U.C.yel or U.C.gray; U.b_tab2.bg.color = tab == 2 and U.C.yel or U.C.gray
  if tab == 3 then
    U.b_tab1.bg.color = U.C.gray; U.b_tab2.bg.color = U.C.gray
    local pages = math.ceil(#D.GUESTS / 12); page.book = clamp(page.book, 1, pages)
    for _, r in ipairs(U.b_rows) do r.root.visible = false end
    for i, c in ipairs(U.b_faces) do
      local g = D.GUESTS[(page.book - 1) * 12 + i]; c.root.visible = g ~= nil
      if g then
        local seen = S["seen_" .. g.id] == 1
        c.pic.texture = "res://assets/ui/p_" .. g.id .. ".png"; c.pic.modulate = seen and Color(1, 1, 1, 1) or Color(.16, .08, .2, .55)
        c.name.text = seen and g.name or "???"
      end
    end
    local n = 0; for _, g in ipairs(D.GUESTS) do if S["seen_" .. g.id] == 1 then n = n + 1 end end
    U.b_info.text = floor(page.book) .. " / " .. floor(pages) .. "\nзнакомы " .. n .. " из " .. #D.GUESTS; U.b_info.position = Vector2(-2, -30); U.b_info.size = Vector2(206, 58); U.b_info.font_size = 19
    return
  end
  local total = tab == 1 and #D.SECRETS or my_count()
  local pages = math.max(1, (total + 4) // 5); page.book = clamp(page.book, 1, pages)
  local can = back.book == "serve"
  for i, r in ipairs(U.b_rows) do
    local k = (page.book - 1) * 5 + i
    r.root.visible = k <= total
    if k <= total then
      local ids, name, desc, show
      if tab == 1 then
        local x = D.SECRETS[k]
        if found(x.id) then ids, name, desc, show = x.ing, x.name, x.text .. (x.t == "hot" and " (горячий)" or x.t == "cold" and " (со льдом)" or ""), true
        else
          local first = D.BY[x.ing[1]]; ids, name, show = {unlocked(first) and x.ing[1] or nil}, "??? ??? ???", false
          desc = unlocked(first) and ("Начни с ингредиента «" .. first.name .. "». Всего: " .. #x.ing) or "Нужно новое оборудование"
        end
      else
        local m = my_recipe(k); ids, name, desc, show = m.ids, m.name, m.ice and "Со льдом" or "Горячий", true
      end
      r.name.text = name; r.desc.text = desc; U.set_icons(r.icons, ids)
      local ok = show and can; for _, id in ipairs(ids) do ok = ok and unlocked(D.BY[id]) end
      r.btn.root.visible = ok
    end
  end
  local n = 0; for _, x in ipairs(D.SECRETS) do if found(x.id) then n = n + 1 end end
  U.b_info.text = floor(page.book) .. " / " .. floor(pages) .. "\nоткрыто " .. n .. " из " .. #D.SECRETS
  U.b_info.position = Vector2(-2, -30); U.b_info.size = Vector2(206, 58); U.b_info.font_size = 19
  if tab == 2 and total == 0 then U.b_info.text = "Пока пусто: свари что-нибудь и нажми «В книгу»" end
end
function G.book()
  if st ~= "menu" and st ~= "serve" then return end
  back.book = st; st = "book"; page.book = 1; book_fill(); if back.book == "serve" then U.overlay("book", "serve") else U.show("book") end; U.lift_set(false); U.pop(U.b_panel, 60); A.play("paper")
end
function G.book_tab(k) page.tab = k; page.book = 1; book_fill() end
function G.book_page(k) page.book = page.book + k; book_fill(); A.play("paper", -8) end
function G.brew(i)
  if st ~= "book" then return end
  local k = (page.book - 1) * 5 + i
  local ids, ice
  if page.tab == 1 then local x = D.SECRETS[k]; ids, ice = x.ing, x.t == "cold" else local m = my_recipe(k); ids, ice = m.ids, m.ice end
  G.back()
  if not lab and (not cust or not U.order.visible) then return end
  local need = {}; for _, id in ipairs(ids) do need[id] = (need[id] or 0) + 1; if K.have(id) < need[id] then A.play("meh", -8); U.float(D.BY[id].name .. ": нет на складе", U.C.white, 0, 40); return end end
  clear_pot(); pot.ice = ice; W.cup_temp(ice)
  for _, id in ipairs(ids) do pot.ids[#pot.ids + 1] = id; W.cup_add(D.BY[id].color) end
  W.cat("pour", .6); A.play("pour", -6); refresh_tray()
end

-- ---------- магазин: кафе, наряды, декор, этажи и команда ----------
local function team_list()
  local l = {}
  for f = 2, D.TOP do
    local F = D.FLOORS[f]
    if H.open(f) then
      local n = H.tables(f)
      l[#l + 1] = {id = "table" .. f, table_ = f, name = "Столик: " .. F.name, text = "Сейчас " .. floor(n) .. " из 4", price = F.tables[n], icon = "i_box", done = n >= 4}
    end
  end
  for _, b in ipairs(D.BARISTAS) do
    l[#l + 1] = {id = "barista_" .. b.id, barista = b, name = "Бариста " .. b.name, text = b.text .. ". Напиток за " .. b.speed .. " с, в день " .. b.wage .. " монет", price = b.price, stars = b.stars, icon = "i_chef", done = H.hired(b.id), locked = not H.open(2)}
  end
  return l
end
local function shop_list()
  if page.stab == 4 then return team_list() end
  local l = {}
  if page.stab == 5 then
    for f = 2, D.TOP do
      local F = D.FLOORS[f]
      l[#l + 1] = {id = "floor" .. f, floor = f, name = floor(f) .. " этаж: " .. F.name, text = F.text .. ". Напитки здесь дороже на " .. floor((F.bonus - 1) * 100 + .5) .. "%",
        price = F.price, stars = F.stars, icon = "i_floors", done = H.open(f), locked = not H.open(f - 1)}
      for _, d in ipairs(D.HDECOR) do                   -- под каждым залом его вещи
        if d.f == f then
          l[#l + 1] = {id = "h_" .. d.id, hdec = d, name = d.name, text = F.name .. ": цены в зале +5%", price = d.price, stars = d.stars, icon = "i_h_" .. d.id, done = own("h_" .. d.id), locked = not H.open(f)}
        end
      end
    end
    return l
  end
  if page.stab == 2 then
    for _, a in ipairs(D.ACC) do l[#l + 1] = {id = "a_" .. a.id, acc = a, name = a.name, text = "Наряд для котика " .. D.SLOTS[a.slot], price = a.price, stars = a.stars, icon = "i_a_" .. a.id} end
  elseif page.stab == 3 then
    for _, d in ipairs(D.DECOR) do l[#l + 1] = {id = "d_" .. d.id, dec = d, name = d.name, text = "Уют в кафе: чаевые больше", price = d.price, stars = d.stars, icon = "i_d_" .. d.id} end
  else
    for _, x in ipairs(D.SHOP) do if not x.after or own(x.after) or x.after == "level2" and S.level >= 2 then l[#l + 1] = x end end
  end
  return l
end
local function shop_fill()
  local l = shop_list(); local pages = math.max(1, (#l + 7) // 8); page.shop = clamp(page.shop, 1, pages)
  for i, b in ipairs(U.h_tabs) do b.bg.color = page.stab == i and U.C.yel or U.C.gray end
  U.h_page.text = floor(page.shop) .. " / " .. floor(pages)
  for i, r in ipairs(U.h_rows) do
    local x = l[(page.shop - 1) * 8 + i]; r.root.visible = x ~= nil
    if x then
      r.pic.texture = "res://assets/ui/" .. x.icon .. ".png"; r.pic.modulate = x.icon:sub(1, 2) == "i_" and U.C.white or U.C.pur
      r.name.text = x.name; r.desc.text = x.text
      local team = page.stab >= 4
      local have = team and x.done or not team and own(x.id)
      local worn = x.hat and S.hat == x.id or x.acc and S["wear_" .. x.acc.slot] == x.acc.id
      local wears = x.hat or x.acc
      local need = not have and not x.locked and x.stars ~= nil and S.stars < x.stars
      r.btn.label.text = x.locked and (x.floor and ("Сначала " .. floor(x.floor - 1) .. " эт.") or x.hdec and ("Нужен " .. floor(x.hdec.f) .. " эт.") or "Нужен зал") or need and U.fmt(x.stars) or not have and U.fmt(x.price) or wears and (worn and "Снять" or "Надеть") or x.barista and "В команде" or x.table_ and "Все стоят" or x.floor and "Твой зал" or "Куплено"
      r.btn.label.font_size = x.locked and 15 or 19
      r.btn.icon.visible = not have and not x.locked and not need
      r.star.visible = need
      if need then r.desc.text = x.text .. ". Откроется за звёзды" end
      r.btn.bg.color = have and (wears and U.C.blu or U.C.gray) or need and U.C.pur or (not x.locked and S.coins >= x.price and U.C.grn or U.C.gray)
      r.x = x
    end
  end
  money()
end
function G.shop(tab)
  if st ~= "menu" and st ~= "news" and st ~= "dayend" and st ~= "hall" then return end
  back.shop = st; st = "shop"; page.shop = 1; page.stab = tab or 1; shop_fill(); U.show("shop"); U.lift_set(false); U.pop(U.h_panel, 60)
end
function G.shop_tab(k) page.stab = k; page.shop = 1; shop_fill() end
function G.shop_page(k) page.shop = page.shop + k; shop_fill() end
local function put_on(x)       -- надеть или снять вещь на котика
  if x.hat then S.hat = S.hat == x.id and "" or x.id; if S.hat ~= "" then S.wear_head = "" end
  else
    local k = "wear_" .. x.acc.slot
    S[k] = S[k] == x.acc.id and "" or x.acc.id
    if x.acc.slot == "head" and S[k] ~= "" then S.hat = "" end
  end
  dress_cat()
end
function G.buy(i)
  if st ~= "shop" then return end
  local x = U.h_rows[i].x; if not x then return end
  if page.stab < 4 and own(x.id) then
    if x.hat or x.acc then put_on(x); SV.store(); shop_fill() end
    return
  end
  if x.locked or x.done then A.play("meh", -8); return end
  if x.stars and S.stars < x.stars then A.play("meh", -6); U.float("Нужно ещё звёзд: " .. U.fmt(x.stars - S.stars), U.C.white, 0, 60); return end
  if S.coins < x.price then A.play("meh", -6); U.float("Не хватает " .. U.fmt(x.price - S.coins), U.C.white, 0, 60); return end
  S.coins = S.coins - x.price; A.play("buy", -5); A.play("meow2", -8)
  if x.floor then
    S.floors = x.floor; S["tables_" .. x.floor] = 1; U.blink(Color(1, .9, .6), .9); U.say(D.FLOORS[x.floor].title .. "!", day.active and "Жми кнопку этажа справа в кафе" or "Откроется в кафе: кнопка этажа справа", U.C.yel, 1.6); A.play("magic", -5)
  elseif x.table_ then
    S["tables_" .. x.table_] = H.tables(x.table_) + 1
  elseif x.barista then
    S["barista_" .. x.barista.id] = 1; U.say(x.barista.name .. " в команде!", nil, U.C.pink, 1.1)
  else
    S["own_" .. x.id] = 1
    if x.hat or x.acc then put_on(x)
    elseif x.dec or x.hdec then decorate(); A.play("magic", -8)
    else
      novelties()
      if x.id == "level2" or x.id == "level3" then
        S.level = x.id == "level2" and 2 or 3; W.set_level(S.level); U.blink(Color(1, .9, .6), .9); U.say(D.LEVELS[S.level].name .. "!", "Как красиво стало", U.C.yel, 1.3); A.play("magic", -5)
      end
    end
  end
  SV.store(); shop_fill()
end

-- ---------- склад ----------
local function today_news() return day.active and day.news or (news_for(S.day)) end
local function supply_fill()
  local news = today_news()
  local list = D.ON[D.SHELVES[page.shelf].id]
  for i, t in ipairs(U.a_tabs) do t.bg.color = page.shelf == i and U.C.yel or U.C.sand end
  for i, c in ipairs(U.a_cells) do
    local g = list[i]; c.root.visible = g ~= nil
    if g then
      local open = unlocked(g)
      local have, come, room = K.have(g.id), K.coming(g.id), K.room(g.id)
      c.pic.texture = "res://assets/ui/i_" .. g.id .. ".png"
      c.pic.modulate = open and Color(1, 1, 1, 1) or Color(.35, .28, .4, .55); c.lock.visible = not open
      c.name.text = g.name; c.name.font_size = utf8.len(g.name) > 13 and 14 or 17
      c.count.text = open and (floor(have) .. "/" .. floor(K.cap()) .. (come > 0 and (" +" .. floor(come)) or "")) or lockline(g)
      c.count.font_size = open and 21 or 16
      c.count.font_color = not open and U.C.dim or have <= 1 and U.C.red or have <= 3 and Color(.85, .5, 0) or U.C.ink
      c.price.text = not open and "" or room <= 0 and "полно" or ("+" .. floor(math.min(5, room)) .. " за " .. floor(K.price(g.id, news)))
      c.price.font_color = open and K.hot(g.id, news) and U.C.red or U.C.dim
      c.bg.color = not open and U.C.gray or (room > 0 and S.coins >= K.price(g.id, news)) and U.C.cream or U.C.sand
    end
  end
  local n = K.total()
  U.a_info.text = n > 0 and ("Курьер в пути: " .. floor(n) .. " шт., приедет через " .. floor(K.eta()) .. " с") or ("Заказ едет " .. floor(K.delivery()) .. " с. Красная цена — сегодня это все скупают.")
  U.a_auto.root.visible = own("manager"); U.a_auto.label.text = S.auto == 1 and "Завхоз: вкл" or "Завхоз: выкл"; U.a_auto.bg.color = S.auto == 1 and U.C.grn or U.C.gray
  money()
end
function G.supply_fill() supply_fill() end
function G.supply()
  if st ~= "menu" and st ~= "news" and st ~= "dayend" and st ~= "serve" and st ~= "hall" then return end
  if lab then return end
  back.supply = st; st = "supply"; supply_fill()
  U.show("supply"); U.lift_set(false); U.hush(); U.pop(U.a_panel, 60); A.play("paper")
end
function G.order(i)
  if st ~= "supply" then return end
  local g = D.ON[D.SHELVES[page.shelf].id][i]; if not g then return end
  if not unlocked(g) then A.play("meh", -8); U.float("Откроется: " .. lockline(g), U.C.white, 0, 60); return end
  local ok, why = K.order(g.id, today_news())
  if ok then A.play("coin", -8) else A.play("meh", -8); U.float(why == "full" and "Полка полна" or "Не хватает монет", U.C.white, 0, 60) end
  SV.store(); supply_fill()
end
-- одна кнопка на всё: в меню, за стойкой, в залах и на складе
local restockT = 0
local function restock_button()
  local _, cost, count, short = K.plan(today_news())
  local b = U.restock
  local coming = K.total()
  local text, col
  if count > 0 then text, col = "Пополнить · " .. floor(cost), K.low() and U.C.red or U.C.grn
  elseif coming > 0 then text, col = "Курьер: " .. floor(K.eta()) .. " с", U.C.blu
  elseif short > 0 then text, col = "Нужны монеты", U.C.gray
  else text, col = "Склад полон", U.C.gray end
  b.label.text = text; b.bg.color = col
  U.a_all.label.text = count > 0 and ("Пополнить всё · " .. floor(cost)) or text; U.a_all.bg.color = count > 0 and U.C.grn or col
end
function G.restock()
  if st ~= "menu" and st ~= "serve" and st ~= "hall" and st ~= "supply" then return end
  local spent, count = K.restock(today_news())
  if count > 0 then
    A.play("buy", -6); U.float("Заказано " .. floor(count) .. " шт. за " .. floor(spent) .. " · курьер через " .. floor(K.eta()) .. " с", U.C.yel, 0, 60); Tut.event("restock")
  else
    local _, _, _, short = K.plan(today_news())
    A.play("meh", -8); U.float(short > 0 and "Не хватает монет" or K.total() > 0 and ("Всё уже едет: " .. floor(K.eta()) .. " с") or "Все полки полные", U.C.white, 0, 60)
  end
  restockT = 0; SV.store(); money()
  if st == "supply" then supply_fill() elseif st == "serve" then refresh_tray() end
end
function G.auto_toggle() S.auto = 1 - S.auto; SV.store(); supply_fill() end
local supplyT = 0
local function delivery_tick(dt)
  if st == "load" or st == "pause" or st == "settings" then return end
  local n = K.update(dt)
  if n > 0 then
    U.float("Поставка приехала: " .. floor(n) .. " шт.", U.C.white, 0, 80); A.play("bell", -10); SV.store(); restockT = 0
    if st == "serve" then refresh_tray() elseif st == "supply" then supply_fill() end
  end
  if day.active and day.started and not lab then
    supplyT = supplyT - dt
    if supplyT <= 0 then
      supplyT = 1
      local before = K.total(); K.auto(day.news); if K.total() ~= before then money(); if st == "serve" then refresh_tray() end end
    end
  end
  restockT = restockT - dt
  local show = st == "hall" or st == "serve" and not lab
  U.restock.root.visible = show
  if restockT <= 0 then restockT = .4; if show or st == "supply" then restock_button() end; if st == "supply" then supply_fill() end end
end

-- ---------- этажи ----------
function G.floor(f)
  if (st ~= "serve" and st ~= "hall") or lab or not day.active or not H.open(f) then return end
  if f == viewf then return end
  U.hush(); A.play("button", -10)
  if f == 1 then enter_serve(); U.blink(Color(1, .93, .8), .5); return end
  st = "hall"; viewf = f; W.view(f); U.show("hall"); lift_show(); U.blink(Color(1, .93, .8), .5)
  U.w_title.text = D.FLOORS[f].title
  money()
end
-- нажали на пузырь над гостем: обслужить самому
function G.table_tap(i)
  if st ~= "hall" then return end
  local g = H.floor[viewf].seats[i].g
  if not g or g.state ~= "wait" then return end
  local earn = H.serve(viewf, i, day.news, true)
  if not earn then A.play("meh", -7); U.float("Нет на складе: " .. D.TAGS[g.want].name, U.C.white, 0, 40); return end
  day.earned = day.earned + earn; day.hall = day.hall + earn
  U.float_at("+" .. earn, U.C.yel, W.seat_screen(i))
  A.play("coin", -8); A.play("good", -12); money(); SV.store()
end
function G.buy_table()
  if st ~= "hall" then return end
  local n = H.tables(viewf); local price = D.FLOORS[viewf].tables[n]
  if not price then return end
  if S.coins < price then A.play("meh", -6); U.float("Не хватает " .. U.fmt(price - S.coins), U.C.white, 0, 60); return end
  S.coins = S.coins - price; S["tables_" .. viewf] = n + 1; A.play("buy", -5); SV.store(); money()
end
local function halls_tick(dt)
  if not day.active or not day.started or lab then return end
  if st ~= "serve" and st ~= "wait" and st ~= "mixing" and st ~= "result" and st ~= "hall" and st ~= "supply" then return end
  if st ~= "supply" then
    for _, e in ipairs(H.update(dt, day.news, taste_open())) do
      day.earned = day.earned + e.earn; day.hall = day.hall + e.earn; money()
      if st == "hall" and viewf == e.f then U.float_at("+" .. e.earn, U.C.yel, W.seat_screen(e.i)); A.play("coin", -12) end
      U.lift_badge()
    end
  end
end

-- ---------- общие экраны ----------
function G.back()
  if st == "book" then st = back.book; if st == "serve" then enter_serve() else st = "menu"; U.show("menu") end
  elseif st == "shop" then st = back.shop; if st == "news" then G.fill_news() end; U.show(st); if st == "hall" then lift_show() end
  elseif st == "supply" then
    st = back.supply
    if st == "serve" then enter_serve() elseif st == "hall" then U.show("hall"); lift_show() else if st == "news" then G.fill_news() end; U.show(st) end
  elseif st == "settings" then st = back.settings; if st == "pause" then U.overlay("pause", viewf == 1 and "serve" or "hall") else U.show("menu") end
  end
  SV.store(); money()
end
function G.menu()
  U.hush(); st = "menu"; lab = false; cust = day.active and cust or nil; W.guest_hide(); W.cup_clear(); pot.ids = {}; viewf = 1; W.view(1); U.lift_set(false)
  U.show("menu"); U.layout()   -- сперва на места: иначе повторный «вылет» сдвигает кнопки
  U.pop(U.logo, -40); U.pop(U.m_play.root, 50); U.pop(U.m_row, 50); money(); SV.store(); A.music("m_menu")
  U.m_play.label.text = day.active and "Вернуться в кафе" or ("Открыть кафе · день " .. S.day)
  U.m_play.label.font_size = 24
end
function G.pause()
  if st ~= "serve" and st ~= "hall" then return end
  if lab then
    lab = false; local b = back.lab; W.cup_clear(); pot.ids = {}
    if b == "news" then st = "news"; W.set_phase(day.phase); G.fill_news(); U.show("news") elseif b == "dayend" then st = "dayend"; U.show("dayend") else G.menu() end
    return
  end
  back.pause = st; st = "pause"; U.overlay("pause", viewf == 1 and "serve" or "hall"); U.lift_set(false)
end
function G.resume()
  if st ~= "pause" then return end
  if back.pause == "hall" then st = "hall"; U.show("hall"); lift_show() else enter_serve() end
end
function G.settings()
  if st ~= "menu" and st ~= "pause" then return end
  back.settings = st; st = "settings"; G.settings_fill(); U.show("settings")
end
function G.settings_fill()
  U.s_snd.label.text = S.sound == 1 and "Звуки: вкл" or "Звуки: выкл"; U.s_snd.bg.color = S.sound == 1 and U.C.grn or U.C.gray
  U.s_mus.label.text = S.music == 1 and "Музыка: вкл" or "Музыка: выкл"; U.s_mus.bg.color = S.music == 1 and U.C.grn or U.C.gray
  U.s_gfx.label.text = S.gfx == 1 and "Графика: красиво" or "Графика: быстро"
end
function G.tut_ok() Tut.ok(); A.play("button", -10) end
function G.tut_skip() Tut.skip(); hint() end
function G.tut_again() Tut.reset(); U.float("Обучение начнётся с меню", U.C.yel, 0, 60) end
function G.toggle(k) S[k] = 1 - S[k]; A.on = S.sound == 1; A.mus = S.music == 1; W.gfx(S.gfx == 1); SV.store(); G.settings_fill() end

-- ---------- робот для проверки (файл bot в папке сохранений) ----------
-- погладить кота или ткнуть гостя
local wasDown = false
local function touch()
  local down = Input.is_mouse_button_pressed(1)
  if down and not wasDown and (st == "menu" or st == "serve") then
    local m = Input.get_mouse_position()
    local function near(what, r) local p = W.screen(what); return math.abs(m.x - p.x) < r * U.k and math.abs(m.y - p.y) < r * 1.1 * U.k end
    if near("paper", 66) then G.peek_news()
    elseif near("cat", 95) then W.pet(); A.play("purr", -4); A.play(({"meow", "meow2", "meow3"})[rnd(3)], -12, 1.1 + rnd() * .3); U.bubble(D.PURR[rnd(#D.PURR)], W.screen("cat") - Vector2(-150 * U.k, 40 * U.k), 1.6)
    elseif st == "serve" and cust and cust.wish and near("guest", 90) then W.guest_poke(); U.bubble(rnd() < .5 and any(cust.who.hi) or any(D.CHAT), W.screen("guest") + Vector2(215 * U.k, 90 * U.k), 1.8); A.play("meow2", -10, .8) end
  end
  wasDown = down
end

local botT = 0
local function autoplay(dt)
  botT = botT - dt; if botT > 0 then return end
  botT = dbg.pace or .5
  if st == "news" then G.start_day()
  elseif st == "serve" and (lab or (cust and U.order.visible)) then
    if #pot.ids == 0 then
      local w = cust and cust.wish
      if w and w.temp and (w.temp == "cold") ~= pot.ice then G.temp() end
      if lab then local x = D.SECRETS[dbg.secret or 1]; for _, id in ipairs(x.ing) do G.ing(id) end
      elseif w.recipe then for _, id in ipairs(w.recipe.ing) do G.ing(id) end
      else for _, k in ipairs(w.tastes) do for _, g in ipairs(D.ING) do if unlocked(g) and g.tags[1] == k and K.have(g.id) > 0 then G.ing(g.id); break end end end end
      if #pot.ids == 0 then for _, g in ipairs(D.ING) do if unlocked(g) and K.have(g.id) > 0 then G.ing(g.id); break end end end
      if #pot.ids == 0 then G.restock() end
    elseif dbg.hold ~= 1 then G.mix() end
  elseif st == "result" then print(string.format("гость: %s | %s | %s | монет %d", cust and cust.id or "-", last.name, U.r_calc.text, S.coins)); if dbg.hold ~= 2 then G.next() end
  elseif st == "dayend" then print("день закрыт: " .. day.earned); if dbg.hold ~= 3 then G.next_day() end
  elseif st == "hall" then for i = 1, 4 do local g = H.floor[viewf].seats[i].g; if g and g.state == "wait" and g.pat < .5 then G.table_tap(i); break end end
  end
end

-- ---------- загрузка и цикл ----------
local loadn = 0
function _ready()
  math.randomseed(Time.get_ticks_usec() % 1000003 + os.time()); SV.load()
  if S.seed == 0 then S.seed = rnd(1, 1000000) end
  M.upgrade_save()
  local b = load_text("bot"); if b then for k, v in b:gmatch("(%w+)=(%w+)") do dbg[k] = tonumber(v) or v end; bot = dbg.bot == 1; if dbg.seed then math.randomseed(dbg.seed); S.seed = dbg.seed end end
  U.host = self; U.snd = function(n) A.play(n, -10) end; A.on = S.sound == 1; A.mus = S.music == 1
  W.init(self); A.init(self); U.build(self, G)
  -- для проверки: floors=3 tables=4 staff=4 открывают всё сразу
  if dbg.floors then S.floors = dbg.floors; for f = 2, D.TOP do S["tables_" .. f] = dbg.tables or 4 end end
  if dbg.staff then for i = 1, dbg.staff do S["barista_b" .. i] = 1 end end
  if dbg.rich then S.coins = dbg.rich end
  if dbg.stars then S.stars = dbg.stars end
  if dbg.shelf then page.shelf = dbg.shelf end
  if dbg.decor then for _, d in ipairs(D.DECOR) do S["own_d_" .. d.id] = 1 end; for _, d in ipairs(D.HDECOR) do S["own_h_" .. d.id] = 1 end end
  if bot and not dbg.tut then S.tut = 99 end
  if dbg.tut then S.tut = dbg.tut end
  K.refresh()
  if dbg.head then S.wear_head = dbg.head; S.hat = "" end; if dbg.face then S.wear_face = dbg.face end; if dbg.neck then S.wear_neck = dbg.neck end
  W.set_level(S.level); W.set_phase(1); dress_cat(); decorate(); W.gfx(S.gfx == 1)
  U.show("load"); A.music("m_menu")
end
function _process(dt)
  t = t + dt
  local w, h = screen_size(); if w ~= U.w or h ~= U.h then U.layout() end
  A.update(dt, st == "pause" or st == "settings")
  W.update(dt, t)
  if st == "load" then
    -- по кадру на каждое время суток: текстуры грузятся заранее, без рывков в игре
    loadn = loadn + 1
    if loadn <= 4 then W.set_phase(loadn) end
    U.bar(U.l_bar, 432, 36, loadn / 8); U.l_rays.modulate = Color(1, .9, .65, .55 + math.sin(t * 4) * .15)
    W.camera(dt, t, "menu", true)
    if loadn >= 8 then
      W.set_phase(dbg.phase or 3); G.menu()
      if dbg.screen == "news" then G.open_day() elseif dbg.screen == "book" then G.book() elseif dbg.screen == "shop" then G.shop() elseif dbg.screen == "lab" then G.lab() elseif dbg.screen == "settings" then G.settings() elseif dbg.screen == "supply" then G.supply() elseif dbg.screen == "team" then G.shop(4) elseif dbg.screen == "guests" then for _, g in ipairs(D.GUESTS) do if rnd() < .7 then S["seen_" .. g.id] = 1 end end; G.book(); G.book_tab(3) elseif bot then G.open_day() end
      if dbg.screen == "menu" then G.menu() end
      if dbg.tab then G.shop(dbg.tab); if dbg.page then G.shop_page(dbg.page - 1) end end
      if dbg.buy then G.buy(dbg.buy) end
      if dbg.paper then G.menu(); G.peek_news(); if dbg.paper > 1 then G.news_tab(dbg.paper) end end
    end
    return
  end
  if st == "menu" then
    -- в меню время суток плавно сменяется: видно весь свет
    if not day.active and not dbg.phase then
      local p = (floor(t / 7) + 2) % 4 + 1
      if p ~= W.phase then W.set_phase(p); U.blink(U.rgb(D.PHASES[p].hor), .35) end
    end
    local s = 1 + math.sin(t * 3) * .02; U.m_play.root.size = Vector2(320 * s, 76 * s)
  end
  if (st == "serve" or st == "hall") and not lab and cust and cust.wish and cust.shown and not Tut.active() then
    cust.pat = math.max(0, cust.pat - dt / (own("cushion") and 70 or 45) * (st == "hall" and .4 or 1))
    if cust.pat < .55 and not cust.chat and st == "serve" then cust.chat = true; U.bubble(any(D.CHAT), W.screen("guest") + Vector2(215 * U.k, 90 * U.k), 2.6) end
    U.bar(U.o_pat, 330, 14, cust.pat); U.o_pat.color = cust.pat > .5 and U.C.grn or cust.pat > .2 and U.C.yel or U.C.red
  end
  halls_tick(dt); delivery_tick(dt)
  Tut.update(dt, st, st ~= "serve" or not lab and U.order.visible, W.screen)
  if viewf ~= 1 then W.hall_update(dt, t, H); U.hall_update(W, H, viewf) end
  if dbg.view and st == "serve" and day.started and dbg.view > 1 then G.floor(dbg.view) end
  if Input.is_action_just_pressed("pause") then
    if st == "serve" or st == "hall" then G.pause() elseif st == "pause" then G.resume() elseif st == "book" or st == "shop" or st == "settings" or st == "supply" then G.back() elseif st == "peek" then G.close_news() end
  end
  if Input.is_action_just_pressed("accept") then
    if st == "menu" then G.open_day() elseif st == "news" or st == "peek" then G.start_day() elseif st == "serve" then G.mix() elseif st == "result" then G.next() end
  end
  if st == "serve" then for i = 1, 9 do if Input.is_action_just_pressed("ing" .. i) then G.ing_cell(i) end end; if Input.is_action_just_pressed("temp") then G.temp() end end
  if bot then autoplay(dt) else touch() end
  local mode = (st == "menu" and "menu") or (st == "result" and "result") or "play"
  W.camera(dt, t, mode)
end
