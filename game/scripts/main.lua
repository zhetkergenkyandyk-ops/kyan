-- Точка входа: загрузка, меню, бой. Сцена одна — локации подгружаются в неё.
local U = require("res://scripts/ui.lua")
local F = require("res://scripts/fx.lua")
local W = require("res://scripts/world.lua")
local S = require("res://scripts/sim.lua")
local M = require("res://scripts/match.lua")
local P = require("res://scripts/player.lua")
local H = require("res://scripts/hud.lua")
local N = require("res://scripts/menu.lua")
local BIRDS = require("res://scripts/birds.lua")
local L = require("res://scripts/life.lua")
local G = require("res://scripts/blood.lua")
local Q = require("res://scripts/perf.lua")
local V, C, K = Vector3, Color, U.col
local sin, cos, max, min = math.sin, math.cos, math.max, math.min
local ok, T = pcall(require, "res://autotest.lua"); if not ok or type(T) ~= "table" then T = nil end   -- только для проверок разработчика

local cfg = {bird = "peregrine", map = "alps", mode = "war", team = 1, diff = 2, v = 2, quality = 2, scale = 1, dyn = true, assist = 1, full = true, vol = .6, music = .4, sens = 1, inv = false, blood = true, stat = {win = 0, games = 0, best = 0}}
local state, map, map_id, cam, ui, arena, load_ui, show, music = "boot", nil, nil, nil, nil, nil, nil, nil, {}
local TIPS = {"Сапсан бьёт тем сильнее, чем выше и дальше начал пике.", "Колибри в «Неуловимости» пролетает даже сквозь выстрелы вышек.", "Восходящие потоки возвращают силы и ускоряют — ищите столбы перьев.", "Вышка сперва бьёт стайных птиц. Не летите вперёд своей стаи.", "Монеты улучшают птицу в любой миг: V — всё понемногу, 1–7 — одно на выбор.", "Упала хоть одна вышка — главное гнездо открыто для удара.", "В воду можно нырнуть: там рыба, она лечит и даёт монеты. Но воздух кончается.", "Тупик и пеликан плавают лучше всех. Колибри под водой беспомощна.", "Удар сверху по нырнувшей птице вдвое слабее: вода гасит его.", "Держите левую кнопку мыши — птица сама догонит цель и ударит.", "Нажмите колесо мыши или R: камера сама будет следить за врагом.", "Боты не видят сквозь скалы и за спиной. Заходите сзади.", "Способности тратят выносливость — не сжигайте её всю на рывок.",
  "Дятел разбирает вышки быстрее всех.", "Удар о скалу на скорости ранит. Тормозите заранее.", "Аргентавис жил шесть миллионов лет назад, а размах его крыльев был около семи метров.", "Семена на клавише F лечат прямо в полёте.", "Филин из невидимости бьёт втрое сильнее.", "Лирохвост повторяет последнюю способность врага. Следите за чужими ходами."}

local function save() save_data("bitva_stay", cfg) end
local function apply()
  G.on = cfg.blood ~= false; F.volume, F.music = cfg.vol, cfg.music; P.sens, P.invert, P.assist = cfg.sens, cfg.inv, cfg.assist or 1
  local low = cfg.dyn and cfg.low or 0; Q.set(max(0, cfg.quality - low), map and map:get_node_or_null("Окружение"))
  if not T then
    ProjectSettings.set_setting("rendering/render_scale", cfg.scale); ProjectSettings.set_setting("rendering/dynamic_resolution", cfg.dyn); ProjectSettings.set_setting("display/window/fullscreen", cfg.full) end
  if map then local e = map:get_node_or_null("Окружение"); if e then e.motion_blur = .12 end end
  if music.a then music.a.volume_db = F.db(cfg.music * (music.kind == "battle" and .55 or .8)); music.b.volume_db = F.db(cfg.vol * .55) end
end
-- под водой: свой туман, приглушённая музыка, гул глубины
local SEA = {alps = {C(.10, .42, .48), .040}, amazon = {C(.22, .30, .10), .085}, coast = {C(.06, .36, .50), .036}, canyon = {C(.14, .40, .32), .055}, taiga = {C(.16, .27, .17), .070}}
local FOG = {"fog_enabled", "fog_light_color", "fog_density", "fog_height_density", "volumetric_fog_enabled", "fog_underwater"}; local dry
local function water_view(on)
  local e = map and map:get_node_or_null("Окружение"); if not e or (dry ~= nil) == on then return end
  if on then dry = {}; for _, k in ipairs(FOG) do dry[k] = e[k] end; local q = SEA[map_id] or SEA.alps; e.fog_enabled = true; e.fog_underwater = true; e.fog_light_color = q[1]; e.fog_density = q[2]; e.fog_height_density = 0; e.volumetric_fog_enabled = false
  else for k, v in pairs(dry) do e[k] = v end; dry = nil end
  if not music.u then music.u = F.mk("AudioStreamPlayer", self, {loop = true, stream = "res://audio/amb_under.ogg"}) end; music.u.volume_db = F.db(cfg.vol * .9); if on then music.u:play() else music.u:stop() end
  music.a.volume_db = F.db(cfg.music * .55 * (on and .3 or 1)); music.b.volume_db = F.db(cfg.vol * (on and .06 or .55)); F.deaf = on
