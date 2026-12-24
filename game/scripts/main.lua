-- Кот-бариста. Состояния: load → menu → news → serve ⇄ (mixing → result) → dayend; lab, book, shop, pause, settings
local D = require("scripts/data")
local W = require("scripts/world")
local U = require("scripts/ui")
local A = require("scripts/sound")
local SV = require("scripts/save")
local S = SV.data
local function V(x, y, z) return Vector3(x, y, z) end

local G = {}
local st, t = "load", 0
local back = {}                       -- куда вернуться из книги, магазина и настроек
local day = {}                        -- текущий день
local cust = nil                      -- текущий гость
local pot = {ids = {}, ice = false}   -- что в стакане
local lab = false
local last = nil                      -- последний напиток (для карточки результата)
local page = {book = 1, tab = 1, shop = 1}
local bot, dbg = nil, {}
local rnd = math.random

local function own(id) return S["own_" .. id] == 1 end
local function found(id) return S["found_" .. id] == 1 end
local function unlocked(g) return not g.need or own(g.need) end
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
local function money() local c = U.fmt(S.coins); U.m_coins.text = c; U.s_coins.text = c; U.h_coins.text = c end
local function refresh_tray()
  for _, c in ipairs(U.cells) do
    local g = D.BY[c.id]; local open = unlocked(g)
    local k = 0; for _, id in ipairs(pot.ids) do if id == c.id then k = k + 1 end end
    c.bg.color = not open and U.C.gray or k > 0 and U.rgb(g.color) or U.C.sand
    c.pic.visible = open; c.lock.visible = not open; c.lab.text = open and g.name or "?"; c.lab.font_size = #g.name > 20 and 12 or 15
    c.n.text = k > 0 and ("×" .. k) or ""
  end
  U.t_temp.bg.color = pot.ice and U.C.blu or U.C.red; U.t_templab.text = pot.ice and "Со льдом" or "Горячий"
  U.t_temp.icon.texture = "res://assets/ui/" .. (pot.ice and "i_ice" or "i_hot") .. ".png"
  local cost, names = 0, {}
  for _, id in ipairs(pot.ids) do cost = cost + D.BY[id].cost; names[#names + 1] = D.BY[id].name end
  U.t_info.text = #names == 0 and "Выбери до трёх ингредиентов — что получится?" or (table.concat(names, " + ") .. "   (себестоимость " .. cost .. ")")
  U.t_mix.bg.color = #pot.ids > 0 and U.C.grn or U.C.gray; U.t_mix.label.text = lab and "Смешать!" or "Подать!"
  U.t_clear.bg.color = #pot.ids > 0 and U.C.yel or U.C.gray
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
  U.order.visible = true; U.pop(U.order, -30)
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
  cust = {id = g.id, name = g.name, pat = 1, wish = new_wish(), who = g}
  W.guest(g.id); U.order.visible = false
  local c = cust
  self:get_tree():create_timer(.8, function() if cust == c and (st == "serve" or st == "pause" or st == "book") then show_order(); U.bubble(c.who.hi, W.screen("guest") + Vector2(215 * U.k, 90 * U.k), 2.4); A.play("bell", -10); A.play(({"meow", "meow2", "meow3"})[rnd(3)], -9, .8 + rnd() * .5) end end)
end

local function hint()
  if S.day > 1 or lab then U.hint.text = ""; return end
  if day.served == 0 then U.hint.text = #pot.ids == 0 and "Гость хочет сладкого: нажми на Мёд или Шоколад" or "Теперь жми «Подать!»"
  elseif day.served == 1 then U.hint.text = "Вверху кнопка с газетой: смотри, что сегодня скупают"
  elseif day.served == 2 then U.hint.text = "Пробуй сочетания: есть 24 секретных рецепта!"
  else U.hint.text = "" end
end

local function enter_serve()
  st = "serve"; U.show("serve"); U.order.visible = not lab and cust ~= nil and cust.wish ~= nil
  U.s_book.root.visible = true; U.s_news.root.visible = true; clockline(); money(); refresh_tray(); hint()
end

function G.open_day()
  if day.active then A.play("paper"); st = "news"; G.fill_news(); U.show("news"); return end
  day = {phase = 1, left = 0, served = 0, earned = 0, stars = 0, new = 0, active = true}
  day.news, day.rand = news_for(S.day); day.rumor = rumor(day.rand)
  cust = nil; lab = false; W.guest_hide(); W.cup_clear(); pot.ids = {}
  W.set_phase(1); st = "news"; G.fill_news(); U.show("news"); U.pop(U.n_panel, 60); A.play("paper"); A.music("m_morning")
end
function G.fill_news()
  U.n_day.text = "Свежий выпуск · день " .. S.day .. " · «" .. level().name .. "»"
  for i, n in ipairs(day.news) do
    local r = U.n_rows[i]; local tag = D.TAGS[n.tag]
    local pic = "coffee"; if n.tag == "hot" then pic = "hot" elseif n.tag == "cold" then pic = "ice" else for _, g in ipairs(D.ING) do if g.tags[1] == n.tag and unlocked(g) then pic = g.id; break end end end
    r.pic.texture = "res://assets/ui/i_" .. pic .. ".png"; r.t.text = n.text
    r.badge.text = tag.name .. (n.up and "\n×1,8" or "\n×0,6"); r.badge.font_size = 17; r.bg.color = n.up and U.C.grn or U.C.gray
  end
  U.n_rumor.text = day.rumor
  local nx = news_for(S.day + 1); U.n_next.text = "Прогноз на завтра: будут скупать " .. D.TAGS[nx[1].tag].name
end
function G.start_day()
  if st == "peek" then enter_serve(); U.order.visible = cust ~= nil and cust.wish ~= nil; return end
  if st ~= "news" then return end
  local resume = day.started
  lab = false; enter_serve(); A.music(D.PHASES[day.phase].music); W.set_phase(day.phase)
  if not resume then day.started = true; day.left = level().guests; next_guest(); U.say("Доброе утро!", "Кафе открыто", U.C.yel, 1); A.play("meow", -6)
  elseif cust and cust.wish then W.guest(cust.id); show_order() else next_guest() end
end
function G.peek_news()
  if st ~= "serve" or lab then return end
  st = "peek"; G.fill_news(); U.overlay("news", "serve"); U.pop(U.n_panel, 60); A.play("paper")
end
function G.lab()
  if st == "serve" then return end
  lab = true; back.lab = day.active and st == "news" and "news" or st == "dayend" and "dayend" or "menu"
  W.guest_hide(); W.cup_clear(); pot.ids = {}; enter_serve()
  U.order.visible = false; U.s_news.root.visible = false; U.hint.text = ""
  U.say("Опыты!", "Новый секретный рецепт = +30 монет", U.C.pink, 1.2); A.play("meow2", -7)
end

function G.ing(id)
  if st ~= "serve" then return end
  local g = D.BY[id]
  if not unlocked(g) then A.play("meh", -8); U.float("Купи в разделе «Ремонт»", U.C.white, 0, 40); return end
  if not lab and (not cust or not U.order.visible) then return end
  if #pot.ids >= 3 then
    for i, x in ipairs(pot.ids) do if x == id then table.remove(pot.ids, i); W.cup_clear(); for _, y in ipairs(pot.ids) do W.cup_add(D.BY[y].color) end; refresh_tray(); return end end
    A.play("meh", -8); U.float("Стакан полон", U.C.white, 0, 40); return
  end
  pot.ids[#pot.ids + 1] = id; W.cup_temp(pot.ice); W.cup_add(g.color); W.cat("pour", .5); A.play("drop", -5, 1 + #pot.ids * .14); refresh_tray(); hint()
end
function G.temp() if st ~= "serve" then return end; pot.ice = not pot.ice; W.cup_temp(pot.ice); A.play("drop", -8, pot.ice and 1.6 or .7); refresh_tray() end
function G.clear() if st ~= "serve" or #pot.ids == 0 then return end; clear_pot(); A.play("pour", -9, .8); hint() end

function G.mix()
  if st ~= "serve" or #pot.ids == 0 then if st == "serve" then A.play("meh", -8) end; return end
  if not lab and (not cust or not U.order.visible) then return end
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
  local text, stars, earn, calc
  if lab then
    stars = nil; earn = new and 30 or -cost
    S.coins = math.max(0, S.coins + earn)
    if sec then text = sec.text; calc = new and "Открытие! +30 монет" or ("Ингредиенты: -" .. cost)
    else text = "Интересно... но это пока не секретный рецепт."; calc = "Ингредиенты: -" .. cost end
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
    local news = 1
    for _, n in ipairs(day.news) do if tags[n.tag] then news = news * (n.up and 1.8 or .6) end end
    news = math.min(news, 2.6)
    local sm = ({[0] = .5, 1.1, 1.6, 2.2})[stars]
    local base = cost + 6 + 2 * #ids
    local price = base * sm * news * level().bonus * (own("machine") and 1.15 or 1) * (sec and 1.4 or 1) * (w.recipe and stars == 3 and 1.4 or 1)
    local tip = stars >= 2 and floor(cust.pat * 6 * (own("radio") and 1.7 or 1)) or 0
    price = floor(price + .5)
    earn = math.max(0, price - cost) + tip
    S.coins = S.coins + earn + (new and 30 or 0); day.earned = day.earned + earn + (new and 30 or 0); day.stars = day.stars + stars; day.served = day.served + 1
    calc = "цена " .. price .. " - продукты " .. cost .. (tip > 0 and (" + чаевые " .. tip) or "") .. (news > 1 and "  · спрос ×" .. string.format("%.1f", news) or news < 1 and "  · не в моде" or "")
    local say = {[0] = "Фу-у... это не то!", "Ну... пить можно.", "Вкусно! Почти то, что надо.", "Мр-р! Идеально!"}
    local line = "«" .. (stars >= 2 and cust.who.ok or cust.who.bad) .. "»"
    text = sec and (sec.text .. "\n" .. line) or (line .. "\n" .. say[stars])
    W.cup_serve(); W.guest_react(stars); W.cat(stars >= 2 and "happy" or "sad", 2.2)
    U.order.visible = false; cust.wish = nil
  end
  U.hush(); last = d; st = "result"; SV.store(); money()
  U.overlay("result", "serve"); U.tray.visible = false; U.hint.text = ""; U.pop(U.r_panel, 50)
  U.r_name.text = d.name; U.set_icons(U.r_icons, ids); U.r_text.text = text; U.r_calc.text = calc
  local n = #ids; for i, ic in ipairs(U.r_icons) do ic.position = Vector2(220 - n * 32 + (i - 1) * 63, 104) end
  U.r_money.text = (earn >= 0 and "+" or "-") .. math.abs(earn)
  U.r_money.font_color = earn > 0 and U.C.yel or U.C.gray
  for i, s in ipairs(U.r_stars) do s.visible = stars ~= nil; s.modulate = (stars and i <= stars) and Color(1, .76, .14) or Color(.35, .25, .4, .35) end
  U.r_new.text = new and "СЕКРЕТНЫЙ РЕЦЕПТ ОТКРЫТ!" or sec and "Секретный рецепт" or mine and "Твой рецепт" or "Твоё изобретение"
  U.r_glow.visible = sec ~= nil
  U.r_fav.root.visible = not sec; U.r_rename.root.visible = not sec
  U.r_fav.label.text = mine and "В книге" or "В книгу"
  if new then A.play("magic", -4); U.blink(Color(.8, .6, 1), .45); W.burst("party", V(.8, 2, .3)) elseif stars and stars < 1 then A.play("yuck", -7) elseif not stars or stars >= 2 then A.play("good", -7) else A.play("meh", -7) end
  if earn > 0 then A.play("coin", -8) end
  if stars and stars >= 2 then self:get_tree():create_timer(.5, function() A.play("purr", -5) end) end
end
function G.next()
  if st ~= "result" then return end
  U.tray.visible = true; clear_pot(); st = "serve"
  if lab then enter_serve(); U.order.visible = false; U.s_news.root.visible = false; return end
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
  S.day = S.day + 1; S.total = S.total + day.earned; SV.store(); money()
  U.show("dayend"); U.pop(U.d_panel, 70); A.play("magic", -6); A.play("meow3", -8)
  U.d_money.text = "+" .. U.fmt(day.earned); U.d_sub.text = "монет за день"
  U.d_stats[1].text = tostring(day.served); U.d_stats[2].text = day.served > 0 and string.format("%.1f", day.stars / day.served) or "0"; U.d_stats[3].text = "+" .. (day.new or 0)
  local nx = news_for(S.day)
  U.d_tip.text = "Кот слышал: завтра будут скупать " .. D.TAGS[nx[1].tag].name .. " и " .. D.TAGS[nx[2].tag].name .. "."
end
function G.next_day() if st == "dayend" then G.open_day() end end

-- ---------- книга ----------
local function book_fill()
  local tab = page.tab
  U.b_tab1.bg.color = tab == 1 and U.C.yel or U.C.gray; U.b_tab2.bg.color = tab == 2 and U.C.yel or U.C.gray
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
  U.b_info.text = page.book .. " / " .. pages .. "\nоткрыто " .. n .. " из " .. #D.SECRETS
  U.b_info.position = Vector2(-2, -30); U.b_info.size = Vector2(206, 58); U.b_info.font_size = 19
  if tab == 2 and total == 0 then U.b_info.text = "Пока пусто: свари что-нибудь и нажми «В книгу»" end
end
function G.book()
  if st ~= "menu" and st ~= "serve" then return end
  back.book = st; st = "book"; page.book = 1; book_fill(); if back.book == "serve" then U.overlay("book", "serve") else U.show("book") end; U.pop(U.b_panel, 60); A.play("paper")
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
  clear_pot(); pot.ice = ice; W.cup_temp(ice)
  for _, id in ipairs(ids) do pot.ids[#pot.ids + 1] = id; W.cup_add(D.BY[id].color) end
  W.cat("pour", .6); A.play("pour", -6); refresh_tray()
end

-- ---------- магазин ----------
local function shop_list()
  local l = {}
  for _, x in ipairs(D.SHOP) do if not x.after or own(x.after) or x.after == "level2" and S.level >= 2 then l[#l + 1] = x end end
  return l
end
local function shop_fill()
  local l = shop_list(); local pages = math.max(1, (#l + 3) // 4); page.shop = clamp(page.shop, 1, pages)
  for i, r in ipairs(U.h_rows) do
    local x = l[(page.shop - 1) * 4 + i]; r.root.visible = x ~= nil
    if x then
      r.pic.texture = "res://assets/ui/" .. x.icon .. ".png"; r.pic.modulate = x.icon:sub(1, 2) == "i_" and U.C.white or U.C.pur
      r.name.text = x.name; r.desc.text = x.text
      local have = own(x.id)
      local worn = x.hat and S.hat == x.id
      r.btn.label.text = not have and U.fmt(x.price) or x.hat and (worn and "Снять" or "Надеть") or "Куплено"
      r.btn.icon.visible = not have
      r.btn.bg.color = have and (x.hat and U.C.blu or U.C.gray) or (S.coins >= x.price and U.C.grn or U.C.gray)
      r.x = x
    end
  end
  money()
end
function G.shop()
  if st ~= "menu" and st ~= "news" and st ~= "dayend" then return end
  back.shop = st; st = "shop"; page.shop = 1; shop_fill(); U.show("shop"); U.pop(U.h_panel, 60)
end
function G.shop_page(k) page.shop = page.shop + k; shop_fill() end
function G.buy(i)
  if st ~= "shop" then return end
  local x = U.h_rows[i].x; if not x then return end
  if own(x.id) then
    if x.hat then S.hat = S.hat == x.id and "" or x.id; W.hat(S.hat); SV.store(); shop_fill() end
    return
  end
  if S.coins < x.price then A.play("meh", -6); U.float("Не хватает " .. U.fmt(x.price - S.coins), U.C.white, 0, 60); return end
  S.coins = S.coins - x.price; S["own_" .. x.id] = 1; A.play("buy", -5); A.play("meow2", -8)
  if x.hat then S.hat = x.id; W.hat(S.hat) end
  if x.id == "level2" or x.id == "level3" then
    S.level = x.id == "level2" and 2 or 3; W.set_level(S.level); U.blink(Color(1, .9, .6), .9); U.say(D.LEVELS[S.level].name .. "!", "Как красиво стало", U.C.yel, 1.3); A.play("magic", -5)
  end
  SV.store(); shop_fill()
end

-- ---------- общие экраны ----------
function G.back()
  if st == "book" then st = back.book; if st == "serve" then enter_serve(); U.order.visible = not lab and cust ~= nil and cust.wish ~= nil; U.s_news.root.visible = not lab else st = "menu"; U.show("menu") end
  elseif st == "shop" then st = back.shop; if st == "news" then G.fill_news() end; U.show(st)
  elseif st == "settings" then st = back.settings; if st == "pause" then U.overlay("pause", "serve") else U.show("menu") end
  end
  SV.store(); money()
end
function G.menu()
  U.hush(); st = "menu"; lab = false; cust = day.active and cust or nil; W.guest_hide(); W.cup_clear(); pot.ids = {}
  U.show("menu"); U.pop(U.logo, -40); U.pop(U.m_play.root, 50); U.pop(U.m_row, 50); money(); SV.store(); A.music("m_menu")
  U.m_play.label.text = day.active and "Вернуться в кафе" or ("Открыть кафе · день " .. S.day)
  U.m_play.label.font_size = 36
end
function G.pause()
  if st ~= "serve" then return end
  if lab then
    lab = false; local b = back.lab; W.cup_clear(); pot.ids = {}
    if b == "news" then st = "news"; W.set_phase(day.phase); G.fill_news(); U.show("news") elseif b == "dayend" then st = "dayend"; U.show("dayend") else G.menu() end
    return
  end
  st = "pause"; U.overlay("pause", "serve")
end
function G.resume() if st == "pause" then enter_serve(); U.order.visible = cust ~= nil and cust.wish ~= nil end end
function G.settings()
  if st ~= "menu" and st ~= "pause" then return end
  back.settings = st; st = "settings"; G.settings_fill(); U.show("settings")
end
function G.settings_fill()
  U.s_snd.label.text = S.sound == 1 and "Звуки: вкл" or "Звуки: выкл"; U.s_snd.bg.color = S.sound == 1 and U.C.grn or U.C.gray
  U.s_mus.label.text = S.music == 1 and "Музыка: вкл" or "Музыка: выкл"; U.s_mus.bg.color = S.music == 1 and U.C.grn or U.C.gray
  U.s_gfx.label.text = S.gfx == 1 and "Графика: красиво" or "Графика: быстро"
end
function G.toggle(k) S[k] = 1 - S[k]; A.on = S.sound == 1; A.mus = S.music == 1; W.gfx(S.gfx == 1); SV.store(); G.settings_fill() end

-- ---------- робот для проверки (файл bot в папке сохранений) ----------
-- погладить кота или ткнуть гостя
local wasDown = false
local function touch()
  local down = Input.is_mouse_button_pressed(1)
  if down and not wasDown and (st == "menu" or st == "serve") then
    local m = Input.get_mouse_position()
    local function near(what, r) local p = W.screen(what); return math.abs(m.x - p.x) < r * U.k and math.abs(m.y - p.y) < r * 1.1 * U.k end
    if near("cat", 95) then W.pet(); A.play("purr", -4); A.play(({"meow", "meow2", "meow3"})[rnd(3)], -12, 1.1 + rnd() * .3); U.bubble(D.PURR[rnd(#D.PURR)], W.screen("cat") - Vector2(-150 * U.k, 40 * U.k), 1.6)
    elseif st == "serve" and cust and cust.wish and near("guest", 90) then W.guest_poke(); U.bubble(cust.who.hi, W.screen("guest") + Vector2(215 * U.k, 90 * U.k), 1.8); A.play("meow2", -10, .8) end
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
      else for _, k in ipairs(w.tastes) do for _, g in ipairs(D.ING) do if unlocked(g) and g.tags[1] == k then G.ing(g.id); break end end end; if #pot.ids == 0 then G.ing("honey") end end
    elseif dbg.hold ~= 1 then G.mix() end
  elseif st == "result" then print(string.format("гость: %s | %s | %s | монет %d", cust and cust.id or "-", last.name, U.r_calc.text, S.coins)); if dbg.hold ~= 2 then G.next() end
  elseif st == "dayend" then print("день закрыт: " .. day.earned); if dbg.hold ~= 3 then G.next_day() end
  end
end

-- ---------- загрузка и цикл ----------
local loadn = 0
function _ready()
  math.randomseed(Time.get_ticks_usec() % 1000003 + os.time()); SV.load()
  if S.seed == 0 then S.seed = rnd(1, 1000000) end
  local b = load_text("bot"); if b then for k, v in b:gmatch("(%w+)=(%w+)") do dbg[k] = tonumber(v) or v end; bot = dbg.bot == 1; if dbg.seed then math.randomseed(dbg.seed); S.seed = dbg.seed end end
  U.host = self; U.snd = function(n) A.play(n, -10) end; A.on = S.sound == 1; A.mus = S.music == 1
  W.init(self); A.init(self); U.build(self, G)
  W.set_level(S.level); W.set_phase(1); W.hat(S.hat); W.gfx(S.gfx == 1)
  U.show("load"); A.music("m_menu")
end
function _process(dt)
  t = t + dt
  local w, h = screen_size(); if w ~= U.w or h ~= U.h then U.layout() end
  A.update(dt, st == "pause" or st == "settings")
  W.update(dt, t)
  local portrait = not U.land
  if st == "load" then
    -- по кадру на каждое время суток: текстуры грузятся заранее, без рывков в игре
    loadn = loadn + 1
    if loadn <= 4 then W.set_phase(loadn) end
    U.bar(U.l_bar, 432, 36, loadn / 8); U.l_rays.modulate = Color(1, .9, .65, .55 + math.sin(t * 4) * .15)
    W.camera(dt, t, "menu", portrait, true)
    if loadn >= 8 then
      W.set_phase(dbg.phase or 3); G.menu()
      if dbg.screen == "news" then G.open_day() elseif dbg.screen == "book" then G.book() elseif dbg.screen == "shop" then G.shop() elseif dbg.screen == "lab" then G.lab() elseif dbg.screen == "settings" then G.settings() elseif bot then G.open_day() end
    end
    return
  end
  if st == "menu" then
    -- в меню время суток плавно сменяется: видно весь свет
    if not day.active and not dbg.phase then
      local p = (floor(t / 7) + 2) % 4 + 1
      if p ~= W.phase then W.set_phase(p); U.blink(U.rgb(D.PHASES[p].hor), .35) end
    end
    U.m_time.text = D.PHASES[W.phase].name
    local s = 1 + math.sin(t * 3) * .02; U.m_play.root.size = Vector2(440 * s, 118 * s)
  end
  if st == "serve" and not lab and cust and cust.wish and U.order.visible then
    cust.pat = math.max(0, cust.pat - dt / (own("cushion") and 70 or 45))
    U.bar(U.o_pat, 330, 14, cust.pat); U.o_pat.color = cust.pat > .5 and U.C.grn or cust.pat > .2 and U.C.yel or U.C.red
  end
  if Input.is_action_just_pressed("pause") then
    if st == "serve" then G.pause() elseif st == "pause" then G.resume() elseif st == "book" or st == "shop" or st == "settings" then G.back() elseif st == "peek" then enter_serve(); U.order.visible = cust ~= nil and cust.wish ~= nil end
  end
  if Input.is_action_just_pressed("accept") then
    if st == "menu" then G.open_day() elseif st == "news" then G.start_day() elseif st == "serve" then G.mix() elseif st == "result" then G.next() end
  end
  if st == "serve" then for i = 1, 9 do if Input.is_action_just_pressed("ing" .. i) then G.ing(D.ING[i].id) end end; if Input.is_action_just_pressed("temp") then G.temp() end end
  if bot then autoplay(dt) else touch() end
  local mode = (st == "menu" and "menu") or (st == "result" and "result") or "play"
  W.camera(dt, t, mode, portrait)
end
