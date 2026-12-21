-- Главное меню: шоурум с машиной на поворотном столе, выбор трассы, гараж и автосалон, сетевая игра, настройки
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
local PALETTE = {{0.75, 0.04, 0.03}, {0.95, 0.35, 0.02}, {0.98, 0.75, 0.05}, {0.1, 0.5, 0.12}, {0.02, 0.25, 0.75}, {0.05, 0.6, 0.9},
                 {0.35, 0.08, 0.55}, {0.02, 0.02, 0.025}, {0.45, 0.47, 0.5}, {0.92, 0.92, 0.9}, {0.55, 0.4, 0.22}, {0.9, 0.2, 0.55}}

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
  local bar = U.rect(ui, 0, 0, 1920, 110, Color(0.01, 0.012, 0.02, 0.75), {anchor = 9})
  bar.anchor = 1; bar.position = Vector2(0, 0); bar.size = Vector2(1920, 110)
  U.label(ui, "QUANTA", 50, 22, 50, {font_color = U.TEXT, w = 300, outline = false})
  U.label(ui, "RACING", 262, 22, 50, {font_color = U.ACCENT, w = 300, outline = false})
  U.rect(ui, 50, 90, 400, 3, U.ACCENT)
  if title then U.label(ui, title, 520, 34, 34, {font_color = U.DIM, w = 800, outline = false}) end
  local chip = U.panel(ui, 2, -40, 24, 520, 64, {corner_radius = 32})
  top.name = U.label(chip, S.data.name, 28, 14, 26, {w = 240, outline = false})
  top.money = U.label(chip, S.fmt_money(S.data.money), 250, 14, 28, {w = 245, horizontal_alignment = 2, font_color = U.GOLD, outline = false})
end
local function refresh_top() if top.money then top.money.text = S.fmt_money(S.data.money); top.name.text = S.data.name end end

local function back_button(fn)
  U.button(ui, "‹  НАЗАД", 50, -24, 240, 60, function() click(); (fn or main_screen)() end, {anchor = 6})
end

local function stat_row(parent, y, name, v, maxv, txt, col)
  U.label(parent, name, 30, y, 20, {font_color = U.DIM, w = 220, outline = false})
  U.bar(parent, 230, y + 8, 250, 12, math.min(v, maxv), maxv, col or U.ACCENT)
  U.label(parent, txt, 490, y, 20, {w = 110, horizontal_alignment = 2, outline = false})
end

-- ------------------------------------------------------------ главный экран
function main_screen()
  screen = "main"
  header(nil)
  show_car(S.data.car)
  local items = {
    {"ГОНКА", "Одиночный заезд с соперниками", race_screen},
    {"ГАРАЖ", "Твои машины, покраска, тюнинг", function() garage_screen(false) end},
    {"АВТОСАЛОН", "Купить новую машину", function() garage_screen(true) end},
    {"СЕТЕВАЯ ИГРА", "P2P до 8 игроков: LAN или интернет", net_screen},
    {"НАСТРОЙКИ", "Графика, звук, управление", settings_screen},
    {"ВЫХОД", "", function() S.save(); NET.leave(); get_tree():quit() end},
  }
  for i, it in ipairs(items) do
    local y = 220 + (i - 1) * 104
    local b = U.button(ui, "", 50, y, 520, 90, function() click(); it[3]() end,
                       {color_normal = Color(0.03, 0.04, 0.06, 0.78), border_color = Color(1, 1, 1, 0.06), corner_radius = 6})
    U.label(b, it[1], 30, it[2] ~= "" and 12 or 24, 34, {w = 480, outline = false})
    if it[2] ~= "" then U.label(b, it[2], 30, 54, 18, {w = 480, font_color = U.DIM, outline = false}) end
    U.rect(b, 0, 14, 5, 62, i == 1 and U.ACCENT2 or U.ACCENT)
  end
  local c = CAT.car_by_id[S.data.car]
  local info = U.panel(ui, 8, -40, -40, 560, 150)
  U.label(info, c.name, 30, 18, 40, {w = 400, outline = false})
  U.label(info, "КЛАСС " .. c.cls, 420, 26, 26, {w = 120, horizontal_alignment = 2, font_color = U.ACCENT2, outline = false})
  local st = S.stats(c.id)
  U.label(info, string.format("%d л.с.   ·   %d км/ч   ·   %s", math.floor(st.hp), math.floor(st.vmax), c.drive), 30, 78, 22, {w = 520, font_color = U.DIM, outline = false})
  U.label(info, "Побед: " .. S.data.wins .. "   Гонок: " .. S.data.races, 30, 110, 18, {w = 520, font_color = U.DIM, outline = false})
  U.label(ui, "Enter / A — выбор   ·   движок QuantaEngine", 0, -18, 16, {anchor = 7, w = 900, horizontal_alignment = 1, font_color = Color(1, 1, 1, 0.3), outline = false})
