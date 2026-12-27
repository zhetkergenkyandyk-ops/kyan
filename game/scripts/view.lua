-- Милый Офис: всё трёхмерное — этаж, мебель, сотрудники, надписи над головами.
local D = require("scripts/data")
local sim = require("scripts/sim")
local V = {}
local random, floor, sin, cos, abs, min, max, pi = math.random, math.floor, math.sin, math.cos, math.abs, math.min, math.max, math.pi

V.floor = 1              -- какой этаж показываем
V.YAW, V.PITCH = 0.30, 0.90
V.HOFF, V.VOFF = 1.15, 0.25
V.SIZE = 11.1

local world, cam
local floorRoot, stationRoot, workerRoot, markRoot, fxRoot, hover
local workerNodes, stationNodes = {}, {}
local pops = {}
local shownKey = ""

function V.wx(x) return x - (D.COLS - 1) / 2 end
function V.wz(y) return y - (D.ROWS - 1) / 2 end

-- ---------------- кирпичики ----------------
local function mesh(parent, kind, x, y, z, color)
  local m = MeshInstance3D.new()
  m.mesh = kind
  m.albedo_color = Color(color)
  m.roughness = 0.85
  m.position = Vector3(x, y, z)
  parent:add_child(m)
  return m
end
local function box(p, x, y, z, sx, sy, sz, color)
  local m = mesh(p, "BoxMesh", x, y, z, color)
  m.size = Vector3(sx, sy, sz)
  return m
end
local function ball(p, x, y, z, r, color)
  local m = mesh(p, "SphereMesh", x, y, z, color)
  m.radius, m.height = r, r * 2
  m.radial_segments, m.rings = 20, 12
  return m
end
local function cyl(p, x, y, z, rt, rb, h, color)
  local m = mesh(p, "CylinderMesh", x, y, z, color)
  m.top_radius, m.bottom_radius, m.height = rt, rb, h
  m.radial_segments, m.rings = 20, 1
  return m
end
local function capsule(p, x, y, z, r, h, color)
  local m = mesh(p, "CapsuleMesh", x, y, z, color)
  m.radius, m.height = r, h
  m.radial_segments, m.rings = 20, 10
  return m
end
local function node(parent, x, y, z)
  local n = Node3D.new()
  n.position = Vector3(x or 0, y or 0, z or 0)
  parent:add_child(n)
  return n
end
local function glow(m, color, e)
  m.emission = Color(color)
  m.emission_energy = e or 0.7
  return m
end
local function text(p, x, y, z, str, size, color)
  local l = Label3D.new()
  l.text = str
  l.font_size = size
  l.font_color = Color(color or "#ffffff")
  l.hide_occluded = false
  l.position = Vector3(x, y, z)
  p:add_child(l)
  return l
end

-- ---------------- мебель ----------------
local WOOD, WOOD2, WHITE, DARK, METAL = "#c98d5a", "#a9713f", "#fbf7f0", "#3b3f52", "#aab4c6"

local function desk(p, top)
  box(p, 0, 0.42, -0.22, 0.86, 0.08, 0.42, top or WOOD)
  for _, x in ipairs({ -0.37, 0.37 }) do box(p, x, 0.2, -0.22, 0.07, 0.38, 0.36, WOOD2) end
end

local art = {}
art.phone = function(p)
  desk(p)
  box(p, -0.1, 0.51, -0.22, 0.3, 0.1, 0.22, "#ff6b7d")
  box(p, -0.1, 0.6, -0.22, 0.36, 0.06, 0.08, "#d94a5e")
  ball(p, -0.26, 0.58, -0.22, 0.06, "#d94a5e"); ball(p, 0.06, 0.58, -0.22, 0.06, "#d94a5e")
  cyl(p, 0.27, 0.54, -0.22, 0.06, 0.05, 0.14, "#7ec8ff")
end
art.papers = function(p)
  desk(p)
  for i = 0, 4 do
    local m = box(p, -0.22, 0.48 + i * 0.035, -0.22, 0.28, 0.03, 0.34, i % 2 == 0 and WHITE or "#e9e4da")
    m.rotation = Vector3(0, (i % 3 - 1) * 0.15, 0)
  end
  for i = 0, 2 do box(p, 0.2, 0.48 + i * 0.035, -0.2, 0.28, 0.03, 0.34, "#ffd978") end
end
art.cash = function(p)
  box(p, 0, 0.3, -0.22, 0.86, 0.6, 0.42, "#7fc8a9")
  box(p, -0.12, 0.68, -0.22, 0.36, 0.16, 0.28, DARK)
  glow(box(p, -0.12, 0.82, -0.27, 0.2, 0.1, 0.05, "#9dff8a"), "#59d14a", 0.6)
  cyl(p, 0.24, 0.64, -0.2, 0.09, 0.09, 0.04, "#ffd24d")
  cyl(p, 0.24, 0.69, -0.2, 0.09, 0.09, 0.04, "#ffc227")
