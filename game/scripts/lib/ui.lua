-- Интерфейс: HUD, подсказки, сообщения, экраны (брифинг, пауза, журнал, итоги, провал).
-- Все размеры — в «дизайн-пикселях» окна 1600×900, движок сам масштабирует под экран.
local U = require("scripts/lib/util")
local UI = {}

local root, hud
local W = {}             -- элементы по имени
local feed = {}          -- лента сообщений {node, t}
local overlay = nil
local FONT = Color(0.93, 0.93, 0.95)
local GOLD = Color(1.0, 0.78, 0.36)
local DIM = Color(0.62, 0.66, 0.74)

local function mk(parent, typ, name, props)
  local n = Node.new(typ, name)
  for k, v in pairs(props or {}) do n[k] = v end
  parent:add_child(n)
  return n
end
UI.mk = mk

local function label(parent, name, text, x, y, w, h, size, anchor, color, align)
  return mk(parent, "Label", name, {text = text, position = Vector2(x, y), size = Vector2(w, h), font_size = size or 20,
    anchor = anchor or 0, font_color = color or FONT, horizontal_alignment = align or 0, outline = true, outline_size = 0.08})
end
UI.label = label

local function panel(parent, name, x, y, w, h, anchor, color, border)
  return mk(parent, "Panel", name, {position = Vector2(x, y), size = Vector2(w, h), anchor = anchor or 0,
    color = color or Color(0.04, 0.05, 0.07, 0.72), border_color = border or Color(1, 0.78, 0.36, 0.35), border_width = 1, corner_radius = 6})
end
UI.panel = panel

local function bar(parent, name, x, y, w, h, anchor, fill)
  return mk(parent, "ProgressBar", name, {position = Vector2(x, y), size = Vector2(w, h), anchor = anchor or 0, value = 0, min_value = 0, max_value = 100,
    fill_color = fill or GOLD, back_color = Color(0.08, 0.09, 0.12, 0.8), show_percentage = false, corner_radius = 3})
end

function UI.set_root(parent) root = parent overlay = nil end

function UI.init(parent)
  root = parent
  hud = mk(root, "Control", "HUD", {anchor = 9})
  feed = {} overlay = nil
  -- цели (слева сверху)
  W.obj_panel = panel(hud, "Цели", 20, 20, 470, 150, 0)
  W.obj_title = label(W.obj_panel, "Заголовок", "ЦЕЛИ", 16, 10, 400, 24, 18, 0, GOLD)
  W.obj_text = label(W.obj_panel, "Текст", "", 16, 38, 440, 110, 18, 0, FONT)
  W.obj_text.autowrap = true
  -- тревога (сверху по центру)
  W.alert = label(hud, "Тревога", "СПОКОЙНО", 0, 18, 420, 30, 24, 1, Color(0.6, 0.9, 0.7), 1)
  W.sus = bar(hud, "Подозрение", 0, 52, 300, 8, 1, Color(1, 0.8, 0.2))
  W.sus_text = label(hud, "ПодозрениеТекст", "", 0, 62, 500, 24, 16, 1, DIM, 1)
  -- время (справа сверху)
  W.time = label(hud, "Время", "00:00", -24, 20, 200, 30, 24, 2, FONT, 2)
  W.hint_keys = label(hud, "Клавиши", "J — журнал   Tab — чутьё   Esc — пауза", -24, 54, 520, 22, 15, 2, DIM, 2)
  -- образ и зона (слева снизу)
  W.info_panel = panel(hud, "Образ", 20, -20, 470, 116, 6)
  W.disguise = label(W.info_panel, "ОбразТекст", "", 16, 10, 440, 26, 20, 0, FONT)
  W.zone = label(W.info_panel, "Зона", "", 16, 40, 440, 24, 18, 0, FONT)
  W.items = label(W.info_panel, "Предметы", "", 16, 68, 440, 44, 15, 0, DIM)
  W.items.autowrap = true
  -- гаджеты (справа снизу)
  W.gad_panel = panel(hud, "Гаджеты", -20, -20, 430, 92, 8)
  W.gadgets = label(W.gad_panel, "ГаджетыТекст", "", 16, 10, 400, 48, 17, 0, FONT)
  W.stamina = bar(W.gad_panel, "Выносливость", 16, 68, 398, 8, 0, Color(0.45, 0.85, 1.0))
  -- прицел, подсказка, удержание
  W.cross = label(hud, "Прицел", "+", 0, 0, 40, 40, 26, 4, Color(1, 1, 1, 0.85), 1)
  W.cross.vertical_alignment = 1
  W.prompt = label(hud, "Подсказка", "", 0, 150, 900, 30, 22, 4, FONT, 1)
  W.hold = bar(hud, "Удержание", 0, 186, 260, 8, 4, GOLD)
  W.hold.visible = false
  W.crowd = label(hud, "Толпа", "", 0, -130, 600, 26, 18, 7, Color(0.6, 0.85, 1.0), 1)
  -- борьба
  W.struggle = label(hud, "Борьба", "", 0, -60, 900, 40, 30, 4, Color(1, 0.4, 0.35), 1)
  W.struggle_bar = bar(hud, "БорьбаПолоса", 0, -14, 420, 14, 4, Color(1, 0.4, 0.35))
  W.struggle.visible = false W.struggle_bar.visible = false
  -- большая надпись по центру (события)
  W.banner = label(hud, "Баннер", "", 0, -200, 1200, 50, 34, 4, GOLD, 1)
  W.banner_t = 0
end

function UI.set_hud_visible(v) if hud then hud.visible = v end end

