-- Бой: расставляет гнёзда и вышки, выпускает стаи, следит за лесом, рунами, потоками и победой.
local S = require("res://scripts/sim.lua")
local W = require("res://scripts/world.lua")
local F = require("res://scripts/fx.lua")
local A = require("res://scripts/abilities.lua")
local B = require("res://scripts/bots.lua")
local BIRDS = require("res://scripts/birds.lua")
local M = {}
local V, C = Vector3, Color
local rnd, sin, cos, pi, max, min, floor = math.random, math.sin, math.cos, math.pi, math.max, math.min, math.floor

M.PREP = 20                                                                            -- секунд на закупку до первой стаи
local N = "res://assets/nature/"
-- основания вышек: свои камни на каждой локации
local LOOK = {alps = {"namaqualand_boulder_05", 1.6}, amazon = {"rock_moss_set_01", 1.5}, coast = {"coast_rocks_05", 1.4}, canyon = {"namaqualand_boulder_03", 1.6}, taiga = {"namaqualand_boulder_06", 1.6}}

local function mesh(p, file, x, y, z, s, ry) return F.mk("MeshInstance3D", p, {mesh = 9, mesh_file = file, position = V(x, y, z), scale = type(s) == "number" and V(s, s, s) or s, rotation = V(0, ry or 0, 0)}) end

local function crystal(p, team, y, big)                                                 -- мягкий свет гнезда
  local c = S.TEAM[team].col
  F.mk("OmniLight3D", p, {position = V(0, y, 0), light_color = c, light_energy = big and 9 or 4, omni_range = big and 38 or 17, shadow_enabled = false})
  F.mk("GPUParticles3D", p, {position = V(0, y - 1, 0), amount = big and 130 or 40, lifetime = 3.2, emission_shape = 3, emission_radius = big and 7.5 or 2, direction = V(0, 1, 0), spread = .25, initial_velocity_min = .5, initial_velocity_max = 1.8, gravity = V(0, .25, 0), turbulence = .8,
    draw_mode = 0, scale_start = .12, scale_end = .02, color_start = C(c.r, c.g, c.b, .9), color_end = C(c.r, c.g, c.b, 0), emission_energy = 4})
end

local function tower(root, t, id)
  local g = W.height(t.x, t.z); local H = 10.5; local lk = LOOK[id]; local tm = S.TEAM[t.team]; local ph = t.lane * 1.7 + t.tier
  local n = F.mk("Node3D", root, {position = V(t.x, g, t.z), rotation = V(0, ph, 0)})
  for i = 0, 2 do local a = i * 2.1 + ph; mesh(n, N .. lk[1] .. ".glb", sin(a) * 2.1, -.5, cos(a) * 2.1, lk[2] * (1 - i * .16), a * 3) end
  -- ствол: сужающиеся колена коры
  for i = 0, 6 do local y = i * H / 7; local r = 1.02 - i * .075
    F.mk("MeshInstance3D", n, {mesh = 4, position = V(sin(i * 1.3) * .12, y + H / 14, cos(i * 1.7) * .12), rotation = V(sin(i * 2.2) * .05, i * .8, cos(i * 1.9) * .05), scale = V(r * 2, H / 7 * 1.12, r * 2), albedo_texture = "res://assets/props/bark.jpg", normal_texture = "res://assets/props/bark_n.jpg", roughness = .95, uv1_scale = V(2, 1, 2)}) end
  for i = 0, 4 do local a = i * 1.257 + .4                                               -- сучья держат гнездо
    F.mk("MeshInstance3D", n, {mesh = 4, position = V(sin(a) * 1.05, H - .7, cos(a) * 1.05), rotation = V(cos(a) * .85, 0, -sin(a) * .85), scale = V(.42, 2.1, .42), albedo_texture = "res://assets/props/bark.jpg", normal_texture = "res://assets/props/bark_n.jpg", roughness = .95}) end
  local nest = mesh(n, "res://assets/props/nest_small.glb", 0, H - .1, 0, 1); local egg = mesh(n, "res://assets/props/egg_" .. (t.team == 1 and "dawn" or "dusk") .. ".glb", 0, H + .3, 0, 1)
  egg.emission = tm.col; egg.emission_energy = .25
  local banner = F.mk("Node3D", n, {position = V(0, H + .6, 0)}); crystal(banner, t.team, 1)
  local u = S.base("tower", t.team, t.x, g + H + .6, t.z); u.maxhp = t.tier == 1 and 1650 or 2050; u.hp = u.maxhp; u.armor = t.tier == 1 and 8 or 11; u.dmg = t.tier == 1 and 74 or 92; u.atk = 1.15; u.range = 31; u.r = 2.6
  u.lane, u.tier, u.think, u.name = t.lane, t.tier, B.tower, (t.tier == 1 and "Дальняя вышка" or "Ближняя вышка"); u.locked = t.tier == 2
  local L, best = W.map.lanes[t.lane], 1e9; for i, p in ipairs(L) do local d = (p[1] - t.x) ^ 2 + (p[3] - t.z) ^ 2; if d < best then best, u.wp = d, i end end
  u.node = n; u.obs = W.add_obs(t.x, t.z, 1.3, g - 1, g + H - .5)
  u.fall = function()                                                                    -- вышка рушится
    W.del_obs(u.obs); banner:queue_free(); tween(n, "rotation", V(1.45, ph, 0), 1.7, "in"); tween(n, "position", V(t.x, g - 1.2, t.z), 2.4, "in")
    for _, x in ipairs(S.units) do if x.team == t.team and (x.kind == "tower" and x.lane == t.lane and x.tier == 2 and t.tier == 1 or x.kind == "nest" and t.tier == 2) then x.locked = false end end
  end
  return u
