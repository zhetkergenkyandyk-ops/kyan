-- Главное меню: птица на фоне живой локации, разделы сверху — как в CS2, но из коры и мха.
local U = require("res://scripts/ui.lua")
local F = require("res://scripts/fx.lua")
local S = require("res://scripts/sim.lua")
local M = require("res://scripts/match.lua")
local BIRDS = require("res://scripts/birds.lua")
local N = {}
local V2, V, C, K = Vector2, Vector3, Color, U.col
local floor, max, min, sin, cos = math.floor, math.max, math.min, math.sin, math.cos
N.MAPS = {
  {id = "alps", name = "Альпийская долина", sub = "Луга, ели и снежные вершины", desc = "Широкая долина среди скал. Открытое небо для пике и дальние дуги облёта у стен.", icon = "mountain", cam = {56, 41, 329, .35, -.06}},
  {id = "amazon", name = "Амазония", sub = "Дождевой лес и притоки великой реки", desc = "Густые кроны прячут засады. Летите над пологом или между стволами вдоль воды.", icon = "leaf", cam = {42, 33, 280, .45, -.10}},
  {id = "coast", name = "Скалистый берег", sub = "Утёсы, прибой и морской ветер", desc = "Обрывы над морем: ныряйте с кромки и поднимайтесь в потоках у скал.", icon = "wave", cam = {126, 62, 168, .75, -.12}},
  {id = "canyon", name = "Красный каньон", sub = "Песчаник, колчанные деревья, жар", desc = "Узкие стены и крутые повороты. Царство тех, кто умеет маневрировать.", icon = "cactus", cam = {42, 36, 280, .5, -.06}},
  {id = "taiga", name = "Осенняя тайга", sub = "Золото берёз, мох и лесная река", desc = "Северный лес в осенних красках: светлые прогалины и тёмный ельник.", icon = "pine", cam = {84, 34, 266, .6, -.06}}}
N.map = {}; for _, m in ipairs(N.MAPS) do N.map[m.id] = m end
local ROLE = {["Охотник"] = "eye", ["Ассасин"] = "claw", ["Боец"] = "sword", ["Танк"] = "shield", ["Маг"] = "star", ["Поддержка"] = "heart", ["Хитрец"] = "leaf", ["Странник"] = "speed"}
local DIFF = {"СПОКОЙНО", "НА РАВНЫХ", "ХИЩНИКИ"}

-- cfg: bird, map, team, diff, … ; act: play(), map(id), apply(), save(), quit()
function N.build(parent, cfg, act)
  N.cfg, N.act = cfg, act; N.root = U.full(parent); local R = N.root; N.pages, N.tabs = {}, {}
  U.img(R, "fade_d.png", 0, -6, 3000, 300, 1, C(.01, .03, .02, .8), 0)
  N.body = U.full(R)
  local T = U.box(R, 0, 0, 1880, 92, 1); U.nine(T, "panel", 0, 10, 1880, 78)
  U.img(T, "glyph/nest.png", 24, 20, 56, 56, 0, K.gold); U.label(T, "БИТВА СТАЙ", 92, 14, 300, 44, 32, K.text); U.label(T, "Quanta Engine", 94, 52, 280, 24, 14, K.faint)
  for i, t in ipairs({{"home", "ГНЕЗДО"}, {"play", "ИГРАТЬ"}, {"birds", "ПТИЦЫ"}, {"maps", "ЛОКАЦИИ"}, {"set", "НАСТРОЙКИ"}}) do N.tabs[t[1]] = U.btn(T, t[2], 470 + (i - 1) * 190, 14, 186, 70, function() N.show(t[1]) end, "tab", 0, t[1] == "play" and 28 or 22) end
  local st = cfg.stat; U.label(T, "побед " .. st.win .. " из " .. st.games, 1500, 14, 260, 40, 19, K.dim, 2); U.label(T, "лучший счёт " .. (st.best or 0), 1500, 48, 260, 26, 15, K.faint, 2); local q = U.btn(T, "", 1800, 18, 62, 62, act.quit, "flat"); U.img(q.c, "glyph/exit.png", 14, 14, 34, 34)
  -- подпись под птицей: видна на главной и в выборе
  N.plate = U.box(R, 0, -34, 760, 118, 7); U.img(N.plate, "glow.png", 80, -20, 600, 150, 0, C(0, .02, .01, .8), 0); N.pn = U.label(N.plate, "", 0, 0, 760, 60, 48, K.text, 1); N.ps = U.label(N.plate, "", 0, 58, 760, 30, 21, K.gold, 1)
  N.show("home")
