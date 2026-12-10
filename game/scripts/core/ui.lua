-- Интерфейс: HUD, подсказки, субтитры, метки над НПС, меню, мини-игры.
-- В движке есть только Label / ColorRect / ProgressBar / Button — весь UI собран из них.
local G = require("res://scripts/core/G.lua")
local U = require("res://scripts/core/util.lua")

local UI = {}

local ACCENT = Color(0.86, 0.12, 0.16, 1)
local WHITE = Color(1, 1, 1, 1)
local DIM = Color(1, 1, 1, 0.65)

local function label(parent, text, size, pos, sz, color, align, anchor)
  local l = Label.new()
  l.text = text or ""
  l.font_size = size or 20
  l.position = pos or Vector2(0, 0)
  l.size = sz or Vector2(600, 40)
  l.font_color = color or WHITE
  l.horizontal_alignment = align or 0
  if anchor then l.anchor = anchor end
  l.outline = true
  parent:add_child(l)
  return l
end
UI.label = label

local function rect(parent, pos, size, color, anchor)
  local r = ColorRect.new()
  r.position = pos
  r.size = size
  r.color = color
  if anchor then r.anchor = anchor end
  parent:add_child(r)
  return r
end
UI.rect = rect

local function layer(parent, anchor)
  local c = Control.new()
  c.anchor = anchor or 9
  parent:add_child(c)
  return c
end

function UI.init(root)
  UI.root = root
  UI.hud = layer(root, 9)
  UI.markers = layer(UI.hud, 0)
  UI.marker_pool = {}
  -- левый верх: задачи
  local tl = layer(UI.hud, 0)
  UI.mission = label(tl, "", 26, Vector2(36, 26), Vector2(900, 36), WHITE)
  UI.obj = label(tl, "", 19, Vector2(38, 64), Vector2(900, 300), DIM)
  -- правый верх: маскировка и статус
  local tr = layer(UI.hud, 2)
  UI.status_bg = rect(tr, Vector2(-420, 24), Vector2(390, 74), Color(0, 0, 0, 0.45), 2)
  UI.disguise = label(tr, "", 20, Vector2(-410, 28), Vector2(370, 30), WHITE, 2, 2)
  UI.status = label(tr, "", 22, Vector2(-410, 58), Vector2(370, 30), WHITE, 2, 2)
  UI.status_bar = rect(tr, Vector2(-420, 98), Vector2(390, 4), ACCENT, 2)
  -- левый низ: здоровье, оружие
  local bl = layer(UI.hud, 6)
  UI.hp = ProgressBar.new()
  UI.hp.anchor = 6
  UI.hp.position = Vector2(36, -56)
  UI.hp.size = Vector2(260, 10)
  UI.hp.fill_color = Color(0.85, 0.85, 0.85, 1)
  UI.hp.show_percentage = false
  UI.hp.value = 100
  bl:add_child(UI.hp)
  UI.weapon = label(bl, "", 22, Vector2(36, -100), Vector2(600, 34), WHITE, 0, 6)
  UI.items = label(bl, "", 17, Vector2(36, -130), Vector2(900, 30), DIM, 0, 6)
  -- низ по центру: подсказка взаимодействия и субтитры
  local bc = layer(UI.hud, 7)
  UI.prompt_bg = rect(bc, Vector2(0, -150), Vector2(560, 44), Color(0, 0, 0, 0.55), 7)
  UI.prompt = label(bc, "", 22, Vector2(0, -150), Vector2(560, 44), WHITE, 1, 7)
  UI.sub = label(bc, "", 23, Vector2(0, -230), Vector2(1500, 70), Color(1, 0.95, 0.85, 1), 1, 7)
  -- центр: прицел, крупные сообщения
  local cc = layer(UI.hud, 4)
  UI.cross = label(cc, "+", 30, Vector2(0, 0), Vector2(40, 40), WHITE, 1, 4)
  UI.big = label(cc, "", 46, Vector2(0, -180), Vector2(1400, 64), WHITE, 1, 4)
  UI.big2 = label(cc, "", 24, Vector2(0, -124), Vector2(1400, 40), DIM, 1, 4)
  -- лента уведомлений слева
  local lc = layer(UI.hud, 3)
  UI.feed = label(lc, "", 19, Vector2(36, -40), Vector2(700, 300), WHITE, 0, 3)
  UI.feed_items = {}
  -- миникарта (правый низ)
  UI.map = layer(UI.hud, 8)
  -- затемнение и оверлеи
  UI.overlay = layer(root, 9)
  UI.fade = rect(UI.overlay, Vector2(0, 0), Vector2(4000, 3000), Color(0, 0, 0, 0), 0)
  UI.fade_target = 0
  UI.mini = layer(root, 4)
  UI.mini.visible = false
  UI.menu = layer(root, 9)
  UI.prompt_text = ""
  UI.sub_t = 0
  UI.big_t = 0
  UI.hide_hud(true)
