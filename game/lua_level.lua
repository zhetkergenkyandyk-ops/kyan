-- Загрузка уровня: рельеф, геометрия, модели, трава, лампы.
local L = {}
L.data = nil
local function mesh(parent, file, pos, rot, scale)
  local m = MeshInstance3D.new()
  m.mesh = "Файл glTF"; m.mesh_file = file
  if pos then m.position = pos end
  if rot then m.rotation = rot end
  if scale and scale ~= 1 then m.scale = Vector3(scale, scale, scale) end
  parent:add_child(m)
  return m
end
L.mesh = mesh
local GLTF = {tree_a=1,tree_b=1,tree_c=1,tree_d=1,tree_e=1,tree_f=1}
function L.model(name) return "res://models/" .. name .. (GLTF[name] and ".gltf" or ".glb") end
local SMALL = {grass_tall_a=1,grass_tall_b=1,grass2=1,weed=1,nettle=1,shrub_03_a=1,shrub_03_b=1,shrub_03_c=1,shrub_03_d=1,grass_large_a=1,grass_mid_a=1,dry_branches_a=1,dry_branches_b=1,dry_branches_c=1,bark_debris=1}
function L.load(world, name, opt)
  opt = opt or {}
  local d = require("levels/" .. name)
  L.data = d
  local root = Node3D.new(); root.name = "Level"; world:add_child(root); L.root = root
  if d.terrain then
    local t = Terrain3D.new(); t.name = "Terrain"
    t.generator = "Ровный"; t.size = d.size; t.resolution = d.res; t.data_file = "res://levels/" .. d.terrain
    local tex = opt.tex or d.tex
    for k, v in ipairs(tex) do
      t:set("layer" .. k .. "_texture", "res://tex/" .. v[1] .. "_d.jpg"); t:set("layer" .. k .. "_normal", "res://tex/" .. v[1] .. "_n.jpg")
      t:set("layer" .. k .. "_tile", v[2]); t:set("layer" .. k .. "_roughness", opt.wet and 0.55 or 0.93)
      if opt.tint then t:set("layer" .. k .. "_tint", opt.tint) elseif v[1] == "burned_ground_01" then t:set("layer3_tint", Color(.5, .47, .45)) elseif v[1] == "road_damaged" then t:set("layer3_tint", Color(.72, .86, .98)) elseif k == 4 then t:set("layer4_tint", Color(1, 1.02, 1.04)) end
    end
    t.slope_layer = 4; t.slope_angle = math.rad(50); t.normal_strength = 1.3; t.lod_distance = 90
    root:add_child(t); L.terrain = t; L.tiles = tex
  end
  local body = StaticBody3D.new(); body.name = "Geo"; root:add_child(body)
  local c = mesh(body, "res://levels/" .. d.col); c.visible = false
  local cs = CollisionShape3D.new(); cs.shape = "ConcavePolygonShape3D"; body:add_child(cs)
  for _, f in ipairs(d.geo) do mesh(root, "res://levels/" .. f) end
  for m, list in pairs(d.props) do
    local file = L.model(m)
    for _, p in ipairs(list) do
      local n = mesh(root, file, Vector3(p[1], p[2], p[3]), Vector3(p[6], p[4], p[7]), p[5])
      if SMALL[m] then n.cast_shadow = false end
    end
  end
  for _, l in ipairs(d.lights or {}) do
    local o = OmniLight3D.new(); o.position = Vector3(l[1], l[2], l[3]); o.light_color = Color(l[4], l[5], l[6]); o.light_energy = l[7] * (opt.lamp or 1); o.omni_range = l[8]; o.shadow_enabled = true
    root:add_child(o)
    if l[9] == 1 then local f = LightFlicker3D.new(); f.amount = 0.25; f.speed = 6; o:add_child(f) end
  end
  if opt.grass ~= 0 then
    for i, g in ipairs(d.grass or {}) do
      local gr = Grass3D.new(); gr.position = Vector3(g[1], 0, g[2]); gr.size = Vector2(g[3], g[4]); gr.density = (opt.grass or 1) * 60; gr.blade_height = 0.30; gr.height_random = 0.8; gr.blade_width = 0.016
      gr.color_base = Color(0.13, 0.11, 0.06); gr.color_tip = Color(0.40, 0.34, 0.20); gr.dry_amount = 0.75; gr.dry_color = Color(0.50, 0.42, 0.27); gr.flowers = 0; gr.lod_distance = 28; gr.seed = i
      root:add_child(gr)
    end
  end
  return d
end
function L.tile(k) if L.terrain and is_instance_valid(L.terrain) then for i, v in ipairs(L.tiles) do L.terrain:set("layer" .. i .. "_tile", v[2] * k) end end end
return L
