-- Деревня у подножия Древа: бабушка Мшанка, порталы в главы и камень испытаний.
local U = require("res://scripts/util.lua")
local TAU = U.TAU

local H = {}

local function sign(parent, x, y, z, text, size, color)
  local l = Label3D.new("sign")
  l.text = text
  l.font_size = size or 0.8
  l.font_color = color or Color(1, 0.96, 0.8)
  l.hide_occluded = false
  l.max_distance = 40
  l.position = Vector3(x, y, z)
  l.visible = not H.noSigns
  parent:add_child(l)
  return l
end

local PORTALS = {
  { -13.5, -1, "I · Заросли" }, { -8.5, -11, "II · Топи" }, { 8.5, -11, "III · Корни" }, { 13.5, -1, "IV · Крона" },
}

function H.build(w, ctx)
  H.noSigns = ctx.title
  local root = w.root
  w:round(0, 0, 0, 22, true)
  w.spawnX, w.spawnY, w.spawnZ, w.spawnH = 0, 0.1, 9, 0
  w.killY = -7
  local rand = w.rand

  -- Великое Древо позади деревни
  U.model(root, "trunk1", 0, -9, -30, 2.6, 1.15, 2.6)
  for i = 1, 9 do
    local a = i / 9 * TAU
    U.model(root, "canopy" .. (i % 3), math.cos(a) * 7, 30 + math.sin(i * 2.7) * 3, -30 + math.sin(a) * 6, 2.2, nil, nil, a)
  end
  w:collider({ x = 0, y = 20, z = -30, r = 6, h = 30 })
  -- осколки Сердца на Древе: по одному за каждого спасённого хранителя
  local gems = {}
  for i = 1, ctx.progress - 1 do gems[#gems + 1] = U.model(root, "heart_shard", 0, 9, -22.5, 2.4) end

  U.model(root, "hut", 0, 0, -13.5, 1.0)
  w:collider({ x = 0, y = 3, z = -13.5, r = 2.4, h = 3 })

  -- бабушка Мшанка
  local tx, tz = 3.2, -6
  local turtle = U.node(root, tx, 0, tz)
  U.model(turtle, "turtle_body", 0, 0, 0)
  local head = U.node(turtle, 0, 1.15, 1.55)
  U.model(head, "turtle_head", 0, 0, 0)
  w:collider({ x = tx, y = 1.6, z = tz, r = 1.25, h = 1.6 })
  sign(root, tx, 2.9, tz, "Бабушка Мшанка", 0.55, Color(0.85, 1, 0.6))

  -- порталы глав
  local portals = {}
  for ch, p in ipairs(PORTALS) do
    local x, z = p[1], p[2]
    local yaw = math.atan(-x, -z + 2)
    local open = ctx.chapterOpen(ch)
    U.model(root, "portal", x, 0, z, nil, nil, nil, yaw)
    local gem = U.model(root, "heart_gem", x, 1.9, z, open and 1.2 or 0.6)
    if not open then
      for i = -1, 1 do
        U.model(root, "thorns", x + math.cos(yaw) * i, 0, z - math.sin(yaw) * i, 1.1, 1.4, 1.1, i)
      end
      w:collider({ x = x, y = 2.5, z = z, hx = 1.7, hz = 0.5, h = 2.5, yaw = yaw })
    end
    sign(root, x, 5.0, z, p[3] .. (open and "" or "\nзакрыто"), 0.8, open and Color(1, 0.95, 0.7) or Color(0.7, 0.72, 0.75))
    portals[ch] = { x = x, z = z, open = open, gem = gem, armed = true }
  end

  -- камень испытаний
  local sx, sz = -9, 9
  U.model(root, "totem", sx, 0, sz, nil, nil, nil, math.atan(-sx, -sz))
  w:collider({ x = sx, y = 1.9, z = sz, r = 0.55, h = 1.9 })
  sign(root, sx, 2.9, sz, "Камень испытаний", 0.55)

  -- украшения по краю
  for i = 0, 27 do
    local a = i / 28 * TAU
    local x, z = math.cos(a) * 20, math.sin(a) * 20
    local free = true
    for _, p in ipairs(PORTALS) do if U.dist2(x, z, p[1], p[2]) < 6.5 then free = false end end
    if free and not (z > 14 and math.abs(x) < 6) then
      U.ph(root, i % 3 == 0 and "nettle_plant" or "fern_02", x, -0.02, z, i % 3 == 0 and 3 or 1.5, a)
      if i % 2 == 0 then U.model(root, w.theme.big[1 + i % #w.theme.big], x * 1.04, -0.2, z * 1.04, rand(0.4, 0.75), nil, nil, a) end
      if i % 7 == 3 then U.model(root, "torch", x * 0.92, 1.4, z * 0.92) end
    end
  end
  for i = 1, 14 do
    local a, r = rand(0, TAU), rand(9, 17)
    local x, z = math.cos(a) * r, math.sin(a) * r
    local free = U.dist2(x, z, tx, tz) > 4 and U.dist2(x, z, 0, 9) > 4
    for _, p in ipairs(PORTALS) do if U.dist2(x, z, p[1], p[2]) < 4 then free = false end end
    if free then
      local k = math.floor(rand(0, 3.999))
      if k == 0 then U.ph(root, "rock_07", x, -0.08, z, rand(2, 5), a)
      elseif k == 1 then U.ph(root, "flower_ursinia", x, 0, z, rand(1.6, 2.4), a)
      else U.ph(root, "periwinkle_plant", x, 0, z, rand(1.6, 2.6), a) end
    end
  end
  for side = -1, 1, 2 do
    local g = Grass3D.new("grass")
    g.position = Vector3(side * 7.5, 0, 2)
    g.size = Vector2(5, 14)
    g.density = 18
    g.blade_height = 0.24
    g.blade_width = 0.05
    g.color_base = w.theme.grassBase
    g.color_tip = w.theme.grassTip
    g.flowers = 0.05
    g.flower_color = w.theme.flower
    root:add_child(g)
  end

  -- спасённые светлячки кружат над поляной
  local flies = {}
  for i = 1, math.min(ctx.fireflies, 36) do flies[i] = U.model(root, "firefly", 0, 4, 0, 0.55) end

  -- путь для декораций вокруг
  for i = 0, 12 do
    local a = i / 12 * TAU
    local p = w:way(math.cos(a) * 19, 0, math.sin(a) * 19)
    p.h = a
  end
  w:scenery(31)
  w.path = {}

  w.hub = { ctx = ctx, portals = portals, head = head, turtle = turtle, tx = tx, tz = tz, sx = sx, sz = sz, flies = flies, gems = gems, near = nil }
end

function H.update(g, dt, interact)
  local w, p = g.world, g.player
  local h = w.hub
  if not h then return end
  local t = g.time
  for ch, pt in ipairs(h.portals) do
    pt.gem.rotation = Vector3(0, t * (pt.open and 2 or 0.4) + ch, 0)
    local d = U.dist2(p.x, p.z, pt.x, pt.z)
    if d > 2.8 then pt.armed = true end
    if pt.open and pt.armed and d < 1.4 and p.y < 2 then
      pt.armed = false
      g.sfx("chime")
      h.ctx.portal(ch)
      return
    end
  end
  local look = U.clamp(math.atan(p.x - h.tx, p.z - h.tz), -0.9, 0.9)
  h.head.rotation = Vector3(math.sin(t * 1.1) * 0.06, look, 0)
  h.turtle.scale = Vector3(1, 1 + math.sin(t * 1.6) * 0.015, 1)
  for i, n in ipairs(h.gems) do
    local a = t * 0.6 + i / math.max(1, #h.gems) * TAU
    n.position = Vector3(math.cos(a) * 4, 10 + math.sin(t + i) * 0.4, -26 + math.sin(a) * 4)
    n.rotation = Vector3(0, t * 2, 0)
  end
  for i, n in ipairs(h.flies) do
    local a = t * (0.15 + (i % 5) * 0.04) + i * 2.4
    local r = 5 + (i % 7) * 1.8
    n.position = Vector3(math.cos(a) * r, 3.2 + (i % 4) * 0.9 + math.sin(t * 2 + i) * 0.4, math.sin(a) * r - 3)
    n.rotation = Vector3(0, -a, 0)
  end

  local near = nil
  if U.dist2(p.x, p.z, h.tx, h.tz) < 3.2 then near = "turtle"
  elseif U.dist2(p.x, p.z, h.sx, h.sz) < 2.4 then near = "stone" end
  if near ~= h.near then
    h.near = near
    if near == "turtle" then g.hint("E — поговорить с бабушкой Мшанкой")
    elseif near == "stone" then g.hint("E — испытания (открываются за светлячков)") end
  end
  if interact and near == "turtle" then h.ctx.talk()
  elseif interact and near == "stone" then h.ctx.portal(0) end
end

return H
