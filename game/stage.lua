-- Постановка: уровни, небо, реплики, задания, выборы. Главы (story*.lua) пишутся через эти функции.
local G = require("core"); local L = require("lua_level"); local A = require("ai"); local P = require("player"); local D = require("drones"); local H = require("hud")
local S = {}
G.S = S
local V, C = Vector3, Color
local W = G.W
local cur, curKey = nil, nil
local voice = require("voice/index")
S.choices = {}
S.W = function(t) W(G.auto and math.min(t, .06) or t) end
-- ---------- небо ----------
local SKY = {
  day = {sun = {-31, 40}, e = 2.6, col = {1, .93, .80}, exp = 1.12, cl = .46, fog = .0026, fc = {.52, .57, .63}, turb = 4.5, amb = .72, ac = {.74, .84, 1}},
  dull = {sun = {-34, 60}, e = 1.9, col = {1, .97, .92}, exp = 1.75, cl = .76, fog = .0055, fc = {.47, .50, .53}, turb = 8, amb = 1.25, ac = {.92, .95, 1}},
  hall = {sun = {-42, 58}, e = 2.6, col = {1, .97, .90}, exp = 1.6, cl = .70, fog = .0016, fc = {.36, .38, .40}, turb = 8, amb = .75, ac = {.88, .93, 1}, vol = .0015, con = 1.08},
  dawn = {sun = {-11, 72}, e = 3.1, col = {1, .72, .46}, vol = .0035, exp = 1.75, cl = .42, fog = .0052, fc = {.50, .47, .47}, turb = 4, amb = .78, ac = {.72, .80, 1}, con = 1.06},
  dusk = {sun = {-7, -70}, e = 2.7, col = {1, .55, .32}, vol = .0035, exp = 1.5, cl = .45, fog = .0058, fc = {.36, .32, .35}, turb = 5, amb = .66, ac = {.70, .74, 1}, con = 1.06},
  night = {sun = {-38, 30}, e = .42, col = {.55, .68, 1}, exp = 1.5, cl = .35, fog = .008, fc = {.022, .029, .046}, amb = .26, bg = {.014, .020, .036}, dark = true, con = 1},
  snow = {sun = {-16, 48}, e = 1.5, col = {1, .95, .88}, exp = 1.75, cl = .72, fog = .0095, fc = {.66, .70, .76}, turb = 8, amb = .85, ac = {.80, .87, 1}},
  cellar = {sun = {-38, 30}, e = 0, col = {1, 1, 1}, exp = 1.7, cl = 0, fog = 0, fc = {0, 0, 0}, amb = .20, bg = {.02, .024, .03}, con = 1},
  room = {sun = {-24, 25}, e = 1.6, col = {1, .86, .68}, exp = 1.35, cl = .4, fog = .002, fc = {.6, .6, .62}, turb = 6, amb = .55},
  roomnight = {sun = {-38, 30}, e = .06, col = {.6, .7, 1}, exp = 1.5, cl = .3, fog = 0, fc = {0, 0, 0}, amb = .3, ac = {1, .90, .78}, bg = {.01, .013, .022}, con = 1}}
function S.sky(name)
  local k = SKY[name]; local e, s = G.env, G.sun; G.dark = k.dark; s.visible = k.e > 0; s.rotation_degrees = V(k.sun[1], k.sun[2], 0); s.light_energy = k.e; s.light_color = C(table.unpack(k.col)); s.directional_shadow_max_distance = 95; s.shadow_enabled = true
  if k.bg then e.background_mode = "Свой цвет"; e.background_color = C(table.unpack(k.bg)); e.ambient_light_source = "Цвет"; e.ambient_light_color = k.ac and C(table.unpack(k.ac)) or C(.55, .65, .85); e.ambient_light_energy = k.amb
  else e.background_mode = "Небо"; e.ambient_light_source = "Цвет"; e.ambient_light_color = k.ac and C(table.unpack(k.ac)) or C(.80, .84, .90); e.ambient_light_energy = k.amb end
  e.sky_type = "PhysicalSkyMaterial"; e.turbidity = k.turb or 6; e.clouds_enabled = k.cl > 0 and not k.bg; e.clouds_coverage = k.cl; e.fog_enabled = k.fog > 0; e.fog_density = k.fog; e.fog_light_color = C(table.unpack(k.fc)); e.fog_sun_scatter = .25; e.tonemap_mode = "AgX"; e.tonemap_exposure = k.exp; G.exp = k.exp
  e.reflected_light_energy = k.bg and .6 or .30; e.volumetric_fog_enabled = (G.q or 3) >= 3 and k.vol ~= nil; e.volumetric_fog_density = k.vol or .01; e.volumetric_fog_length = 70; e.adjustment_enabled = true; e.adjustment_contrast = k.con or 1.13; G.con = k.con or 1.13; e.adjustment_saturation = .90; 
