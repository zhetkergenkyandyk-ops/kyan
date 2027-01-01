-- Кирпичики интерфейса: кора, мох, перья. Расчётный размер экрана 1920×1080, движок сам масштабирует.
local F = require("res://scripts/fx.lua")
local U = {}
local V2, C = Vector2, Color
U.W, U.H = 1920, 1080
U.col = {text = C(.95, .94, .86), dim = C(.72, .74, .62), faint = C(.52, .56, .44), gold = C(1, .80, .36), green = C(.55, .86, .38), red = C(1, .38, .28), blue = C(.45, .78, 1), dark = C(.03, .05, .035, .72), line = C(.55, .62, .36, .5), none = C(0, 0, 0, 0)}
local K = U.col

local function mk(t, parent, p) local n = Node.new(t, t); for k, v in pairs(p) do n[k] = v end; parent:add_child(n); return n end
U.mk = mk
local function pos(p, x, y, w, h, a) p.position = V2(x, y); p.size = V2(w, h); p.anchor = a or 0; return p end

function U.box(parent, x, y, w, h, a) return mk("Control", parent, pos({}, x, y, w, h, a)) end
function U.full(parent) return mk("Control", parent, {anchor = 9}) end
function U.rect(parent, x, y, w, h, col, a) return mk("ColorRect", parent, pos({color = col}, x, y, w, h, a)) end
function U.panel(parent, x, y, w, h, col, r, bcol, bw, a) return mk("Panel", parent, pos({color = col or K.dark, corner_radius = r or 10, border_color = bcol or K.none, border_width = bw or 0}, x, y, w, h, a)) end
function U.nine(parent, tex, x, y, w, h, a, col) return mk("NinePatchRect", parent, pos({texture = "res://ui/" .. tex .. ".png", patch_margin = tex == "slot" and 16 or 26, color = col or C(1, 1, 1, 1)}, x, y, w, h, a)) end
function U.img(parent, tex, x, y, w, h, a, mod, mode) return mk("TextureRect", parent, pos({texture = "res://ui/" .. tex, stretch_mode = mode or 1, modulate = mod or C(1, 1, 1, 1)}, x, y, w, h, a)) end
-- выравнивание al: 0 слева, 1 центр, 2 справа
function U.label(parent, text, x, y, w, h, size, col, al, a, o)
  size = size or 22; if U.touch and size < 21 then size = math.min(21, math.floor(size * 1.22 + .5)) end      -- на телефоне мелкий текст крупнее
  local p = pos({text = text, font_size = size, font_color = col or K.text, horizontal_alignment = al or 0, vertical_alignment = 1, outline = true, outline_size = .045, outline_color = C(.02, .04, .02, .75)}, x, y, w, h, a)
  if o then for k, v in pairs(o) do p[k] = v end end
  return mk("Label", parent, p)
end
function U.text(parent, text, x, y, w, h, size, col, a) return U.label(parent, text, x, y, w, h, size, col, 0, a, {vertical_alignment = 0, autowrap = true, line_spacing = 1.22}) end
function U.bar(parent, x, y, w, h, col, a, back) return mk("ProgressBar", parent, pos({min_value = 0, max_value = 100, value = 100, show_percentage = false, fill_color = col, back_color = back or C(.03, .05, .03, .7), corner_radius = math.min(h / 2, 6)}, x, y, w, h, a)) end

-- кнопка: дощечка под прозрачной кнопкой; st: wood, leaf (главная), flat, tab
function U.btn(parent, text, x, y, w, h, fn, st, a, size)
  st = st or "wood"; local b = {st = st}
  b.c = U.box(parent, x, y, w, h, a)
  local base, hov
  if st == "wood" then b.bg = U.nine(b.c, "wood", 0, 0, w, h); base, hov = C(.66, .66, .64, .96), C(1, 1, 1)
  elseif st == "leaf" then b.bg = U.nine(b.c, "panel_green", 0, 0, w, h); base, hov = C(.80, .84, .78), C(1, 1, 1)
  elseif st == "flat" then b.bg = U.nine(b.c, "slot", 0, 0, w, h); base, hov = C(.8, .8, .8, .85), C(1, 1, 1)
  else b.bg = U.rect(b.c, 8, h - 4, w - 16, 4, C(1, .8, .36, 0)); base, hov = C(1, .8, .36, 0), C(1, .85, .5, .55) end
  b.base, b.hov = base, hov; b.bg.color = base
  b.b = mk("Button", b.c, pos({text = text, font_size = size or 24, font_color = st == "tab" and K.dim or K.text, color_normal = K.none, color_hover = K.none, color_pressed = C(0, 0, 0, .25), border_color = K.none, border_hover = K.none, border_width = 0, corner_radius = 10, horizontal_alignment = 1}, 0, 0, w, h))
  b.b:connect("mouse_entered", function() if b.off then return end; if not b.on then b.bg.color = hov end; F.ui("hover", .35) end)
  b.b:connect("mouse_exited", function() if not b.on then b.bg.color = b.base end end)
  b.b:connect("pressed", function() if b.off then F.ui("error", .4); return end; F.ui("click", .55); fn(b) end)
  function b.select(on) b.on = on; if st == "wood" then b.bg.texture = on and "res://ui/panel_green.png" or "res://ui/wood.png" end; b.bg.color = on and (st == "tab" and C(1, .8, .36, 1) or C(1, 1, 1)) or b.base; b.b.font_color = on and C(1, .92, .7) or (st == "tab" and K.dim or K.text) end
  function b.disable(off) b.off = off; b.c.modulate = off and C(.6, .6, .6, .7) or C(1, 1, 1, 1) end
  function b.text(t) if b.t ~= t then b.t = t; b.b.text = t end end
  return b
end
-- невидимая кнопка поверх картинки
function U.hot(parent, x, y, w, h, fn, enter, exit)
  local n = mk("Button", parent, pos({text = "", color_normal = K.none, color_hover = C(1, 1, .8, .07), color_pressed = C(0, 0, 0, .2), border_color = K.none, border_hover = C(1, .85, .45, .9), border_width = 2, corner_radius = 10}, x, y, w, h))
  n:connect("pressed", function() F.ui("click", .5); fn() end)
  if enter then n:connect("mouse_entered", function() F.ui("hover", .3); enter() end) end
  if exit then n:connect("mouse_exited", exit) end
  return n
end
-- менять свойство только при новом значении: лишние записи в движок стоят времени
function U.set(n, k, v, tag) local c = U.cache[n]; if not c then c = {}; U.cache[n] = c end; tag = tag or v; if c[k] ~= tag then c[k] = tag; n[k] = v end end
U.cache = setmetatable({}, {__mode = "k"})
function U.time(t) t = math.max(0, math.floor(t)); return string.format("%d:%02d", t // 60, t % 60) end
return U