end

-- ------------------------------------------------------------ выбор трассы
function race_screen()
  screen = "race"
  header("ОДИНОЧНАЯ ГОНКА")
  local st = S.data.settings
  for i, t in ipairs(CAT.tracks) do if t.id == st.track then sel_track = i end end
  local cards = {}
  local W, H = 290, 330
  local info
  local function draw_info()
    U.clear(info)
    local t = CAT.tracks[sel_track]
    U.label(info, t.name, 30, 20, 38, {w = 520, outline = false})
    U.label(info, t.desc, 30, 76, 20, {w = 520, h = 60, autowrap = true, font_color = U.DIM, outline = false})
    U.label(info, string.format("Длина круга: %.2f км", t.length / 1000), 30, 140, 22, {w = 520, outline = false})
    U.label(info, "Время суток: " .. t.tod, 30, 172, 22, {w = 520, outline = false})
    U.label(info, "Сложность: " .. DIFF[t.diff], 30, 204, 22, {w = 520, outline = false})
    U.label(info, "Рекорд: " .. S.fmt_time(S.data.best[t.id]), 30, 236, 22, {w = 520, font_color = U.GOLD, outline = false})
    local function stepper(y, name, get, set, lo, hi, fmt)
      U.label(info, name, 30, y + 10, 24, {w = 220, outline = false})
      local val = U.label(info, fmt(get()), 330, y + 10, 26, {w = 130, horizontal_alignment = 1, outline = false})
      U.button(info, "–", 270, y, 56, 52, function() click(); set(math.max(lo, get() - 1)); val.text = fmt(get()); S.save() end)
      U.button(info, "+", 464, y, 56, 52, function() click(); set(math.min(hi, get() + 1)); val.text = fmt(get()); S.save() end)
    end
    stepper(270, "Круги", function() return st.laps end, function(v) st.laps = v end, 1, 10, tostring)
    stepper(326, "Соперники", function() return st.bots end, function(v) st.bots = v end, 0, 7, tostring)
    stepper(382, "Сложность", function() return st.difficulty end, function(v) st.difficulty = v end, 1, 3, function(v) return DIFF[v] end)
    stepper(438, "Погода", function() return WX.index(st.weather or "clear") end, function(v) st.weather = WX.ids[v] end, 1, #WX.ids, function(v) return WX.names[WX.ids[v]] end)
  end
  for i, t in ipairs(CAT.tracks) do
    local col = (i - 1) % 4; local row = math.floor((i - 1) / 4)
    local x, y = 50 + col * (W + 20), 150 + row * (H + 20)
    local b = U.button(ui, "", x, y, W, H, nil, {color_normal = Color(0.03, 0.04, 0.06, 0.82), corner_radius = 10})
    U.add(b, "TextureRect", {texture = "res://tracks/" .. t.id .. "/map.png", position = Vector2(25, 14), size = Vector2(240, 240), stretch_mode = 1})
    U.label(b, t.name, 16, 256, 22, {w = 270, outline = false, horizontal_alignment = 1})
    U.label(b, string.format("%.1f км · %s", t.length / 1000, t.tod), 16, 290, 18, {w = 270, outline = false, horizontal_alignment = 1, font_color = U.DIM})
    cards[i] = b
    b:connect("pressed", function()
      click(); sel_track = i; st.track = t.id; S.save()
      for k, c in ipairs(cards) do c.border_color = k == i and U.ACCENT or Color(1, 1, 1, 0.1); c.border_width = k == i and 4 or 2 end
      draw_info()
    end)
  end
  for k, c in ipairs(cards) do c.border_color = k == sel_track and U.ACCENT or Color(1, 1, 1, 0.1); c.border_width = k == sel_track and 4 or 2 end
  info = U.panel(ui, 2, -40, 150, 560, 500)
  draw_info()
  U.button(ui, "СТАРТ  ›", -40, -50, 560, 90, function()
    click()
    local t = CAT.tracks[sel_track]
    S.race = {mode = "single", track = t.id, laps = st.laps, bots = st.bots, difficulty = st.difficulty, weather = st.weather or "clear"}
    S.save()
    get_tree():change_scene_to_file("res://scenes/race.tscn")
  end, {anchor = 8, font_size = 38, color_normal = Color(0.85, 0.28, 0.06, 0.95), color_hover = Color(1.0, 0.42, 0.12, 1), border_color = Color(1, 0.6, 0.3, 0.6)})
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
    -- лента машин внизу
    local n = #CAT.cars
    local bw = 214
    local strip_x = (1920 - n * (bw + 10)) / 2
    for i, cc in ipairs(CAT.cars) do
      local own = S.data.owned[cc.id]
      local b = U.button(ui, "", 0, -100, bw, 96, function() click(); browse = i; draw() end,
        {anchor = 7, color_normal = i == browse and Color(0.08, 0.25, 0.45, 0.95) or Color(0.03, 0.04, 0.06, 0.82), border_color = i == browse and U.ACCENT or Color(1, 1, 1, 0.08)})
      b.position = Vector2(strip_x + (i - 1) * (bw + 10) - 960 + bw / 2, -100)
      U.label(b, cc.name, 12, 10, 20, {w = bw - 24, outline = false})
      U.label(b, own and (cc.id == S.data.car and "ВЫБРАНА" or "В ГАРАЖЕ") or S.fmt_money(cc.price), 12, 40, 18,
              {w = bw - 24, outline = false, font_color = own and Color(0.4, 0.9, 0.5, 1) or U.GOLD})
      U.label(b, cc.cls, bw - 44, 58, 26, {w = 34, outline = false, font_color = U.ACCENT2, horizontal_alignment = 2})
    end
    U.button(ui, "‹", 40, -60, 70, 110, function() click(); browse = (browse - 2) % n + 1; draw() end, {anchor = 3, font_size = 56})
    -- панель характеристик
    local p = U.panel(ui, 2, -40, 130, 640, 760)
    U.label(p, c.name, 30, 20, 44, {w = 460, outline = false})
    U.label(p, "КЛАСС " .. c.cls, 480, 30, 28, {w = 130, horizontal_alignment = 2, font_color = U.ACCENT2, outline = false})
    U.label(p, c.desc, 30, 82, 20, {w = 580, h = 56, autowrap = true, font_color = U.DIM, outline = false})
    local st = S.stats(c.id)
    local acc = st.hp / st.mass * 1000
    stat_row(p, 150, "Мощность", st.hp, 720, math.floor(st.hp) .. " л.с.")
    stat_row(p, 186, "Макс. скорость", st.vmax, 360, math.floor(st.vmax) .. " км/ч")
    stat_row(p, 222, "Разгон", acc, 520, string.format("%.0f", acc))
    stat_row(p, 258, "Сцепление", st.grip, 2.4, string.format("%.2f", st.grip))
    stat_row(p, 294, "Нитро", st.nitro, 2.1, string.format("×%.2f", st.nitro), Color(0.3, 0.7, 1, 1))
    U.label(p, "Привод " .. c.drive .. "   ·   масса " .. c.mass .. " кг", 30, 330, 20, {w = 580, font_color = U.DIM, outline = false})
    if not owned then
      local can = S.data.money >= c.price
      U.label(p, S.fmt_money(c.price), 30, 400, 44, {w = 580, font_color = can and U.GOLD or Color(1, 0.35, 0.3, 1), outline = false})
      U.button(p, can and "КУПИТЬ" or "НЕ ХВАТАЕТ ДЕНЕГ", 30, 470, 580, 84, function()
        if S.data.money < c.price then return end
        S.data.money = S.data.money - c.price; S.data.owned[c.id] = true; S.data.car = c.id; S.save(); cash(); draw()
      end, {font_size = 34, disabled = not can, color_normal = can and Color(0.1, 0.55, 0.2, 0.95) or Color(0.2, 0.2, 0.22, 0.9), color_hover = Color(0.15, 0.7, 0.3, 1)})
    else
      if c.id ~= S.data.car then
        U.button(p, "ВЫБРАТЬ", 30, 380, 580, 70, function() click(); S.data.car = c.id; S.save(); NET.update_me(); draw() end,
                 {font_size = 30, color_normal = Color(0.08, 0.35, 0.65, 0.95)})
      else U.label(p, "Эта машина выбрана для гонок", 30, 395, 24, {w = 580, font_color = Color(0.4, 0.9, 0.5, 1), outline = false}) end
      -- покраска
      local y = 470
      if c.paint then
        U.label(p, "ПОКРАСКА", 30, y, 20, {font_color = U.DIM, w = 300, outline = false})
        for k, col in ipairs(PALETTE) do
          local b = U.button(p, "", 30 + (k - 1) * 48, y + 32, 40, 40, function() click(); set_paint(c.id, col); NET.update_me() end,
                             {color_normal = Color(col[1], col[2], col[3], 1), color_hover = Color(col[1] * 1.3, col[2] * 1.3, col[3] * 1.3, 1), corner_radius = 20})
        end
        y = y + 90
      else
        U.label(p, "Заводская ливрея (раллийная окраска)", 30, y, 20, {font_color = U.DIM, w = 580, outline = false}); y = y + 40
      end
      -- тюнинг
      U.label(p, "ТЮНИНГ", 30, y, 20, {font_color = U.DIM, w = 300, outline = false})
      local up = S.upgrades(c.id)
      local rows = {{"engine", "Двигатель", "+8% мощности"}, {"tires", "Шины", "+5% сцепления"}, {"nitro", "Нитро", "+35% запаса"}}
      for k, r in ipairs(rows) do
        local yy = y + 30 + (k - 1) * 58
        local lvl = up[r[1]]
        U.label(p, r[2], 30, yy + 10, 22, {w = 160, outline = false})
        for l = 1, 3 do U.rect(p, 180 + (l - 1) * 34, yy + 16, 28, 14, l <= lvl and U.ACCENT or Color(1, 1, 1, 0.1)) end
        if lvl < 3 then
          local price = S.UPGRADE_PRICE[r[1]][lvl + 1]
          U.button(p, S.fmt_money(price), 300, yy, 310, 48, function()
            if S.data.money < price then return end
            S.data.money = S.data.money - price; up[r[1]] = lvl + 1; S.save(); cash(); NET.update_me(); draw()
          end, {font_size = 20, disabled = S.data.money < price})
        else U.label(p, "МАКСИМУМ", 300, yy + 10, 22, {w = 310, font_color = U.GOLD, horizontal_alignment = 1, outline = false}) end
      end
    end
    U.button(ui, "›", -700, -60, 70, 110, function() click(); browse = browse % n + 1; draw() end, {anchor = 5, font_size = 56})
    back_button()
  end
  draw()
end

-- ------------------------------------------------------------ сетевая игра
local function lobby_view()
  screen = "lobby"
  header(NET.host and "СЕТЕВАЯ ИГРА — ВЫ ХОСТ" or "СЕТЕВАЯ ИГРА — ЛОББИ")
  local p = U.panel(ui, 0, 50, 140, 900, 640)
  U.label(p, "ИГРОКИ", 30, 20, 24, {font_color = U.DIM, w = 400, outline = false})
  net_ui.players = U.add(p, "Control", {position = Vector2(30, 60), size = Vector2(840, 420)})
  net_ui.log = U.label(p, "", 30, 500, 18, {w = 840, h = 130, font_color = U.DIM, outline = false, autowrap = true})
  local r = U.panel(ui, 2, -40, 140, 820, 640)
  U.label(r, "ТРАССА", 30, 20, 24, {font_color = U.DIM, w = 400, outline = false})
  net_ui.track = U.label(r, "", 30, 56, 36, {w = 760, outline = false})
  net_ui.laps = U.label(r, "", 30, 104, 24, {w = 760, outline = false, font_color = U.DIM})
  net_ui.map = U.add(r, "TextureRect", {position = Vector2(30, 150), size = Vector2(300, 300), stretch_mode = 1})
  if NET.host then
    local names = {}; for _, t in ipairs(CAT.tracks) do names[#names + 1] = t.name end
    local cur = 0; for i, t in ipairs(CAT.tracks) do if t.id == NET.lobby.track then cur = i - 1 end end
    local ob = U.add(r, "OptionButton", {items = table.concat(names, "\n"), selected = cur, position = Vector2(360, 150), size = Vector2(430, 56), font_size = 22})
    ob:connect("item_selected", function(i) NET.set_lobby(CAT.tracks[i + 1].id, NET.lobby.laps) end)
    local wn = {}; for _, w in ipairs(WX.ids) do wn[#wn + 1] = WX.names[w] end
    U.label(r, "Погода", 360, 428, 24, {w = 150, outline = false})
    local wo = U.add(r, "OptionButton", {items = table.concat(wn, "\n"), selected = WX.index(NET.lobby.weather or "clear") - 1, position = Vector2(520, 416), size = Vector2(270, 56), font_size = 22})
    wo:connect("item_selected", function(i) NET.lobby.weather = WX.ids[i + 1]; S.data.settings.weather = NET.lobby.weather; S.save(); NET.push_lobby() end)
    U.label(r, "Круги", 360, 236, 24, {w = 150, outline = false})
    net_ui.lapv = U.label(r, "", 580, 236, 26, {w = 96, horizontal_alignment = 1, outline = false})
    U.button(r, "–", 520, 226, 56, 52, function() click(); NET.set_lobby(NET.lobby.track, math.max(1, NET.lobby.laps - 1)) end)
    U.button(r, "+", 680, 226, 56, 52, function() click(); NET.set_lobby(NET.lobby.track, math.min(10, NET.lobby.laps + 1)) end)
    local ips = Net.local_ips()
    U.label(r, "Ваш адрес для друзей:", 360, 300, 20, {w = 430, font_color = U.DIM, outline = false})
    U.label(r, (#ips > 0 and table.concat(ips, ", ") or "127.0.0.1") .. "   порт " .. Net.port(), 360, 328, 22, {w = 430, h = 70, autowrap = true, font_color = U.GOLD, outline = false})
    U.button(r, "НАЧАТЬ ГОНКУ  ›", 30, 520, 760, 90, function() click(); NET.start_race() end,
             {font_size = 36, color_normal = Color(0.85, 0.28, 0.06, 0.95), color_hover = Color(1.0, 0.42, 0.12, 1)})
  else
    U.label(r, "Ожидание старта от хоста…", 30, 540, 26, {w = 760, font_color = U.DIM, outline = false})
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
    local row = U.rect(net_ui.players, 0, y, 840, 46, p.me and Color(0.12, 0.62, 1.0, 0.18) or Color(1, 1, 1, 0.04))
    local host = NET.lobby and p.id == NET.lobby.host_id
    U.label(row, (host and "[хост] " or "") .. p.name .. (p.me and "  (вы)" or ""), 14, 8, 24, {w = 420, outline = false})
    U.label(row, c.name .. "  ·  класс " .. c.cls, 440, 10, 20, {w = 380, horizontal_alignment = 2, font_color = U.DIM, outline = false})
    y = y + 52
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
  local p = U.panel(ui, 0, 50, 140, 820, 820)
  U.label(p, "Имя игрока", 30, 24, 22, {font_color = U.DIM, w = 300, outline = false})
  local name = U.add(p, "LineEdit", {text = S.data.name, position = Vector2(30, 56), size = Vector2(760, 56), font_size = 24, max_length = 18})
  name:connect("text_changed", function(t) if #t > 0 then S.data.name = t; S.save(); refresh_top() end end)
  U.button(p, "СОЗДАТЬ ИГРУ (ХОСТ)", 30, 140, 760, 80, function()
    click(); local ok, err = NET.host_game(); if ok then lobby_view() else NET.addlog(err) end
  end, {font_size = 30, color_normal = Color(0.08, 0.35, 0.65, 0.95)})
  U.label(p, "Подключиться по адресу (IP или IP:порт)", 30, 250, 22, {font_color = U.DIM, w = 760, outline = false})
  local ip = U.add(p, "LineEdit", {text = st.last_ip or "", placeholder_text = "например 26.12.34.56 или 192.168.1.5:47800", position = Vector2(30, 282), size = Vector2(530, 60), font_size = 24})
  local function do_join(addr)
    addr = addr or ip.text
    local h, prt = addr:match("^%s*([^:%s]+):?(%d*)%s*$")
    if not h then NET.addlog("Неверный адрес"); return end
    local ipaddr = Net.resolve(h) or h
    st.last_ip = addr; S.save()
    if NET.join(ipaddr, tonumber(prt) or NET.PORT) then lobby_view() end
  end
  U.button(p, "ПОДКЛЮЧИТЬСЯ", 580, 282, 210, 60, function() click(); do_join() end)
  ip:connect("text_submitted", function(t) do_join(t) end)
  U.label(p, "Игры в локальной сети", 30, 372, 22, {font_color = U.DIM, w = 500, outline = false})
  U.button(p, "ОБНОВИТЬ", 580, 362, 210, 50, function() click(); NET.discover() end, {font_size = 20})
  net_ui.found = U.add(p, "Control", {position = Vector2(30, 420), size = Vector2(760, 280)})
  net_ui.status = U.label(p, "", 30, 720, 20, {w = 760, h = 80, font_color = U.DIM, autowrap = true, outline = false})
  local h = U.panel(ui, 2, -40, 140, 700, 820)
  U.label(h, "КАК ИГРАТЬ ПО СЕТИ", 30, 24, 26, {w = 640, outline = false})
  U.label(h, "Соединение напрямую между игроками (P2P, UDP), без серверов.\n\n" ..
             "• Одна сеть (Wi‑Fi / LAN): хост жмёт «Создать игру», остальные — «Обновить» и выбирают игру из списка.\n\n" ..
             "• Через интернет: проще всего поставить всем Radmin VPN, ZeroTier или Hamachi, зайти в одну сеть и подключаться по их адресу.\n\n" ..
             "• Без VPN: хост открывает на роутере UDP‑порт 47800 (проброс портов) и сообщает свой внешний IP.\n\n" ..
             "• Если Windows спросит про брандмауэр — разрешите доступ.\n\n" ..
             "До 8 игроков. Машина, покраска и тюнинг берутся из вашего гаража.",
           30, 76, 21, {w = 640, h = 700, autowrap = true, font_color = U.DIM, outline = false})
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
    local b = U.button(net_ui.found, "", 0, y, 760, 60, function() click(); if NET.join(g.ip, g.port) then lobby_view() end end, {color_normal = Color(1, 1, 1, 0.05)})
    U.label(b, g.name .. "  ·  " .. (t and t.name or "?") .. "  ·  игроков: " .. g.n, 20, 14, 22, {w = 560, outline = false})
    U.label(b, g.ip, 520, 16, 18, {w = 220, horizontal_alignment = 2, font_color = U.DIM, outline = false})
    y = y + 68
    if y > 220 then break end
  end
  if y == 0 then U.label(net_ui.found, "Пока ничего не найдено…", 0, 10, 20, {w = 760, font_color = Color(1, 1, 1, 0.35), outline = false}) end
  local log = ""; for i = 1, math.min(2, #NET.log) do log = log .. NET.log[i] .. "\n" end
  net_ui.status.text = log
end

-- ------------------------------------------------------------ настройки
function settings_screen()
  screen = "settings"
  header("НАСТРОЙКИ")
  local st = S.data.settings
  local p = U.panel(ui, 0, 50, 140, 960, 760)
  local y = 30
  local function row(name) U.label(p, name, 30, y + 10, 24, {w = 380, outline = false}); local yy = y; y = y + 76; return yy end
  local yy = row("Качество графики")
  local q = U.add(p, "OptionButton", {items = table.concat(Q_NAMES, "\n"), selected = st.quality, position = Vector2(420, yy), size = Vector2(500, 56), font_size = 22})
  q:connect("item_selected", function(i) st.quality = i; S.apply_settings(); S.save() end)
  yy = row("Масштаб рендера")
  local rs_l = U.label(p, string.format("%d%%", st.render_scale * 100), 820, yy + 10, 24, {w = 100, horizontal_alignment = 2, outline = false})
  local rs = U.add(p, "Slider", {min_value = 50, max_value = 150, step = 5, value = st.render_scale * 100, position = Vector2(420, yy + 14), size = Vector2(380, 30)})
  rs:connect("value_changed", function(v) st.render_scale = v / 100; rs_l.text = string.format("%d%%", v); S.apply_settings(); S.save() end)
  yy = row("Авто-разрешение (держит FPS)")
  local dr = U.add(p, "CheckBox", {button_pressed = st.dynamic_res ~= false, position = Vector2(420, yy + 6), size = Vector2(50, 50), text = ""})
  dr:connect("toggled", function(on) st.dynamic_res = on; S.apply_settings(); S.save() end)
  yy = row("Полный экран")
  local fs = U.add(p, "CheckBox", {button_pressed = st.fullscreen, position = Vector2(420, yy + 6), size = Vector2(50, 50), text = ""})
  fs:connect("toggled", function(on) st.fullscreen = on; S.apply_settings(); S.save() end)
  yy = row("Вертикальная синхронизация")
  local vs = U.add(p, "CheckBox", {button_pressed = st.vsync, position = Vector2(420, yy + 6), size = Vector2(50, 50), text = ""})
  vs:connect("toggled", function(on) st.vsync = on; S.apply_settings(); S.save() end)
  yy = row("Громкость звуков")
  local vol = U.add(p, "Slider", {min_value = -30, max_value = 6, step = 1, value = st.volume, position = Vector2(420, yy + 14), size = Vector2(500, 30)})
  vol:connect("value_changed", function(v) st.volume = v; S.save() end)
  yy = row("Громкость музыки")
  local mus = U.add(p, "Slider", {min_value = -40, max_value = 0, step = 1, value = st.music, position = Vector2(420, yy + 14), size = Vector2(500, 30)})
  mus:connect("value_changed", function(v) st.music = v; get_node("Music").volume_db = v; S.save() end)
  yy = row("Сетевой порт (UDP)")
  local port = U.add(p, "LineEdit", {text = tostring(st.port), position = Vector2(420, yy), size = Vector2(200, 56), font_size = 22})
  port:connect("text_changed", function(t) local n = tonumber(t); if n and n > 1024 and n < 65000 then st.port = math.floor(n); S.save() end end)
  local h = U.panel(ui, 2, -40, 140, 640, 760)
  U.label(h, "УПРАВЛЕНИЕ", 30, 24, 26, {w = 580, outline = false})
  local keys = {{"Газ", "W / стрелка вверх / RT"}, {"Тормоз, задний ход", "S / стрелка вниз / LT"}, {"Руль", "A, D / стрелки / стик"}, {"Ручник (дрифт)", "Пробел / A"},
                {"Нитро", "Shift / B"}, {"Камера (4 вида)", "C / Y"}, {"Смотреть назад", "Q / RB"}, {"Вернуться на трассу", "R / X"}, {"Пауза", "Esc / Start"}}
  for i, k in ipairs(keys) do
    U.label(h, k[1], 30, 70 + i * 52, 22, {w = 300, font_color = U.DIM, outline = false})
    U.label(h, k[2], 330, 70 + i * 52, 22, {w = 280, horizontal_alignment = 2, outline = false})
  end
  U.label(h, "Качество «Ультра + RT» и «Кино» используют трассировку лучей. На слабой видеокарте выберите «Высокое» или «Ультра» и масштаб 75%.",
          30, 610, 18, {w = 580, h = 120, autowrap = true, font_color = U.GOLD, outline = false})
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
