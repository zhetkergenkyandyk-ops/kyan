-- Главное меню в аркадном стиле: шоурум с машиной на поворотном столе, наклонные плитки, гараж и автосалон с лентой машин,
-- выбор трассы, сетевая игра, настройки
local S = require("res://scripts/state.lua")
local NET = require("res://scripts/net.lua")
local U = require("res://scripts/ui.lua")
local WX = require("res://scripts/weather.lua")
local CAT = S.cat

local ui, screen
local show_car_id = nil
local car_node = nil
local spin = 0
local cam_t = 0
local browse = 1           -- индекс машины в гараже
local sel_track = 1
local net_ui = {}
local refresh_t = 0
local Q_NAMES = {"Низкое", "Среднее", "Высокое", "Ультра", "Ультра + RT", "Кино (RT max)"}
local DIFF = {"Лёгкая", "Средняя", "Сложная"}
local PALETTE = CAT.paints

local function click() local c = get_node("Click"); c:play() end
local function cash() get_node("Cash"):play() end

-- ------------------------------------------------------------ машина в шоуруме
local function show_car(id, force)
  if show_car_id == id and not force then return end
  if car_node then car_node:queue_free(); car_node = nil end
  show_car_id = id
  local c = load("res://cars/" .. id .. "/car.tscn"):instantiate()
  c.freeze = true
  c.position = Vector3(0, 0.08, 0)
  get_node("Turntable"):add_child(c)
  local info = CAT.car_by_id[id]
  if info.paint then local col = S.color(id); c:get_node("Paint").albedo_color = Color(col[1], col[2], col[3], 1) end
  for _, n in ipairs({"Engine", "Skid", "Hit"}) do local a = c:get_node_or_null(n); if a then a:stop(); a.volume_db = -80 end end
  car_node = c
end

local function set_paint(id, col)
  S.data.colors[id] = col; S.save()
  if car_node and show_car_id == id then local p = car_node:get_node_or_null("Paint"); if p then p.albedo_color = Color(col[1], col[2], col[3], 1) end end
end

-- ------------------------------------------------------------ общий каркас экрана
local top = {}
local function header(title)
  U.clear(ui)
  -- верхняя полоса: тёмный градиент, сходящий на нет (не режет глаз)
  U.rect(ui, 0, 0, 1920, 150, Color(0.02, 0.02, 0.03, 0.85), {gradient = 1, color2 = Color(0.02, 0.02, 0.03, 0)})
  U.add(ui, "TextureRect", {position = Vector2(34, 12), size = Vector2(380, 117), texture = "res://tex/logo.png", stretch_mode = 1})
  if title then
    U.rect(ui, 446, 30, 4, 52, Color(1, 1, 1, 0.25), {skew = 16})
    U.title(ui, title, 478, 32, 40, {w = 900, font_color = U.TEXT})
  end
  local chip = U.panel(ui, 2, -40, 28, 560, 64, {skew = true, color = Color(0.06, 0.07, 0.09, 0.85), color2 = Color(0.06, 0.07, 0.09, 0.6)})
  top.name = U.label(chip, S.data.name, 34, 16, 24, {w = 250})
  U.rect(chip, 300, 12, 3, 40, Color(1, 1, 1, 0.15), {skew = 12})
  top.money = U.title(chip, S.fmt_money(S.data.money), 300, 12, 30, {w = 230, horizontal_alignment = 2, font_color = U.ACCENT})
end
local function refresh_top() if top.money then top.money.text = S.fmt_money(S.data.money); top.name.text = S.data.name end end

local function back_button(fn)
  U.button(ui, "‹  НАЗАД", 56, -28, 230, 58, function() click(); (fn or main_screen)() end, {anchor = 6, font_size = 24})
end

-- полоса характеристики: подпись, наклонная шкала, значение
local function stat_row(parent, y, name, v, maxv, txt, col)
  U.label(parent, name, 40, y, 20, {font_color = U.DIM, w = 200})
  U.bar(parent, 230, y + 6, 260, 14, math.max(0, math.min(v, maxv)), maxv, col or U.ACCENT2)
  U.title(parent, txt, 500, y - 2, 22, {w = 110, horizontal_alignment = 2})
end

