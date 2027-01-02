-- Главное меню: птица на фоне живой локации, разделы сверху — как в CS2, но из коры и мха.
local U = require("res://scripts/ui.lua")
local F = require("res://scripts/fx.lua")
local S = require("res://scripts/sim.lua")
local M = require("res://scripts/match.lua")
local BIRDS = require("res://scripts/birds.lua")
local X = require("res://scripts/net.lua")
local Y = require("res://scripts/touch.lua")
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
  for i, t in ipairs({{"home", "ГНЕЗДО"}, {"play", "ИГРАТЬ"}, {"net", "ПО СЕТИ"}, {"birds", "ПТИЦЫ"}, {"maps", "ЛОКАЦИИ"}, {"set", "НАСТРОЙКИ"}}) do N.tabs[t[1]] = U.btn(T, t[2], 440 + (i - 1) * 176, 14, 172, 70, function() N.show(t[1]) end, "tab", 0, t[1] == "play" and 28 or 22) end
  local st = cfg.stat; U.label(T, "побед " .. st.win .. " из " .. st.games, 1500, 14, 260, 40, 19, K.dim, 2); U.label(T, "лучший счёт " .. (st.best or 0), 1500, 48, 260, 26, 15, K.faint, 2); local q = U.btn(T, "", 1800, 18, 62, 62, act.quit, "flat"); U.img(q.c, "glyph/exit.png", 14, 14, 34, 34)
  -- подпись под птицей: видна на главной и в выборе
  N.plate = U.box(R, 0, -34, 760, 118, 7); U.img(N.plate, "glow.png", 80, -20, 600, 150, 0, C(0, .02, .01, .8), 0); N.pn = U.label(N.plate, "", 0, 0, 760, 60, 48, K.text, 1); N.ps = U.label(N.plate, "", 0, 58, 760, 30, 21, K.gold, 1)
  N.show("home")
end
function N.free() if N.root and is_instance_valid(N.root) then N.root:queue_free() end; N.root = nil end

function N.pick(id) N.cfg.bird = id; if X.role then X.me({bird = id}) end; local d = BIRDS.by[id]; N.pn.text = d.name; N.ps.text = d.latin .. "  ·  " .. d.role; N.act.bird(id); F.ui("call_" .. d.call, .35); N.act.save() end
local function plate() local d = BIRDS.by[N.cfg.bird]; N.pn.text = d.name; N.ps.text = d.latin .. "  ·  " .. d.role end

function N.show(p)
  if not N.root or not is_instance_valid(N.root) then return end                              -- меню уже закрыто: идёт бой или загрузка
  N.page = p; for k, t in pairs(N.tabs) do t.select(k == p) end
  for _, c in ipairs(N.body:get_children()) do c:queue_free() end
  local B = p == "home" and U.full(N.body) or U.box(N.body, 0, 0, U.W, U.H, 4); plate();      -- на широких экранах раздел стоит по середине
  N.plate.visible = p == "home" or p == "birds"; N["p_" .. p](B); N.act.page(p)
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

