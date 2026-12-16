-- Камеры наблюдения и лазерная решётка хранилища.
local U = require("scripts/lib/util")
local S = {}
local G, D
local cams = {}
local lasers = {}
local laser_nodes = {}
S.cams_on = true
S.lasers_on = true
local phase = 0

local function make_cam(parent, c)
  local root = Node3D.new("Камера") root.position = Vector3(c.x, c.y, c.z)
  parent:add_child(root)
  local arm = MeshInstance3D.new("Кронштейн") arm.mesh = 1 arm.size = Vector3(0.08, 0.35, 0.08) arm.position = Vector3(0, 0.17, 0)
  arm.albedo_color = Color(0.1, 0.1, 0.11) root:add_child(arm)
  local head = Node3D.new("Голова") root:add_child(head)
  local box = MeshInstance3D.new("Корпус") box.mesh = 1 box.size = Vector3(0.22, 0.2, 0.42) box.albedo_color = Color(0.85, 0.86, 0.88) box.roughness = 0.4
  head:add_child(box)
  local lens = MeshInstance3D.new("Объектив") lens.mesh = 4 lens.top_radius = 0.06 lens.bottom_radius = 0.07 lens.height = 0.06
  lens.rotation = Vector3(math.pi / 2, 0, 0) lens.position = Vector3(0, 0, -0.23) lens.albedo_color = Color(0.02, 0.02, 0.03) lens.roughness = 0.05 lens.metallic = 1
  head:add_child(lens)
  local led = MeshInstance3D.new("Диод") led.mesh = 2 led.radius = 0.025 led.height = 0.05 led.position = Vector3(0.07, 0.07, -0.2)
  led.albedo_color = Color(1, 0.1, 0.1) led.emission = Color(1, 0.1, 0.1) led.emission_energy = 12
  head:add_child(led)
  local cone = SpotLight3D.new("Луч") cone.light_color = Color(1, 0.25, 0.2) cone.light_energy = 2.5 cone.spot_range = 13 cone.spot_angle = 26
  cone.position = Vector3(0, 0, -0.3) cone.rotation = Vector3(-0.5, 0, 0) cone.shadow_enabled = false
  head:add_child(cone)
  return {root = root, head = head, led = led, cone = cone, x = c.x, y = c.y, z = c.z, base = c.yaw, sweep = c.sweep, t = math.random() * 6, see = 0, yaw = c.yaw}
end

function S.init(game, data, parent)
  G, D = game, data
  cams, lasers, laser_nodes = {}, {}, {}
  S.cams_on = true S.lasers_on = true phase = 0
  for _, c in ipairs(D.cameras) do cams[#cams + 1] = make_cam(parent, c) end
  for _, l in ipairs(D.lasers) do lasers[#lasers + 1] = l end
  laser_nodes = G.tree:get_nodes_in_group("laser")
end

function S.disable_cams()
  S.cams_on = false
  for _, c in ipairs(cams) do c.led.emission_energy = 0 c.led.albedo_color = Color(0.1, 0.1, 0.1) c.cone.visible = false end
end
function S.disable_lasers()
  S.lasers_on = false
  for _, n in ipairs(laser_nodes) do n.visible = false end
end

local function laser_active(i)
  -- решётка «дышит»: 4.2 с горит, 2.2 с гаснет; половина лучей сдвинута по фазе
  local p = (phase + (i % 2) * 3.2) % 6.4
  return p < 4.2
end

function S.update(dt)
  phase = phase + dt
  local pl = G.player
  -- лазеры
  if S.lasers_on then
    for i, n in ipairs(laser_nodes) do
      local on = laser_active(i)
      if n.visible ~= on then n.visible = on end
      -- мерцание перед включением
      if not on and ((phase + (i % 2) * 3.2) % 6.4) > 5.9 then n.visible = (math.floor(phase * 20) % 2) == 0 end
    end
    if G.player_room == "vault" and pl.state ~= "done" then
      for i, l in ipairs(lasers) do
        if laser_active(i) then
          local d2 = U.seg_dist2(pl.x, pl.z, l.x0, l.z0, l.x1, l.z1)
          if d2 < 0.3 * 0.3 and l.y > pl.y - 0.05 and l.y < pl.y + 1.8 then
            G.ui.msg("Вы задели лазер — сработала сигнализация хранилища!", Color(1, 0.3, 0.25))
            G.stats.lasers = G.stats.lasers + 1
            G.raise_alarm(pl.x, pl.z, "лазеры хранилища", nil, true)
            S.disable_lasers_temp = 6
            break
          end
        end
      end
    end
  end
  -- камеры
  for _, c in ipairs(cams) do
    c.t = c.t + dt
    c.yaw = c.base + math.sin(c.t * 0.45) * c.sweep * 0.5
    c.head.rotation = Vector3(-0.35, c.yaw, 0)
    if S.cams_on and pl.state ~= "done" then
      local dx, dz = pl.x - c.x, pl.z - c.z
      local d = math.sqrt(dx * dx + dz * dz)
      local seen = false
      if d < 15 and not G.player_hidden() then
        local fx, fz = U.fwd(c.yaw)
        if (dx * fx + dz * fz) / math.max(d, 0.01) > math.cos(math.rad(32)) then
          local hit = Physics.raycast(Vector3(c.x, c.y - 0.2, c.z), Vector3(pl.x, pl.y + 1.2, pl.z), G.vision_exclude)
          seen = hit == nil
        end
      end
      if seen then
        local bad, why = G.trespassing()
        if bad or G.alert == 2 then
          c.see = c.see + dt
          c.led.emission_energy = 30
          if c.see > 0.9 then
            c.see = -4
            G.stats.camera_hits = G.stats.camera_hits + 1
            G.recorded = true
            G.ui.msg("Камера засекла вас: " .. why, Color(1, 0.35, 0.3))
            G.raise_alarm(pl.x, pl.z, "камера наблюдения", nil, true)
          end
        end
      else
        if c.see > 0 then c.see = math.max(0, c.see - dt) end
        if c.see < 0 then c.see = c.see + dt end
        c.led.emission_energy = 12
      end
    end
  end
end

return S
