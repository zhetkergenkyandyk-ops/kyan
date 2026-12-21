-- Помощники интерфейса в аркадном стиле: наклонные плашки, градиенты, спортивный шрифт заголовков (Russo One) с курсивом.
-- Дизайн под 1920×1080 (движок масштабирует). Цвета спокойные: графитовые полупрозрачные панели, один тёплый акцент.
local U = {}
U.ACCENT = Color(1.0, 0.76, 0.1, 1)        -- жёлтый (главные действия, выбранное)
U.ACCENT_D = Color(0.78, 0.5, 0.02, 1)     -- он же темнее (низ градиента)
U.ACCENT2 = Color(0.16, 0.78, 1.0, 1)      -- голубой (вторичные отметки, полосы)
U.RED = Color(1.0, 0.33, 0.25, 1)
U.GREEN = Color(0.35, 0.9, 0.5, 1)
U.GOLD = Color(1.0, 0.8, 0.3, 1)
U.TEXT = Color(0.95, 0.96, 0.98, 1)
U.DARK = Color(0.08, 0.08, 0.1, 1)         -- текст на жёлтом
U.DIM = Color(0.66, 0.69, 0.76, 1)
U.PANEL = Color(0.06, 0.07, 0.09, 0.82)
U.PANEL2 = Color(0.06, 0.07, 0.09, 0.35)   -- низ градиента панелей
U.SK = 0.32                                 -- наклон: сдвиг на единицу высоты

function U.add(parent, typ, props)
  local n = Node.new(typ)
  if props then for k, v in pairs(props) do if k ~= "on" then n[k] = v end end end
  parent:add_child(n)
  if props and props.on then for sig, fn in pairs(props.on) do n:connect(sig, fn) end end
  return n
end
local function merge(p, props) if props then for k, v in pairs(props) do p[k] = v end end return p end

-- панель: наклонная (skew = true / число) или прямая со скруглением; градиент сверху вниз
function U.panel(parent, anchor, x, y, w, h, props)
  local sk = props and props.skew
  local p = {anchor = anchor, position = Vector2(x, y), size = Vector2(w, h), color = U.PANEL, color2 = U.PANEL2, gradient = 1,
             border_color = Color(1, 1, 1, 0.07), border_width = 1, corner_radius = 6}
  if props then for k, v in pairs(props) do p[k] = v end end
  if sk == true then p.skew = h * U.SK * 0.5 elseif type(sk) == "number" then p.skew = sk else p.skew = 0 end
  return U.add(parent, "Panel", p)
end
-- надпись; display = true — шрифт заголовков с наклоном букв
function U.label(parent, text, x, y, size, props)
  local p = {text = text, position = Vector2(x, y), size = Vector2(props and props.w or 600, props and props.h or size * 1.5), font_size = size, font_color = U.TEXT, outline = false}
  if props then for k, v in pairs(props) do if k ~= "w" and k ~= "h" and k ~= "display" then p[k] = v end end end
  if props and props.display then p.font = 1; p.italic = p.italic or 0.12 end
  return U.add(parent, "Label", p)
end
function U.title(parent, text, x, y, size, props) return U.label(parent, text, x, y, size, merge({display = true}, props)) end

-- кнопка: наклонная, спортивный шрифт; style = "primary" (жёлтая), "ghost" (тёмная), "danger"
function U.button(parent, text, x, y, w, h, fn, props)
  local style = props and props.style or "ghost"
  local p = {text = text, position = Vector2(x, y), size = Vector2(w, h), font_size = 26, corner_radius = 0, border_width = 0,
             skew = h * U.SK, shade = 0.25, font = 1, italic = 0.12, font_color = U.TEXT,
             color_normal = Color(0.1, 0.11, 0.14, 0.9), color_hover = Color(0.2, 0.21, 0.26, 0.95), color_pressed = Color(0.06, 0.06, 0.08, 1),
             border_color = Color(1, 1, 1, 0.12), border_hover = U.ACCENT}
  if style == "primary" then
    p.color_normal = U.ACCENT; p.color_hover = Color(1.0, 0.86, 0.35, 1); p.color_pressed = U.ACCENT_D; p.font_color = U.DARK; p.shade = 0.18
  elseif style == "danger" then
    p.color_normal = Color(0.75, 0.2, 0.16, 0.95); p.color_hover = Color(0.9, 0.3, 0.22, 1)
  elseif style == "flat" then
    p.skew = 0; p.corner_radius = 6; p.font = 0; p.italic = 0; p.shade = 0; p.border_width = 1
  end
  if props then for k, v in pairs(props) do if k ~= "style" then p[k] = v end end end
  if fn then p.on = {pressed = fn} end
  return U.add(parent, "Button", p)
end
function U.rect(parent, x, y, w, h, color, props)
  local p = {position = Vector2(x, y), size = Vector2(w, h), color = color}
  if props then for k, v in pairs(props) do p[k] = v end end
  return U.add(parent, "ColorRect", p)
end
-- наклонная полоса-шкала
function U.bar(parent, x, y, w, h, value, maxv, color, props)
  local p = {position = Vector2(x, y), size = Vector2(w, h), value = value, max_value = maxv or 100, fill_color = color or U.ACCENT2, show_percentage = false,
             back_color = Color(1, 1, 1, 0.08), corner_radius = 0, skew = h * 0.8}
  if props then for k, v in pairs(props) do p[k] = v end end
  return U.add(parent, "ProgressBar", p)
end
-- значок класса машины: наклонная плашка с буквой
U.CLASS_COL = {D = Color(0.55, 0.6, 0.66, 1), C = Color(0.3, 0.75, 0.45, 1), B = Color(0.2, 0.6, 1.0, 1), A = Color(0.75, 0.4, 1.0, 1), S = Color(1.0, 0.45, 0.15, 1)}
function U.badge(parent, cls, x, y, h, props)
  local c = U.CLASS_COL[cls] or U.ACCENT2
  local b = U.panel(parent, props and props.anchor or 0, x, y, h * 1.25, h, {skew = h * U.SK, color = c, color2 = Color(c.r * 0.6, c.g * 0.6, c.b * 0.6, 1), border_width = 0, corner_radius = 0})
  U.title(b, cls, 0, h * 0.08, h * 0.72, {w = h * 1.25, h = h, horizontal_alignment = 1, font_color = U.TEXT})
  return b
end
-- заголовок раздела: акцентная наклонная черта и подпись
function U.section(parent, text, x, y, w)
  U.rect(parent, x, y + 6, 6, 22, U.ACCENT, {skew = 6})
  return U.title(parent, text, x + 18, y, 24, {w = w or 500, font_color = U.DIM})
end
function U.clear(node) for _, c in ipairs(node:get_children()) do c:queue_free() end end
return U
