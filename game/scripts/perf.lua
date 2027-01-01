-- Скорость: какие эффекты включать на каждом уровне качества, мелкие растения вдали, снижение качества при нехватке кадров.
local Q = {lvl = 2, auto = true}
local small, at, R = {}, 1, 95
local trees, ta, TS = {}, 1, 120
-- rs — докуда видны мелкие растения (м), ts — докуда деревья отбрасывают тени; остальное — настройки движка
local PRO = {
  [0] = {rs = 42, ts = 55, sh = .40, vsm = false, vox = 32, err = 3.5, thin = .5, part = .5, px = 3, tx = 8, gi = false},
  {rs = 62, ts = 80, sh = .50, vsm = false, vox = 32, err = 2.4, thin = .7, part = .7, px = 2, tx = 5, gi = false},
  {rs = 95, ts = 115, sh = .65, vsm = false, vox = 32, err = 1.5, thin = .9, part = 1, px = 1.5, tx = 3, gi = true},
  {rs = 160, ts = 200, sh = .9, vsm = true, vox = 64, err = 1, thin = 1, part = 1, px = 1, tx = 1, gi = true},
  {rs = 230, ts = 400, sh = 1, vsm = true, vox = 64, err = 1, thin = 1.2, part = 1, px = 0, tx = 0, gi = true}}
-- крупное видно всегда, мелочь — только рядом: её тысячи, и вдали она меньше нескольких точек
local BIG = {"rock", "cliff", "boulder", "tree", "trunk", "quiver", "namaqualand", "coast", "root_cluster"}
local function big(f) for _, k in ipairs(BIG) do if f:find(k, 1, true) then return true end end return false end

function Q.map(map)
  trees, ta = {}, 1; if map then for _, n in ipairs(map:get_children()) do if n.tree_type ~= nil then local q = n.position; trees[#trees + 1] = {n = n, x = q.x, y = q.y, z = q.z, v = true, k = tonumber(n.area_radius) or 0} end end end
  small, at = {}, 1; local p = map and map:get_node_or_null("Природа"); if not p then return end
  for _, n in ipairs(p:get_children()) do local f = tostring(n.mesh_file or ""); if f:find("tree", 1, true) and not f:find("dead", 1, true) then local q = n.position; trees[#trees + 1] = {n = n, x = q.x, y = q.y, z = q.z, v = true, k = 6} end
    if f ~= "" and not big(f) then local q = n.position; n.cast_shadow = Q.lvl >= 3; small[#small + 1] = {n = n, x = q.x, y = q.y, z = q.z, v = true, k = 1 + math.min(1, math.max(0, n.scale.y - .8)) * .5} end end
end
function Q.set(level, env)
  Q.lvl = level; local p = PRO[level] or PRO[2]; R, TS = p.rs, p.ts
  local s = function(k, v) ProjectSettings.set_setting("rendering/" .. k, v) end
  s("quality", level); s("shadows/distance_scale", p.sh); s("shadows/virtual", p.vsm); s("indirect/voxel_resolution", p.vox); s("geometry/max_error_px", p.err)
  s("lod/thinning_distance_scale", p.thin); s("particles/amount_scale", p.part); s("culling/min_pixels", p.px); s("shadows/min_texels", p.tx)
  if env then env.ssil_enabled = p.gi end
  for _, q in ipairs(small) do q.n.cast_shadow = level >= 3 end                            -- у травинок тени только на «Ультра»: иначе карта теней рисуется заново при каждом их появлении
end

-- за кадр проверяется двадцатая часть растений и деревьев
function Q.step(cam)
  local c = cam.position; local x, y, z = c.x, c.y, c.z
  local n = #trees
  for _ = 1, math.ceil(n / 20) do ta = ta % n + 1; local q = trees[ta]; local a, b, d = q.x - x, q.y - y, q.z - z; local r = TS + q.k; local v = a * a + b * b + d * d < (q.v and r * r * 1.1 or r * r); if v ~= q.v then q.v = v; q.n.cast_shadow = v end end
  n = #small
  for _ = 1, math.ceil(n / 20) do at = at % n + 1; local q = small[at]; local a, b, d = q.x - x, q.y - y, q.z - z; local r = R * q.k; local v = a * a + b * b + d * d < (q.v and r * r * 1.08 or r * r); if v ~= q.v then q.v = v; q.n.visible = v end end
end

-- если кадров не хватает даже при сниженной чёткости — на ступень проще; вернуть можно в настройках
local acc, cnt, bad, last = 0, 0, 0, nil
function Q.reset() acc, cnt, bad, last = 0, 0, 0, nil end
function Q.watch(now, lower)                                                              -- now — мс настоящего времени
  if last then local d = now - last; if d < 400 then acc = acc + d; cnt = cnt + 1 end end; last = now
  if acc < 3000 then return end
  local fps = cnt * 1000 / acc; acc, cnt = 0, 0; Q.fps = fps
  if fps < 44 and Q.lvl > 0 then bad = bad + (fps < 28 and 2 or 1); if bad >= 2 then bad = -1; lower(Q.lvl - 1, fps) end else bad = math.max(0, bad - 1) end
end
return Q
