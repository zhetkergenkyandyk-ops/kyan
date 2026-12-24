-- Охотники: патруль, подозрение, поиск, погоня, драка, смерть и расчленение
local U = load("res://scripts/util.lua")
local F = load("res://scripts/fx.lua")
local A = load("res://scripts/anim_data.lua")
local SP = load("res://scripts/wounds.lua")
local E = {}
local G
local dt_ = 0
local KIND = {
  orderly = { hp = 110, walk = 1.0, run = 3.5, aw = .65, ar = 3.24, dmg = 20, cd = 1.5, r = 1.55, voice = 1 },
  hunter = { hp = 90, walk = 1.2, run = 4.0, aw = 1.16, ar = 3.55, dmg = 17, cd = 1.2, r = 1.5, voice = 2 },
  runner = { hp = 60, walk = 1.35, run = 4.8, aw = 1.31, ar = 3.71, dmg = 12, cd = .85, r = 1.35, voice = 3 },
  director = { hp = 700, walk = 1.3, run = 4.4, aw = .75, ar = 4.09, dmg = 21, cd = 1.6, r = 1.95, voice = 4 } }
E.KIND = KIND; for k, v in pairs(KIND) do local s = A.speed[k]; v.aw, v.ar = s.walk, s.run end
local VN = {}
local CAPS = "cap_head,cap_arm_r,cap_arm_l"
function E.init(g) G = g; VN = {}; E.bl = {}; E.list = {}; E.lastb = nil; G.enemies = E.list end
local function att(m, bone, x) local b = BoneAttachment3D.new(); b.bone = bone; m:add_child(b); if x then b:add_child(x) end; return b end
E.att = att
-- ---------- раны: кровь идёт только из места удара и стекает вниз ----------
E.bl = {}
function E.wound(o, spot, r, len) -- o = { m = сетка, model = имя }; r — размер (м), len — длина потёка (м)
  local s = SP[o.model] and SP[o.model][spot]; if not s then return end; o.wl = o.wl or {}
  local w; for _, q in ipairs(o.wl) do if q.k == spot then w = q end end
  if w then w.r = math.min(math.max(w.r, r) + r * .25, .16); w.len = math.min(math.max(w.len, len) + len * .3, .9); w.t = math.min(w.t, .5) else if #o.wl >= 8 then local j; for i, q in ipairs(o.wl) do if q.sp then j = i end end; if not j then return end; table.remove(o.wl, j) end; w = { k = spot, p = s, r = r, len = len, t = 0 }; o.wl[#o.wl + 1] = w end
  E.bl[o] = 0; E.bleed_one(o)
