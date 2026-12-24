-- «НОЛЬ» — главный сценарий: меню, главы, сохранения, настройки.
local G = require("core"); local H = require("hud"); local S = require("stage"); local D = require("drones")
local chapters = {}
do local X = require("story4"); local a, b, c = require("story1"), require("story2"), require("story3")
  chapters = {a[1], X.poligon, a[2], a[3], a[4], X.voda, b[1], b[2], b[3], b[4], X.ohotniki, c[1], c[2], c[3], c[4]}; for i, q in ipairs(chapters) do q.sub = "Глава " .. i end end
local OLD = {1, 3, 4, 5, 7, 8, 9, 10, 12, 13, 14, 15} -- номера глав версии 1.0 → 1.1
local V, C = Vector3, Color
local menu, buttons, state = nil, {}, "menu"
local save = {ch = 1, part = 1, max = 1, ch_flags = "", q = 3, sens = 1, vol = 1, mus = 1, fov = 72, lens = 1, diff = 2, ver = 1, best = 0, bestw = 0}
local DIFF = {{"Щадящая", .5}, {"Обычная", .75}, {"Как там", 1.7}}
local QN = {[0] = "Мин.", "Низкое", "Среднее", "Высокое", "Ультра (RT)", "Кино"}
local function store() local f = {}; for k, v in pairs(S.choices) do f[#f + 1] = k .. "=" .. tostring(v) end; save.ch_flags = table.concat(f, ";"); local t = {}; for k, v in pairs(save) do t[#t + 1] = k .. "|" .. tostring(v) end; save_data("nol", table.concat(t, "\n")) end
local function restore() local d = load_data("nol"); if not d then return end; for k, v in d:gmatch("([%w_]+)|([^\n]*)") do if type(save[k]) == "number" then save[k] = tonumber(v) or save[k] elseif save[k] ~= nil then save[k] = v end end; if save.ver < 2 then save.ch = OLD[save.ch] or 1; save.max = OLD[save.max] or 1 end; save.ver = 2; for k, v in save.ch_flags:gmatch("([%w_]+)=([^;]*)") do S.choices[k] = v == "true" and true or v == "false" and false or tonumber(v) or v end end
local function apply() G.vol = save.vol; G.musVol = save.mus; G.sens = save.sens; G.fov = save.fov; G.lens = save.lens * .3; G.diff = DIFF[save.diff][2]; get_node("Env").lens_distortion = G.lens; G.q = save.q; if get_quality() ~= save.q then set_quality(save.q) end end
local function mouse(on) Input.mouse_mode = on and Input.MOUSE_MODE_VISIBLE or Input.MOUSE_MODE_CAPTURED end
-- ---------- запуск глав ----------
local run
local function start(ci, pi)
  G.inDef = false;  G.killTasks(); H.reset(); state = "game"; if menu then menu:queue_free(); menu = nil end; mouse(false); G.paused = false
  save.ch, save.part = ci, pi; save.max = math.max(save.max, ci); if not (G.auto or G.bot) then store() end; S.sayN = (S.sayN or 0) + 1
  local c = chapters[ci]; H.day = c.day; H.base = c.time or 0; H.time = 0
  G.task(function()
    H.fade(1, 0); G.W(0)
    if pi == 1 then S.music(nil); S.unload(); H.show(false); S.text(c.intro or "", c.introT or 8); S.card(c.title, c.sub) ; H.show(true) end
    for i = pi, #c.parts do
      save.ch, save.part = ci, i; if not (G.auto or G.bot) then store() end; if G.auto then print("ЧАСТЬ " .. ci .. "." .. i .. " " .. c.title) end
      H.fade(1, 0); G.onDeath = function(who, z) if G.bot then local a = 0; for _, c in pairs(G.chars) do if c.side ~= G.pl.side and not c.dead and not c.state then a = a + 1 end end; print(string.format('БОТ ПОГИБ %d.%d на %.0f с, врагов живых %d, причина %s', ci, i, G.time, a, tostring(z))) end; G.killTasks(); local pl = G.pl; pl.rollTo = 1.25; pl.eyeOverride = .28; pl.armed = false; pl.pivot.visible = false; G.shake = 1.5; S.sayN = S.sayN + 1; H.reset(); H.show(false); G.snd("bodyfall", .9); S.music(nil); G.task(function() Engine.time_scale = .45; H.fade(.0, 0); G.W(.5); H.fade(1, 1.4); G.W(1.6); Engine.time_scale = 1; local q = G.pick(require("quotes")); H.big(q, 1); G.W(3.6); H.big(nil, 0); G.W(.9); start(ci, i) end) end
      local t0 = G.time; G.ci, G.pi = ci, i; c.parts[i](S); if G.bot then print(string.format('БОТ ПРОШЁЛ %d.%d за %.0f с, застревал %d, hp %.0f, патронов %d', ci, i, G.time - t0, G.stuckN or 0, G.pl and G.pl.hp or 0, G.pl and G.pl.ammo + G.pl.mag or 0)); G.stuckN = 0; if get_env('ONE') then get_tree():quit() end end
      if G.shotPart then break end
    end
    G.onDeath = nil; H.show(false); S.fade(1, 1.5); S.music(nil)
    if G.auto then print("ГЛАВА ПРОЙДЕНА " .. ci); if get_env("AUTO") ~= "all" or ci == #chapters then get_tree():quit() else start(ci + 1, 1) end return end
    if ci < #chapters then start(ci + 1, 1) else save.done = 1; store(); run("menu") end
  end)
end
-- режим «Оборона»
local results
local function defense()
  G.killTasks(); H.reset(); state = "game"; if menu then menu:queue_free(); menu = nil end; mouse(false); G.paused = false; S.sayN = (S.sayN or 0) + 1; G.inDef = true; H.base = 5 * 3600; H.time = 0
  G.task(function() H.fade(1, 0); G.W(0); S.music(nil); H.show(true); require("story4").defense(S, save, function(r) G.onDeath = nil; if G.bot or G.auto then get_tree():quit(); return end; store(); G.killTasks(); G.task(function() local pl = G.pl; pl.rollTo = 1.25; pl.eyeOverride = .28; pl.armed = false; pl.pivot.visible = false; H.show(false); S.music("m_sad", .5); H.fade(1, 2); G.W(2.4); results(r) end) end) end)
end
-- ---------- меню ----------
local function btn(t, y, f, o) o = o or {}; local b = Button.new(); b.text = t; b.anchor = o.a or H.AN.l; b.position = Vector2(o.x or 110, y); b.size = Vector2(o.w or 380, o.h or 44); b.font_size = o.fs or 23; b.horizontal_alignment = "Слева"; b.color_normal = C(0, 0, 0, o.bg or .0); b.color_hover = C(.75, .12, .06, .75); b.color_pressed = C(.5, .08, .04, .9); b.border_width = 0; b.border_color = C(0, 0, 0, 0); b.border_hover = C(0, 0, 0, 0); b.font_color = o.col or C(.92, .92, .9, 1); b.corner_radius = 2; menu:add_child(b); b:connect("mouse_entered", function() G.snd("click", .25) end); b:connect("pressed", function() G.snd("beep", .3); f(b) end); return b end
local function screen() if menu then menu:queue_free() end; menu = Control.new(); menu.anchor = H.AN.full; get_node("UI"):add_child(menu); mouse(true) end
local mainMenu, settings, chapterMenu, pause
results = function(r) state = "over"; H.reset(); H.show(false); screen(); local g = ColorRect.new(); g.anchor = H.AN.full; g.color = C(0, 0, 0, .8); menu:add_child(g); H.label{p = menu, a = "l", x = 112, y = -195, fs = 40, w = 900, h = 52, text = "ОБОРОНА ОКОНЧЕНА"}; H.label{p = menu, a = "l", x = 114, y = -50, fs = 24, w = 900, h = 190, text = "Волна: " .. r.wave .. "\nПротивник: " .. r.kills .. "\nСбито дронов: " .. r.drones .. "\nРекорд: " .. (save.best or 0) .. (r.best and "  — новый" or "") .. "\n\nНикто из них не вернётся домой. Вы тоже."}; btn("Ещё раз", 110, defense); btn("В главное меню", 160, function() run("menu") end) end
local function back() if state == "menu" then mainMenu() else pause() end end
function mainMenu()
  screen(); local g = TextureRect.new(); g.texture = "res://ui/shade.png"; g.anchor = H.AN.l; g.size = Vector2(1180, 3000); g.position = Vector2(-20, 0); g.stretch_mode = "Растянуть"; menu:add_child(g)
  local l = TextureRect.new(); l.texture = "res://ui/logo.png"; l.anchor = H.AN.l; l.position = Vector2(100, -215); l.size = Vector2(460, 230); l.stretch_mode = "Сохранять пропорции"; menu:add_child(l)
  local y = -85; local function add(t, f, c) btn(t, y, f, {col = c}); y = y + 50 end
  if save.ch > 1 or save.part > 1 then add("Продолжить: " .. chapters[save.ch].title, function() start(save.ch, save.part) end, C(1, .82, .5, 1)) end
  add("Новая история", function() S.choices = {}; start(1, 1) end); add("Оборона" .. ((save.best or 0) > 0 and ("   рекорд " .. save.best) or ""), defense); add("Главы", function() chapterMenu() end); add("Настройки", function() settings() end); add("Управление", function() S.controls() end); add("Авторы и лицензии", function() S.credits() end); add("Выход", function() get_tree():quit() end)
  H.label{p = menu, a = "bl", x = 112, y = -34, w = 900, fs = 14, col = C(.8, .8, .78, .6), text = "Вымысел. Имена, подразделения и населённые пункты выдуманы. В игре есть сцены ранений и смерти. 18+"}
end
function chapterMenu() screen(); local g = ColorRect.new(); g.anchor = H.AN.full; g.color = C(0, 0, 0, .7); menu:add_child(g); H.label{p = menu, a = "tl", x = 110, y = 60, fs = 34, w = 700, h = 44, text = "ГЛАВЫ"}; for i, c in ipairs(chapters) do local open = i <= save.max or get_env("ALL") ~= nil; btn((open and "" or "×  ") .. c.title .. " — " .. (open and c.sub or "не открыта"), 118 + ((i - 1) % 8) * 50, function() if open then start(i, 1) end end, {a = H.AN.tl, x = i > 8 and 640 or 110, w = 500, fs = 21, col = open and C(.92, .92, .9, 1) or C(.5, .5, .5, .8)}) end; btn("Назад", -60, back, {a = H.AN.bl}) end
function settings()
  screen(); local g = ColorRect.new(); g.anchor = H.AN.full; g.color = C(0, 0, 0, .72); menu:add_child(g); H.label{p = menu, a = "tl", x = 110, y = 60, fs = 34, w = 700, h = 44, text = "НАСТРОЙКИ"}; local y = 140
  local function row(n, val, f) btn(n .. ":   " .. val(), y, function(b) f(); apply(); store(); b.text = n .. ":   " .. val() end, {a = H.AN.tl, w = 760, fs = 22}); y = y + 50 end
  local function cyc(k, t) return function() local i = 1; for j, v in ipairs(t) do if math.abs(v - save[k]) < .01 then i = j end end; save[k] = t[i % #t + 1] end end
  row("Качество графики", function() return QN[save.q] end, cyc("q", {1, 2, 3, 4, 5})); row("Сложность", function() return DIFF[save.diff][1] end, cyc("diff", {1, 2, 3})); row("Чувствительность мыши", function() return string.format("%.1f", save.sens) end, cyc("sens", {.4, .6, .8, 1, 1.3, 1.6, 2, 2.6})); row("Угол обзора", function() return tostring(math.floor(save.fov)) end, cyc("fov", {64, 72, 80, 88})); row("Искажение объектива", function() return save.lens > 0 and math.floor(save.lens * 100) .. "%" or "выкл." end, cyc("lens", {0, .5, 1, 1.6})); row("Громкость", function() return math.floor(save.vol * 100) .. "%" end, cyc("vol", {.25, .5, .75, 1})); row("Музыка", function() return math.floor(save.mus * 100) .. "%" end, cyc("mus", {0, .5, 1}))
  btn("Назад", -60, back, {a = H.AN.bl})
end
local function page(t, body) screen(); local g = ColorRect.new(); g.anchor = H.AN.full; g.color = C(0, 0, 0, .78); menu:add_child(g); H.label{p = menu, a = "tl", x = 110, y = 60, fs = 34, w = 700, h = 44, text = t}; H.label{p = menu, a = "tl", x = 112, y = 130, fs = 20, w = 1300, h = 640, wrap = true, text = body}; btn("Назад", -60, back, {a = H.AN.bl}) end
function S.controls() page("УПРАВЛЕНИЕ", "WASD — ходьба        Shift — бег        Ctrl или C — присесть        Z — лечь        Пробел — встать, прыжок, залезть\nQ / X — выглянуть влево / вправо\nЛКМ — огонь        ПКМ — прицел        R — перезарядка        G — граната\nКолесо, 1 / 2 / 3 — смена оружия        H — наложить жгут (останавливает кровь)\nE — действие        T — фонарь        N — ночной прибор (когда выдан)\nEnter — пропустить реплику        1 / 2 — выбор        Esc — пауза\n\nFPV: мышь — направление, W — газ, Shift — быстрее, S — тише, Пробел / Ctrl — выше / ниже. Чем дальше и ниже, тем хуже сигнал.\nРазведчик: WASD — полёт, ПКМ или колесо — зум, ЛКМ — отметить цель, G — сброс.\n\nКровотечение не проходит само. Дрон слышно раньше, чем видно: ищите накат, дом, посадку — или сбивайте.\nРаненые и сдавшиеся не опасны.") end
function S.credits() page("АВТОРЫ И ЛИЦЕНЗИИ", "Движок: Quanta Engine (с доработками, см. engine/).\nЛюди и часть анимаций: Microsoft Rocketbox (MIT). Форма, кровь, снаряжение и позы переделаны для игры.\nПредметы, растения, материалы: Poly Haven (CC0).\nЧасть звуков: Red Eclipse (CC BY-SA 3.0), обработаны; остальное синтезировано.\nГолоса: синтез речи Piper — dmitri, denis, ruslan, irina, ukrainian_tts.\nАвтомат, дроны, техника, уровни, музыка, сценарий: сделаны для «НОЛЬ».\n\nЭто вымысел о людях, которых война перемолола по обе стороны. Игра никого не призывает воевать.") end
function pause() if state ~= "game" then return end; screen(); G.paused = true; local g = ColorRect.new(); g.anchor = H.AN.full; g.color = C(0, 0, 0, .6); menu:add_child(g); H.label{p = menu, a = "l", x = 112, y = -170, fs = 34, w = 700, h = 44, text = "ПАУЗА"}; btn("Продолжить", -100, function() menu:queue_free(); menu = nil; G.paused = false; mouse(false); Engine.time_scale = 1 end); btn("С начала", -50, function() if G.inDef then defense() else start(save.ch, save.part) end end); btn("Настройки", 0, settings); btn("Управление", 50, S.controls); btn("В главное меню", 100, function() run("menu") end) end
function run(w)
  G.inDef = false; G.killTasks(); G.onDeath = nil; state = "menu"; G.paused = false; H.reset(); H.show(false); S.sayN = (S.sayN or 0) + 1
  G.task(function()
    H.fade(1, 0); S.music("m_theme", .55); G.W(0); S.level("posadka", "dawn", {amb = {{"wind", .35}, {"front", .5}}})
    local pl = S.player{at = V(3, 0, 60), armed = false}; pl.ghost = true; pl.cut = true; pl.frozen = true; pl.pivot.visible = false; G.hold = true; H.show(false)
    local q = S.lv.paths.our[5]; local x, z = q[1], q[2]; local y = G.gy(x, z)
    S.man{side = "ru", model = "ru_c", at = V(x + .4, 0, z - 1.4), yaw = 2.4, mode = "script", clip = "sit_think"}; S.man{side = "ru", model = "ru_a", at = V(x - .1, 0, z + 1.6), yaw = -.3, mode = "script", clip = "sit_nerv"}; S.man{side = "ru", model = "ru_b", at = V(x + 1.4, 0, z - 4.6), yaw = -.4, mode = "script", clip = "look"}
    G.smoke(V(-30, G.gy(-30, 40), 40), 1.6); G.smoke(V(34, G.gy(34, -10), -10), 2.2); G.cam.fov = 48; G.cam.position = V(x + 1.8, y + 2.7, z + 5.6); G.cam:look_at(V(x - .1, y + 1., z - 5), V(0, 1, 0)); local r = G.cam.rotation
    mainMenu(); H.fade(0, 2.5); local t = 0; while true do G.W(0); t = t + G.dt; G.cam.rotation = V(r.x + math.sin(t * .23) * .012, r.y + math.sin(t * .17) * .03, math.sin(t * .11) * .008) end
  end)
end
-- ---------- отладка: STOP="текст" — остановиться на реплике или задании, POSE=x,z,yaw,pitch, SEC — секунд до снимка ----------
local stopAt = get_env("STOP"); if stopAt then
  local function hit(t) if G.auto and t and t:find(stopAt, 1, true) then G.auto = false; print("СТОП " .. t); H.title("", "", 0); H.fade(0, 0); G.task(function()
    local q = get_env("POSE"); if q and q ~= "" then G.W(.05); local n = {}; for v in q:gmatch("[^,]+") do n[#n + 1] = tonumber(v) end; if G.pl then G.pl:teleport(V(n[1], G.gy(n[1], n[2], n[5]) + .05, n[2]), n[3]); G.pl.pitch = n[4] or 0; G.pl.look = nil end end
    local act = get_env("ACT"); if act then G.W(.4); if act == "pause" then pause() elseif act == "jump" then print("ПРЫЖОК из", G.pl:pos()); G.pl.can.move = true; G.pl.jump = true; G.task(function() G.W(1.4); print("ПРЫЖОК стал", G.pl:pos(), G.pl.n:is_on_floor()) end) elseif act == "hurt" then G.pl:hit(tonumber(get_env("HURT") or "45"), G.pl:pos() + V(3, 0, 3), "body") end end
    local gn = get_env("GUN"); if gn and G.pl then G.pl:give(gn, 90, true); G.W(.8) end; if get_env("ADS") then G.testAds = true end; if get_env("GOD") then G.pl.god = true end; if get_env("NV") then S.canNv = true; G.nv = true; G.env.night_vision = 1; G.env.tonemap_exposure = (G.exp or 1) * 3.2 end; if get_env("FIRE") then G.task(function() while true do if G.pl.cd <= 0 then G.pl:fire() end; G.W(0) end end) end; if get_env("BOOM") then G.W(tonumber(get_env("SEC") or "3") - .45); local d = G.pl:aimDir(); local p = G.pl:pos() + V(d.x, 0, d.z) * 13; G.boom(V(p.x, G.gy(p.x, p.z), p.z), 1.1, {nodmg = true}) end
    -- SHOTS="файл:x,z,yaw,pitch;…" — несколько снимков за один запуск
    local sh = get_env("SHOTS"); if sh then G.shotT = nil; G.W(tonumber(get_env("SEC") or "1.5")); for nm, q in sh:gmatch("([^:;]+):([^;]*)") do local n = {}; for v in q:gmatch("[^,]+") do n[#n + 1] = tonumber(v) end
      if n[2] then if G.pl.cut and get_env("FREE") then S.camEnd(); H.cine(false) end; G.pl:teleport(V(n[1], G.gy(n[1], n[2], n[5]) + .05, n[2]), n[3] or 0); G.pl.pitch = n[4] or 0; G.pl.look = nil; G.W(.9) end
      if nm:find("^boom") then local d = G.pl:aimDir(); local p = G.pl:pos() + V(d.x, 0, d.z) * 13; G.boom(V(p.x, G.gy(p.x, p.z), p.z), 1.1, {nodmg = true}); G.W(tonumber(nm:match("%d+") or "4") / 10) end
      take_shot(get_env("SHOTDIR") .. "/" .. nm .. ".png"); G.W(0); G.W(0) end; get_tree():quit() end
  end); G.shotT = not get_env("SHOTS") and tonumber(get_env("SEC") or "3") or nil end end
  local a, b = H.objective, H.sub; H.objective = function(t) a(t); hit(t) end; H.sub = function(w, t) b(w, t); hit(t) end
end
G.tile = require("lua_level").tile
if get_env("BOT") then G.bot = {}; math.randomseed(tonumber(get_env("SEED") or "1")) end
function G.botPath(p, m) -- A* по сетке 0,4 м, лучи на высоте колена и груди
  local C, ex = .4, G.bodies(); local function key(i, j) return i * 4096 + j end; local open = {{i = 0, j = 0, y = p.y, g = 0, f = 0}}; local seen = {[key(0, 0)] = 0}; local n = 0
  while #open > 0 and n < 6000 do n = n + 1; local bi = 1; for k = 2, #open do if open[k].f < open[bi].f then bi = k end end; local c = open[bi]; open[bi] = open[#open]; open[#open] = nil
    local x, z = p.x + c.i * C, p.z + c.j * C; if math.abs(x - m.x) < .5 and math.abs(z - m.z) < .5 then local r = {}; while c do table.insert(r, 1, V(p.x + c.i * C, c.y, p.z + c.j * C)); c = c.from end; return r end
    if not c.shut then c.shut = true; for di = -1, 1 do for dj = -1, 1 do if di ~= 0 or dj ~= 0 then local i, j = c.i + di, c.j + dj; local g = c.g + math.sqrt(di * di + dj * dj) * C; local k = key(i, j); if not seen[k] or g < seen[k] - .01 then
      local X, Z = p.x + i * C, p.z + j * C; local h = Physics.raycast(V(X, c.y + .7, Z), V(X, c.y - 1.2, Z), ex); if h and h.normal.y > .5 then local y = h.position.y; local ok = true
        for _, o in ipairs{-.24, .24} do local ox, oz = -dj * o, di * o; for _, hh in ipairs{.5, 1.05} do if ok and Physics.raycast(V(x + ox, c.y + hh, z + oz), V(X + ox + di * .2, y + hh, Z + oz + dj * .2), ex) then ok = false end end end
        if ok then seen[k] = g; open[#open + 1] = {i = i, j = j, y = y, g = g, f = g + math.sqrt((X - m.x) ^ 2 + (Z - m.z) ^ 2) * 1.2, from = c} end end end end end end end
  end
end
local function bot(dt) -- проверочный игрок: ходит к меткам, стреляет, останавливает кровь
  local b, pl = G.bot, G.pl; S.skip = true; S.pickN = tonumber(get_env("PICK") or "1"); b.t = (b.t or 0) + dt; b.fire = false; b.mv = nil; b.run = false; if not pl or pl.dead then return end
  if G.fpv then local f = G.fpv; if f.drops and f.drops > 0 and f.t > 2 then local e; for _, c in pairs(G.chars) do if c.side ~= pl.side and not c.dead and not c.state then e = c end end; if e and f.cd <= 0 then local q = e:pos(); f.p = V(q.x, q.y + 14, q.z); f.v = V(0, 0, 0); f.forceDrop = true end end return end
  if pl.cut then return end; if pl.bleed > 0 and pl.busy <= 0 and pl.tq > 0 then pl:heal() end
  local eye = G.cam.global_position; local best, bd, near, nd
  if pl.armed and pl.can.fire and not G.hold then for _, c in pairs(G.chars) do if c.side ~= pl.side and not c.dead and not c.state and c.mode ~= "script" then local d = c:pos():distance_to(pl:pos()); if not nd or d < nd then near, nd = c, d end; if d < 70 and (not bd or d < bd) and not Physics.raycast(eye, c:center(), G.bodies()) then best, bd = c, d end end end end
  local function look(p) local d = p - eye; local y = math.atan(-d.x, -d.z); local q = math.atan(d.y, math.sqrt(d.x * d.x + d.z * d.z)); pl.yaw = pl.yaw + G.angd(pl.yaw, y) * math.min(1, dt * 7); pl.pitch = pl.pitch + (q - pl.pitch) * math.min(1, dt * 7); return math.abs(G.angd(pl.yaw, y)) < .03 end
  if best then b.lock = (b.lock or 0) + dt; local on = look(best:center()); b.fire = on and b.lock > .5 and (b.t % .9) < .4; pl.stance = pl.h < 1.3 and 1 or 0; return end; b.lock = 0
  local m = H.mk; if type(m) == "function" then m = m() end; if not m and near then m = near:center() end; if not m or not pl.can.move or pl.frozen then return end
  local p = pl:pos(); local d = V(m.x - p.x, 0, m.z - p.z); local L = d:length(); if L < .5 then return end; look(V(m.x, eye.y - .1, m.z)); if pl.stance == 1 and pl.can.sprint then pl.stance = 0 end
  -- застрял — ищет путь по сетке лучами; телепорт только если пути нет (это уже ошибка уровня или предел поиска)
  if b.path then local q = b.path[b.pi]; if not q or b.goal:distance_to(m) > 2.5 then b.path = nil else local e = V(q.x - p.x, 0, q.z - p.z); if e:length() < .3 then b.pi = b.pi + 1 else d = e; look(V(q.x, eye.y - .1, q.z)) end end end
  b.mv = d / math.max(d:length(), .01); b.run = L > 8 and not b.path; if near and nd < 30 then b.run = false end
  b.sp = (b.sp or 0) + dt; if b.sp > 1.5 then if b.last and b.last:distance_to(p) < .5 then
    b.fail = (b.fail or 0) + 1; local r = b.fail < 4 and G.botPath(p, m); if r then b.path = r; b.pi = 1; b.goal = m else G.stuckN = (G.stuckN or 0) + 1; print(string.format('БОТ ЗАСТРЯЛ %d.%d у %.1f %.1f %.1f, цель %.1f %.1f %.1f', G.ci, G.pi, p.x, p.y, p.z, m.x, m.y, m.z)); b.fail = 0; b.path = nil; if G.stuckN < 12 then local h = Physics.raycast(V(m.x, m.y + .6, m.z), V(m.x, m.y - 4, m.z), G.bodies()); pl:teleport(h and V(m.x, h.position.y + .1, m.z) or m) end end
  else b.fail = 0 end; b.sp = 0; b.last = pl:pos() end
end
-- ---------- цикл ----------
function _ready()
  math.randomseed(tonumber(get_env("SEED") or "") or os.time()); G.root = get_node("World"); G.env = get_node("Env"); G.sun = get_node("Sun"); G.hud = H; H.init(get_node("UI")); G.initAudio(G.root)
  local e = G.env; e.vignette = .55; e.film_grain = .22; e.chromatic_aberration = .3; e.glow_intensity = .7; e.ssao_intensity = 1.5; e.motion_blur = .25; e.sharpen = .3; e.volumetric_fog_enabled = false
  if not (G.auto or G.bot) then restore() end; save.ver = 2; if get_env("Q") then save.q = tonumber(get_env("Q")) end; if not QN[save.q] then save.q = 3 end; if not chapters[save.ch] then save.ch, save.part = 1, 1 end; apply()
  local c = tonumber(get_env("CH") or ""); if get_env("DEF") then defense() elseif c then start(c, tonumber(get_env("PART") or "1")) else run("menu") end
end
local hb = 0
function _process(dt)
  dt = math.min(dt, .1)
  if state == "game" and not G.paused and Input.is_action_just_pressed("pause") then pause(); return end
  if G.shotT then G.shotT = G.shotT - dt; if G.shotT < 0 then get_tree():quit() end end
  if G.auto or G.bot or get_env('EACH') then G.nf = (G.nf or 0) + 1; if G.nf % (get_env('EACH') and 10 or 200) == 0 then local q = G.pl and G.pl:pos() or V(0, 0, 0); print(string.format('такт %d кадров, игра %.0f с, %s, ч %.1f, место %.1f %.1f %.1f', G.nf, G.time, H.objText or '-', os.clock(), q.x, q.y, q.z)) end; end; if get_env('FAST') and G.alive(G.lvroot) then G.lvroot.visible = not (G.auto or G.bot) end; if G.failed and G.auto then get_tree():quit() end; if G.paused then return end
  if Input.is_action_just_pressed("skip") then S.skip = true end; if Input.is_key_pressed("1") then S.pickN = 1 elseif Input.is_key_pressed("2") then S.pickN = 2 end
  local ok, er = pcall(function()
    if G.bot then bot(dt) end; G.runTasks(dt); G.updateFx(dt); D.update(dt); for _, c in pairs(G.chars) do c:update(dt) end; if G.pl and not G.fpv then G.pl:update(dt) end; if G.fpv then G.fpv.update(dt) end; if S.tick then S.tick(dt) end; H.update(dt)
  end); if not ok then print("ОШИБКА кадра: " .. tostring(er)) end
  if S.weatherNode and G.alive(S.weatherNode) and G.cam then S.weatherNode.position = G.cam.position + V(0, 3, 0) end
  local e = G.env; G.hurt = math.max(0, G.hurt - dt * .55); G.sup = math.max(0, G.sup - dt * .3); G.ring = math.max(0, (G.ring or 0) - dt * .16); if G.ring > .55 and not G.ringing then G.ringing = true; G.snd("ring", G.ring); G.task(function() G.W(5); G.ringing = false end) end
  local pl = G.pl; local low = pl and not pl.ghost and math.max(0, 1 - pl.hp / 55) or 0; e.hurt = math.min(1, G.hurt * .8 + low * .75); e.vignette = .55 + G.sup * .5; e.chromatic_aberration = .25 + G.sup * .3 + G.ring * .8; e.adjustment_saturation = .90 - low * .5
  if pl and low > .2 and not pl.dead then hb = hb - dt; if hb < 0 then hb = 1.05 - low * .45; G.snd("heart", .5 + low * .5) end end
end
function _physics_process(dt) if G.paused then return end; local ok, er = pcall(function() if G.pl then G.pl:physics(dt) end; for _, c in pairs(G.chars) do c:physics(dt) end end); if not ok then print("ОШИБКА физики: " .. tostring(er)) end end
function _input(e)
  if state ~= "game" or not G.pl then return end
  if e.type == "key" and e.pressed and e.keycode == "N" and S.canNv and not G.paused then G.nv = not G.nv; G.env.night_vision = G.nv and 1 or 0; G.env.tonemap_exposure = G.nv and (G.exp or 1) * 3.2 or (G.exp or 1); G.snd("click", .5) end
  if not G.fpv and not G.pl.cut then G.pl:input(e) end
end
