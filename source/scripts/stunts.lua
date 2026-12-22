-- Трамплины и разлетающиеся предметы на любой трассе (ставятся при загрузке гонки по средней линии из data.lua).
-- Трамплин — стальной клин на одной полосе прямого участка: можно взлететь или объехать по второй полосе.
-- Конусы — рядами по краю дороги в поворотах, ящики и бочки — штабелями на обочине: всё это твёрдые тела, разлетается от удара.
local M = {}
local RL, RW, RH = 10.0, 4.0, 1.1          -- размеры клина (как в gen/stunt_models.py)

local function seed_of(id) local h = 7; for i = 1, #id do h = (h * 31 + id:byte(i)) % 2147483647 end; return h end
local function rnd(st) st.s = (st.s * 1103515245 + 12345) % 2147483648; return st.s / 2147483648 end

-- точка, направление и правая сторона на средней линии
local function frame(T, i)
  local n = #T.pts; local function P(k) local q = T.pts[(k - 1) % n + 1]; return Vector3(q[1], q[2], q[3]) end
  local p = P(i); local f = P(i + 2) - P(i - 2)
  local h = math.sqrt(f.x * f.x + f.z * f.z)
  local yaw = math.atan(f.x, f.z); local pitch = -math.atan(f.y, h)
  local r = Vector3(f.z / h, 0, -f.x / h) * -1     -- вправо по ходу (поворот вперёд на −90° вокруг Y)
  return p, yaw, pitch, r
end

local function maxcurv(T, i, a, b)
  local n = #T.curv; local m = 0
  for k = i + a, i + b do m = math.max(m, math.abs(T.curv[(k - 1) % n + 1] or 0)) end
  return m
end