end
function E.bleed_one(o) local t = {}; for i, w in ipairs(o.wl) do local a = 1 - math.exp(-w.t * 3.2); local b = 1 - math.exp(-w.t * .75); t[i] = string.format("%.3f,%.3f,%.3f,%.3f,%.2f", w.p[1], w.p[2], w.p[3], w.r * (.30 + .70 * a), w.sp and w.len or w.len * b) end; o.m.wounds = table.concat(t, ";") end
function E.bleed(dt) for o, c in pairs(E.bl) do c = c + dt; local live = false; for _, w in ipairs(o.wl) do w.t = w.t + dt; if w.t < 6 then live = true end end; if c > .07 then c = 0; E.bleed_one(o) end; E.bl[o] = live and c or nil end end
function E.wounds_now(m, model, list) local o = { m = m, model = model, wl = {} }; for _, q in ipairs(list) do local s = SP[model] and SP[model][q[1]]; if s then o.wl[#o.wl + 1] = { p = s, r = q[2], len = q[3], t = 9 } end end; E.bleed_one(o) end
-- брызги: летят от раны p на тех, кто рядом (Марк, другие охотники), и ложатся на ближнюю к ране сторону
local SF, SB = { "chest", "belly", "chest_l", "belly_r", "arm_r", "arm_l", "brow", "thigh", "hand" }, { "back_r", "back_l", "kidney", "spine", "nape" }
function E.splash(p, d, k)
  local function on(o, yaw)
    local q = o.b.position; local x, z = p.x - q.x, p.z - q.z; local l = math.sqrt(x * x + z * z); if l < .3 or l > .9 + .5 * k or p.y > 2.3 then return end
    if l > .95 and d.x * x + d.z * z > 0 then return end; local L = U.ang(yaw, math.atan(x, z)) < 1.45 and SF or SB
    for _ = 1, k > 1.1 and 2 or 1 do local n = L[randi_range(1, #L)]; local s = SP[o.model] and SP[o.model][n]; if s then
      o.wl = o.wl or {}; local w, c; c = 0; for _, v in ipairs(o.wl) do if v.sp then c = c + 1; if v.k == "+" .. n then w = v end end end
      local r = math.min(math.max(.075 * k * (1.5 - l * .6), .05), .13) * (n == "brow" and .7 or 1)
      if w then w.r = math.min(w.r + r * .3, .19) elseif c < 5 and #o.wl < 8 then o.wl[#o.wl + 1] = { k = "+" .. n, sp = true, p = { s[1] + randf_range(-.03, .03), s[2] + randf_range(-.04, .04), s[3] }, r = r, len = 5, t = 9 } end
      E.bl[o] = E.bl[o] or 0; E.bleed_one(o) end end
  end
  local P = G.pl; if P and P.b and not P.dead then on(P, P.yaw) end; for _, e in ipairs(E.list) do if e.active then on(e, e.yaw) end end
end
F.splash = E.splash
local FRONT, BACK = { "chest", "belly", "chest_l", "belly_r" }, { "back_r", "back_l", "kidney", "spine" }
function E.weapon(m, file, bone) local w = MeshInstance3D.new(); w.mesh = 9; w.mesh_file = "res://props/w_" .. file .. ".glb"; return att(m, bone or "grip_r", w), w end

function E.spawn(kind, x, z, wpn, patrol, pause, tag, idx)
  local K = KIND[kind]; local b = CharacterBody3D.new(); b.collision_layer = 4; b.collision_mask = 3
  local c = CollisionShape3D.new(); c.shape = 2; c.radius = kind == "director" and .38 or .27; c.height = kind == "director" and 2.05 or 1.75; c.position = Vector3(0, c.height / 2 + .01, 0); b:add_child(c)
  local m = MeshInstance3D.new(); m.mesh = 9; local mdl = kind; if kind ~= "director" then VN[kind] = (VN[kind] or 0) + 1; if VN[kind] % 2 == 0 then mdl = kind .. "2" end end; m.mesh_file = "res://models/" .. mdl .. ".glb"; if kind ~= "director" then m.hidden_parts = CAPS end; b:add_child(m); b.position = Vector3(x, .01, z); G.root:add_child(b)
  local e = { b = b, m = m, col = c, kind = kind, model = mdl, K = K, hp = K.hp, x = x, z = z, yaw = 0, state = "patrol", patrol = patrol, pi = 1, pause = pause or 1, wait = randf() * 1.5, see = 0, t = 0, tag = tag, idx = idx, cd = 0, hid = {}, lost = 0, th = randf() * .2, voice = randf_range(4, 14), step = 0, vy = 0 }
  if wpn then e.wa, e.wm = E.weapon(m, wpn) end; e.wpn = wpn
  e.neck = att(m, "neck"); e.chest = att(m, "spine2"); e.head = att(m, "head"); e.armr = att(m, "upperarm_r"); e.arml = att(m, "upperarm_l")
  e.mark = Label3D.new(); e.mark.text = ""; e.mark.font_size = .17; e.mark.max_distance = 22; e.mark.position = Vector3(0, K.hp > 500 and 2.5 or 2.12, 0); b:add_child(e.mark)
  if #patrol > 1 then e.yaw = U.yaw_to(x, z, patrol[1][1], patrol[1][2]) elseif tag == "rush" then e.yaw = math.pi / 2 end
  e.hp = e.hp * (kind == "director" and 1 or G.DIF.hp)
  if (kind == "hunter" or kind == "orderly" and VN[kind] % 2 == 1) and tag ~= "rush" then -- нагрудный фонарь
    local l = SpotLight3D.new(); l.light_color = kind == "hunter" and Color(.86, .94, 1, 1) or Color(1, .86, .62, 1); l.light_energy = 9; l.spot_range = 11; l.spot_angle = 21; l.light_size = .03; l.shadow_enabled = false; l.position = Vector3(.13, 1.36, .24); l.rotation = Vector3(-.10, math.pi, 0); m:add_child(l); e.torch = l
    local s = MeshInstance3D.new(); s.mesh = 2; s.radius = .026; s.height = .052; s.shading_mode = 0; s.albedo_color = Color(1, 1, 1, 1); s.emission = l.light_color; s.emission_energy = 9; s.cast_shadow = false; s.position = Vector3(.13, 1.36, .20); m:add_child(s); e.lens = s
  end
  e.home = patrol[1]; if tag == "rush" then e.state = "wait"; end
  b.visible = false; m.rotation = Vector3(0, e.yaw, 0); E.play(e, "idle", 0); E.list[#E.list + 1] = e; G.chars[#G.chars + 1] = b; return e
end
function E.play(e, clip, blend, spd, loop, from) if e.clip == clip and loop ~= false and not from then if spd then e.m.animation_speed = spd end return end; e.clip = clip; return e.m:play_animation(clip, blend or .2, spd or 1, loop ~= false, from or 0) end
local function bark(e, a, b, chance) if G.t - (E.lastb or -9) > 2.2 and randf() < (chance or 1) then E.lastb = G.t; if e.kind == "runner" then U.snd(U.pick("growl1", "growl3"), e.b.position + Vector3(0, 1.6, 0), .8) elseif e.kind ~= "director" then U.snd("t_" .. (e.K.voice == 1 and a or b), e.b.position + Vector3(0, 1.6, 0), .95) end end end
E.bark = bark
local function face(e, yaw, dt, k) e.yaw = lerp_angle(e.yaw, yaw, math.min(dt * (k or 7), 1)); e.m.rotation = Vector3(0, e.yaw, 0) end
local function dist(e, p) return math.sqrt((e.b.position.x - p.x) ^ 2 + (e.b.position.z - p.z) ^ 2) end
E.dist = dist
-- идти по пути; true — дошёл
local function go_to(e, x, z, spd, dt)
  local p = e.b.position; e.rep = (e.rep or 0) - dt
  if not e.path or (e.rep <= 0 and ((e.gx - x) ^ 2 + (e.gz - z) ^ 2 > .16)) or e.gx == nil then e.rep = .35 + randf() * .15; e.gx, e.gz = x, z; if U.clear(p.x, p.z, x, z) then e.path = { { p.x, p.z }, { x, z } } else e.path = U.path(p.x, p.z, x, z) end; e.pn = 2; if not e.path then e.b.velocity = Vector3(0, -2, 0); return true, true end end
  local q = e.path[e.pn]; if not q then e.path = nil; return true end
  local dx, dz = q[1] - p.x, q[2] - p.z; local d = math.sqrt(dx * dx + dz * dz)
  if d < (e.pn < #e.path and .3 or .22) then e.pn = e.pn + 1; if e.pn > #e.path then e.path = nil; return true end; return false end
  face(e, math.atan(dx, dz), dt, 8); e.want = Vector3(dx / d * spd, -2, dz / d * spd)
  -- застрял: пересчитать путь
  e.stuck = (e.stuck or 0) + dt; if e.stuck > .6 then if e.sx and (e.sx - p.x) ^ 2 + (e.sz - p.z) ^ 2 < .02 then e.path = nil; e.want = Vector3(math.cos(e.yaw) * spd * .6, -2, -math.sin(e.yaw) * spd * .6); if e.state == "patrol" then e.wait = .5 end end; e.sx, e.sz, e.stuck = p.x, p.z, 0 end
  return false
end
local function loco(e, run) local v = e.b.velocity; local s = math.sqrt(v.x ^ 2 + v.z ^ 2); if s < .15 then E.play(e, e.state == "chase" and "ready" or e.state == "search" and "search" or e.state == "sus" and "search" or "idle", .25) elseif run then E.play(e, "run", .22, clamp(s / e.K.ar, .6, 1.4)) else E.play(e, "walk", .25, clamp(s / e.K.aw, .6, 1.9)) end
  if s > .3 then e.step = e.step + s * dt_; local L = run and 1.25 or .72; if e.step > L then e.step = 0; U.snd("step_" .. G.surface(e.b.position) .. randi_range(1, 4), e.b.position, run and .75 or .5, e.kind == "director" and .7 or .92) end end
end
function E.alert(e, quiet)
  if e.state == "chase" or e.state == "dead" or e.state == "exec" or e.boss then return end
  e.state = "chase"; e.t = 0; e.see = 1; e.lost = 0; e.path = nil; e.mark.text = "!"; e.mark.font_color = Color(1, .15, .1, 1)
  if G.sc then G.sc.seen = G.sc.seen + 1 end
  if not quiet then U.ui("alert", .5); bark(e, U.pick("see1", "see2"), "see3") end
  for _, o in ipairs(E.list) do if o ~= e and o.active and (o.state == "patrol" or o.state == "sus" or o.state == "search") and (o.b.position - e.b.position):length() < 9 and U.path(o.b.position.x, o.b.position.z, e.b.position.x, e.b.position.z, 900) then o.state = "sus"; o.sp = G.pl.b.position; o.t = 0; o.path = nil end end
end
-- шум в точке, радиус r (м)
function E.noise(p, r, kind)
  for _, e in ipairs(E.list) do
    if e.active and (e.state == "patrol" or e.state == "sus" or e.state == "search" or e.state == "wait2") then
      local d = dist(e, p)
      if d < r then local ok = d < 1.5 or U.see(Vector3(e.b.position.x, 1.5, e.b.position.z), Vector3(p.x, 1.5, p.z)); if not ok then local q, l = U.path(e.b.position.x, e.b.position.z, p.x, p.z, 1500); ok = q and l < r * 1.15 end
        if ok then if e.state ~= "sus" then bark(e, "hear1", "hear2", kind == "step" and .5 or 1) end; e.state = "sus"; e.sp = Vector3(p.x + randf_range(-.4, .4), 0, p.z + randf_range(-.4, .4)); e.t = 0; e.path = nil; e.mark.text = "?"; e.mark.font_color = Color(1, .85, .3, 1); e.see = math.max(e.see, .25) end end
    end
  end
end
-- фонари: качаются, шарят при поиске, тень только у двух ближайших
function E.torches(dt)
  local near = {}
  for _, e in ipairs(E.list) do if e.torch and e.active then
    if e.state == "dead" or e.state == "exec" then
      if e.state == "dead" and not e.tdrop then e.tdrop = 5 + randf() * 6; e.torch.position = Vector3(.3, .10, .5); e.torch.rotation = Vector3(.05, randf() * 6.28, 0); e.lens.position = Vector3(.3, .05, .5); e.torch.shadow_enabled = false end
      if e.tdrop and e.tdrop > 0 then e.tdrop = e.tdrop - dt; local k = e.tdrop < 1.5 and randf() < .5 and .1 or 1; if e.tdrop <= 0 then k = 0; e.lens.visible = false; e.torch.visible = false end; e.torch.light_energy = 3.5 * k end
    else
      local t = G.t + (e.idx or 0) * 1.7; local s = e.state == "search" and .55 or e.state == "sus" and .22 or e.state == "chase" and .04 or .16; e.ty = math.sin(t * (e.state == "search" and 1.7 or .8)) * s
      e.torch.rotation = Vector3(-.10 + math.sin(t * 5.1) * .012, math.pi + e.ty, 0); e.torch.light_energy = 9 * (randf() < .01 and .4 or 1); near[#near + 1] = { dist(e, G.pl.b.position), e }
    end end end
  table.sort(near, function(a, b) return a[1] < b[1] end); for i, q in ipairs(near) do local s = i <= 2 and q[1] < 13; if q[2].tsh ~= s then q[2].tsh = s; q[2].torch.shadow_enabled = s end end
end
-- ---------- урон ----------
function E.hidepart(e, part, cap) e.hid[part] = true; local h = {}; for _, p in ipairs { "head", "arm_r", "arm_l" } do if e.hid[p] then h[#h + 1] = p else h[#h + 1] = "cap_" .. p end end; e.m.hidden_parts = table.concat(h, ",") end
function E.cut(e, part, dir, hold)
  if e.hid[part] or e.kind == "director" then return end
  E.hidepart(e, part); if part == "head" then E.wound(e, "stump", .095, .50); E.wound(e, "stump_b", .095, .42) else E.wound(e, part == "arm_r" and "sho_r" or "sho_l", .10, .45) end; local a = part == "head" and e.neck or part == "arm_r" and e.armr or e.arml; local p = a.global_position
  if part == "arm_r" and e.wa then e.wa.visible = false; F.gib("res://props/w_" .. e.wpn .. ".glb", p, Vector3(dir.x, 1, dir.z), nil, .05) end
  U.snd(U.pick("chop1", "chop2"), p, 1); F.hit(p, dir, 1.6); F.gibs(p, 3, .8); local file = "res://models/" .. e.model .. "_" .. part .. ".glb"
  if hold then local m = MeshInstance3D.new(); m.mesh = 9; m.mesh_file = file; m.position = Vector3(0, -.16, 0); local h = att(G.pl.m, "grip_l", m); return h end
  F.gib(file, p, Vector3(dir.x * 1.6 + randf_range(-.4, .4), 1.9, dir.z * 1.6 + randf_range(-.4, .4)), nil, part == "head" and .10 or .06, Vector3(0, e.yaw, 0))
end
function E.die(e, clip, dir, quiet)
  if e.state == "dead" then return end
  e.state = "dead"; e.t = 0; e.mark.text = ""; e.col.disabled = true; e.b.collision_layer = 0; e.b.velocity = Vector3(0, 0, 0); G.kills = (G.kills or 0) + 1; G.dead[#G.dead + 1] = e
  if clip then local l = E.play(e, clip, .12, 1, false) or 2; G.root:get_tree():create_timer(l * .8, function() local p = e.chest.global_position; F.pool(p.x, p.z, randf_range(1.2, 1.9), 11); U.snd("thud", p, .8) end) else local p = e.chest.global_position; F.pool(p.x, p.z, randf_range(1.4, 2.1), 11) end
  if not quiet then U.snd("e_die" .. randi_range(1, 4), e.b.position + Vector3(0, 1.4, 0), .9); E.noise(e.b.position, 6) end
  if e.on_dead then e.on_dead(e) end
end
function E.hurt(e, dmg, from, wpn, headshot, spot)
  if e.state == "dead" or e.state == "exec" or e.state == "wait" then return end
  local p = e.b.position; local d = Vector3(p.x - from.x, 0, p.z - from.z); d = d:length() > .01 and d:normalized() or Vector3(0, 0, 1)
  if e.stun and e.stun > 0 then dmg = dmg * 1.8 end; local aware = e.state == "chase" or e.boss; if not aware then dmg = dmg * 2 end
  e.hp = e.hp - dmg; local behind = U.ang(e.yaw, math.atan(d.x, d.z)) < 1.4; if spot then E.wound(e, spot, .02, .05) elseif headshot then E.wound(e, behind and "occiput" or "brow", .045, .35); E.wound(e, behind and "brow" or "occiput", .07, .3) elseif wpn == "pistol" then E.wound(e, U.pick(table.unpack(behind and BACK or FRONT)), .032, .40) elseif wpn == "knife" then E.wound(e, U.pick(table.unpack(behind and BACK or FRONT)), .040, .35) elseif wpn == "axe" then E.wound(e, behind and U.pick("back_l", "spine", "sho_r") or U.pick("chest", "chest_l", "sho_l", "sho_r"), .085, .55) elseif wpn == "cable" then E.wound(e, U.pick("arm_r", "arm_l", "chest"), .022, .06) elseif not e.boss then E.wound(e, behind and U.pick("occiput", "crown") or U.pick("brow", "temple_l", "temple_r", "mouth"), wpn == "fists" and .018 or .040, wpn == "fists" and .05 or .22) else E.wound(e, U.pick(table.unpack(FRONT)), .03, .15) end; local w = (headshot and e.head or e.chest).global_position + Vector3(0, headshot and .08 or .12, 0); F.hit(w, d, clamp(dmg / 34, .5, 1.5))
  if e.boss then if e.on_hurt then e.on_hurt(dmg, wpn) end return end
  if e.hp <= 0 then
    if wpn == "axe" and randf() < .75 then E.cut(e, U.pick("head", "arm_r", "arm_l"), d) elseif headshot then F.gibs(e.head.global_position, 5); U.snd("smash", w, .9) elseif wpn == "pipe" and randf() < .4 then U.snd("smash", w, .8); F.gibs(e.head.global_position, 3) end
    if e.hid.head then F.follow = function() return e.neck.global_position + Vector3(0, .06, 0) end; F.fountain(w, 1.8); U.snd("fountain", w, .7) end
    E.die(e, U.ang(e.yaw, math.atan(d.x, d.z)) > 1.57 and "death1" or "death2", d); if G.pl.combo then G.pl.combo() end; return
  end
  U.snd(U.pick("e_pain1", "e_pain2"), w, .8); E.alert(e, true); local heavy = wpn == "pipe" or wpn == "axe" or wpn == "bottle" or wpn == "pistol"
  if (e.poise or 0) < G.t then e.hit = E.play(e, heavy and "stagger" or "hurt", .08, 1, false, 0) * .8; e.poise = G.t + (heavy and 1.5 or 1.1); e.atk = nil; e.push = d * (heavy and 1.6 or .8) end
end
-- удар отбит: враг открыт для казни
function E.parried(e) e.atk = nil; e.cd = 1.4; e.hit = 2.0; e.open = G.t + 2.0; e.poise = G.t + 2.2; local q = G.pl.b.position; local p = e.b.position; e.push = Vector3(p.x - q.x, 0, p.z - q.z):normalized() * 1.5; E.play(e, "stagger", .06, .8, false, 0); e.mark.text = "ЛКМ"; e.mark.font_color = Color(1, .8, .2, 1); U.snd(U.pick("e_pain1", "e_pain2"), p + Vector3(0, 1.5, 0), .7) end
-- ---------- восприятие ----------
local function sense(e, dt)
  local P = G.pl; if P.dead or P.busy == "exec" then e.see = math.max(e.see - dt * .2, 0); return false end
  local p, q = e.b.position, P.b.position; local d = dist(e, q); e.sees = false
  if d < 15 then
    local a = U.ang(e.yaw, math.atan(q.x - p.x, q.z - p.z)); local cone = e.state == "chase" and 1.9 or 1.0
    if a < cone or d < .9 then
      local vis = P.hidden and (d < 1.35 and 1 or 0) or clamp(P.light * 1.7 + .12, 0, 1)
      if e.state == "chase" then vis = P.hidden and (d < 2.4 and 1 or (e.lost < .6 and .6 or 0)) or 1 end
      local beam = e.torch and d < 8.5 and U.ang(e.yaw + (e.ty or 0), math.atan(q.x - p.x, q.z - p.z)) < .33; if beam then vis = math.max(vis, .85) end
      if vis > 0 and d < 3.5 + 12 * vis and U.see(Vector3(p.x, 1.55, p.z), Vector3(q.x, P.crouch and 1.05 or 1.5, q.z)) then
        e.sees = true; if beam then P.beam = G.t end; local r = G.DIF.see * vis * (P.crouch and .6 or 1) * (P.running and 1.5 or 1) * clamp(1.9 - d / 7, .25, 1.9) * (a < .6 and 1.2 or .6); e.see = e.see + r * dt * 1.15
      end
    end
  end
  if not e.sees then e.see = math.max(e.see - dt * .22, 0) end
  return e.sees
end
local function corpse_check(e)
  if #G.dead == 0 or e.kind == "runner" then return end
  for _, c in ipairs(G.dead) do if not c.found and dist(e, c.b.position) < 6.5 and c ~= e then local p, q = e.b.position, c.b.position; if U.ang(e.yaw, math.atan(q.x - p.x, q.z - p.z)) < 1 and U.light(Vector3(q.x, .5, q.z)) > .16 and U.see(Vector3(p.x, 1.5, p.z), Vector3(q.x, 1.2, q.z)) then c.found = true; bark(e, "body", "hear1"); e.state = "search"; e.sp = q; e.t = 0; e.path = nil; e.mark.text = "?"; e.mark.font_color = Color(1, .6, .2, 1) end end end
end
-- сколько врагов бьёт одновременно
local function attackers() local n = 0; for _, o in ipairs(E.list) do if o.atk then n = n + 1 end end; return n end

function E.update(e, dt)
  dt_ = dt; local P = G.pl; local b = e.b; local p = b.position; local d = dist(e, P.b.position); e.t = e.t + dt
  local act = d < 30 and (e.state ~= "dead" or d < 24); if act ~= e.active then e.active = act; b.visible = act; e.m.visible = act end; if not act then return end
  if e.state == "dead" or e.state == "exec" or e.state == "wait" then return end
  e.want = Vector3(0, -2, 0); e.cd = e.cd - dt
  if e.hit then e.hit = e.hit - dt; if e.push then e.want = e.push; e.push = e.push * math.max(1 - dt * 5, 0) end; if e.hit <= 0 then e.hit = nil; e.push = nil; e.clip = nil; if e.open then e.open = nil; e.mark.text = "!"; e.mark.font_color = Color(1, .15, .1, 1) end end; b.velocity = Vector3(e.want.x, -2, e.want.z); b:move_and_slide(); return end
  if e.boss then e.boss(dt, d, face, go_to, loco); if e.state ~= "dead" then b.velocity = e.want; b:move_and_slide() end return end
  e.th = e.th - dt; if e.th <= 0 then e.th = .1; sense(e, .1); if e.state ~= "chase" then corpse_check(e) end end
  local S = e.state; local run = false
  if S ~= "chase" and e.see >= 1 then E.alert(e); S = "chase" end
  if S == "patrol" and e.see > .4 then e.state = "sus"; e.sp = Vector3(P.b.position.x, 0, P.b.position.z); e.t = 0; e.path = nil; e.mark.text = "?"; e.mark.font_color = Color(1, .85, .3, 1); bark(e, "hear1", "hear2", .7); S = "sus" end
  if S == "patrol" then
    e.mark.text = ""; e.voice = e.voice - dt; if e.voice < 0 then e.voice = randf_range(14, 30); if d < 13 then bark(e, "idle1", "idle2") end end
    if e.wait > 0 then e.wait = e.wait - dt else local q = e.patrol[e.pi]; if go_to(e, q[1], q[2], e.K.walk, dt) then e.pi = e.pi % #e.patrol + 1; e.wait = #e.patrol == 1 and 99 or e.pause * randf_range(1.2, 2.6) end end
  elseif S == "sus" then
    if e.t < .7 then face(e, math.atan(e.sp.x - p.x, e.sp.z - p.z), dt, 5) elseif go_to(e, e.sp.x, e.sp.z, e.K.walk * 1.25, dt) or e.t > 14 then e.state = "search"; e.t = 0; e.sn = 0; e.path = nil end
  elseif S == "search" then
    e.sw = (e.sw or 0) - dt
    if e.t > 11 then e.state = "patrol"; e.path = nil; e.wait = .3; e.mark.text = ""; bark(e, "calm1", "calm2"); e.sw = nil
    elseif e.sw <= 0 then if not e.sq then for _ = 1, 12 do local a, r = randf() * 6.28, randf_range(1.2, 4); local x, z = e.sp.x + math.cos(a) * r, e.sp.z + math.sin(a) * r; if U.free(x, z) and U.clear(p.x, p.z, x, z) then e.sq = { x, z }; break end end; if not e.sq then e.sw = 1.2 end elseif go_to(e, e.sq[1], e.sq[2], e.K.walk * 1.1, dt) then e.sq = nil; e.sw = randf_range(1, 2); e.path = nil end end
  elseif S == "chase" then
    if P.dead then e.state = "patrol"; e.mark.text = ""; e.atk = nil; return end
    if e.sees then e.lost = 0; e.lp = P.b.position else e.lost = e.lost + dt end
    if e.atk then
      local a = e.atk; a.t = a.t + dt; if a.t < a.hit then face(e, U.yaw_to(p.x, p.z, P.b.position.x, P.b.position.z), dt, 5); if d > 1.0 then e.want = Vector3(math.sin(e.yaw) * 1.3, -2, math.cos(e.yaw) * 1.3) end end
      if not a.done then local w = a.hit - a.t < .34; e.mark.text = w and ((G.parries or 0) < 4 and "ПКМ!" or "!!") or "!"; e.mark.font_color = w and Color(1, 1, 1, 1) or Color(1, .15, .1, 1) elseif e.mark.text ~= "!" then e.mark.text = "!"; e.mark.font_color = Color(1, .15, .1, 1) end
      if not a.done and a.t >= a.hit then a.done = true; U.snd("swing", p + Vector3(0, 1.3, 0), .7); if d < e.K.r + .25 and U.ang(e.yaw, U.yaw_to(p.x, p.z, P.b.position.x, P.b.position.z)) < 1 then if P.guard(p, e) then E.parried(e); return end; P.hurt(e.K.dmg, p, e.wpn) end end
      if a.t >= a.len then e.atk = nil; e.cd = e.K.cd * randf_range(.7, 1.4); e.clip = nil end
      b.velocity = e.want; b:move_and_slide(); return
    end
    if e.lost > 4.5 and (P.hidden or e.lost > 7) then e.state = "search"; e.t = 0; e.sp = e.lp or P.b.position; e.path = nil; e.see = .3; e.mark.text = "?"; e.mark.font_color = Color(1, .85, .3, 1); bark(e, "lost1", "lost2")
    elseif d < e.K.r and e.sees then
      face(e, U.yaw_to(p.x, p.z, P.b.position.x, P.b.position.z), dt, 8)
      if e.cd <= 0 and attackers() < 2 then local n = randi_range(1, 2); local s = e.kind == "runner" and 1.25 or 1; local l = E.play(e, "attack" .. n, .12, s, false, 0); e.atk = { t = 0, hit = (n == 1 and .58 or .52) * l / s * (l > 1.4 and .6 or 1), len = l / s * .92 }; if randf() < .5 then U.snd(e.kind == "runner" and "growl1" or "growl2", p + Vector3(0, 1.5, 0), .6) end end
    elseif d < 2.9 and e.sees and attackers() >= 1 and U.free(p.x, p.z) then -- ждёт очереди: обходит сбоку
      face(e, U.yaw_to(p.x, p.z, P.b.position.x, P.b.position.z), dt, 8); e.side = e.side or (randf() < .5 and 1 or -1); local sx, sz = math.cos(e.yaw) * e.side, -math.sin(e.yaw) * e.side; if U.free(p.x + sx * .5, p.z + sz * .5) then local k = d < 1.7 and -.5 or .15; e.want = Vector3(sx * .9 + math.sin(e.yaw) * k, -2, sz * .9 + math.cos(e.yaw) * k) else e.side = -e.side end
    else run = true; local q = e.sees and P.b.position or e.lp or P.b.position; local spd = e.K.run; if d < 2.6 and e.cd > 0 then spd = e.K.walk; run = false end; if go_to(e, q.x, q.z, spd, dt) and not e.sees then e.lost = math.max(e.lost, 3.2) end end
  end
  -- не толпиться
  for _, o in ipairs(E.list) do if o ~= e and o.active and o.state ~= "dead" then local ox, oz = p.x - o.b.position.x, p.z - o.b.position.z; local l = ox * ox + oz * oz; if l < .55 and l > .0001 then e.want = e.want + Vector3(ox, 0, oz) * (.8 / math.sqrt(l)) end end end
  b.velocity = e.want; b:move_and_slide(); loco(e, run)
end
return E
