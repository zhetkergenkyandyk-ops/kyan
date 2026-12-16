-- Общие помощники: математика на плоскости XZ, комнаты, случайности.
local U = {}

function U.dist(ax, az, bx, bz) local dx, dz = ax - bx, az - bz return math.sqrt(dx * dx + dz * dz) end
function U.dist2(ax, az, bx, bz) local dx, dz = ax - bx, az - bz return dx * dx + dz * dz end

-- угол поворота вокруг Y, при котором «перед» (−Z) смотрит по направлению (dx, dz)
function U.yaw_of(dx, dz) return math.atan(-dx, -dz) end
-- направление «вперёд» для угла
function U.fwd(yaw) return -math.sin(yaw), -math.cos(yaw) end
function U.wrap(a) a = (a + math.pi) % (2 * math.pi) if a < 0 then a = a + 2 * math.pi end return a - math.pi end
function U.turn(cur, want, k) return cur + U.wrap(want - cur) * k end

function U.clamp(x, a, b) if x < a then return a elseif x > b then return b end return x end
function U.lerp(a, b, t) return a + (b - a) * t end
function U.choice(t) return t[math.random(1, #t)] end
function U.shuffle(t) for i = #t, 2, -1 do local j = math.random(1, i) t[i], t[j] = t[j], t[i] end return t end
function U.rand(a, b) return a + (b - a) * math.random() end

-- точка (px, pz) до отрезка (ax, az)-(bx, bz): квадрат расстояния
function U.seg_dist2(px, pz, ax, az, bx, bz)
  local vx, vz = bx - ax, bz - az local l2 = vx * vx + vz * vz
  local t = l2 > 0 and U.clamp(((px - ax) * vx + (pz - az) * vz) / l2, 0, 1) or 0
  local qx, qz = ax + vx * t, az + vz * t
  return U.dist2(px, pz, qx, qz), t
end

-- комната по точке (как в генераторе: поздняя в списке важнее)
function U.room_at(D, x, z)
  local found = nil
  for _, r in ipairs(D.rooms) do
    if x >= r.x0 and x < r.x1 and z >= r.z0 and z < r.z1 then found = r end
  end
  return found
end

function U.fmt_time(t)
  local m = math.floor(t / 60) local s = math.floor(t % 60)
  return string.format("%02d:%02d", m, s)
end

function U.color(r, g, b, a) return Color(r, g, b, a or 1) end

return U
