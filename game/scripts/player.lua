-- Марк: движение, камера, бой, казни
local U = load("res://scripts/util.lua")
local F = load("res://scripts/fx.lua")
local E = load("res://scripts/enemy.lua")
local H = load("res://scripts/hud.lua")
local A = load("res://scripts/anim_data.lua")
local P = {}
local G
P.WN = { fists = "Кулаки", knife = "Нож", pipe = "Лом", axe = "Топор", cable = "Кабель", pistol = "Пистолет" }
P.ORDER = { "fists", "knife", "pipe", "axe", "cable", "pistol" }
local W = { fists = { d = 13, clips = { "hook", "jab" }, r = 1.3, s = 1.1, x = "fists" }, knife = { d = 27, clips = { "slash", "stab" }, r = 1.35, s = 1.25, snd = "slash", x = "knife" }, pipe = { d = 36, clips = { "swing" }, r = 1.65, s = 1.05, snd = "crack", x = "pipe" }, axe = { d = 58, clips = { "swing" }, r = 1.6, s = .85, snd = "chop", x = "axe" }, cable = { d = 9, clips = { "slash" }, r = 1.4, s = 1.2, snd = "slash", x = "wire" }, pistol = { d = 15, clips = { "swing" }, r = 1.2, s = 1.2, snd = "crack", x = "pistol" } }
local sin, cos = math.sin, math.cos
-- куда приходятся удары казней (по порядку событий) — кровь идёт оттуда: место, размер, длина потёка
local HITS = { knife1 = { { "neck_r", .035, .40 }, { "neck_r", .045, .55 }, { "throat", .060, .60 } }, knife2 = { { "kidney", .035, .30 }, { "back_r", .035, .30 }, { "back_l", .035, .30 }, { "throat", .065, .65 } }, knife3 = { { "throat", .060, .60 }, { "neck_l", .05, .4 } },
  pipe1 = { { "occiput", .045, .25 }, { "crown", .060, .35 } }, pipe2 = { { "thigh", .035, .20 }, { "occiput", .050, .30 }, { "crown", .065, .40 } }, pipe3 = { { "occiput", .06, .3 }, { "crown", .07, .4 } },
  axe1 = { { "sho_r", .085, .55 }, { "back_l", .080, .45 } }, axe2 = { { "neck_r", .085, .60 }, { "back_l", .080, .45 } }, axe3 = {}, wire1 = { { "throat", .028, .12 }, { "throat", .030, .20 } }, wire2 = { { "throat", .028, .12 }, { "mouth", .020, .10 } }, wire3 = { { "throat", .030, .25 }, { "neck_l", .035, .35 }, { "neck_r", .035, .35 } }, pistol1 = { { "occiput", .05, .3 } }, fists1 = { { "mouth", .012, .04 }, { "mouth", .025, .14 } }, fists2 = { { "mouth", .012, .05 }, { "mouth", .035, .22 }, { "brow", .045, .30 } }, fists3 = { { "mouth", .012, .04 }, { "mouth", .02, .08 }, { "occiput", .055, .25 } } }
local BLEED = { stab = true, slash = true, saw = true, crack = true, chop = true, gurgle = true }
local function V(x, y, z) return Vector3(x, y, z) end

