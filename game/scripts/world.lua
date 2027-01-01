-- Мир: высота земли, препятствия, проверка прямой видимости.
local W = {}
local floor, sqrt, max, min = math.floor, math.sqrt, math.max, math.min
local H, N, h0, hk, half, cell = nil, 513, 0, 1, 640, 2.5
local grid = {}
W.LIMIT, W.VIEW = 409, 406      -- граница поля боя и край миникарты (у каждой локации свои)
W.CEIL = 78         -- потолок полёта над местностью базы

function W.load(id)
  if W.id == id then return W.map end
  local d = require("res://maps/" .. id .. "_data.lua")
  W.id, W.map, N, h0, hk = id, d, d.hn, d.h0, d.hk
  W.LIMIT, W.VIEW = d.limit or 292, d.view or 290; half = d.size / 2; cell = d.size / (N - 1)
  local ix = {}
  for i = 1, #d.alph do ix[d.alph:byte(i)] = i - 1 end
  H = {}
  local s, byte, k = d.h, string.byte, 0
  for i = 1, #s, 8 do                                   -- по четыре значения: заметно быстрее
    local a, b, c, e, f, g, m, n = byte(s, i, i + 7)
    H[k + 1] = h0 + (ix[a] * 90 + ix[b]) * hk
    if c then H[k + 2] = h0 + (ix[c] * 90 + ix[e]) * hk end
    if f then H[k + 3] = h0 + (ix[f] * 90 + ix[g]) * hk end
    if m then H[k + 4] = h0 + (ix[m] * 90 + ix[n]) * hk end
    k = k + 4
  end
  grid = {}
  for _, o in ipairs(d.obs) do W.add_obs(o[1], o[2], o[3], o[4], o[5]) end
  return d
end

function W.add_obs(x, z, r, y0, y1)
  local o = {x, z, r, y0, y1}
  for i = floor((x - r - 3) / 8), floor((x + r + 3) / 8) do
    for j = floor((z - r - 3) / 8), floor((z + r + 3) / 8) do
      local k = i * 4096 + j; local g = grid[k]
      if not g then g = {}; grid[k] = g end
      g[#g + 1] = o
    end
  end
  return o
end

function W.del_obs(o) o[3] = -99 end

function W.height(x, z)
  local fx, fz = (x + half) / cell, (z + half) / cell
  if fx < 0 then fx = 0 elseif fx > N - 1.001 then fx = N - 1.001 end
  if fz < 0 then fz = 0 elseif fz > N - 1.001 then fz = N - 1.001 end
  local i, j = floor(fx), floor(fz); local u, v = fx - i, fz - j; local p = j * N + i + 1
  return (H[p] * (1 - u) + H[p + 1] * u) * (1 - v) + (H[p + N] * (1 - u) + H[p + N + 1] * u) * v
end

-- земля или гладь воды: ниже этого летать нельзя, можно только нырять
function W.floor(x, z) return max(W.height(x, z), 0) end

function W.normal(x, z)
  local e = 1.5
  local a, b = W.height(x - e, z) - W.height(x + e, z), W.height(x, z - e) - W.height(x, z + e)
  local l = sqrt(a * a + 4 * e * e + b * b); return a / l, 2 * e / l, b / l
end

-- Столкновение птицы-шара радиуса r. dive — птица умеет нырять: вода её не держит. Возвращает новое место и нормаль удара (или nil).
function W.collide(x, y, z, r, dive)
  local nx, ny, nz
  local f = W.height(x, z); if f < 0 and not dive then f = 0 end; f = f + r * .7 + .35
  if y < f then y = f; nx, ny, nz = W.normal(x, z) end
  local g = grid[floor(x / 8) * 4096 + floor(z / 8)]
  if g then
    for i = 1, #g do
      local o = g[i]; local dx, dz, R = x - o[1], z - o[2], o[3] + r
      if y < o[5] + r and y > o[4] - r then
        local d2 = dx * dx + dz * dz
        if d2 < R * R then
          local top = o[5] + r - y
          local d = sqrt(d2)
          if top < R - d and o[3] > 1.2 then y = o[5] + r; nx, ny, nz = 0, 1, 0
          else
            if d < .01 then dx, dz, d = 1, 0, 1 end
            nx, ny, nz = dx / d, 0, dz / d; x, z = o[1] + nx * R, o[2] + nz * R
          end
        end
      end
    end
  end
  local L = W.LIMIT
  if x > L then x = L; nx, ny, nz = -1, 0, 0 elseif x < -L then x = -L; nx, ny, nz = 1, 0, 0 end
  if z > L then z = L; nx, ny, nz = 0, 0, -1 elseif z < -L then z = -L; nx, ny, nz = 0, 0, 1 end
  return x, y, z, nx, ny, nz
end

-- Видно ли одно место из другого: рельеф не загораживает
function W.clear(x1, y1, z1, x2, y2, z2)
  local dx, dy, dz = x2 - x1, y2 - y1, z2 - z1; local d = sqrt(dx * dx + dz * dz); local n = floor(d / 5)
  for i = 1, n - 1 do
    local t = i / n
    if W.height(x1 + dx * t, z1 + dz * t) > y1 + dy * t + .3 then return false end
  end
  return true
end

return W