end
art.coffee = function(p)
  box(p, 0, 0.24, -0.24, 0.6, 0.48, 0.4, WOOD)
  box(p, 0, 0.76, -0.3, 0.42, 0.56, 0.26, "#e2555f")
  box(p, 0, 0.98, -0.18, 0.42, 0.12, 0.2, "#e2555f")
  cyl(p, 0, 0.56, -0.12, 0.08, 0.06, 0.14, WHITE)
  ball(p, 0, 0.72, -0.08, 0.035, "#6b4226")
end
art.plant = function(p)
  cyl(p, 0, 0.18, -0.1, 0.2, 0.14, 0.36, "#e0875a")
  ball(p, 0, 0.58, -0.1, 0.24, "#62b85a")
  ball(p, -0.17, 0.48, -0.02, 0.15, "#7ccf6b"); ball(p, 0.17, 0.5, -0.14, 0.16, "#4ea64a")
  ball(p, 0.04, 0.8, -0.05, 0.08, "#ff9ec2")
end
art.board = function(p)
  for _, x in ipairs({ -0.34, 0.34 }) do cyl(p, x, 0.3, -0.3, 0.035, 0.035, 0.6, WOOD2) end
  box(p, 0, 0.78, -0.3, 0.86, 0.56, 0.07, "#d8a66d")
  box(p, -0.2, 0.84, -0.25, 0.22, 0.28, 0.02, WHITE); box(p, 0.08, 0.74, -0.25, 0.2, 0.24, 0.02, "#ffd978")
  box(p, 0.27, 0.9, -0.25, 0.18, 0.18, 0.02, "#ffb3d1")
end
art.couch = function(p)
  box(p, 0, 0.2, -0.18, 0.92, 0.24, 0.46, "#8b7bd8")
  box(p, 0, 0.48, -0.36, 0.92, 0.36, 0.14, "#7a68c9")
  for _, x in ipairs({ -0.42, 0.42 }) do box(p, x, 0.38, -0.18, 0.12, 0.18, 0.46, "#7a68c9") end
  capsule(p, -0.2, 0.4, -0.2, 0.09, 0.28, "#ffd978").rotation = Vector3(0, 0, pi / 2)
end
art.computer = function(p)
  desk(p, "#e8e2d8")
  box(p, 0, 0.5, -0.3, 0.14, 0.08, 0.1, METAL)
  box(p, 0, 0.74, -0.32, 0.56, 0.38, 0.06, DARK)
  glow(box(p, 0, 0.74, -0.285, 0.48, 0.3, 0.01, "#7ec8ff"), "#3d8fd1", 0.8)
  box(p, 0, 0.48, -0.08, 0.36, 0.03, 0.13, METAL)
end
art.tester = function(p)
  desk(p, "#cfd8e6")
  box(p, -0.18, 0.66, -0.3, 0.32, 0.36, 0.08, DARK)
  glow(box(p, -0.18, 0.66, -0.25, 0.26, 0.28, 0.01, "#9be48a"), "#47b83a", 0.8)
  box(p, 0.22, 0.58, -0.26, 0.2, 0.26, 0.05, DARK)
  glow(box(p, 0.22, 0.58, -0.23, 0.15, 0.2, 0.01, "#ffd978"), "#d9a520", 0.7)
end
art.server = function(p)
  box(p, 0, 0.6, -0.24, 0.6, 1.2, 0.4, DARK)
  for i = 0, 4 do
    box(p, 0, 0.2 + i * 0.22, -0.035, 0.5, 0.14, 0.02, "#54596e")
    glow(ball(p, 0.17, 0.2 + i * 0.22, -0.02, 0.03, "#9dff8a"), "#59d14a", 1.5)
    glow(ball(p, 0.08, 0.2 + i * 0.22, -0.02, 0.03, "#7ec8ff"), "#3d8fd1", 1.2)
  end
end
art.aquarium = function(p)
  box(p, 0, 0.22, -0.22, 0.8, 0.44, 0.4, WOOD2)
  local w = box(p, 0, 0.7, -0.22, 0.76, 0.48, 0.36, "#8fdcff")
  w.transparency = 2; w.albedo_color = Color(0.55, 0.86, 1.0, 0.45); w.roughness = 0.1
  ball(p, -0.18, 0.72, -0.2, 0.07, "#ff9540"); ball(p, -0.27, 0.72, -0.2, 0.035, "#ff9540")
  ball(p, 0.17, 0.62, -0.25, 0.055, "#ff5f7e"); ball(p, 0.1, 0.62, -0.25, 0.03, "#ff5f7e")
  cyl(p, 0.26, 0.56, -0.2, 0.01, 0.03, 0.2, "#4ea64a"); cyl(p, -0.3, 0.53, -0.26, 0.01, 0.03, 0.14, "#4ea64a")
