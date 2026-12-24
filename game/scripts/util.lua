-- Общие помощники: звук, сетка проходимости, свет, поиск пути
local D = load("res://scripts/level_data.lua")
local U = { D = D, V = Vector3 }
local G
local C, X0, Z0, NX, NZ = D.C, D.X0, D.Z0, D.NX, D.NZ
local floor, sqrt, abs = math.floor, math.sqrt, math.abs
local cells, closed, high = {}, {}, {}

function U.init(g)
  G = g; closed = {}
  for i = 1, NZ do local r = D.grid[i]; for j = 1, NX do cells[(i - 1) * NX + j] = r:byte(j) end end
  U.p3, U.p2, U.i3, U.i2 = {}, {}, 1, 1
  for i = 1, 26 do local a = AudioStreamPlayer3D.new(); a.unit_size = 3; a.max_distance = 45; G.root:add_child(a); U.p3[i] = a end
  for i = 1, 10 do local a = AudioStreamPlayer.new(); G.root:add_child(a); U.p2[i] = a end
  U.loops = {}
end
local function db(v) return v <= 0.001 and -80 or 20 * math.log(v, 10) end
U.db = db
-- звук в точке; vol 0..1, pitch с небольшим разбросом
function U.snd(name, pos, vol, pitch)
  local a = U.p3[U.i3]; U.i3 = U.i3 % #U.p3 + 1
  a:stop(); a.stream = "res://sfx/" .. name .. ".flac"; a.position = pos; a.volume_db = db((vol or 1) * G.vol); a.pitch_scale = (pitch or 1) * randf_range(.94, 1.06); a:play()
  return a
end
function U.ui(name, vol, pitch)
  local a = U.p2[U.i2]; U.i2 = U.i2 % #U.p2 + 1
  a:stop(); a.stream = "res://sfx/" .. name .. ".flac"; a.volume_db = db((vol or 1) * G.vol); a.pitch_scale = pitch or 1; a:play()
  return a
end
-- петли с плавной громкостью: U.loop("chase", 0.8)
function U.loop(name, v)
  local l = U.loops[name]
  if not l then
    if v <= 0 then return end
    local a = AudioStreamPlayer.new(); a.stream = "res://sfx/" .. name .. ".flac"; a.loop = true; a.volume_db = -80; G.root:add_child(a); a:play(); l = { a = a, v = 0 }; U.loops[name] = l
  end
  l.to = v
end
function U.loops_step(dt)
  for k, l in pairs(U.loops) do
    if l.v ~= l.to then l.v = move_toward(l.v, l.to, dt * (l.to > l.v and .9 or .45)); l.a.volume_db = db(l.v * G.vol) end
  end
