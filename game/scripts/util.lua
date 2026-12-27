-- Общие помощники.
local U = {}

U.TAU = math.pi * 2
function U.clamp(x, a, b) if x < a then return a elseif x > b then return b end return x end
function U.lerp(a, b, t) return a + (b - a) * t end
function U.approach(a, b, d) if a < b then return math.min(a + d, b) end return math.max(a - d, b) end
function U.angleDiff(a, b) return (b - a + math.pi) % U.TAU - math.pi end
function U.lerpAngle(a, b, t) return a + U.angleDiff(a, b) * t end
function U.smooth(t) t = U.clamp(t, 0, 1) return t * t * (3 - 2 * t) end
function U.dist2(ax, az, bx, bz) local dx, dz = ax - bx, az - bz return math.sqrt(dx * dx + dz * dz) end

-- свой генератор случайных чисел: уровни одинаковы при каждом запуске
function U.rng(seed)
  local s = seed % 2147483647
  if s <= 0 then s = s + 2147483646 end
  return function(a, b)
    s = (s * 48271) % 2147483647
    local r = s / 2147483647
    if a then return a + (b - a) * r end
    return r
  end
end

function U.model(parent, name, x, y, z, sx, sy, sz, ry, path)
  local m = MeshInstance3D.new(name)
  m.mesh = 9
  m.mesh_file = path or ("res://assets/models/" .. name .. ".glb")
  m.position = Vector3(x or 0, y or 0, z or 0)
  if sx then m.scale = Vector3(sx, sy or sx, sz or sx) end
  if ry then m.rotation = Vector3(0, ry, 0) end
  parent:add_child(m)
  return m
end

function U.ph(parent, name, x, y, z, s, ry)
  return U.model(parent, name, x, y, z, s, s, s, ry, "res://assets/ph/" .. name .. "/" .. name .. ".gltf")
end

function U.node(parent, x, y, z)
  local n = Node3D.new("g")
  if x then n.position = Vector3(x, y, z) end
  parent:add_child(n)
  return n
end

return U