end
function N.free() if N.root and is_instance_valid(N.root) then N.root:queue_free() end; N.root = nil end

function N.pick(id) N.cfg.bird = id; local d = BIRDS.by[id]; N.pn.text = d.name; N.ps.text = d.latin .. "  ·  " .. d.role; N.act.bird(id); F.ui("call_" .. d.call, .35); N.act.save() end
local function plate() local d = BIRDS.by[N.cfg.bird]; N.pn.text = d.name; N.ps.text = d.latin .. "  ·  " .. d.role end

function N.show(p)
  N.page = p; for k, t in pairs(N.tabs) do t.select(k == p) end
  for _, c in ipairs(N.body:get_children()) do c:queue_free() end
  local B = U.full(N.body); plate(); N.plate.visible = p == "home" or p == "birds"; N["p_" .. p](B); N.act.page(p)
end

local function go_button(B, x, y, a) return U.btn(B, "В БОЙ", x, y, 400, 104, function() N.act.play() end, "leaf", a, 46) end

function N.p_home(B)
  local c = U.box(B, 44, 130, 430, 560); U.nine(c, "panel", 0, 0, 430, 560); U.label(c, "КАК ПОБЕДИТЬ", 28, 18, 380, 40, 27, K.gold)
  for i, t in ipairs({{"claw", "Ловите стайных птиц", "Последний удар приносит монеты"}, {"star", "Улучшайте птицу", "Монеты растят все характеристики"}, {"tower", "Снесите одну из двух вышек", "Она открывает главное гнездо"}, {"nest", "Разорите главное гнездо", "Это победа стаи"}, {"wave", "Ныряйте за рыбой", "Она лечит, но берегите воздух"}, {"skull", "Одолейте аргентависа", "Сила древнего великана — всей стае"}}) do
    local y = 72 + (i - 1) * 79; U.nine(c, "slot", 24, y, 64, 64); U.img(c, "glyph/" .. t[1] .. ".png", 37, y + 13, 38, 38, 0, K.gold); U.label(c, t[2], 104, y + 3, 316, 30, 20); U.label(c, t[3], 104, y + 32, 316, 28, 16, K.dim) end
  local m = N.map[N.cfg.map]; local d = U.box(B, -44, -40, 430, 440, 8); U.nine(d, "panel", 0, 0, 430, 440); U.img(d, "maps/" .. m.id .. ".jpg", 14, 14, 402, 226, 0, nil, 0); U.label(d, m.name, 26, 246, 380, 36, 26); local md = M.mode_by[N.cfg.mode]; U.label(d, md.name .. "  ·  " .. md.size, 26, 280, 390, 28, 18, K.gold); go_button(d, 15, 320)
end

