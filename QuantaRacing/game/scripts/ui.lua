-- Помощники интерфейса: создание элементов с единым стилем (дизайн под 1920×1080, движок масштабирует)
local U = {}
U.ACCENT = Color(0.12, 0.62, 1.0, 1)
U.ACCENT2 = Color(1.0, 0.36, 0.12, 1)
U.GOLD = Color(1.0, 0.78, 0.2, 1)
U.TEXT = Color(0.93, 0.95, 0.98, 1)
U.DIM = Color(0.62, 0.66, 0.74, 1)
U.PANEL = Color(0.035, 0.045, 0.065, 0.86)

function U.add(parent, typ, props)
  local n = Node.new(typ)
  if props then for k, v in pairs(props) do if k ~= "on" then n[k] = v end end end
  parent:add_child(n)
  if props and props.on then for sig, fn in pairs(props.on) do n:connect(sig, fn) end end
  return n
end
function U.panel(parent, anchor, x, y, w, h, props)
  local p = {anchor = anchor, position = Vector2(x, y), size = Vector2(w, h), color = U.PANEL, border_color = Color(1, 1, 1, 0.08), border_width = 1, corner_radius = 14}
  if props then for k, v in pairs(props) do p[k] = v end end
  return U.add(parent, "Panel", p)
end
function U.label(parent, text, x, y, size, props)
  local p = {text = text, position = Vector2(x, y), size = Vector2(props and props.w or 600, props and props.h or size * 1.5), font_size = size, font_color = U.TEXT, outline = false}
  if props then for k, v in pairs(props) do if k ~= "w" and k ~= "h" then p[k] = v end end end
  return U.add(parent, "Label", p)
end
function U.button(parent, text, x, y, w, h, fn, props)
  local p = {text = text, position = Vector2(x, y), size = Vector2(w, h), font_size = 24, corner_radius = 10, border_width = 2,
             color_normal = Color(0.07, 0.09, 0.13, 0.92), color_hover = Color(0.1, 0.3, 0.55, 0.95), color_pressed = Color(0.05, 0.2, 0.4, 1),
             border_color = Color(1, 1, 1, 0.1), border_hover = U.ACCENT, font_color = U.TEXT}
  if props then for k, v in pairs(props) do p[k] = v end end
  if fn then p.on = {pressed = fn} end
  return U.add(parent, "Button", p)
end
function U.rect(parent, x, y, w, h, color, props)
  local p = {position = Vector2(x, y), size = Vector2(w, h), color = color}
  if props then for k, v in pairs(props) do p[k] = v end end
  return U.add(parent, "ColorRect", p)
end
function U.bar(parent, x, y, w, h, value, maxv, color, props)
  local p = {position = Vector2(x, y), size = Vector2(w, h), value = value, max_value = maxv or 100, fill_color = color or U.ACCENT, show_percentage = false,
             back_color = Color(1, 1, 1, 0.08), corner_radius = h / 2}
  if props then for k, v in pairs(props) do p[k] = v end end
  return U.add(parent, "ProgressBar", p)
end
function U.clear(node) for _, c in ipairs(node:get_children()) do c:queue_free() end end
return U
