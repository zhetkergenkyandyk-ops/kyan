-- интерфейс: «мультяшные» кнопки и карточки; один макет для ПК и телефона в любой ориентации
local D = require("scripts/data")
local U = {root = nil, scr = {}, cur = nil, land = true}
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
  U.m_time = text(s, "", 28, 0, 24, 86, 260, 40, C.yel, 0)
  U.m_gear = button(s, 2, -18, 14, 78, 78, C.pur, nil, "gear", G.settings)
  U.m_play = button(s, 7, 0, -136, 440, 118, C.grn, "Открыть кафе", "play", G.open_day, 42)
  U.m_row = box(s, 7, 0, -26, 696, 90)
  U.m_lab = button(U.m_row, 3, 0, 0, 228, 86, C.pur, "Опыты", "i_star", G.lab, 28)
  U.m_book = button(U.m_row, 4, 0, 0, 228, 86, C.red, "Рецепты", "i_book", G.book, 28)
  U.m_shop = button(U.m_row, 5, 0, 0, 228, 86, C.blu, "Ремонт", "shop", G.shop, 28)
  -- загрузка
  s = screen("load"); local bgc = ctl("ColorRect", s, 9, 0, 0, 1, 1); bgc.color = Color(.98, .72, .42)
  U.l_rays = img(s, "rays", 4, 0, -40, 1900, 1900, Color(1, .9, .65, .7)); img(s, "logo", 4, 0, -90, 600, 323)
  local pb = box(s, 4, 0, 160, 440, 44); nine(pb, "pill", 9, 0, 0, 440, 44, Color(.4, .13, .3, .85), 60); U.l_bar = nine(pb, "pill", 3, 4, 0, 40, 36, C.grn, 60)
  text(s, "Котик точит когти и мелет зёрна…", 28, 4, 0, 220, 700, 40)

  -- газета
  s = screen("news"); p = panel(s, 660, 640, "МурТаймс", C.ink, .45); U.n_panel = p
  U.n_day = ink(p, "", 26, 1, 0, 56, 600, 34, C.dim)
  U.n_rows = {}
  for i = 1, 3 do
    local b = box(p, 1, 0, 96 + (i - 1) * 98, 608, 90); nine(b, "pill", 9, 0, 0, 608, 90, C.sand, 60)
    local badge = box(b, 5, -12, 0, 118, 62); local bbg = nine(badge, "pill", 9, 0, 0, 118, 62, C.grn, 60)
    U.n_rows[i] = {pic = img(b, "i_coffee", 3, 14, 0, 70, 70), t = ink(b, "", 23, 3, 92, 0, 370, 80, C.ink, 0), bg = bbg, badge = text(badge, "", 24, 4, 0, -2, 118, 60)}
  end
  U.n_rumor = ink(p, "", 22, 1, 0, 394, 590, 66, Color(.45, .2, .62))
  U.n_next = ink(p, "", 21, 1, 0, 462, 590, 34, C.dim)
  button(p, 7, 0, -28, 330, 98, C.grn, "За стойку!", "play", G.start_day, 34)
  button(p, 6, 26, -32, 140, 84, C.pur, nil, "i_star", G.lab); button(p, 8, -26, -32, 140, 84, C.blu, nil, "shop", G.shop)

  -- за стойкой
  s = screen("serve")
  img(s, "fade_b", 7, 0, 0, 4000, 420, Color(1, 1, 1, .55)).stretch_mode = 0
  U.s_coins = chip(s, 0, 16, 14, 190, "i_coin")
  U.s_clock, U.s_clockbox = chip(s, 1, 0, 14, 300)
  U.s_pause = button(s, 2, -14, 8, 74, 74, C.blu, nil, "pause", G.pause)
  U.s_book = button(s, 2, -96, 8, 74, 74, C.red, nil, "i_book", G.book)
  U.s_news = button(s, 2, -178, 8, 74, 74, C.pur, nil, "i_news", G.peek_news)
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
    local b = box(U.tray, 0, 0, 0, 104, 98)
    local bg = nine(b, "btn", 9, 0, 0, 104, 98, C.sand)
    local pic = img(b, "i_" .. g.id, 4, 0, -16, 62, 62)
    local lab = ink(b, g.name, 15, 7, 0, -12, 102, 22)
    local lock = img(b, "lock", 4, 0, -12, 40, 40, Color(.45, .3, .45, .85))
    local n = text(b, "", 22, 2, -4, 2, 36, 30, C.yel)
    local hit = ctl("Button", b, 9, 0, 0, 104, 98); hit.text = ""; hit.border_width = 0; hit.corner_radius = 26
    hit.color_normal = Color(1, 1, 1, 0); hit.color_hover = Color(1, 1, 1, .12); hit.color_pressed = Color(.2, 0, .2, .2)
    hit:connect("pressed", function() G.ing(g.id) end)
    U.cells[i] = {root = b, bg = bg, pic = pic, lab = lab, lock = lock, n = n, id = g.id}
  end
  U.t_temp = button(U.tray, 0, 0, 0, 104, 98, C.red, nil, "i_hot", G.temp)
  U.t_temp.icon.position = Vector2(0, -14); U.t_templab = ink(U.t_temp.root, "Горячий", 16, 7, 0, -12, 102, 22)
  U.t_temp.root:move_child(U.t_temp.hit, -1)
  U.t_mix = button(U.tray, 8, -16, -14, 220, 116, C.grn, "Смешать!", nil, G.mix, 36)
  U.t_clear = button(U.tray, 2, -16, 14, 220, 84, C.gray, "Вылить", "retry", G.clear, 28)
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
  button(p, 7, -110, -30, 206, 74, C.blu, "Ремонт", "shop", G.shop, 26); button(p, 7, 110, -30, 206, 74, C.red, "Меню", "home", G.menu, 26)

  -- книга рецептов
  s = screen("book"); p = panel(s, 690, 660, "Книга рецептов", C.red, .6); U.b_panel = p
  U.b_tab1 = button(p, 1, -160, 62, 310, 66, C.yel, "Секретные", nil, function() G.book_tab(1) end, 26)
  U.b_tab2 = button(p, 1, 160, 62, 310, 66, C.gray, "Мои", nil, function() G.book_tab(2) end, 26)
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
  U.h_rows = {}
  for i = 1, 4 do
    local b = box(p, 1, 0, 70 + (i - 1) * 116, 644, 108); nine(b, "pill", 9, 0, 0, 644, 108, C.sand, 60)
    local r = {root = b, pic = img(b, "home", 3, 16, 0, 72, 72), name = ink(b, "", 25, 0, 100, 16, 350, 34, C.ink, 0), desc = ink(b, "", 17, 0, 100, 52, 340, 48, C.dim, 0)}
    r.btn = button(b, 5, -10, 0, 178, 82, C.grn, "0", "i_coin", function() G.buy(i) end, 25)
    U.h_rows[i] = r
  end
  U.h_prev = button(p, 6, 26, -22, 96, 74, C.blu, "‹", nil, function() G.shop_page(-1) end, 52)
  U.h_next = button(p, 6, 132, -22, 96, 74, C.blu, "›", nil, function() G.shop_page(1) end, 52)
  U.h_coins = chip(p, 7, 30, -30, 190, "i_coin")
  button(p, 8, -26, -22, 190, 74, C.red, "Готово", nil, G.back, 28)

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
  U.w, U.h = w, h; U.k = math.min(w, h) / 720; U.land = w / U.k >= 1140
  local nar = (not U.land and is_mobile()) and 34 or 0
  local side = (U.land and is_mobile()) and 34 or 0
  if U.land then
    U.logo.anchor = 0; U.logo.position = Vector2(20 + side, 120); U.logo.size = Vector2(400, 216)
    U.m_play.root.anchor = 7; U.m_play.root.position = Vector2(0, -128); U.m_row.position = Vector2(0, -24)
    U.tray.size = Vector2(1130, 250); U.tray.position = Vector2(0, -8)
    for i, c in ipairs(U.cells) do local col, row = (i - 1) % 7, (i - 1) // 7; c.root.position = Vector2(16 + col * 108, 44 + row * 101) end
    U.t_temp.root.position = Vector2(776, 44); U.t_temp.root.size = Vector2(104, 199)
    U.t_mix.root.anchor = 8; U.t_mix.root.position = Vector2(-14, -10); U.t_clear.root.anchor = 2; U.t_clear.root.position = Vector2(-14, 14)
    U.t_info.position = Vector2(22, 8); U.t_info.size = Vector2(740, 34)
    U.order.position = Vector2(20 + side, 86); U.r_panel.anchor = 5; U.r_panel.position = Vector2(-20 - side, 0)
    U.hint.position = Vector2(180, 90); U.hint.size = Vector2(520, 110)
  else
    U.logo.anchor = 1; U.logo.position = Vector2(0, 130 + nar); U.logo.size = Vector2(620, 334)
    U.m_play.root.anchor = 7; U.m_play.root.position = Vector2(0, -160); U.m_row.position = Vector2(0, -44)
    U.tray.size = Vector2(704, 476); U.tray.position = Vector2(0, -8)
    for i, c in ipairs(U.cells) do local col, row = (i - 1) % 5, (i - 1) // 5; c.root.position = Vector2(20 + col * 134, 48 + row * 101) end
    U.t_temp.root.position = Vector2(20 + 4 * 134, 48 + 2 * 101); U.t_temp.root.size = Vector2(104, 98)
    U.t_mix.root.anchor = 8; U.t_mix.root.position = Vector2(-20, -10); U.t_clear.root.anchor = 6; U.t_clear.root.position = Vector2(20, -20)
    U.t_info.position = Vector2(22, 10); U.t_info.size = Vector2(660, 34)
    U.order.position = Vector2((w / U.k - 370) / 2, 168 + nar); U.r_panel.anchor = 7; U.r_panel.position = Vector2(0, -40)
    U.hint.position = Vector2(0, 392 + nar); U.hint.size = Vector2(660, 110)
  end
  U.m_chip.position = Vector2(20 + side, 20 + nar); U.m_time.position = Vector2(26 + side, 86 + nar); U.m_gear.root.position = Vector2(-18 - side, 14 + nar)
  U.s_pause.root.position = Vector2(-14 - side, 8 + nar); U.s_book.root.position = Vector2(-96 - side, 8 + nar); U.s_news.root.position = Vector2(-178 - side, 8 + nar)
  U.s_clockbox.position = Vector2(0, U.land and 14 or 96 + nar)
end
function U.show(n) U.cur = n; for k, s in pairs(U.scr) do s.visible = k == n end end
-- поверх экрана «serve» показываются карточки результата, паузы и книги
function U.overlay(n, under) U.cur = n; for k, s in pairs(U.scr) do s.visible = k == n or k == under end end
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
