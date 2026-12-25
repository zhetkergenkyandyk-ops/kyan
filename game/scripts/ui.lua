-- интерфейс: «мультяшные» кнопки и карточки; экран всегда горизонтальный
local D = require("scripts/data")
local H = require("scripts/halls")
local U = {root = nil, scr = {}, cur = nil}
local T = "res://assets/ui/"
local C = {ink = Color(.29, .12, .29), red = Color(1, .36, .33), yel = Color(1, .72, .16), grn = Color(.34, .76, .32), blu = Color(.25, .62, .98),
  pur = Color(.62, .42, .96), cream = Color(1, .965, .89), sand = Color(.97, .9, .78), gray = Color(.76, .72, .78), white = Color(1, 1, 1), dim = Color(.48, .34, .48),
  dark = Color(.22, .09, .26, .66), pink = Color(1, .5, .68)}
U.C = C
local function rgb(t, a) return Color(t[1], t[2], t[3], a or 1) end
U.rgb = rgb

-- привязка: 0 1 2 / 3 4 5 / 6 7 8 — углы, края и центр; 9 — весь экран
local function ctl(cls, par, a, x, y, w, h)
  local n = _ENV[cls].new(cls); n.anchor = a; n.position = Vector2(x, y); n.size = Vector2(w, h); par:add_child(n); return n
end
local function box(par, a, x, y, w, h) return ctl("Control", par, a, x, y, w, h) end
local function img(par, tex, a, x, y, w, h, col) local n = ctl("TextureRect", par, a, x, y, w, h); n.texture = T .. tex .. ".png"; if col then n.modulate = col end; return n end
local function nine(par, tex, a, x, y, w, h, col, m) local n = ctl("NinePatchRect", par, a, x, y, w, h); n.texture = T .. tex .. ".png"; n.patch_margin = m or 56; if col then n.color = col end; return n end
local function text(par, s, size, a, x, y, w, h, col, al, out)
  local n = ctl("Label", par, a, x, y, w, h); n.text = s; n.font_size = size; n.font_color = col or C.white; n.horizontal_alignment = al or 1; n.vertical_alignment = 1
  n.outline = out ~= false; n.outline_color = Color(.24, .07, .26, .95); n.outline_size = .075; return n
end
local function ink(par, s, size, a, x, y, w, h, col, al) local n = text(par, s, size, a, x, y, w, h, col or C.ink, al or 1, false); n.autowrap = true; return n end

local function button(par, a, x, y, w, h, col, label, icon, fn, fs)
  local b = box(par, a, x, y, w, h)
  local bg = nine(b, "btn", 9, 0, 0, w, h, col)
  local pic, lab
  if icon then
    local s = h * (icon:sub(1, 2) == "i_" and .7 or .48)
    pic = img(b, icon, label and 3 or 4, label and h * .2 or 0, -h * .045, s, s)
  end
  if label then
    lab = text(b, label, fs or h * .34, 4, 0, -h * .05, w, h)
    if icon then lab.anchor = 5; lab.position = Vector2(-h * .14, -h * .05); lab.size = Vector2(w - h * .95, h) end
  end
  local hit = ctl("Button", b, 9, 0, 0, w, h); hit.text = ""; hit.border_width = 0; hit.corner_radius = h * .28
  hit.color_normal = Color(1, 1, 1, 0); hit.color_hover = Color(1, 1, 1, .1); hit.color_pressed = Color(.2, 0, .2, .22)
  hit:connect("pressed", function() U.snd("button"); fn() end)
  return {root = b, bg = bg, icon = pic, label = lab, hit = hit, w = w, h = h}
end
local function chip(par, a, x, y, w, icon) -- тёмная «таблетка» со значком и числом
  local b = box(par, a, x, y, w, 60); nine(b, "pill", 9, 0, 0, w, 60, C.dark, 60)
  if icon then img(b, icon, 3, 4, 0, 54, 54) end
  return text(b, "0", 30, 4, icon and 24 or 0, -1, w - (icon and 56 or 10), 60), b
