-- Вспомогательная математика и утилиты.
local U = {}

function U.v3(x, y, z) return Vector3(x or 0, y or 0, z or 0) end

function U.flat(v) return Vector3(v.x, 0, v.z) end

function U.dist2d(a, b)
  local dx, dz = a.x - b.x, a.z - b.z
  return math.sqrt(dx * dx + dz * dz)
end

function U.yaw_to(from, to)
  -- угол поворота вокруг Y, при котором −Z смотрит из from в to
  return math.atan(-(to.x - from.x), -(to.z - from.z))
end

function U.angle_diff(a, b)
  local d = (b - a) % (2 * math.pi)
  if d > math.pi then d = d - 2 * math.pi end
  return d
end

function U.approach_angle(cur, target, step)
  local d = U.angle_diff(cur, target)
  if math.abs(d) <= step then return target end
  return cur + (d > 0 and step or -step)
end

function U.lerp(a, b, t) return a + (b - a) * t end

function U.clamp(x, a, b) if x < a then return a elseif x > b then return b end return x end

function U.forward(yaw) return Vector3(-math.sin(yaw), 0, -math.cos(yaw)) end

function U.choice(t) return t[math.random(1, #t)] end

function U.shuffle(t)
  for i = #t, 2, -1 do local j = math.random(1, i); t[i], t[j] = t[j], t[i] end
  return t
end

function U.copy(t)
  local r = {}
  for k, v in pairs(t) do r[k] = v end
  return r
end

function U.contains(t, x)
  for _, v in ipairs(t) do if v == x then return true end end
  return false
end

function U.fmt_time(s)
  s = math.floor(s)
  return string.format("%02d:%02d", s // 60, s % 60)
end

-- точка в прямоугольнике (x1,z1)-(x2,z2) и по высоте
function U.in_box(p, b)
  return p.x >= b[1] and p.x <= b[3] and p.z >= b[2] and p.z <= b[4] and
    p.y >= (b[5] or -100) and p.y <= (b[6] or 100)
end

return U