end
art.easel = function(p)
  for _, x in ipairs({ -0.24, 0.24 }) do box(p, x, 0.45, -0.24, 0.05, 0.9, 0.05, WOOD2).rotation = Vector3(0, 0, x * 0.5) end
  box(p, 0, 0.74, -0.2, 0.56, 0.5, 0.04, WHITE)
  ball(p, -0.1, 0.82, -0.18, 0.07, "#ffc227"); box(p, 0.08, 0.66, -0.175, 0.22, 0.14, 0.01, "#7ccf6b")
  ball(p, 0.14, 0.84, -0.18, 0.05, "#ff7a9c")
end
art.tablet = function(p)
  desk(p, "#f0d5e8")
  local t = box(p, -0.05, 0.54, -0.22, 0.46, 0.04, 0.32, DARK); t.rotation = Vector3(0.3, 0, 0)
  local s = box(p, -0.05, 0.565, -0.213, 0.38, 0.01, 0.25, "#d6a4ff"); s.rotation = Vector3(0.3, 0, 0); glow(s, "#9a5fd0", 0.7)
  cyl(p, 0.3, 0.55, -0.18, 0.02, 0.02, 0.2, "#ff6b7d").rotation = Vector3(0, 0, 0.7)
end
art.camera = function(p)
  for _, x in ipairs({ -0.16, 0.16 }) do box(p, x, 0.3, -0.24, 0.04, 0.64, 0.04, DARK).rotation = Vector3(0, 0, x * 1.6) end
  box(p, 0, 0.72, -0.24, 0.4, 0.28, 0.24, "#4a5068")
  cyl(p, 0, 0.72, -0.06, 0.1, 0.08, 0.14, DARK).rotation = Vector3(pi / 2, 0, 0)
  ball(p, -0.09, 0.93, -0.24, 0.09, METAL); ball(p, 0.1, 0.93, -0.24, 0.09, METAL)
  glow(ball(p, 0.15, 0.8, -0.11, 0.03, "#ff4d4d"), "#ff2020", 2)
end
art.kitchen = function(p)
  box(p, 0, 0.27, -0.26, 0.92, 0.54, 0.38, "#f4efe6")
  box(p, 0, 0.56, -0.26, 0.94, 0.05, 0.4, WOOD)
  cyl(p, -0.22, 0.66, -0.25, 0.13, 0.1, 0.16, "#ff8a5c"); ball(p, -0.22, 0.76, -0.25, 0.035, DARK)
  cyl(p, 0.2, 0.61, -0.22, 0.14, 0.14, 0.03, WHITE); ball(p, 0.2, 0.67, -0.22, 0.07, "#e8a752")
end
art.sewing = function(p)
  desk(p)
  box(p, -0.05, 0.5, -0.24, 0.46, 0.08, 0.18, "#ff8fab")
  box(p, -0.22, 0.65, -0.24, 0.12, 0.26, 0.16, "#ff8fab")
  box(p, -0.02, 0.76, -0.24, 0.44, 0.1, 0.14, "#ff8fab")
  cyl(p, 0.16, 0.64, -0.24, 0.01, 0.01, 0.14, METAL)
  cyl(p, 0.3, 0.52, -0.14, 0.06, 0.06, 0.12, "#5fb0ff")
end
art.packing = function(p)
  desk(p, "#e4c08b")
  box(p, -0.18, 0.6, -0.24, 0.28, 0.26, 0.28, "#ff6b7d")
  box(p, -0.18, 0.735, -0.24, 0.3, 0.02, 0.06, "#ffe45e"); box(p, -0.18, 0.735, -0.24, 0.06, 0.02, 0.3, "#ffe45e")
  box(p, 0.19, 0.55, -0.2, 0.22, 0.18, 0.22, "#5fb0ff"); box(p, 0.19, 0.645, -0.2, 0.24, 0.02, 0.05, WHITE)
end
art.truck = function(p)
  box(p, -0.12, 0.38, -0.2, 0.56, 0.44, 0.44, "#ffd24d")
  box(p, 0.3, 0.32, -0.2, 0.26, 0.32, 0.42, "#ff8a5c")
  box(p, 0.34, 0.38, 0.015, 0.14, 0.13, 0.01, "#9ee0ff")
  for _, x in ipairs({ -0.28, 0.28 }) do
    cyl(p, x, 0.13, 0.03, 0.12, 0.12, 0.08, DARK).rotation = Vector3(pi / 2, 0, 0)
  end
  ball(p, -0.12, 0.42, 0.03, 0.08, "#ff5f7e")
end
art.cattree = function(p)
  box(p, 0, 0.05, -0.2, 0.6, 0.1, 0.46, "#c9a3e0")
  cyl(p, 0, 0.36, -0.2, 0.07, 0.07, 0.56, "#e8d3ae")
  box(p, 0, 0.66, -0.2, 0.52, 0.07, 0.4, "#c9a3e0")
  local c = node(p, 0, 0.82, -0.2)
  ball(c, 0, 0, 0, 0.14, "#ffffff"); ball(c, 0.1, 0.12, 0.08, 0.11, "#ffffff")
  local a = mesh(c, "PrismMesh", 0.04, 0.23, 0.08, "#f2a65a"); a.size = Vector3(0.08, 0.09, 0.05)
  local b = mesh(c, "PrismMesh", 0.16, 0.23, 0.08, "#4a4a55"); b.size = Vector3(0.08, 0.09, 0.05)
  ball(c, 0.07, 0.13, 0.18, 0.018, DARK); ball(c, 0.15, 0.13, 0.18, 0.018, DARK)
  capsule(c, -0.15, 0.05, 0.02, 0.035, 0.22, "#f2a65a").rotation = Vector3(0, 0, 0.6)