end
local function pop(n, y) n.modulate = Color(1, 1, 1, 0); tween(n, "modulate", Color(1, 1, 1, 1), .22); local p = n.position; n.position = Vector2(p.x, p.y + (y or 40)); tween(n, "position", Vector2(p.x, p.y), .35, "back") end
U.pop = pop
local function screen(name) local s = box(U.root, 9, 0, 0, 1, 1); s.visible = false; U.scr[name] = s; return s end
local function panel(s, w, h, title, col, veil)
  local dim = ctl("ColorRect", s, 9, 0, 0, 1, 1); dim.color = Color(.16, .05, .2, veil or .5)
  -- ловит нажатия мимо окна, чтобы они не попадали в кнопки под ним
  local stop = ctl("Button", s, 9, 0, 0, 1, 1); stop.text = ""; stop.border_width = 0; stop.color_normal = Color(0, 0, 0, 0); stop.color_hover = Color(0, 0, 0, 0); stop.color_pressed = Color(0, 0, 0, 0)
  local p = box(s, 4, 0, 22, w, h); nine(p, "card", 9, 0, 0, w, h, C.cream)
  local hd = box(p, 1, 0, -38, w * .76, 88); nine(hd, "btn", 9, 0, 0, w * .76, 88, col or C.red); text(hd, title, 36, 4, 0, -4, w * .76, 80)
  return p
end
local function stars(par, a, x, y, s)
  local l = {}; for i = 1, 3 do l[i] = img(par, "star", a, x + (i - 2) * s * 1.05, y - (i == 2 and s * .16 or 0), s, s) end; return l
end
function U.fmt(n) local s = tostring(floor(n)); local r = s:reverse():gsub("(%d%d%d)", "%1 "):reverse(); return (r:gsub("^ ", "")) end

-- ряд значков ингредиентов
local function icons(par, a, x, y, s, n)
  local l = {}; for i = 1, n do l[i] = img(par, "i_coffee", a, x + (i - 1) * s * 1.02, y, s, s) end; return l
end
function U.set_icons(l, ids) for i, n in ipairs(l) do n.visible = ids[i] ~= nil; if ids[i] then n.texture = T .. "i_" .. ids[i] .. ".png" end end end