function P.init(g, x, z, yaw)
  G = g; G.pl = P; P.hp, P.stam, P.pills, P.bottles, P.ammo, P.mag, P.weapon, P.has, P.keys = 100, 1, 0, 0, 0, 0, "fists", { fists = true }, {}
  P.light, P.hidden, P.crouch, P.busy, P.dead, P.hold, P.nt, P.stepd, P.prints, P.yaw, P.cy, P.cp, P.shake, P.recoil, P.combo_t = 0, false, false, nil, false, nil, 0, 0, 0, yaw, yaw + math.pi, -.12, 0, 0, 0; P.clip = nil; P.be, P.bd, P.bt, P.el = {}, nil, 0, 0; P.cut, P.dodge, P.dd, P.push, P.lunge, P.lv, P.T, P.exhaust, P.trav, P.ob, P.vel, P.after, P.dash, P.wl, P.flt, P.piv, P.cd, P.ch, P.tyaw, P.lt, P.god = nil; P.heldhead = nil; P.running = false; P.aim = false; P.camd = 2; P.k = 0
  local b = CharacterBody3D.new(); b.collision_layer = 16; b.collision_mask = 7; local c = CollisionShape3D.new(); c.shape = 2; c.radius = .27; c.height = 1.72; c.position = V(0, .87, 0); b:add_child(c); P.col = c
  local m = MeshInstance3D.new(); m.mesh = 9; m.mesh_file = "res://models/hero.glb"; b:add_child(m); b.position = V(x, .01, z); G.root:add_child(b); P.b, P.m = b, m; P.model = "hero"; P.wl = nil; G.chars[#G.chars + 1] = b
  P.w = {}; for _, w in ipairs { "knife", "pipe", "axe", "cable", "pistol" } do local a = E.weapon(m, w); a.visible = false; P.w[w] = a end; local a = E.weapon(m, "bottle"); a.visible = false; P.w.bottle = a
  P.headA = E.att(m, "head"); P.handA = E.att(m, "grip_r")
  local cam = Camera3D.new(); cam.fov = 62; cam.near = .05; G.root:add_child(cam); cam.current = true; P.cam = cam; P.cpos = V(x, 1.6, z)
  P.flash = OmniLight3D.new(); P.flash.light_color = Color(1, .8, .5, 1); P.flash.omni_range = 9; P.flash.light_energy = 0; P.flash.visible = false; G.root:add_child(P.flash)
  -- свет камеры «Эфира» во время казни и слабая подсветка героя
  P.key = SpotLight3D.new(); P.key.light_color = Color(1, .95, .84, 1); P.key.spot_range = 9; P.key.spot_angle = 48; P.key.light_size = .05; P.key.light_energy = 0; P.key.visible = false; P.key.shadow_enabled = true; G.root:add_child(P.key)
  P.fill = OmniLight3D.new(); P.fill.light_color = Color(.55, .68, .85, 1); P.fill.omni_range = 4.2; P.fill.light_energy = .42; P.fill.shadow_enabled = false; G.root:add_child(P.fill)
  m.rotation = V(0, yaw, 0); P.play("idle", 0)
end
function P.play(clip, blend, spd, loop, from) if P.clip == clip and loop ~= false and not from then if spd then P.m.animation_speed = spd end return end; P.clip = clip; return P.m:play_animation(clip, blend or .2, spd or 1, loop ~= false, from or 0) end
function P.equip(w) if not P.has[w] or P.busy then return end; for k, a in pairs(P.w) do a.visible = k == w end; if P.weapon ~= w then U.ui(w == "fists" and "swing" or "pick", .4) end; P.weapon = w end
local function busy(name, t, done) P.busy = name; P.bt = t; P.bd = done; P.be = {} end
local function at(t, f) P.be[#P.be + 1] = { t, f } end   -- событие внутри действия
function P.free_() P.busy = nil; P.clip = nil; P.hold = nil end
function P.hurt(d, from, wpn)
  if P.dead or P.busy == "exec" or P.god or (P.dodge or 0) > .08 or (P.trav and P.trav.t / P.trav.len < P.trav.inv) then return end; P.trav = nil
  d = d * G.DIF.dmg; if G.sc then G.sc.hurt = G.sc.hurt + d end; P.hp = P.hp - d; H.hu = 1; P.shake = .5; local p = P.b.position; local dir = V(p.x - from.x, 0, p.z - from.z):normalized(); F.hit(p + V(0, 1.35, 0), dir, clamp(d / 24, .5, 1.1)); E.wound(P, U.ang(P.yaw, math.atan(dir.x, dir.z)) < 1.4 and U.pick("back_r", "back_l") or U.pick("chest", "belly", "chest_l", "arm_l"), wpn == "club" and .022 or .038, wpn == "club" and .06 or .22)
  U.snd(wpn == "club" and U.pick("crack1", "crack2") or U.pick("slash1", "slash2"), p + V(0, 1.3, 0), .8)
  if P.hp <= 0 then P.die() return end
  U.snd(U.pick("hurt1", "hurt2"), p + V(0, 1.5, 0), .8); if P.busy ~= "hurt" then P.busy = nil; local l = P.play("hurt", .08, 1.5, false, 0); busy("hurt", l / 1.5 * .55); P.w.bottle.visible = false; if P.has[P.weapon] and P.w[P.weapon] then P.w[P.weapon].visible = true end end; P.push = dir * 2
end
-- ---------- парирование: ПКМ в момент удара ----------
function P.parry() if P.stam < .06 or (P.pcd or 0) > G.t then return end; P.stam = P.stam - .06; P.pcd = G.t + .62; P.pw = G.t + .36; P.lunge = nil; P.play("parry", .04, 1.1, false, 0); busy("parry", .46)
  local p = P.b.position; local bd = 2.6; for _, e in ipairs(E.list) do if e.active and e.atk and e.state ~= "dead" then local d = E.dist(e, p); if d < bd then bd = d; P.yaw = U.yaw_to(p.x, p.z, e.b.position.x, e.b.position.z) end end end end
function P.guard(from, e)
  if P.dead or not P.pw or G.t > P.pw then return false end; local p = P.b.position; if U.ang(P.yaw, U.yaw_to(p.x, p.z, from.x, from.z)) > 1.5 then return false end
  P.pw = nil; P.pcd = 0; G.parries = (G.parries or 0) + 1; if G.sc then G.sc.par = G.sc.par + 1 end; G.rating = (G.rating or 0) + 25; P.stam = math.min(P.stam + .2, 1); P.shake = .45
  local c = V((p.x + from.x) / 2, 1.5, (p.z + from.z) / 2); U.snd("clang", c, .9, randf_range(.9, 1.1)); F.sparks(c); H.flash = .5; Engine.time_scale = .2; G.root:get_tree():create_timer(.07, function() if P.busy ~= "exec" then Engine.time_scale = 1 end end); P.bt = math.min(P.bt, .16); return true
end
-- ---------- паркур: перемахнуть, залезть, подкат, перекат, толчок от стены ----------
local function curve(R, t) local x = clamp(t / R.dt, 0, #R.z - 1); local i = math.floor(x); local a = R.z[i + 1]; return a + ((R.z[math.min(i + 2, #R.z)]) - a) * (x - i) end
-- что впереди: высота препятствия и место приземления за ним
function P.probe(yaw, reach)
  local p = P.b.position; local dx, dz = sin(yaw), cos(yaw); local h = Physics.sphere_cast(V(p.x, .42, p.z), V(p.x + dx * reach, .42, p.z + dz * reach), .16, G.chars); if not h then return end
  local d0 = h.distance + .16; local top, land = 0, nil
  for i = 0, 15 do local d = d0 + .12 + i * .2; local x, z = p.x + dx * d, p.z + dz * d; if U.wall(x, z) then return end
    local q = Physics.raycast(V(x, 2.75, z), V(x, .05, z), G.chars); local y = q and q.position.y or 0; if y > 2.35 then return end
    if y > .22 then top = math.max(top, y) elseif i > 0 and U.free(x, z) then land = d + .30; break end end
  if not land or top < .22 or land > 3.6 then return end
  local ex, ez = p.x + dx * land, p.z + dz * land; if not U.free(ex, ez) then land = land - .2; ex, ez = p.x + dx * land, p.z + dz * land; if not U.free(ex, ez) then return end end
  return { d = d0, top = top, land = land, yaw = yaw }
end
function P.park(name, yaw, dist, spd, o)
  local R = A.root[name]; o = o or {}; P.busy = "park"; P.bd = o.done; P.be = {}; P.el = 0; P.lunge, P.hold, P.dodge = nil, nil, nil; P.crouch = false; P.yaw = yaw; P.clip = nil; local len = R.dt * (#R.z - 1); P.bt = len / spd; P.play(name, .09, spd, false, 0)
  local p = P.b.position; P.trav = { R = R, t = 0, spd = spd, k = dist / R.z[#R.z], x = p.x, z = p.z, dx = sin(yaw), dz = cos(yaw), ghost = o.ghost, inv = o.inv or 0, up = o.up or 0, len = len, last = 0 }; if o.ghost then P.col.disabled = true end
end
local STAMP = function(k) U.snd("step_" .. G.surface(P.b.position) .. randi_range(1, 4), P.b.position, k) end
function P.vault(q)
  local high = q.top > 1.32; local name = high and "climb" or "vault"; if P.stam < (high and .18 or .04) then return end; P.stam = P.stam - (high and .16 or .05); local fast = P.running
  local R, p = A.root[name], P.b.position; local len = R.dt * (#R.z - 1); local spd = high and 1.3 or 1.15
  if fast then for _ = 1, 6 do local l = q.land + .2; if q.d + 2.6 > l and U.free(p.x + sin(q.yaw) * l, p.z + cos(q.yaw) * l) and U.free(p.x + sin(q.yaw) * (l - .1), p.z + cos(q.yaw) * (l - .1)) then q.land = l else break end end; spd = clamp(len * (high and 3.4 or 5) / q.land, 1.2, 1.9) end   -- с разбега не теряет скорость
  P.park(name, q.yaw, q.land, spd, { ghost = true, inv = 9, up = high and q.top - A.root.climb.top or math.max(q.top - A.root.vault.top, -.25), done = function() P.col.disabled = false; P.trav = nil; STAMP(.9); P.noise(5); P.after = .25; for _, e in ipairs(E.list) do if e.active and not e.boss and e.state ~= "dead" and e.state ~= "wait" and E.dist(e, P.b.position) < 1.1 then e.poise = 0; E.hurt(e, 14, P.b.position, "pipe", nil, "chest"); if e.push then e.push = e.push * 2 end; U.snd("crack2", e.b.position, .8); P.shake = .4 end end end })
  U.snd("swing", P.b.position + V(0, 1, 0), .5, .9); P.be[#P.be + 1] = { P.bt * .4, function() U.snd("thud", P.b.position + V(0, .8, 0), .35, 1.5); P.shake = .12 end }
end
function P.slide() if P.stam < .1 then return end; P.stam = P.stam - .1
  P.park("slide", P.yaw, A.root.slide.z[#A.root.slide.z] * 1.15, 1.2, { inv = .75, done = function() P.trav = nil; P.after = .2 end }); U.snd("saw", P.b.position, .25, .7); P.noise(5); P.trav.kick = true end
function P.roll(yaw) if P.stam < .14 then return end; P.stam = P.stam - .14; P.park("roll", yaw, A.root.roll.z[#A.root.roll.z], 1.35, { inv = .7, done = function() P.trav = nil; P.after = .15 end }); U.snd("swing", P.b.position + V(0, .6, 0), .45, .8); P.be[1] = { P.bt * .45, function() U.snd("thud", P.b.position, .3, 1.4) end }; P.noise(4) end
function P.wallkick(n) if P.stam < .15 then return end; P.stam = P.stam - .15; P.park("wallkick", P.yaw, A.root.wallkick.z[#A.root.wallkick.z] * 1.15, 1.15, { inv = .8, done = function() P.trav = nil; P.after = .3 end }); P.trav.kickn = n; U.snd("swing", P.b.position + V(0, 1, 0), .5); P.noise(5) end
local function park_step(dt) -- движение по кривой из записи; возвращает скорость для столкновений
  local T = P.trav; T.t = math.min(T.t + dt * T.spd, T.len); local z = curve(T.R, T.t) * T.k; local dz = z - T.last; T.last = z; local a = T.t / T.len
  if T.ghost then P.b.position = V(T.x + T.dx * z, .01 + T.up * math.max(sin(math.pi * a), 0), T.z + T.dz * z); P.m.rotation = V(0, P.yaw, 0); return end
  if T.kick then for _, e in ipairs(E.list) do if e.active and not e.boss and e.state ~= "dead" and e.state ~= "wait" and not e.kicked and E.dist(e, P.b.position) < .95 then e.kicked = true; G.root:get_tree():create_timer(1.2, function() e.kicked = nil end); U.snd("crack2", e.b.position + V(0, .4, 0), .8); P.shake = .35; E.hurt(e, 9, P.b.position, "pipe", nil, "thigh") end end end
  if T.fly and E.dist(T.fly, P.b.position) < .85 then local e = T.fly; T.fly = nil; T.stop = true; P.shake = .7; U.snd("crack2", e.chest.global_position, 1, .8); U.snd("thud", e.b.position, .8); Engine.time_scale = .25; G.root:get_tree():create_timer(.05, function() if P.busy ~= "exec" then Engine.time_scale = 1 end end); e.poise = 0; E.hurt(e, 26, P.b.position, "pipe", nil, "chest"); if e.push then e.push = e.push * 3.2 end end
  if T.stop then dz = dz * .15 end
  if T.kickn and a > T.R.kick and not T.flip then T.flip = true; local n = T.kickn; local d = T.dx * n.x + T.dz * n.z; local rx, rz = T.dx - 2 * d * n.x, T.dz - 2 * d * n.z; T.dx, T.dz = rx, rz; T.ny = math.atan(rx, rz); STAMP(1); P.shake = .2 end
  if T.ny then P.yaw = lerp_angle(P.yaw, T.ny, math.min(dt * 13, 1)) end
  return V(T.dx * dz / dt, -4, T.dz * dz / dt)
end
function P.die() P.hp = 0; P.dead = true; P.busy = "dead"; P.be, P.bd = {}, nil; P.dodge, P.lunge = nil, nil; P.play("death", .15, 1, false, 0); U.snd("die", P.b.position + V(0, 1.4, 0), 1); U.ui("sting", .8); local p = P.b.position; F.pool(p.x, p.z, 1.8, 8); P.bt = 99; G.on_death() end
function P.noise(r) P.nt = r; E.noise(P.b.position, r, "step") end
-- цель для казни: спиной к нам, не видит
function P.target()
  local p = P.b.position; local best, bd
  for _, e in ipairs(E.list) do if e.open and e.open > G.t and e.active and e.state == "chase" and E.dist(e, p) < 2.3 and U.ang(P.cy + math.pi, U.yaw_to(p.x, p.z, e.b.position.x, e.b.position.z)) < 1.5 then return e end end
  for _, e in ipairs(E.list) do if e.active and e.state ~= "dead" and e.state ~= "exec" and e.state ~= "chase" and e.state ~= "wait" and not e.boss and not e.hit then local q = e.b.position; local dx, dz = q.x - p.x, q.z - p.z; local d = math.sqrt(dx * dx + dz * dz); if d < 1.75 and d > .05 and U.ang(e.yaw, math.atan(dx, dz)) < 1.15 and U.ang(P.cy + math.pi, math.atan(dx, dz)) < 1.3 and (not bd or d < bd) then best, bd = e, d end end end
  return best
end
-- ---------- казнь ----------
local CAMS = { { 1.35, 1.45, .9, 48 }, { -1.3, 1.5, .8, 46 }, { .9, .75, 1.5, 52 }, { -1.0, 1.9, 1.3, 50 }, { 1.5, 1.35, .35, 50 }, { -1.45, 1.2, .3, 50 }, { .5, 1.62, 1.35, 40 } }
local function pickcam(c, yaw, last)
  local s, k = sin(yaw), cos(yaw); local o = {}
  for i, v in ipairs(CAMS) do if i ~= last then local q = V(c.x + k * v[1] + s * v[3], v[2], c.z - s * v[1] + k * v[3]); if not U.wall(q.x, q.z) and U.see(V(c.x, 1.45, c.z), q) then o[#o + 1] = { i, q, v[4] } end end end
  if #o == 0 then return last or 1, V(c.x + s * .1, 2.1, c.z + k * .1) - V(s, 0, k) * .9, 62 end
  local r = o[randi_range(1, #o)]; return r[1], r[2], r[3]
end
function P.execute(e, lvl)
  local w = W[P.weapon].x; if not w then return end; if w == "pistol" then lvl = 1; P.mag = P.mag - 1 end
  if e.open then e.yaw = U.yaw_to(P.b.position.x, P.b.position.z, e.b.position.x, e.b.position.z); e.open = nil; e.hit = nil; e.push = nil end; if G.sc then G.sc.ex = G.sc.ex + 1; G.sc.gore = G.sc.gore + lvl end; if lvl == 3 then G.root:get_tree():create_timer(1.2, function() U.ui("applause", .55) end) end
  local name = w .. lvl; local X = A.exec[name]; local q = e.b.position; local f = V(sin(e.yaw), 0, cos(e.yaw)); local to = q - f * A.D
  if U.wall(to.x - f.x * .2, to.z - f.z * .2) then -- нет места сзади: сдвинуть обоих вперёд
    q = q + f * .35; to = to + f * .35 end
  P.yaw = e.yaw; e.m.rotation = V(0, e.yaw, 0); P.m.rotation = V(0, e.yaw, 0); P.b.position = V(to.x, .01, to.z); e.b.position = V(q.x, .01, q.z); P.b.velocity = V(0, 0, 0); P.col.disabled = true; e.col.disabled = true
  e.state = "exec"; e.mark.text = ""; e.atk = nil; P.play("exec_" .. name, .10, 1, false, 0); E.play(e, "die_" .. name, .10, 1, false, 0); busy("exec", X.len, function() P.col.disabled = false; e.state = "patrol"; E.die(e, nil, f, true); P.cut = nil; H.vt = 0; G.look(0); G.env.dof_enabled = false; P.fill.light_energy = .42; Engine.time_scale = 1; if P.w[P.weapon] then P.w[P.weapon].visible = true end; if P.heldhead then P.heldhead:queue_free(); P.heldhead = nil end; if lvl >= 2 and randf() < .8 then G.verakill() end; E.noise(P.b.position, lvl == 3 and 6 or 3.5) end)
  H.vt = 1; G.look(1); U.ui("vhs", .6); U.ui("sting", .35 + .15 * lvl); G.rating = (G.rating or 0) + ({ 40, 110, 250 })[lvl]; P.crouch = false
  local c = (to + q) * .5; local i, cp, fov = pickcam(c, e.yaw); P.cut = { p = cp, c = c, f = fov, i = i, t = 0, e = e }; if w == "wire" then P.w.cable.visible = true end
  for k = 1, lvl do at(X.len * k / (lvl + 1), function() local i2, p2, f2 = pickcam(c, e.yaw, P.cut.i); P.cut.p, P.cut.f, P.cut.i, P.cut.t = p2, f2, i2, 0; H.vh = 1.4; U.ui("radio_on", .15) end) end
  local hi = 0; for _, ev in ipairs(X.ev) do local t, k = ev[1], ev[2]; at(t, function()
    local n = e.neck.global_position + V(0, .05, 0); local ch = e.chest.global_position + V(0, .1, 0); local side = V(cos(e.yaw) * randf_range(-1, 1), .3, -sin(e.yaw) * randf_range(-1, 1)); if BLEED[k] and hi < #HITS[name] then hi = hi + 1; local h = HITS[name][hi]; E.wound(e, h[1], h[2], h[3]); if w ~= "wire" and w ~= "pistol" and hi > 1 and w ~= "fists" then E.wound(P, "cuff", .03 + .01 * hi, 0) end end
    if k == "stab" then U.snd("stab" .. randi_range(1, 3), ch, 1); F.hit(lvl > 1 and n or ch, f * .6 + side, .7); P.shake = .25; U.snd(U.pick("e_pain1", "e_pain2"), n, .7)
    elseif k == "slash" then U.snd(U.pick("slash1", "slash2"), n, 1); F.hit(n, f + side * .5, 1.2); P.shake = .2
    elseif k == "spray" then U.snd("spray", n, .9); F.burst(n, f + V(0, .5, 0), 1.7); F.hit(n, f, 1.4); F.wall(n, f, 1.5); F.wall(n, side, 1.2)
    elseif k == "saw" then U.snd("saw", n, .9); F.burst(n, side, .8); P.shake = .12
    elseif k == "crack" then U.snd("crack" .. randi_range(1, 3), e.head.global_position, 1); F.hit(e.head.global_position, f * .5 + side, 1); P.shake = .45
    end
    if (k == "chop" or k == "smash" or k == "spray" or k == "shot" or k:sub(1, 4) == "cut:") and (P.cam.position - n):length() < 2.6 then H.splat(k == "spray" and 1 or 2) end
    if k == "chop" or k == "smash" or k == "shot" or (k == "crack" and hi == #HITS[name]) then Engine.time_scale = .3; G.root:get_tree():create_timer(.16, function() Engine.time_scale = 1 end) end
    if k == "chop" then U.snd(U.pick("chop1", "chop2"), n, 1); F.hit(n, f * .4 + side, 1.4); P.shake = .5
    elseif k == "gurgle" then U.snd("gurgle", n, .9); P.shake = .08
    elseif k == "thud" or k == "knees" then U.snd("thud", ch, k == "thud" and 1 or .7); P.shake = .2; if k == "thud" then F.pool(ch.x, ch.z, .9 + .4 * lvl, 9) end
    elseif k == "fountain" then U.snd("fountain", n, .9); F.follow = function() return e.neck.global_position + V(0, .07, 0) end; F.fountain(n, 2.6)
    elseif k == "shot" then P.bang(); F.hit(e.head.global_position, f, 1.6)
    elseif k == "smash" then U.snd("smash", e.head.global_position, 1); F.hit(e.head.global_position, side, 1.6); F.gibs(e.head.global_position, 6); E.hidepart(e, "head"); P.shake = .7
    elseif k == "release" then if P.heldhead then local hp = P.heldhead.global_position; P.heldhead:queue_free(); P.heldhead = nil; F.gib("res://models/" .. e.model .. "_head.glb", hp, f * .9 + V(0, .4, 0), nil, .10); U.snd("thud", hp, .5) end
    elseif k:sub(1, 4) == "cut:" then local part, hold = k:match("cut:([%w_]+):?(%w*)"); Engine.time_scale = .35; G.root:get_tree():create_timer(.22, function() Engine.time_scale = 1 end); local h = E.cut(e, part, side + f * .3, hold == "hold"); if hold == "hold" then P.heldhead = h end; P.shake = .6 end end) end
end
function P.bang() local p = P.handA.global_position; U.snd("shot", p, 1); P.flash.position = p; P.flash.visible = true; P.flash.light_energy = 14; P.flt = .07; P.recoil = .05; P.shake = .25; E.noise(P.b.position, 22) end
-- ---------- удары ----------
-- удар ногой в прыжке с разбега
function P.flykick(yaw)
  if (P.kt or 0) > G.t or P.stam < .2 then return false end
  local p = P.b.position; local t, bd; for _, e in ipairs(E.list) do if e.active and e.state ~= "dead" and e.state ~= "wait" then local d = E.dist(e, p); local a = U.yaw_to(p.x, p.z, e.b.position.x, e.b.position.z); if d > 1.3 and d < 3.6 and U.ang(yaw, a) < .8 and (not bd or d < bd) and U.clear(p.x, p.z, e.b.position.x, e.b.position.z) then t, bd = e, d end end end
  if not t then return false end; P.busy = nil; P.kt = G.t + 1.6; P.stam = P.stam - .12
  P.park("kick", U.yaw_to(p.x, p.z, t.b.position.x, t.b.position.z), math.max(bd + .5, 2.2), 1.15, { inv = .75, done = function() P.trav = nil; P.after = .3 end }); P.trav.fly = t; U.snd("swing", p + V(0, 1.2, 0), .8, .8); P.noise(6); return true
end
local function melee()
  local w = W[P.weapon]; if P.stam < .08 then return end; P.stam = math.max(P.stam - .12, 0); P.k = P.k + 1; local clip = w.clips[P.k % #w.clips + 1]
  -- довернуться к ближайшему врагу
  local p = P.b.position; local yaw = P.cy + math.pi; local bd = 2.4; for _, e in ipairs(E.list) do if e.active and e.state ~= "dead" and e.state ~= "wait" then local d = E.dist(e, p); local a = U.yaw_to(p.x, p.z, e.b.position.x, e.b.position.z); if d < bd and U.ang(yaw, a) < 1.2 then bd = d; P.tyaw = a end end end
  local l = P.play(clip, .08, w.s, false, 0) / w.s; P.yaw = P.tyaw or yaw; P.tyaw = nil; busy("attack", l * .8); at(l * .16, function() U.snd("swing", p + V(0, 1.3, 0), .7) end)
  if (P.running or P.after) and P.flykick(yaw) then return end
  P.dash = P.running or P.after; P.lunge = l * .35; at(l * .38, function()
    local p = P.b.position; local hit = false
    for _, e in ipairs(E.list) do if e.active and e.state ~= "dead" and e.state ~= "wait" then local d = E.dist(e, p); if d < w.r + (e.boss and .25 or 0) and U.ang(P.yaw, U.yaw_to(p.x, p.z, e.b.position.x, e.b.position.z)) < .95 and U.see(V(p.x, 1.5, p.z), V(e.b.position.x, 1.5, e.b.position.z)) then hit = true; E.hurt(e, w.d * randf_range(.85, 1.15), p, P.weapon) end end end
    if hit then P.shake = .3; U.snd(w.snd and (w.snd .. (w.snd == "crack" and randi_range(1, 3) or randi_range(1, 2))) or "crack1", p + V(sin(P.yaw), 1.3, cos(P.yaw)), .95); Engine.time_scale = .25; G.root:get_tree():create_timer(.03, function() if P.busy ~= "exec" then Engine.time_scale = 1 end end) else local h = Physics.raycast(V(p.x, 1.2, p.z), V(p.x + sin(P.yaw) * w.r, 1.2, p.z + cos(P.yaw) * w.r), G.chars); if h and P.weapon ~= "fists" then U.snd("metal", h.position, .5); F.sparks(h.position); E.noise(p, 7) end end
  end)
end
local function camdir() return V(-sin(P.cy) * cos(P.cp), sin(P.cp), -cos(P.cy) * cos(P.cp)) end
local function shoot()
  if P.mag <= 0 then if P.ammo > 0 then P.reload() else U.ui("empty", .6) end return end
  P.mag = P.mag - 1; P.bang(); P.play("shoot", .03, 1.4, false, 0); busy("shoot", .32); local o = P.cam.position; local d = camdir(); local r = d * 40; local best, bt, head
  for _, e in ipairs(E.list) do if e.active and e.state ~= "dead" and e.state ~= "wait" then for _, z in ipairs { { e.head.global_position + V(0, .08, 0), .19, true }, { e.chest.global_position, .32, false }, { e.b.position + V(0, .7, 0), .28, false } } do local v = z[1] - o; local t = v:dot(d); if t > .3 and (o + d * t - z[1]):length() < z[2] and (not bt or t < bt) then best, bt, head = e, t, z[3] end end end end
  local h = Physics.raycast(o + d * .4, o + r, G.chars); if best and (not h or h.distance + .4 > bt - .2) then E.hurt(best, head and 200 or 48, P.b.position, "pistol", head) elseif h then F.sparks(h.position); U.snd("metal", h.position, .4) end
end
function P.reload() if P.ammo > 0 and P.mag < 8 and not P.busy then U.snd("switch", P.b.position + V(0, 1.2, 0), .5, 1.6); local n = math.min(8 - P.mag, P.ammo); busy("reload", .9, function() P.mag = P.mag + n; P.ammo = P.ammo - n; U.ui("empty", .5, .8) end) end end
local function throw()
  P.bottles = P.bottles - 1; for k, a in pairs(P.w) do a.visible = k == "bottle" end; P.yaw = P.cy + math.pi; local l = P.play("throw", .1, 1.25, false, 0) / 1.25; busy("throw", l * .85, function() P.w.bottle.visible = false; if P.w[P.weapon] then P.w[P.weapon].visible = true end end)
  at(l * .42, function() P.w.bottle.visible = false; local d = camdir(); local p = P.b.position + V(0, 1.6, 0); local v = V(d.x * 10, d.y * 10 + 2.6, d.z * 10); U.snd("swing", p, .5); G.bottle = { p = p, v = v, n = MeshInstance3D.new() }; G.bottle.n.mesh = 9; G.bottle.n.mesh_file = "res://props/w_bottle.glb"; G.root:add_child(G.bottle.n) end)
end
function P.bottle_step(dt)
  local b = G.bottle; if not b then return end; local q = b.p + b.v * dt; b.v = b.v + V(0, -9.8, 0) * dt; local h = Physics.raycast(b.p, q, { P.b }); b.n.position = q; b.n.rotation = V(G.t * 14, G.t * 5, 0)
  if h or q.y < .03 or U.wall(q.x, q.z) then local p = h and h.position or b.p; b.n:queue_free(); G.bottle = nil; U.snd("bottle", p, 1); F.sparks(p); E.noise(p, 11, "bottle"); for _, e in ipairs(E.list) do if e.active and e.state ~= "dead" and (e.b.position + V(0, 1.4, 0) - p):length() < .9 then E.hurt(e, 14, P.b.position, "bottle"); if e.on_bottle then e.on_bottle() end end end else b.p = q end
end
-- ---------- кадр ----------
function P.step(dt, I)
  local b, p = P.b, P.b.position
  if P.flt then P.flt = P.flt - dt; if P.flt <= 0 then P.flt = nil; P.flash.visible = false end end
  P.lt = (P.lt or 0) - dt; if P.lt <= 0 then P.lt = .12; P.light = lerp(P.light, U.light(V(p.x, P.crouch and .8 or 1.2, p.z)), .6); P.hidden = P.light < .17 and not P.running and not G.boss_on and (P.beam or -9) < G.t - .35 end
  if P.busy then
    P.bt = P.bt - dt; P.el = (P.el or 0) + dt; for i = #P.be, 1, -1 do if P.el >= P.be[i][1] then local f = table.remove(P.be, i)[2]; f(); if not P.busy then break end end end
    if P.busy and P.bt <= 0 then local d = P.bd; P.free_(); if d then d() end end
  end
  if not P.busy then P.el = 0 end
  local mv = V(0, -4, 0); P.after = P.after and P.after > dt and P.after - dt or nil; local can = not P.busy or P.busy == "reload" or P.busy == "shoot"; if G.frozen then can = false end; local sp = 0
  P.aim = (I.aim and P.weapon == "pistol" and can) and true or false
  if can then
    if I.crouch and not (P.running and math.abs(I.x) + math.abs(I.y) > .3) then P.crouch = not P.crouch end
    local f = P.cy; local ix, iz = I.x, I.y; local l = math.sqrt(ix * ix + iz * iz); P.running = I.run and l > .3 and P.stam > .02 and not P.aim; if P.running then P.crouch = false end
    if P.exhaust then P.running = false; if P.stam > .3 then P.exhaust = nil end elseif P.stam <= .03 then P.exhaust = true; U.ui("breath", .5) end
    sp = P.running and 5.6 or P.crouch and 1.7 or P.aim and 1.2 or 2.3
    if l > .1 then local dx = (cos(f) * ix + sin(f) * iz) / l; local dz = (-sin(f) * ix + cos(f) * iz) / l; mv = V(dx * sp, -4, dz * sp); if not P.aim then P.yaw = lerp_angle(P.yaw, math.atan(dx, dz), math.min(dt * 10, 1)) end; P.stepd = P.stepd + sp * dt
      local L = P.running and 1.45 or P.crouch and .55 or .78
      if P.stepd > L then P.stepd = 0; local s = G.surface(p); U.snd("step_" .. s .. randi_range(1, 4), p, P.running and .8 or P.crouch and .13 or .38); P.noise(P.running and 8.5 or P.crouch and .7 or 2.6)
        if F.in_pool(p.x, p.z) then P.prints = 16; U.snd("slop", p, .25, 1.3) elseif P.prints > 0 then P.prints = P.prints - 1; P.ft = not P.ft; local k = P.ft and .1 or -.1; F.floor("foot", p.x + cos(P.yaw) * k, p.z - sin(P.yaw) * k, .13, P.yaw + math.pi, .31) end end
      P.stam = clamp(P.stam + (P.running and -dt / 11 or dt / 6), 0, 1)
      if not P.busy then if P.running then P.play("run", .14, sp / A.speed.hero.run) elseif P.crouch then P.play("sneak", .22, sp / A.speed.hero.sneak) elseif P.aim then P.play("aim", .15) else P.play("walk", .2, sp / A.speed.hero.walk) end end
    else sp = 0; P.running = false; P.stam = math.min(P.stam + dt / 5, 1); if not P.busy then P.play(P.aim and "aim" or P.crouch and "crouch" or (G.alarm or 0) >= 1 and "ready" or (P.hidden and "hide") or "idle", .25) end end
    if P.aim then P.yaw = lerp_angle(P.yaw, P.cy + math.pi, math.min(dt * 14, 1)) end
  end
  -- разгон и торможение
  if can then local o = P.vel or V(0, 0, 0); local kk = math.min(dt * (sp > 0 and 11 or 16), 1); P.vel = V(o.x + (mv.x - o.x) * kk, 0, o.z + (mv.z - o.z) * kk); mv = V(P.vel.x, -4, P.vel.z) elseif P.trav then P.vel = V(P.trav.dx * 5, 0, P.trav.dz * 5) else P.vel = nil end
  -- паркур
  if can and not P.aim and not P.dead then
    P.pt = (P.pt or 0) - dt; local l = math.sqrt(I.x ^ 2 + I.y ^ 2); local go = l > .3 and math.atan(cos(P.cy) * I.x + sin(P.cy) * I.y, -sin(P.cy) * I.x + cos(P.cy) * I.y) or P.cy + math.pi
    if P.pt <= 0 or I.dodge then P.pt = .08; P.ob = P.probe(go, P.running and 1.7 or 1.1) end
    if P.running and l > .3 and G.doorkick(p, sin(go), cos(go)) then P.play("doorkick", .06, 1.2, false, 0); P.busy = "door"; P.bt = .45; P.bd = nil; P.be = {}; P.el = 0
    elseif P.running and I.crouch and l > .3 then P.slide()
    elseif P.ob and (I.dodge or (P.running and P.ob.top < 1.32 and P.ob.d < 1.05 and U.ang(P.yaw, go) < .5)) then P.vault(P.ob); P.ob = nil
    elseif I.dodge and not P.busy then local w = P.running and Physics.raycast(V(p.x, 1.2, p.z), V(p.x + sin(go) * 1.3, 1.2, p.z + cos(go) * 1.3), G.chars)
      if w and w.normal and math.abs(w.normal.y) < .3 and U.wall(w.position.x - w.normal.x * .1, w.position.z - w.normal.z * .1) then P.wallkick(w.normal) else P.roll(go) end end
  else P.ob = nil end
  if P.trav and P.busy == "park" then local v = park_step(dt); if v then mv = v else return P.camstep and P.camstep() end end
  if P.lunge then P.lunge = P.lunge - dt; local lk = P.dash and 4.6 or 1.5; mv = V(sin(P.yaw) * lk, -4, cos(P.yaw) * lk); if P.lunge <= 0 then P.lunge = nil; P.dash = nil end end
  if P.push then mv = mv + P.push; P.push = P.push * math.max(1 - dt * 6, 0); if P.push:length() < .1 then P.push = nil end end
  if P.busy ~= "exec" then b.velocity = mv; b:move_and_slide(); P.m.rotation = V(0, P.yaw, 0); if b.position.y < -.5 then b.position = V(p.x, .05, p.z) end end
  -- действия
  if not P.busy and not G.frozen then
    if I.aim_just and P.weapon ~= "pistol" then P.parry() return end
    local T = (P.weapon ~= "pistol" or P.mag > 0) and P.target() or nil; P.T = T
    if T and T.open and I.fire_just then local n = 0; for _, o in ipairs(E.list) do if o ~= T and o.active and o.state == "chase" then n = n + 1 end end; P.hold, P.lv = nil, nil; H.ring.visible = false; P.execute(T, P.weapon == "pistol" and 1 or n > 0 and 1 or 2) return end
    if T and not T.open or P.hold then
      if I.fire and T then P.hold = (P.hold or 0) + dt; local lv = (P.weapon == "pistol") and 1 or P.hold > 2.3 and 3 or P.hold > 1.05 and 2 or 1; if P.lv ~= lv then P.lv = lv; if lv > 1 then U.ui("tension", .25 + lv * .1, .8 + lv * .2) end end; H.ring.visible = true; H.ring.value = P.weapon == "pistol" and 1 or math.min(P.hold / 2.3, 1); H.ring.fill_color = lv == 3 and Color(1, .08, .05, 1) or lv == 2 and Color(1, .8, .15, 1) or Color(1, 1, 1, 1)
      elseif P.hold and T then local lv = P.lv or 1; P.hold, P.lv = nil, nil; H.ring.visible = false; P.execute(T, lv) return
      else P.hold, P.lv = nil, nil; H.ring.visible = false end
    elseif I.fire_just then if P.aim then shoot() else melee() end
    elseif I.throw and P.bottles > 0 then throw()
    elseif I.heal and P.pills > 0 and P.hp < 100 then P.pills = P.pills - 1; U.snd("pills", p + V(0, 1.4, 0), .7); local l = P.play("inject", .2, 1.6, false, 0) / 1.6; busy("heal", l * .85, function() P.hp = math.min(P.hp + 45, 100) end)
    elseif I.reload and P.weapon == "pistol" then P.reload()
    elseif I.slot and P.has[P.ORDER[I.slot]] then P.equip(P.ORDER[I.slot])
    elseif I.wheel ~= 0 then local k = 1; for i, w in ipairs(P.ORDER) do if w == P.weapon then k = i end end; for _ = 1, 6 do k = (k - 1 + (I.wheel > 0 and -1 or 1)) % 6 + 1; if P.has[P.ORDER[k]] then break end end; P.equip(P.ORDER[k]) end
  else H.ring.visible = false; P.hold = nil; P.T = nil end
  H.cross.visible = P.aim and true or false
end
function P.camera(dt, I)
  local cam = P.cam; local kl = P.cut or G.cine; if P.key.visible ~= (kl and true or false) then P.key.visible = kl and true or false end
  if kl then P.key.position = cam.position + V(cos(cam.rotation.y) * -.10, .14, sin(cam.rotation.y) * .10); P.key.rotation = cam.rotation; P.key.light_energy = 2.3 * (randf() < .04 and .5 or 1) end
  local fp = P.b.position; P.fill.position = V(fp.x + sin(P.cy) * .9 + cos(P.cy) * .5, 2.0, fp.z + cos(P.cy) * .9 - sin(P.cy) * .5); if not P.dead then P.cy = P.cy - I.mx * .0023 * (P.aim and .55 or 1) * G.sens; P.cp = clamp(P.cp - I.my * .0021 * (P.aim and .55 or 1) * G.sens, -1.15, .9) end
  P.shake = math.max(P.shake - dt * 1.4, 0); P.recoil = math.max(P.recoil - dt * .25, 0); local sh = P.shake * .03; local t = G.t
  if G.cine then local c = G.cine; cam.position = c.p + V(sin(t * 1.3) * .01, sin(t * 1.7) * .012, 0); cam:look_at(c.at); cam.fov = c.f or 50; return end
  if P.cut then
    local c = P.cut; c.t = c.t + dt; local n = c.e.neck.global_position; c.look = c.look and c.t > dt * 1.5 and c.look + (n - c.look) * math.min(dt * 6, 1) or n; local mid = V(c.c.x, 1.2, c.c.z); local look = c.look * .65 + mid * .35
    cam.position = c.p + V(sin(t * 2.1) * .018 + sin(t * 17) * sh, sin(t * 2.7) * .016 + sin(t * 23) * sh, cos(t * 1.9) * .018); cam:look_at(look); cam.fov = c.f - math.min(c.t, 3) * 2.2; G.env.dof_enabled = true; G.env.dof_focus_distance = (cam.position - c.look):length(); G.env.dof_blur_amount = .03; G.env.motion_blur = 0; P.fill.position = cam.position + V(0, .5, 0); P.fill.light_energy = .3; return
  end
  local p = P.b.position; local h = P.dead and .7 or P.crouch and 1.22 or 1.55; P.ch = lerp(P.ch or h, h, math.min(dt * 7, 1)); local d = P.aim and .95 or P.dead and 2.6 or 1.95; local s = P.aim and .38 or .42; P.camd = lerp(P.camd, d, math.min(dt * 9, 1))
  if P.dead then P.cp = lerp(P.cp, -.7, dt); P.cy = P.cy + dt * .12 end
  local piv = V(p.x, P.ch, p.z); P.piv = P.piv and P.piv + (piv - P.piv) * math.min(dt * 18, 1) or piv; local rx, rz = cos(P.cy), -sin(P.cy); local side = P.piv + V(rx * s, .06, rz * s)
  local h1 = Physics.raycast(P.piv, side + V(rx * .15, 0, rz * .15), G.chars); if h1 then side = P.piv + (side - P.piv) * clamp((h1.distance - .17) / (s + .02), 0, 1) end
  local f = camdir(); local want = side - f * P.camd; local h2 = Physics.sphere_cast(side, want, .14, G.chars); local k = h2 and math.max(h2.distance - .05, .12) or P.camd; P.cd = P.cd and (k < P.cd and k or lerp(P.cd, k, math.min(dt * 5, 1))) or k; local c = side - f * P.cd
  if c.y < .15 then c = V(c.x, .15, c.z) end; P.m.visible = P.cd > .42 or P.dead
  cam.position = c + V(sin(t * 31) * sh, sin(t * 37) * sh, 0); cam.rotation = V(P.cp + P.recoil + sin(t * 29) * sh * .4, P.cy, P.running and sin(t * 9) * .004 or 0); cam.fov = lerp(cam.fov, P.aim and 46 or (P.running or P.trav) and 74 or 62, math.min(dt * 6, 1))
end
return P