---------------------------------------------------------------- игра по сети: создать, войти, комната
local KEYS = "0123456789ABCDEFGHJKMNPQRSTVWXYZ"
local function field(B, x, y, w, h, text, hint, size, fn, mx) local e = U.mk("LineEdit", B, {position = V2(x, y), size = V2(w, h), text = text or "", placeholder_text = hint or "", font_size = size or 26, max_length = mx or 24}); e:connect("text_changed", function(t) fn(t) end); return e end
-- наборник кода: мышью или пальцем, на телефоне клавиатуры нет
local function keypad(B, x, y, get, put) for i = 1, #KEYS do local k = KEYS:sub(i, i); U.btn(B, k, x + ((i - 1) % 8) * 66, y + ((i - 1) // 8) * 58, 62, 54, function() put(get() .. k) end, "flat", 0, 24) end end
local function shown(c) c = c:upper():gsub("[^%w%.:]", ""); if c:find("[%.:]") or #c <= 5 then return c end; return c:sub(1, 5) .. "-" .. c:sub(6, 10) end
function N.p_net(B)
  N.nb = B; N.ns = nil; N.rows, N.code = nil, nil; local err = N.net_err
  if err then local e = U.box(B, 0, -30, 1100, 64, 7); U.nine(e, "panel", 0, 0, 1100, 64); U.label(e, err, 20, 6, 1060, 52, 22, K.red, 1) end
  if multiplayer.is_joining() or X.role == "guest" and not X.room then N.ns = "knock"; return N.n_knock(B) end
  if X.role then N.ns = "room"; return N.n_room(B) end
  N.ns = "door"
  local a = U.box(B, 60, 120, 560, 600); U.nine(a, "panel", 0, 0, 560, 600); U.label(a, "ВАШЕ ИМЯ", 30, 18, 400, 36, 22, K.gold); N.nf = field(a, 30, 62, 340, 60, N.cfg.name, "Имя", 26, function(t) N.cfg.name = t ~= "" and t or "Птица"; N.act.save() end, 16)
  U.btn(a, "ДРУГОЕ", 384, 62, 146, 60, function() N.cfg.name = M.NAMES[math.random(#M.NAMES)]; N.nf.text = N.cfg.name; N.act.save() end, "wood", 0, 20)
  U.btn(a, "СОЗДАТЬ ИГРУ", 30, 158, 500, 100, function() N.act.host() end, "leaf", 0, 38)
  U.text(a, "Вы становитесь хозяином: бой считает ваше устройство, сервер не нужен.\n\nДрузья рядом увидят игру в списке сами. Друзьям издалека пошлите код: он появится в комнате.\n\nДо десяти человек. На пустые места сядут боты, войти можно и посреди боя.", 30, 282, 500, 300, 20, K.dim)
  local b = U.box(B, 640, 120, 600, 600); U.nine(b, "panel", 0, 0, 600, 600); U.label(b, "ИГРЫ РЯДОМ", 30, 18, 400, 36, 22, K.gold); N.near = U.box(b, 20, 66, 560, 520); N.nt, N.nk = 0, nil
  local c = U.box(B, 1260, 120, 600, 600); U.nine(c, "panel", 0, 0, 600, 600); U.label(c, "ВОЙТИ ПО КОДУ", 30, 18, 400, 36, 22, K.gold); N.cin = N.cin or ""
  local f; local function put(t) N.cin = shown(t); f.text = N.cin end; f = field(c, 30, 62, 380, 60, N.cin, "XXXXX-XXXXX", 30, function(t) N.cin = t end, 40); U.btn(c, "ВСТАВИТЬ", 424, 62, 146, 60, function() put(Input.get_clipboard()) end, "wood", 0, 19)
  keypad(c, 36, 146, function() return N.cin end, put); U.btn(c, "СТЕРЕТЬ", 36, 390, 200, 66, function() put(N.cin:gsub("-", ""):sub(1, -2)) end, "wood", 0, 22); U.btn(c, "ВОЙТИ", 250, 390, 312, 66, function() if #N.cin < 4 then N.net_err = "Введите код, который прислал хозяин игры"; N.show("net") else N.act.join(N.cin) end end, "leaf", 0, 28)
  U.text(c, "Код присылает хозяин. Сюда же можно вписать адрес, например 192.168.1.5.", 36, 478, 530, 80, 18, K.dim)
end
function N.n_knock(B)
  local c = U.box(B, 0, 200, 900, 520, 1); U.nine(c, "panel", 0, 0, 900, 520); U.label(c, "СТУЧИМСЯ К ХОЗЯИНУ…", 0, 30, 900, 60, 40, K.gold, 1); U.text(c, "Обычно это пара секунд. Если не пускает дольше десяти — роутеру нужна помощь: пошлите хозяину свой код, пусть впишет его в комнате и нажмёт «Впустить».", 60, 110, 780, 100, 21, K.text)
  U.label(c, "ВАШ КОД", 0, 222, 900, 30, 19, K.dim, 1); N.code = U.label(c, "узнаём…", 0, 254, 900, 74, 56, K.text, 1); U.btn(c, "СКОПИРОВАТЬ КОД", 130, 400, 310, 76, function() Input.set_clipboard(multiplayer.get_public().code) end, "wood", 0, 23); U.btn(c, "ОТМЕНА", 460, 400, 310, 76, function() N.act.leave() end, "wood", 0, 23); N.nt = 0
end
local function cycle(list, cur, d, key) local i = 1; for j, v in ipairs(list) do if (key and v[key] or v) == cur then i = j end end; local v = list[(i - 1 + d) % #list + 1]; return key and v[key] or v end
function N.n_room(B)
  local host = X.role == "host"
  local a = U.box(B, 60, 116, 780, 910); U.nine(a, "panel", 0, 0, 780, 910); N.rt = U.label(a, "", 30, 16, 700, 40, 26, K.gold); N.rows = {}
  for i = 1, X.MAX do local c = U.box(a, 24, 66 + (i - 1) * 82, 732, 76); U.nine(c, "slot", 0, 0, 732, 76); N.rows[i] = {c = c, im = U.img(c, "dot.png", 8, 5, 66, 66), nm = U.label(c, "", 92, 6, 400, 36, 25), sb = U.label(c, "", 92, 40, 420, 28, 17, K.dim), tm = U.label(c, "", 480, 6, 236, 64, 19, K.dim, 2)} end
  local b = U.box(B, 860, 116, 1000, 330); U.nine(b, "panel", 0, 0, 1000, 330)
  if host then
    U.label(b, "КОД ИГРЫ", 30, 14, 300, 34, 20, K.dim); N.code = U.label(b, "узнаём…", 30, 46, 480, 70, 52, K.text); U.btn(b, "СКОПИРОВАТЬ", 30, 126, 260, 58, function() Input.set_clipboard(multiplayer.get_public().code) end, "wood", 0, 20); N.ct = U.text(b, "", 30, 198, 460, 120, 17, K.dim)
    U.rect(b, 508, 22, 2, 286, K.line); U.label(b, "ГОСТЬ НЕ МОЖЕТ ВОЙТИ? ЕГО КОД:", 534, 14, 440, 34, 19, K.dim); N.gin = N.gin or ""; local f; local function put(t) N.gin = shown(t); f.text = N.gin end; f = field(b, 534, 54, 300, 56, N.gin, "XXXXX-XXXXX", 26, function(t) N.gin = t end, 24); U.btn(b, "ВСТАВИТЬ", 844, 54, 130, 56, function() put(Input.get_clipboard()) end, "wood", 0, 17)
    U.btn(b, "ВПУСТИТЬ", 534, 124, 440, 60, function() local ok = multiplayer.punch(N.gin); N.gt.text = ok and "Пробиваем дорогу: гость войдёт в течение полутора минут." or "Это не код. Десять знаков, как у вашего."; N.gt.font_color = ok and K.green or K.red end, "leaf", 0, 24); N.gt = U.text(b, "Нужно редко: когда роутер гостя или ваш никого не пускает снаружи.", 534, 198, 440, 110, 17, K.dim)
  else U.label(b, "ВЫ В ГОСТЯХ", 30, 20, 600, 50, 34, K.gold); U.text(b, "Режим и локацию выбирает хозяин. Он же начнёт бой, вас перенесёт туда само. Пока можно сменить птицу и стаю.", 30, 84, 920, 120, 22, K.text); N.pg = U.label(b, "", 30, 260, 400, 40, 20, K.dim) end
  local c = U.box(B, 860, 462, 1000, 564); U.nine(c, "panel", 0, 0, 1000, 564); N.sel = {}
  local function row(y, name, key, prev, nxt) U.label(c, name, 30, y, 200, 62, 20, K.dim); local l = U.label(c, "", host and 300 or 220, y, 480, 62, 26, K.text, host and 1 or 0); N.sel[key] = l; if host then U.btn(c, "‹", 220, y, 70, 62, prev, "wood", 0, 34); U.btn(c, "›", 790, y, 70, 62, nxt, "wood", 0, 34) end end
  local function set(k, list, d, key) return function() local v = cycle(list, X.room[k], d, key); N.cfg[k] = v; X.set({[k] = v}); N.act.save() end end
  row(20, "РЕЖИМ", "mode", set("mode", M.MODES, -1, "id"), set("mode", M.MODES, 1, "id")); row(92, "ЛОКАЦИЯ", "map", set("map", N.MAPS, -1, "id"), set("map", N.MAPS, 1, "id")); row(164, "БОТЫ", "diff", set("diff", {1, 2, 3}, -1), set("diff", {1, 2, 3}, 1)); U.rect(c, 30, 242, 940, 2, K.line)
  N.myim = U.img(c, "birds/" .. N.cfg.bird .. ".png", 24, 256, 150, 150); N.myn = U.label(c, "", 190, 262, 420, 44, 30); U.btn(c, "СМЕНИТЬ ПТИЦУ", 190, 320, 260, 62, function() N.show("birds") end, "wood", 0, 20)
  U.label(c, "МОЯ СТАЯ", 620, 256, 340, 30, 18, K.dim); N.tmb = U.btn(c, "", 620, 290, 350, 92, function() local md = M.mode_by[X.room.mode]; local p = X.seat(X.id); X.me({team = ((p and p.team or 0) + 1) % (md.teams + 1)}) end, "wood", 0, 23)
  U.btn(c, host and "ЗАКРЫТЬ КОМНАТУ" or "УЙТИ", 30, 432, 300, 100, function() N.act.leave() end, "wood", 0, 22); if host then U.btn(c, "В БОЙ", 350, 432, 620, 100, function() N.act.play() end, "leaf", 0, 44) else N.wt = U.label(c, "Ждём, пока хозяин начнёт бой…", 350, 432, 620, 100, 25, K.gold, 1) end
  N.nt = 0; N.room_sync()
end
local function flock(t, md) if t == 0 or t > md.teams then return "Любая", K.dim end; local q = (md.teams == 2 and S.FLOCKS or S.RING)[t]; return q.name, q.col end
function N.room_sync()
  local r = X.room; if not r or not N.rows then return end; local md = M.mode_by[r.mode] or M.MODES[1]; N.rt.text = "В КОМНАТЕ " .. #r.list .. " ИЗ " .. X.MAX .. (r.play and "  ·  ИДЁТ БОЙ" or ""); N.sel.mode.text = md.name .. "  ·  " .. md.size; N.sel.map.text = N.map[r.map] and N.map[r.map].name or r.map; N.sel.diff.text = DIFF[r.diff] or ""
  for i, q in ipairs(N.rows) do local p = r.list[i]; q.im.visible = p ~= nil; q.nm.text = p and p.name .. (p.id == X.id and "  (вы)" or "") or "Свободно"; q.nm.font_color = p and (p.id == X.id and K.gold or K.text) or K.faint; q.sb.text = p and BIRDS.by[p.bird].name .. (p.id == 1 and "  ·  хозяин" or "") or "сядет бот"; if p then q.im.texture = "res://ui/birds/" .. p.bird .. ".png"; local n, col = flock(p.team, md); q.tm.text, q.tm.font_color = "стая: " .. n, col else q.tm.text = "" end end
  local me = X.seat(X.id); if me then N.myim.texture = "res://ui/birds/" .. me.bird .. ".png"; N.myn.text = BIRDS.by[me.bird].name; local n = flock(me.team, md); N.tmb.text(n) end
  if N.wt then N.wt.text = r.play and "Идёт бой: для вас ищут место…" or "Ждём, пока хозяин начнёт бой…" end
end
function N.net_sync() if N.page ~= "net" then return end; local want = X.role and (X.room and "room" or "knock") or "door"; if N.ns ~= want then N.show("net") elseif want == "room" then N.room_sync() end end
function N.step(dt)                                                                       -- раз в полсекунды: список игр рядом, свой код, пинг
  if N.page ~= "net" or not N.root then return end; N.nt = (N.nt or 0) - dt; if N.nt > 0 then return end; N.nt = .5
  if N.ns == "door" then local L = multiplayer.find_games(X.PORT); local k = ""; for _, g in ipairs(L) do k = k .. g.name .. g.address .. g.port .. g.players end; if k ~= N.nk then N.nk = k; for _, x in ipairs(N.near:get_children()) do x:queue_free() end
      if #L == 0 then U.text(N.near, "Пока никого. Игры в той же сети Wi-Fi или кабельной появляются здесь сами.", 10, 10, 530, 90, 20, K.dim) end
      for i, g in ipairs(L) do if i > 6 then break end; local c = U.box(N.near, 0, (i - 1) * 84, 560, 78); U.nine(c, "slot", 0, 0, 560, 78); U.label(c, g.name, 18, 6, 300, 38, 25); U.label(c, g.players .. " из " .. g.max_players .. "  ·  " .. g.address, 18, 42, 340, 28, 16, K.dim); U.btn(c, "ВОЙТИ", 380, 9, 164, 60, function() N.act.join(g.address, g.port) end, "leaf", 0, 22) end end end
  if N.code then local q = multiplayer.get_public(); local ip, port = multiplayer.get_address(); N.code.text = q.state == "ok" and q.code or q.state == "fail" and "—" or "узнаём…"
    if N.ns == "room" and N.ct then N.ct.text = (q.state == "fail" and "Внешний адрес узнать не удалось: играть можно только в своей сети. " or q.open and "Роутер открыл порт: друзья войдут по коду сразу. " or q.state == "ok" and (q.strict and "Роутер строгий: по коду могут войти не все, тогда поможет общая сеть вроде Radmin VPN. " or "Пошлите код друзьям. Не входят — впишите справа код гостя. ") or "Спрашиваем у интернета свой адрес… ") .. "В своей сети: " .. ip .. (port ~= X.PORT and ":" .. port or "") end end
  if N.pg and N.ns == "room" and X.role == "guest" then N.pg.text = "пинг " .. multiplayer.get_ping(1) .. " мс" end
end

function N.p_set(B)
  local g = N.cfg; local c = U.box(B, 0, 130, 1240, 850, 1); U.nine(c, "panel", 0, 0, 1240, 850); U.label(c, "НАСТРОЙКИ", 34, 16, 600, 50, 34); local y = 84
  local function row(name, opts, key, vals) local h = {}; U.label(c, name, 40, y, 340, 50, 22); local w = min(170, 800 / #opts - 8); for i, o in ipairs(opts) do h[i] = U.btn(c, o, 390 + (i - 1) * (w + 8), y, w, 50, function() g[key] = vals[i]; g.low = 0; for j, b in ipairs(h) do b.select(j == i) end; N.act.apply(); N.act.save() end, "wood", 0, 18); h[i].select(g[key] == vals[i]) end; y = y + 58 end
  local tc = Y.on; row("Качество графики", tc and {"Низкое", "Среднее", "Высокое"} or {"Низкое", "Среднее", "Высокое", "Ультра", "Лучи (RTX)"}, "quality", {0, 1, 2, 3, 4}); if tc then row("Чёткость картинки", {"50 %", "67 %", "80 %", "100 %"}, "scale", {.5, .67, .8, 1}) else row("Чёткость картинки", {"67 %", "80 %", "100 %", "до 150 %"}, "scale", {.67, .8, 1, 1.5}) end
  row("Предел кадров в секунду", tc and {"30", "60", "Как экран"} or {"30", "60", "120", "144", "Нет"}, "fps", tc and {30, 60, 0} or {30, 60, 120, 144, 0}); row("Держать частоту кадров", {"Нет", "Да"}, "dyn", {false, true}); row("Помощь в прицеливании", {"Нет", "Средняя", "Полная"}, "assist", {0, .5, 1}); if not tc then row("Полный экран", {"Нет", "Да"}, "full", {false, true}) end
  row("Громкость звуков", {"0", "30", "60", "100"}, "vol", {0, .3, .6, 1}); row("Громкость музыки", {"0", "20", "40", "70"}, "music", {0, .2, .4, .7}); row(tc and "Чувствительность пальца" or "Чувствительность мыши", {"0,5", "0,75", "1", "1,4", "2"}, "sens", {.5, .75, 1, 1.4, 2}); row(tc and "Вертикаль взгляда" or "Вертикаль мыши", {"Обычная", "Обратная"}, "inv", {false, true}); row("Кровь", {"Нет", "Да"}, "blood", {false, true})
  U.text(c, "«Держать частоту» само снижает чёткость и качество, если видеокарта не успевает." .. (tc and " Телефон греется — поставьте «Низкое» и 50 %." or " «До 150 %» отдаёт свободную мощность видеокарты чёткости. «Лучи» — для карт RTX."), 40, y + 14, 1160, 60, 18, K.faint); U.label(c, "Природа: Poly Haven (CC0)  ·  Птицы и звери: авторы Sketchfab, набор Objaverse (CC BY), список в CREDITS.md  ·  Значки: Game-icons.net (CC BY 3.0)", 40, 800, 1160, 30, 16, K.faint)
end
return N