function U.build(host, G)
  U.root = Control.new("UI"); U.root.anchor = 9; host:add_child(U.root)
  local s, p
  -- меню
  s = screen("menu")
  img(s, "fade_b", 7, 0, 0, 4000, 300, Color(1, 1, 1, .7)).stretch_mode = 0
  U.logo = img(s, "logo", 1, 0, 40, 500, 270)
  U.m_coins, U.m_chip = chip(s, 0, 20, 20, 210, "i_coin")
  U.m_stars, U.m_starbox = chip(s, 0, 240, 20, 150, "star")
  U.m_time = text(s, "", 28, 0, 24, 86, 260, 40, C.yel, 0)
  U.m_gear = button(s, 2, -18, 14, 78, 78, C.pur, nil, "gear", G.settings)
  U.m_play = button(s, 7, 0, -136, 440, 118, C.grn, "Открыть кафе", "play", G.open_day, 42)
  U.m_row = box(s, 7, 0, -26, 864, 112)
  for i, m in ipairs{{C.pur, "Опыты", "i_star", G.lab}, {C.red, "Рецепты", "i_book", G.book}, {C.yel, "Склад", "i_box", G.supply}, {C.blu, "Кафе", "i_floors", G.shop}, {C.gray, "Газета", "i_news", G.peek_news}} do
    local b = button(U.m_row, 0, (i - 1) * 174, 0, 168, 112, m[1], nil, m[3], m[4])
    b.icon.anchor = 4; b.icon.size = Vector2(66, 66); b.icon.position = Vector2(0, -22)
    text(b.root, m[2], 24, 7, 0, -12, 168, 30); b.root:move_child(b.hit, -1)
  end
  -- загрузка
  s = screen("load"); local bgc = ctl("ColorRect", s, 9, 0, 0, 1, 1); bgc.color = Color(.98, .72, .42)
  U.l_rays = img(s, "rays", 4, 0, -40, 1900, 1900, Color(1, .9, .65, .7)); img(s, "logo", 4, 0, -90, 600, 323)
  local pb = box(s, 4, 0, 160, 440, 44); nine(pb, "pill", 9, 0, 0, 440, 44, Color(.4, .13, .3, .85), 60); U.l_bar = nine(pb, "pill", 3, 4, 0, 40, 36, C.grn, 60)
  text(s, "Котик точит когти и мелет зёрна…", 28, 4, 0, 220, 700, 40)

  -- газета: полоса со спросом, городские новости и объявления
  s = screen("news"); p = panel(s, 660, 640, "МурТаймс", C.ink, .45); U.n_panel = p
  U.n_day = ink(p, "", 22, 1, 0, 50, 600, 28, C.dim)
  U.n_tabs = {}
  for i, n in ipairs{"Спрос", "Город", "Объявления"} do U.n_tabs[i] = button(p, 1, (i - 2) * 204, 80, 196, 54, C.gray, n, nil, function() G.news_tab(i) end, 23) end
  U.n_demand = box(p, 1, 0, 140, 640, 370)
  U.n_rows = {}
  for i = 1, 3 do
    local b = box(U.n_demand, 1, 0, (i - 1) * 96, 608, 90); nine(b, "pill", 9, 0, 0, 608, 90, C.sand, 60)
    local badge = box(b, 5, -12, 0, 118, 62); local bbg = nine(badge, "pill", 9, 0, 0, 118, 62, C.grn, 60)
    U.n_rows[i] = {pic = img(b, "i_coffee", 3, 14, 0, 70, 70), t = ink(b, "", 23, 3, 92, 0, 370, 80, C.ink, 0), bg = bbg, badge = text(badge, "", 24, 4, 0, -2, 118, 60)}
  end
  U.n_rumor = ink(U.n_demand, "", 20, 1, 0, 290, 590, 52, Color(.45, .2, .62))
  U.n_next = ink(U.n_demand, "", 19, 1, 0, 344, 590, 26, C.dim)
  U.n_cards = {}
  for i = 1, 3 do
    local b = box(p, 1, 0, 142 + (i - 1) * 122, 608, 116); nine(b, "pill", 9, 0, 0, 608, 116, C.sand, 60)
    U.n_cards[i] = {root = b, title = ink(b, "", 21, 1, 0, 6, 570, 30, C.red), text = ink(b, "", 18, 1, 0, 38, 560, 72, C.ink)}
  end
  U.n_go = button(p, 7, 0, -20, 320, 92, C.grn, "За стойку!", "play", G.start_day, 34)
  U.n_box = button(p, 6, 26, -24, 140, 80, C.yel, nil, "i_box", G.supply); U.n_shop = button(p, 8, -26, -24, 140, 80, C.blu, nil, "i_floors", G.shop)

  -- за стойкой
  s = screen("serve")
  img(s, "fade_b", 7, 0, 0, 4000, 420, Color(1, 1, 1, .55)).stretch_mode = 0
  U.s_coins, U.s_coinbox = chip(s, 0, 16, 14, 190, "i_coin")
  U.s_stars, U.s_starbox = chip(s, 0, 214, 14, 140, "star")
  U.s_clock, U.s_clockbox = chip(s, 1, 0, 14, 300)
  U.s_pause = button(s, 2, -14, 8, 74, 74, C.blu, nil, "pause", G.pause)
  U.s_book = button(s, 2, -96, 8, 74, 74, C.red, nil, "i_book", G.book)
  U.s_news = button(s, 2, -178, 8, 74, 74, C.pur, nil, "i_news", G.peek_news)
  U.s_supply = button(s, 2, -260, 8, 74, 74, C.yel, nil, "i_box", G.supply)
  U.order = box(s, 0, 20, 90, 370, 216); nine(U.order, "card", 9, 0, 0, 370, 216, C.cream)
  U.o_name = ink(U.order, "", 24, 0, 20, 12, 330, 32, C.red, 0)
  U.o_text = ink(U.order, "", 24, 0, 20, 46, 334, 90, C.ink, 0)
  U.o_tags = {}
  for i = 1, 3 do
    local b = box(U.order, 6, 16 + (i - 1) * 114, -40, 108, 40); local bg = nine(b, "pill", 9, 0, 0, 108, 40, C.gray, 60)
    U.o_tags[i] = {b = b, bg = bg, t = text(b, "", 18, 4, 0, -1, 108, 40)}
  end
  local pb2 = box(U.order, 7, 0, -14, 334, 18); nine(pb2, "pill", 9, 0, 0, 334, 18, Color(.82, .74, .66), 60); U.o_pat = nine(pb2, "pill", 3, 2, 0, 330, 14, C.grn, 60)
  U.tray = box(s, 7, 0, -8, 1130, 250)
  U.t_bg = nine(U.tray, "card", 9, 0, 0, 1130, 250, Color(1, .96, .89, .97))
  U.t_info = ink(U.tray, "", 24, 0, 22, 8, 700, 34, C.ink, 0)
  U.cells = {}
  for i, g in ipairs(D.ING) do
    local b = box(U.tray, 0, 0, 0, 94, 98)
    local bg = nine(b, "btn", 9, 0, 0, 94, 98, C.sand)
    local pic = img(b, "i_" .. g.id, 4, 0, -14, 60, 60)
    local lab = ink(b, g.name, 15, 7, 0, -12, 92, 22)
    local lock = img(b, "lock", 4, 0, -12, 40, 40, Color(.45, .3, .45, .85))
    local n = text(b, "", 22, 2, 0, 0, 36, 30, C.yel)
    local stb = nine(b, "pill", 0, -2, -4, 36, 28, C.dark, 60)
    local stn = text(b, "", 17, 0, -2, -5, 36, 28)
    local hit = ctl("Button", b, 9, 0, 0, 94, 98); hit.text = ""; hit.border_width = 0; hit.corner_radius = 26
    hit.color_normal = Color(1, 1, 1, 0); hit.color_hover = Color(1, 1, 1, .12); hit.color_pressed = Color(.2, 0, .2, .2)
    hit:connect("pressed", function() G.ing(g.id) end)
    U.cells[i] = {root = b, bg = bg, pic = pic, lab = lab, lock = lock, n = n, st = stn, stb = stb, id = g.id}
  end
  U.t_temp = button(U.tray, 0, 0, 0, 200, 70, C.red, "Горячий", "i_hot", G.temp, 23)
  U.t_templab = U.t_temp.label
  U.t_mix = button(U.tray, 8, -14, -10, 220, 100, C.grn, "Смешать!", nil, G.mix, 34)
  U.t_clear = button(U.tray, 0, 0, 0, 200, 56, C.gray, "Вылить", "retry", G.clear, 24)
  U.hint = text(s, "", 28, 1, 0, 90, 640, 80); U.hint.autowrap = true
  U.floats = {}
  for i = 1, 6 do U.floats[i] = text(U.root, "", 34, 4, 0, 0, 600, 44); U.floats[i].visible = false end

  -- результат
  s = screen("result"); p = box(s, 5, -20, 0, 440, 590); U.r_panel = p; nine(p, "card", 9, 0, 0, 440, 590, C.cream)
  U.r_glow = img(p, "glow", 1, 0, -40, 260, 200, Color(1, .8, .3, .8))
  U.r_new = text(p, "", 26, 1, 0, -22, 420, 36, C.yel)
  U.r_name = ink(p, "", 34, 1, 0, 22, 400, 84, C.ink)
  U.r_icons = icons(p, 0, 128, 110, 62, 3)
  U.r_stars = stars(p, 1, 0, 188, 72)
  U.r_text = ink(p, "", 22, 1, 0, 262, 404, 84, C.dim)
  U.r_money = text(p, "", 52, 1, 0, 346, 420, 62, C.yel)
  U.r_calc = ink(p, "", 18, 1, 0, 406, 410, 28, C.dim)
  U.r_next = button(p, 7, 0, -18, 396, 86, C.grn, "Дальше", "play", G.next, 34)
  U.r_fav = button(p, 7, -100, -106, 196, 62, C.yel, "В книгу", nil, G.fav, 23)
  U.r_rename = button(p, 7, 100, -106, 196, 62, C.blu, "Имя?", "retry", G.rename, 23)

  -- итоги дня
  s = screen("dayend"); p = panel(s, 580, 660, "День закрыт!", C.pur, .5); U.d_panel = p
  U.d_money = text(p, "", 80, 1, 0, 66, 560, 100, C.yel); U.d_sub = ink(p, "", 24, 1, 0, 168, 520, 32, C.dim)
  U.d_stats = {}
  for i, k in ipairs{"i_hot", "star", "i_book"} do
    local b = box(p, 1, (i - 2) * 172, 214, 162, 140); nine(b, "pill", 9, 0, 0, 162, 140, C.sand, 60)
    local ic = img(b, k, 1, 0, 8, 70, 70); if k == "star" then ic.modulate = Color(1, .76, .14) end; U.d_stats[i] = text(b, "0", 32, 7, 0, -12, 162, 42, C.ink, 1, false)
  end
  U.d_tip = ink(p, "", 23, 1, 0, 376, 520, 60, C.ink)
  button(p, 7, 0, -118, 420, 96, C.grn, "Следующий день", "play", G.next_day, 34)
  button(p, 7, -140, -30, 134, 74, C.blu, "Ремонт", nil, G.shop, 24); button(p, 7, 0, -30, 134, 74, C.pur, "Газета", nil, G.peek_news, 24); button(p, 7, 140, -30, 134, 74, C.red, "Меню", nil, G.menu, 24)

  -- книга рецептов
  s = screen("book"); p = panel(s, 690, 660, "Книга рецептов", C.red, .6); U.b_panel = p
  U.b_tab1 = button(p, 1, -214, 62, 208, 66, C.yel, "Секретные", nil, function() G.book_tab(1) end, 24)
  U.b_tab2 = button(p, 1, 0, 62, 208, 66, C.gray, "Мои", nil, function() G.book_tab(2) end, 24)
  U.b_tab3 = button(p, 1, 214, 62, 208, 66, C.gray, "Гости", nil, function() G.book_tab(3) end, 24)
  U.b_guests = box(p, 1, 0, 136, 640, 424); U.b_faces = {}
  for i = 1, 12 do
    local b = box(U.b_guests, 0, ((i - 1) % 4) * 161, ((i - 1) // 4) * 142, 156, 138); nine(b, "pill", 9, 0, 0, 156, 138, C.sand, 60)
    U.b_faces[i] = {root = b, pic = img(b, "p_cat", 1, 0, 0, 112, 112), name = ink(b, "", 17, 7, 0, -6, 154, 24)}
  end
  U.b_rows = {}
  for i = 1, 5 do
    local b = box(p, 1, 0, 136 + (i - 1) * 84, 644, 78); nine(b, "pill", 9, 0, 0, 644, 78, C.sand, 60)
    local r = {root = b, name = ink(b, "", 23, 0, 24, 6, 380, 34, C.ink, 0), desc = ink(b, "", 16, 0, 24, 40, 390, 30, C.dim, 0), icons = icons(b, 5, -200, 0, 58, 3)}
    r.icons[1].position = Vector2(-232, 0); r.icons[2].position = Vector2(-176, 0); r.icons[3].position = Vector2(-120, 0)
    r.btn = button(b, 5, -10, 0, 96, 62, C.grn, "Налить", nil, function() G.brew(i) end, 19)
    U.b_rows[i] = r
  end
  U.b_prev = button(p, 6, 26, -22, 96, 74, C.blu, "‹", nil, function() G.book_page(-1) end, 52)
  U.b_next = button(p, 6, 132, -22, 96, 74, C.blu, "›", nil, function() G.book_page(1) end, 52)
  U.b_info = ink(p, "", 22, 7, 20, -42, 200, 30, C.dim)
  button(p, 8, -26, -22, 210, 74, C.red, "Закрыть", nil, G.back, 28)

  -- магазин
  s = screen("shop"); p = panel(s, 690, 660, "Ремонт и покупки", C.blu, .6); U.h_panel = p
  U.h_tabs = {}
  for i, n in ipairs{"Кафе", "Наряды", "Декор", "Команда"} do
    U.h_tabs[i] = button(p, 1, (i - 2.5) * 162, 50, 156, 62, C.gray, n, nil, function() G.shop_tab(i) end, 25)
  end
  U.h_rows = {}
  for i = 1, 4 do
    local b = box(p, 1, 0, 118 + (i - 1) * 108, 644, 102); nine(b, "pill", 9, 0, 0, 644, 102, C.sand, 60)
    local r = {root = b, pic = img(b, "home", 3, 16, 0, 72, 72), name = ink(b, "", 23, 0, 100, 10, 350, 34, C.ink, 0), desc = ink(b, "", 16, 0, 100, 44, 344, 54, C.dim, 0)}
    r.btn = button(b, 5, -10, 0, 178, 82, C.grn, "0", "i_coin", function() G.buy(i) end, 25)
    r.star = img(r.btn.root, "star", 3, 16, -4, 44, 44, C.yel); r.star.visible = false; r.btn.root:move_child(r.btn.hit, -1)
    U.h_rows[i] = r
  end
  U.h_prev = button(p, 6, 26, -22, 96, 74, C.blu, "‹", nil, function() G.shop_page(-1) end, 52)
  U.h_next = button(p, 6, 132, -22, 96, 74, C.blu, "›", nil, function() G.shop_page(1) end, 52)
  U.h_page = ink(p, "", 22, 7, 10, -46, 120, 30, C.dim)
  U.h_coins, U.h_coinbox = chip(s, 0, 16, 14, 190, "i_coin")
  U.h_stars, U.h_starbox = chip(s, 0, 214, 14, 140, "star")
  button(p, 8, -26, -22, 190, 74, C.red, "Готово", nil, G.back, 28)

  -- склад
  s = screen("supply"); p = panel(s, 690, 646, "Склад и поставки", C.yel, .6); U.a_panel = p
  U.a_cells = {}
  for i, g in ipairs(D.ING) do
    local b = box(p, 0, 17 + ((i - 1) % 3) * 220, 56 + ((i - 1) // 3) * 76, 214, 72)
    local bg = nine(b, "pill", 9, 0, 0, 214, 72, C.cream, 60)
    local c = {bg = bg, pic = img(b, "i_" .. g.id, 3, 8, 0, 54, 54), lock = img(b, "lock", 3, 18, 0, 34, 34, Color(.45, .3, .45, .85)),
      name = ink(b, "", 17, 0, 66, 2, 146, 22, C.ink, 0), count = ink(b, "", 21, 0, 66, 23, 140, 26, C.ink, 0), price = ink(b, "", 15, 0, 66, 48, 146, 20, C.dim, 0)}
    local hit = ctl("Button", b, 9, 0, 0, 214, 72); hit.text = ""; hit.border_width = 0; hit.corner_radius = 30
    hit.color_normal = Color(1, 1, 1, 0); hit.color_hover = Color(1, .8, .3, .15); hit.color_pressed = Color(.2, 0, .2, .2)
    hit:connect("pressed", function() G.order(i) end)
    U.a_cells[i] = c
  end
  U.a_info = ink(p, "", 17, 1, 0, 514, 650, 44, C.dim)
  button(p, 6, 20, -16, 236, 70, C.grn, "Запас всего", "i_box", G.order_all, 22)
  U.a_auto = button(p, 7, 30, -16, 180, 70, C.grn, "Завхоз: вкл", nil, G.auto_toggle, 20)
  button(p, 8, -20, -16, 180, 70, C.red, "Готово", nil, G.back, 28)
  U.a_coins, U.a_chip = chip(s, 0, 16, 14, 190, "i_coin")

  -- зал на этаже
  s = screen("hall")
  U.w_coins = chip(s, 0, 16, 14, 190, "i_coin")
  U.w_title, U.w_titlebox = chip(s, 1, 0, 14, 420)
  U.w_pause = button(s, 2, -14, 8, 74, 74, C.blu, nil, "pause", G.pause)
  U.w_supply = button(s, 2, -96, 8, 74, 74, C.yel, nil, "i_box", G.supply)
  U.w_team = button(s, 2, -178, 8, 74, 74, C.pur, nil, "i_chef", function() G.shop(2) end)
  U.w_news = button(s, 2, -260, 8, 74, 74, C.red, nil, "i_news", G.peek_news)
  U.w_bub = {}
  for i = 1, 4 do
    local b = box(s, 0, 0, 0, 112, 132)
    local bg = nine(b, "card", 9, 0, 0, 112, 114, C.white, 40)
    local pic = img(b, "i_milk", 1, 0, 6, 56, 56)
    local nm = ink(b, "", 16, 1, 0, 62, 108, 22)
    local pb = box(b, 1, 0, 90, 88, 14); nine(pb, "pill", 9, 0, 0, 88, 14, Color(.82, .74, .66), 60); local bar = nine(pb, "pill", 3, 1, 0, 86, 12, C.grn, 60)
    local wk = box(b, 7, 0, 0, 92, 14); nine(wk, "pill", 9, 0, 0, 92, 14, Color(.3, .15, .35, .8), 60); local wbar = nine(wk, "pill", 3, 1, 0, 90, 12, C.blu, 60)
    local hit = ctl("Button", b, 9, 0, 0, 112, 132); hit.text = ""; hit.border_width = 0; hit.corner_radius = 30
    hit.color_normal = Color(1, 1, 1, 0); hit.color_hover = Color(1, .8, .3, .15); hit.color_pressed = Color(.2, 0, .2, .2)
    hit:connect("pressed", function() G.table_tap(i) end)
    U.w_bub[i] = {root = b, bg = bg, pic = pic, name = nm, pb = pb, bar = bar, wk = wk, wbar = wbar}
  end
  U.w_plus = button(s, 0, 0, 0, 190, 84, C.grn, "Стол", "i_coin", G.buy_table, 24)
  U.w_hint = text(s, "", 26, 7, 0, -18, 700, 96); U.w_hint.autowrap = true

  -- лифт между этажами
  U.lift = box(U.root, 5, -12, 0, 76, 250); U.lift.visible = false; U.lift_b = {}
  for i = 1, 3 do
    local f = 4 - i
    local b = button(U.lift, 0, 0, (i - 1) * 82, 76, 76, C.blu, tostring(f), nil, function() G.floor(f) end, 34)
    local badge = box(b.root, 0, -16, -8, 36, 32); nine(badge, "pill", 9, 0, 0, 36, 32, C.red, 60); local bt = text(badge, "", 19, 4, 0, -1, 36, 32)
    b.root:move_child(b.hit, -1)
    U.lift_b[f] = {b = b, badge = badge, t = bt}
  end

  -- пауза
  s = screen("pause"); p = panel(s, 520, 440, "Перерыв на лапки", C.blu)
  button(p, 1, 0, 82, 410, 104, C.grn, "Продолжить", "play", G.resume, 36); button(p, 1, 0, 196, 410, 92, C.yel, "Настройки", "gear", G.settings, 32); button(p, 1, 0, 298, 410, 92, C.red, "В меню", "home", G.menu, 32)
  -- настройки
  s = screen("settings"); p = panel(s, 540, 540, "Настройки", C.pur)
  U.s_snd = button(p, 1, 0, 76, 430, 96, C.grn, "Звуки", "sound", function() G.toggle("sound") end, 30); U.s_mus = button(p, 1, 0, 178, 430, 96, C.grn, "Музыка", "music", function() G.toggle("music") end, 30)
  U.s_gfx = button(p, 1, 0, 280, 430, 96, C.blu, "Графика", "star", function() G.toggle("gfx") end, 28); button(p, 1, 0, 402, 260, 80, C.red, "Готово", nil, G.back, 32)

  -- реплика персонажа
  U.bub = box(U.root, 0, 0, 0, 320, 92); local bb = nine(U.bub, "card", 9, 0, 0, 320, 92, C.white, 40)
  U.bub_t = ink(U.bub, "", 21, 4, 0, -2, 292, 84, C.ink); U.bub.visible = false
  -- крупная надпись поверх всего
  U.big = text(U.root, "", 64, 4, 0, -130, 900, 90); U.small = text(U.root, "", 28, 4, 0, -66, 900, 44, C.yel)
  U.flash = ctl("ColorRect", U.root, 9, 0, 0, 1, 1); U.flash.color = Color(1, 1, 1, 0); U.flash.visible = false
  U.layout()
end

-- раскладка под форму экрана
function U.layout()
  local w, h = screen_size(); if w < 2 then return end
  U.w, U.h = w, h; U.k = math.min(h / 720, w / 1280)
  local side = is_mobile() and 34 or 0
  U.logo.anchor = 0; U.logo.position = Vector2(20 + side, 120); U.logo.size = Vector2(400, 216)
  U.m_play.root.anchor = 7; U.m_play.root.position = Vector2(0, -128); U.m_row.position = Vector2(0, -24)
  U.tray.size = Vector2(1130, 250); U.tray.position = Vector2(0, -8)
  for i, c in ipairs(U.cells) do local col, row = (i - 1) % 9, (i - 1) // 9; c.root.position = Vector2(14 + col * 98, 44 + row * 101) end
  U.t_temp.root.position = Vector2(906, 10); U.t_clear.root.position = Vector2(906, 84)
  U.t_info.position = Vector2(22, 8); U.t_info.size = Vector2(740, 34)
  U.order.position = Vector2(20 + side, 86); U.r_panel.anchor = 5; U.r_panel.position = Vector2(-20 - side, 36)
  U.hint.position = Vector2(180, 90); U.hint.size = Vector2(520, 110)
  U.m_starbox.position = Vector2(240 + side, 20); U.s_coinbox.position = Vector2(16 + side, 14); U.s_starbox.position = Vector2(214 + side, 14)
  U.h_coinbox.position = Vector2(16 + side, 14); U.h_starbox.position = Vector2(214 + side, 14)
  U.a_chip.position = Vector2(16 + side, 8); U.m_chip.position = Vector2(20 + side, 20); U.m_time.position = Vector2(26 + side, 86); U.m_gear.root.position = Vector2(-18 - side, 14)
  U.s_pause.root.position = Vector2(-14 - side, 8); U.s_book.root.position = Vector2(-96 - side, 8); U.s_news.root.position = Vector2(-178 - side, 8)
  U.s_supply.root.position = Vector2(-260 - side, 8)
  U.s_clockbox.position = Vector2(-60, 14)
  U.w_news.root.position = Vector2(-260 - side, 8)
  U.w_pause.root.position = Vector2(-14 - side, 8); U.w_supply.root.position = Vector2(-96 - side, 8); U.w_team.root.position = Vector2(-178 - side, 8)
  U.w_titlebox.position = Vector2(-60, 14)
  U.lift.position = Vector2(-12 - side, -40)
end
function U.show(n) U.cur = n; for k, s in pairs(U.scr) do s.visible = k == n end end
-- поверх экрана «serve» показываются карточки результата, паузы и книги
function U.overlay(n, under) U.cur = n; for k, s in pairs(U.scr) do s.visible = k == n or k == under end end
-- лифт: кнопки этажей с числом ждущих гостей
local floors = 1
function U.lift_set(vis, cur, n)
  U.lift.visible = vis and true or false
  if not vis then return end
  floors = n
  for f, x in pairs(U.lift_b) do x.b.root.visible = f <= n; x.b.bg.color = f == cur and C.yel or C.blu end
  U.lift_badge()
end
function U.lift_badge()
  if not U.lift or not U.lift.visible then return end
  for f, x in pairs(U.lift_b) do
    local n = f > 1 and f <= floors and H.waiting(f) or 0
    x.badge.visible = n > 0; x.t.text = tostring(n)
  end
end
local TASTE_ICON = {bitter = "coffee", sweet = "honey", sour = "lemon", spicy = "chili", fresh = "mint", creamy = "milk", fishy = "fish", magic = "star"}
function U.hall_update(W, H, f)
  if U.cur ~= "hall" then return end
  local n = H.tables(f)
  for i, b in ipairs(U.w_bub) do
    local g = i <= n and H.floor[f].seats[i].g
    b.root.visible = g and g.state ~= "out" or false
    if b.root.visible then
      local p = W.seat_screen(i)
            b.root.position = Vector2(clamp(p.x / U.k - 56, 6, U.w / U.k - 118), p.y / U.k - 138)
      local wait = g.state == "wait"
      local none = wait and not H.pick(g.want)
      b.pic.texture = T .. "i_" .. (g.state == "happy" and "heart" or TASTE_ICON[g.want]) .. ".png"
      b.name.text = wait and (none and "нет на складе" or D.TAGS[g.want].name) or g.state == "happy" and "Мур!" or "Эх..."
      b.name.font_size = none and 13 or 16; b.name.font_color = none and C.red or C.ink
      b.bg.color = none and Color(1, .82, .8) or C.white
      b.pb.visible = wait; U.bar(b.bar, 86, 12, g.pat); b.bar.color = g.pat > .5 and C.grn or g.pat > .2 and C.yel or C.red
      local prog
      for _, w in pairs(H.work) do if w.g == g and w.seat then prog = w.t / w.need end end
      b.wk.visible = prog ~= nil; if prog then U.bar(b.wbar, 90, 12, math.max(.14, prog)) end
    end
  end
  local price = D.FLOORS[f].tables[n]
  U.w_plus.root.visible = price ~= nil
  if price then local p = W.seat_screen(n + 1); U.w_plus.root.position = Vector2(p.x / U.k - 95, p.y / U.k - 40); U.w_plus.label.text = "+стол " .. price end
  local staffed = 0; for _, a in ipairs(H.staff()) do if a.f == f then staffed = staffed + 1 end end
  U.w_hint.text = staffed == 0 and "Здесь нет бариста: нажимай на пузыри, чтобы обслужить самому" or "Бариста работают. Нажми на пузырь, чтобы помочь и получить двойные чаевые"
end
function U.float_at(s, col, p) U.float(s, col, p.x / U.k - U.w / U.k / 2, p.y / U.k - U.h / U.k / 2 - 40) end
function U.bar(n, w, h, k) n.visible = k > .01; n.size = Vector2(math.max(h, w * clamp(k, 0, 1)), h) end
local shown = 0
function U.say(a, b, col, t)
  shown = shown + 1; local id = shown
  U.big.text = a; U.big.font_color = col or C.white; U.small.text = b or ""
  U.big.modulate = Color(1, 1, 1, 1); U.small.modulate = Color(1, 1, 1, 1); U.big.font_size = 30
  local len = utf8.len(a) or #a
  tween(U.big, "font_size", len > 16 and 48 or 66, .28, "back", function()
    U.host:get_tree():create_timer(t or .9, function() if id == shown then tween(U.big, "modulate", Color(1, 1, 1, 0), .3); tween(U.small, "modulate", Color(1, 1, 1, 0), .3) end end)
  end)
end
local fi = 0
function U.float(s, col, x, y)
  fi = fi % #U.floats + 1; local n = U.floats[fi]; n.text = s; n.font_color = col or C.yel; n.visible = true; n.modulate = Color(1, 1, 1, 1)
  local px, py = (x or 0), (y or 0); n.position = Vector2(px, py); tween(n, "position", Vector2(px, py - 90), 1.1, "out"); tween(n, "modulate", Color(1, 1, 1, 0), 1.2, "in", function() n.visible = false end)
end
local said = 0
function U.bubble(str, p, t)   -- p — точка на экране, откуда «говорят»
  said = said + 1; local id = said
  U.bub_t.text = str; U.bub.visible = true
  local w, h = U.w / U.k, U.h / U.k
  local x, y = clamp(p.x / U.k - 160, 8, w - 328), clamp(p.y / U.k - 110, 8, h - 100)
  U.bub.position = Vector2(x, y); pop(U.bub, 14)
  U.host:get_tree():create_timer(t or 2.2, function() if id == said then U.bub.visible = false end end)
end
function U.hush() said = said + 1; if U.bub then U.bub.visible = false end end
function U.blink(col, a) U.flash.visible = true; U.flash.color = Color(col.r, col.g, col.b, a or .7); tween(U.flash, "color", Color(col.r, col.g, col.b, 0), .7, "out", function() U.flash.visible = false end) end
return U