end

local function nest(root, team)
  local b = W.map.bases[team]; local g = W.height(b.x, b.z); local n = F.mk("Node3D", root, {position = V(b.x, g, b.z)})
  mesh(n, "res://assets/props/nest_big.glb", 0, .3, 0, 1, team); local e = mesh(n, "res://assets/props/eggs_" .. (team == 1 and "dawn" or "dusk") .. ".glb", 0, .5, 0, 1.15, team); e.emission = S.TEAM[team].col; e.emission_energy = .18
  for i = 0, 8 do local a = i * .698; mesh(n, N .. LOOK[W.id][1] .. ".glb", sin(a) * 9.6, -.9, cos(a) * 9.6, LOOK[W.id][2] * (.8 + (i % 3) * .18), a * 5) end
  crystal(n, team, 6, true)
  local u = S.base("nest", team, b.x, g + 3.4, b.z); u.maxhp = 3600; u.hp = 3600; u.armor = 12; u.r = 6.5; u.locked = true; u.name = "Главное гнездо"; u.dmg = 96; u.atk = .95; u.range = 33; u.think = B.tower; u.node = n; u.tier = 3
  return u
end

function M.spawn_wave()
  M.wave = M.wave + 1
  for team = 1, 2 do for lane = 1, 3 do
    local L = W.map.lanes[lane]
    for i = 1, 4 + (M.wave % 4 == 0 and 1 or 0) do
      local ranged = i == 4; local p = team == 1 and L[1] or L[#L]
      local u = S.base("creep", team, p[1] + (i - 2.5) * 2.4, p[2] + (i % 2) * 1.6, p[3] + (team == 1 and -1 or 1) * (12 + i))
      local g = 1 + (M.wave - 1) * .055; local big = i == 5
      u.maxhp = (ranged and 190 or 270) * g * (big and 1.9 or 1); u.hp = u.maxhp; u.dmg = (ranged and 23 or 15) * g * (big and 1.6 or 1); u.atk = 1.15; u.range = ranged and 17 or 5; u.speed = 11.5; u.turn = 1.1; u.armor = ranged and 0 or 2; u.r = big and 1.45 or 1.05
      u.lane, u.wp, u.ox, u.oy, u.oz, u.bounty, u.xpv = lane, team == 1 and 2 or #L - 1, (i - 2.5) * 2.2, (i % 2) * 1.5, ((i * 7) % 5 - 2) * 1.1, (ranged and 34 or 27) * (big and 2 or 1) + floor(M.wave * .6), (ranged and 48 or 38) * (big and 1.8 or 1); u.think = B.creep; u.flap = 2.2; u.name = ranged and "Скворец" or "Воробей"
      if not S.fast then u.vis = S.model(ranged and "starling" or "sparrow", big and 1.6 or 1, "c") end
    end
  end end
end

local function camp(c, i)
  c.n = 3; c.t = nil
  for k = 1, 3 do
    local u = S.base("jungle", 3, c.x + sin(k * 2.1) * 4, c.y + 5, c.z + cos(k * 2.1) * 4); local g = 1 + S.t / 420
    u.maxhp = 350 * g; u.hp = u.maxhp; u.dmg = 25 * g; u.atk = 1; u.range = 6; u.speed = 13; u.r = 1.2; u.armor = 2; u.hx, u.hy, u.hz = c.x, c.y + 5, c.z; u.camp = c; u.bounty = 42 + floor(S.t / 40); u.xpv = 62; u.think = B.wild; u.sleep = true; u.flap = 1.7; u.name = "Голубая сойка"
    if not S.fast then u.vis = S.model("jay", 1, "j") end
  end
end

local function boss()
  local p = W.map.boss; local b = {x = p.x or p[1], y = p.y or p[2], z = p.z or p[3]}; local g = 1 + S.t / 700
  local u = S.base("boss", 3, b.x, b.y + 16, b.z); u.maxhp = 5600 * g; u.hp = u.maxhp; u.dmg = 105 * g; u.atk = 1.7; u.range = 8; u.speed = 14; u.r = 4.2; u.armor = 9; u.hx, u.hy, u.hz = b.x, b.y + 15, b.z; u.think = B.wild; u.flap = .55; u.turn = .6; u.name = "Аргентавис"; u.bounty = 0
  if not S.fast then u.vis = S.model("argentavis", 1, "b") end
  S.boss = u; S.ev("boss_up", u)
end

local RUNE = {{"haste", "Руна ветра", C(.45, .95, 1)}, {"amp", "Руна когтей", C(1, .35, .2)}, {"regen", "Руна росы", C(.4, 1, .5)}, {"shield", "Руна скорлупы", C(1, .9, .6)}, {"invis", "Руна тумана", C(.8, .7, 1)}}
M.RUNE = RUNE
local function rune_on(r)
  r.on = true; r.kind = RUNE[rnd(#RUNE)]
  if r.node then r.node.visible = true; r.p.color_start = C(r.kind[3].r, r.kind[3].g, r.kind[3].b, .9); r.p.color_end = C(r.kind[3].r, r.kind[3].g, r.kind[3].b, 0); r.l.light_color = r.kind[3]; r.p.emitting = true; r.m.emission = r.kind[3] end
end

local NAMES = {"Кречет", "Буран", "Алтай", "Зарница", "Туман", "Ирбис", "Гроза", "Самал", "Вихрь", "Ястреб", "Тайфун", "Искра", "Полынь", "Ветер", "Жулдыз", "Комета", "Стужа", "Рассвет", "Каспий", "Шторм", "Пепел", "Янтарь"}

-- opt: map, bird, team, diff (1..3), fast (без моделей), auto (без игрока)
function M.start(root, opt)
  W.load(opt.map); S.fast = opt.fast; F.mute = opt.fast; S.reset(root); S.on = opt.on or {}
  B.reset(); B.skill = ({.45, .8, 1.25})[opt.diff or 2]; S.bots_k = ({.45, .6, .95})[opt.diff or 2]
  local df = opt.diff or 2; B.sight, B.react, B.miss, B.hunters = ({32, 40, 48})[df], ({.95, .6, .3})[df], ({.42, .28, .12})[df], ({1, 2, 3})[df]
  M.wave, M.next, M.camps, M.phase, M.opt = 0, M.PREP, {}, "prep", opt; S.runes, S.thermals, S.boss, S.player = {}, {}, nil, nil
  S.ceil = max(W.map.bases[1].y, 10) + W.CEIL - 14; M.boss_t = 150
  M.nests = {nest(root, 1), nest(root, 2)}; S.nests = M.nests; for _, t in ipairs(W.map.towers) do tower(root, t, opt.map) end
  for i, c in ipairs(W.map.camps) do M.camps[i] = {x = c.x or c[1], y = c.y or c[2], z = c.z or c[3], t = 25} end
  for i, r in ipairs(W.map.runes) do
    local q = {x = r.x or r[1], y = W.floor(r.x or r[1], r.z or r[3]) + 10, z = r.z or r[3], t = 45}; S.runes[i] = q
    if not S.fast then q.node = F.mk("Node3D", root, {position = V(q.x, q.y, q.z), visible = false}); q.m = mesh(q.node, "res://assets/props/egg_dawn.glb", 0, -.9, 0, .95); q.m.emission_energy = 1.2; q.l = F.mk("OmniLight3D", q.node, {light_energy = 5, omni_range = 15, shadow_enabled = false})
      q.p = F.mk("GPUParticles3D", q.node, {amount = 90, lifetime = 1.6, emission_shape = 3, emission_radius = 1.7, direction = V(0, 1, 0), spread = .3, initial_velocity_min = .6, initial_velocity_max = 2, gravity = V(0, .4, 0), turbulence = 1.5, draw_mode = 0, scale_start = .15, scale_end = .02, emission_energy = 4.5}) end
  end
  for i, t in ipairs(W.map.thermals) do
    local q = {x = t.x or t[1], y = t.y or t[2], z = t.z or t[3], r = 10}; S.thermals[i] = q
    if not S.fast then F.mk("GPUParticles3D", root, {position = V(q.x, q.y + 1, q.z), amount = 70, lifetime = 5.5, emission_shape = 3, emission_radius = 7, direction = V(0, 1, 0), spread = .08, initial_velocity_min = 5, initial_velocity_max = 9, gravity = V(0, 0, 0), turbulence = 1.4, draw_mode = 1,
      texture = "res://ui/p_feather.png", scale_start = .20, scale_end = .3, spin = 2, color_start = C(1, .97, .85, .6), color_end = C(1, .97, .85, 0), emission_energy = 1.1}) end
  end
  -- составы: игрок + боты, без повторов
  local used = {}; if opt.bird then used[opt.bird] = true end
  local pool = {}; for _, b in ipairs(BIRDS.list) do if not used[b.id] then pool[#pool + 1] = b.id end end
  for i = #pool, 2, -1 do local j = rnd(i); pool[i], pool[j] = pool[j], pool[i] end
  local names = {}; for i, v in ipairs(NAMES) do names[i] = v end; for i = #names, 2, -1 do local j = rnd(i); names[i], names[j] = names[j], names[i] end
  local pt = opt.team or 1; local lanes = {1, 2, 3, 2, 3}
  for team = 1, 2 do for slot = 1, 5 do
    local me = team == pt and slot == 3 and not opt.auto; local id = me and opt.bird or (opt.lineup and opt.lineup[team] and opt.lineup[team][slot]) or table.remove(pool)
    local h = S.hero(id, team, slot, me and (opt.name or "Вы") or table.remove(names), not me); h.lane = lanes[slot]; h.jungler = slot == 5
    if me then S.player = h; h.player = true; h.think = nil else h.think = B.hero; B.learn(h) end
  end end
  S.t = 0; return S.player
end

local function thermals(dt)
  for _, q in ipairs(S.thermals) do for _, h in ipairs(S.heroes) do
    if not h.dead then local x, z = h.x - q.x, h.z - q.z; if x * x + z * z < q.r * q.r then S.add(h, "wind", 1.5, .22); if not h.mo and h.wy > -.3 then h.vy = h.vy + 16 * dt end; if h.player and not h.in_th then h.in_th = true; S.ev("thermal", h) end elseif h.in_th and x * x + z * z < 900 then h.in_th = false end end
  end end
end

local acc = 0
function M.step(dt)
  if M.phase == "end" then return end
  S.step(dt); thermals(dt); B.team(1, dt); B.team(2, dt)
  if S.t >= M.next then if M.phase == "prep" then M.phase = "play"; S.ev("start") end; M.next = M.next + 27; M.spawn_wave() end
  for i, c in ipairs(M.camps) do if c.t and S.t >= c.t then camp(c, i) end end
  if (not S.boss or S.boss.dead) and S.t >= M.boss_t then boss() elseif S.boss and S.boss.dead and M.boss_t < S.t and S.boss.died + .1 > S.t then M.boss_t = S.t + 200 end
  for _, r in ipairs(S.runes) do
    if not r.on then if S.t >= r.t then rune_on(r) end
    else
      if r.node then r.node.rotation = V(0, S.t * 1.4, 0) end
      for _, h in ipairs(S.heroes) do if not h.dead and r.on and (h.x - r.x) ^ 2 + (h.y - r.y) ^ 2 + (h.z - r.z) ^ 2 < 20 then
        r.on = false; r.t = S.t + 80; if r.node then r.node.visible = false; r.p.emitting = false end; local k = r.kind; local a = k[1]
        if a == "haste" then S.add(h, a, 14, .45); S.add(h, "free", 14) elseif a == "amp" then S.add(h, a, 20, .5) elseif a == "regen" then S.add(h, a, 12, h.maxhp * .06 / S.HEALK); h.stam = h.maxstam elseif a == "shield" then S.add(h, a, 25, 220 + S.t * .3) else S.add(h, a, 16); S.add(h, "ambush", 16) end
        F.burst("burst", r.x, r.y, r.z, k[3], .8); F.snd("rune", r.x, r.y, r.z, .8); S.ev("rune", h, k); break end end
    end
  end
  if S.over and not M.done then M.done = S.t; M.phase = "over" end
  if M.done and S.t - M.done > 5 then M.phase = "end"; M.done = nil; S.ev("finish", S.over) end
end

return M