function N.p_play(B)
  N.cards, N.mc = {}, {}
  U.label(B, "РЕЖИМ", 60, 108, 400, 42, 28)
  for i, m in ipairs(M.MODES) do local w = 344; local c = U.box(B, 60 + (i - 1) * 364, 152, w, 188); U.nine(c, "panel", 0, 0, w, 188); U.img(c, "glyph/" .. m.icon .. ".png", 20, 20, 52, 52, 0, K.gold); local nm = U.label(c, m.name, 86, 14, 250, 34, 23); U.label(c, m.size, 86, 46, 250, 28, 18, K.gold); U.text(c, m.desc, 20, 86, w - 36, 96, 15, K.dim); local fr = U.panel(c, 0, 0, w, 188, K.none, 20, K.none, 4)
    U.hot(c, 0, 0, w, 188, function() N.cfg.mode = m.id; N.sync(); N.act.save() end); N.mc[m.id] = {fr = fr, nm = nm} end
  U.label(B, "ЛОКАЦИЯ", 60, 352, 400, 42, 28); N.mapcards(B, 60, 396, 344, function() end, nil, 262)
  local y = 676; N.tl = U.label(B, "СТАЯ", 60, y, 400, 36, 24, K.gold); N.tb = {}
  for t = 1, 2 do N.tb[t] = U.btn(B, S.FLOCKS[t].name, 60 + (t - 1) * 216, y + 38, 206, 64, function() N.cfg.team = t; N.sync(); N.act.save() end, "wood") end; N.tn = U.text(B, "Своё гнездо в кольце вокруг поля достанется по жребию.", 60, y + 44, 420, 60, 18, K.dim)
  U.label(B, "СОПЕРНИКИ", 540, y, 400, 36, 24, K.gold); N.db = {}; for i = 1, 3 do N.db[i] = U.btn(B, DIFF[i], 540 + (i - 1) * 216, y + 38, 206, 64, function() N.cfg.diff = i; N.sync(); N.act.save() end, "wood", 0, 21) end
  local c = U.box(B, 60, 800, 1126, 230); U.nine(c, "panel", 0, 0, 1126, 230); local d = BIRDS.by[N.cfg.bird]; U.img(c, "birds/" .. d.id .. ".png", 18, 16, 198, 198); U.label(c, "ВАША ПТИЦА", 236, 18, 300, 28, 17, K.faint); U.label(c, d.name, 236, 44, 420, 48, d.name:len() > 34 and 27 or 36); U.label(c, d.role, 236, 92, 300, 30, 21, K.gold); U.btn(c, "СМЕНИТЬ", 236, 140, 200, 62, function() N.show("birds") end)
  for i, s in ipairs({"q", "e"}) do U.img(c, "icons/" .. d.id .. "_" .. s .. ".png", 660, 22 + (i - 1) * 98, 84, 84); U.label(c, d[s].name, 760, 22 + (i - 1) * 98, 350, 28, 21); U.text(c, d[s].desc, 760, 50 + (i - 1) * 98, 350, 60, 14, K.dim) end
  go_button(B, -60, -60, 8); U.nine(B, "panel", 1216, 690, 644, 150); N.pd = U.text(B, "", 1246, 712, 590, 110, 21, K.text); N.sync()
end
local HINT = {nest = "Вы — вожак средней линии. Остальными птицами управляют боты.", towers = "Гнёзда не трогают: считаются только вышки. Если время выйдет, победит стая, снёсшая больше.", kills = "Если время выйдет, победит тот, кто поймал больше. При равенстве бой продолжается."}
function N.sync()
  if N.page == "play" then local md = M.mode_by[N.cfg.mode] or M.MODES[1]; N.cfg.mode = md.id; local two = md.teams == 2
    for t = 1, 2 do N.tb[t].select(N.cfg.team == t); N.tb[t].c.visible = two end; N.tn.visible = not two; N.tl.text = two and "СТАЯ" or "ГНЕЗДО"; for i = 1, 3 do N.db[i].select(N.cfg.diff == i) end; N.pd.text = HINT[md.goal]
    for id, c in pairs(N.mc) do c.fr.border_color = id == md.id and K.gold or K.none; c.nm.font_color = id == md.id and K.gold or K.text end end
  if N.cards then for id, c in pairs(N.cards) do if is_instance_valid(c.fr) then c.fr.border_color = id == N.cfg.map and K.gold or K.none; c.nm.font_color = id == N.cfg.map and K.gold or K.text end end end
end

function N.mapcards(B, x, y, w, after, desc, hh)
  N.cards = {}; local h = hh or 560; local ih = desc and 330 or h - 92
  for i, m in ipairs(N.MAPS) do local c = U.box(B, x + (i - 1) * (w + 20), y, w, h); U.nine(c, "panel", 0, 0, w, h); U.img(c, "maps/" .. m.id .. "_card.jpg", 10, 10, w - 20, ih, 0, nil, 0); local fr = U.panel(c, 0, 0, w, h, K.none, 20, K.none, 4)
    U.img(c, "glyph/" .. m.icon .. ".png", 18, ih - 36, 40, 40, 0, C(1, 1, .9, .95)); local nm = U.label(c, m.name, 20, ih + 14, w - 30, 38, 25); U.label(c, m.sub, 20, ih + 48, w - 30, 26, 15, K.dim); if desc then U.text(c, m.desc, 20, 422, w - 40, 120, 17, K.dim) end
    U.hot(c, 0, 0, w, h, function() if N.cfg.map ~= m.id then N.cfg.map = m.id; N.sync(); N.act.save(); after(m.id) end end); N.cards[m.id] = {fr = fr, nm = nm} end
