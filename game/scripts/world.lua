-- 3D: запечённая комната, кот, гости, стакан и живой свет для подвижных предметов
local D = require("scripts/data")
local W = {level = 0, phase = 1, floor = 1}
local front, hall                       -- стойка (1 этаж) и зал наверху
local paper
local host
local function V(x, y, z) return Vector3(x, y, z) end
local rnd = math.random
local room, cat, guest, cup, fx = {}, {}, {}, {layers = {}, ice = {}}, {}
local sun, env, lamp, fill
local ROOM, CAT, ACC = "res://assets/room/", "res://assets/cat/", "res://assets/acc/"
local COUNTER = 1.01

local function node(cls, name, par, pos) local n = _ENV[cls].new(name); if pos then n.position = pos end; (par or host):add_child(n); return n end
local function model(file, par, pos) local n = node("MeshInstance3D", "m", par, pos); n.mesh = 9; n.mesh_file = file; n.animation_autoplay = false; return n end
-- персонажи: свет уже запечён в их текстуры, время суток только подкрашивает
local TINT = {{1, .96, .93}, {1, 1, .995}, {1, .87, .79}, {.84, .79, .92}}
local chars = {}
local function tint() local c = TINT[W.phase]; return Color(c[1], c[2], c[3]) end
local function ch(name, par, pos)
  local n = model(CAT .. name .. ".glb", par, pos)
  n.albedo_texture = CAT .. name .. ".jpg"; n.shading_mode = 0; n.cast_shadow = false; n.albedo_color = tint()
  chars[#chars + 1] = n; return n
end
local function retint() local c = tint(); for _, n in ipairs(chars) do n.albedo_color = c end end
local function thing(name, par, pos)        -- вещь или украшение с запечённым светом
  local n = model(ACC .. name .. ".glb", par, pos)
  n.albedo_texture = ACC .. name .. ".jpg"; n.shading_mode = 0; n.cast_shadow = false; n.albedo_color = tint()
  chars[#chars + 1] = n; return n
end
local function prim(mesh, par, pos) local n = node("MeshInstance3D", "p", par, pos); n.mesh = mesh; return n end
local function cyl(par, pos, rt, rb, h, col) local n = prim(4, par, pos); n.top_radius = rt; n.bottom_radius = rb; n.height = h; n.radial_segments = 32; n.rings = 1; n.albedo_color = col; n.roughness = .25; return n end
local function particles(name, o)
  local p = node("CPUParticles3D", name); p.emitting = false
  for k, v in pairs(o) do p[k] = v end
  fx[name] = p; return p
end
function W.burst(name, pos, col) local p = fx[name]; if pos then p.position = pos end; if col then p.color_start = col end; p:restart() end

function W.init(h)
  host = h
  sun = node("DirectionalLight3D", "Sun"); sun.directional_shadow_max_distance = 30
  lamp = node("OmniLight3D", "Lamp", nil, V(0, 2.6, .5)); lamp.omni_range = 7; lamp.light_color = Color(1, .72, .4)
  fill = node("OmniLight3D", "Fill", nil, V(-1.6, 2.2, 2.6)); fill.omni_range = 8; fill.light_color = Color(1, .92, .86)
  env = node("WorldEnvironment", "Env"); env.background_mode = 2; env.sky_type = 0; env.sky_curve = .25; env.tonemap_mode = 0; env.tonemap_exposure = 1
  env.glow_enabled = true; env.glow_mode = 1; env.glow_intensity = .45; env.glow_hdr_threshold = .93; env.ssao_enabled = false; env.vignette = .12; env.sharpen = .25; env.chromatic_aberration = 0
  W.cam = node("Camera3D", "Cam"); W.cam.current = true; W.cam.far = 200

  front = node("Node3D", "Front"); hall = {root = node("Node3D", "Hall"), tables = {}, bar = {}}; hall.root.visible = false
  room.shell = model(ROOM .. "l1_shell.glb"); room.props = model(ROOM .. "l1_props.glb")
  for _, n in pairs(room) do n.shading_mode = 0; n.cast_shadow = false end

  -- кот собран из частей: уши, глаза, рот и лапы живут своей жизнью
  cat.root = node("Node3D", "Cat", front, V(0, .55, -.82))
  cat.body = ch("cat_body", cat.root)
  cat.tail = ch("cat_tail", cat.root, V(.3, .16, -.26))
  cat.head = node("Node3D", "Head", cat.root, V(0, .78, .02))
  ch("cat_head", cat.head)
  cat.ears, cat.eyes = {}, {}
  for i, s in ipairs{-1, 1} do
    cat.ears[i] = ch("cat_ear", cat.head, V(s * .29, .66, -.02))
    cat.eyes[i] = ch("cat_eye", cat.head, V(s * .205, .405, .405)); cat.eyes[i].rotation = V(0, s * .2, 0)
  end
  cat.shut = ch("cat_shut", cat.head, V(0, .41, .485)); cat.closed = ch("cat_closed", cat.head, V(0, .41, .485))
  cat.mouth = ch("cat_mouth", cat.head); cat.open = ch("cat_open", cat.head); ch("cat_whiskers", cat.head)
  cat.brows = ch("cat_brows", cat.head, V(0, .59, .39))
  cat.paws = {ch("cat_paw", cat.root, V(-.27, .62, .1)), ch("cat_paw", cat.root, V(.27, .62, .1))}
  cat.hats = {}

  -- свежая газета на стойке: по нажатию открывается
  paper = thing("paper", front, V(-.5, COUNTER, .2)); paper.rotation = V(0, .2, 0)

  guest.root = node("Node3D", "Guest", front); guest.root.visible = false; guest.sets = {}

  -- стакан
  cup.root = node("Node3D", "Cup", front, V(.78, COUNTER, .3))
  cup.glass = cyl(cup.root, V(0, .24, 0), .2, .155, .48, Color(.82, .93, 1, .2)); cup.glass.transparency = 2; cup.glass.refraction = .03; cup.glass.roughness = .04; cup.glass.cast_shadow = false
  cup.rim = prim(7, cup.root, V(0, .48, 0)); cup.rim.inner_radius = .188; cup.rim.outer_radius = .212; cup.rim.radial_segments = 48; cup.rim.rings = 8; cup.rim.albedo_color = Color(.93, .97, 1); cup.rim.roughness = .1
  cup.base = cyl(cup.root, V(0, .018, 0), .163, .163, .036, Color(.9, .95, 1))
  for i = 1, 3 do local l = cyl(cup.root, V(0, 0, 0), .16, .15, .12, Color(1, 1, 1)); l.visible = false; cup.layers[i] = l end
  cup.liquid = cyl(cup.root, V(0, .2, 0), .175, .148, .32, Color(1, 1, 1)); cup.liquid.visible = false
  cup.foam = cyl(cup.root, V(0, .39, 0), .185, .178, .07, Color(1, .96, .9)); cup.foam.roughness = .9; cup.foam.visible = false
  for i = 1, 3 do local c = prim(1, cup.root, V(math.cos(i * 2.1) * .08, .4 + i * .012, math.sin(i * 2.1) * .08)); c.size = V(.1, .1, .1); c.albedo_color = Color(.85, .96, 1); c.roughness = .03; c.metallic = .2; c.rotation = V(i * .7, i, i * .4); c.visible = false; cup.ice[i] = c end
  cup.straw = cyl(cup.root, V(.07, .46, 0), .018, .018, .46, Color(1, .42, .56)); cup.straw.rotation = V(0, 0, -.28); cup.straw.visible = false

  particles("steam", {amount = 10, lifetime = 1.3, emission_shape = 1, emission_radius = .08, direction = V(0, 1, 0), spread = .25, initial_velocity_min = .18, initial_velocity_max = .34, gravity = V(0, .12, 0), scale_start = .024, scale_end = .004, color_start = Color(1, 1, 1), color_end = Color(1, .95, .9), emission_energy = .5})
  particles("magic", {amount = 22, lifetime = 1.2, emission_shape = 1, emission_radius = .22, direction = V(0, 1, 0), spread = .9, initial_velocity_min = .2, initial_velocity_max = .6, gravity = V(0, .2, 0), scale_start = .045, scale_end = .005, color_start = Color(1, .85, .4), color_end = Color(.7, .5, 1), emission_energy = 3})
  particles("splash", {amount = 16, one_shot = true, explosiveness = 1, lifetime = .5, emission_shape = 1, emission_radius = .08, direction = V(0, 1, 0), spread = 1.1, initial_velocity_min = .8, initial_velocity_max = 2, gravity = V(0, -7, 0), scale_start = .05, scale_end = .01, emission_energy = .8})
  particles("party", {amount = 70, one_shot = true, explosiveness = .9, lifetime = 1.2, emission_shape = 1, emission_radius = .4, direction = V(0, 1, 0), spread = 1.1, initial_velocity_min = 2, initial_velocity_max = 4.5, gravity = V(0, -5, 0), particle_mesh = 0, scale_start = .045, scale_end = .008, color_start = Color(1, .85, .25), color_end = Color(1, .3, .6), emission_energy = 1.4})
  particles("hearts", {amount = 12, one_shot = true, explosiveness = .6, lifetime = 1.4, emission_shape = 1, emission_radius = .35, direction = V(0, 1, 0), spread = .5, initial_velocity_min = .5, initial_velocity_max = 1.1, gravity = V(0, .3, 0), scale_start = .09, scale_end = .02, color_start = Color(1, .35, .55), color_end = Color(1, .6, .75), emission_energy = 2})
end

-- ---------- комната и время суток ----------
local key = 0                           -- какая комната сейчас загружена
local show_hdec                         -- объявлена заранее: нужна в W.view
local function paint()
  local p = D.PHASES[W.phase].id
  for k, n in pairs(room) do n.albedo_texture = ROOM .. "l" .. key .. "_" .. p .. "_" .. k .. ".jpg" end
end
local function load_room(l)
  if key == l then return end
  key = l
  for k, n in pairs(room) do n.mesh_file = ROOM .. "l" .. l .. "_" .. k .. ".glb" end
  paint()
end
-- вещи в залах: видны только на своём этаже
local hdec = {}
function show_hdec() for _, x in pairs(hdec) do x.n.visible = x.f == W.floor end end
function W.hall_decor(has)
  for _, d in ipairs(D.HDECOR) do
    if not hdec[d.id] and has(d.id) then
      local n = thing("h_" .. d.id, hall.root, V(d.pos[1], d.pos[2], d.pos[3])); n.scale = V(d.s, d.s, d.s); n.rotation = V(0, d.ry, 0)
      hdec[d.id] = {n = n, f = d.f}
    end
  end
  show_hdec()
end
function W.set_level(l)
  W.level = l
  if W.floor == 1 then load_room(l) end
end
function W.view(f)
  if W.floor ~= f then W.jump = true end
  W.floor = f
  show_hdec()
  front.visible = f == 1; hall.root.visible = f ~= 1
  if f == 1 then load_room(W.level)
  else
    load_room(D.FLOORS[f].room); fx.steam.emitting = false; fx.magic.emitting = false
    hall.snap = true
    for _, t in ipairs(hall.tables) do t.root.visible = false end
  end
end
local function col(t, m) m = m or 1; return Color(t[1] * m, t[2] * m, t[3] * m) end
function W.set_phase(i)
  W.phase = i; local p = D.PHASES[i]
  env.sky_top_color = col(p.top); env.sky_horizon_color = col(p.hor); env.ground_horizon_color = col(p.hor); env.ground_bottom_color = col(p.top, .8); env.ambient_light_energy = p.amb
  sun.light_color = col(p.sun); sun.light_energy = p.sunE; sun.rotation = V(math.rad(p.rot[1]), math.rad(p.rot[2]), 0)
  lamp.light_energy = p.lamp * 2.4; lamp.visible = p.lamp > 0; fill.light_energy = i == 4 and 1.6 or 1.1
  paint(); retint()
end
function W.gfx(hi) env.glow_enabled = hi; sun.shadow_soft = hi; sun.shadow_virtual = false; env.sharpen = hi and .25 or 0 end

-- ---------- кот ----------
function W.hat(id)
  for _, n in pairs(cat.hats) do n.visible = false end
  if not id or id == "" then return end
  if not cat.hats[id] then cat.hats[id] = ch("hat_" .. id, cat.head); retint() end
  cat.hats[id].visible = true
end
-- наряд котика-бариста: вещи гостей, перенесённые на его голову и шею
local catacc = {}
function W.wear(w)
  for _, n in pairs(catacc) do n.visible = false end
  for slot, a in pairs(w) do
    if a ~= "" then
      local n = catacc[a]
      if not n then
        local k = 1.22
        if slot == "neck" then n = thing("a_" .. a, cat.root, V(0, .8 - .66 * k, .1)) else n = thing("a_" .. a, cat.head, V(0, .405 - .96 * k, .405 - .345 * k)) end
        n.scale = V(k, k, k); catacc[a] = n
      end
      n.visible = true
    end
  end
end

-- украшения: стоят там, где записано в D.DECOR
local decor = {}
function W.decor(has)
  for _, d in ipairs(D.DECOR) do
    local on = has(d.id)
    if on and not decor[d.id] then
      local n = thing("d_" .. d.id, front, V(d.pos[1], d.pos[2], d.pos[3])); n.scale = V(d.s, d.s, d.s); decor[d.id] = n
    end
    if decor[d.id] then decor[d.id].visible = on end
  end
end
local function decor_update(t)
  if decor.disco then decor.disco.rotation = V(0, t * .7, 0) end
  if decor.moonlamp then decor.moonlamp.rotation = V(0, 0, math.sin(t * .8) * .06) end
  if decor.hangplant then decor.hangplant.rotation = V(0, math.sin(t * .35) * .3, math.sin(t * .9) * .025) end
  if decor.kitten then decor.kitten.scale = V(1, 1 + math.sin(t * 1.7) * .025, 1) end
  if decor.mobile then decor.mobile.rotation = V(0, math.sin(t * .4) * .5, math.sin(t * .9) * .04) end
  if decor.balloons then decor.balloons.rotation = V(0, math.sin(t * .5) * .2, math.sin(t * 1.1) * .035) end
  if decor.neon then local k = 1.1 * (1 + math.sin(t * 3) * .04); decor.neon.scale = V(k, k, k) end
end

local mood, moodT = "idle", 0
local gx, wantX = -1.85, -1.85                -- где сидит гость (ближе к коту на телефоне и в итогах)
local act, actT, nextAct = nil, 0, 4          -- маленькие «дела» от скуки
local twitch, twitchT, nextTw = 1, 0, 2
local blinkT, nextBlink = 0, 2
local look = 0
function W.cat(m, t) mood, moodT = m, t or 1.5; act = nil end
function W.pet() W.cat("purr", 2.2); W.burst("hearts", cat.root.position + V(0, 1.75, .35)) end
local function mix(a, b, k) return a + (b - a) * k end
local function cat_update(dt, t)
  if moodT > 0 then moodT = moodT - dt; if moodT <= 0 then mood = "idle" end end
  if mood == "idle" then
    if act then actT = actT + dt; if actT > 2.2 then act = nil; nextAct = 3 + rnd() * 5 end
    else nextAct = nextAct - dt; if nextAct <= 0 then act = ({"wave", "lick", "yawn", "tilt", "lick", "tilt", "hop"})[rnd(7)]; actT = 0 end end
  end
  nextBlink = nextBlink - dt
  if nextBlink <= 0 then blinkT = .13; nextBlink = rnd() < .2 and .28 or 2 + rnd() * 3 end
  blinkT = blinkT - dt
  nextTw = nextTw - dt
  if nextTw <= 0 then twitch = rnd(2); twitchT = .3; nextTw = 1.5 + rnd() * 4 end
  twitchT = twitchT - dt

  local br = math.sin(t * 2.2)
  local hy, hz, rx, ry, rz = .78 + br * .008, .02, 0, math.sin(t * .63) * .07, math.sin(t * .9) * .04
  local a, b = V(-.27, .62 + br * .006, .1), V(.27, .62 + br * .006, .1)
  local ra, rb = V(0, 0, -.12), V(0, 0, .12)
  local eyes, mouth, brows, browsY = "open", "w", false, .59
  local hop, sq, wag = 0, br * .014, 1
  local gaze = (guest.state == "sit" or guest.state == "in") and -1 or 0

  if mood == "mix" then
    local s = math.sin(t * 22)
    a = V(-.2, .7 + s * .07, .3); b = V(.2, .7 - s * .07, .3); ra = V(-1.2 + s * .3, 0, .3); rb = V(-1.2 - s * .3, 0, -.3); rz = math.sin(t * 11) * .09
    eyes = "shut"; mouth = "o"; hop = math.abs(math.sin(t * 11)) * .04; wag = 4
  elseif mood == "happy" then
    hop = math.abs(math.sin(t * 8)) * .09; rz = math.sin(t * 5) * .11; eyes = "shut"; mouth = "o"; wag = 3.5
    a = V(-.33, .76, .12); b = V(.33, .76, .12); ra = V(0, 0, -2.3 - math.sin(t * 12) * .3); rb = V(0, 0, 2.3 + math.sin(t * 12) * .3)
  elseif mood == "purr" then
    eyes = "shut"; rz = math.sin(t * 2.4) * .13 + .06; rx = -.08; wag = 2; hz = .04; sq = math.sin(t * 24) * .006
  elseif mood == "sad" then
    rz = .16; rx = .2; hy = .74; brows = true; browsY = .57; wag = .2; gaze = 0
  elseif mood == "pour" then
    rb = V(-1.5, 0, .5); b = V(.3, .72, .24); rz = -.09; ry = .28; gaze = 1
  else
    if gaze < 0 then ry = ry - .24 end
    local k = math.sin(math.min(1, actT / 2.2) * math.pi)
    if act == "wave" then b = V(.36, .72, .1); rb = V(0, 0, 2.2 + math.sin(t * 14) * .35); mouth = "o"; rz = -.08 * k
    elseif act == "lick" then b = V(mix(.27, .12, k), mix(.62, 1.0, k), mix(.1, .46, k)); rb = V(-2.3 * k, 0, -.5 * k); rx = .14 * k; rz = -.16 * k; eyes = k > .5 and "closed" or "open"
      if k > .6 then hy = hy - math.abs(math.sin(t * 9)) * .03 end
    elseif act == "yawn" then if k > .35 then mouth = "big"; eyes = "closed"; rx = -.22 * k; sq = sq + .03 * k end
    elseif act == "tilt" then rz = .24 * k; brows = k > .4; browsY = .61
    elseif act == "hop" then hop = math.abs(math.sin(actT * 5.6)) * .1 * (actT < 1.2 and 1 or 0); eyes = actT < 1.2 and "shut" or "open"
    end
  end
  if eyes == "open" and blinkT > 0 then eyes = "closed" end
  look = look + (gaze - look) * math.min(1, dt * 8)

  cat.root.position = V(0, .55 + hop, -.82)
  cat.body.scale = V(1 - sq * .5, 1 + sq, 1 - sq * .5)
  cat.tail.rotation = V(0, math.sin(t * 1.7 * wag) * .2, math.sin(t * 2.6 * wag) * .14)
  cat.head.position = V(0, hy, hz); cat.head.rotation = V(rx, ry, rz)
  for i, s in ipairs{-1, 1} do
    local tw = (twitchT > 0 and twitch == i) and math.sin(twitchT * 40) * .16 or 0
    local droop = mood == "sad" and s * -.35 or 0
    cat.ears[i].rotation = V(mood == "sad" and -.3 or 0, 0, -s * .42 + tw + droop)
    cat.eyes[i].visible = eyes == "open"
    cat.eyes[i].position = V(s * .205 + look * .014, .405 - (mood == "pour" and .012 or 0), .405)
  end
  cat.shut.visible = eyes == "shut"; cat.closed.visible = eyes == "closed"
  cat.mouth.visible = mouth == "w"; cat.open.visible = mouth == "o" or mouth == "big"
  if mouth == "big" then cat.open.scale = V(1.35, 1.6, 1); cat.open.position = V(0, -.11, -.16) else cat.open.scale = V(1, 1, 1); cat.open.position = V(0, 0, 0) end
  cat.brows.visible = brows; cat.brows.position = V(0, browsY, .39)
  cat.paws[1].position = a; cat.paws[2].position = b; cat.paws[1].rotation = ra; cat.paws[2].rotation = rb
end

-- ---------- гости ----------
local EYES = {frog = {{-.21, 1.255, .225}, {.21, 1.255, .225}}, alien = {{-.165, .97, .345}, {.165, .97, .345}, {0, 1.16, .33}}, ghost = {{-.145, .96, .372}, {.145, .96, .372}}}
local DEF = {{-.16, .96, .345}, {.16, .96, .345}}
-- одеть гостя: вещи сделаны в его координатах; лицо у всех чуть разное — очки и усы сдвигаем по глазам
local function dress(g, id, wear)
  g.acc = g.acc or {}
  for _, n in pairs(g.acc) do n.visible = false end
  for slot, a in pairs(wear or {}) do
    local n = g.acc[a]
    if not n then n = thing("a_" .. a, g.root); g.acc[a] = n end
    local x, y, z = 0, 0, 0
    if slot == "face" then local e = EYES[id] or DEF; y = e[1][2] - .96; z = e[1][3] - .345 end
    if slot == "head" and id == "octopus" then y = .09 end
    n.position = V(x, y, z); n.visible = true
  end
end
function W.guest(id, wear)
  for _, g in pairs(guest.sets) do g.root.visible = false end
  local g = guest.sets[id]
  if not g then
    g = {root = node("Node3D", "g", guest.root), eyes = {}, shut = {}}
    ch("g_" .. id, g.root)
    for i, p in ipairs(EYES[id] or DEF) do
      g.eyes[i] = ch("e_" .. id, g.root, V(p[1], p[2], p[3])); g.shut[i] = ch("g_shut", g.root, V(p[1], p[2], p[3] + .055))
    end
    guest.sets[id] = g; retint()
  end
  dress(g, id, wear)
  g.root.visible = true; guest.cur = g; guest.id = id
  guest.root.visible = true; guest.t = 0; guest.state = "in"; guest.happy = 0; guest.sad = 0; guest.blink = 0; guest.next = 1.5
end
function W.guest_leave() if guest.state then guest.state = "out"; guest.t = 0 end end
function W.guest_hide() guest.state = nil; guest.root.visible = false end
function W.guest_react(stars)
  if stars >= 2 then guest.happy = 2.4; W.burst("hearts", V(gx, 2.3, 1.05)) else guest.sad = 2.4 end
end
function W.guest_poke() if guest.state == "sit" then guest.happy = .9; W.burst("hearts", V(gx, 2.3, 1.05)) end end
local function guest_update(dt, t)
  local st = guest.state
  if not st then return end
  guest.t = guest.t + dt
  gx = gx + (wantX - gx) * math.min(1, dt * 4)
  local x, y, z, ry = gx, .57, 1.05, .5
  if st == "in" then
    local k = math.min(1, guest.t / .9); local e = 1 - (1 - k) ^ 2
    x = -5.4 + (gx + 5.4) * e; y = .57 * math.min(1, e * 1.5) + math.abs(math.sin(k * math.pi * 3)) * .22; ry = 1.4 - .9 * k
    if k >= 1 then guest.state = "sit" end
  elseif st == "out" then
    local k = math.min(1, guest.t / .8)
    x = gx - 3.8 * k * k; y = .57 + math.abs(math.sin(k * math.pi * 3)) * .2; ry = .5 - 1.9 * math.min(1, k * 3)
    if k >= 1 then W.guest_hide(); return end
  end
  if guest.id == "ghost" then y = y + .06 + math.sin(t * 2.4) * .08 end
  local rz, sy = math.sin(t * 1.6) * .035, 1 + math.sin(t * 2.6) * .016
  local joy = guest.happy > 0
  if joy then guest.happy = guest.happy - dt; y = y + math.abs(math.sin(guest.happy * 7)) * .3; ry = ry + math.sin(guest.happy * 6) * .45; sy = 1 + math.sin(guest.happy * 14) * .05 end
  if guest.sad > 0 then guest.sad = guest.sad - dt; rz = math.sin(guest.sad * 18) * .1; sy = .93 end
  guest.next = guest.next - dt
  if guest.next <= 0 then guest.blink = .13; guest.next = 1.6 + rnd() * 3 end
  guest.blink = guest.blink - dt
  local g = guest.cur
  for i = 1, #g.eyes do
    local closed = joy or guest.blink > 0 or guest.sad > 0
    g.eyes[i].visible = not closed; g.shut[i].visible = closed
    g.shut[i].rotation = V(0, 0, joy and 0 or math.pi)
  end
  guest.root.position = V(x, y, z); guest.root.rotation = V(0, ry, rz); guest.root.scale = V(2 - sy, sy, 2 - sy)
end
-- точки для подсказок и поглаживания (координаты экрана)
function W.screen(what)
  local p = what == "cat" and (cat.root.position + V(0, 1.2, .3)) or what == "paper" and (paper.position + V(0, .06, 0)) or V(gx, 1.6, 1.2)
  return W.cam:unproject_position(p)
end

-- ---------- стакан ----------
local C = {n = 0, cols = {}, mixed = false, ice = false, hot = true, shake = 0, serve = 0, extra = 0}
local function mixcol(l)
  local r, g, b = 0, 0, 0
  for _, c in ipairs(l) do r = r + c[1]; g = g + c[2]; b = b + c[3] end
  local n = math.max(1, #l); return {r / n, g / n, b / n}
end
local function relayer()
  local y = .04
  for i = 1, 3 do
    local l, c = cup.layers[i], C.cols[i]
    l.visible = c ~= nil and not C.mixed
    if c then l.albedo_color = Color(c[1], c[2], c[3]); l.position = V(0, y + .058, 0); local r = .148 + i * .01; l.bottom_radius = r; l.top_radius = r + .008; y = y + .116 end
  end
end
function W.cup_clear()
  C.cols = {}; C.mixed = false; C.magic = false; C.shake = 0; C.serve = 0
  relayer(); cup.liquid.visible = false; cup.foam.visible = false; cup.straw.visible = false; fx.magic.emitting = false
end
function W.cup_add(c)
  C.cols[#C.cols + 1] = c; relayer(); W.burst("splash", cup.root.position + V(0, .15 + #C.cols * .11, 0), Color(c[1], c[2], c[3]))
  local l = cup.layers[#C.cols]; l.scale = V(1, .05, 1); tween(l, "scale", V(1, 1, 1), .3, "back")
end
function W.cup_temp(ice) C.ice = ice end
function W.cup_shake(t) C.shake = t end
function W.cup_done(foam, magic)
  C.mixed = true; C.magic = magic; relayer()
  local c = mixcol(C.cols); cup.liquid.albedo_color = Color(c[1], c[2], c[3]); cup.liquid.visible = true
  if magic then cup.liquid.emission = Color(c[1], c[2], c[3]); cup.liquid.emission_energy = .55 else cup.liquid.emission_energy = 0 end
  cup.foam.visible = foam; cup.foam.albedo_color = Color(.55 + c[1] * .45, .55 + c[2] * .42, .55 + c[3] * .4); cup.straw.visible = true
  fx.magic.emitting = magic; W.burst("party", cup.root.position + V(0, .5, 0))
end
function W.cup_serve() C.serve = .001 end
local function cup_update(dt, t)
  local p = V(.78, COUNTER, .3)
  local rz = 0
  if C.shake > 0 then C.shake = C.shake - dt; p = p + V(math.sin(t * 34) * .035, math.abs(math.sin(t * 17)) * .09, 0); rz = math.sin(t * 29) * .14 end
  if C.serve > 0 then
    C.serve = math.min(1, C.serve + dt / .55); local k = C.serve; local e = k * k * (3 - 2 * k)
    p = V(.78 + (gx + .5 - .78) * e, COUNTER + math.sin(k * math.pi) * .12, .3 + .14 * e)
  end
  cup.root.position = p; cup.root.rotation = V(0, 0, rz)
  local top = C.mixed and .37 or (.04 + #C.cols * .116)
  for i = 1, 3 do local c = cup.ice[i]; c.visible = C.ice and #C.cols > 0; if c.visible then c.position = V(math.cos(i * 2.1 + t * .3) * .085, top + .02 + math.sin(t * 2 + i) * .008, math.sin(i * 2.1 + t * .3) * .085) end end
  fx.steam.emitting = W.floor == 1 and not C.ice and #C.cols > 0; fx.steam.position = p + V(0, top + .12, 0); fx.magic.position = p + V(0, .5, 0)
end

-- ---------- залы: столики, гости за ними и бариста ----------
local SEAT = {{-2.15, .75}, {2.15, .75}, {-2.15, -1.95}, {2.15, -1.95}}
local function seat_pos(i) local p = SEAT[i]; return V(p[1], 0, p[2]), 1 end
local function hall_table(i)
  local t = hall.tables[i]
  if not t then
    t = {root = node("Node3D", "t", hall.root), models = {}, sets = {}}
    hall.tables[i] = t
  end
  return t
end
local function table_model(t, f)
  for k, m in pairs(t.models) do m.visible = k == f end
  if not t.models[f] then t.models[f] = ch(D.FLOORS[f].table, t.root); retint() end
end
local function table_guest(t, who)
  local id = who.base
  if t.cur and t.cur.who == who then return t.cur end
  if t.cur then t.cur.root.visible = false end
  local g = t.sets[id]
  if not g then
    g = {id = id, root = node("Node3D", "g", t.root), eyes = {}, shut = {}, next = 1 + rnd() * 3, blink = 0}
    ch("g_" .. id, g.root)
    for i, p in ipairs(EYES[id] or DEF) do g.eyes[i] = ch("e_" .. id, g.root, V(p[1], p[2], p[3])); g.shut[i] = ch("g_shut", g.root, V(p[1], p[2], p[3] + .055)) end
    t.sets[id] = g; retint()
  end
  dress(g, id, who.wear)
  g.root.visible = true; g.who = who; t.cur = g; return g
end
local function barista(id)
  local b = hall.bar[id]
  if not b then
    b = {root = node("Node3D", "b", hall.root)}; ch("b_" .. id, b.root); hall.bar[id] = b; retint()
  end
  return b
end
function W.hall_update(dt, t, H)
  local f = W.floor
  if f == 1 then return end
  local n = H.tables(f)
  for i = 1, 4 do
    local tb = hall_table(i)
    tb.root.visible = i <= n
    if i <= n then
      local p, sc = seat_pos(i)
      tb.root.position = p; tb.root.scale = V(sc, sc, sc); table_model(tb, f)
      local g = H.floor[f].seats[i].g
      if not g then if tb.cur then tb.cur.root.visible = false; tb.cur = nil end
      else
        local m = table_guest(tb, g)
        local x, y, z, ry, sy = 0, .27, -.56, 0, 1 + math.sin(t * 2.4 + i) * .016
        local rz = math.sin(t * 1.5 + i * 2) * .04
        local walk
        if g.state == "wait" and g.t < .9 then walk = 1 - (1 - g.t / .9) ^ 2 elseif g.state == "out" then walk = 1 - math.min(1, g.t / .8) end
        if walk then x = -(6 + p.x) * (1 - walk); y = .27 * walk + math.abs(math.sin(walk * math.pi * 3)) * .22; ry = (g.state == "out" and -1 or 1) * (1 - walk) * 1.3 end
        if g.state == "happy" then y = y + math.abs(math.sin(g.t * 8)) * .18 * math.max(0, 1 - g.t / 2); ry = math.sin(g.t * 6) * .3 end
        if g.state == "sad" then rz = math.sin(g.t * 18) * .09; sy = .93 end
        if g.base == "ghost" then y = y + .06 + math.sin(t * 2.4 + i) * .08 end
        m.next = m.next - dt; if m.next <= 0 then m.blink = .13; m.next = 1.6 + rnd() * 3 end
        m.blink = m.blink - dt
        local shut = m.blink > 0 or g.state ~= "wait" and g.state ~= "out"
        for k = 1, #m.eyes do m.eyes[k].visible = not shut; m.shut[k].visible = shut; m.shut[k].rotation = V(0, 0, g.state == "happy" and 0 or math.pi) end
        m.root.position = V(x, y, z); m.root.rotation = V(0, ry, rz); m.root.scale = V(.8 * (2 - sy), .8 * sy, .8 * (2 - sy))
      end
    end
  end
  -- бариста: готовит у дальней стойки, потом несёт напиток к столу
  local here = {}
  for _, a in ipairs(H.staff()) do
    if a.f == f then
      here[a.b.id] = true
      local b = barista(a.b.id)
      local home = V(({-.55, .55, -1.4, 1.4, -2.25, 2.25})[a.n] or 0, 0, -2.75)
      local w = H.work[a.b.id]
      local goal, busy = home, false
      if w and w.seat and w.need then
        busy = w.t / w.need < .45
        if not busy then local p = seat_pos(w.seat); goal = V(p.x + (p.x < 0 and 1 or -1) * 1.15, 0, p.z + .15) end
      end
      if not b.pos or hall.snap then b.pos = home end
      local d = goal - b.pos; local len = math.sqrt(d.x * d.x + d.z * d.z)
      local speed = 5.5 / math.max(1, a.b.speed / 4) + 1.4
      local moving = len > .03
      if moving then b.pos = b.pos + d * math.min(1, speed * dt / len) end
      local bob = moving and math.abs(math.sin(t * 9)) * .12 or busy and math.abs(math.sin(t * 16)) * .05 or math.sin(t * 2.2 + a.n) * .012
      b.root.visible = true; b.root.position = b.pos + V(0, bob, 0)
      b.root.rotation = V(0, moving and clamp(d.x * .5, -.9, .9) or math.sin(t * .7 + a.n * 2) * .18, busy and math.sin(t * 14) * .06 or 0)
      local sc = .78; b.root.scale = V(sc, sc, sc)
    end
  end
  for id, b in pairs(hall.bar) do if not here[id] then b.root.visible = false end end
  hall.snap = false
end
function W.seat_screen(i)
  local p, sc = seat_pos(i)
  return W.cam:unproject_position(p + V(0, 1.5 * sc, -.5 * sc))
end

-- ---------- камера ----------
local camP, camA, fov = V(0, 2.75, 5.6), V(0, .75, -.6), 40
function W.camera(dt, t, mode, snap)
  local p, a, f
  if W.floor ~= 1 and mode == "play" then
    local roof = W.floor == 3
    p, a, f = V(0, roof and 3.7 or 4.3, 7.6), V(0, roof and .85 or .55, -.8), 41
  else
    p, a, f = V(0, 2.75, 5.6), V(0, .74, -.6), 41
    if mode == "menu" then p, a = V(-.7 + math.sin(t * .21) * .9, 2.55 + math.sin(t * .34) * .12, 6.0), V(-.35, 1.0, -.8) end
    if mode == "play" then a = V(0, .48, -.6) end    -- стойка повыше: снизу большой поднос
    if mode == "result" then p, a = V(.5, 2.6, 5.5), V(.88, .9, -.6) end
    local sw, sh = screen_size()
    if sw > sh * 1.9 then f = f - 1.6 end      -- на длинных экранах над стеной не должно проглядывать небо
    wantX = mode == "result" and -1.2 or -1.85
  end
  local e = (snap or W.jump) and 1 or 1 - math.exp(-dt * 3.5)
  W.jump = false
  camP = camP + (p - camP) * e; camA = camA + (a - camA) * e; fov = fov + (f - fov) * e
  W.cam.position = camP; W.cam.fov = fov; W.cam:look_at(camA)
end

function W.update(dt, t)
  if W.floor == 1 then cat_update(dt, t); decor_update(t) end
  guest_update(dt, t); cup_update(dt, t)
end
return W