-- места для трамплинов: длинные прямые, не у старта и не у финиша, не ближе 320 м друг к другу
local function ramp_spots(T, maxn)
  local n = #T.pts; local step = T.step; local out = {}
  local i = math.floor(260 / step)
  while i < n - math.floor(160 / step) and #out < maxn do
    if maxcurv(T, i, -math.floor(60 / step), math.floor(70 / step)) < 1 / 320 then
      local _, _, pitch = frame(T, i)
      if math.abs(pitch) < 0.06 then out[#out + 1] = i; i = i + math.floor(320 / step) end
    end
    i = i + 2
  end
  return out
end

local function model(parent, file, scale, pos)
  local m = MeshInstance3D.new(); m.mesh = 9; m.mesh_file = file
  if scale then m.scale = Vector3(scale, scale, scale) end
  if pos then m.position = pos end
  parent:add_child(m); return m
end

local function ramp(root, T, i, side)
  local p, yaw, pitch, r = frame(T, i)
  local off = side * math.max(0, T.width / 2 - RW / 2 - 0.5)
  local b = StaticBody3D.new(); b.friction = 0.9
  b.position = p + r * off + Vector3(0, -0.04, 0); b.rotation = Vector3(pitch, yaw, 0)
  root:add_child(b)
  local a = math.atan(RH, RL); local Lb = math.sqrt(RL * RL + RH * RH); local t = 0.8
  local cs = CollisionShape3D.new(); cs.shape = 0; cs.size = Vector3(RW, t, Lb)
  cs.position = Vector3(0, RH / 2 - t / 2 * math.cos(a), 0); cs.rotation = Vector3(-a, 0, 0)
  b:add_child(cs)
  model(b, "res://models/ramp.glb")
  return {p = p + r * off, idx = i, lat = off}
end

-- твёрдое тело-предмет; size — коробка коллизии (м), origin модели — у земли
local KINDS = {
  cone   = {file = "res://models/cone.glb", scale = 1.0, size = Vector3(0.36, 0.72, 0.36), mass = 4},
  barrel = {file = "res://models/Barrel_01.glb", scale = 1.15, size = Vector3(0.6, 1.0, 0.6), mass = 28},
  box    = {file = "res://models/cardboard_box_01.glb", scale = 1.8, size = Vector3(0.7, 0.6, 0.92), mass = 6},
  crate  = {file = "res://models/wooden_crate_01.glb", scale = 1.6, size = Vector3(1.3, 0.55, 0.64), mass = 16},
}
local function prop(root, kind, pos, yaw)
  local k = KINDS[kind]
  local b = RigidBody3D.new()
  b.mass = k.mass; b.friction = 0.7; b.bounce = 0.2; b.linear_damp = 0.15; b.angular_damp = 0.3
  b.can_sleep = true; b.continuous_cd = false
  b.position = pos; b.rotation = Vector3(0, yaw, 0)
  root:add_child(b)
  local cs = CollisionShape3D.new(); cs.shape = 0; cs.size = k.size; cs.position = Vector3(0, k.size.y / 2, 0)
  b:add_child(cs)
  model(b, k.file, k.scale)
  return b
end

-- высота земли под точкой (луч сверху); nil — не нашли
local ray
local function ground(root, p)
  if not ray then ray = RayCast3D.new(); root:add_child(ray) end
  ray.global_position = p + Vector3(0, 6, 0); ray.target_position = Vector3(0, -14, 0)
  ray:force_raycast_update()
  if ray:is_colliding() then return ray:get_collision_point().y end
end

-- трамплины: сразу при загрузке (статичны)
function M.build_ramps(root, T, track_id)
  local st = {s = seed_of(track_id)}
  local spots = ramp_spots(T, 5)
  M.ramps = {}
  for k, i in ipairs(spots) do
    M.ramps[#M.ramps + 1] = ramp(root, T, i, (k % 2 == 0) and 1 or -1)
  end
  return #M.ramps
end

-- предметы: после первого шага физики (лучу нужна земля)
function M.build_props(root, T, track_id)
  local st = {s = seed_of(track_id) + 17}
  local n = #T.pts; local step = T.step; local count = 0
  -- конусы по внутреннему краю дороги в поворотах (вершина)
  local i = math.floor(300 / step); local groups = 0
  while i < n - math.floor(120 / step) and groups < 6 do
    local c = T.curv[i] or 0
    if math.abs(c) > 1 / 110 and rnd(st) < 0.35 then
      local a0 = frame(T, i - 3); local a1 = frame(T, i); local a2 = frame(T, i + 3)
      local f1, f2 = a1 - a0, a2 - a1
      local side = (f1.z * f2.x - f1.x * f2.z > 0) and -1 or 1   -- внутренняя сторона поворота (левый поворот — слева)
      for k = -4, 4 do
        local p, yaw, _, r = frame(T, i + k)
        local q = p + r * side * (T.width / 2 + 0.3)
        local y = ground(root, q)
        if y then prop(root, "cone", Vector3(q.x, y + 0.02, q.z), yaw); count = count + 1 end
      end
      groups = groups + 1; i = i + math.floor(400 / step)
    end
    i = i + 3
  end
  -- штабели ящиков и бочки на обочине у трамплинов и на выходах из поворотов
  local spots = {}
  for _, rp in ipairs(M.ramps or {}) do spots[#spots + 1] = {idx = rp.idx + math.floor(30 / step), side = (rnd(st) < 0.5) and -1 or 1} end
  for k = 1, 4 do spots[#spots + 1] = {idx = math.floor(n * (k / 5 + 0.05 * rnd(st))), side = (rnd(st) < 0.5) and -1 or 1} end
  for _, s in ipairs(spots) do
    local p, yaw, _, r = frame(T, s.idx)
    local base = p + r * s.side * (T.width / 2 + 1.4)
    local y = ground(root, base)
    if y and math.abs(y - p.y) < 1.2 then
      local f = Vector3(math.sin(yaw), 0, math.cos(yaw))
      if rnd(st) < 0.5 then
        -- пирамида ящиков 3-2-1
        local row = {{-1, 0}, {0, 0}, {1, 0}, {-0.5, 1}, {0.5, 1}, {0, 2}}
        for _, c in ipairs(row) do
          local kind = (rnd(st) < 0.5) and "box" or "crate"
          local q = base + f * (c[1] * 1.0) + Vector3(0, y - base.y + 0.02 + c[2] * 0.62, 0)
          prop(root, kind, q, yaw + (rnd(st) - 0.5) * 0.2); count = count + 1
        end
      else
        for k = 0, 4 do
          local q = base + f * ((k - 2) * 0.68) + r * (rnd(st) - 0.5) * 0.2
          prop(root, "barrel", Vector3(q.x, y + 0.02, q.z), rnd(st) * 6); count = count + 1
        end
      end
    end
  end
  if ray then ray:queue_free(); ray = nil end
  M.nprops = count
  return count
end

return M
