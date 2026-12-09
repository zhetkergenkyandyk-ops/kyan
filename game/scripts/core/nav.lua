-- Навигация: граф точек (задаются уровнем) + A*. Рёбра строятся автоматически
-- лучами на высоте пояса (видимость между точками) и явными связями (лестницы).
local U = require("res://scripts/core/util.lua")

local N = {}
N.__index = N

function N.new()
  return setmetatable({ pts = {}, edges = {}, named = {}, built = false, links = {} }, N)
end

-- добавить точку; name — необязательное имя для сценариев
function N:add(pos, name)
  local i = #self.pts + 1
  self.pts[i] = pos
  self.edges[i] = {}
  if name then self.named[name] = i end
  return i
end

-- сетка точек внутри прямоугольника
function N:grid(x1, z1, x2, z2, y, step)
  step = step or 2.5
  local x = x1
  while x <= x2 + 0.01 do
    local z = z1
    while z <= z2 + 0.01 do
      self:add(Vector3(x, y, z))
      z = z + step
    end
    x = x + step
  end
end

function N:link(a, b)
  if type(a) == "string" then a = self.named[a] end
  if type(b) == "string" then b = self.named[b] end
  self.links[#self.links + 1] = { a, b }
end

local function connect(self, a, b)
  local d = self.pts[a]:distance_to(self.pts[b])
  self.edges[a][#self.edges[a] + 1] = { b, d }
  self.edges[b][#self.edges[b] + 1] = { a, d }
end

local function clear(p, q, h)
  local r = Physics.raycast(p + Vector3(0, h, 0), q + Vector3(0, h, 0))
  return r == nil
end

-- вызывать после того, как физика узнала о геометрии (первый кадр физики)
function N:build(maxd)
  maxd = maxd or 7
  local n = #self.pts
  local cnt = 0
  for i = 1, n do
    local p = self.pts[i]
    for j = i + 1, n do
      local q = self.pts[j]
      if math.abs(p.y - q.y) < 0.35 then
        local d = p:distance_to(q)
        if d <= maxd then
          -- три луча: пояс, колени и плечи (широкий проход)
          if clear(p, q, 0.9) and clear(p, q, 0.35) and clear(p, q, 1.6) then
            connect(self, i, j)
            cnt = cnt + 1
          end
        end
      end
    end
  end
  for _, l in ipairs(self.links) do
    if l[1] and l[2] then connect(self, l[1], l[2]); cnt = cnt + 1 end
  end
  self.built = true
  return cnt
end

function N:nearest(pos, need_clear)
  local best, bd = nil, 1e9
  for i, p in ipairs(self.pts) do
    local dy = math.abs(p.y - pos.y)
    if dy < 1.2 then
      local d = U.dist2d(p, pos) + dy * 3
      if d < bd and (not need_clear or clear(pos, p, 0.9)) then best, bd = i, d end
    end
  end
  if not best and need_clear then return self:nearest(pos, false) end
  return best, bd
end

-- A*: путь от позиции к позиции -> список Vector3
function N:path(from, to)
  local s = self:nearest(from, true)
  local g = self:nearest(to, true)
  if not s or not g then return { to } end
  if s == g then return { self.pts[g], to } end
  local open, came, gs, fs = { [s] = true }, {}, { [s] = 0 }, { [s] = self.pts[s]:distance_to(self.pts[g]) }
  local iter = 0
  while next(open) do
    iter = iter + 1
    if iter > 4000 then break end
    local cur, cf = nil, 1e18
    for k in pairs(open) do
      if fs[k] < cf then cur, cf = k, fs[k] end
    end
    if cur == g then
      local path = { to }
      local c = g
      while c do
        table.insert(path, 1, self.pts[c])
        c = came[c]
      end
      return path
    end
    open[cur] = nil
    for _, e in ipairs(self.edges[cur]) do
      local nb, w = e[1], e[2]
      local ng = gs[cur] + w
      if gs[nb] == nil or ng < gs[nb] then
        came[nb] = cur
        gs[nb] = ng
        fs[nb] = ng + self.pts[nb]:distance_to(self.pts[g])
        open[nb] = true
      end
    end
  end
  return { to }
end

return N