end

local function play_music(kind, amb)
  if not music.a then music.a = F.mk("AudioStreamPlayer", self, {loop = true}); music.b = F.mk("AudioStreamPlayer", self, {loop = true}) end
  if music.kind ~= kind then music.kind = kind; music.a:stop(); music.a.stream = "res://audio/music_" .. kind .. ".ogg"; music.a:play() end
  if music.amb ~= amb then music.amb = amb; music.b:stop(); music.b.stream = "res://audio/amb_" .. amb .. ".ogg"; music.b:play() end; apply()
end

---------------------------------------------------------------- экран загрузки
local function loading(id, text)
  if load_ui then load_ui:queue_free() end
  local m = N.map[id]; load_ui = U.full(ui); U.mk("ColorRect", load_ui, {anchor = 9, color = C(.02, .04, .03, 1)}); U.mk("TextureRect", load_ui, {anchor = 9, texture = "res://ui/maps/" .. id .. ".jpg", stretch_mode = 0}); U.mk("TextureRect", load_ui, {anchor = 9, texture = "res://ui/vignette.png", stretch_mode = 0, modulate = C(0, .02, .01, .9)})
  local c = U.box(load_ui, 70, -70, 1100, 210, 6); U.label(c, m.name, 0, 0, 1100, 84, 66); U.label(c, m.sub, 4, 84, 900, 36, 25, K.gold); U.label(c, TIPS[math.random(#TIPS)], 4, 136, 1090, 34, 21, K.text); U.label(load_ui, text or "Птицы слетаются…", -70, -84, 500, 34, 23, K.dim, 2, 8)
end

local function use_map(id)
  if map_id == id and map then return end
  if map then map:queue_free(); map = nil end
  map = load("res://maps/" .. id .. ".tscn"):instantiate(); add_child(map); map_id = id; W.load(id).name = N.map[id].name; L.density = ({.4, .7, 1, 1, 1})[cfg.quality + 1] or 1; L.build(map, id); Q.map(map); apply()
end

---------------------------------------------------------------- меню
local function showcase(id)
  if show then S.root = show.holder; show.holder:queue_free(); show = nil end
  local h = F.mk("Node3D", self, {}); S.root = h; S.pool = {}; local v = S.model(id, 1 / S.SPAN[id] * S.WILD[id] * 1.15, "show", true); show = {holder = h, v = v, id = id, t = 0, span = v.span}; v.m.animation = "glide"; v.anim = "glide"; v.m.animation_speed = 1
  -- мягкая подсветка на птице
  show.l = F.mk("OmniLight3D", h, {light_energy = 9, omni_range = 14, light_color = C(1, .93, .8), shadow_enabled = false}); show.l2 = F.mk("OmniLight3D", h, {light_energy = 6, omni_range = 13, light_color = C(.7, .88, 1), shadow_enabled = false})
end
local function menu_cam(dt)
  local c = N.map[map_id].cam; local t = Time and (show and show.t or 0) or 0; local yaw, pit = c[4] + sin(t * .11) * .05, c[5] + sin(t * .17) * .012; local x, y, z = c[1], max(c[2], W.floor(c[1], c[3]) + 6) + sin(t * .23) * .3, c[3]
  cam.position = V(x, y, z); cam.rotation = V(pit, yaw, 0); cam.fov = 52
  if show then show.t = show.t + dt; local d = 2.1 + show.span * .82; local fx, fy, fz = -sin(yaw) * cos(pit), sin(pit), -cos(yaw) * cos(pit); local rx, rz = cos(yaw), -sin(yaw)
    local off = N.page == "birds" and .10 * d * .6 or 0; local bx, by, bz = x + fx * d + rx * off, y + fy * d + sin(show.t * 1.1) * .07 + .05 * d, z + fz * d + rz * off; show.v.root.position = V(bx, by, bz)
    show.v.root.rotation = V(.06 + sin(show.t * .8) * .04, yaw + math.pi - .62 + sin(show.t * .35) * .30, sin(show.t * .6) * .10); show.v.root.visible = N.page == "home" or N.page == "birds" or N.page == nil
    show.l.position = V(bx - fx * 2.6 - rx * 2.4, by + 2.2, bz - fz * 2.6 - rz * 2.4); show.l2.position = V(bx + fx * 1.6 + rx * 2.6, by + .8, bz + fz * 1.6 + rz * 2.6)
    if show.t % 7 < dt and show.t > 1 then show.v.m.animation = (show.t // 7) % 2 == 0 and "glide" or "fly" end end
end

local to_menu
local function start_match()
  if state == "load" then return end; state = "load"; local id = cfg.map
  go(function()
    N.free(); loading(id, "Птицы слетаются…"); wait(.12); if show then show.holder:queue_free(); show = nil end
    use_map(id); wait(.05); arena = F.mk("Node3D", self, {name = "Бой"}); F.reset(); F.init(arena, cam); G.init(arena); S.on = {}
    M.start(arena, {map = id, mode = cfg.mode, bird = cfg.bird, team = (M.mode_by[cfg.mode] or M.MODES[1]).teams == 2 and cfg.team or math.random(M.mode_by[cfg.mode].teams), diff = cfg.diff, name = "Вы", auto = T and T.auto, lineup = T and T.lineup}); wait(.05)
    for _, b in ipairs({{"sparrow", "c"}, {"starling", "c"}, {"jay", "j"}, {"argentavis", "b"}}) do S.unmodel(S.model(b[1], 1, b[2])) end; local warm = {}; for i = 1, 12 do warm[i] = S.model(i % 4 == 0 and "starling" or "sparrow", 1, "c") end; for _, v in ipairs(warm) do S.unmodel(v) end
    P.init(arena, cam); local me = S.player or S.heroes[3]; S.player = me; me.player = true; P.sx = nil; P.pos = nil; P.face(S.bases[me.team].f); P.under = false; H.build(ui, me); H.root.visible = false; H.leave = to_menu; S.on.finish = function(t)
      cfg.stat.games = cfg.stat.games + 1; if t == me.team then cfg.stat.win = cfg.stat.win + 1 end; cfg.stat.best = max(cfg.stat.best or 0, me.kills); save(); state = "end"; H.finish(t, to_menu) end
    play_music("battle", id); wait(.1); S.draw(.01); P.camera(me, .02); L.step(.02, cam, true); load_ui:queue_free(); load_ui = nil; H.root.visible = true; state = "match"; Q.reset(); Input.set_mouse_mode(Input.MOUSE_MODE_CAPTURED); H.announce(M.mode.name, N.map[id].name .. ". Монеты улучшают птицу: клавиша V", K.gold); if T and T.ready then T.ready(self, S, M, P, H, F) end
  end)
end

local function build_menu()
  F.sound_init(self); N.page = nil; showcase(cfg.bird)
  N.build(ui, cfg, {play = start_match, bird = showcase, page = function() end, save = save, apply = apply, quit = function() save(); get_tree():quit() end, map = function(id) if state == "load" then return end; state = "load"; go(function() loading(id, "Ветер меняется…"); wait(.12); use_map(id); play_music("menu", id); wait(.05); load_ui:queue_free(); load_ui = nil; state = "menu" end) end})
  Input.set_mouse_mode(Input.MOUSE_MODE_VISIBLE); play_music("menu", map_id); state = "menu"
end
to_menu = function() if state == "load" then return end; state = "load"; go(function() loading(map_id, "Возвращаемся в гнездо…"); water_view(false); wait(.12); H.free(); F.reset(); G.reset(); if arena then arena:queue_free(); arena = nil end; S.units, S.heroes, S.projs, S.zones = {}, {}, {}, {}; wait(.05); build_menu(); load_ui:queue_free(); load_ui = nil end) end

function _ready()
  math.randomseed(os and os.time and os.time() or 7); local s = load_data("bitva_stay", nil); if s and not T then if s.v ~= 2 then s.quality, s.scale, s.dyn, s.v = nil, nil, nil, nil end; for k, v in pairs(s) do cfg[k] = v end end;      -- старые настройки графики были слишком тяжёлыми: берём новые
  if T and T.cfg then for k, v in pairs(T.cfg) do cfg[k] = v end end
  cam = F.mk("Camera3D", self, {current = true, fov = 60, near = .12, far = 5000}); ui = U.full(self); if T and T.begin then T.begin(cam) end; F.sound_init(self); loading(cfg.map, "Просыпается лес…"); state = "load"
  go(function() wait(.12); if T and T.direct then state = "boot"; start_match(); return end; use_map(cfg.map); wait(.05); build_menu(); if load_ui then load_ui:queue_free(); load_ui = nil end; if T and T.menu then T.menu(self, N, start_match) end end)
end

function _process(dt)
  if dt > .1 then dt = .1 end; Q.step(cam)
  if state == "menu" or (state == "load" and show) then menu_cam(dt); L.step(dt, cam) end
  if state ~= "match" and state ~= "end" then return end
  local me = H.me
  if state == "match" then
    if Input.is_action_just_pressed("menu") then H.toggle(H.open and H.open or "menu") end
    if Input.is_action_just_pressed("shop") and (H.open == nil or H.open == "shop") then H.toggle("shop") end
    if T and T.step then T.step(dt) elseif not (me.bot) then P.control(me, dt, H.open) end
  end
  if state == "match" and cfg.dyn and not T then Q.watch(Time.get_ticks_msec(), function() cfg.low = (cfg.low or 0) + 1; save(); apply() end) end
  local n = dt > .034 and 2 or 1; for _ = 1, n do M.step(dt / n) end                 -- при низкой частоте кадров бой считается мельче
  if state == "match" or state == "end" then S.draw(dt); F.update(dt); P.camera(me, dt); water_view(P.under or false); G.update(dt, S); L.step(dt, cam, true); if state == "match" then H.update(dt) end end
end
