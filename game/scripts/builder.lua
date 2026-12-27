-- строит локацию по описанию из data/locations.lua
local U = require("scripts/util")
local BOX = require("data/props")

local B = {}
local W   -- мир, который сейчас строится

local function tex(n, name, scale)
  n.albedo_texture = "res://assets/tex/" .. name .. "_c.jpg"
  n.normal_texture = "res://assets/tex/" .. name .. "_n.jpg"
  n.orm_texture = "res://assets/tex/" .. name .. "_orm.jpg"
  n.uv1_triplanar = true
  local s = scale or 0.5
  n.uv1_scale = Vector3(s, s, s)
  n.roughness = 1
  n.metallic = 1
end

-- сетка: o = {tex, color, rough, metal, glow, energy, yaw, rot, scale}
function B.mesh(kind, pos, o, parent)
  local m = Node.new("MeshInstance3D")
  m.mesh = kind
  if o.size then m.size = o.size end
  if o.plane then m.plane_size = o.plane end
  if o.radius then m.radius = o.radius end
  if o.top then m.top_radius = o.top end
  if o.bottom then m.bottom_radius = o.bottom end
  if o.height then m.height = o.height end
  if o.inner then m.inner_radius = o.inner end
  if o.outer then m.outer_radius = o.outer end
  if o.tex then tex(m, o.tex, o.scale) end
  if o.color then m.albedo_color = o.color end
  if o.rough then m.roughness = o.rough end
  if o.metal then m.metallic = o.metal end
  if o.glow then m.emission = o.glow m.emission_energy = o.energy or 2 end
  if o.noshadow then m.cast_shadow = false end
  m.position = pos
  if o.yaw then m.rotation = Vector3(0, o.yaw, 0) end
  if o.rot then m.rotation = o.rot end
  (parent or W.root):add_child(m)
  return m
end

-- коробка с коллизией
function B.block(pos, size, o, parent)
  o = o or {}
  local body = Node.new("StaticBody3D")
  body.position = pos
  if o.yaw then body.rotation = Vector3(0, o.yaw, 0) end
  if o.rot then body.rotation = o.rot end
  (parent or W.root):add_child(body)
  local c = Node.new("CollisionShape3D")
  c.size = size
  body:add_child(c)
  if not o.invisible then
    local m = Node.new("MeshInstance3D")
    m.mesh = 1
    m.size = size
    if o.tex then tex(m, o.tex, o.scale) end
    if o.color then m.albedo_color = o.color end
    if o.rough then m.roughness = o.rough end
    if o.metal then m.metallic = o.metal end
    if o.glow then m.emission = o.glow m.emission_energy = o.energy or 2 end
    body:add_child(m)
  end
  return body
end

function B.model(file, pos, yaw, scale, parent)
  local m = Node.new("MeshInstance3D")
  m.mesh = 9
  m.mesh_file = file
  m.position = pos
  if yaw then m.rotation = Vector3(0, yaw, 0) end
  if scale then m.scale = Vector3(scale, scale, scale) end
  ;(parent or W.root):add_child(m)
  return m
end

local SCALE = { steel_frame_shelves_01 = 0.1, rock_moss_set_01 = 0.3, metal_trash_can = 0.9, hanging_industrial_lamp = 0.8, horse_statue_01 = 6,
  old_military_crate = 1, rubber_duck_toy = 1.3, marble_bust_01 = 1.4, wooden_candlestick = 1.6 }

function B.prop_size(name)
  local b = BOX[name]
  local s = SCALE[name] or 1
  if not b then return 0.5, 0.5, 0.5, s, 0 end
  return (b[4] - b[1]) * s, (b[5] - b[2]) * s, (b[6] - b[3]) * s, s, b[2] * s
end

