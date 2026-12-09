-- Строитель уровней: комнаты, стены с проёмами, лестницы, свет, реквизит Poly Haven.
local M = require("res://scripts/core/mat.lua")
local G = require("res://scripts/core/G.lua")

local B = {}
B.parent = nil       -- текущий родитель для новых узлов
B.solids = {}        -- для миникарты: прямоугольники стен

function B.begin(world)
  B.parent = world
  B.solids = {}
  B.floors = {}
  B.lights = 0
end

local function attach(n, parent)
  (parent or B.parent):add_child(n)
  return n
end

-- коробка: o = {pos, size, mat, col (true), rot, tint, name, parent, group, shadow}
function B.box(o)
  local size = o.size
  local n
  if o.col == false then
    n = MeshInstance3D.new()
    n.size = size
    M.apply(n, o.mat or "plaster", o.tint)
    if o.shadow == false then n.cast_shadow = false end
  else
    n = StaticBody3D.new()
    local m = MeshInstance3D.new()
    m.size = size
    M.apply(m, o.mat or "plaster", o.tint)
    if o.shadow == false then m.cast_shadow = false end
    n:add_child(m)
    local s = CollisionShape3D.new()
    s.size = size
    n:add_child(s)
    if o.group then n:add_to_group(o.group) end
  end
  n.name = o.name or "Блок"
  n.position = o.pos
  if o.rot then n.rotation = o.rot end
  attach(n, o.parent)
  if o.map ~= false and o.col ~= false and size.y > 1.0 then
    B.solids[#B.solids + 1] = { o.pos.x, o.pos.z, size.x, size.z, o.pos.y, o.rot and o.rot.y or 0 }
  end
  return n
end

-- невидимый коллайдер
function B.collider(pos, size, parent)
  local n = StaticBody3D.new()
  local s = CollisionShape3D.new()
  s.size = size
  n:add_child(s)
  n.position = pos
  attach(n, parent)
  return n
end

-- цилиндр (колонны)
function B.cylinder(o)
  local n = StaticBody3D.new()
  local m = MeshInstance3D.new()
  m.mesh = 4
  m.height = o.h
  m.top_radius = o.r_top or o.r
  m.bottom_radius = o.r
  m.radial_segments = o.seg or 32
  M.apply(m, o.mat or "marble", o.tint)
  n:add_child(m)
  if o.col ~= false then
    local s = CollisionShape3D.new()
    s.shape = 3
    s.radius = o.r
    s.height = o.h
    n:add_child(s)
  end
  n.position = o.pos
  attach(n, o.parent)
  return n
end

-- стена вдоль оси X или Z c проёмами.
-- axis "x": от x1 до x2 на z=c; axis "z": от z1 до z2 на x=c
-- holes: { {at=центр, w=ширина, h=высота, sill=низ проёма} }
function B.wall(axis, c, a1, a2, y0, h, thick, mat, holes, tint)
  holes = holes or {}
  table.sort(holes, function(p, q) return p.at < q.at end)
  local function piece(s1, s2, yb, yt)
    if s2 - s1 < 0.01 or yt - yb < 0.01 then return end
    local mid = (s1 + s2) / 2
    local len = s2 - s1
    local pos, size
    if axis == "x" then
      pos = Vector3(mid, (yb + yt) / 2, c)
      size = Vector3(len, yt - yb, thick)
    else
      pos = Vector3(c, (yb + yt) / 2, mid)
      size = Vector3(thick, yt - yb, len)
    end
    B.box { pos = pos, size = size, mat = mat, tint = tint, name = "Стена", map = (yt - yb > 1.5) }
  end
  local cur = a1
  for _, hl in ipairs(holes) do
    local h1, h2 = hl.at - hl.w / 2, hl.at + hl.w / 2
    piece(cur, h1, y0, y0 + h)
    local sill = hl.sill or 0
    piece(h1, h2, y0 + (hl.h or 2.3) + sill, y0 + h)    -- над проёмом
    if sill > 0 then piece(h1, h2, y0, y0 + sill) end    -- под окном
    if hl.glass then
      local gp = (axis == "x") and Vector3(hl.at, y0 + sill + hl.h / 2, c) or Vector3(c, y0 + sill + hl.h / 2, hl.at)
      local gs = (axis == "x") and Vector3(hl.w, hl.h, 0.02) or Vector3(0.02, hl.h, hl.w)
      B.box { pos = gp, size = gs, mat = "glass", name = "Стекло", map = false, shadow = false }
    end
    cur = h2
  end
  piece(cur, a2, y0, y0 + h)
end

-- комната: x,z — угол; w,d — размер; h — высота; y — уровень пола
-- doors = { n={...}, s={...}, e={...}, w={...} } списки проёмов (at — от левого/нижнего края)
function B.room(o)
  local x, z, w, d = o.x, o.z, o.w, o.d
  local y = o.y or 0
  local h = o.h or 3.2
  local t = o.thick or 0.2
  if o.floor ~= false then
    B.box { pos = Vector3(x + w / 2, y - 0.1, z + d / 2), size = Vector3(w, 0.2, d), mat = o.floor or "parquet",
      name = "Пол", map = false }
    B.floors[#B.floors + 1] = { x, z, w, d, y, o.name }
  end
  if o.ceil ~= false then
    B.box { pos = Vector3(x + w / 2, y + h + 0.1, z + d / 2), size = Vector3(w, 0.2, d), mat = o.ceil or "stucco",
      name = "Потолок", map = false, shadow = o.ceil_shadow }
  end
  local doors = o.doors or {}
  local function shift(list, base)
    local r = {}
    for _, p in ipairs(list or {}) do
      local q = {}
      for k, v in pairs(p) do q[k] = v end
      q.at = base + p.at
      r[#r + 1] = q
    end
    return r
  end
  local wm = o.wall or "plaster"
  if not (o.skip and o.skip.n) then B.wall("x", z, x - t / 2, x + w + t / 2, y, h, t, wm, shift(doors.n, x), o.tint) end
  if not (o.skip and o.skip.s) then B.wall("x", z + d, x - t / 2, x + w + t / 2, y, h, t, wm, shift(doors.s, x), o.tint) end
  if not (o.skip and o.skip.w) then B.wall("z", x, z + t / 2, z + d - t / 2, y, h, t, wm, shift(doors.w, z), o.tint) end
  if not (o.skip and o.skip.e) then B.wall("z", x + w, z + t / 2, z + d - t / 2, y, h, t, wm, shift(doors.e, z), o.tint) end
  -- плинтус и карниз для «дорогих» интерьеров
  if o.trim then
    local tm = o.trim
    for _, side in ipairs({ "n", "s" }) do
      if not (o.skip and o.skip[side]) then
        local zz = side == "n" and z + t / 2 + 0.02 or z + d - t / 2 - 0.02
        B.box { pos = Vector3(x + w / 2, y + h - 0.12, zz), size = Vector3(w - t, 0.24, 0.08), mat = tm, col = false }
      end
    end
    for _, side in ipairs({ "w", "e" }) do
      if not (o.skip and o.skip[side]) then
        local xx = side == "w" and x + t / 2 + 0.02 or x + w - t / 2 - 0.02
        B.box { pos = Vector3(xx, y + h - 0.12, z + d / 2), size = Vector3(0.08, 0.24, d - t), mat = tm, col = false }
      end
    end
  end
end

-- прямая лестница: из точки p (низ, центр первой ступени) по направлению dir ("+x","-x","+z","-z")
function B.stairs(p, dir, rise, run, width, mat, steps)
  steps = steps or math.floor(rise / 0.18 + 0.5)
  local sh = rise / steps
  local sd = run / steps
  for i = 0, steps - 1 do
    local off = sd * (i + 0.5)
    local cx, cz = p.x, p.z
    local size
    if dir == "+x" then cx = p.x + off; size = Vector3(sd, sh * (i + 1), width)
    elseif dir == "-x" then cx = p.x - off; size = Vector3(sd, sh * (i + 1), width)
    elseif dir == "+z" then cz = p.z + off; size = Vector3(width, sh * (i + 1), sd)
    else cz = p.z - off; size = Vector3(width, sh * (i + 1), sd) end
    B.box { pos = Vector3(cx, p.y + sh * (i + 1) / 2, cz), size = size, mat = mat or "marble", name = "Ступень", map = false }
  end
end

-- источник света
function B.omni(pos, color, energy, range)
  local l = OmniLight3D.new()
  l.position = pos
  l.light_color = color or Color(1, 0.85, 0.65)
  l.light_energy = energy or 1.5
  l.omni_range = range or 8
  attach(l)
  B.lights = B.lights + 1
  return l
end

function B.spot(pos, rot, color, energy, range, angle)
  local l = SpotLight3D.new()
  l.position = pos
  l.rotation = rot
  l.light_color = color or Color(1, 1, 1)
  l.light_energy = energy or 3
  l.spot_range = range or 12
  l.spot_angle = angle or 30
  attach(l)
  return l
end

-- светильник-плафон с точечным светом
function B.ceiling_lamp(pos, color, energy, range, mat)
  B.box { pos = pos + Vector3(0, -0.02, 0), size = Vector3(0.5, 0.04, 0.5), mat = mat or "lamp", col = false, shadow = false }
  return B.omni(pos + Vector3(0, -0.35, 0), color, energy, range)
end

-- реквизит: модель Poly Haven. o = {pos, rot(рад, Y или Vector3), scale, col=Vector3 размер коллайдера, col_y}
local MODELS = "res://assets/models/"
function B.prop(id, pos, o)
  o = o or {}
  local root = Node3D.new()
  root.name = o.name or id
  local m = MeshInstance3D.new()
  m.mesh = 9
  m.mesh_file = MODELS .. id .. "/" .. id .. ".gltf"
  if o.scale then
    local s = o.scale
    m.scale = type(s) == "number" and Vector3(s, s, s) or s
  end
  if o.mesh_rot then m.rotation = o.mesh_rot end
  root:add_child(m)
  root.position = pos
  if o.rot then root.rotation = type(o.rot) == "number" and Vector3(0, o.rot, 0) or o.rot end
  if o.col then
    local b = StaticBody3D.new()
    local s = CollisionShape3D.new()
    s.size = o.col
    b:add_child(s)
    b.position = Vector3(0, o.col_y or o.col.y / 2, 0)
    root:add_child(b)
  end
  attach(root, o.parent)
  return root, m
end

-- зона доступа: box = {x1,z1,x2,z2,y1,y2}, allowed = {список нарядов/ролей}, name
function B.zone(name, box, allowed, o)
  o = o or {}
  G.zones[#G.zones + 1] = { name = name, box = box, allowed = allowed or {}, hostile = o.hostile, public = o.public }
end

return B