end
art.lab = function(p)
  desk(p, "#dfe8f5")
  local function flask(x, color)
    glow(cyl(p, x, 0.57, -0.22, 0.04, 0.11, 0.18, color), color, 0.5)
    cyl(p, x, 0.72, -0.22, 0.03, 0.03, 0.12, "#e8f4ff")
  end
  flask(-0.25, "#7cff9a"); flask(0.02, "#ff8ad8"); flask(0.28, "#7ec8ff")
end
art.meeting = function(p)
  cyl(p, 0, 0.4, -0.14, 0.44, 0.44, 0.08, "#7a4f35"); cyl(p, 0, 0.2, -0.14, 0.08, 0.14, 0.36, "#5c3a27")
  box(p, -0.14, 0.47, -0.14, 0.2, 0.03, 0.26, WHITE); cyl(p, 0.16, 0.52, -0.2, 0.05, 0.04, 0.14, "#ff6b7d")
  box(p, 0, 0.82, -0.45, 0.6, 0.44, 0.04, WHITE); box(p, -0.12, 0.76, -0.42, 0.08, 0.16, 0.01, "#5fb0ff")
  box(p, 0.02, 0.8, -0.42, 0.08, 0.24, 0.01, "#8ad06b"); box(p, 0.16, 0.85, -0.42, 0.08, 0.34, 0.01, "#ffc34d")
end
art.arcade = function(p)
  box(p, 0, 0.55, -0.25, 0.56, 1.1, 0.4, "#6d5bd0")
  glow(box(p, 0, 0.8, -0.04, 0.42, 0.32, 0.02, "#40e0ff"), "#1fb0d0", 1)
  box(p, 0, 0.52, 0.0, 0.52, 0.06, 0.2, DARK)
  ball(p, -0.1, 0.62, 0.03, 0.045, "#ff4d6d"); ball(p, 0.08, 0.58, 0.04, 0.035, "#ffe45e"); ball(p, 0.17, 0.58, 0.04, 0.035, "#9dff8a")
  box(p, 0, 1.15, -0.2, 0.58, 0.14, 0.3, "#ff7ac8")
end
art.gamedesk = function(p)
  desk(p, "#3f4560")
  for _, x in ipairs({ -0.23, 0.23 }) do
    local m = box(p, x, 0.72, -0.3, 0.42, 0.3, 0.05, DARK); m.rotation = Vector3(0, -x * 1.2, 0)
    local s = box(p, x, 0.72, -0.265, 0.36, 0.24, 0.01, x < 0 and "#c9e86b" or "#ff8ad8"); s.rotation = Vector3(0, -x * 1.2, 0)
    glow(s, x < 0 and "#8fb02a" or "#c04a9a", 0.8)
  end
  box(p, 0, 0.48, -0.07, 0.26, 0.05, 0.13, "#ff7a8a"); ball(p, -0.07, 0.52, -0.07, 0.025, WHITE); ball(p, 0.07, 0.52, -0.07, 0.025, WHITE)
end
art.rocketbench = function(p)
  box(p, 0, 0.08, -0.2, 0.86, 0.16, 0.5, "#6a7088")
  cyl(p, -0.14, 0.5, -0.22, 0.14, 0.14, 0.62, WHITE)
  cyl(p, -0.14, 0.93, -0.22, 0.0, 0.14, 0.24, "#ff5f6d")
  box(p, 0.32, 0.56, -0.3, 0.07, 0.9, 0.07, "#ffb327"); box(p, 0.14, 0.98, -0.28, 0.44, 0.06, 0.06, "#ffb327")
  cyl(p, 0.0, 0.84, -0.26, 0.008, 0.008, 0.24, DARK)
end
art.launchpad = function(p)
  cyl(p, 0, 0.06, -0.1, 0.46, 0.48, 0.12, "#6a7088")
  local r = node(p, 0, 0.12, -0.14)
  r.name = "Rocket"
  cyl(r, 0, 0.55, 0, 0.17, 0.17, 0.8, WHITE)
  cyl(r, 0, 1.11, 0, 0.0, 0.17, 0.32, "#ff5f6d")
  ball(r, 0, 0.7, 0.15, 0.07, "#7ec8ff")
  for _, x in ipairs({ -0.2, 0.2 }) do local f = mesh(r, "PrismMesh", x, 0.27, 0, "#ff5f6d"); f.size = Vector3(0.18, 0.34, 0.06) end
  glow(cyl(r, 0, 0.09, 0, 0.11, 0.05, 0.14, "#ffb327"), "#ff7a00", 1.4)
