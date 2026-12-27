-- Уровень: коллайдеры, движущиеся части, предметы, враги и «строитель» секций.
local U = require("res://scripts/util.lua")
local TAU = U.TAU

local CELL = 16
local BOXES = { { 3, 3 }, { 4, 4 }, { 5, 5 }, { 6, 6 }, { 8, 8 }, { 10, 10 }, { 12, 12 }, { 4, 10 }, { 6, 12 }, { 8, 16 }, { 3, 8 }, { 10, 20 }, { 16, 16 } }
local ROUND_NAMES = { [1.2] = "1_2", [1.8] = "1_8", [2.5] = "2_5", [4] = "4", [15] = "15", [22] = "22" }

local World = {}
World.__index = World

function World.new(parent, theme, seed)
  local w = setmetatable({}, World)
  w.theme = theme
  w.root = U.node(parent)
  w.rand = U.rng(seed or 12345)
  w.cells, w.dynamic, w.all = {}, {}, {}
  w.ents, w.chunks, w.path, w.checkpoints = {}, {}, {}, {}
  w.sparkTotal, w.fireflyTotal, w.pageTotal = 0, 0, 0
  w.cx, w.cy, w.cz, w.h = 0, 0, 0, 0
  w.killY = -9
  w.minY = 0
  w.time = 0
  w.stamp = 0
  return w
end

function World:destroy()
  self.root:queue_free()
end