-- реквизит на полу: y — уровень пола
function B.prop(name, x, z, yaw, y, solid)
  local w, h, d, s, miny = B.prop_size(name)
  local folder = (name == "balbal" or name:match("^grave") or name == "tent") and "models" or "props"
  local pos = Vector3(x, (y or 0) - miny, z)
  local node = B.model("res://assets/" .. folder .. "/" .. name .. ".glb", pos, yaw, s)
  if solid ~= false and h > 0.45 and w < 3 and d < 3 then
    local c, sn = math.abs(math.cos(yaw or 0)), math.abs(math.sin(yaw or 0))
    local cw, cd = w * c + d * sn, w * sn + d * c
    B.block(Vector3(x, (y or 0) + h / 2, z), Vector3(cw * 0.85, h, cd * 0.85), { invisible = true })
    W.obstacles[#W.obstacles + 1] = { x = x, z = z, r = math.max(cw, cd) * 0.45 }
  end
  W.props[#W.props + 1] = { name = name, pos = pos, yaw = yaw or 0, scale = s, node = node, path = "res://assets/" .. folder .. "/" .. name .. ".glb" }
  return node
end

function B.light(pos, color, energy, range, flicker, shadow)
  local l = Node.new("OmniLight3D")
  l.position = pos
  l.light_color = color
  l.light_energy = energy
  l.omni_range = range
  if shadow then l.shadow_enabled = true end
  W.root:add_child(l)
  W.lights[#W.lights + 1] = { node = l, base = energy, flicker = flicker, t = math.random() * 9 }
  return l
end

function B.blood(x, z, size, y, kind)
  local m = B.mesh(5, Vector3(x, (y or 0) + 0.012 + math.random() * 0.01, z), { plane = Vector2(size, size), noshadow = true, yaw = math.random() * 6.28 })
  m.albedo_texture = "res://assets/fx/" .. (kind or U.pick({ "blood1", "blood2", "blood3", "blood4", "pool" })) .. ".png"
  m.transparency = 1
  m.alpha_scissor_threshold = 0.35
  m.roughness = 0.12
  return m
end

function B.wall_blood(pos, yaw, size)
  local m = B.mesh(8, pos, { yaw = yaw, noshadow = true })
  m.plane_size = Vector2(size, size)
  m.albedo_texture = "res://assets/fx/" .. U.pick({ "drips", "blood1", "blood3", "drips" }) .. ".png"
  m.transparency = 1
  m.alpha_scissor_threshold = 0.35
  m.roughness = 0.2
  return m
end

-- надпись в 3D: всегда повёрнута к камере, за стенами не видна
function B.text3d(text, pos, yaw, size, color)
  local l = Node.new("Label3D")
  l.text = text
  l.font_size = (size or 0.35) * 0.6
  l.font_color = color or Color(0.55, 0.02, 0.02, 1)
  l.max_distance = 14
  l.position = pos
  W.root:add_child(l)
  return l
end

local GRAFFITI = { "НЕ СМОТРИ", "БЕГИ", "ОНО ЗДЕСЬ", "ҚАШ!", "СНИМИ МЕНЯ", "МАМА?", "НЕ МОРГАЙ", "ОНИ СЛЫШАТ", "АРТҚА ҚАРАМА", "ПЛЁНКА ВРЁТ" }

------------------------------------------------------------ небо и свет
local function environment(loc, outdoor)
  local e = Node.new("WorldEnvironment")
  e.background_mode = 1
  local f = loc.fog
  e.background_color = outdoor and Color(f[1] * 0.55, f[2] * 0.55, f[3] * 0.65) or Color(0.004, 0.004, 0.006)
  e.ambient_light_source = 2
  e.ambient_light_color = Color(loc.light[1] * 0.6 + 0.2, loc.light[2] * 0.6 + 0.2, loc.light[3] * 0.6 + 0.25)
  e.ambient_light_energy = loc.amb * (outdoor and 7.5 or 7)
  e.tonemap_mode = 3
  e.ssao_enabled = true
  e.glow_enabled = true
  e.volumetric_fog_enabled = true
  e.volumetric_fog_density = loc.fogd * 0.2
  e.fog_enabled = true
  e.fog_light_color = Color(f[1], f[2], f[3])
  e.fog_density = loc.fogd * 0.7
  e.adjustment_enabled = true
  e.adjustment_contrast = 1.08
  e.adjustment_saturation = 0.9
  e.vignette = 0.42
  e.film_grain = 0.22
  e.chromatic_aberration = 0.12
  W.root:add_child(e)
  W.env = e
end

------------------------------------------------------------ фургон и двор
local function van(x, z, yaw)
  B.model("res://assets/models/van.glb", Vector3(x, 0, z), yaw)
  local c, s = math.abs(math.cos(yaw)), math.abs(math.sin(yaw))
  B.block(Vector3(x, 1.2, z), Vector3(2.1 * c + 5.0 * s, 2.4, 2.1 * s + 5.0 * c), { invisible = true })
  W.obstacles[#W.obstacles + 1] = { x = x, z = z, r = 2.0 }
  W.van = Vector3(x, 0, z)
  B.light(Vector3(x, 2.0, z), Color(1.0, 0.8, 0.55), 1.2, 5)
  -- фары: задняя часть смотрит по +Z фургона, передняя по −Z
  local f = U.forward(yaw)
  local hl = Node.new("SpotLight3D")
  hl.position = Vector3(x + f.x * 2.6, 1.0, z + f.z * 2.6)
  hl.rotation = Vector3(-0.06, yaw, 0)
  hl.light_color = Color(1.0, 0.93, 0.78)
  hl.light_energy = 5
  hl.spot_range = 18
  hl.spot_angle = 28
  W.root:add_child(hl)
end

------------------------------------------------------------ комнаты и туннели
local function rooms(loc)
  local cols, rows, c, h = loc.cols, loc.rows, loc.cell, loc.height
  local x0 = -cols * c / 2
  local tunnel = loc.kind == "tunnel"
  local th = tunnel and 0.7 or 0.24
  local dw = tunnel and 2.6 or 1.7
  W.cell, W.cols, W.rows, W.x0 = c, cols, rows, x0
  local function center(i, j) return Vector3(x0 + (i + 0.5) * c, 0, -(j + 0.5) * c) end
  W.center = center
  local si = math.floor(cols / 2)
  W.start_cell = { si, 0 }

  -- граф проходов: остовное дерево + лишние двери
  local open = {}
  local function key(a, b, d, e)
    if a > d or (a == d and b > e) then a, b, d, e = d, e, a, b end
    return a .. "," .. b .. "," .. d .. "," .. e
  end
  local seen = { [si .. ",0"] = true }
  local stack = { { si, 0 } }
  while #stack > 0 do
    local cur = stack[#stack]
    local nb = {}
    for _, d in ipairs({ { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } }) do
      local i, j = cur[1] + d[1], cur[2] + d[2]
      if i >= 0 and i < cols and j >= 0 and j < rows and not seen[i .. "," .. j] then nb[#nb + 1] = { i, j } end
    end
    if #nb == 0 then
      stack[#stack] = nil
    else
      local n = U.pick(nb)
      seen[n[1] .. "," .. n[2]] = true
      open[key(cur[1], cur[2], n[1], n[2])] = true
      stack[#stack + 1] = n
    end
  end
  local extra = loc.open_hall and 1.0 or (tunnel and 0.2 or 0.35)
  for i = 0, cols - 1 do
    for j = 0, rows - 1 do
      if i + 1 < cols and math.random() < extra then open[key(i, j, i + 1, j)] = true end
      if j + 1 < rows and math.random() < extra then open[key(i, j, i, j + 1)] = true end
    end
  end
  W.open = function(a, b, d, e) return open[key(a, b, d, e)] == true end

  -- пол и потолок
  local depth = rows * c
  B.block(Vector3(0, -0.3, -depth / 2), Vector3(cols * c, 0.6, depth), { tex = loc.floor, scale = 0.45 })
  B.block(Vector3(0, h + 0.2, -depth / 2), Vector3(cols * c + 1, 0.4, depth + 1), { tex = loc.ceil, scale = 0.4 })

  -- стена вдоль оси: along = "x" (стена тянется по X) или "z"
  local function wall(cx, cz, along, door)
    local function seg(off, len, y, hh)
      if len < 0.05 then return end
      local pos = along == "x" and Vector3(cx + off, y, cz) or Vector3(cx, y, cz + off)
      local size = along == "x" and Vector3(len, hh, th) or Vector3(th, hh, len)
      B.block(pos, size, { tex = loc.wall, scale = 0.45 })
      if loc.dado then   -- крашеная панель до пояса, как в казённых домах
        local d = loc.dado
        B.mesh(1, Vector3(pos.x, 0.62, pos.z), { size = Vector3(size.x + 0.014, 1.24, size.z + 0.014), tex = "painted_plaster_wall", color = Color(d[1], d[2], d[3]) })
        B.mesh(1, Vector3(pos.x, 1.26, pos.z), { size = Vector3(size.x + 0.03, 0.035, size.z + 0.03), color = Color(d[1] * 0.5, d[2] * 0.5, d[3] * 0.5) })
      end
    end
    if not door then
      seg(0, c + th, h / 2, h)
      return
    end
    local side = (c - dw) / 2
    seg(-(dw / 2 + side / 2), side + th * 0.5, h / 2, h)
    seg(dw / 2 + side / 2, side + th * 0.5, h / 2, h)
    if h > 2.45 then seg(0, dw, 2.4 + (h - 2.4) / 2, h - 2.4) end
  end
  for i = 0, cols do
    for j = 0, rows - 1 do
      local outer = i == 0 or i == cols
      local passage = not outer and open[key(i - 1, j, i, j)]
      if outer then wall(x0 + i * c, -(j + 0.5) * c, "z", false)
      elseif not (loc.open_hall) then wall(x0 + i * c, -(j + 0.5) * c, "z", passage and true or false) end
    end
  end
  for j = 0, rows do
    for i = 0, cols - 1 do
      local outer = j == 0 or j == rows
      local entrance = j == 0 and i == si
      local passage = not outer and open[key(i, j - 1, i, j)]
      if outer then wall(x0 + (i + 0.5) * c, -j * c, "x", entrance)
      elseif not (loc.open_hall) then wall(x0 + (i + 0.5) * c, -j * c, "x", passage and true or false) end
    end
  end
  if loc.open_hall then
    for i = 1, cols - 1 do
      for j = 1, rows - 1 do
        B.block(Vector3(x0 + i * c, h / 2, -j * c), Vector3(0.8, h, 0.8), { tex = loc.wall, scale = 0.6 })
        W.obstacles[#W.obstacles + 1] = { x = x0 + i * c, z = -j * c, r = 0.7 }
      end
    end
  end

  -- двор перед входом с фургоном
  local ex = center(si, 0).x
  W.door = Vector3(ex, 0, 0)
  B.block(Vector3(ex, -0.3, 6), Vector3(16, 0.6, 12), { tex = "asphalt_02", scale = 0.35 })
  for _, e in ipairs({ { ex - 8, 6, 0.4, 12 }, { ex + 8, 6, 0.4, 12 }, { ex, 12, 16, 0.4 } }) do
    B.block(Vector3(e[1], 2, e[2]), Vector3(e[3], 4, e[4]), { invisible = true })
    B.block(Vector3(e[1], 1.1, e[2]), Vector3(e[3], 2.2, e[4]), { tex = "red_brick_03" })
  end
  van(ex + 4.0, 6.5, 0.25)
  B.prop("street_lamp_01", ex - 3.5, 7.0, 0)
  B.light(Vector3(ex - 3.5, 3.6, 7.0), Color(1.0, 0.75, 0.4), 4, 11, true)
  W.start = Vector3(ex, 0, 6.5)
  W.start_yaw = 0
  B.text3d(string.upper(loc.name) == loc.name and loc.name or loc.name, Vector3(ex, math.min(h - 0.35, 2.75), 0.14), 0, 0.3, Color(0.85, 0.8, 0.7, 1))

  -- обстановка комнат
  local lamp = Color(loc.light[1], loc.light[2], loc.light[3])
  for i = 0, cols - 1 do
    for j = 0, rows - 1 do
      local ctr = center(i, j)
      local first = i == si and j == 0
      if not first then W.spawns[#W.spawns + 1] = ctr end
      if first or math.random() < loc.lamps then
        B.mesh(1, Vector3(ctr.x, h - 0.06, ctr.z), { size = Vector3(0.9, 0.08, 0.18), color = Color(0.9, 0.9, 0.85), glow = lamp, energy = 1.8, noshadow = true })
        B.light(Vector3(ctr.x, h - 0.6, ctr.z), lamp, 2.2, c * 1.25, math.random() < 0.35)
      end
      local used = {}
      for k = 1, math.random(1, 3) do
        local side = math.random(4)
        local off = (math.random() < 0.5 and -1 or 1) * (c / 2 - 1.0 - math.random() * 0.25)
        local tag = side .. (off > 0 and "+" or "-")
        if not used[tag] then
          used[tag] = true
          local name = U.pick(loc.props)
          local pw, ph, pd = B.prop_size(name)
          if name == "Chandelier_01" then
            B.prop(name, ctr.x, ctr.z, 0, h - 0.85, false)
          else
            local dist = c / 2 - th / 2 - pd / 2 - 0.08
            local x, z, yaw
            if side == 1 then x, z, yaw = ctr.x + off, ctr.z - dist, 0
            elseif side == 2 then x, z, yaw = ctr.x + off, ctr.z + dist, math.pi
            elseif side == 3 then x, z, yaw = ctr.x - dist, ctr.z + off, math.pi / 2
            else x, z, yaw = ctr.x + dist, ctr.z + off, -math.pi / 2 end
            B.prop(name, x, z, yaw)
          end
        end
      end
      if math.random() < 0.45 then
        B.blood(ctr.x + math.random() * 2 - 1, ctr.z + math.random() * 2 - 1, 0.7 + math.random() * 1.6)
      end
      local function wallpos(side, off, y)
        local d = c / 2 - th / 2 - 0.015
        if side == 1 then return Vector3(ctr.x + off, y, ctr.z - d), 0
        elseif side == 2 then return Vector3(ctr.x + off, y, ctr.z + d), math.pi
        elseif side == 3 then return Vector3(ctr.x - d, y, ctr.z + off), math.pi / 2
        else return Vector3(ctr.x + d, y, ctr.z + off), -math.pi / 2 end
      end
      local function has_wall(side)
        if side == 1 then return j + 1 >= rows or (not loc.open_hall and not open[key(i, j, i, j + 1)]) end
        if side == 2 then return (j == 0 and not first) or (j > 0 and not loc.open_hall and not open[key(i, j - 1, i, j)]) end
        if side == 3 then return i == 0 or (not loc.open_hall and not open[key(i - 1, j, i, j)]) end
        return i + 1 >= cols or (not loc.open_hall and not open[key(i, j, i + 1, j)])
      end
      local side = math.random(4)
      if has_wall(side) then
        if math.random() < 0.45 then
          local p, yaw = wallpos(side, math.random() * 2 - 1, 1.1 + math.random() * 0.6)
          B.wall_blood(p, yaw, 0.8 + math.random() * 1.2)
        elseif math.random() < 0.3 then
          local p, yaw = wallpos(side, math.random() - 0.5, 1.5)
          B.text3d(U.pick(GRAFFITI), p, yaw, 0.3 + math.random() * 0.2)
        end
      end
    end
  end
  W.bounds = { x0, -rows * c, -x0, 0 }
end

------------------------------------------------------------ под открытым небом
local function outdoor(loc)
  local R = loc.radius
  local t = loc.tint
  B.block(Vector3(0, -0.5, 0), Vector3(R * 2 + 30, 1, R * 2 + 30), { tex = loc.floor, scale = 0.28, color = t and Color(t[1], t[2], t[3]) or nil })
  for _, e in ipairs({ { -R, 0, 0.5, R * 2 }, { R, 0, 0.5, R * 2 }, { 0, -R, R * 2, 0.5 }, { 0, R, R * 2, 0.5 } }) do
    B.block(Vector3(e[1], 3, e[2]), Vector3(e[3], 6, e[4]), { invisible = true })
  end
  local m = Node.new("DirectionalLight3D")
  m.rotation = Vector3(-0.75, 0.7, 0)
  m.light_color = Color(loc.light[1], loc.light[2], loc.light[3])
  m.light_energy = (loc.moon or 0.4) * 1.5
  m.shadow_enabled = true
  W.root:add_child(m)
  -- луна
  B.mesh(2, Vector3(-60, 55, -80), { radius = 4, height = 8, color = Color(0.9, 0.92, 1), glow = Color(0.75, 0.8, 1), energy = 3, noshadow = true })
  van(1.0, R - 6, 0.35)
  W.start = Vector3(-1.5, 0, R - 8)
  W.start_yaw = 0
  W.bounds = { -R, -R, R, R }
  -- разбросанный реквизит и точки появления
  for i = 1, math.floor(R * 1.6) do
    local a, d = math.random() * 6.283, 5 + math.random() * (R - 7)
    local x, z = math.cos(a) * d, math.sin(a) * d
    if U.fdist(Vector3(x, 0, z), W.start) > 6 then
      B.prop(U.pick(loc.props), x, z, math.random() * 6.283)
    end
  end
  for i = 1, 22 do
    local a = i / 22 * 6.283 + math.random() * 0.2
    local d = R * (0.35 + math.random() * 0.55)
    local p = Vector3(math.cos(a) * d, 0, math.sin(a) * d)
    if U.fdist(p, W.start) > 12 then W.spawns[#W.spawns + 1] = p end
  end
  for i = 1, 14 do
    B.blood(math.random() * R * 1.4 - R * 0.7, math.random() * R * 1.4 - R * 0.7, 0.8 + math.random() * 1.8)
  end
end

local function free_spot(minr, maxr)
  for _ = 1, 20 do
    local a, d = math.random() * 6.283, minr + math.random() * (maxr - minr)
    local x, z = math.cos(a) * d, math.sin(a) * d
    local ok = U.fdist(Vector3(x, 0, z), W.start) > 8
    for _, o in ipairs(W.obstacles) do
      if (o.x - x) ^ 2 + (o.z - z) ^ 2 < (o.r + 1.5) ^ 2 then ok = false break end
    end
    if ok then return x, z end
  end
  return minr, 0
end

local function dead_tree(x, z, s)
  local bark = { tex = "brown_planks_03", color = Color(0.32, 0.26, 0.22), top = 0.1 * s, bottom = 0.22 * s, height = 4.2 * s }
  B.mesh(4, Vector3(x, 2.1 * s, z), bark)
  for i = 1, 5 do
    local a, y = math.random() * 6.283, (1.8 + i * 0.45) * s
    local len = (1.0 + math.random() * 1.4) * s
    local tilt = 0.6 + math.random() * 0.6
    B.mesh(4, Vector3(x + math.cos(a) * math.sin(tilt) * len * 0.5, y + math.cos(tilt) * len * 0.5, z + math.sin(a) * math.sin(tilt) * len * 0.5),
      { tex = "brown_planks_03", color = Color(0.3, 0.24, 0.2), top = 0.015, bottom = 0.06 * s, height = len,
        rot = Vector3(math.sin(a) * tilt, 0, -math.cos(a) * tilt) })
  end
  B.block(Vector3(x, 1.5, z), Vector3(0.36 * s, 3, 0.36 * s), { invisible = true })
  W.obstacles[#W.obstacles + 1] = { x = x, z = z, r = 0.35 * s }
end

local function house(x, z, yaw, lit, wall)
  local w, d, h = 5.0, 4.0, 2.6
  local c, s = math.cos(yaw), math.sin(yaw)
  local function P(lx, ly, lz) return Vector3(x + lx * c + lz * s, ly, z - lx * s + lz * c) end
  B.block(P(0, h / 2, 0), Vector3(w, h, d), { tex = wall or "painted_plaster_wall", yaw = yaw, color = Color(0.55, 0.48, 0.4), scale = 0.55 })
  B.mesh(1, P(0, 0.25, 0), { size = Vector3(w + 0.12, 0.5, d + 0.12), tex = "medieval_blocks_06", yaw = yaw })
  for _, sx in ipairs({ -1, 1 }) do
    for _, sz in ipairs({ -1, 1 }) do
      B.mesh(1, P(sx * w / 2, h / 2, sz * d / 2), { size = Vector3(0.16, h, 0.16), tex = "brown_planks_03", color = Color(0.3, 0.22, 0.16), yaw = yaw })
    end
    B.mesh(1, P(sx * (w / 2 + 0.02), 1.5, 0), { size = Vector3(0.05, 0.8, 1.0), color = Color(0.02, 0.02, 0.03), rough = 0.05, yaw = yaw })
    B.mesh(1, P(sx * (w / 2 + 0.05), 1.5, 0), { size = Vector3(0.05, 0.8, 0.07), tex = "brown_planks_03", color = Color(0.3, 0.2, 0.14), yaw = yaw })
  end
  B.mesh(1, P(1.5, h + 1.2, -0.7), { size = Vector3(0.4, 1.0, 0.4), tex = "red_brick_03", yaw = yaw })
  B.mesh(6, P(0, h + 0.7, 0), { size = Vector3(w + 0.6, 1.4, d + 0.5), tex = "brown_planks_03", color = Color(0.4, 0.33, 0.3), yaw = yaw })
  B.mesh(1, P(-1.2, 1.0, d / 2 + 0.02), { size = Vector3(0.9, 1.9, 0.06), tex = "brown_planks_03", color = Color(0.3, 0.22, 0.16), yaw = yaw })
  B.mesh(1, P(1.1, 1.5, d / 2 + 0.02), { size = Vector3(1.0, 0.8, 0.05), color = Color(0.02, 0.02, 0.03), rough = 0.05,
    glow = lit and Color(1.0, 0.6, 0.2) or nil, energy = 1.6, yaw = yaw })
  B.mesh(1, P(1.1, 1.5, d / 2 + 0.06), { size = Vector3(0.07, 0.8, 0.04), color = Color(0.15, 0.1, 0.07), yaw = yaw })
  if lit then B.light(P(1.1, 1.5, d / 2 + 0.8), Color(1.0, 0.6, 0.25), 2.2, 7, true) end
  W.obstacles[#W.obstacles + 1] = { x = x, z = z, r = 3.0 }
end

------------------------------------------------------------ декорации
local SET = {}

SET.pipes = function()
  local h = W.loc.height
  for j = 0, W.rows - 1 do
    local z = -(j + 0.28) * W.cell
    B.mesh(4, Vector3(0, h - 0.22, z), { top = 0.09, bottom = 0.09, height = W.cols * W.cell, tex = "rusty_metal_02", rot = Vector3(0, 0, math.pi / 2) })
    B.mesh(4, Vector3(0, h - 0.45, z + 0.25), { top = 0.05, bottom = 0.05, height = W.cols * W.cell, tex = "green_metal_rust", rot = Vector3(0, 0, math.pi / 2) })
  end
  for _, p in ipairs(W.spawns) do
    if math.random() < 0.5 then B.blood(p.x, p.z, 1.6, 0, "pool") end
  end
end

SET.school = function()
  for _, p in ipairs(W.spawns) do
    if math.random() < 0.45 then
      for a = -1, 1 do
        for b = 0, 1 do
          if math.random() < 0.85 then
            local x, z = p.x + a * 1.25, p.z + b * 1.25 - 0.4
            B.prop("SchoolDesk_01", x, z, math.random() * 0.5 - 0.25)
            B.prop("SchoolChair_01", x, z + 0.5, math.pi + math.random() - 0.5, 0, false)
          end
        end
      end
      B.prop("standing_chalkboard_01", p.x, p.z - 2.1, 0)
      B.text3d(U.pick({ "2 + 2 = ТЫ", "СДЕЛАЙ ДОМАШКУ", "МЕНЯ НЕТ В ЖУРНАЛЕ", "1957" }), Vector3(p.x, 2.0, p.z - 2.0), 0, 0.16, Color(0.8, 0.85, 0.8, 1))
    end
  end
end

SET.hospital = function()
  for _, p in ipairs(W.spawns) do
    if math.random() < 0.4 then
      for a = -1, 1, 2 do
        B.prop("old_bed_frame", p.x + a * 1.35, p.z - 0.5, 0)
        B.blood(p.x + a * 1.35, p.z - 0.3, 0.9, 0.42)
        B.mesh(1, Vector3(p.x + a * 1.35, 1.2, p.z + 0.9), { size = Vector3(0.04, 2.4, 0.04), color = Color(0.6, 0.62, 0.65), metal = 1, rough = 0.3 })
      end
    end
  end
end

SET.village = function()
  local spots = { { -12, -10, 0.5 }, { 10, -14, -0.4 }, { -15, 6, 1.3 }, { 14, 3, -1.4 }, { 1, -20, 0 }, { -5, -2, 2.6 } }
  for i, s in ipairs(spots) do house(s[1], s[2], s[3], i == 5 or i == 2, i % 2 == 0 and "red_brick_03" or nil) end
  for i = -14, 14 do
    B.mesh(1, Vector3(i * 1.3, 0.55, -25 + math.sin(i) * 0.3), { size = Vector3(0.12, 1.1 + math.random() * 0.2, 0.06), tex = "brown_planks_03" })
  end
  B.mesh(12, Vector3(4, 0.4, 2), { inner = 0.6, outer = 0.85, height = 0.8, tex = "medieval_blocks_06" })
  W.obstacles[#W.obstacles + 1] = { x = 4, z = 2, r = 1.0 }
  B.blood(4, 3.2, 2.2, 0, "pool")
  for i = 1, 14 do local x, z = free_spot(16, W.loc.radius - 2) dead_tree(x, z, 1.0) end
end

SET.forest = function()
  for i = 1, 70 do
    local x, z = free_spot(5, W.loc.radius - 1)
    dead_tree(x, z, 0.8 + math.random() * 0.8)
  end
  for i = 1, 3 do
    local t = Node.new("Tree3D")
    t.count = 60
    t.area_radius = W.loc.radius + 14
    t.height = 8
    t.position = Vector3(math.cos(i * 2.1) * (W.loc.radius + 8), 0, math.sin(i * 2.1) * (W.loc.radius + 8))
    t.area_radius = 14
    W.root:add_child(t)
  end
  B.light(Vector3(0, 0.6, -10), Color(1.0, 0.45, 0.15), 3, 8, true)
  B.prop("stone_fire_pit", 0, -10, 0)
  B.blood(0.8, -9, 2.0, 0, "pool")
  B.text3d("НЕ ИДИ НА ГОЛОС", Vector3(-6, 1.6, -5), 0.6, 0.35)
end

SET.cemetery = function()
  for i = -4, 4 do
    for j = -4, 3 do
      local x, z = i * 4.2 + math.random() * 0.8, j * 4.6 + math.random() * 0.8
      if math.random() < 0.75 and U.fdist(Vector3(x, 0, z), W.start) > 5 and math.abs(i) + math.abs(j) > 0 then
        local y = math.random() * 0.3 - 0.15
        B.prop("grave" .. math.random(3), x, z, y)
        B.mesh(14, Vector3(x, 0, z + 1.1), { radius = 0.7, height = 0.35, tex = "brown_mud_03" })
      end
    end
  end
  B.prop("gothic_statue", 0, 0, 0)
  B.prop("large_iron_gate", 0, W.loc.radius - 12, 0)
  for i = 1, 16 do local x, z = free_spot(10, W.loc.radius - 2) dead_tree(x, z, 0.9 + math.random() * 0.5) end
  B.light(Vector3(0, 2.5, 1.5), Color(0.5, 0.9, 0.6), 1.5, 8, true)
end

SET.kindergarten = function()
  local colors = { Color(0.6, 0.12, 0.1), Color(0.1, 0.25, 0.6), Color(0.75, 0.6, 0.1), Color(0.12, 0.45, 0.2) }
  for _, p in ipairs(W.spawns) do
    for i = 1, 7 do
      local s = 0.18 + math.random() * 0.14
      B.mesh(math.random() < 0.7 and 1 or 2, Vector3(p.x + math.random() * 3 - 1.5, s / 2, p.z + math.random() * 3 - 1.5),
        { size = Vector3(s, s, s), radius = s / 2, height = s, color = U.pick(colors), rough = 0.5, yaw = math.random() * 3 })
    end
    if math.random() < 0.4 then
      for k = 0, 7 do
        B.prop("rubber_duck_toy", p.x + math.cos(k * 0.785) * 1.2, p.z + math.sin(k * 0.785) * 1.2, -k * 0.785 - 1.57, 0, false)
      end
    end
  end
end

SET.gas = function()
  B.block(Vector3(0, 4.2, -2), Vector3(12, 0.5, 8), { color = Color(0.8, 0.8, 0.82) })
  B.mesh(1, Vector3(0, 4.2, 2.03), { size = Vector3(12, 0.3, 0.04), color = Color(0.7, 0.05, 0.05), glow = Color(1, 0.1, 0.05), energy = 2 })
  for _, x in ipairs({ -5, 5 }) do
    B.block(Vector3(x, 2.1, -2), Vector3(0.35, 4.2, 0.35), { color = Color(0.7, 0.7, 0.72), metal = 0.6 })
  end
  for _, x in ipairs({ -2.5, 2.5 }) do
    B.block(Vector3(x, 0.85, -2), Vector3(0.7, 1.7, 0.5), { tex = "green_metal_rust" })
    B.mesh(1, Vector3(x, 1.35, -1.73), { size = Vector3(0.45, 0.28, 0.03), color = Color(0.05, 0.1, 0.08), glow = Color(0.2, 1, 0.5), energy = 1.2 })
    W.obstacles[#W.obstacles + 1] = { x = x, z = -2, r = 0.6 }
    B.light(Vector3(x, 3.7, -2), Color(0.85, 0.95, 1), 3.5, 10, x < 0)
  end
  B.block(Vector3(0, 1.8, -14), Vector3(11, 3.6, 5), { tex = "white_bricks" })
  B.mesh(1, Vector3(-2.5, 1.5, -11.48), { size = Vector3(3.6, 1.8, 0.05), color = Color(0.05, 0.07, 0.06), rough = 0.04, glow = Color(0.35, 0.55, 0.4), energy = 0.7 })
  B.mesh(1, Vector3(2.8, 1.1, -11.48), { size = Vector3(1.1, 2.2, 0.06), tex = "green_metal_rust" })
  B.text3d("КАФЕ 24 ЧАСА", Vector3(0, 3.1, -11.45), 0, 0.55, Color(1.0, 0.3, 0.2, 1))
  B.light(Vector3(0, 2.6, -10.6), Color(1.0, 0.3, 0.25), 2.5, 9, true)
  W.obstacles[#W.obstacles + 1] = { x = -3, z = -14, r = 3.2 }
  W.obstacles[#W.obstacles + 1] = { x = 3, z = -14, r = 3.2 }
  B.mesh(5, Vector3(0, 0.01, 12), { plane = Vector2(80, 8), color = Color(0.03, 0.03, 0.035), rough = 0.5 })
  for i = -8, 8 do B.mesh(5, Vector3(i * 4, 0.02, 12), { plane = Vector2(1.8, 0.18), color = Color(0.7, 0.68, 0.55) }) end
  B.prop("covered_car", -9, -4, 0.6)
  B.prop("korean_public_payphone_01", 7, -11.2, 0, 0.6, false)
  B.blood(2.5, -0.8, 2.0, 0, "pool")
end

SET.metro = function()
  local h = W.loc.height
  local z = -W.rows * W.cell + 2.2
  for i = 0, 2 do
    local x = W.x0 + 4 + i * 10.4
    if x < -W.x0 - 4 then
      B.block(Vector3(x, 1.45, z), Vector3(9.6, 2.5, 2.4), { tex = "green_metal_rust", scale = 0.3 })
      for k = -3, 3 do
        B.mesh(1, Vector3(x + k * 1.25, 1.75, z + 1.22), { size = Vector3(0.85, 0.75, 0.03), color = Color(0.02, 0.03, 0.04), rough = 0.03,
          glow = (math.random() < 0.15) and Color(0.9, 0.8, 0.5) or nil, energy = 1 })
      end
      W.obstacles[#W.obstacles + 1] = { x = x - 3, z = z, r = 1.8 }
      W.obstacles[#W.obstacles + 1] = { x = x + 3, z = z, r = 1.8 }
    end
  end
  B.text3d("ст. ЗАРЕЧНАЯ", Vector3(0, h - 0.6, -0.4), math.pi, 0.45, Color(0.9, 0.85, 0.7, 1))
  for i = 0, W.cols - 1 do
    B.mesh(1, Vector3(W.x0 + (i + 0.5) * W.cell, 0.01, -W.rows * W.cell / 2), { size = Vector3(0.3, 0.01, W.rows * W.cell), color = Color(0.7, 0.55, 0.05), rough = 0.6 })
  end
end

SET.factory = function()
  local h = W.loc.height
  for _, p in ipairs(W.spawns) do
    if math.random() < 0.55 then
      B.mesh(4, Vector3(p.x, h - 1.3, p.z), { top = 0.025, bottom = 0.025, height = W.cols * 0 + 6, tex = "rusty_metal_02", rot = Vector3(0, 0, math.pi / 2) })
      for k = -2, 2 do
        local x = p.x + k * 1.0
        B.mesh(4, Vector3(x, h - 1.7, p.z), { top = 0.012, bottom = 0.012, height = 0.8, color = Color(0.4, 0.4, 0.42), metal = 1, rough = 0.35 })
        B.mesh(7, Vector3(x, h - 2.16, p.z), { inner = 0.05, outer = 0.085, color = Color(0.45, 0.45, 0.47), metal = 1, rough = 0.3, rot = Vector3(math.pi / 2, 0, 0) })
        if math.random() < 0.3 then
          B.mesh(3, Vector3(x, h - 2.9, p.z), { radius = 0.24, height = 1.3, color = Color(0.3, 0.05, 0.04), rough = 0.3 })
          B.blood(x, p.z, 1.1, 0, "pool")
        end
      end
    end
  end
end

SET.swamp = function()
  for i = 1, 16 do
    local x, z = free_spot(4, W.loc.radius - 4)
    local r = 1.5 + math.random() * 3
    B.mesh(4, Vector3(x, 0.02 + i * 0.001, z), { top = r, bottom = r, height = 0.01, color = Color(0.012, 0.03, 0.022), rough = 0.04, metal = 0.6 })
    W.water[#W.water + 1] = { x = x, z = z, r = r }
    for k = 1, 10 do
      local a = math.random() * 6.283
      B.mesh(4, Vector3(x + math.cos(a) * r, 0.5, z + math.sin(a) * r), { top = 0.004, bottom = 0.018, height = 0.7 + math.random() * 0.8,
        color = Color(0.2, 0.22, 0.08), rot = Vector3(math.random() * 0.3 - 0.15, 0, math.random() * 0.3 - 0.15) })
    end
  end
  for i = 1, 26 do local x, z = free_spot(5, W.loc.radius - 2) dead_tree(x, z, 0.6 + math.random() * 0.6) end
  for i = 1, 5 do
    local x, z = free_spot(6, 20)
    B.light(Vector3(x, 1.0, z), Color(0.3, 1.0, 0.45), 1.4, 6, true)
  end
  for i = -5, 8 do
    B.mesh(1, Vector3(-1.5 + math.sin(i * 0.7) * 0.5, 0.05, i * 2.2), { size = Vector3(1.3, 0.1, 2.1), tex = "brown_planks_03", yaw = math.sin(i) * 0.15 })
  end
end

SET.hotel = function()
  for _, p in ipairs(W.spawns) do
    B.mesh(5, Vector3(p.x, 0.008, p.z), { plane = Vector2(2.6, 3.4), color = Color(0.22, 0.02, 0.03), rough = 0.95 })
    if math.random() < 0.3 then
      B.prop("Chandelier_01", p.x, p.z, 0, W.loc.height - 0.8, false)
      B.light(Vector3(p.x, W.loc.height - 1.0, p.z), Color(1.0, 0.65, 0.35), 2.0, 6, true)
    end
  end
  B.text3d("ПОРТЬЕ ОТОШЁЛ. НЕ ЗОВИТЕ.", Vector3(W.door.x, 2.5, -W.cell + 0.15), 0, 0.2, Color(0.85, 0.7, 0.4, 1))
end

SET.library = function()
  for _, p in ipairs(W.spawns) do
    if math.random() < 0.65 then
      for a = -1, 1, 2 do
        for b = -1, 1, 2 do
          B.prop("wooden_bookshelf_worn", p.x + a * 0.75, p.z + b * 0.95, a > 0 and math.pi / 2 or -math.pi / 2)
        end
      end
    end
    for i = 1, 8 do
      B.mesh(1, Vector3(p.x + math.random() * 3 - 1.5, 0.03, p.z + math.random() * 3 - 1.5),
        { size = Vector3(0.24, 0.05, 0.17), color = Color(0.2 + math.random() * 0.2, 0.08, 0.05), yaw = math.random() * 3 })
    end
  end
end

SET.asylum = function()
  for _, p in ipairs(W.spawns) do
    if math.random() < 0.4 then
      B.prop("Rockingchair_01", p.x + math.random() - 0.5, p.z + math.random() - 0.5, math.random() * 6.28)
    end
    if math.random() < 0.5 then
      B.text3d(U.pick({ "ОНО СМОТРИТ", "||||  ||||  ||", "ВЫПУСТИТЕ", "Я НЕ СПЛЮ 40 ДНЕЙ", "ГЛАЗ ГЛАЗ ГЛАЗ" }),
        Vector3(p.x, 1.3 + math.random() * 0.6, p.z - W.cell / 2 + 0.16), 0, 0.2)
    end
  end
end

SET.morgue = function()
  for i = 0, W.cols * 3 - 1 do
    local x = W.x0 + 1.0 + i * (W.cols * W.cell - 2) / (W.cols * 3)
    for k = 0, 2 do
      B.mesh(1, Vector3(x, 0.45 + k * 0.72, -W.rows * W.cell + 0.2), { size = Vector3(1.2, 0.62, 0.12), color = Color(0.55, 0.58, 0.6), metal = 0.9, rough = 0.3 })
      B.mesh(1, Vector3(x, 0.45 + k * 0.72, -W.rows * W.cell + 0.28), { size = Vector3(0.22, 0.05, 0.05), color = Color(0.2, 0.2, 0.22), metal = 1, rough = 0.2 })
    end
  end
  for _, p in ipairs(W.spawns) do
    if math.random() < 0.6 then
      B.block(Vector3(p.x, 0.45, p.z), Vector3(0.8, 0.9, 2.0), { color = Color(0.5, 0.54, 0.56), metal = 0.9, rough = 0.28 })
      B.mesh(3, Vector3(p.x, 1.05, p.z), { radius = 0.2, height = 1.7, color = Color(0.62, 0.6, 0.55), rough = 0.85, rot = Vector3(math.pi / 2, 0, 0) })
      B.blood(p.x, p.z + 0.2, 0.8, 0.92)
      B.blood(p.x + 0.7, p.z, 1.3, 0, "pool")
      W.obstacles[#W.obstacles + 1] = { x = p.x, z = p.z, r = 1.0 }
    end
  end
end

SET.circus = function()
  B.model("res://assets/models/tent.glb", Vector3(0, 0, -6), math.pi)
  for i = 0, 23 do
    if i ~= 0 and i ~= 23 and i ~= 11 and i ~= 12 then
      local a = (i + 0.5) / 24 * 6.283
      W.obstacles[#W.obstacles + 1] = { x = math.sin(a) * 9, z = -6 + math.cos(a) * 9, r = 1.0 }
    end
  end
  B.light(Vector3(0, 5.5, -6), Color(1.0, 0.25, 0.2), 6, 13, true)
  B.light(Vector3(-4, 2.5, -8), Color(0.3, 0.4, 1.0), 3, 7, true)
  local bulbs = { Color(1, 0.2, 0.1), Color(1, 0.75, 0.15), Color(0.2, 0.6, 1), Color(0.3, 1, 0.3) }
  for i = 0, 44 do
    local x = -16 + i * 0.73
    local c = bulbs[i % 4 + 1]
    B.mesh(2, Vector3(x, 3.4 - math.sin((i % 11) / 11 * 3.14) * 0.5, 7), { radius = 0.07, height = 0.14, color = c, glow = c, energy = (math.random() < 0.8) and 4 or 0.2, noshadow = true })
  end
  B.mesh(7, Vector3(0, 0.12, -6), { inner = 4.2, outer = 4.7, color = Color(0.5, 0.05, 0.05), rough = 0.6 })
  for i = 1, 3 do
    local x, z = free_spot(13, 24)
    B.block(Vector3(x, 1.5, z), Vector3(4.2, 2.2, 2.2), { tex = "brown_planks_03", color = U.pick({ Color(0.8, 0.2, 0.2), Color(0.2, 0.4, 0.8), Color(0.8, 0.7, 0.2) }) })
    for _, k in ipairs({ -1.4, 1.4 }) do
      B.mesh(7, Vector3(x + k, 0.45, z + 1.15), { inner = 0.28, outer = 0.45, color = Color(0.06, 0.04, 0.03), rot = Vector3(math.pi / 2, 0, 0) })
    end
    W.obstacles[#W.obstacles + 1] = { x = x, z = z, r = 2.3 }
  end
  B.text3d("ЦИРК «УЛЫБКА»", Vector3(0, 4.2, 7.1), 0, 0.7, Color(1.0, 0.8, 0.2, 1))
end

SET.lighthouse = function()
  local x, z = 0, -16
  for i = 0, 5 do
    local r = 3.2 - i * 0.28
    B.mesh(4, Vector3(x, 1.5 + i * 3, z), { top = r - 0.28, bottom = r, height = 3, tex = "white_bricks", color = i % 2 == 0 and Color(0.85, 0.85, 0.85) or Color(0.7, 0.14, 0.1) })
  end
  B.mesh(4, Vector3(x, 19.2, z), { top = 1.3, bottom = 1.3, height = 1.6, color = Color(1, 0.95, 0.7), glow = Color(1, 0.9, 0.6), energy = 5 })
  B.mesh(4, Vector3(x, 20.5, z), { top = 0.05, bottom = 1.8, height = 1.2, tex = "rusty_metal_02" })
  B.block(Vector3(x, 2, z), Vector3(5.2, 4, 5.2), { invisible = true })
  W.obstacles[#W.obstacles + 1] = { x = x, z = z, r = 3.6 }
  B.mesh(1, Vector3(x, 1.1, z + 3.22), { size = Vector3(1.1, 2.2, 0.15), tex = "brown_planks_03" })
  local beam = Node.new("SpotLight3D")
  beam.position = Vector3(x, 19, z)
  beam.spot_range = 60
  beam.spot_angle = 9
  beam.light_energy = 40
  beam.light_color = Color(1, 0.95, 0.75)
  beam.rotation = Vector3(-0.38, 0, 0)
  W.root:add_child(beam)
  W.beacon = beam
  B.mesh(5, Vector3(0, -0.25, -W.loc.radius - 45), { plane = Vector2(200, 90), color = Color(0.01, 0.03, 0.05), rough = 0.08, metal = 0.7 })
  house(-12, 2, 0.8, true, "white_bricks")
  B.prop("lifebuoy", -9, 4.2, 0.8, 1.2, false)
  for i = 1, 22 do local bx, bz = free_spot(8, W.loc.radius - 2) B.prop("boulder_01", bx, bz, math.random() * 6) end
  local snow = Node.new("GPUParticles3D")
  snow.amount = 600
  snow.lifetime = 6
  snow.position = Vector3(0, 9, 0)
  snow.emission_shape = 2
  snow.emission_box = Vector3(44, 1, 44)
  snow.gravity = Vector3(0.6, -1.2, 0.2)
  snow.initial_velocity_min = 0.1
  snow.initial_velocity_max = 0.5
  snow.scale_start = 0.035
  snow.scale_end = 0.035
  snow.color_start = Color(0.9, 0.93, 1, 0.9)
  snow.color_end = Color(0.9, 0.93, 1, 0.0)
  W.root:add_child(snow)
  W.snow = snow
end

SET.mine = function()
  local h = W.loc.height
  for i = 0, W.cols - 1 do
    for j = 0, W.rows - 1 do
      local c = W.center(i, j)
      for _, dx in ipairs({ -1.25, 1.25 }) do
        B.mesh(1, Vector3(c.x + dx, h / 2, c.z + 1.4), { size = Vector3(0.18, h, 0.18), tex = "brown_planks_03", color = Color(0.5, 0.4, 0.3) })
      end
      B.mesh(1, Vector3(c.x, h - 0.18, c.z + 1.4), { size = Vector3(2.9, 0.22, 0.22), tex = "brown_planks_03", color = Color(0.5, 0.4, 0.3) })
      for k = 1, 5 do
        B.mesh(10, Vector3(c.x + math.random() * 4 - 2, 0.05, c.z + math.random() * 4 - 2),
          { radius = 0.1 + math.random() * 0.25, tex = "rock_face_03", yaw = math.random() * 6 })
      end
    end
  end
  for _, dx in ipairs({ -0.45, 0.45 }) do
    B.mesh(1, Vector3(W.door.x + dx, 0.04, -W.rows * W.cell / 2 + 6), { size = Vector3(0.08, 0.08, W.rows * W.cell + 10), tex = "rusty_metal_02" })
  end
end

SET.church = function()
  local h = W.loc.height
  local z = -W.rows * W.cell + 2.5
  B.block(Vector3(0, 0.25, z), Vector3(9, 0.5, 4), { tex = "medieval_blocks_06" })
  B.block(Vector3(0, 1.0, z - 0.5), Vector3(2.6, 1.0, 1.0), { tex = "marble_01", color = Color(0.5, 0.45, 0.4) })
  B.blood(0, z - 0.5, 1.6, 1.5, "pool")
  B.mesh(1, Vector3(0, 4.2, z - 1.8), { size = Vector3(0.4, 4.6, 0.25), tex = "brown_planks_03", color = Color(0.12, 0.08, 0.06) })
  B.mesh(1, Vector3(0, 3.3, z - 1.8), { size = Vector3(2.6, 0.4, 0.25), tex = "brown_planks_03", color = Color(0.12, 0.08, 0.06) })
  for _, x in ipairs({ -1.6, -1.0, 1.0, 1.6, -3.4, 3.4 }) do
    B.prop("wooden_candlestick", x, z + 0.3, 0, 0.5, false)
    B.mesh(2, Vector3(x, 0.93, z + 0.3), { radius = 0.025, height = 0.09, color = Color(1, 0.6, 0.2), glow = Color(1, 0.55, 0.15), energy = 6 })
  end
  B.light(Vector3(-2.5, 2.0, z + 1), Color(1.0, 0.55, 0.2), 4, 10, true)
  B.light(Vector3(2.5, 2.0, z + 1), Color(1.0, 0.55, 0.2), 4, 10, true)
  B.light(Vector3(0, h - 1, -W.rows * W.cell / 2), Color(0.35, 0.45, 1.0), 5, 18, false)
  for row = 2, 7 do
    for _, x in ipairs({ -3.2, 3.2 }) do
      B.prop("painted_wooden_bench", x + math.random() * 0.3, -row * 2.6, math.pi + math.random() * 0.3 - 0.15)
      B.prop("painted_wooden_bench", x + (x > 0 and 1.3 or -1.3), -row * 2.6, math.pi + math.random() * 0.3 - 0.15)
    end
  end
  for i = -1, 1, 2 do
    B.prop("gothic_statue", i * 8, z, i * 0.5)
    B.mesh(1, Vector3(i * (W.cols * W.cell / 2 - 0.14), 4.4, -W.rows * W.cell / 2), { size = Vector3(0.05, 2.8, 1.4), color = Color(0.3, 0.05, 0.05), glow = Color(0.45, 0.1, 0.12), energy = 1.5 })
  end
end

SET.steppe = function()
  for i, p in ipairs({ { -18, -14, 7 }, { 17, -18, 6 }, { -20, 12, 5 }, { 22, 8, 8 } }) do
    B.mesh(14, Vector3(p[1], 0, p[2]), { radius = p[3], height = p[3] * 0.55, tex = "brown_mud_leaves_01", color = Color(0.55, 0.5, 0.35), scale = 0.3 })
    W.obstacles[#W.obstacles + 1] = { x = p[1], z = p[2], r = p[3] * 0.85 }
    B.block(Vector3(p[1], p[3] * 0.15, p[2]), Vector3(p[3], p[3] * 0.3, p[3]), { invisible = true })
  end
  for i = 0, 11 do
    local a = i / 12 * 6.283
    B.prop("balbal", math.sin(a) * 9, -8 + math.cos(a) * 9, a)
  end
  B.prop("stone_fire_pit", 0, -8, 0)
  B.light(Vector3(0, 0.8, -8), Color(1.0, 0.45, 0.15), 4, 12, true)
  B.mesh(4, Vector3(11, 1.1, 14), { top = 3, bottom = 3, height = 2.2, tex = "painted_plaster_wall", color = Color(0.75, 0.7, 0.6) })
  B.mesh(4, Vector3(11, 2.8, 14), { top = 0.4, bottom = 3.2, height = 1.2, tex = "painted_plaster_wall", color = Color(0.6, 0.55, 0.45) })
  B.block(Vector3(11, 1.5, 14), Vector3(4.4, 3, 4.4), { invisible = true })
  W.obstacles[#W.obstacles + 1] = { x = 11, z = 14, r = 3.3 }
  for i = 1, 500 do
    local x, z = math.random() * 70 - 35, math.random() * 70 - 35
    B.mesh(4, Vector3(x, 0.18, z), { top = 0.002, bottom = 0.014, height = 0.25 + math.random() * 0.3, color = Color(0.35, 0.3, 0.14),
      rot = Vector3(math.random() * 0.6 - 0.3, 0, math.random() * 0.6 - 0.3), noshadow = true })
  end
end

------------------------------------------------------------ поиск пути
local function cell_of(p)
  local i = math.floor((p.x - W.x0) / W.cell)
  local j = math.floor(-p.z / W.cell)
  if p.z > 0 then return "yard" end
  return U.clamp(i, 0, W.cols - 1), U.clamp(j, 0, W.rows - 1)
end

-- ближайшая точка, куда идти, чтобы из from попасть в to
local function path_rooms(from, to)
  if W.loc.open_hall then return to end
  local fi, fj = cell_of(from)
  local ti, tj = cell_of(to)
  local door = W.door
  if fi == "yard" then
    if ti == "yard" then return to end
    if math.abs(from.x - door.x) < 0.5 and from.z < 1.2 then return Vector3(door.x, 0, -1.0) end
    return Vector3(door.x, 0, 0.9)
  end
  if ti == "yard" then
    if fi == W.start_cell[1] and fj == 0 then
      if math.abs(from.x - door.x) < 0.5 and from.z > -1.2 then return Vector3(door.x, 0, 1.0) end
      return Vector3(door.x, 0, -0.9)
    end
    ti, tj = W.start_cell[1], 0
  end
  if fi == ti and fj == tj then return to end
  -- поиск в ширину от цели
  local prev = { [ti .. "," .. tj] = true }
  local q, head = { { ti, tj } }, 1
  while head <= #q do
    local cur = q[head]
    head = head + 1
    for _, d in ipairs({ { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } }) do
      local i, j = cur[1] + d[1], cur[2] + d[2]
      local k = i .. "," .. j
      if not prev[k] and i >= 0 and i < W.cols and j >= 0 and j < W.rows and W.open(cur[1], cur[2], i, j) then
        prev[k] = cur
        q[#q + 1] = { i, j }
        if i == fi and j == fj then
          local a, b = W.center(fi, fj), W.center(cur[1], cur[2])
          local gate = (a + b) * 0.5
          if U.fdist(from, gate) < 0.7 then return gate + (b - a):normalized() * 1.2 end
          return gate
        end
      end
    end
  end
  return to
end

local function path_open(from, to)
  local dir, len = U.fdir(from, to)
  local look = math.min(len, 3.5)
  for _, o in ipairs(W.obstacles) do
    local ox, oz = o.x - from.x, o.z - from.z
    local t = ox * dir.x + oz * dir.z
    if t > 0 and t < look + o.r then
      local px, pz = ox - dir.x * t, oz - dir.z * t
      local d = math.sqrt(px * px + pz * pz)
      if d < o.r + 0.4 then
        -- обойти сбоку
        local side = (dir.x * oz - dir.z * ox) > 0 and -1 or 1
        local nx, nz = -dir.z * side, dir.x * side
        return Vector3(o.x + nx * (o.r + 0.9), from.y, o.z + nz * (o.r + 0.9))
      end
    end
  end
  return to
end

------------------------------------------------------------ сборка
function B.build(loc, root)
  W = { loc = loc, root = root, lights = {}, obstacles = {}, spawns = {}, props = {}, water = {} }
  local out = loc.kind == "outdoor"
  environment(loc, out)
  if out then
    W.path = path_open
    outdoor(loc)
  else
    W.path = path_rooms
    rooms(loc)
  end
  if SET[loc.set] then SET[loc.set]() end
  -- припасы
  W.pickups = {}
  local kinds = { "film", "film", "battery", "medkit", "ammo", "ammo" }
  local n = math.max(5, math.floor(#W.spawns / 3))
  for i = 1, n do
    local p = U.pick(W.spawns)
    local kind = kinds[(i - 1) % #kinds + 1]
    local x, z = p.x + math.random() * 1.6 - 0.8, p.z + math.random() * 1.6 - 0.8
    local col = kind == "film" and Color(1, 0.8, 0.2) or kind == "battery" and Color(0.3, 0.8, 1) or kind == "medkit" and Color(1, 0.25, 0.2) or Color(0.6, 1, 0.5)
    local m = B.mesh(1, Vector3(x, 0.14, z), { size = kind == "medkit" and Vector3(0.34, 0.2, 0.24) or Vector3(0.18, 0.2, 0.14), color = col, glow = col, energy = 1.1, yaw = math.random() * 3 })
    W.pickups[#W.pickups + 1] = { kind = kind, node = m, pos = Vector3(x, 0.14, z) }
  end
  return W
end

-- пустой «мир», чтобы строить декорации для меню
function B.attach(root)
  W = { root = root, lights = {}, obstacles = {}, spawns = {}, props = {}, water = {} }
  return W
end

function B.animate_current(dt) B.animate(W, dt) end

-- мерцание ламп, маяк, снег
function B.animate(world, dt, dim)
  for _, l in ipairs(world.lights) do
    local e = l.base
    if l.flicker then
      l.t = l.t + dt
      local v = math.sin(l.t * 13) * math.sin(l.t * 31.7) * math.sin(l.t * 3.1)
      if v > 0.55 then e = e * 0.12 elseif v < -0.3 then e = e * 1.15 end
    end
    l.node.light_energy = e * (dim or 1)
  end
  if world.beacon then world.beacon.rotation = Vector3(-0.38, (world.t or 0) * 0.7, 0) end
  world.t = (world.t or 0) + dt
end

return B
