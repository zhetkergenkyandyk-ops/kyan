-- ЭФИР 04:44 — ход игры: сцена, двери, предметы, сюжет, босс, концовки
local U = load("res://scripts/util.lua")
local F = load("res://scripts/fx.lua")
local E = load("res://scripts/enemy.lua")
local P = load("res://scripts/player.lua")
local H = load("res://scripts/hud.lua")
local L = load("res://scripts/lines.lua")
local D = U.D
local G = { t = 0, vol = game_get("volume", .9), sens = game_get("sens", 1), chars = {}, dead = {}, alarm = 0 }
local V = Vector3
local doors, items, trig, screens, queue = {}, {}, {}, {}, {}
G.DIF = ({ [0] = { dmg = .55, see = .75, hp = .85 }, { dmg = 1, see = 1, hp = 1 }, { dmg = 1.6, see = 1.3, hp = 1.2 } })[tonumber(game_get("dif", 1)) or 1]
local function scene0() G.sc = { t = G.t, ex = 0, gore = 0, hurt = 0, seen = 0, par = 0 } end; scene0()
local env, talk, talkT = nil, nil, 0
local test

G.surface = function(p) for _, r in ipairs(D.rooms) do if p.x >= r[2] and p.x < r[4] and p.z >= r[3] and p.z < r[5] then local k = r[1]; if k == "arch" or k == "stud" or k == "ward" then return "w" elseif k == "store" or k == "c4" or k == "ctrl" or k == "lift" then return "c" end end end; return "t" end
local function room(p) for _, r in ipairs(D.rooms) do if p.x >= r[2] and p.x < r[4] and p.z >= r[3] and p.z < r[5] then return r[1] end end end
-- картинка «плёнки» во время казни
function G.look(k) env.film_grain = .13 + .12 * k; env.chromatic_aberration = .06 + .04 * k; env.vignette = .42 + .12 * k; env.volumetric_fog_density = .014 - .006 * k; env.adjustment_saturation = .98 + .08 * k; env.adjustment_contrast = 1; env.sharpen = .25; env.motion_blur = .08 end
-- реплики: очередь
function G.say(id, delay, cb) queue[#queue + 1] = { id = id, t = delay or 0, cb = cb } end
function G.think(txt, delay) queue[#queue + 1] = { txt = txt, t = delay or 0 } end
function G.verakill() if not talk and #queue == 0 and not G.boss_on then G.say("vk" .. randi_range(1, 4), .3) end end
local function talk_step(dt)
  if talkT > 0 then talkT = talkT - dt; if talkT <= 0 then local c = talk and talk.cb; if talk and talk.id and L[talk.id].who == "anna" then U.ui("radio_off", .3) end; talk = nil; if c then c() end end return end
  local q = queue[1]; if not q then return end; q.t = q.t - dt; if q.t > 0 or P.busy == "exec" then return end
  table.remove(queue, 1); talk = q
  if q.id then local l = L[q.id]; talkT = l.t + .35; H.say(l.text, l.t + .5, l.who); if l.who == "anna" then U.ui("radio_on", .3); if q.id == "v12" then U.ui(q.id, .8, .8) else U.ui(q.id, .85) end elseif l.who == "director" then U.ui(q.id, .95) else U.ui(q.id, .9) end else talkT = 1.2 + #q.txt * .032; H.say(q.txt, talkT, "hero") end
end
local function objective(t) H.obj.text = t; G.obj = t end

-- ---------- контрольные точки ----------
local function save(id)
  if test then return end
  local has = {}; for k in pairs(P.has) do has[#has + 1] = k end; local it = {}; for i, x in ipairs(items) do if x.taken then it[#it + 1] = i end end
  game_set("cp", id); game_set("cp_has", table.concat(has, ",")); game_set("cp_n", table.concat({ P.hp, P.pills, P.bottles, P.ammo, P.mag, G.kills or 0, G.rating or 0 }, ",")); game_set("cp_w", P.weapon); game_set("cp_items", table.concat(it, ",")); game_set("cp_key", P.keys.key and 1 or 0); game_set("cp_reel", G.reel and 1 or 0); if save_data then game_set("save", table.concat({ id, game_get("cp_has"), game_get("cp_n"), P.weapon, game_get("cp_items"), game_get("cp_key"), game_get("cp_reel") }, ";")); local s = load_data() or ""; save_data(game_get("save") .. "\n" .. (s:match("\n([^\n]*)") or "9,5,3,1")) end
end
-- ---------- итоги сцены: сколько звёзд даёт «Эфир» ----------
local function scene_card(id)
  local s = G.sc; local n = tonumber(id:sub(2)) or 1; if G.t - s.t < 6 then scene0() return end
  local k = 1 + math.min(s.ex * .5, 1.5) + math.min(s.gore * .15, .5) + (s.hurt == 0 and 1 or s.hurt < 45 and .5 or 0) + (s.seen == 0 and 1 or s.seen < 3 and .5 or 0) + math.min(s.par * .25, .5); k = math.max(1, math.min(5, math.floor(k + .5))); G.rating = (G.rating or 0) + 50 * k; G.stars = (G.stars or 0) + k
  H.card(n, k, { { "КАЗНИ", s.ex }, { "ЗАМЕЧЕН", s.seen }, { "УРОН", math.floor(s.hurt) }, { "ОТБИТО", s.par }, { "ВРЕМЯ", string.format("%d:%02d", math.floor((G.t - s.t) / 60), math.floor((G.t - s.t) % 60)) } }); if k >= 4 then U.ui("applause", .5) end; scene0()
end
-- порядок отделений: где стоим после каждой точки и какие двери уже открыты
local CP = { d1 = { .25, -9.3, math.pi, "Найди выход из санатория" }, d2 = { .25, -29.6, math.pi, "Пройди через душевую" }, d3 = { -9.1, -37.75, -math.pi / 2, "Доберись до операционной" }, d4 = { -25.6, -37.75, -math.pi / 2, "Найди ключ от отделения" }, d5 = { -30.75, -44.2, math.pi, "Иди в архив" }, d6 = { -30.75, -70.5, math.pi, "Найди запись Данила" }, d7 = { -22.9, -79.75, math.pi / 2, "Иди в студию" }, d8 = { -10.2, -79.75, math.pi / 2, "Убей Режиссёра" } }
local ORD = { "d1", "d2", "d3", "d4", "d5", "d6", "d7", "d8" }
local SEC = { c1 = 1, n1 = 1, wash = 2, c2 = 3, oper = 4, c3 = 5, n3 = 5, n4 = 5, ward = 5, arch = 6, c4 = 7, stud = 8 }

-- ---------- двери ----------
local function mk(cls, par, o) local n = cls.new(); for k, v in pairs(o) do n[k] = v end; par:add_child(n); return n end
local function door_make(d)
  local id, x, z, ax, w, lock, msg = table.unpack(d); local q = { id = id, x = x, z = z, ax = ax, w = w, lock = lock, msg = msg, leaves = {} }; local lift = id == "dl"; local yaw = ax == 1 and math.pi / 2 or 0
  local r = mk(Node3D, root, { position = V(x, 0, z), rotation = V(0, yaw, 0) }); q.r = r
  if lift then q.leaves[1] = mk(MeshInstance3D, r, { mesh = 9, mesh_file = "res://props/liftdoor.glb", position = V(0, 0, .1) })
  elseif w > 1.2 then for s = -1, 1, 2 do local h = mk(Node3D, r, { position = V(s * .75, 0, 0), rotation = V(0, s > 0 and math.pi or 0, 0) }); mk(MeshInstance3D, h, { mesh = 9, mesh_file = "res://props/doorleaf.glb" }); q.leaves[#q.leaves + 1] = h end
  else local h = mk(Node3D, r, { position = V(-.5, 0, 0) }); mk(MeshInstance3D, h, { mesh = 9, mesh_file = "res://props/doorone.glb" }); q.leaves[1] = h end
  local b = mk(StaticBody3D, root, { position = V(x, 1.1, z), collision_layer = 1 }); q.col = mk(CollisionShape3D, b, { shape = 0, size = ax == 1 and V(.24, 2.2, w) or V(w, 2.2, .24) }); q.body = b
  U.close(ax == 1 and x - .25 or x - w / 2, ax == 1 and z - w / 2 or z - .25, ax == 1 and x + .25 or x + w / 2, ax == 1 and z + w / 2 or z + .25, true); doors[#doors + 1] = q; doors[id] = q
end
local function door_open(q, quick)
  if q.open then return end; q.open = true; q.col.disabled = true; local hx, hz = q.ax == 1 and .25 or q.w / 2, q.ax == 1 and q.w / 2 or .25; U.close(q.x - hx, q.z - hz, q.x + hx, q.z + hz, false)
  local p = P.b and P.b.position or V(q.x, 0, q.z + 1); local side = q.ax == 1 and (p.x > q.x and 1 or -1) or (p.z > q.z and 1 or -1); local kick = quick == .5; if kick then quick = nil end; local t = quick and .01 or kick and .16 or .85
  if q.id == "dl" then tween(q.leaves[1], "position", V(.98, 0, .1), quick and .01 or 1.6) return end
  if q.w > 1.2 then tween(q.leaves[1], "rotation", V(0, side * 1.72, 0), t); tween(q.leaves[2], "rotation", V(0, math.pi - side * 1.72, 0), t) else tween(q.leaves[1], "rotation", V(0, side * 1.72, 0), t) end
  if kick then U.snd("crack1", V(q.x, 1.2, q.z), 1, .6); U.snd("metal", V(q.x, 1.2, q.z), .9, .7); E.noise(V(q.x, 0, q.z), 13); P.shake = .6; F.sparks(V(q.x, 1.1, q.z)); for _, e in ipairs(E.list) do if e.active and not e.boss and e.state ~= "dead" and e.state ~= "wait" and E.dist(e, V(q.x, 0, q.z)) < 1.7 then E.hurt(e, 18, p, "pipe", nil, "brow") end end end
  if not quick then U.snd("door", V(q.x, 1.2, q.z), .8); E.noise(V(q.x, 0, q.z), 4.5) end
end
local EV = {}
local function door_try(q)
  if q.lock == "radio" and not P.keys.radio or q.lock == "key" and not P.keys.key or q.lock == "boss" and not G.boss_dead or q.lock == "choice" and not G.choice then U.snd("locked", V(q.x, 1.1, q.z), .7); H.toast(q.msg); return end
  door_open(q, G.kick and .5); if EV[q.id] then EV[q.id]() end; if CP[q.id] then save(q.id); scene_card(q.id); objective(CP[q.id][4]) end
end
G.doorkick = function(p, fx, fz) for _, q in ipairs(doors) do if not q.open and q.id ~= "dl" then local dx, dz = q.x - p.x, q.z - p.z; local d = math.sqrt(dx * dx + dz * dz); if d < 1.25 and dx * fx + dz * fz > .5 * d and not (q.lock == "radio" and not P.keys.radio or q.lock == "key" and not P.keys.key or q.lock == "boss" and not G.boss_dead or q.lock == "choice") then G.kick = true; door_try(q); G.kick = nil; return true end end end end

-- ---------- предметы ----------
local IT = { knife = { "w_knife", "Нож" }, pipe = { "w_pipe", "Лом" }, axe = { "w_axe", "Топор" }, cable = { "w_cable", "Кабель: сзади — удавка" }, pistol = { "w_pistol", "Пистолет" }, bottle = { "w_bottle", "Бутылка" }, pills = { "i_pills", "Обезболивающее" }, ammo = { "i_ammo", "Патроны" }, key = { "i_key", "Ключ от отделения" }, radio = { "i_radio", "Рация" }, note = { "i_note", "Записка" }, reel = { "i_reel", "Плёнка с именем брата" } }
local NOTE = "Кто найдёт — читайте быстро.\n\nСанаторий закрыли в девяносто первом, а студию нет. Каждую ночь в 04:44 идёт «Эфир». Нас выпускают в коридоры, их — следом. Всё снимают.\n\nСначала я слушал голос в рации. Она добрая. Она знает, где ключи. Она всегда ведёт туда, где горит свет и стоит камера.\n\nРежиссёр просто мясник. Он сам её боится.\n\nПульт в аппаратной, за студией. Рубильник справа. Если дойдёте — не садитесь в кресло.\n\nД. В."
local function item_make(i, d, taken)
  local k, x, y, z = d[1], d[2], d[3], d[4]; local q = { k = k, x = x, y = y, z = z, i = i, taken = taken }; items[i] = q; if taken then return end
  local flat = k == "knife" or k == "pipe" or k == "axe" or k == "pistol" or (k == "bottle"); q.n = mk(MeshInstance3D, root, { mesh = 9, mesh_file = "res://props/" .. IT[k][1] .. ".glb", position = V(x, y + (flat and .03 or 0), z), rotation = flat and (k == "bottle" and V(math.pi / 2, i * 1.7, 0) or V(0, i * 1.7, math.pi / 2)) or V(0, i * 1.3, 0) })
  q.g = mk(OmniLight3D, root, { position = V(x, y + .35, z), light_color = Color(1, .92, .7, 1), light_energy = .16, omni_range = 1.0, shadow_enabled = false, visible = false })
end
local function item_take(q)
  q.taken = true; q.n:queue_free(); q.g:queue_free(); U.ui("pick", .7); H.toast(IT[q.k][2]); local k = q.k
  if P.w[k] and k ~= "bottle" then P.has[k] = true; if k == "pistol" then P.mag = 6 end; P.busy = nil; P.equip(k)
  elseif k == "bottle" then P.bottles = P.bottles + 1; if not G.tb then G.tb = true; H.toast("Бутылка. Q — бросить: шум уводит охотников") end
  elseif k == "pills" then P.pills = P.pills + 1; if not G.tp then G.tp = true; H.toast("Обезболивающее. F — принять") end
  elseif k == "ammo" then P.ammo = P.ammo + 6
  elseif k == "key" then P.keys.key = true; objective("Открой отделение — дверь в южной стене")
  elseif k == "radio" then P.keys.radio = true; G.say("v1", .4); G.say("v2", .3); G.say("v3", .3); objective("Возьми нож и выходи в коридор")
  elseif k == "note" then H.notet.text = NOTE; H.note.visible = true; G.reading = true
  elseif k == "reel" then G.reel = true; objective("Дослушай плёнку и иди к студии"); G.say("b1", .5); G.think("Веры нет… Тогда кто со мной говорит?", .5) end
end

-- ---------- события дверей и зон ----------
function EV.d1() G.say("v4", 1.2) end
function EV.d2() G.say("v5", .8) end
function EV.d4() G.say("v7", .8); G.think("Я не говорил ей, как меня зовут.", 1) end
function EV.d5() G.say("v8", .8) end
function EV.d6() G.say("v9", .6) end
function EV.d7() if G.reel then G.say("v10", .6) end end
function EV.d8() G.boss_start() end
local function trigger(id)
  if id == "rush" then G.say("v6", 0); for _, l in ipairs(U.lamps) do if l.x < -8.5 and l.x > -24.5 and l.z < -36.5 and l.z > -39.5 then l.f = 1.2 end end; get_tree():create_timer(1.6, function() for _, e in ipairs(E.list) do if e.tag == "rush" and e.state == "wait" then e.state = "patrol"; U.snd("rush", e.b.position + V(0, 1.5, 0), 1); E.alert(e) end end end)
  elseif id == "tvwall" then for _, s in ipairs(screens) do s.on = true end; U.ui("static", .4); G.say("r1", .2) end
end

-- ---------- босс ----------
function G.boss_start()
  if G.boss_on then return end; G.boss_on = true; P.hidden = false; local e = E.spawn("director", D.boss[1], D.boss[2], "cleaver", { { D.boss[1], D.boss[2] } }, 1); e.yaw = -math.pi / 2; e.state = "chase"; e.active = true; e.b.visible = true; G.boss_e = e; local ph, mode, mt, nextc = 1, "intro", 0, 5; e.mark.visible = false
  G.frozen = true; E.play(e, "bow", 0, 1, false, 0); local bp = e.b.position; G.cine = { p = V(bp.x - 2.3, .55, bp.z + 1.2), at = V(bp.x, 1.35, bp.z), f = 52 }; H.vt = .6; G.look(1.8); U.ui("sting", .7); G.say("r2", .4); e.yaw = math.atan(-2.6, 1.4); e.m.rotation = V(0, e.yaw, 0)
  local function set(m, clip, spd, loop) mode = m; mt = 0; e.done = false; if clip then e.clip = nil; return E.play(e, clip, .15, spd or 1, loop, 0) / (spd or 1) end end
  local function stun(t) if mode == "dying" or mode == "kneel" then return end; e.stun = t; set("stun", "stagger", .8, false); U.snd("boss_pain", bp, 1); U.ui("tvoff", .5) end
  e.on_bottle = function() if mode ~= "intro" and (e.nb or 0) < G.t then e.nb = G.t + 9; stun(2.2) end end
  local len = 1
  e.on_hurt = function(dmg, wpn)
    e.pain = (e.pain or 0) + dmg; if e.pain > 120 and mode == "move" then e.pain = 0; stun(1.4) end; if randf() < .3 then U.snd("boss_pain", e.b.position + V(0, 1.8, 0), .7) end
    if ph == 1 and e.hp < 470 then ph = 2; G.say("r3", 0); for _, l in ipairs(U.lamps) do if l.x > -11 and l.x < 7 and l.z < -72 and l.z > -90 and l.e > 8 then l.f = .8 end end; local a = E.spawn("runner", -9.6, -79.7, "knife", { { -9.6, -79.7 } }, 1); E.alert(a, true); a.active = true; a.b.visible = true
    elseif ph == 2 and e.hp < 220 then ph = 3; G.say("r5", 0); U.loop("boss", .85); local a = E.spawn("hunter", 5.6, -81.2, "club", { { 5.6, -81.2 } }, 1); E.alert(a, true) end
    if e.hp <= 0 and mode ~= "kneel" and mode ~= "dying" then e.hp = 1; len = set("kneel", "kneel", 1, false); e.stun = 0; U.snd("boss_die", e.b.position, 1); H.toast("Добей его"); G.finish = true; for _, o in ipairs(E.list) do if o ~= e and o.state ~= "dead" and o.active then E.die(o, "death2", V(0, 0, 1)) end end end
  end
  e.boss = function(dt, d, face, go_to, loco)
    mt = mt + dt; bp = e.b.position; local q = P.b.position; local yaw = U.yaw_to(bp.x, bp.z, q.x, q.z); H.bossb.visible = mode ~= "intro"; H.bossf.size = Vector2(600 * clamp(e.hp / 700, 0, 1), 10); if e.stun then e.stun = e.stun - dt end
    if mode == "intro" then if mt > 4.6 then G.cine = nil; G.frozen = false; H.vt = 0; G.look(0); U.loop("boss", .7); set("move"); e.clip = nil end return end
    if mode == "kneel" or mode == "dying" then return end
    if P.dead then E.play(e, "idle", .3) return end
    if mode == "stun" then if e.stun <= 0 then set("move") end return end
    local w = mode == "attack" and not e.done and e.h1 - mt < .36 and d < e.K.r + .6; e.mark.visible = w; e.mark.text = w and ((G.parries or 0) < 6 and "ПКМ!" or "!!") or ""; e.mark.font_color = Color(1, 1, 1, 1)
    if mode == "attack" then
      if mt < e.h1 then face(e, yaw, dt, ph == 1 and 4 or 5.5); if d > 1.3 then e.want = V(math.sin(e.yaw) * 1.9, -2, math.cos(e.yaw) * 1.9) end
      elseif not e.done then e.done = true; U.snd("swing", bp + V(0, 1.5, 0), 1, .7); if d < e.K.r + .3 and U.ang(e.yaw, yaw) < .95 then if P.guard(bp, e) then e.combo = 9; stun(1.7) return end; P.hurt(e.K.dmg, bp, "cleaver") else U.snd("metal", bp, .5, .8); if randf() < .3 then G.say("r4", 0) end end end
      if mt > len then e.combo = (e.combo or 0) + 1; if ph > 1 and e.combo < ph and d < 2.6 then len = set("attack", "attack" .. randi_range(1, 2), 1.15, false) * .85; e.h1 = len * .5 else e.combo = 0; e.cd = ph == 1 and 1.3 or .8; set("move") end end return end
    if mode == "windup" then face(e, yaw, dt, 6); if mt > .95 then set("charge"); e.cy = e.yaw; U.snd("roar", bp + V(0, 1.7, 0), 1) end return end
    if mode == "charge" then
      E.play(e, "run", .1, 1.7); e.want = V(math.sin(e.cy) * 7.4, -2, math.cos(e.cy) * 7.4); e.step = e.step + dt; if e.step > .2 then e.step = 0; U.snd("thud", bp, .5, 1.4); P.shake = math.max(P.shake, .18) end
      if d < 1.15 then P.hurt(25, bp, "club"); P.push = V(math.sin(e.cy), 0, math.cos(e.cy)) * 7; set("move"); e.cd = 1.5; e.clip = nil return end
      local h = Physics.raycast(V(bp.x, 1, bp.z), V(bp.x + math.sin(e.cy) * .85, 1, bp.z + math.cos(e.cy) * .85), G.chars); if h then U.snd("smash", h.position, .8); U.snd("metal", h.position, .8, .6); F.sparks(h.position); P.shake = .7; stun(3.4); H.toast("Он оглушён!") elseif mt > 2 then set("move") end return end
    -- move
    nextc = nextc - dt; if nextc <= 0 and d > 4 and U.see(V(bp.x, 1.2, bp.z), V(q.x, 1.2, q.z)) then nextc = ph == 3 and 5 or 8; e.clip = nil; E.play(e, "ready", .15); U.snd("growl2", bp + V(0, 1.7, 0), 1, .7); set("windup") return end
    if d < e.K.r and e.cd <= 0 then local n = randi_range(1, 2); len = set("attack", "attack" .. n, ph == 1 and .9 or 1.05, false) * .9; e.h1 = len * (n == 1 and .56 or .5) return end
    if d > 1.5 then go_to(e, q.x, q.z, ph == 1 and 1.7 or ph == 2 and 2.5 or 3.1, dt) else face(e, yaw, dt, 5) end; e.b.velocity = e.want; loco(e, ph > 1)
  end
  G.boss_finish = function()
    mode = "dying"; G.finish = nil; G.frozen = true; H.bossb.visible = false; local q = e.b.position; local f = V(math.sin(e.yaw), 0, math.cos(e.yaw)); local to = q + f * 1.05; if not U.free(to.x, to.z) then f = f * -1; to = q + f * 1.05 end; P.b.position = V(to.x, .01, to.z); P.yaw = math.atan(-f.x, -f.z); P.m.rotation = V(0, P.yaw, 0); if P.weapon == "fists" or P.weapon == "cable" or P.weapon == "pistol" then for _, w in ipairs { "axe", "pipe", "knife" } do if P.has[w] then P.busy = nil; P.equip(w); break end end end
    P.busy = "exec"; P.bt = 5.2; P.be = {}; P.el = 0; P.bd = function() G.frozen = false; G.cine = nil; H.vt = 0; G.look(0) end; H.vt = 1; G.look(1); U.loop("boss", 0); G.cine = { p = q + V(f.z * 1.7 + f.x * .4, 1.25, -f.x * 1.7 + f.z * .4), at = q + V(0, 1.1, 0), f = 46 }
    local function hit(t, k) P.be[#P.be + 1] = { t, function() local h = e.head.global_position; U.snd("bottle", h, 1, .6); U.snd("crack" .. k, h, 1); F.sparks(h); F.hit(h + V(0, -.12, 0), f * -1 + V(0, .4, 0), 1.2 + .3 * k); P.shake = .6; E.wound(e, k == 3 and "stump" or "throat", .05 + .02 * k, .2 * k); if k == 2 then e.m.hidden_parts = "screen"; U.ui("tvoff", .8) end; if k == 3 then e.m.hidden_parts = "tv,screen"; U.snd("smash", h, 1); F.gibs(h, 8, 1.3); F.follow = function() return e.neck.global_position + V(0, .08, 0) end; F.fountain(h, 3); U.snd("fountain", h, 1) end end } end
    P.play("swing", .1, .95, false, 0); hit(.42, 1); P.be[#P.be + 1] = { 1.15, function() P.play("swing", .1, .95, false, 0) end }; hit(1.6, 2); P.be[#P.be + 1] = { 2.35, function() P.play("swing", .1, .8, false, 0); Engine.time_scale = .5 end }; hit(2.85, 3); P.be[#P.be + 1] = { 3.1, function() Engine.time_scale = 1; e.boss = nil; E.die(e, "death2", f * -1, true); F.pool(q.x, q.z, 3, 12) end }
    G.boss_on = false; G.boss_dead = true; get_tree():create_timer(6.5, function() door_open(doors.d9); G.say("v11", .5); objective("Подойди к пульту эфира"); for _, l in ipairs(U.lamps) do if l.x > -11 and l.x < 7 and l.z < -72 then l.f = .2 end end end)
  end
end

-- ---------- концовки ----------
local function choice_open() G.choosing = true; G.frozen = true; Input.mouse_mode = 0; local r = mk(ColorRect, H.root, { anchor = 9, color = Color(0, 0, 0, .55) }); G.cui = r
  mk(Label, r, { anchor = 4, position = Vector2(0, -130), size = Vector2(1000, 40), horizontal_alignment = 1, font_size = 30, text = "ПУЛЬТ ЭФИРА" }); mk(Label, r, { anchor = 4, position = Vector2(0, -80), size = Vector2(860, 60), horizontal_alignment = 1, autowrap = true, font_size = 21, text = "На экранах — ты. Со спины. Камера стоит прямо за тобой." })
  for i, b in ipairs { { "1 — Рвануть рубильник", "cut" }, { "2 — Сесть в кресло", "sit" } } do local q = mk(Button, r, { anchor = 4, position = Vector2(i == 1 and -190 or 190, 20), size = Vector2(350, 60), text = b[1], font_size = 22, corner_radius = 0, color_normal = Color(.06, .06, .06, .95), color_hover = Color(.35, .04, .04, .95) }); q:connect("pressed", function() G.pick = b[2] end) end end
local function finish(big, small) H.game.visible = false; H.fadeto(1, .5); get_tree():create_timer(2.6, function() H.big.text = big; H.small.text = small; get_tree():create_timer(11, function() if not test then get_tree():change_scene_to_file("res://menu.tscn") end end) end) end
local function ending(k)
  G.choosing = false; G.cui:queue_free(); G.choice = k; Input.mouse_mode = 2; local c = D.console
  if k == "cut" then U.ui("switch", 1); F.sparks(V(13.2, 1.4, -80.2)); for _, s in ipairs(screens) do s.on = false; s.n.visible = false end; for _, l in ipairs(U.lamps) do if not (l.x > 9 and l.x < 11 and l.z < -84) and l.x > -24 then l.on = false end end; U.ui("tvoff", .9); U.loop("amb", .25); G.say("v12", 1, function() U.ui("static", .3); G.frozen = false; door_open(doors.dl); objective("Лифт. Уходи"); end); G.think("Данил… Прости. Я опоздал.", 1.2)
  else G.look(1); H.vt = 1; G.say("v13", 1.2, function() finish("ВТОРОЙ СЕЗОН", "Марк сел в кресло. Свет был тёплым, а голос — почти человеческим.\n\nСледующей ночью, в 04:44, в морге проснулся кто-то ещё.\n\nКонцовка: РЕЖИССЁР") end); G.cine = { p = V(c[1] - .9, 1.5, c[2] - .9), at = V(c[1] + .2, 1.45, c[2] + .9), f = 40 } end
end
local function escape() G.over = true; G.frozen = true; U.ui("switch", .7, .6); finish("ЭФИР ОКОНЧЕН", "Лифт поднялся в пустой вестибюль. На улице шёл снег.\nПлёнку с голосом Данила Марк отдал в милицию. Её вернули: «На ленте только шипение».\n\nВ 04:44 телевизор дома включился сам.\n\nКонцовка: ПОМЕХИ        Казнено: " .. (G.kills or 0) .. "      Рейтинг: " .. (G.rating or 0)) end
function G.on_death() Engine.time_scale = .5; H.big.text = ""; get_tree():create_timer(1.4, function() Engine.time_scale = 1; H.fadeto(1, .6) end); get_tree():create_timer(3.4, function() H.big.text = "ЗАПИСЬ ОБОРВАНА"; H.small.text = "Любая клавиша действия — с контрольной точки"; G.retry = true end) end

-- ---------- ввод ----------
local K, J = {}, {}
local function just(n) local d = Input.is_action_pressed(n); local r = d and not K[n]; J[n] = d; return r end
local function input()
  local v = Input.get_vector("move_left", "move_right", "move_forward", "move_back"); local m = Input.get_mouse_motion(); local I = { x = v.x, y = v.y, mx = m.x, my = m.y, run = Input.is_action_pressed("sprint"), crouch = just("crouch"), fire = Input.is_action_pressed("fire"), fire_just = just("fire"), aim = Input.is_action_pressed("aim"), aim_just = just("aim"), use = just("interact"), throw = just("throw"), heal = just("heal"), reload = just("reload"), esc = just("pause"), dodge = just("dodge"), wheel = Input.get_mouse_wheel() or 0 }
  I.mx = I.mx + (Input.get_action_strength("look_right") - Input.get_action_strength("look_left")) * 14; I.my = I.my + (Input.get_action_strength("look_down") - Input.get_action_strength("look_up")) * 10
  for i = 1, 6 do if just("slot" .. i) then I.slot = i end end; if just("next_weapon") then I.wheel = -1 end; for k, d in pairs(J) do K[k] = d end; return I
end

local function setup_env()
  env = root:get_node("Env"); G.env = env; U.init(G); U.lamps_init(); F.init(G); E.init(G)
end
local function split(s) local t = {}; for x in (s or ""):gmatch("[^,]+") do t[#t + 1] = x end; return t end
function _ready()
  root = self; G.root = self; local ok, T = pcall(load, "res://scripts/_test.lua"); if ok and type(T) == "table" then test = T; G.test = T end
  U.D = D; setup_env(); H.init(G); local cp = game_get("cp", ""); if test and test.cp then cp = test.cp end; if cp == 0 then cp = "" end; local lvl = 0; for i, k in ipairs(ORD) do if k == cp then lvl = i end end
  local st = CP[cp]; P.init(G, st and st[1] or D.start[1], st and st[2] or D.start[2], st and st[3] or math.pi * .8)
  for _, d in ipairs(D.doors) do door_make(d) end; for i, k in ipairs(ORD) do if i <= lvl then door_open(doors[k], true) end end
  local taken = {}; if lvl > 0 then for _, s in ipairs(split(game_get("cp_items", ""))) do taken[tonumber(s)] = true end; for _, s in ipairs(split(game_get("cp_has", ""))) do P.has[s] = true end; local n = split(game_get("cp_n", "")); if #n >= 7 then P.hp, P.pills, P.bottles, P.ammo, P.mag, G.kills, G.rating = math.max(tonumber(n[1]), 60), math.floor(tonumber(n[2])), math.floor(tonumber(n[3])), math.floor(tonumber(n[4])), math.floor(tonumber(n[5])), math.floor(tonumber(n[6])), math.floor(tonumber(n[7])) end; P.keys.radio = true; P.keys.key = game_get("cp_key", 0) == 1 or lvl >= 5; G.reel = game_get("cp_reel", 0) == 1; objective(st[4]) else objective("Осмотрись. Найди рацию") end
  if test and test.has then for _, w in ipairs(test.has) do P.has[w] = true end; P.mag, P.ammo, P.pills, P.bottles = 8, 24, 3, 3 end
  if lvl > 0 then local w = test and test.weapon or game_get("cp_w", "knife"); P.equip(P.has[w] and w or "fists") end
  for i, d in ipairs(D.items) do item_make(i, d, taken[i]) end
  for i, e in ipairs(D.enemies) do local r = room(V(e[2], 0, e[3])); if (SEC[r] or 9) >= lvl then local x = E.spawn(e[1], e[2], e[3], e[4], e[5], e[6], e[7], i) end end
  for _, h in ipairs(D.hang) do local m = mk(MeshInstance3D, root, { mesh = 9, mesh_file = "res://models/" .. h[1] .. ".glb", position = V(h[2], .55, h[3]), rotation = V(0, math.rad(h[4]), 0), hidden_parts = h[1] == "orderly" and "arm_l,cap_head,cap_arm_r" or h[1] == "runner" and "head,cap_arm_r,cap_arm_l" or "cap_head,cap_arm_r,cap_arm_l" }); E.wounds_now(m, h[1], h[1] == "orderly" and { { "sho_l", .10, .5 }, { "throat", .05, .5 } } or h[1] == "runner" and { { "stump", .10, .6 }, { "stump_b", .10, .5 } } or { { "throat", .07, .7 }, { "belly", .08, .5 } }); m:play_animation("hang", 0, randf_range(.8, 1.1), true, randf() * 2); mk(MeshInstance3D, root, { mesh = 9, mesh_file = "res://props/hook.glb", position = V(h[2], h[5], h[3]) }) end
  for i, d in ipairs(D.decor) do
    if d[1] == "screen" then local n = mk(MeshInstance3D, root, { mesh = 8, plane_size = Vector2(.352, .268), position = V(d[2], d[3], d[4]), rotation = V(0, math.rad(d[5]), 0), shading_mode = 0, albedo_texture = "res://tex/tv" .. (i % 3 + 1) .. ".jpg", albedo_color = Color(0, 0, 0, 1), cast_shadow = false }); screens[#screens + 1] = { n = n, on = d[3] > 1.2 or i < 4, ph = i * 1.7 }
    elseif d[1] == "opbody" then local m = mk(MeshInstance3D, root, { mesh = 9, mesh_file = "res://models/hunter.glb", position = V(d[2], d[3], d[4]), rotation = V(0, 0, 0), hidden_parts = "arm_r,cap_head,cap_arm_l" }); E.wounds_now(m, "hunter", { { "sho_r", .11, .4 }, { "belly", .10, .3 }, { "throat", .05, .2 } }); m:play_animation("corpse2", 0, 0, false, 0)
    elseif d[1] == "sit" then local m = mk(MeshInstance3D, root, { mesh = 9, mesh_file = d[2] > 0 and "res://models/orderly2.glb" or "res://models/runner2.glb", position = V(d[2], d[3], d[4]), rotation = V(0, math.rad(d[5]), 0), hidden_parts = "cap_head,cap_arm_r,cap_arm_l" }); E.wounds_now(m, d[2] > 0 and "orderly2" or "runner2", { { "throat", .07, .7 }, { "brow", .03, .2 } }); m:play_animation("sit", 0, 0, false, 0) end
  end
  for _, t in ipairs(D.triggers) do trig[#trig + 1] = { id = t[1], x = t[2], z = t[3], r = t[4] } end
  G.look(0); H.fadeto(0, lvl > 0 and .8 or .35); Input.mouse_mode = 2; U.loop("amb", .55); if lvl == 0 then G.think("Где я… Голова раскалывается. Надо выбираться.", 2.2) end; if cp == "d8" then get_tree():create_timer(.5, function() G.boss_start() end) end
  if test and test.start then test.start(G, P, E, U, F, H, doors, items) end; G.fart = 14
end
local function use_step(I)
  local p = P.b.position; local fx, fz = -math.sin(P.cy), -math.cos(P.cy); local best, bs, txt, act
  local function cand(x, z, r, t, f) local dx, dz = x - p.x, z - p.z; local d = math.sqrt(dx * dx + dz * dz); if d < r then local s = d - .7 * ((dx * fx + dz * fz) / math.max(d, .1)); if not bs or s < bs then bs, txt, act = s, t, f end end end
  for _, q in ipairs(items) do if not q.taken then local d = math.abs(q.x - p.x) + math.abs(q.z - p.z); q.g.visible = d < 5; cand(q.x, q.z, 1.45, "E — взять: " .. IT[q.k][2], function() item_take(q) end) end end
  for _, q in ipairs(doors) do if not q.open then cand(q.x, q.z, 1.5, "E — открыть", function() door_try(q) end) end end
  if G.boss_dead and not G.choice then cand(D.console[1], D.console[2], 1.6, "E — пульт", choice_open) end; if G.choice == "cut" and not G.over then cand(D.lift[1], D.lift[2], 1.0, "E — вверх", escape) end
  if G.finish then local q = G.boss_e.b.position; if (q - p):length() < 2.4 then txt, act = "E или ЛКМ — ДОБИТЬ", G.boss_finish; if I.fire_just then I.use = true end end end
  if P.busy or G.frozen then txt = nil end
  if txt then H.prompt.text = txt elseif P.T and P.T.open then H.prompt.text = "ЛКМ — казнить!" elseif P.T then H.prompt.text = P.weapon == "pistol" and "ЛКМ — казнь" or "Удерживай ЛКМ — казнь" elseif P.ob and not P.running and not P.busy then H.prompt.text = P.ob.top > 1.32 and "Пробел — перелезть" or "Пробел — перемахнуть" else H.prompt.text = "" end
  if I.use and txt and act then act() end
end
function _process(dt)
  dt = math.min(dt, .05); G.t = G.t + dt; local I = test and test.input and test.input(dt, G, P, E, U) or input()
  if G.retry and (I.use or I.fire_just) then G.retry = nil; get_tree():reload_current_scene() return end
  if G.reading then if I.use or I.esc then G.reading = nil; H.note.visible = false end; H.step(dt); return end
  if G.choosing then if Input.is_key_pressed("1") then G.pick = "cut" elseif Input.is_key_pressed("2") then G.pick = "sit" end; if G.pick then local k = G.pick; G.pick = nil; ending(k) end end
  if I.esc and not P.dead and not G.choosing then G.paused = not G.paused; H.pause.visible = G.paused; Input.mouse_mode = G.paused and 0 or 2; Engine.time_scale = G.paused and 0 or 1 end
  if G.pause_cmd then local c = G.pause_cmd; G.pause_cmd = nil; Engine.time_scale = 1; G.paused = false; H.pause.visible = false; Input.mouse_mode = 2; if c == "retry" then get_tree():reload_current_scene() return elseif c == "menu" then get_tree():change_scene_to_file("res://menu.tscn") return end end
  if G.paused then return end
  P.step(dt, I); P.bottle_step(dt); E.torches(dt); local al, chase = 0, false; E.bleed(dt); for _, e in ipairs(E.list) do E.update(e, dt); if e.active and e.state ~= "dead" and e.state ~= "wait" then if e.state == "chase" then chase = true; al = 1 else al = math.max(al, math.min(e.see, .95)) end end end; G.alarm = al
  use_step(I); P.camera(dt, I); F.step(dt, P.b.position); U.lamps_step(dt, P.b.position, G.t); U.loops_step(dt); talk_step(dt); H.step(dt)
  for i = #trig, 1, -1 do local q = trig[i]; local p = P.b.position; if (p.x - q.x) ^ 2 + (p.z - q.z) ^ 2 < q.r ^ 2 then table.remove(trig, i); trigger(q.id) end end
  if G.boss_on then U.loop("chase", 0); U.loop("tense", 0) else U.loop("chase", chase and .62 or 0); U.loop("tense", (not chase and al > .3) and .5 or 0) end
  G.hb = (G.hb or 0) - dt; if (P.hp < 40 or chase) and not P.dead and G.hb <= 0 then G.hb = P.hp < 40 and .8 or .62; U.ui("heart", P.hp < 40 and .8 or .3) end
  G.fart = G.fart - dt; if G.fart <= 0 then G.fart = randf_range(12, 28); local a = randf() * 6.28; U.snd("far" .. randi_range(1, 3), P.b.position + V(math.cos(a) * 9, 2, math.sin(a) * 9), .8) end
  for _, s in ipairs(screens) do local k = s.on and (1.5 + .5 * math.sin(G.t * 17 + s.ph) * math.sin(G.t * 5 + s.ph)) or .01; s.n.albedo_color = Color(k * .8, k * .95, k * 1.1, 1) end
  H.air(G.t, G.rating or 0)
end