function UI.objectives(text, title)
  W.obj_text.text = text
  if title then W.obj_title.text = title end
  local lines = 1 for _ in string.gmatch(text, "\n") do lines = lines + 1 end
  W.obj_panel.size = Vector2(470, 52 + lines * 22)
  W.obj_text.size = Vector2(440, lines * 22 + 4)
end

function UI.msg(text, color)
  local y = 230 + #feed * 30
  local n = label(hud, "Сообщение", text, 20, y, 900, 26, 18, 0, color or FONT)
  table.insert(feed, {node = n, t = 5.5})
  if #feed > 6 then feed[1].node:queue_free() table.remove(feed, 1) end
end

function UI.banner(text, color, t)
  W.banner.text = text W.banner.font_color = color or GOLD W.banner_t = t or 3
end

function UI.prompt(text, hold)
  W.prompt.text = text or ""
  if hold and hold >= 0 then W.hold.visible = true W.hold.value = hold * 100 else W.hold.visible = false end
end

function UI.struggle(on, text, v)
  W.struggle.visible = on W.struggle_bar.visible = on
  if on then W.struggle.text = text W.struggle_bar.value = v * 100 end
end

local alert_names = {[0] = "СПОКОЙНО", [1] = "БДИТЕЛЬНОСТЬ", [2] = "ТРЕВОГА"}
local alert_cols = {[0] = Color(0.55, 0.9, 0.65), [1] = Color(1.0, 0.8, 0.3), [2] = Color(1.0, 0.3, 0.25)}

-- s: таблица состояния от игры
function UI.update(dt, s)
  if not hud then return end
  W.alert.text = alert_names[s.alert] .. (s.alert == 2 and ("  " .. math.ceil(s.alert_t) .. " с") or "")
  W.alert.font_color = alert_cols[s.alert]
  W.sus.value = s.sus * 100
  W.sus.fill_color = s.sus >= 0.99 and Color(1, 0.3, 0.25) or s.sus > 0.3 and Color(1, 0.75, 0.2) or Color(0.9, 0.9, 0.9)
  W.sus_text.text = s.sus_text or ""
  W.time.text = U.fmt_time(s.time)
  W.disguise.text = "Образ: " .. s.disguise
  W.zone.text = "Зона: " .. s.zone .. (s.allowed and "  — доступ есть" or "  — НЕТ ДОСТУПА")
  W.zone.font_color = s.allowed and Color(0.6, 0.9, 0.7) or Color(1, 0.45, 0.35)
  W.items.text = s.items
  W.gadgets.text = s.gadgets
  W.stamina.value = s.stamina * 100
  W.cross.visible = s.aiming
  W.crowd.text = s.crowd and "В толпе — вас сложнее заметить" or (s.smoke and "Скрыт в дыму" or "")
  for i = #feed, 1, -1 do
    local f = feed[i] f.t = f.t - dt
    if f.t < 1 then f.node.modulate = Color(1, 1, 1, math.max(f.t, 0)) end
    if f.t <= 0 then f.node:queue_free() table.remove(feed, i) end
  end
  for i, f in ipairs(feed) do f.node.position = Vector2(20, 230 + (i - 1) * 30) end
  if W.banner_t > 0 then
    W.banner_t = W.banner_t - dt
    W.banner.modulate = Color(1, 1, 1, U.clamp(W.banner_t, 0, 1))
  else W.banner.text = "" end
end

-- ---------------- полноэкранные окна ----------------
function UI.close_overlay() if overlay then overlay:queue_free() overlay = nil end end
function UI.has_overlay() return overlay ~= nil end

-- buttons: {{text, fn}, ...}
function UI.overlay(title, body, buttons, opts)
  UI.close_overlay()
  opts = opts or {}
  overlay = mk(root, "Control", "Окно", {anchor = 9})
  mk(overlay, "ColorRect", "Фон", {anchor = 9, color = opts.bg or Color(0.01, 0.012, 0.02, 0.86)})
  local w, h = opts.w or 1000, opts.h or 640
  local p = panel(overlay, "Панель", 0, 0, w, h, 4, Color(0.035, 0.04, 0.055, 0.96), Color(1, 0.78, 0.36, 0.6))
  label(p, "Заголовок", title, 0, 26, w - 60, 50, opts.title_size or 40, 1, opts.title_color or GOLD, 1)
  mk(p, "ColorRect", "Линия", {position = Vector2(0, 86), size = Vector2(w - 120, 2), anchor = 1, color = Color(1, 0.78, 0.36, 0.4)})
  local b = label(p, "Текст", body, 50, 104, w - 100, h - 200, opts.body_size or 20, 0, FONT, opts.align or 0)
  b.autowrap = true b.line_spacing = 1.25
  local n = #(buttons or {})
  for i, bt in ipairs(buttons or {}) do
    local bw = math.min(300, (w - 80) / n - 20)
    local x = (i - (n + 1) / 2) * (bw + 20)
    local btn = mk(p, "Button", "Кнопка" .. i, {text = bt[1], position = Vector2(x, -28), size = Vector2(bw, 52), anchor = 7, font_size = 22,
      color_normal = Color(0.1, 0.11, 0.15, 1), color_hover = Color(0.32, 0.24, 0.1, 1), color_pressed = Color(0.5, 0.36, 0.12, 1),
      border_color = Color(1, 0.78, 0.36, 0.7), border_width = 1.5, corner_radius = 6, font_color = Color(1, 0.92, 0.8)})
    btn:connect("pressed", bt[2])
  end
  return overlay
end

return UI