end
-- ---------- уровень ----------
function S.level(name, sky, opt)
  opt = opt or {}; local key = name .. (opt.key or "")
  S.clear(); if curKey ~= key then
    if G.alive(cur) then cur:queue_free() end; if S.weatherNode then S.weatherNode = nil end
    cur = Node3D.new(); cur.name = "Lv"; G.root:add_child(cur); G.world = cur; curKey = key; S.lv = L.load(cur, name, opt)
  end
  do local n, d = 0, S.lv; local q = d.pts.start; local function ready() if q and Physics.raycast(V(q[1], (q[2] or 0) + (d.terrain and 60 or 1.2), q[3]), V(q[1], (q[2] or 0) - 60, q[3])) then return true end end; while n < 400 and not (ready() and n > 2) do n = n + 1; W(0) end; if n >= 400 then print("ОШИБКА: уровень без пола " .. name) end end
  if G.alive(S.dyn) then S.dyn:queue_free() end; S.dyn = Node3D.new(); G.lvroot = cur; cur:add_child(S.dyn); G.world = S.dyn; G.initFx(S.dyn); S.sky(sky or "day"); G.snowy = opt.key == "snow"; G.bitKinds = S.lv.terrain and (name == "zavod" and {"concbit", "brickbit", "stone"} or name == "selo" and {"clod", "clod", "brickbit"} or {"clod", "clod", "stone"}) or {"concbit", "brickbit"}; G.floor = opt.floor or (S.lv.terrain and "mud" or "conc"); if opt.weather then S.weather(opt.weather) end
  G.time0 = G.time; if S.ambN then S.ambN:queue_free(); S.ambN = nil end; if opt.amb then S.amb(opt.amb) end; W(0)
end
function S.unload() S.clear(); G.trace = {}; G.decals = {}; if G.alive(cur) then cur:queue_free() end; cur, curKey = nil, nil; S.dyn = nil end
function S.clear() if S.onClear then S.onClear(); S.onClear = nil end; G.targets = {}; H.meter(nil); if G.fpv then G.fpv.stop() end; D.clear(); for _, c in pairs(G.chars) do c:free() end; G.chars = {}; if G.pl then G.pl:free() end; G.hud.reset(); G.sup, G.shake, G.hurt = 0, 0, 0; G.onKill = nil; G.onSurrender = nil; G.hold = false; S.tick = nil; Engine.time_scale = 1; G.env.night_vision = 0; G.nv = false; S.canNv = false; S.weatherNode = nil end
function S.weather(k)
  local o = k == "snow" and {amount = 2600, lifetime = 6, draw_mode = "Спрайты: дым и пыль", emission_shape = "Коробка", emission_box = V(22, 8, 22), direction = V(.3, -1, .1), spread = .3, initial_velocity_min = .8, initial_velocity_max = 1.6, gravity = V(.25, -.1, 0), turbulence = .8, turbulence_size = 2, scale_start = .035, scale_end = .03, color_start = C(.95, .97, 1, .85), color_end = C(.95, .97, 1, .7), emission_energy = 0, softness = 0}
    or {amount = 3200, lifetime = .8, draw_mode = "Спрайты: дым и пыль", emission_shape = "Коробка", emission_box = V(16, 6, 16), direction = V(.12, -1, .05), spread = .02, initial_velocity_min = 14, initial_velocity_max = 18, gravity = V(0, -3, 0), scale_start = .02, scale_end = .02, stretch = .05, color_start = C(.7, .75, .8, .35), color_end = C(.7, .75, .8, .3), emission_energy = 0, softness = 0}
  S.weatherNode = G.part(V(0, 0, 0), o); S.dyn:add_child(S.weatherNode)