end

-- ---------------- сотрудники ----------------
local function buildWorker(parent, w)
  local sp = D.species[w.species]
  local root = node(parent)
  local body = node(root)
  body.name = "Body"
  local ear = sp.earColor or sp.body
  capsule(body, 0, 0.31, 0, 0.17, 0.5, w.shirt)
  ball(body, 0, 0.73, 0, 0.23, sp.body)
  ball(body, 0, 0.68, 0.16, 0.11, sp.belly)
  for _, x in ipairs({ -0.085, 0.085 }) do
    ball(body, x, 0.79, 0.2, 0.033, "#2b2b36")
    ball(body, x + 0.012, 0.805, 0.228, 0.011, "#ffffff")
    ball(body, x * 1.9, 0.71, 0.165, 0.036, "#ff9aa8")
  end
  ball(body, 0, 0.72, 0.265, 0.028, sp.name == "Пингвин" and "#ffb327" or (sp.name == "Цыплёнок" and "#ff8a2a" or "#7a4a4a"))
  if sp.ears == "pointy" then
    for _, x in ipairs({ -0.14, 0.14 }) do
      local e = mesh(body, "PrismMesh", x, 0.96, 0, ear); e.size = Vector3(0.14, 0.16, 0.08); e.rotation = Vector3(0, 0, -x * 2)
    end
  elseif sp.ears == "long" then
    for _, x in ipairs({ -0.1, 0.1 }) do
      capsule(body, x, 1.08, -0.02, 0.055, 0.36, ear).rotation = Vector3(0, 0, -x * 1.6)
      capsule(body, x * 1.03, 1.08, 0.025, 0.028, 0.26, sp.belly).rotation = Vector3(0, 0, -x * 1.6)
    end
  elseif sp.ears == "round" then
    for _, x in ipairs({ -0.17, 0.17 }) do ball(body, x, 0.93, 0, 0.085, ear) end
  elseif sp.ears == "floppy" then
    for _, x in ipairs({ -0.23, 0.23 }) do capsule(body, x, 0.76, 0, 0.065, 0.28, ear).rotation = Vector3(0, 0, -x * 1.3) end
  elseif sp.ears == "frog" then
    for _, x in ipairs({ -0.12, 0.12 }) do ball(body, x, 0.94, 0.06, 0.08, sp.body); ball(body, x, 0.95, 0.125, 0.035, "#2b2b36") end
  else
    ball(body, 0, 0.96, 0.02, 0.05, sp.body)
  end
  local hands = {}
  for i, x in ipairs({ -0.2, 0.2 }) do hands[i] = ball(body, x, 0.38, 0.05, 0.062, sp.body) end
  local feet = {}
  for i, x in ipairs({ -0.09, 0.09 }) do feet[i] = ball(root, x, 0.06, 0.04, 0.072, sp.body) end
  local tag = text(root, 0, 1.40, 0, w.name, 0.17, D.rarities[w.rarity].color)
  local state = text(root, 0, 1.70, 0, "", 0.16, "#ffffff")
  local ring = cyl(root, 0, 0.02, 0, 0.34, 0.34, 0.02, "#ffe45e")
  glow(ring, "#ffc400", 0.8)
  ring.visible = false
  return { root = root, body = body, hands = hands, feet = feet, tag = tag, state = state, ring = ring, angle = 0, phase = random() * 6 }
end