-- ------------------------------------------------------------ главный экран
function main_screen()
  screen = "main"
  header(nil)
  show_car(S.data.car)
  -- карточка машины: крупное имя, класс, цифры
  local c = CAT.car_by_id[S.data.car]
  local st = S.stats(c.id)
  U.rect(ui, 0, 150, 1100, 190, Color(0.02, 0.02, 0.03, 0.55), {gradient = 2, color2 = Color(0.02, 0.02, 0.03, 0)})
  U.badge(ui, c.cls, 60, 170, 58)
  U.title(ui, c.name, 160, 166, 64, {w = 1100, h = 80})
  U.label(ui, string.format("%d л.с.   ·   %d км/ч   ·   %s   ·   %d кг", math.floor(st.hp), math.floor(st.vmax), c.drive, math.floor(st.mass)), 64, 252, 24, {w = 900, font_color = U.DIM})
  U.label(ui, "Побед: " .. S.data.wins .. "     Гонок: " .. S.data.races, 64, 290, 20, {w = 600, font_color = U.DIM})
  -- плитки внизу
  local items = {
    {"ГОНКА", "Заезд с соперниками", race_screen, 430, "primary"},
    {"ГАРАЖ", "Покраска и тюнинг", function() garage_screen(false) end, 280},
    {"АВТОСАЛОН", "Новые машины", function() garage_screen(true) end, 300},
    {"СЕТЬ", "P2P до 8 игроков", net_screen, 260},
    {"НАСТРОЙКИ", "Графика и звук", settings_screen, 290},
  }
  local x = 70
  for i, it in ipairs(items) do
    local prim = it[5] == "primary"
    local h = prim and 170 or 140
    local b = U.button(ui, "", x, -70, it[4], h, function() click(); it[3]() end,
                       {anchor = 6, style = it[5] or "ghost", skew = h * U.SK, color_normal = prim and U.ACCENT or Color(0.07, 0.08, 0.1, 0.86)})
    local tc = prim and U.DARK or U.TEXT
    U.title(b, it[1], 44, h - 92, prim and 52 or 36, {w = it[4] - 50, font_color = tc})
    U.label(b, it[2], 36, h - 38, 18, {w = it[4] - 50, font_color = prim and Color(0.15, 0.12, 0.05, 1) or U.DIM})
    x = x + it[4] + 22
  end
  U.button(ui, "ВЫХОД", -40, 110, 200, 50, function() S.save(); NET.leave(); get_tree():quit() end, {anchor = 2, font_size = 22, style = "ghost"})
  U.label(ui, "Enter / A — выбор   ·   Esc — назад", 0, -18, 16, {anchor = 7, w = 900, horizontal_alignment = 1, font_color = Color(1, 1, 1, 0.3)})
end

