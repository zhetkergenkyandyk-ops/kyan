-- дорога к месту: фургон, ночь, напутствие по рации
local U = require("scripts/util")
local A = require("scripts/audio")
local B = require("scripts/builder")
local C = require("screens/common")
local LOC = require("data/locations")
local BOSS = require("data/boss")

local M = {}
local app, args, t, van, cam, moving, wheels

function M.start(a, o)
  app, args, t = a, o, 0
  local loc = LOC[o.loc]
  local root = a.root
  B.attach(root)
  C.night(root, { fogd = 0.028, fog = Color(loc.fog[1], loc.fog[2], loc.fog[3]), vfog = 0.014 })
  C.moon(root, 0.4)
  B.mesh(5, Vector3(0, -0.02, 0), { plane = Vector2(160, 260), tex = "forrest_ground_01", scale = 0.3 })
  B.mesh(5, Vector3(0, 0, 0), { plane = Vector2(8, 260), tex = "asphalt_02", scale = 0.3 })
  moving = {}
  for i = 0, 17 do
    moving[#moving + 1] = B.mesh(5, Vector3(0, 0.012, -90 + i * 6), { plane = Vector2(0.16, 2.6), color = Color(0.75, 0.72, 0.55), noshadow = true })
  end
  for i = 0, 44 do
    local side = (i % 2 == 0) and -1 or 1
    local g = Node.new("Node3D")
    g.position = Vector3(side * (6.5 + math.random() * 9), 0, -100 + i * 2.6)
    root:add_child(g)
    local h = 4 + math.random() * 4
    B.mesh(4, Vector3(0, h / 2, 0), { top = 0.06, bottom = 0.22, height = h, color = Color(0.09, 0.07, 0.06) }, g)
    for k = 1, 4 do
      B.mesh(4, Vector3(math.random() - 0.5, h * (0.5 + k * 0.12), 0), { top = 0.01, bottom = 0.06, height = 1.6, color = Color(0.09, 0.07, 0.06),
        rot = Vector3(math.random() - 0.5, 0, (math.random() < 0.5 and -1 or 1) * (0.7 + math.random() * 0.5)) }, g)
    end
    moving[#moving + 1] = g
  end
  for i = 0, 3 do
    local g = Node.new("Node3D")
    g.position = Vector3(-4.8, 0, -90 + i * 36)
    root:add_child(g)
    local lampn = B.prop("street_lamp_01", 0, 0, 0, 0, false)
    root:remove_child(lampn)
    g:add_child(lampn)
    local l = Node.new("OmniLight3D")
    l.position = Vector3(0.6, 3.6, 0)
    l.light_color = Color(1.0, 0.7, 0.35)
    l.light_energy = 6
    l.omni_range = 10
    g:add_child(l)
    moving[#moving + 1] = g
  end
  van = B.model("res://assets/models/van_closed.glb", Vector3(1.8, 0, 0), 0)
  local hl = Node.new("SpotLight3D")
  hl.position = Vector3(1.8, 0.9, -2.7)
  hl.rotation = Vector3(-0.08, 0, 0)
  hl.light_energy = 30
  hl.spot_range = 36
  hl.spot_angle = 24
  hl.light_color = Color(1.0, 0.93, 0.76)
  root:add_child(hl)
  cam = C.camera(root, Vector3(-2.4, 2.4, 8), Vector3(1.6, 1.2, -4), 56)

  local ui = a.ui
  U.label(ui, loc.name, { anchor = U.TC, y = 30, w = 900, h = 44, align = 1, font = 34 })
  U.label(ui, "опасность: " .. string.rep("•", loc.danger) .. string.rep("·", 5 - loc.danger), { anchor = U.TC, y = 78, w = 500, h = 24, align = 1, font = 17, color = Color(1, 0.4, 0.3, 1) })
  local box = U.rect(ui, { anchor = U.BC, y = -70, w = 900, h = 110, color = Color(0, 0, 0, 0.7) })
  U.label(box, "РАЦИЯ — " .. BOSS.name, { x = 16, y = 8, w = 500, h = 20, font = 14, color = Color(0.55, 1, 0.55, 1) })
  U.label(box, loc.boss, { x = 16, y = 34, w = 868, h = 70, font = 19, wrap = true })
  U.label(ui, "[Пробел] — доехать быстрее", { anchor = U.BC, y = -28, w = 600, h = 22, align = 1, font = 15, color = Color(0.7, 0.7, 0.7, 1) })
  A.loop("amb", "engine", -10)
  A.play("static", -6)
  Input.set_mouse_mode(0)
end

function M.update(dt)
  t = t + dt
  B.animate_current(dt)
  for _, n in ipairs(moving) do
    local p = n.position
    local z = p.z + dt * 19
    if z > 18 then z = z - 112 end
    n.position = Vector3(p.x, p.y, z)
  end
  van.position = Vector3(1.8 + math.sin(t * 0.7) * 0.12, math.abs(math.sin(t * 9)) * 0.015, 0)
  cam.position = Vector3(-2.4 + math.sin(t * 0.35) * 0.8, 2.4, 8 - t * 0.12)
  cam:look_at(Vector3(1.6, 1.2, -4))
  if (t > 0.6 and Input.is_action_just_pressed("ui_accept")) or t > 9 then app.go("game", { loc = args.loc, force = args.force }) end
end

return M
