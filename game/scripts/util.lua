-- общие помощники: интерфейс, отложенные действия, векторы
local U = {}

U.TL, U.TC, U.TR, U.CL, U.C, U.CR, U.BL, U.BC, U.BR, U.FULL = 0, 1, 2, 3, 4, 5, 6, 7, 8, 9

local function control(kind, parent, o)
  local n = Node.new(kind)
  n.anchor = o.anchor or 0
  n.position = Vector2(o.x or 0, o.y or 0)
  n.size = Vector2(o.w or 100, o.h or 30)
  if o.modulate then n.modulate = o.modulate end
  parent:add_child(n)
  return n
end

function U.group(parent, o)
  o = o or {}
  o.anchor = o.anchor or 9
  return control("Control", parent, o)
end

function U.label(parent, text, o)
  local n = control("Label", parent, o)
  n.text = text
  n.font_size = o.font or 18
  if o.color then n.font_color = o.color end
  n.horizontal_alignment = o.align or 0
  n.vertical_alignment = o.valign or 0
  n.autowrap = o.wrap or false
  if o.outline == false then n.outline = false end
  return n
end

function U.rect(parent, o)
  local n = control("ColorRect", parent, o)
  n.color = o.color or Color(0, 0, 0, 0.6)
  return n
end

function U.image(parent, tex, o)
  local n = control("TextureRect", parent, o)
  n.texture = tex
  n.stretch_mode = o.stretch or 1
  return n
end

function U.button(parent, text, o, fn)
  local n = control("Button", parent, o)
  n.text = text
  n.font_size = o.font or 20
  n.corner_radius = o.radius or 3
  n.color_normal = o.bg or Color(0.09, 0.08, 0.09, 0.92)
  n.color_hover = o.hover or Color(0.42, 0.06, 0.06, 0.96)
  n.color_pressed = Color(0.6, 0.1, 0.08, 1)
  n.font_color = o.color or Color(0.92, 0.88, 0.8, 1)
  n.border_color = o.border or Color(0.45, 0.35, 0.28, 0.8)
  if o.align then n.horizontal_alignment = o.align end
  if fn then n:connect("pressed", fn) end
  return n
end

-- ряд из пяти звёзд (в шрифте движка значка ★ нет)
function U.stars(parent, n, o)
  local s = o.size or 24
  local g = U.group(parent, { anchor = o.anchor or 0, x = o.x or 0, y = o.y or 0, w = s * 5, h = s })
  local list = {}
  for i = 1, 5 do
    list[i] = U.image(g, "res://assets/fx/" .. (i <= n and "star_on" or "star_off") .. ".png", { x = (i - 1) * s, y = 0, w = s, h = s, stretch = 0 })
  end
  local function set(k)
    for i = 1, 5 do list[i].texture = "res://assets/fx/" .. (i <= k and "star_on" or "star_off") .. ".png" end
  end
  return g, set
end

function U.clear(node)
  for _, c in ipairs(node:get_children()) do
    node:remove_child(c)
    c:queue_free()
  end
end

-- отложенные действия (сбрасываются при смене экрана)
local queue = {}
function U.after(sec, fn) queue[#queue + 1] = { t = sec, fn = fn } end
function U.reset_timers() queue = {} end
function U.tick(dt)
  local due = {}
  local i = 1
  while i <= #queue do
    local q = queue[i]
    q.t = q.t - dt
    if q.t <= 0 then
      due[#due + 1] = q.fn
      table.remove(queue, i)
    else
      i = i + 1
    end
  end
  for _, fn in ipairs(due) do fn() end
end

function U.flat(v) return Vector3(v.x, 0, v.z) end
function U.fdist(a, b)
  local dx, dz = a.x - b.x, a.z - b.z
  return math.sqrt(dx * dx + dz * dz)
end
function U.fdir(a, b)
  local d = Vector3(b.x - a.x, 0, b.z - a.z)
  local l = d:length()
  if l < 0.001 then return Vector3(0, 0, -1), 0 end
  return d / l, l
end
function U.yaw_to(dir) return math.atan(-dir.x, -dir.z) end
function U.forward(yaw) return Vector3(-math.sin(yaw), 0, -math.cos(yaw)) end
function U.pick(list) return list[math.random(#list)] end
function U.clamp(x, a, b) if x < a then return a elseif x > b then return b end return x end

function U.money(v) return tostring(math.floor(v + 0.5)) .. " тг" end

return U