-- ---------------- этаж ----------------
local function buildFloor()
  if floorRoot then floorRoot:queue_free() end
  floorRoot = node(world)
  local f = V.floor
  local col = D.floorColors[(f - 1) % #D.floorColors + 1]
  for y = 0, D.ROWS - 1 do
    for x = 0, D.COLS - 1 do
      box(floorRoot, V.wx(x), -0.06, V.wz(y), 0.97, 0.12, 0.97, (x + y) % 2 == 0 and col[1] or col[2])
    end
  end
  -- основание, стены и окна
  box(floorRoot, 0, -0.26, 0, D.COLS + 0.25, 0.26, D.ROWS + 0.25, col[3])
  local bz, lx = -D.ROWS / 2 - 0.12, -D.COLS / 2 - 0.12
  box(floorRoot, 0, 0.7, bz, D.COLS + 0.48, 1.65, 0.22, col[3])
  box(floorRoot, lx, 0.32, 0.0, 0.22, 0.9, D.ROWS + 0.02, col[3])
  local night = sim.night()
  for i = 0, 3 do
    local x = -3.6 + i * 2.4
    box(floorRoot, x, 0.88, bz + 0.13, 1.28, 0.86, 0.04, "#ffffff")
    local g = box(floorRoot, x, 0.88, bz + 0.16, 1.14, 0.72, 0.02, night and "#394a8c" or "#aee3ff")
    glow(g, night and "#26347a" or "#6bbbe8", 0.35)
    box(floorRoot, x, 0.88, bz + 0.175, 0.05, 0.72, 0.01, "#ffffff")
    if night then glow(ball(floorRoot, x + 0.3, 1.04, bz + 0.18, 0.07, "#fff3b0"), "#ffe070", 1)
    else ball(floorRoot, x - 0.26, 1.02, bz + 0.17, 0.09, "#ffffff"); ball(floorRoot, x - 0.14, 1.0, bz + 0.17, 0.07, "#ffffff") end
  end
  -- картина и часы
  box(floorRoot, lx + 0.13, 0.48, -1.2, 0.04, 0.42, 0.7, WOOD2); box(floorRoot, lx + 0.16, 0.48, -1.2, 0.02, 0.32, 0.6, "#ffd978")
  -- лифт
  local dx, dz = V.wx(D.DOOR.x), V.wz(D.DOOR.y)
  box(floorRoot, dx, 0.012, dz, 0.9, 0.02, 0.9, "#ff9eb5")
  box(floorRoot, lx + 0.13, 0.42, dz, 0.06, 0.82, 0.76, METAL); box(floorRoot, lx + 0.17, 0.42, dz, 0.02, 0.76, 0.03, DARK)
  text(floorRoot, lx + 0.1, 1.02, dz - 0.75, "ЛИФТ " .. f, 0.18, "#ffffff")
  -- двор вокруг здания
  box(floorRoot, 0, -1.0, 0, 60, 0.2, 60, f >= 7 and "#2b3358" or "#b9e39a")
  local spots = { { -7.0, -2.8 }, { -6.6, 1.2 }, { -7.4, 3.6 }, { 6.4, 4.2 }, { -3.2, 5.0 }, { 3.0, 5.2 }, { 7.2, -3.6 } }
  for i, s in ipairs(spots) do
    if f >= 7 then glow(ball(floorRoot, s[1], -0.3 + (i % 3) * 0.3, s[2], 0.08, "#fff3b0"), "#ffe070", 1.5)
    elseif f >= 3 then ball(floorRoot, s[1], -0.6, s[2], 0.42, "#ffffff"); ball(floorRoot, s[1] + 0.42, -0.66, s[2], 0.32, "#ffffff")
    else cyl(floorRoot, s[1], -0.65, s[2], 0.08, 0.1, 0.55, WOOD2); ball(floorRoot, s[1], -0.15, s[2], 0.42, i % 2 == 0 and "#6fbf5f" or "#ffb3c9") end
  end
end

local function buildStations()
  if stationRoot then stationRoot:queue_free() end
  stationRoot = node(world)
  stationNodes = {}
  for _, st in ipairs(sim.S.floors[V.floor].stations) do
    local p = node(stationRoot, V.wx(st.x), 0, V.wz(st.y))
    if art[st.key] then art[st.key](p) end
    if st.level > 1 then
      box(p, 0, 0.015, 0.34, 0.5, 0.02, 0.2, "#ffffff")
      text(p, 0, 0.16, 0.43, "ур." .. st.level, 0.16, "#ffe45e")
    end
    stationNodes[#stationNodes + 1] = { node = p, st = st }
  end
end

-- чтобы перестраивать этаж только когда что-то изменилось
local function stateKey()
  local t = { V.floor, sim.night() and 1 or 0 }
  for _, st in ipairs(sim.S.floors[V.floor].stations) do t[#t + 1] = st.key .. st.x .. "," .. st.y .. "," .. st.level end
  return table.concat(t, ";")
end

function V.invalidate() shownKey = "" end
function V.reset()
  shownKey = ""
  for _, n in pairs(workerNodes) do n.root:queue_free() end
  workerNodes = {}
  V.floor = 1
end

-- ---------------- камера и мышь ----------------
local function camBasis()
  local y, p = V.YAW, V.PITCH
  local back = Vector3(sin(y) * cos(p), sin(p), cos(y) * cos(p))
  local right = Vector3(cos(y), 0, -sin(y))
  local up = Vector3(-sin(y) * sin(p), cos(p), -cos(y) * sin(p))
  return back, right, up
end

function V.viewport()                      -- размер окна игры в пикселях
  local _, right, up = camBasis()
  local c = cam:unproject_position(right * V.HOFF + up * V.VOFF)
  return c.x * 2, c.y * 2
end

function V.fit(h, s)                       -- чтобы офис не залезал под боковую панель на узких окнах
  local size = V.SIZE * h / (900 * s)
  if abs(cam.size - size) > 0.01 then cam.size = size end
end

function V.project(x, y, z) return cam:unproject_position(Vector3(x, y, z)) end

-- попал ли луч в коробку (для кликов прямо по мебели)
local function hitBox(o, d, x0, y0, z0, x1, y1, z1)
  local near, far = -1e9, 1e9
  for _, a in ipairs({ { o.x, d.x, x0, x1 }, { o.y, d.y, y0, y1 }, { o.z, d.z, z0, z1 } }) do
    if abs(a[2]) < 1e-6 then
      if a[1] < a[3] or a[1] > a[4] then return nil end
    else
      local t1, t2 = (a[3] - a[1]) / a[2], (a[4] - a[1]) / a[2]
      if t1 > t2 then t1, t2 = t2, t1 end
      near, far = max(near, t1), min(far, t2)
      if near > far then return nil end
    end
  end
  return near
end

local TALL = { server = 1.25, arcade = 1.25, launchpad = 1.4, rocketbench = 1.1, meeting = 1.05, plant = 0.9 }

function V.pick(mouse)                     -- клетка под мышью
  local o = cam:project_ray_origin(mouse)
  local d = cam:project_ray_normal(mouse)
  if abs(d.y) < 1e-5 then return nil end
  local best, bx, by = 1e9, nil, nil
  for _, st in ipairs(sim.S.floors[V.floor].stations) do
    local wx, wz = V.wx(st.x), V.wz(st.y)
    local t = hitBox(o, d, wx - 0.44, 0.05, wz - 0.46, wx + 0.44, TALL[st.key] or 0.75, wz + 0.06)
    if t and t < best then best, bx, by = t, st.x, st.y end
  end
  if bx then return bx, by end
  local t = -o.y / d.y
  local x = floor(o.x + d.x * t + D.COLS / 2)
  local y = floor(o.z + d.z * t + D.ROWS / 2)
  if x < 0 or y < 0 or x >= D.COLS or y >= D.ROWS then return nil end
  return x, y
end

function V.pickWorker(mouse, scale)
  local best, bd = nil, 46 * scale
  for id, n in pairs(workerNodes) do
    if n.shown then
      local p = n.root.position
      local q = cam:unproject_position(Vector3(p.x, p.y + 0.6, p.z))
      local d = math.sqrt((q.x - mouse.x) ^ 2 + (q.y - mouse.y) ^ 2)
      if d < bd then best, bd = sim.workerById(id), d end
    end
  end
  return best
end

function V.init(root, camera)
  world = root
  cam = camera
  floorRoot, stationRoot, workerRoot, markRoot, fxRoot = nil, nil, node(world), nil, node(world)
  local back = camBasis()
  cam.position = back * 30
  cam:look_at(Vector3(0, 0, 0))
  cam.h_offset = V.HOFF
  cam.v_offset = V.VOFF
  cam.size = V.SIZE
  hover = box(world, 0, 0.03, 0, 0.96, 0.03, 0.96, "#ffffff")
  hover.transparency = 2
  hover.albedo_color = Color(1, 1, 1, 0.45)
  hover.cast_shadow = false
  hover.visible = false
end

function V.setHover(x, y, color)
  if not x then hover.visible = false; return end
  hover.visible = true
  hover.position = Vector3(V.wx(x), 0.04, V.wz(y))
  local c = Color(color or "#ffffff")
  hover.albedo_color = Color(c.r, c.g, c.b, 0.5)
end

-- номера шагов маршрута на клетках
local markKey = ""
function V.setRoute(w)
  local key = ""
  if w and w.floor == V.floor then
    for _, s in ipairs(w.route) do key = key .. s.x .. "," .. s.y .. ";" end
    key = w.id .. ":" .. key
  end
  if key == markKey then return end
  markKey = key
  if markRoot then markRoot:queue_free(); markRoot = nil end
  if key == "" then return end
  markRoot = node(world)
  local cells = {}
  for i, s in ipairs(w.route) do
    local k = s.x .. "," .. s.y
    cells[k] = cells[k] or { x = s.x, y = s.y, n = {} }
    table.insert(cells[k].n, i)
  end
  for _, c in pairs(cells) do
    local m = box(markRoot, V.wx(c.x), 0.015, V.wz(c.y) + 0.3, 0.62, 0.02, 0.3, "#ff6fa5")
    glow(m, "#d83a78", 0.6)
    text(markRoot, V.wx(c.x), 0.12, V.wz(c.y) + 0.42, table.concat(c.n, ", "), 0.24, "#ffffff")
  end
  for i = 1, #w.route do
    local a, b = w.route[i], w.route[i % #w.route + 1]
    local ax, az, bx, bz = V.wx(a.x), V.wz(a.y) + 0.3, V.wx(b.x), V.wz(b.y) + 0.3
    local len = math.sqrt((bx - ax) ^ 2 + (bz - az) ^ 2)
    local n = floor(len / 0.34)
    for k = 1, n - 1 do
      local t = k / n
      glow(ball(markRoot, ax + (bx - ax) * t, 0.06, az + (bz - az) * t, 0.035 + 0.025 * t, "#ff6fa5"), "#d83a78", 0.8)
    end
  end
end

-- ---------------- всплывающие надписи ----------------
function V.pop(e)
  if e.floor ~= V.floor or #pops > 40 then return end
  local l = text(fxRoot, V.wx(e.x), 1.85, V.wz(e.y), e.text, 0.22, e.color)
  pops[#pops + 1] = { n = l, t = 0, x = V.wx(e.x), z = V.wz(e.y) }
end

local launches = {}
function V.launch(e)
  if e.floor ~= V.floor then return end
  local r = node(fxRoot, V.wx(e.x), 0.12, V.wz(e.y) - 0.14)
  art.launchpad(r)
  launches[#launches + 1] = { n = r, t = 0, x = V.wx(e.x), z = V.wz(e.y) - 0.14 }
end

-- ---------------- каждый кадр ----------------
function V.update(dt, clock, selected)
  local key = stateKey()
  if key ~= shownKey then
    local prevFloor = shownKey:match("^(%d+;%d)")
    local head = V.floor .. ";" .. (sim.night() and 1 or 0)
    if prevFloor ~= head then buildFloor() end
    buildStations()
    shownKey = key
    markKey = "?"
  end

  local alive = {}
  local used = {}
  for _, w in ipairs(sim.S.workers) do
    if w.floor == V.floor then
      alive[w.id] = true
      local n = workerNodes[w.id]
      if not n then n = buildWorker(workerRoot, w); workerNodes[w.id] = n end
      n.shown = true
      -- стоящие в одной клетке расступаются
      local k = floor(w.x + 0.5) .. "," .. floor(w.y + 0.5)
      local i = used[k] or 0
      used[k] = i + 1
      local ox = (w.state == "walk") and 0 or (i % 2 == 1 and -1 or 1) * floor((i + 1) / 2) * 0.33
      local station = sim.stationAt(w.floor, floor(w.x + 0.5), floor(w.y + 0.5))
      local oz = (station and w.state ~= "walk") and 0.18 or 0
      if w.state == "queue" then oz = 0.42 end
      local tx, tz = V.wx(w.x) + ox, V.wz(w.y) + oz
      local p = n.root.position
      local k2 = min(1, dt * 14)
      if abs(p.x - tx) > 2 or abs(p.z - tz) > 2 then k2 = 1 end
      n.root.position = Vector3(p.x + (tx - p.x) * k2, 0, p.z + (tz - p.z) * k2)

      local moving = w.state == "walk"
      local want = 0
      if moving and w.dirx then want = math.atan(w.dirx, w.diry)
      elseif w.state == "work" and station then want = pi end
      local diff = (want - n.angle + pi) % (2 * pi) - pi
      n.angle = n.angle + diff * min(1, dt * 10)
      -- у стола сотрудник стоит боком, чтобы было видно мордочку
      local show = (w.state == "work" and station) and pi * 0.72 or n.angle
      n.root.rotation = Vector3(0, show, 0)

      local a = clock * 9 + n.phase
      local bob, tilt = 0, 0
      if moving then bob = abs(sin(a)) * 0.07; tilt = sin(a) * 0.09
      elseif w.state == "work" then bob = abs(sin(a * 0.6)) * 0.03
      elseif w.state == "sleep" then tilt = 1.2
      else bob = sin(clock * 2 + n.phase) * 0.012 end
      if w.state == "work" and w.act == "dance" then bob = abs(sin(a)) * 0.16; n.root.rotation = Vector3(0, clock * 6, 0) end
      n.body.position = Vector3(0, bob, 0)
      n.body.rotation = Vector3(0, 0, tilt)
      local hy = 0.38 + (w.state == "work" and sin(a * 1.8) * 0.07 or 0)
      n.hands[1].position = Vector3(-0.2, hy, w.state == "work" and 0.14 or 0.05)
      n.hands[2].position = Vector3(0.2, 0.76 - hy, w.state == "work" and 0.14 or 0.05)
      n.feet[1].position = Vector3(-0.09, 0.06 + (moving and max(0, sin(a)) * 0.09 or 0), 0.04)
      n.feet[2].position = Vector3(0.09, 0.06 + (moving and max(0, -sin(a)) * 0.09 or 0), 0.04)

      local msg = ""
      if w.state == "sleep" then msg = "z z z"
      elseif w.state ~= "walk" then msg = w.msg or "" end
      if w.state == "work" then msg = msg .. string.rep(".", floor(clock * 3) % 4) end
      if n.msg ~= msg then
        n.msg = msg
        n.state.text = msg
        n.state.font_color = Color((w.state == "blocked" or w.state == "queue") and "#ffb0a0" or (w.state == "idle" and "#ffe45e" or "#ffffff"))
      end
      n.ring.visible = selected == w
    end
  end
  for id, n in pairs(workerNodes) do
    if not alive[id] then n.root:queue_free(); workerNodes[id] = nil end
  end

  for i = #pops, 1, -1 do
    local p = pops[i]
    p.t = p.t + dt
    if p.t > 1.2 then p.n:queue_free(); table.remove(pops, i)
    else p.n.position = Vector3(p.x, 1.8 + p.t * 0.7, p.z) end
  end
  for i = #launches, 1, -1 do
    local r = launches[i]
    r.t = r.t + dt
    r.n.position = Vector3(r.x, 0.12 + r.t * r.t * 3, r.z)
    if r.t > 2.6 then r.n:queue_free(); table.remove(launches, i) end
  end
end

return V