end
function S.amb(list) S.ambN = Node3D.new(); G.root:add_child(S.ambN); for _, a in ipairs(list) do G.loop(S.ambN, a[1], a[2] or .5) end end
function S.music(n, v) if S.mus and S.musName == n then return end; local old = S.mus; if old then tween(old, "volume_db", -60, 3, function() if G.alive(old) then old:queue_free() end end) end; S.mus = nil; S.musName = n; if n then local a = G.loop(G.root, n, .0002); S.mus = a; tween(a, "volume_db", G.db((v or .5) * (G.musVol or 1)), 3) end end
function S.pt(n) local p = S.lv.pts[n]; return V(p[1], p[2], p[3]), p[4] end
function S.path(n, a, b) local p = S.lv.paths[n]; a = a or 1; b = b or #p; local t = {}; for i = a, b, a <= b and 1 or -1 do t[#t + 1] = p[i] end return t end
function S.player(o) local p = type(o.at) == "string" and S.pt(o.at) or o.at; local y = o.y or (o.inside and p.y) or G.gy(p.x, p.z); o.pos = V(p.x, y + .05, p.z); local pl = P.new(S.dyn, o); return pl end
function S.man(o) if o.at then local p = type(o.at) == "string" and S.pt(o.at) or o.at; if type(p) == "table" then p = V(p[1], 0, p[2]) end; o.pos = p end; return A.new(o) end
function S.foe(x, z, o) o = o or {}; o.side = o.side or "ua"; o.pos = V(x, o.y or 0, z); if o.y then o.inside = true end; return A.new(o) end
S.body = A.body
function S.prop(m, x, y, z, yaw, s, par) return L.mesh(par or S.dyn, "res://models/" .. m .. ".glb", V(x, y, z), V(0, yaw or 0, 0), s) end
-- ---------- речь ----------
local WHO = {["ДЕД"] = 1, ["СТУДЕНТ"] = 1}
function S.dur(t) local v = voice[t]; return v and v[2] or math.max(1.6, utf8.len(t) * .062) end
local function speak(who, t, node)
  local v = voice[t]; if v then local f = "res://voice/" .. v[1] .. ".mp3"; if S.vn == nil or not G.alive(S.vn) then S.vn = AudioStreamPlayer.new(); G.root:add_child(S.vn) end; S.vn.stream = f; S.vn.volume_db = G.db((G.voiceVol or 1) * 1.0); S.vn:play() end
end
function S.say(who, t, o) -- реплика; ждёт конца (Enter — дальше)
  o = o or {}; S.sayN = (S.sayN or 0) + 1; local my = S.sayN; H.sub(who, o.tr or t); H.orig(o.tr and t); if not G.auto then speak(who, t) end; if o.who and not o.who.dead and o.who.mode == "script" and o.anim ~= false then o.who.once = nil; o.who.idle = o.anim or "talk" end
  local d = (G.auto and .02 or S.dur(t)) + (G.auto and 0 or o.pause or .35); local x = 0; S.skip = false
  while x < d and not S.skip and S.sayN == my do W(0); x = x + G.dt end; if S.skip and G.alive(S.vn) then S.vn:stop() end; S.skip = false
  if o.who and o.who.idle == (o.anim or "talk") then o.who.idle = o.after or "listen" end; if S.sayN == my then H.sub(); H.orig() end
end
function S.bark(who, t, o) G.task(function() if o and o.delay then S.W(o.delay) end; S.say(who, t, o) end) end
function S.radio(who, t, o) G.snd("radio_on", .5); S.say(who .. " · рация", t, o); G.snd("radio_off", .4) end
function S.think(t) S.say("ТИМУР · про себя", t) end
-- ---------- задания ----------
function S.reach(x, z, r, obj, mk) -- дойти до точки
  if obj then H.objective(obj) end; local y; H.marker(function() y = y or G.gy(x, z) + 1.5; return V(x, y, z) end, mk); if G.auto then S.W(.05); G.pl:teleport(V(x, G.gy(x, z) + .1, z)); W(.1); H.marker(); return end
  G.until_(function() local p = G.pl:pos(); return (p.x - x) ^ 2 + (p.z - z) ^ 2 < r * r end); H.marker()
