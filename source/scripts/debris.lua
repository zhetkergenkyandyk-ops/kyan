-- обломки от ударов: куски краски, пластика и стекла летят, кувыркаются, отскакивают от дороги и пропадают
local M = {}
local list = {}
local MAX = 90

function M.reset() list = {} end

local function piece(parent, pos, vel, col, sx, sy, sz, floor_y, metal)
  if #list >= MAX then local o = table.remove(list, 1); if is_instance_valid(o.n) then o.n:queue_free() end end
  local m = MeshInstance3D.new(); m.mesh = 1; m.size = Vector3(sx, sy, sz)
  m.albedo_color = col; m.metallic = metal or 0.2; m.roughness = 0.35; m.cast_shadow = false
  parent:add_child(m); m.global_position = pos
  list[#list + 1] = {n = m, p = pos, v = vel, r = Vector3(math.random() * 6, math.random() * 6, math.random() * 6),
                     w = Vector3(math.random() - 0.5, math.random() - 0.5, math.random() - 0.5) * 18, t = 5 + math.random() * 3, floor = floor_y + math.max(sy, 0.02)}
end

local function scatter() return Vector3(math.random() - 0.5, math.random() * 0.7, math.random() - 0.5) end

-- pos — точка удара, vel — скорость машины, out — нормаль наружу, paint — цвет кузова, k — сила 0…1
function M.spawn(parent, pos, vel, out, paint, k, floor_y)
  local base = vel * 0.6 + out * (2 + 4 * k) + Vector3(0, 2 + 3 * k, 0)
  for _ = 1, math.floor(2 + 5 * k) do   -- куски крашеного металла
    piece(parent, pos + scatter() * 0.4, base + scatter() * 6, paint, 0.08 + math.random() * 0.22, 0.02, 0.06 + math.random() * 0.16, floor_y, 0.5)
  end
  for _ = 1, math.floor(2 + 4 * k) do   -- чёрный пластик
    piece(parent, pos + scatter() * 0.3, base + scatter() * 8, Color(0.03, 0.03, 0.035, 1), 0.05 + math.random() * 0.14, 0.03, 0.04 + math.random() * 0.08, floor_y)
  end
  for _ = 1, math.floor(4 + 10 * k) do  -- стеклянная крошка
    piece(parent, pos + scatter() * 0.3, base + scatter() * 9, Color(0.75, 0.86, 0.9, 1), 0.02 + math.random() * 0.03, 0.012, 0.02 + math.random() * 0.03, floor_y, 0.9)
  end
  if k > 0.75 then                      -- крупная деталь: кусок бампера
    piece(parent, pos, base + scatter() * 4, paint, 0.9, 0.09, 0.22, floor_y, 0.5)
  end
end

function M.update(dt)
  for i = #list, 1, -1 do
    local d = list[i]; d.t = d.t - dt
    if d.t <= 0 or not is_instance_valid(d.n) then
      if is_instance_valid(d.n) then d.n:queue_free() end; table.remove(list, i)
    else
      if not d.rest then
        d.v = d.v + Vector3(0, -9.81 * dt, 0)
        d.p = d.p + d.v * dt; d.r = d.r + d.w * dt
        if d.p.y < d.floor then
          d.p = Vector3(d.p.x, d.floor, d.p.z)
          d.v = Vector3(d.v.x * 0.55, -d.v.y * 0.3, d.v.z * 0.55); d.w = d.w * 0.5
          if d.v:length() < 0.6 then d.rest = true; d.r = Vector3(0, d.r.y, 0) end
        end
        d.n.position = d.p; d.n.rotation = d.r
      end
      if d.t < 0.6 then d.n.scale = Vector3(d.t / 0.6, d.t / 0.6, d.t / 0.6) end
    end
  end
end

return M
