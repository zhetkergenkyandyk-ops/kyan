-- Трюки Яна: метательные карты (обычная — отвлечь шумом, снотворная — усыпить), дымовая вспышка.
local U = require("scripts/lib/util")
local F = {}
local G
local cards = {}
local smokes = {}
local parent

function F.init(game, p) G = game parent = p cards = {} smokes = {} end

function F.throw(kind, ox, oy, oz, tx, ty, tz)
  local dx, dy, dz = tx - ox, ty - oy, tz - oz
  local L = math.sqrt(dx * dx + dy * dy + dz * dz)
  if L < 0.01 then return end
  local m = MeshInstance3D.new("Карта")
  m.mesh = 1 m.size = Vector3(0.065, 0.004, 0.095)
  if kind == "sleep" then m.albedo_color = Color(0.3, 0.7, 1) m.emission = Color(0.2, 0.6, 1) m.emission_energy = 6
  else m.albedo_color = Color(1, 0.97, 0.9) m.emission = Color(1, 0.8, 0.4) m.emission_energy = 1.5 end
  m.position = Vector3(ox, oy, oz) m.cast_shadow = false
  parent:add_child(m)
  local sp = 26
  cards[#cards + 1] = {node = m, kind = kind, x = ox, y = oy, z = oz, vx = dx / L * sp, vy = dy / L * sp, vz = dz / L * sp, t = 0, spin = 0}
end

local function hit_guard(x0, y0, z0, x1, y1, z1)
  for _, a in ipairs(G.agents.guards()) do
    if not a.asleep then
      local d2 = U.seg_dist2(a.x, a.z, x0, z0, x1, z1)
      if d2 < 0.35 * 0.35 and math.min(y0, y1) < 1.9 and math.max(y0, y1) > 0.2 then return a end
    end
  end
end

function F.smoke(x, y, z)
  local p = GPUParticles3D.new("Дым")
  p.position = Vector3(x, y + 0.6, z)
  p.amount = 900 p.lifetime = 4.5 p.one_shot = true p.explosiveness = 0.92 p.randomness = 0.5
  p.emission_shape = 1 p.emission_radius = 0.6 p.direction = Vector3(0, 1, 0) p.spread = 1.0
  p.initial_velocity_min = 0.8 p.initial_velocity_max = 3.2 p.gravity = Vector3(0, 0.15, 0) p.damping = 1.6
  p.turbulence = 0.6 p.draw_mode = 1 p.scale_start = 1.2 p.scale_end = 2.8 p.size_randomness = 0.4
  p.color_start = Color(0.75, 0.76, 0.8, 0.85) p.color_end = Color(0.55, 0.56, 0.6, 0) p.emission_energy = 0 p.lit = true
  parent:add_child(p) p:restart()
  local fl = OmniLight3D.new("Вспышка") fl.position = Vector3(x, y + 1.2, z) fl.light_color = Color(1, 0.95, 0.85) fl.light_energy = 400 fl.omni_range = 12
  parent:add_child(fl)
  smokes[#smokes + 1] = {node = p, light = fl, x = x, z = z, t = 0}
end

-- игрок в облаке дыма (первые 5 с) — невидим
function F.in_smoke(x, z)
  for _, s in ipairs(smokes) do
    if s.t < 5.0 and U.dist2(x, z, s.x, s.z) < 3.2 * 3.2 then return true end
  end
  return false
end

function F.update(dt)
  for i = #cards, 1, -1 do
    local c = cards[i]
    c.t = c.t + dt
    c.vy = c.vy - 2.0 * dt
    local nx, ny, nz = c.x + c.vx * dt, c.y + c.vy * dt, c.z + c.vz * dt
    local done = false
    local g = hit_guard(c.x, c.y, c.z, nx, ny, nz)
    if g then
      done = true
      G.on_card_hit_guard(c.kind, g)
      require("scripts/lib/sfx").play("card_hit", 0.7)
    else
      local hit = Physics.raycast(Vector3(c.x, c.y, c.z), Vector3(nx, ny, nz), G.vision_exclude_player_only)
      if hit then
        done = true
        local p = hit.position
        require("scripts/lib/sfx").play("card_hit", 0.8, 1.2)
        if c.kind == "card" then
          G.noise(p.x, p.z, 11, 0.4)
          G.ui.msg("Карта звонко ударилась — охрана рядом отвлечётся", Color(0.8, 0.9, 1))
        end
        -- карта остаётся лежать
        c.node.position = Vector3(p.x, p.y + 0.01, p.z)
      end
    end
    if not done then
      c.x, c.y, c.z = nx, ny, nz
      c.spin = c.spin + dt * 25
      c.node.position = Vector3(c.x, c.y, c.z)
      c.node.rotation = Vector3(0, c.spin, 0.2)
      if c.t > 2.5 then done = true end
    end
    if done then
      if c.kind == "sleep" then c.node:queue_free() end
      table.remove(cards, i)
    end
  end
  for i = #smokes, 1, -1 do
    local s = smokes[i]
    s.t = s.t + dt
    if s.light then s.light.light_energy = math.max(0, 400 * (1 - s.t * 3)) if s.t > 0.4 then s.light:queue_free() s.light = nil end end
    if s.t > 9 then s.node:queue_free() table.remove(smokes, i) end
  end
end

return F
