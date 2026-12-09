-- PBR-материалы (текстуры Poly Haven CC0, 2K). Трипланарная проекция:
-- текстура не растягивается на коробках любого размера.
local M = {}

local T = "res://assets/textures/"

-- id текстуры, масштаб (повторов на метр), цвет-множитель, шероховатость, металл
M.presets = {
  marble       = { tex = "marble_01", scale = 0.5 },
  marble_polish= { tex = "marble_checker", scale = 0.8, rough = 1.0 },
  marble_white = { tex = "marble_white", scale = 0.3, rough = 1.0 },
  marble_tiles = { tex = "marble_tiles", scale = 0.4 },
  roof_slate   = { tex = "roof_slates_02", scale = 0.35 },
  snow_ground  = { tex = "snow_floor", scale = 0.25, tint = Color(1.25, 1.3, 1.4) },
  marble_dark  = { tex = "marble_01", scale = 0.5, tint = Color(0.25, 0.24, 0.25) },
  parquet      = { tex = "herringbone_parquet", scale = 0.5, rough = 0.55 },
  parquet_diag = { tex = "diagonal_parquet", scale = 0.5 },
  planks_dark  = { tex = "dark_wooden_planks", scale = 0.4 },
  plaster      = { tex = "beige_wall_001", scale = 0.4 },
  stucco       = { tex = "white_stucco", scale = 0.4 },
  stucco_cream = { tex = "white_stucco", scale = 0.4, tint = Color(0.86, 0.82, 0.74), rough = 0.85 },
  snow         = { tex = "snow_floor", scale = 0.3, tint = Color(1.3, 1.35, 1.45) },
  slate        = { tex = "concrete_wall_008", scale = 0.3, tint = Color(0.22, 0.24, 0.28) },
  plaster_pat  = { tex = "patterned_plaster_wall", scale = 0.5 },
  panel_wood   = { tex = "dark_paneled_wood", scale = 0.5 },
  cherry       = { tex = "lacquered_cherry_wood", scale = 0.7 },
  brick        = { tex = "red_brick_03", scale = 0.5 },
  brick_dark   = { tex = "dark_brick_wall", scale = 0.5 },
  concrete     = { tex = "concrete_floor_02", scale = 0.3 },
  concrete_sm  = { tex = "smooth_concrete_floor", scale = 0.3 },
  concrete_wall= { tex = "concrete_wall_008", scale = 0.3 },
  painted      = { tex = "painted_concrete", scale = 0.3 },
  tiles        = { tex = "interior_tiles", scale = 0.6 },
  terrazzo     = { tex = "terrazzo_tiles", scale = 0.4 },
  granite      = { tex = "granite_tile_03", scale = 0.4 },
  cartago      = { tex = "grey_cartago_01", scale = 0.4 },
  cobble       = { tex = "cobblestone_floor_01", scale = 0.55 },
  cobble_wet   = { tex = "cobblestone_floor_01", scale = 0.55, rough = 0.45, tint = Color(0.8, 0.82, 0.88) },
  asphalt      = { tex = "asphalt_02", scale = 0.15 },
  grass        = { tex = "grass_path_2", scale = 0.15 },
  forest       = { tex = "forest_ground_04", scale = 0.2 },
  gravel       = { tex = "gravel_road", scale = 0.2 },
  corrugated   = { tex = "corrugated_iron", scale = 0.4 },
  container    = { tex = "container_side", scale = 0.25 },
  rust         = { tex = "rusty_metal_02", scale = 0.4 },
  metal        = { tex = "metal_plate", scale = 0.5 },
  velvet_red   = { tex = "velour_velvet", scale = 1.0, tint = Color(0.55, 0.08, 0.1) },
  velvet       = { tex = "velour_velvet", scale = 1.0 },
  carpet       = { tex = "dirty_carpet", scale = 0.5 },
  jacquard     = { tex = "floral_jacquard", scale = 0.8 },
  leather      = { tex = "brown_leather", scale = 0.8 },
  rubber       = { tex = "anti_skid_tiles", scale = 0.5 },
  hangar       = { tex = "hangar_concrete_floor", scale = 0.15 },
  sand         = { tex = "coast_sand_01", scale = 0.2 },
  plaster2     = { tex = "plastered_wall_02", scale = 0.4 },
  -- однотонные материалы
  black_gloss  = { color = Color(0.01, 0.01, 0.012), rough = 0.08, metal = 0.0 },
  white_gloss  = { color = Color(0.9, 0.9, 0.88), rough = 0.15 },
  gold         = { color = Color(1.0, 0.72, 0.32), rough = 0.25, metal = 1.0 },
  chrome       = { color = Color(0.9, 0.9, 0.92), rough = 0.08, metal = 1.0 },
  steel        = { color = Color(0.55, 0.56, 0.58), rough = 0.35, metal = 1.0 },
  glass        = { color = Color(0.6, 0.75, 0.8), rough = 0.02, metal = 0.6 },
  mirror       = { color = Color(0.95, 0.95, 0.95), rough = 0.0, metal = 1.0 },
  water        = { color = Color(0.02, 0.06, 0.08), rough = 0.03, metal = 0.3 },
  cloth_white  = { color = Color(0.92, 0.92, 0.9), rough = 0.85 },
  cloth_black  = { color = Color(0.02, 0.02, 0.02), rough = 0.9 },
  dark         = { color = Color(0.04, 0.04, 0.045), rough = 0.6 },
  screen       = { color = Color(0.02, 0.03, 0.05), rough = 0.05, emission = Color(0.2, 0.45, 0.9), energy = 0.6 },
  neon_pink    = { color = Color(1, 0.1, 0.6), emission = Color(1, 0.1, 0.6), energy = 6 },
  neon_cyan    = { color = Color(0.1, 0.9, 1), emission = Color(0.1, 0.9, 1), energy = 6 },
  neon_purple  = { color = Color(0.6, 0.1, 1), emission = Color(0.6, 0.1, 1), energy = 6 },
  lamp         = { color = Color(1, 0.9, 0.7), emission = Color(1, 0.85, 0.6), energy = 4 },
  window_warm  = { color = Color(1, 0.75, 0.45), emission = Color(1, 0.62, 0.32), energy = 1.1, rough = 0.1 },
  lamp_cold    = { color = Color(0.9, 0.95, 1), emission = Color(0.85, 0.92, 1), energy = 4 },
  red_light    = { color = Color(1, 0.05, 0.02), emission = Color(1, 0.05, 0.02), energy = 5 },
  green_light  = { color = Color(0.05, 1, 0.2), emission = Color(0.05, 1, 0.2), energy = 4 },
  invisible    = { hidden = true },
}

function M.apply(mesh, name, tint)
  local p = M.presets[name]
  if not p then
    if type(name) == "userdata" then
      mesh.albedo_color = name
      return
    end
    push_warning("нет материала " .. tostring(name))
    return
  end
  if p.hidden then mesh.visible = false return end
  if p.tex then
    local base = T .. p.tex .. "/" .. p.tex
    mesh.albedo_texture = base .. "_diff.jpg"
    mesh.normal_texture = base .. "_nor.jpg"
    mesh.orm_texture = base .. "_arm.jpg"
    mesh.uv1_triplanar = true
    local s = p.scale or 0.5
    mesh.uv1_scale = Vector3(s, s, s)
  end
  local c = tint or p.tint or p.color
  if c then mesh.albedo_color = c end
  if p.rough then mesh.roughness = p.rough end
  if p.metal then mesh.metallic = p.metal end
  if p.emission then
    mesh.emission = p.emission
    mesh.emission_energy = p.energy or 1
  end
end

return M
