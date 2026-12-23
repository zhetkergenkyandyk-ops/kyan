-- Движение на трассе: мельницы, колесо обозрения, поезда, канатка, лодки, воздушные шары.
-- Данные — tracks/<трасса>/scenery.lua (пишет gen/landmarks.py); узлы лежат в track.tscn под «Land».
local M = {}
local items, t = {}, 0

local function prep(a)   -- длины отрезков пути
  a.len, a.total = {}, 0
  for i = 1, #a.pts - 1 do
    local p, q = a.pts[i], a.pts[i + 1]
    local d = math.sqrt((q[1] - p[1]) ^ 2 + (q[2] - p[2]) ^ 2 + (q[3] - p[3]) ^ 2)
    a.len[i] = d; a.total = a.total + d
  end
end

local function at(a, s)
  local i, n = 1, #a.len
  if a.last and s >= a.last_s then i, s = a.last, s - a.last_s end   -- обычно едем вперёд: не искать отрезок с начала
  local base = a.last and i == a.last and a.last_s or 0
  while i < n and s > a.len[i] do s = s - a.len[i]; base = base + a.len[i]; i = i + 1 end
  a.last, a.last_s = i, base
  local p, q = a.pts[i], a.pts[i + 1]; local u = a.len[i] > 0 and math.min(s / a.len[i], 1) or 0
  return p[1] + (q[1] - p[1]) * u, p[2] + (q[2] - p[2]) * u, p[3] + (q[3] - p[3]) * u, q[1] - p[1], q[3] - p[3]
end

function M.setup(track, id)
  items, t = {}, 0
  local ok, list = pcall(require, "res://tracks/" .. id .. "/scenery.lua")
  if not ok or type(list) ~= "table" then return end
  for _, d in ipairs(list) do
    local n = track:get_node_or_null("Land/" .. d.node)
    if n then
      local a = {n = n, kind = d.kind, speed = d.speed, lag = d.lag or 0, loop = d.loop, bob = d.bob or 0, turn = d.turn, pts = d.pts, ph = #items * 1.7}
      if a.pts then prep(a) end
      if a.kind == "spin" then a.y = n.rotation.y end
      if a.kind == "spin" or (a.total and a.total > 0.5) then items[#items + 1] = a end
    end
  end
  M.update(0)
end

function M.update(dt)
  t = t + dt
  for _, a in ipairs(items) do
    if a.kind == "spin" then a.n.rotation = Vector3(0, a.y, (t * a.speed) % (2 * math.pi))
    else
      local s, back = t * a.speed - a.lag, false
      if a.loop == "pingpong" then s = s % (2 * a.total); if s > a.total then s = 2 * a.total - s; back = true end
      else s = s % a.total end
      local x, y, z, dx, dz = at(a, s)
      if a.bob > 0 then y = y + math.sin(t * 0.8 + a.ph) * a.bob end
      a.n.position = Vector3(x, y, z)
      if a.turn == nil then   -- разворот плавный: на концах пути лодка или трамвай не «перепрыгивает»
        local w = math.atan(dx, dz); if back then w = w + math.pi end
        if a.yaw then local d = (w - a.yaw + math.pi) % (2 * math.pi) - math.pi; w = a.yaw + d * math.min(1, dt * (a.loop == "pingpong" and 1.2 or 4)) end
        a.yaw = w; a.n.rotation = Vector3(0, w, 0)
      end
    end
  end
end

return M