end
function S.use(p, text, hold, obj, r) -- подойти и нажать E
  if obj then H.objective(obj) end; if type(p) == "table" then p = V(p[1], G.gy(p[1], p[2]) + .9, p[2]) end; local f = type(p) == "function" and p or function() return p end; H.marker(f); local t = 0; if G.auto then S.W(.05); H.marker(); return end
  while true do
    W(0); local c = G.cam.global_position; local q = f(); local near = c:distance_to(q) < (r or 2.6) and not G.pl.dead
    H.prompt(near and ("[E] " .. text .. (t > 0 and "  " .. math.floor(t / hold * 100) .. "%" or "")) or nil)
    if near and (Input.is_action_pressed("interact") or G.bot) then t = t + G.dt; if t >= (hold or 0) then break end else t = math.max(0, t - G.dt * 2) end
  end
  H.prompt(); H.marker(); G.snd("cloth", .5)
end
function S.alive(list) local n = 0; for _, c in ipairs(list) do if not c.dead and not c.state then n = n + 1 end end return n end
function S.kill(list, obj, left) -- подавить группу
  if obj then H.objective(obj) end; left = left or 0; if G.auto then S.W(.3); for _, c in ipairs(list) do if not c.dead then c.o.nowound = math.random() < .7; c:hit(400, V(0, 0, -1), "body", G.pl) end W(0) end return end
  local t = 0; while S.alive(list) > left do W(.3); t = t + .3; local n = S.alive(list); if n <= 3 and t > 12 then local b, bd; for _, c in ipairs(list) do if not c.dead and not c.state then local d = c:pos():distance_to(G.pl:pos()); if not bd or d < bd then b, bd = c, d end end end; if b then H.marker(function() return b:center() + V(0, 1, 0) end) end else H.marker() end end; H.marker()
end
function S.wave(list) local t = {}; for _, e in ipairs(list) do local o = {side = "ua", pos = V(e[1], e.y or 0, e[2]), yaw = e[3], mode = e.mode or "guard", model = e.m, inside = e.y ~= nil, alert = e.alert, acc = e.acc, hp = e.hp, range = e.range, stand = e.stand}; local c = A.new(o); if e.go then c:go(e.go, e.sp or 3.4) end; t[#t + 1] = c end return t end
function S.walkTo(m, pts, sp, wait_) m:go(pts, sp or 1.5); if wait_ then if G.auto then local q = pts[#pts]; m:stop(); m.n.position = V(q[1] or q.x, G.gy(q[1] or q.x, q[2] or q.z) + .05, q[2] or q.z); W(.05) else G.until_(function() return not m.route end, wait_ == true and 60 or wait_) end end end
function S.fade(a, t) H.fade(a, t or 1); S.W((t or 1) + .05) end
function S.card(a, b, t) H.title(a, b, G.auto and .1 or t or 4.5); S.W((t or 4.5) + 1.2) end
function S.text(t, d) H.big(t, 1); local x = 0; S.skip = false; d = G.auto and .05 or d or 7; while x < d and not S.skip do W(0); x = x + G.dt end; S.skip = false; H.big(nil, 0); S.W(1.1) end
function S.choose(q, a, b) -- 1 или 2
  H.sub(q, "[1] " .. a .. "        [2] " .. b); S.pickN = nil; S.choosing = true; if G.auto then S.pickN = tonumber(get_env("PICK") or "1") end; G.until_(function() return S.pickN ~= nil end); S.choosing = false; H.sub(); return S.pickN
end
function S.flag(k, v) if v ~= nil then S.choices[k] = v end return S.choices[k] end
function S.cp() return true end
function S.cam(p, look, fov) -- постановочная камера
  local pl = G.pl; pl.cut = true; pl.frozen = true; pl.pivot.visible = false; G.cam.position = p; G.cam:look_at(look, V(0, 1, 0)); G.cam.fov = fov or 50; H.cine(true)
end
function S.camMove(p, look, t) local a, r = G.cam.position, G.cam.rotation; G.cam.position = p; G.cam:look_at(look, V(0, 1, 0)); local r2 = G.cam.rotation; G.cam.position = a; G.cam.rotation = r; tween(G.cam, "position", p, t, "in_out"); tween(G.cam, "rotation", V(r2.x, r.y + G.angd(r.y, r2.y), 0), t, "in_out") end
function S.camEnd() local pl = G.pl; pl.cut = false; pl.frozen = false; pl.pivot.visible = true; H.cine(false) end
S.G, S.D, S.H, S.A = G, D, H, A
return S
