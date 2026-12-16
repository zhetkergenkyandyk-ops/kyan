-- Навигация: граф точек из генератора уровня, A* с учётом запертых дверей, поиск ближайшего узла.
local U = require("scripts/lib/util")
local N = {}

local D, nodes, adj
local buckets = {}
local BS = 4.0
local locked = {}   -- id двери → true, пока заперта

local function bkey(ix, iz) return ix * 10007 + iz end

function N.init(data)
  D = data nodes = D.nodes adj = D.adj buckets = {} locked = {}
  for id, d in pairs(D.doors) do if d.kind ~= "open" then locked[id] = true end end
  for i, n in ipairs(nodes) do
    local k = bkey(math.floor(n[1] / BS), math.floor(n[2] / BS))
    local b = buckets[k] if not b then b = {} buckets[k] = b end
    b[#b + 1] = i
  end
end

function N.set_locked(id, v) locked[id] = v and true or nil end
function N.is_locked(id) return locked[id] == true end
function N.node(i) return nodes[i] end
function N.count() return #nodes end

-- ближайший узел (по возможности в той же комнате)
function N.nearest(x, z, room)
  local bx, bz = math.floor(x / BS), math.floor(z / BS)
  local best, bd, bestAny, bdAny = nil, 1e18, nil, 1e18
  for r = 0, 4 do
    for ix = bx - r, bx + r do
      for iz = bz - r, bz + r do
        if r == 0 or ix == bx - r or ix == bx + r or iz == bz - r or iz == bz + r then
          local b = buckets[bkey(ix, iz)]
          if b then
            for _, i in ipairs(b) do
              local n = nodes[i] local d = U.dist2(x, z, n[1], n[2])
              if d < bdAny then bdAny, bestAny = d, i end
              if (room == nil or n[3] == room) and d < bd then bd, best = d, i end
            end
          end
        end
      end
    end
    if best and r >= 1 then break end
  end
  return best or bestAny
end

-- случайный узел комнаты
function N.random_in(room)
  for _ = 1, 60 do
    local i = math.random(1, #nodes)
    if nodes[i][3] == room then return i end
  end
  return nil
end

-- A*: опции allow_locked (охрана с ключами), max_iter
function N.path(a, b, allow_locked)
  if not a or not b then return nil end
  if a == b then return {a} end
  local open = {a} local g = {[a] = 0} local came = {} local f = {[a] = 0} local closed = {}
  local bx, bz = nodes[b][1], nodes[b][2]
  local function h(i) local n = nodes[i] return math.sqrt(U.dist2(n[1], n[2], bx, bz)) end
  f[a] = h(a)
  local iter = 0
  while #open > 0 do
    iter = iter + 1 if iter > 4000 then return nil end
    -- извлечь минимум (бинарная куча)
    local cur = open[1] local last = table.remove(open)
    if #open > 0 then
      open[1] = last local i = 1
      while true do
        local l, r, m = i * 2, i * 2 + 1, i
        if l <= #open and f[open[l]] < f[open[m]] then m = l end
        if r <= #open and f[open[r]] < f[open[m]] then m = r end
        if m == i then break end
        open[i], open[m] = open[m], open[i] i = m
      end
    end
    if cur == b then
      local p = {b} while came[p[1]] do table.insert(p, 1, came[p[1]]) end
      return p
    end
    closed[cur] = true
    local nc = nodes[cur]
    for _, e in ipairs(adj[cur]) do
      local v, lk = e[1], e[2]
      if not closed[v] and (lk == nil or not locked[lk] or allow_locked == true or (type(allow_locked) == "table" and allow_locked[lk])) then
        local nv = nodes[v]
        local ng = g[cur] + math.sqrt(U.dist2(nc[1], nc[2], nv[1], nv[2]))
        if g[v] == nil or ng < g[v] then
          local fresh = g[v] == nil
          g[v] = ng came[v] = cur f[v] = ng + h(v)
          -- вставка/подъём в куче
          local idx
          if fresh then open[#open + 1] = v idx = #open
          else for k = 1, #open do if open[k] == v then idx = k break end end end
          while idx and idx > 1 do
            local p = idx // 2
            if f[open[p]] > f[open[idx]] then open[p], open[idx] = open[idx], open[p] idx = p else break end
          end
        end
      end
    end
  end
  return nil
end

-- путь в виде точек от (x, z) к (tx, tz)
function N.route(x, z, tx, tz, allow_locked)
  local a = N.nearest(x, z, U.room_at(D, x, z) and U.room_at(D, x, z).id)
  local b = N.nearest(tx, tz, U.room_at(D, tx, tz) and U.room_at(D, tx, tz).id)
  local p = N.path(a, b, allow_locked)
  if not p then return nil end
  local pts = {}
  for i, id in ipairs(p) do
    local n = nodes[id]
    -- первый узел пропускаем, если он позади (идём сразу ко второму)
    if not (i == 1 and #p > 1 and U.dist2(x, z, nodes[p[2]][1], nodes[p[2]][2]) < U.dist2(n[1], n[2], nodes[p[2]][1], nodes[p[2]][2])) then
      pts[#pts + 1] = {n[1], n[2]}
    end
  end
  pts[#pts + 1] = {tx, tz}
  return pts
end

return N