-- ───────────── коллайдеры ─────────────
function World:insert(c)
  local r = c.r or math.sqrt(c.hx * c.hx + c.hz * c.hz)
  for i = math.floor((c.x - r) / CELL), math.floor((c.x + r) / CELL) do
    for j = math.floor((c.z - r) / CELL), math.floor((c.z + r) / CELL) do
      local k = i * 10000 + j
      local cell = self.cells[k]
      if not cell then cell = {} self.cells[k] = cell end
      cell[#cell + 1] = c
    end
  end
end

-- o: {x, y (верх), z, hx, hz | r, h (толщина), yaw, dynamic}
function World:collider(o)
  local h = o.h or 1
  local c = {
    x = o.x, y = o.y - h / 2, z = o.z, hy = h / 2, hx = o.hx, hz = o.hz, r = o.r,
    c = math.cos(o.yaw or 0), s = math.sin(o.yaw or 0), on = true, dx = 0, dy = 0, dz = 0, dynamic = o.dynamic,
    onStand = o.onStand, onPound = o.onPound, bounce = o.bounce, ghost = o.ghost, stamp = 0, vert = o.vert,
  }
  self.all[#self.all + 1] = c
  if o.dynamic then self.dynamic[#self.dynamic + 1] = c else self:insert(c) end
  return c
end

local near = {}
function World:query(x, z, radius)
  self.stamp = self.stamp + 1
  local st, n = self.stamp, 0
  for i = math.floor((x - radius) / CELL), math.floor((x + radius) / CELL) do
    for j = math.floor((z - radius) / CELL), math.floor((z + radius) / CELL) do
      local cell = self.cells[i * 10000 + j]
      if cell then
        for k = 1, #cell do
          local c = cell[k]
          if c.on and c.stamp ~= st then c.stamp = st n = n + 1 near[n] = c end
        end
      end
    end
  end
  for k = 1, #self.dynamic do
    local c = self.dynamic[k]
    if c.on then n = n + 1 near[n] = c end
  end
  for k = #near, n + 1, -1 do near[k] = nil end
  return near, n
end

-- ближайшая точка подошвы коллайдера к (px,pz): расстояние и направление выталкивания
function World.footprint(c, px, pz)
  local dx, dz = px - c.x, pz - c.z
  if c.r then
    local d = math.sqrt(dx * dx + dz * dz)
    if d < 1e-6 then return -c.r, 1, 0 end
    return d - c.r, dx / d, dz / d
  end
  local lx, lz = c.c * dx - c.s * dz, c.s * dx + c.c * dz
  local ax, az = math.abs(lx) - c.hx, math.abs(lz) - c.hz
  local nx, nz, d
  if ax > 0 or az > 0 then
    local ex, ez = math.max(ax, 0), math.max(az, 0)
    d = math.sqrt(ex * ex + ez * ez)
    nx, nz = ex / d * (lx < 0 and -1 or 1), ez / d * (lz < 0 and -1 or 1)
  elseif ax > az then
    d, nx, nz = ax, lx < 0 and -1 or 1, 0
  else
    d, nx, nz = az, 0, lz < 0 and -1 or 1
  end
  return d, c.c * nx + c.s * nz, -c.s * nx + c.c * nz
end

-- высота поверхности под точкой (не выше y + up)
function World:groundAt(x, y, z, up)
  local list, n = self:query(x, z, 1)
  local best, bc
  for i = 1, n do
    local c = list[i]
    local top = c.y + c.hy
    if top <= y + (up or 0.1) and (not best or top > best) and World.footprint(c, x, z) < 0.05 then best, bc = top, c end
  end
  return best, bc
end

-- ───────────── куски для культинга ─────────────
function World:chunk(x, z)
  local i, j = math.floor(x / 32), math.floor(z / 32)
  local k = i * 10000 + j
  local ch = self.chunks[k]
  if not ch then
    ch = { node = U.node(self.root), x = (i + 0.5) * 32, z = (j + 0.5) * 32, on = true }
    self.chunks[k] = ch
  end
  return ch.node
end

function World:cull(x, z)
  local far = self.viewDist or 100
  for _, ch in pairs(self.chunks) do
    local d = U.dist2(x, z, ch.x, ch.z)
    local on = d < far
    if on ~= ch.on then ch.on = on ch.node.visible = on end
  end
end

-- ───────────── курсор ─────────────
function World:dir() return math.sin(self.h), -math.cos(self.h) end
function World:right() return math.cos(self.h), math.sin(self.h) end
function World:at(s, side, up)
  local fx, fz = self:dir()
  local rx, rz = self:right()
  return self.cx + fx * s + rx * (side or 0), self.cy + (up or 0), self.cz + fz * s + rz * (side or 0)
end
function World:yaw() return -self.h end

function World:advance(s, up, side)
  self.cx, self.cy, self.cz = self:at(s, side, up)
  if self.cy - 9 < self.killY then self.killY = self.cy - 9 end
end

function World:turn(deg) self.h = self.h + math.rad(deg) end

-- точка пути: подсказка камере и автопроверке уровней
function World:way(x, y, z, act, extra)
  local p = extra or {}
  p.x, p.y, p.z, p.h, p.act = x, y, z, self.h, act or "walk"
  self.path[#self.path + 1] = p
  return p
end

-- убрать точки пути, лежащие дальше устройства (пушки, рельса, гриба), которое уносит игрока
function World:trimWays(x, z, margin)
  local fx, fz = self:dir()
  while #self.path > 0 do
    local p = self.path[#self.path]
    local ahead = (p.x - x) * fx + (p.z - z) * fz
    if ahead > -margin and math.abs(p.x - x) + math.abs(p.z - z) < 14 and p.act == "walk" then table.remove(self.path) else break end
  end
end

function World:wayAt(s, side, up, act, extra)
  local x, y, z = self:at(s, side, up)
  return self:way(x, y, z, act, extra)
end

-- ───────────── острова и декор ─────────────
local function pickBox(w, l)
  local best, bd
  for _, b in ipairs(BOXES) do
    if b[1] == w and b[2] == l then return b end
    local d = math.abs(b[1] - w) + math.abs(b[2] - l)
    if not bd or d < bd then best, bd = b, d end
  end
  return best
end

-- прямоугольный остров: центр в (x,z), верх на y
function World:island(x, y, z, w, l, yaw, noDecor)
  local b = pickBox(w, l)
  w, l = b[1], b[2]
  local ch = self:chunk(x, z)
  U.model(ch, "isl_" .. self.theme.key .. "_" .. w .. "x" .. l, x, y, z, nil, nil, nil, yaw or 0)
  local c = self:collider({ x = x, y = y, z = z, hx = w / 2, hz = l / 2, h = math.min(1.0 + math.min(w, l) * 0.2, 2.6), yaw = yaw or 0 })
  if not noDecor then self:decorate(ch, x, y, z, w / 2, l / 2, yaw or 0, c) end
  return c
end

function World:round(x, y, z, r, noDecor)
  local ch = self:chunk(x, z)
  U.model(ch, "isl_" .. self.theme.key .. "_r" .. ROUND_NAMES[r], x, y, z, nil, nil, nil, self.rand(0, TAU))
  local c = self:collider({ x = x, y = y, z = z, r = r, h = math.min(1.0 + r * 0.4, 2.6) })
  if not noDecor and r >= 2.5 then self:decorate(ch, x, y, z, r * 0.7, r * 0.7, 0, c, r) end
  return c
end

local function pick(rand, list) return list[1 + math.floor(rand() * #list) % #list] end

-- растения по краям острова: середина остаётся свободной для игры
function World:decorate(ch, x, y, z, hx, hz, yaw, col, roundR)
  local rand, th = self.rand, self.theme
  local cs, sn = math.cos(yaw), math.sin(yaw)
  local area = hx * hz * 4
  local function spot(inset)
    local lx, lz
    if roundR then
      local a = rand(0, TAU)
      lx, lz = math.cos(a) * (roundR - inset), math.sin(a) * (roundR - inset)
    elseif rand() < 0.75 then
      lx, lz = (rand() < 0.5 and -1 or 1) * (hx - inset - rand(0, 0.5)), rand(-hz + 0.5, hz - 0.5)
    else
      lx, lz = rand(-hx + 0.5, hx - 0.5), (rand() < 0.5 and -1 or 1) * (hz - inset - rand(0, 0.3))
    end
    return x + cs * lx + sn * lz, z - sn * lx + cs * lz
  end
  local plants = math.min(math.floor(area / 16) + 1, 9)
  for _ = 1, plants do
    local px, pz = spot(0.5)
    local kind = pick(rand, th.plants)
    if kind == "fern_02" then U.ph(ch, kind, px, y - 0.02, pz, rand(0.9, 1.3), rand(0, TAU))
    elseif kind == "periwinkle_plant" then U.ph(ch, kind, px, y, pz, rand(1.6, 2.4), rand(0, TAU))
    elseif kind == "nettle_plant" then U.ph(ch, kind, px, y, pz, rand(2.2, 3), rand(0, TAU))
    elseif kind == "flower_ursinia" then U.ph(ch, kind, px, y, pz, rand(1.8, 2.6), rand(0, TAU))
    elseif kind == "weed_plant_02" then U.ph(ch, kind, px, y, pz, rand(2, 3), rand(0, TAU))
    elseif kind == "mush_glow" then U.model(ch, kind, px, y, pz, rand(0.4, 1.1), nil, nil, rand(0, TAU))
    else U.model(ch, kind, px, y - 0.1, pz, rand(0.28, 0.5), nil, nil, rand(0, TAU)) end
  end
  if area >= 30 then
    for _ = 1, math.min(3, math.floor(area / 45)) do
      local px, pz = spot(0.2)
      U.ph(ch, rand() < 0.5 and "rock_07" or "rock_09", px, y - 0.1, pz, rand(2.5, 4.5), rand(0, TAU))
    end
  end
  if th.grass and area >= 16 and not roundR then
    for side = -1, 1, 2 do
      if rand() < 0.75 then
        local g = Grass3D.new("grass")
        local gw = math.min(hx * 0.45, 2)
        local lx = side * (hx - gw / 2 - 0.25)
        g.position = Vector3(x + cs * lx, y, z - sn * lx)
        g.rotation = Vector3(0, yaw, 0)
        g.size = Vector2(gw, hz * 1.7)
        g.density = 22
        g.blade_height = 0.24
        g.blade_width = 0.05
        g.color_base = th.grassBase
        g.color_tip = th.grassTip
        g.flowers = 0.035
        g.flower_color = th.flower
        ch:add_child(g)
      end
    end
  end
end

-- фон вдоль пути: стволы, кроны, лианы, гигантские цветы, горы
function World:scenery(keepOut)
  local rand, th = self.rand, self.theme
  local acc, sideFlip = 0, 1
  local low = self.killY
  local function clear(x, z, r)
    if keepOut and x * x + z * z < keepOut * keepOut then return false end
    for i = 1, #self.path do
      local p = self.path[i]
      if U.dist2(x, z, p.x, p.z) < r then return false end
    end
    return true
  end
  local px, pz = self.path[1].x, self.path[1].z
  for i = 1, #self.path do
    local p = self.path[i]
    acc = acc + U.dist2(px, pz, p.x, p.z)
    px, pz = p.x, p.z
    if acc > 9 or i == 1 then
      acc = 0
      local rx, rz = math.cos(p.h), math.sin(p.h)
      for side = -1, 1, 2 do
        local off = rand(13, 26) * side
        local x, z = p.x + rx * off + rand(-4, 4), p.z + rz * off + rand(-4, 4)
        if clear(x, z, 10) then
          local ch = self:chunk(x, z)
          if rand() < 0.62 then
            local k = math.floor(rand(0, 2.999))
            local s = rand(0.7, 1.2)
            U.model(ch, "trunk" .. k, x, low - 3, z, s, s, s, rand(0, TAU))
            local top = low - 3 + ({ 34, 40, 26 })[k + 1] * s
            U.model(ch, "canopy" .. math.floor(rand(0, 2.999)), x + rand(-1, 1), top - 1, z + rand(-1, 1), rand(1.1, 1.7), nil, nil, rand(0, TAU))
            if rand() < 0.55 then U.model(ch, "canopy" .. math.floor(rand(0, 2.999)), x + rand(-3, 3), p.y + rand(-6, -2), z + rand(-3, 3), rand(0.7, 1), nil, nil, rand(0, TAU)) end
          else
            U.ph(ch, "rock_moss_set_01", x, low - 0.6, z, rand(1, 1.9), rand(0, TAU))
            U.model(ch, pick(rand, th.big), x + rand(-2, 2), low + 0.2, z + rand(-2, 2), rand(1.3, 2.4), nil, nil, rand(0, TAU))
          end
        end
        -- подлесок у самой воды
        local o2 = rand(8, 13) * side
        local x2, z2 = p.x + rx * o2 + rand(-3, 3), p.z + rz * o2 + rand(-3, 3)
        if clear(x2, z2, 7) then
          local ch = self:chunk(x2, z2)
          U.model(ch, pick(rand, th.big), x2, low + 0.1, z2, rand(0.9, 1.7), nil, nil, rand(0, TAU))
          if rand() < 0.5 then U.model(ch, "lilypad", x2 + rand(-3, 3), low + 0.12, z2 + rand(-3, 3), rand(0.7, 1.4), nil, nil, rand(0, TAU)) end
        end
      end
      sideFlip = -sideFlip
      if rand() < 0.45 then
        local o = sideFlip * rand(5, 9)
        local x, z = p.x + rx * o, p.z + rz * o
        U.model(self:chunk(x, z), "hanging", x, p.y + rand(12, 16), z, rand(0.8, 1.2), nil, nil, rand(0, TAU))
      end
    end
  end
  -- горы на горизонте (всегда видны)
  local minx, maxx, minz, maxz = 1e9, -1e9, 1e9, -1e9
  for i = 1, #self.path do
    local p = self.path[i]
    minx, maxx, minz, maxz = math.min(minx, p.x), math.max(maxx, p.x), math.min(minz, p.z), math.max(maxz, p.z)
  end
  local mx, mz = (minx + maxx) / 2, (minz + maxz) / 2
  local R = math.max(maxx - minx, maxz - minz) / 2 + 110
  for i = 0, 11 do
    local a = i / 12 * TAU + rand(-0.2, 0.2)
    local s = rand(1, 2.2)
    U.model(self.root, "mountain" .. (i % 2), mx + math.cos(a) * R, low - 4, mz + math.sin(a) * R, s, s * rand(0.8, 1.3), s, rand(0, TAU))
  end
end

return World