end
function U.pick(...) local t = { ... }; return t[randi_range(1, #t)] end

-- ---------- сетка ----------
local function cell(x, z) return floor((z - Z0) / C) * NX + floor((x - X0) / C) + 1 end
U.cell = cell
local function pos(k) local i = floor((k - 1) / NX); return X0 + ((k - 1) - i * NX + .5) * C, Z0 + (i + .5) * C end
local function free(k) return cells[k] == 46 and not closed[k] end
U.free = function(x, z) return free(cell(x, z)) end
function U.close(x0, z0, x1, z1, v) for z = z0 + .1, z1 - .1, .25 do for x = x0 + .1, x1 - .1, .25 do closed[cell(x, z)] = v or nil end end end
function U.wall(x, z) local k = cell(x, z); return cells[k] == 35 or closed[k] end
-- ближайшая свободная клетка
function U.near(x, z)
  local k = cell(x, z); if free(k) then return k end
  local best, bd
  for a = -5, 5 do for b = -5, 5 do local q = k + a * NX + b; if free(q) then local px, pz = pos(q); local d = (px - x) ^ 2 + (pz - z) ^ 2; if not bd or d < bd then best, bd = q, d end end end end
  return best
end
local DIRS = { { 1, 1 }, { -1, 1 }, { NX, 1 }, { -NX, 1 }, { NX + 1, 1.414 }, { NX - 1, 1.414 }, { -NX + 1, 1.414 }, { -NX - 1, 1.414 } }
-- A*; возвращает список точек {x,z} или nil
function U.path(x0, z0, x1, z1, limit)
  local s, e = U.near(x0, z0), U.near(x1, z1); if not s or not e then return nil end
  local ex, ez = pos(e); local g, from, done, heap, n = { [s] = 0 }, {}, {}, { { 0, s } }, 1; local count = 0; limit = limit or 5000
  while n > 0 do
    local top = heap[1]; heap[1] = heap[n]; heap[n] = nil; n = n - 1
    local i = 1; while true do local l = i * 2; if l > n then break end; if l < n and heap[l + 1][1] < heap[l][1] then l = l + 1 end; if heap[l][1] < heap[i][1] then heap[l], heap[i] = heap[i], heap[l]; i = l else break end end
    local k = top[2]
    if k == e then
      local r = {}; while k do local px, pz = pos(k); table.insert(r, 1, { px, pz }); k = from[k] end
      -- спрямление: убираем точки, между которыми свободно
      local o, a = { r[1] }, 1
      while a < #r do local b = #r; while b > a + 1 and not U.clear(r[a][1], r[a][2], r[b][1], r[b][2]) do b = b - 1 end; o[#o + 1] = r[b]; a = b end
      return o, g[e] * C
    end
    if not done[k] then
      done[k] = true; count = count + 1; if count > limit then return nil end
      for d = 1, 8 do
        local v = DIRS[d]; local q = k + v[1]
        if free(q) and not done[q] then
          local ok = true; if d > 4 then local dz = v[1] > 0 and NX or -NX; ok = free(k + dz) and free(k + v[1] - dz) end
          if ok then
            local c = g[k] + v[2]
            if not g[q] or c < g[q] then
              g[q] = c; from[q] = k; local px, pz = pos(q); n = n + 1; heap[n] = { c + sqrt((px - ex) ^ 2 + (pz - ez) ^ 2) / C, q }
              local j = n; while j > 1 do local p = floor(j / 2); if heap[j][1] < heap[p][1] then heap[j], heap[p] = heap[p], heap[j]; j = p else break end end
            end
          end
        end
      end
    end
  end
  return nil
end
-- можно ли пройти по прямой (с запасом на плечи)
function U.clear(ax, az, bx, bz)
  local dx, dz = bx - ax, bz - az; local l = sqrt(dx * dx + dz * dz); if l < .01 then return true end
  local nx, nz = -dz / l * .22, dx / l * .22
  for i = 0, l, .2 do local x, z = ax + dx * i / l, az + dz * i / l; if not free(cell(x + nx, z + nz)) or not free(cell(x - nx, z - nz)) then return false end end
  return true
end
-- прямая видимость сквозь стены и двери (сетка) и высокую мебель (физика)
function U.see(a, b, ex)
  local dx, dz = b.x - a.x, b.z - a.z; local l = sqrt(dx * dx + dz * dz)
  for i = 0, l, .24 do if U.wall(a.x + dx * i / math.max(l, .01), a.z + dz * i / math.max(l, .01)) then return false end end
  local h = Physics.raycast(a, b, ex or G.chars); return h == nil
end
-- ---------- свет ----------
function U.lamps_init()
  U.lamps = {}
  for i, l in ipairs(D.lamps) do
    U.lamps[i] = { n = G.root:get_node("Lights/" .. l[1]), x = l[2], y = l[3], z = l[4], e = l[5], r = l[6], f = l[7], spot = l[8] == 2, sh = l[9], k = 1, on = true, ph = i * 7.3 }
  end
end
-- мерцание, выключение дальних ламп, тени у ближайших
function U.lamps_step(dt, p, t)
  for _, l in ipairs(D.em) do local v = (l[2] - p.x) ^ 2 + (l[3] - p.z) ^ 2 < 260; if v ~= l.v then l.v = v; G.root:get_node("Lights/" .. l[1]).visible = v end end
  local near = {}
  for i, l in ipairs(U.lamps) do
    local d = sqrt((l.x - p.x) ^ 2 + (l.z - p.z) ^ 2); l.d = d
    local vis = l.on and d < 27; local k = 1
    if l.f > 0 then
      local s = math.sin(t * 13.1 + l.ph) * math.sin(t * 7.7 + l.ph * 2) * math.sin(t * 2.3 + l.ph * 3)
      if s > .62 - l.f * .5 then k = .12 + .5 * randf() end
      if l.f >= .75 then local c = (t * .23 + l.ph) % 1; if c < .16 * l.f then k = k * .22 end end
    end
    l.k = l.on and k or 0
    if l.vis ~= vis then l.vis = vis; l.n.visible = vis end
    if vis then l.n.light_energy = l.e * k * 1.55; near[#near + 1] = l end
  end
  table.sort(near, function(a, b) return a.d < b.d end)
  local c = 0
  for _, l in ipairs(near) do local s = l.sh and c < 3 and l.d < 17; if s then c = c + 1 end; if l.s ~= s then l.s = s; l.n.shadow_enabled = s end end
end
-- освещённость точки: 0 — тьма, 1 — под лампой
function U.light(p)
  local s = 0
  for _, l in ipairs(U.lamps) do
    if l.vis and l.on then
      local dx, dy, dz = p.x - l.x, p.y - l.y, p.z - l.z; local d = sqrt(dx * dx + dy * dy + dz * dz)
      if d < l.r then
        local a = l.e * (1 - d / l.r) ^ 2 / math.max(d * d, .6)
        if l.spot then a = a * smoothstep(math.cos(math.rad(62)), math.cos(math.rad(38)), -dy / d) end
        if a > .02 and U.see(Vector3(l.x, math.min(l.y, 2.6), l.z), p) then s = s + a * (l.f >= .75 and .8 or 1) end
      end
    end
  end
  return s
end
function U.yaw_to(ax, az, bx, bz) return math.atan(bx - ax, bz - az) end
function U.ang(a, b) return abs((a - b + math.pi) % (2 * math.pi) - math.pi) end
return U