end

function UI.hide_hud(h)
  UI.hud.visible = not h
end

function UI.set_prompt(t)
  t = t or ""
  if t ~= UI.prompt_text then
    UI.prompt_text = t
    UI.prompt.text = t
    UI.prompt_bg.visible = t ~= ""
    UI.prompt_bg.size = Vector2(math.max(200, utf8.len(t) * 12 + 40), 44)
    UI.prompt.size = UI.prompt_bg.size
  end
end

-- субтитры: who — имя говорящего
function UI.say(who, text, dur, voice)
  if voice ~= false then
    local V = require("res://scripts/core/voice.lua")
    local code = voice or V.NAME[who or ""]
    if code then V.play(code, text, 1, "radio_" .. code) end
  end
  UI.sub.text = who and (who .. ":  " .. text) or text
  UI.sub_t = dur or math.max(2.5, utf8.len(text) * 0.06)
end

function UI.notify(text, color)
  table.insert(UI.feed_items, 1, { text = text, t = 6 })
  while #UI.feed_items > 6 do table.remove(UI.feed_items) end
end

function UI.banner(a, b, dur)
  UI.big.text = a or ""
  UI.big2.text = b or ""
  UI.big_t = dur or 3.5
end

function UI.set_objectives(title, list)
  UI.mission.text = title or ""
  local lines = {}
  for _, o in ipairs(list or {}) do
    if not o.hidden then
      local mark = o.done and "[x] " or (o.failed and "[-] " or "[ ] ")
      lines[#lines + 1] = mark .. o.text
    end
  end
  UI.obj.text = table.concat(lines, "\n")
end

-- метки над НПС (подозрение, цели в «чутье»)
function UI.begin_markers()
  UI.mk_used = 0
end

function UI.marker(screen, text, color, size)
  UI.mk_used = UI.mk_used + 1
  local l = UI.marker_pool[UI.mk_used]
  if not l then
    l = label(UI.markers, "", 22, Vector2(0, 0), Vector2(240, 32), WHITE, 1)
    UI.marker_pool[UI.mk_used] = l
  end
  l.visible = true
  l.text = text
  l.font_size = size or 22
  l.font_color = color or WHITE
  l.position = Vector2(screen.x - 120, screen.y - 16)
end

function UI.end_markers()
  for i = UI.mk_used + 1, #UI.marker_pool do UI.marker_pool[i].visible = false end
end

function UI.update(dt)
  if UI.sub_t > 0 then
    UI.sub_t = UI.sub_t - dt
    if UI.sub_t <= 0 then UI.sub.text = "" end
  end
  if UI.big_t > 0 then
    UI.big_t = UI.big_t - dt
    local a = U.clamp(UI.big_t, 0, 1)
    UI.big.font_color = Color(1, 1, 1, a)
    UI.big2.font_color = Color(1, 1, 1, a * 0.7)
    if UI.big_t <= 0 then UI.big.text = ""; UI.big2.text = "" end
  end
  local lines = {}
  for i = #UI.feed_items, 1, -1 do
    local it = UI.feed_items[i]
    it.t = it.t - dt
    if it.t <= 0 then table.remove(UI.feed_items, i) end
  end
  for i = #UI.feed_items, 1, -1 do lines[#lines + 1] = UI.feed_items[i].text end
  UI.feed.text = table.concat(lines, "\n")
  UI.feed.position = Vector2(36, -20 - 26 * #lines)
  local f = UI.fade.color.a
  if math.abs(f - UI.fade_target) > 0.001 then
    local nf = f + U.clamp(UI.fade_target - f, -dt * 1.6, dt * 1.6)
    UI.fade.color = Color(0, 0, 0, nf)
  end
end

function UI.set_status(disguise, status, color, bar)
  UI.disguise.text = "Облик: " .. (disguise or "—")
  UI.status.text = status or ""
  UI.status.font_color = color or WHITE
  UI.status_bar.color = color or ACCENT
  UI.status_bar.size = Vector2(390 * U.clamp(bar or 0, 0, 1), 4)
  UI.status_bar.position = Vector2(-420 + 390 * (1 - U.clamp(bar or 0, 0, 1)), 98)
end

-- миникарта из прямоугольников стен
function UI.build_map(solids, scale)
  for _, c in ipairs(UI.map:get_children()) do c:queue_free() end
  UI.map_scale = scale or 3
  UI.map_bg = rect(UI.map, Vector2(-290, -290), Vector2(260, 260), Color(0, 0, 0, 0.45), 8)
  UI.map_layer = layer(UI.map, 8)
  UI.map_solids = solids
  UI.map_rects = {}
  for i = 1, math.min(#solids, 220) do
    UI.map_rects[i] = rect(UI.map_layer, Vector2(0, 0), Vector2(1, 1), Color(0.85, 0.85, 0.85, 0.5), 8)
  end
  UI.map_dots = {}
end

function UI.update_map(center, yaw, dots)
  if not UI.map_rects then return end
  local sc = UI.map_scale
  local cx, cy = -160, -160
  for i, r in ipairs(UI.map_rects) do
    local s = UI.map_solids[i]
    if math.abs(s[5] - center.y) > 2.5 then
      r.visible = false
    else
      local x = cx + (s[1] - center.x) * sc
      local y = cy + (s[2] - center.z) * sc
      local w, h = s[3] * sc, s[4] * sc
      if math.abs(s[6]) > 0.7 and math.abs(s[6]) < 2.4 then w, h = h, w end
      local vis = math.abs(x + 160) < 125 + w / 2 and math.abs(y + 160) < 125 + h / 2
      r.visible = vis
      if vis then
        r.position = Vector2(x - w / 2, y - h / 2)
        r.size = Vector2(math.max(1, w), math.max(1, h))
      end
    end
  end
  for i, d in ipairs(dots) do
    local r = UI.map_dots[i]
    if not r then
      r = rect(UI.map_layer, Vector2(0, 0), Vector2(6, 6), WHITE, 8)
      UI.map_dots[i] = r
    end
    local x = cx + (d.pos.x - center.x) * sc
    local y = cy + (d.pos.z - center.z) * sc
    local vis = math.abs(x + 160) < 125 and math.abs(y + 160) < 125 and math.abs(d.pos.y - center.y) < 3
    r.visible = vis
    r.position = Vector2(x - 3, y - 3)
    r.color = d.color
    r.size = Vector2(d.size or 6, d.size or 6)
  end
  for i = #dots + 1, #UI.map_dots do UI.map_dots[i].visible = false end
end

-- ===================================================================== меню
function UI.clear_menu()
  for _, c in ipairs(UI.menu:get_children()) do c:queue_free() end
end

function UI.button(parent, text, pos, size, cb, anchor)
  local b = Button.new()
  b.text = text
  b.position = pos
  b.size = size or Vector2(420, 52)
  b.anchor = anchor or 0
  b.font_size = 22
  parent:add_child(b)
  b:connect("pressed", cb)
  return b
end

return UI
