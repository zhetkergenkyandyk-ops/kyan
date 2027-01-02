-- Скорость: какие эффекты включать на каждом уровне качества, мелкие растения вдали, снижение качества при нехватке кадров.
local Q = {lvl = 2, auto = true}
local small, at, R, seas = {}, 1, 95, {}
-- rs — докуда видны мелкие растения (м); l1, l2 — размер дерева на экране (пикс), с которого оно упрощается; far — какой доли дальнего леса не рисовать;
-- sres — точек в карте тени по стороне (0 — по качеству); wave — сколько узлов сетки волн вокруг камеры; остальное — настройки движка
local PRO = {
  [0] = {rs = 36, sh = .34, sres = 1024, vsm = false, vox = 32, err = 4, thin = .45, part = .45, px = 5, tx = 8, gi = false, l1 = 200, l2 = 130, far = .45, wave = 0},
  {rs = 58, sh = .45, sres = 1024, vsm = false, vox = 32, err = 2.6, thin = .65, part = .7, px = 2.5, tx = 5, gi = false, l1 = 150, l2 = 80, far = .2, wave = .5},
  {rs = 95, sh = .65, sres = 2048, vsm = false, vox = 32, err = 1.5, thin = .9, part = 1, px = 1.5, tx = 3, gi = true, l1 = 110, l2 = 44, far = 0, wave = 1},
  {rs = 160, sh = .9, sres = 0, vsm = true, vox = 64, err = 1, thin = 1, part = 1, px = 1, tx = 1, gi = true, l1 = 90, l2 = 28, far = 0, wave = 1},
  {rs = 230, sh = 1, sres = 0, vsm = true, vox = 64, err = 1, thin = 1.2, part = 1, px = 0, tx = 0, gi = true, l1 = 90, l2 = 24, far = 0, wave = 1.5}}
-- крупное видно всегда, мелочь — только рядом: её тысячи, и вдали она меньше нескольких точек
local BIG = {"rock", "cliff", "boulder", "tree", "trunk", "quiver", "namaqualand", "coast", "root_cluster"}
local function big(f) for _, k in ipairs(BIG) do if f:find(k, 1, true) then return true end end return false end

function Q.map(map)
  seas = {}; if map then for _, n in ipairs(map:get_children()) do if (tonumber(n.wave_detail) or 0) > 0 then seas[#seas + 1] = {n = n, d = n.wave_detail} end end end
  small, at = {}, 1; local p = map and map:get_node_or_null("Природа"); if not p then return end
  for _, n in ipairs(p:get_children()) do local f = tostring(n.mesh_file or ""); if f ~= "" and not big(f) then local q = n.position; n.cast_shadow = Q.lvl >= 3; small[#small + 1] = {n = n, x = q.x, y = q.y, z = q.z, v = true, k = 1 + math.min(1, math.max(0, n.scale.y - .8)) * .5} end end
end
function Q.set(level, env)
  Q.lvl = level; local p = PRO[level] or PRO[2]; R = p.rs
  local s = function(k, v) ProjectSettings.set_setting("rendering/" .. k, v) end
  s("quality", level); s("shadows/distance_scale", p.sh); s("shadows/sun_resolution", p.sres); s("shadows/virtual", p.vsm); s("indirect/voxel_resolution", p.vox); s("geometry/max_error_px", p.err)
  s("lod/thinning_distance_scale", p.thin); s("particles/amount_scale", p.part); s("culling/min_pixels", p.px); s("shadows/min_texels", p.tx)
  s("lod/lod1_pixels", p.l1); s("lod/lod2_pixels", p.l2); s("lod/tree_thinning", p.far)
  if env then env.ssil_enabled = p.gi end
  for _, q in ipairs(seas) do q.n.wave_detail = math.floor(q.d * p.wave) end
  for _, q in ipairs(small) do q.n.cast_shadow = level >= 3 end                            -- у травинок тени только на «Ультра»: иначе карта теней рисуется заново при каждом их появлении
end

-- за кадр проверяется двадцатая часть растений и деревьев
function Q.step(cam)
  local c = cam.position; local x, y, z = c.x, c.y, c.z
  local n = #small
  for _ = 1, math.ceil(n / 20) do at = at % n + 1; local q = small[at]; local a, b, d = q.x - x, q.y - y, q.z - z; local r = R * q.k; local v = a * a + b * b + d * d < (q.v and r * r * 1.08 or r * r); if v ~= q.v then q.v = v; q.n.visible = v end end
end

-- если кадров не хватает даже при сниженной чёткости — на ступень проще; вернуть можно в настройках
local acc, cnt, bad, last = 0, 0, 0, nil
function Q.reset() acc, cnt, bad, last = 0, 0, 0, nil end
function Q.watch(now, limit, lower)                                                              -- now — мс настоящего времени
  if last then local d = now - last; if d < 400 then acc = acc + d; cnt = cnt + 1 end end; last = now
  if acc < 3000 then return end
  local fps = cnt * 1000 / acc; acc, cnt = 0, 0; Q.fps = fps
  local goal = limit > 0 and math.min(limit, 60) or 60; local cpu, gpu = Engine.get_frame_cost()                -- процессор не успевает, а видеокарта свободна: упрощать картинку бесполезно
  if gpu > 0 and gpu < cpu * .7 and gpu < 700 / goal then bad = 0; return end
  if fps < goal * .73 and Q.lvl > 0 then bad = bad + (fps < goal * .47 and 2 or 1); if bad >= 2 then bad = -1; lower(Q.lvl - 1, fps) end else bad = math.max(0, bad - 1) end
end
return Q