end

function N.p_maps(B) U.label(B, "ЛОКАЦИИ", 60, 126, 700, 50, 34); U.label(B, "Нажмите, чтобы выбрать место следующего боя", 260, 134, 800, 40, 20, K.dim); N.mapcards(B, 60, 200, 344, function(id) N.act.map(id) end, true); N.sync() end

local function meter(c, y, name, v, txt, col) U.label(c, name, 26, y, 160, 26, 17, K.dim); U.bar(c, 176, y + 9, 230, 9, col or K.green).value = max(4, min(100, v * 100)); U.label(c, txt, 410, y, 92, 26, 17, K.text, 2) end

function N.p_birds(B)
  local c = U.box(B, 40, 116, 610, 900); U.nine(c, "panel", 0, 0, 610, 900); U.label(c, "25 ПТИЦ", 28, 12, 300, 44, 28); U.label(c, "все живут на Земле сегодня", 200, 18, 384, 36, 17, K.faint, 2); N.cell = {}
  for i, d in ipairs(BIRDS.list) do local x, y = 24 + ((i - 1) % 5) * 113, 62 + ((i - 1) // 5) * 164; local b = U.box(c, x, y, 108, 158); local col = d.color; U.panel(b, 0, 0, 108, 158, C(col.r * .20 + .02, col.g * .20 + .04, col.b * .20 + .02, .92), 10); U.img(b, "birds/" .. d.id .. ".png", 4, 4, 100, 100); local fr = U.panel(b, 0, 0, 108, 158, K.none, 10, C(.5, .56, .34, .4), 1.5); U.text(b, d.name, 6, 104, 98, 50, 14, K.text); U.img(b, "glyph/" .. (ROLE[d.role] or "star") .. ".png", 82, 4, 22, 22, 0, C(1, .95, .7, .8))
    U.hot(b, 0, 0, 108, 158, function() N.pick(d.id); N.detail() end); N.cell[d.id] = fr end
  N.dbox = U.box(B, -40, 116, 530, 900, 2); N.detail()
end
function N.detail()
  for id, f in pairs(N.cell) do f.border_color = id == N.cfg.bird and K.gold or C(.5, .56, .34, .4); f.border_width = id == N.cfg.bird and 4 or 1.5 end
  for _, x in ipairs(N.dbox:get_children()) do x:queue_free() end
  local d = BIRDS.by[N.cfg.bird]; local c = U.box(N.dbox, 0, 0, 530, 900); U.nine(c, "panel", 0, 0, 530, 900); U.label(c, d.name, 26, 14, 480, 46, d.name:len() > 34 and 26 or 34); U.label(c, d.latin, 26, 56, 300, 28, 18, K.faint); U.label(c, d.role, 260, 56, 176, 28, 18, K.gold, 2); for i = 1, 3 do U.img(c, "glyph/bird.png", 442 + (i - 1) * 22, 60, 20, 20, 0, i <= d.hard and K.gold or C(.4, .44, .32, .6)) end; U.rect(c, 26, 92, 478, 2, K.line)
  for i, q in ipairs({{"Здоровье", d.hp / 1050, tostring(math.floor(d.hp * 1.65))}, {"Выносливость", d.stam / 220, tostring(d.stam), C(1, .82, .32)}, {"Броня", d.armor / 7, tostring(d.armor), K.blue}, {"Урон", d.dmg / 72, tostring(d.dmg), K.red}, {"Удары в секунду", .5 / d.atk, string.format("%.2f", 1 / d.atk), C(1, .6, .3)},
    {"Бой", d.range < 15 and .4 or 1, d.range < 15 and "когти" or "издали", C(.8, .7, 1)}, {"Скорость", (d.speed - 12) / 11.5, string.format("%.1f м/с", d.speed), K.gold}, {"Вёрткость", d.turn / 1.7, string.format("%.1f", d.turn), K.green}}) do meter(c, 97 + (i - 1) * 25.5, q[1], q[2], q[3], q[4]) end
  U.rect(c, 26, 306, 478, 2, K.line); U.label(c, "В ЖИЗНИ", 26, 314, 200, 28, 18, K.gold)
  local mass = d.kg < 1 and (d.kg < .01 and string.format("%.1f г", d.kg * 1000) or string.format("%.0f г", d.kg * 1000)) or string.format("%.1f кг", d.kg)
  for i, t in ipairs({{"размах", d.size .. " см"}, {"вес", mass}, {"скорость", d.kmh .. " км/ч"}, {"живёт", d.life .. " лет"}}) do U.nine(c, "slot", 26 + (i - 1) * 121, 348, 115, 62); U.label(c, t[1], 26 + (i - 1) * 121, 350, 115, 24, 14, K.dim, 1); U.label(c, t[2], 26 + (i - 1) * 121, 372, 115, 32, 19, K.text, 1) end
  U.text(c, d.fact, 28, 420, 474, 72, 17, C(.86, .88, .74))
  for i, s in ipairs({"q", "e"}) do local y = 500 + (i - 1) * 150; U.nine(c, "slot", 20, y, 490, 142); U.img(c, "icons/" .. d.id .. "_" .. s .. ".png", 32, y + 14, 92, 92); U.label(c, s:upper(), 32, y + 108, 92, 26, 19, K.gold, 1); U.label(c, d[s].name, 140, y + 8, 360, 30, 23); U.text(c, d[s].desc, 140, y + 40, 358, 74, 16, K.dim); U.label(c, d[s].cd .. " с", 140, y + 112, 90, 24, 16, K.text); U.label(c, d[s].cost .. " выносливости", 220, y + 112, 220, 24, 16, K.gold) end
  U.btn(c, "В БОЙ С ЭТОЙ ПТИЦЕЙ", 20, 812, 490, 72, function() N.show("play") end, "leaf", 0, 25)
end

function N.p_set(B)
  local g = N.cfg; local c = U.box(B, 0, 130, 1240, 850, 1); U.nine(c, "panel", 0, 0, 1240, 850); U.label(c, "НАСТРОЙКИ", 34, 16, 600, 50, 34); local y = 84
  local function row(name, opts, key, vals) local h = {}; U.label(c, name, 40, y, 330, 56, 22); local w = min(170, 800 / #opts - 8); for i, o in ipairs(opts) do h[i] = U.btn(c, o, 390 + (i - 1) * (w + 8), y, w, 54, function() g[key] = vals[i]; g.low = 0; for j, b in ipairs(h) do b.select(j == i) end; N.act.apply(); N.act.save() end, "wood", 0, 18); h[i].select(g[key] == vals[i]) end; y = y + 62 end
  row("Качество графики", {"Низкое", "Среднее", "Высокое", "Ультра", "Лучи (RTX)"}, "quality", {0, 1, 2, 3, 4}); row("Чёткость картинки", {"50 %", "67 %", "80 %", "100 %"}, "scale", {.5, .67, .8, 1}); row("Подстраивать под 60 к/с", {"Нет", "Да"}, "dyn", {false, true}); row("Помощь в прицеливании", {"Нет", "Средняя", "Полная"}, "assist", {0, .5, 1}); row("Полный экран", {"Нет", "Да"}, "full", {false, true})
  row("Громкость звуков", {"0", "30", "60", "100"}, "vol", {0, .3, .6, 1}); row("Громкость музыки", {"0", "20", "40", "70"}, "music", {0, .2, .4, .7}); row("Чувствительность мыши", {"0,5", "0,75", "1", "1,4", "2"}, "sens", {.5, .75, 1, 1.4, 2}); row("Вертикаль мыши", {"Обычная", "Обратная"}, "inv", {false, true}); row("Кровь", {"Нет", "Да"}, "blood", {false, true})
  U.text(c, "«Подстраивать под 60 к/с» само снижает чёткость и качество, если видеокарта не успевает. «Лучи» — только для мощных карт RTX.", 40, y + 14, 1160, 60, 18, K.faint); U.label(c, "Природа: Poly Haven (CC0)  ·  Птицы и звери: авторы Sketchfab, набор Objaverse (CC BY), список в CREDITS.md  ·  Значки: Game-icons.net (CC BY 3.0)", 40, 800, 1160, 30, 16, K.faint)
end
return N