-- ------------------------------------------------------------ выбор трассы
function race_screen()
  screen = "race"
  header("ОДИНОЧНАЯ ГОНКА")
  local st = S.data.settings
  for i, t in ipairs(CAT.tracks) do if t.id == st.track then sel_track = i end end
  local cards = {}
  local W, H = 282, 330
  local compact = #CAT.tracks > 8   -- больше 8 трасс: три ряда карточек пониже
  if compact then H = 236 end
  local info
  local function mark()
    for k, c in ipairs(cards) do
      local on = k == sel_track
      c.border_color = on and U.ACCENT or Color(1, 1, 1, 0.1); c.border_width = on and 4 or 1
      c.color_normal = on and Color(0.16, 0.13, 0.04, 0.92) or Color(0.06, 0.07, 0.09, 0.85)
    end
  end
  local function draw_info()
    U.clear(info)
    local t = CAT.tracks[sel_track]
    U.title(info, t.name, 40, 26, 40, {w = 520})
    U.label(info, t.desc, 40, 84, 20, {w = 500, h = 60, autowrap = true, font_color = U.DIM})
    local function kv(y, k, v, col) U.label(info, k, 40, y, 22, {w = 260, font_color = U.DIM}); U.title(info, v, 260, y - 2, 24, {w = 280, horizontal_alignment = 2, font_color = col or U.TEXT}) end
    kv(154, "Длина круга", string.format("%.2f км", t.length / 1000))
    kv(190, "Время суток", t.tod)
    kv(226, "Сложность", DIFF[t.diff])
    kv(262, "Рекорд", S.fmt_time(S.data.best[t.id]), U.ACCENT)
    local function stepper(y, name, get, set, lo, hi, fmt)
      U.label(info, name, 40, y + 12, 22, {w = 220})
      local val = U.title(info, fmt(get()), 330, y + 10, 24, {w = 140, horizontal_alignment = 1})
      U.button(info, "–", 262, y, 64, 52, function() click(); set(math.max(lo, get() - 1)); val.text = fmt(get()); S.save() end, {font_size = 30})
      U.button(info, "+", 476, y, 64, 52, function() click(); set(math.min(hi, get() + 1)); val.text = fmt(get()); S.save() end, {font_size = 30})
    end
    stepper(318, "Круги", function() return st.laps end, function(v) st.laps = v end, 1, 10, tostring)
    stepper(378, "Соперники", function() return st.bots end, function(v) st.bots = v end, 0, 7, tostring)
    stepper(438, "Уровень ботов", function() return st.difficulty end, function(v) st.difficulty = v end, 1, 3, function(v) return DIFF[v] end)
    stepper(498, "Погода", function() return WX.index(st.weather or "clear") end, function(v) st.weather = WX.ids[v] end, 1, #WX.ids, function(v) return WX.names[WX.ids[v]] end)
  end
  for i, t in ipairs(CAT.tracks) do
    local col = (i - 1) % 4; local row = math.floor((i - 1) / 4)
    local x, y = 66 + col * (W + 24), 160 + row * (H + (compact and 16 or 24))
    local b = U.button(ui, "", x, y, W, H, nil, {skew = compact and 28 or 40, shade = 0.3})
    local mh = compact and 140 or 220
    U.add(b, "TextureRect", {texture = "res://tracks/" .. t.id .. "/map.png", position = Vector2((W - mh) / 2, 12), size = Vector2(mh, mh), stretch_mode = 1})
    U.title(b, t.name, 12, H - 86, 24, {w = W - 24, horizontal_alignment = 1})
    U.label(b, string.format("%.1f км  ·  %s", t.length / 1000, t.tod), 12, H - 48, 18, {w = W - 24, horizontal_alignment = 1, font_color = U.DIM})
    cards[i] = b
    b:connect("pressed", function() click(); sel_track = i; st.track = t.id; S.save(); mark(); draw_info() end)
  end
  mark()
  info = U.panel(ui, 2, -50, 160, 580, 570, {skew = 30})
  draw_info()
  U.button(ui, "СТАРТ  ›", -50, -50, 580, 100, function()
    click()
    local t = CAT.tracks[sel_track]
    S.race = {mode = "single", track = t.id, laps = st.laps, bots = st.bots, difficulty = st.difficulty, weather = st.weather or "clear"}
    S.save()
    get_tree():change_scene_to_file("res://scenes/race.tscn")
  end, {anchor = 8, font_size = 46, style = "primary"})
  back_button()
end

-- ------------------------------------------------------------ гараж и автосалон
function garage_screen(shop)
  screen = "garage"
  if shop then
    browse = 1
    for i, c in ipairs(CAT.cars) do if not S.data.owned[c.id] then browse = i; break end end
  else browse = CAT.car_by_id[S.data.car].index end
  if FORCE_BROWSE then browse = FORCE_BROWSE end
  local function draw()
    header(shop and "АВТОСАЛОН" or "ГАРАЖ")
    local c = CAT.cars[browse]
    show_car(c.id)
    local owned = S.data.owned[c.id]
    local n = #CAT.cars
    -- имя машины крупно слева сверху
    U.badge(ui, c.cls, 60, 160, 54)
    U.title(ui, c.name, 156, 154, 60, {w = 1000, h = 80})
    U.label(ui, c.desc, 64, 232, 20, {w = 760, h = 60, autowrap = true, font_color = U.DIM})
    -- лента машин внизу: наклонные карточки
    local gap = 14
    local bw = math.floor((1800 - (n - 1) * gap) / n)
    local x0 = (1920 - (n * bw + (n - 1) * gap)) / 2
    for i, cc in ipairs(CAT.cars) do
      local own = S.data.owned[cc.id]
      local sel = i == browse
      local b = U.button(ui, "", x0 + (i - 1) * (bw + gap), -110, bw, 86, function() click(); browse = i; draw() end,
        {anchor = 6, skew = 26, shade = 0.3, border_width = sel and 3 or 1, border_color = sel and U.ACCENT or Color(1, 1, 1, 0.1),
         color_normal = sel and Color(0.2, 0.16, 0.04, 0.95) or Color(0.06, 0.07, 0.09, 0.85)})
      U.title(b, cc.name, 18, 10, 18, {w = bw - 30, clip_text = true})
      U.label(b, own and (cc.id == S.data.car and "ВЫБРАНА" or "В ГАРАЖЕ") or S.fmt_money(cc.price), 14, 44, 16,
              {w = bw - 50, font_color = own and U.GREEN or U.ACCENT})
      U.title(b, cc.cls, bw - 46, 42, 24, {w = 30, horizontal_alignment = 2, font_color = U.CLASS_COL[cc.cls] or U.TEXT})
    end
    local owned_n = 0; for _, cc in ipairs(CAT.cars) do if S.data.owned[cc.id] then owned_n = owned_n + 1 end end
    U.title(ui, string.format("%d / %d   ·   в гараже %d", browse, n, owned_n), 64, -206, 22, {anchor = 6, w = 500, outline = true, outline_size = 0.08})
    U.button(ui, "‹", 56, -20, 84, 120, function() click(); browse = (browse - 2) % n + 1; draw() end, {anchor = 3, font_size = 56})
    U.button(ui, "›", -740, -20, 84, 120, function() click(); browse = browse % n + 1; draw() end, {anchor = 5, font_size = 56})
    -- панель характеристик справа
    local p = U.panel(ui, 2, -50, 150, 660, 720, {skew = 34})
    U.section(p, "ХАРАКТЕРИСТИКИ", 40, 26)
    local st = S.stats(c.id)
    local acc = st.hp / st.mass * 1000
    stat_row(p, 76, "Мощность", st.hp, 1000, math.floor(st.hp) .. " л.с.")
    stat_row(p, 114, "Макс. скорость", st.vmax, 360, math.floor(st.vmax) .. " км/ч")
    stat_row(p, 152, "Разгон", acc, 760, string.format("%.0f", acc))
    stat_row(p, 190, "Сцепление", st.grip, 2.8, string.format("%.2f", st.grip))
    stat_row(p, 228, "Масса", 2300 - st.mass, 1800, math.floor(st.mass) .. " кг")
    U.label(p, "Привод " .. c.drive, 40, 268, 20, {w = 580, font_color = U.DIM})
    if not owned then
      local can = S.data.money >= c.price
      U.section(p, "ЦЕНА", 40, 330)
      U.title(p, S.fmt_money(c.price), 40, 372, 58, {w = 580, font_color = can and U.ACCENT or U.RED})
      U.button(p, can and "КУПИТЬ" or "НЕ ХВАТАЕТ ДЕНЕГ", 40, 470, 580, 96, function()
        if S.data.money < c.price then return end
        S.data.money = S.data.money - c.price; S.data.owned[c.id] = true; S.data.car = c.id; S.save(); cash(); draw()
      end, {font_size = 38, disabled = not can, style = can and "primary" or "ghost"})
      if not can then U.label(p, "Выигрывайте гонки, чтобы заработать CR", 40, 586, 20, {w = 580, font_color = U.DIM}) end
    else
      if c.id ~= S.data.car then
        U.button(p, "ВЫБРАТЬ", 40, 316, 580, 76, function() click(); S.data.car = c.id; S.save(); NET.update_me(); draw() end, {font_size = 32, style = "primary"})
      else U.title(p, "ВЫБРАНА ДЛЯ ГОНОК", 40, 330, 28, {w = 580, font_color = U.GREEN}) end
      local y = 418
      if c.paint then
        U.section(p, "ПОКРАСКА", 40, y)
        for k, col in ipairs(PALETTE) do
          U.button(p, "", 46 + (k - 1) * 50, y + 40, 40, 40, function() click(); set_paint(c.id, col); NET.update_me() end,
                   {skew = 12, shade = 0, border_width = 1, color_normal = Color(col[1], col[2], col[3], 1), color_hover = Color(col[1] * 1.3 + 0.05, col[2] * 1.3 + 0.05, col[3] * 1.3 + 0.05, 1)})
        end
        y = y + 100
      else
        U.label(p, "Заводская ливрея", 40, y, 20, {font_color = U.DIM, w = 580}); y = y + 40
      end
      U.section(p, "ТЮНИНГ", 40, y)
      local up = S.upgrades(c.id)
      local rows = {{"engine", "Двигатель"}, {"tires", "Шины"}, {"weight", "Облегчение"}}
      for k, r in ipairs(rows) do
        local yy = y + 42 + (k - 1) * 58
        local lvl = up[r[1]] or 0
        U.label(p, r[2], 40, yy + 12, 22, {w = 160})
        for l = 1, 3 do U.rect(p, 200 + (l - 1) * 36, yy + 16, 28, 18, l <= lvl and U.ACCENT or Color(1, 1, 1, 0.1), {skew = 8}) end
        if lvl < 3 then
          local price = S.UPGRADE_PRICE[r[1]][lvl + 1]
          U.button(p, S.fmt_money(price), 330, yy, 290, 50, function()
            if S.data.money < price then return end
            S.data.money = S.data.money - price; up[r[1]] = lvl + 1; S.save(); cash(); NET.update_me(); draw()
          end, {font_size = 22, disabled = S.data.money < price})
        else U.title(p, "МАКСИМУМ", 330, yy + 10, 22, {w = 290, font_color = U.ACCENT, horizontal_alignment = 1}) end
      end
    end
    back_button()
  end
  draw()
end

-- ------------------------------------------------------------ сетевая игра
local function lobby_view()
  screen = "lobby"
  header(NET.host and "ЛОББИ — ВЫ ХОСТ" or "ЛОББИ")
  local p = U.panel(ui, 0, 60, 160, 900, 640, {skew = 30})
  U.section(p, "ИГРОКИ", 40, 24)
  net_ui.players = U.add(p, "Control", {position = Vector2(40, 70), size = Vector2(820, 420)})
  net_ui.log = U.label(p, "", 40, 500, 18, {w = 820, h = 130, font_color = U.DIM, autowrap = true})
  local r = U.panel(ui, 2, -50, 160, 820, 640, {skew = 30})
  U.section(r, "ТРАССА", 40, 24)
  net_ui.track = U.title(r, "", 40, 62, 36, {w = 760})
  net_ui.laps = U.label(r, "", 40, 110, 22, {w = 760, font_color = U.DIM})
  net_ui.map = U.add(r, "TextureRect", {position = Vector2(40, 150), size = Vector2(290, 290), stretch_mode = 1})
  if NET.host then
    local names = {}; for _, t in ipairs(CAT.tracks) do names[#names + 1] = t.name end
    local cur = 0; for i, t in ipairs(CAT.tracks) do if t.id == NET.lobby.track then cur = i - 1 end end
    local ob = U.add(r, "OptionButton", {items = table.concat(names, "\n"), selected = cur, position = Vector2(360, 150), size = Vector2(420, 56), font_size = 22})
    ob:connect("item_selected", function(i) NET.set_lobby(CAT.tracks[i + 1].id, NET.lobby.laps) end)
    local wn = {}; for _, w in ipairs(WX.ids) do wn[#wn + 1] = WX.names[w] end
    U.label(r, "Погода", 360, 428, 22, {w = 150})
    local wo = U.add(r, "OptionButton", {items = table.concat(wn, "\n"), selected = WX.index(NET.lobby.weather or "clear") - 1, position = Vector2(510, 416), size = Vector2(270, 56), font_size = 22})
    wo:connect("item_selected", function(i) NET.lobby.weather = WX.ids[i + 1]; S.data.settings.weather = NET.lobby.weather; S.save(); NET.push_lobby() end)
    U.label(r, "Круги", 360, 238, 22, {w = 150})
    net_ui.lapv = U.title(r, "", 590, 236, 26, {w = 80, horizontal_alignment = 1})
    U.button(r, "–", 510, 226, 64, 52, function() click(); NET.set_lobby(NET.lobby.track, math.max(1, NET.lobby.laps - 1)) end, {font_size = 30})
    U.button(r, "+", 690, 226, 64, 52, function() click(); NET.set_lobby(NET.lobby.track, math.min(10, NET.lobby.laps + 1)) end, {font_size = 30})
    local ips = Net.local_ips()
    U.label(r, "Ваш адрес для друзей:", 360, 300, 20, {w = 420, font_color = U.DIM})
    U.label(r, (#ips > 0 and table.concat(ips, ", ") or "127.0.0.1") .. "   порт " .. Net.port(), 360, 328, 22, {w = 420, h = 70, autowrap = true, font_color = U.ACCENT})
    U.button(r, "НАЧАТЬ ГОНКУ  ›", 40, 510, 740, 96, function() click(); NET.start_race() end, {font_size = 38, style = "primary"})
  else
    U.title(r, "Ожидание старта от хоста…", 40, 540, 28, {w = 740, font_color = U.DIM})
  end
  back_button(function() NET.leave(); net_screen() end)
  refresh_t = 0
end

local function refresh_lobby()
  if screen ~= "lobby" or not net_ui.players then return end
  U.clear(net_ui.players)
  local y = 0
  for _, p in ipairs(NET.peer_list()) do
    local c = CAT.car_by_id[p.car] or CAT.cars[1]
    local row = U.rect(net_ui.players, 0, y, 820, 46, p.me and Color(1.0, 0.76, 0.1, 0.16) or Color(1, 1, 1, 0.04), {skew = 14})
    local host = NET.lobby and p.id == NET.lobby.host_id
    U.title(row, (host and "[хост] " or "") .. p.name .. (p.me and "  (вы)" or ""), 18, 8, 24, {w = 420})
    U.label(row, c.name .. "  ·  класс " .. c.cls, 420, 11, 20, {w = 380, horizontal_alignment = 2, font_color = U.DIM})
    y = y + 54
  end
  if NET.lobby then
    local t = CAT.track_by_id[NET.lobby.track]
    if t then net_ui.track.text = t.name; net_ui.map.texture = "res://tracks/" .. t.id .. "/map.png"; net_ui.laps.text = string.format("%.1f км  ·  кругов: %d  ·  %s", t.length / 1000, NET.lobby.laps, WX.names[NET.lobby.weather or "clear"] or "")
      if net_ui.lapv then net_ui.lapv.text = tostring(NET.lobby.laps) end end
  else net_ui.track.text = "Подключение…" end
  local log = ""; for i = 1, math.min(4, #NET.log) do log = log .. NET.log[i] .. "\n" end
  net_ui.log.text = log
end

function net_screen()
  screen = "net"
  header("СЕТЕВАЯ ИГРА")
  local st = S.data.settings
  local p = U.panel(ui, 0, 60, 160, 840, 800, {skew = 30})
  U.section(p, "ИМЯ ИГРОКА", 40, 24)
  local name = U.add(p, "LineEdit", {text = S.data.name, position = Vector2(40, 66), size = Vector2(760, 56), font_size = 24, max_length = 18})
  name:connect("text_changed", function(t) if #t > 0 then S.data.name = t; S.save(); refresh_top() end end)
  U.button(p, "СОЗДАТЬ ИГРУ", 40, 150, 760, 84, function()
    click(); local ok, err = NET.host_game(); if ok then lobby_view() else NET.addlog(err) end
  end, {font_size = 34, style = "primary"})
  U.section(p, "ПОДКЛЮЧИТЬСЯ ПО АДРЕСУ", 40, 262)
  local ip = U.add(p, "LineEdit", {text = st.last_ip or "", placeholder_text = "например 26.12.34.56 или 192.168.1.5:47800", position = Vector2(40, 304), size = Vector2(530, 60), font_size = 22})
  local function do_join(addr)
    addr = addr or ip.text
    local h, prt = addr:match("^%s*([^:%s]+):?(%d*)%s*$")
    if not h then NET.addlog("Неверный адрес"); return end
    local ipaddr = Net.resolve(h) or h
    st.last_ip = addr; S.save()
    if NET.join(ipaddr, tonumber(prt) or NET.PORT) then lobby_view() end
  end
  U.button(p, "ВОЙТИ", 590, 304, 210, 60, function() click(); do_join() end, {font_size = 26})
  ip:connect("text_submitted", function(t) do_join(t) end)
  U.section(p, "ИГРЫ В ЛОКАЛЬНОЙ СЕТИ", 40, 394)
  U.button(p, "ОБНОВИТЬ", 590, 388, 210, 50, function() click(); NET.discover() end, {font_size = 20})
  net_ui.found = U.add(p, "Control", {position = Vector2(40, 450), size = Vector2(760, 260)})
  net_ui.status = U.label(p, "", 40, 720, 20, {w = 760, h = 70, font_color = U.DIM, autowrap = true})
  local h = U.panel(ui, 2, -50, 160, 720, 800, {skew = 30})
  U.section(h, "КАК ИГРАТЬ ПО СЕТИ", 40, 24)
  U.label(h, "Соединение напрямую между игроками (P2P, UDP), без серверов.\n\n" ..
             "• Одна сеть (Wi-Fi / LAN): хост жмёт «Создать игру», остальные — «Обновить» и выбирают игру из списка.\n\n" ..
             "• Через интернет: проще всего поставить всем Radmin VPN, ZeroTier или Hamachi, зайти в одну сеть и подключаться по их адресу.\n\n" ..
             "• Без VPN: хост открывает на роутере UDP-порт 47800 (проброс портов) и сообщает свой внешний IP.\n\n" ..
             "• Если Windows спросит про брандмауэр — разрешите доступ.\n\n" ..
             "До 8 игроков. Машина, покраска и тюнинг берутся из вашего гаража.",
           40, 76, 21, {w = 640, h = 700, autowrap = true, font_color = U.DIM})
  back_button(function() if not NET.host and not NET.lobby then NET.leave() end; main_screen() end)
  NET.discover()
  refresh_t = 0
end

local function refresh_found()
  if screen ~= "net" or not net_ui.found then return end
  U.clear(net_ui.found)
  local y = 0
  for key, g in pairs(NET.found) do
    local t = CAT.track_by_id[g.track]
    local b = U.button(net_ui.found, "", 0, y, 760, 60, function() click(); if NET.join(g.ip, g.port) then lobby_view() end end, {skew = 18})
    U.title(b, g.name .. "  ·  " .. (t and t.name or "?") .. "  ·  игроков: " .. g.n, 24, 14, 22, {w = 540})
    U.label(b, g.ip, 520, 17, 18, {w = 220, horizontal_alignment = 2, font_color = U.DIM})
    y = y + 70
    if y > 200 then break end
  end
  if y == 0 then U.label(net_ui.found, "Пока ничего не найдено…", 0, 10, 20, {w = 760, font_color = Color(1, 1, 1, 0.35)}) end
  local log = ""; for i = 1, math.min(2, #NET.log) do log = log .. NET.log[i] .. "\n" end
  net_ui.status.text = log
end

-- ------------------------------------------------------------ настройки
function settings_screen()
  screen = "settings"
  header("НАСТРОЙКИ")
  local st = S.data.settings
  local p = U.panel(ui, 0, 60, 160, 1000, 790, {skew = 30})
  U.section(p, "ГРАФИКА И ЗВУК", 40, 22)
  local y = 70
  local function row(name) U.label(p, name, 40, y + 12, 22, {w = 400}); local yy = y; y = y + 62; return yy end
  local yy = row("Качество графики")
  local q = U.add(p, "OptionButton", {items = table.concat(Q_NAMES, "\n"), selected = st.quality, position = Vector2(440, yy), size = Vector2(500, 52), font_size = 22})
  q:connect("item_selected", function(i) st.quality = i; S.apply_settings(); S.save() end)
  yy = row("Качество текстур")
  local TQ = {{"Ультра (4K)", 0}, {"Высокое (2K)", 2048}, {"Среднее (1K)", 1024}}
  local tq_names = {}; local tq_sel = 0
  for i, t in ipairs(TQ) do tq_names[i] = t[1]; if (st.tex_limit or 0) == t[2] then tq_sel = i - 1 end end
  local tq = U.add(p, "OptionButton", {items = table.concat(tq_names, "\n"), selected = tq_sel, position = Vector2(440, yy), size = Vector2(500, 52), font_size = 22})
  tq:connect("item_selected", function(i)
    st.tex_limit = TQ[i + 1][2]; Save.write("tex_quality", tostring(st.tex_limit)); Engine.texture_limit = st.tex_limit; S.save()
    NET.addlog("Качество текстур применится полностью после перезапуска игры")
  end)
  yy = row("Масштаб рендера")
  local rs_l = U.title(p, string.format("%d%%", st.render_scale * 100), 840, yy + 10, 24, {w = 100, horizontal_alignment = 2})
  local rs = U.add(p, "Slider", {min_value = 50, max_value = 150, step = 5, value = st.render_scale * 100, position = Vector2(440, yy + 14), size = Vector2(380, 30)})
  rs:connect("value_changed", function(v) st.render_scale = v / 100; rs_l.text = string.format("%d%%", v); S.apply_settings(); S.save() end)
  local function check(name, key, apply)
    local y0 = row(name)
    local cb = U.add(p, "CheckBox", {button_pressed = st[key] == true, position = Vector2(440, y0 + 4), size = Vector2(90, 46), text = "", style = 1})
    cb:connect("toggled", function(on) st[key] = on; if apply then S.apply_settings() end; S.save() end)
  end
  check("Авто-разрешение (снижает чёткость)", "dynamic_res", true)
  check("Размытие движения", "motion_blur", false)
  check("Полный экран", "fullscreen", true)
  check("Вертикальная синхронизация", "vsync", true)
  yy = row("Громкость звуков")
  local vol = U.add(p, "Slider", {min_value = -30, max_value = 6, step = 1, value = st.volume, position = Vector2(440, yy + 14), size = Vector2(500, 30)})
  vol:connect("value_changed", function(v) st.volume = v; S.save() end)
  yy = row("Громкость музыки")
  local mus = U.add(p, "Slider", {min_value = -40, max_value = 0, step = 1, value = st.music, position = Vector2(440, yy + 14), size = Vector2(500, 30)})
  mus:connect("value_changed", function(v) st.music = v; get_node("Music").volume_db = v; S.save() end)
  yy = row("Сетевой порт (UDP)")
  local port = U.add(p, "LineEdit", {text = tostring(st.port), position = Vector2(440, yy), size = Vector2(200, 52), font_size = 22})
  port:connect("text_changed", function(t) local n = tonumber(t); if n and n > 1024 and n < 65000 then st.port = math.floor(n); S.save() end end)
  local h = U.panel(ui, 2, -50, 160, 680, 790, {skew = 30})
  U.section(h, "УПРАВЛЕНИЕ", 40, 22)
  local keys = {{"Газ", "W / Вверх / RT"}, {"Тормоз, задний ход", "S / Вниз / LT"}, {"Руль", "A, D / стрелки / стик"}, {"Ручник (дрифт)", "Пробел / A"},
                {"Камера (4 вида)", "C / Y"}, {"Смотреть назад", "Q / RB"}, {"Вернуться на трассу", "R / X"}, {"Пауза", "Esc / Start"}}
  for i, k in ipairs(keys) do
    U.label(h, k[1], 40, 30 + i * 52, 22, {w = 300, font_color = U.DIM})
    U.title(h, k[2], 330, 28 + i * 52, 22, {w = 310, horizontal_alignment = 2})
  end
  U.label(h, "Мало FPS: качество «Среднее» или «Низкое», масштаб 85%. «Ультра + RT» и «Кино» — трассировка лучей для мощных видеокарт. " ..
             "Текстуры 4K требуют 6+ ГБ видеопамяти; при 4 ГБ выберите «Высокое (2K)» (после перезапуска).",
          40, 540, 19, {w = 600, h = 200, autowrap = true, font_color = U.ACCENT})
  back_button()
end

-- ------------------------------------------------------------
function _ready()
  if Engine.time_scale < 0.01 then Engine.time_scale = 1 end
  ui = U.add(self, "Control", {anchor = 9})
  get_node("Music").volume_db = S.data.settings.music or -10
  NET.listener = {start = function(m) get_tree():change_scene_to_file("res://scenes/race.tscn") end}
  if NET.active and NET.lobby then lobby_view() else main_screen() end
  local t = Save.read("menu_test")   -- для проверки экранов при сборке
  if t then t = t:gsub("%s", ""); local cn = t:match("^car(%d+)$"); if cn then FORCE_BROWSE = tonumber(cn); garage_screen(true) elseif t == "race" then race_screen() elseif t == "garage" then garage_screen(true) elseif t == "net" then net_screen() elseif t == "settings" then settings_screen() elseif t == "lobby" then NET.host_game(); lobby_view()
    elseif t == "netauto" then NET.host_game(); if Net.port() ~= NET.PORT then NET.join("127.0.0.1", NET.PORT) else auto_start = true end; lobby_view() end end
end

function _process(dt)
  -- поворотный стол и лёгкое движение камеры
  spin = spin + dt * 0.25
  get_node("Turntable").rotation = Vector3(0, spin, 0)
  cam_t = cam_t + dt
  local cam = get_node("Cam")
  local side = (screen == "garage") and -1.6 or 0
  local tgt = Vector3(5.6 + math.sin(cam_t * 0.15) * 0.4 + side * 0.3, 1.55 + math.sin(cam_t * 0.11) * 0.12, 6.4)
  local cur = cam.position
  cam.position = cur:lerp(tgt, math.min(dt * 1.5, 1))
  local look = screen == "garage" and Vector3(1.3, 0.55, -1.7) or Vector3(-0.9, 0.55, 0)
  local d = (look - cam.position):normalized()
  cam.rotation = Vector3(math.asin(d.y), math.atan(-d.x, -d.z), 0)
  refresh_t = refresh_t - dt
  if refresh_t <= 0 then
    refresh_t = 0.5
    refresh_top()
    refresh_lobby()
    refresh_found()
  end
  if auto_start and NET.lobby and not NET.lobby.started and #NET.peer_list() >= 2 then auto_start = false; NET.start_race() end
  if Input.is_action_just_pressed("pause") and screen ~= "main" then click(); if screen == "lobby" then NET.leave(); net_screen() else main_screen() end end
end

function _exit_tree()
  if NET.listener and NET.listener.start then NET.listener = nil end
end
