-- Боевой экран: счёт сверху, радар слева, здоровье снизу слева, способности справа, лента побед — порядок как в CS2, фактура — кора и мох.
local BLOOD = require("res://scripts/blood.lua")
local U = require("res://scripts/ui.lua")
local S = require("res://scripts/sim.lua")
local W = require("res://scripts/world.lua")
local F = require("res://scripts/fx.lua")
local A = require("res://scripts/abilities.lua")
local P = require("res://scripts/player.lua")
local M = require("res://scripts/match.lua")
local Y = require("res://scripts/touch.lua")
local UP = S.UP
local H = {}
local V2, V, C, K = Vector2, Vector3, Color, U.col
local floor, max, min, sin, cos, pi = math.floor, math.max, math.min, math.sin, math.cos, math.pi
local set = U.set
local function a(c, k) return C(c.r, c.g, c.b, k) end
local STAT = {stun = {"stun", K.red}, held = {"claw", K.red}, root = {"lock", K.red}, silence = {"silence", K.red}, slow = {"slow", K.blue}, fear = {"skull", K.red}, blind = {"eye", K.red}, confuse = {"star", K.red}, burn = {"bolt", C(1, .5, .15)}, weak = {"shield", K.red},
  haste = {"haste", K.green}, wind = {"speed", K.green}, amp = {"double", K.gold}, aspd = {"claw", K.gold}, armor = {"shield", K.green}, regen = {"regen", K.green}, shield = {"egg", K.gold}, invis = {"leaf", K.dim}, evade = {"bird", K.green}, invuln = {"crown", K.gold}, reflect = {"wave", K.blue}, guard = {"shield", K.gold}, eye = {"eye", K.gold}, scav = {"skull", K.gold}}
local STNAME = {stun = "ОГЛУШЕНИЕ", root = "СКОВАНЫ", silence = "НЕМОТА", fear = "СТРАХ", confuse = "ОБМАН", held = "СХВАЧЕНЫ"}

function H.build(parent, me)
  H.me = me; H.root = U.full(parent); local R = H.root; H.open, H.feed, H.nums, H.banner_q = nil, {}, {}, {}
  H.hurt = U.mk("TextureRect", R, {anchor = 9, texture = "res://ui/vignette.png", stretch_mode = 0, modulate = C(.9, .05, .02, 0)})
  H.bscr = U.mk("TextureRect", R, {anchor = 9, texture = "res://ui/blood_screen.png", stretch_mode = 0, modulate = C(1, 1, 1, 0)})
  H.shade = U.mk("TextureRect", R, {anchor = 9, texture = "res://ui/vignette.png", stretch_mode = 0, modulate = C(0, .02, .01, .15)})
  -- таблички над птицами
  H.world = U.full(R); H.plates = {}
  for i = 1, 30 do local c = U.box(H.world, 0, 0, 120, 34); c.visible = false; H.plates[i] = {c = c, n = U.label(c, "", -40, 0, 200, 20, 16, K.text, 1), b = U.bar(c, 0, 22, 120, 8, K.green), s = U.bar(c, 0, 22, 120, 3, C(1, 1, 1, .85), 0, K.none)} end
  H.numpool = {}; for i = 1, 26 do local l = U.label(H.world, "", 0, 0, 160, 40, 24, K.text, 1); l.visible = false; H.numpool[i] = l end
  -- счёт: две стаи по бокам от часов, а когда стай много — все в один ряд, часы под ними
  local T = U.box(R, 0, 8, 1010, 96, 1); H.top, H.sc = {}, {}; local two, N = S.NT == 2, S.mode.n; local cy = two and 0 or 104; local ch = two and 84 or 48
  U.nine(T, "panel", 405, cy, 200, ch); H.clock = U.label(T, "0:00", two and 405 or 412, cy + (two and 4 or 2), two and 200 or 92, 44, two and 34 or 27, K.text, 1); H.phase = U.label(T, "", two and 405 or 500, cy + (two and 52 or 12), two and 200 or 96, 24, 15, K.dim, 1)
  local w = two and 400 / N or 62; local gap = N > 1 and 18 or 10; local x0 = 505 - (S.NT * (N * 62 + gap) - gap) / 2
  for t = 1, S.NT do local x = two and ({408, 546})[t] or x0 + (t - 1) * (N * 62 + gap); H.sc[t] = U.label(T, "0", x, two and 44 or 66, two and 56 or N * 62, 34, two and 32 or 25, S.TEAM[t].col, 1) end
  for i, h in ipairs(S.heroes) do local k = h.slot; local x = two and (h.team == 1 and (k - 1) * w + 2 or 612 + (k - 1) * w) or x0 + (h.team - 1) * (N * 62 + gap) + (k - 1) * 62; local z = w - (w < 50 and 2 or 4); local c = U.box(T, x, 0, z, z + 16); local col = S.TEAM[h.team].col
    U.panel(c, 0, 0, z, z, C(col.r * .28, col.g * .28, col.b * .28, .85), 10, h == me and C(1, .95, .7) or a(col, .75), h == me and 3 or 1.5); local im = U.img(c, "birds/" .. h.def.id .. ".png", 3, 3, z - 6, z - 6); if two and h.team == 2 then im.flip_h = true end
    H.top[i] = {h = h, im = im, b = U.bar(c, 0, z + 2, z, w < 50 and 5 or 7, h.team == me.team and K.green or K.red), lv = U.label(c, "1", z - 26, z - 22, 24, 20, w < 50 and 13 or 16, K.gold, 2), dt = U.label(c, "", 0, z / 2 - 23, z, 46, w < 50 and 20 or 30, K.text, 1)} end
  -- радар
  local r = U.box(R, 20, 20, 296, 296); H.radar = r; U.nine(r, "panel", 0, 0, 296, 296); U.img(r, "map_" .. W.id .. ".png", 9, 9, 278, 278, 0, C(.72, .74, .70, .97), 0); H.dots = {}
  for i = 1, 150 do local d = U.img(r, "dot.png", 0, 0, 8, 8); d.visible = false; H.dots[i] = d end
  H.arrow = U.img(r, "arrows/0.png", 0, 0, 26, 26); H.info = U.label(R, "", 24, 322, 290, 24, 17, K.dim); H.info2 = U.label(R, "", 24, 346, 290, 24, 17, K.dim)
  -- птица и здоровье
  local touch = Y.on; local B = touch and U.box(R, 40, -24, 640, 190, 7) or U.box(R, 24, -24, 640, 190, 6); U.nine(B, "panel", 0, 24, 560, 166); U.img(B, "birds/" .. me.def.id .. ".png", 6, 28, 158, 158); H.lv = U.label(B, "1", 118, 150, 44, 32, 28, K.gold, 1); H.xp = U.bar(B, 14, 182, 146, 5, K.gold)
  H.hp = U.label(B, "600", 172, 32, 120, 54, 46, K.text); H.hpm = U.label(B, "", 290, 48, 130, 30, 20, K.dim); H.hpb = U.bar(B, 172, 88, 374, 20, K.green); H.shb = U.bar(B, 172, 88, 374, 7, C(1, .93, .7, .9), 0, K.none)
  U.img(B, "glyph/shield.png", 430, 44, 28, 28, 0, K.dim); H.arm = U.label(B, "3", 462, 42, 80, 32, 24, K.text)
  H.stb = U.bar(B, 172, 122, 374, 18, C(1, .82, .32)); H.stl = U.label(B, "", 172, 144, 374, 24, 17, C(1, .88, .55))
  H.stats = {}; for i = 1, 9 do local c = U.box(B, 4 + (i - 1) * 46, -24, 42, 42); c.visible = false; U.nine(c, "slot", 0, 0, 42, 42); H.stats[i] = {c = c, g = U.img(c, "glyph/star.png", 6, 4, 30, 30), t = U.label(c, "", 0, 24, 40, 18, 13, K.text, 2)} end
  -- улучшения за монеты: семь характеристик, «всё сразу» и семена
  local I = U.box(R, 0, -24, 690, 74, 7); H.slots = {}; I.visible = not touch
  for i = 0, 8 do local all, sd = i == 0, i == 8; local q = UP[i]; local x = all and 0 or 104 + (i - 1) * 72 + (sd and 10 or 0); local w = all and 96 or 68; local c = U.box(I, x, 0, w, 68); local bg = U.nine(c, "slot", 0, 0, w, 68)
    local im = all and U.label(c, "ВСЁ", 0, 18, w, 36, 28, K.text, 1) or U.img(c, sd and "icons/item_seeds.png" or "glyph/" .. q.icon .. ".png", sd and 8 or 16, sd and 8 or 14, sd and 52 or 38, sd and 52 or 38, 0, sd and C(1, 1, 1) or C(.95, .92, .8))
    U.label(c, all and "V" or tostring(i), 7, 2, 30, 20, 16, K.gold); H.slots[i] = {id = all and "all" or sd and "seeds" or q.id, im = im, bg = bg, lv = not all and U.label(c, "", 22, 45, 42, 22, 17, K.text, 2) or nil, pr = U.label(c, "", -10, -23, w + 20, 22, 15, K.faint, 1)} end
  -- способности и монеты
  local Q = U.box(R, -24, -24, 440, 200, 8); H.ab = {}; H.abz, H.acz, H.aco = 108, 86, 6
  if touch then H.abz = 116; Q.visible = false; Y.build(H, R, me) else
  U.nine(Q, "slot", 262, -46, 178, 56); H.gold = U.label(Q, "600", 0, -42, 384, 48, 34, K.gold, 2); U.img(Q, "glyph/seed.png", 392, -36, 36, 36, 0, K.gold);
  for i, s in ipairs({"q", "e"}) do local x = 176 + (i - 1) * 134; local c = U.box(Q, x, 60, 128, 140); local d = me.def[s]; U.nine(c, "panel", 0, 0, 128, 128); local im = U.img(c, "icons/" .. me.def.id .. "_" .. s .. ".png", 10, 10, 108, 108); local cd = U.rect(c, 10, 10, 108, 108, C(.02, .04, .02, .72)); local t = U.label(c, "", 10, 34, 108, 60, 46, K.text, 1)
    U.panel(c, 4, 4, 34, 34, C(.05, .08, .05, .9), 8, K.line, 1); U.label(c, s == "q" and "Q" or "E", 4, 4, 34, 34, 22, K.text, 1);
    U.label(c, tostring(d.cost), 80, 92, 36, 22, 17, C(1, .86, .42), 2)
    H.ab[s] = {im = im, cd = cd, t = t, c = c, o = 10} end
  local at = U.box(Q, 66, 90, 98, 98); U.nine(at, "slot", 0, 0, 98, 98); U.img(at, "glyph/claw.png", 18, 14, 62, 62, 0, C(.95, .92, .8)); H.acd = U.rect(at, 6, 6, 86, 86, C(.02, .04, .02, .6)); U.label(at, "ЛКМ", 0, 74, 98, 20, 14, K.dim, 1) end
  -- прицел и цель
  H.mark = U.box(R, 0, 0, 100, 100); H.mark.visible = false; H.marki = U.img(H.mark, "target.png", 0, 0, 100, 100, 0, K.red, 0); H.markt = U.label(H.mark, "", -60, 100, 220, 26, 18, K.text, 1)
  H.dirs = {}; for i = 1, 4 do local d = U.img(R, "arrows/0.png", 0, 0, 54, 54, 4, C(1, .2, .12, 0)); d.visible = false; H.dirs[i] = {n = d, t = 0} end
  H.cross = U.img(R, "cross.png", 0, 0, 58, 58, 4, C(1, 1, .9, .9)); H.hitm = U.img(R, "ring.png", 0, 0, 40, 40, 4, C(1, 1, 1, 0))
  local G = U.box(R, 0, two and 122 or 166, 380, 62, 1); H.tg = G; G.visible = false; U.nine(G, "panel", 0, 0, 380, 62); H.tgn = U.label(G, "", 14, 4, 352, 28, 20, K.text, 1); H.tgb = U.bar(G, 16, 36, 348, 14, K.red); H.tgh = U.label(G, "", 16, 32, 348, 20, 14, K.text, 1)
  H.msg = U.label(R, "", 0, 170, 900, 34, 24, K.text, 1, 4); H.big = U.label(R, "", 0, -210, 1200, 70, 54, K.gold, 1, 4); H.sub = U.label(R, "", 0, -156, 1200, 36, 24, K.text, 1, 4); H.hint = U.label(R, "", 0, touch and -226 or -128, 900, 30, 20, K.dim, 1, 7)
  H.air = U.box(R, 0, touch and -262 or -164, 300, 30, 7); H.air.visible = false; H.airb = U.bar(H.air, 0, 18, 300, 10, K.blue); H.airt = U.label(H.air, "", 0, -8, 300, 24, 17, K.blue, 1)
  H.feedbox = U.box(R, -20, 112, 440, 330, 2); H.rows = {}
  for i = 1, 6 do local c = U.box(H.feedbox, 0, (i - 1) * 52, 440, 48); c.visible = false; H.rows[i] = {c = c, bg = U.nine(c, "slot", 0, 0, 440, 48), p1 = U.img(c, "dot.png", 8, 4, 40, 40), n1 = U.label(c, "", 50, 8, 130, 32, 17), g = U.img(c, "glyph/claw.png", 204, 8, 32, 32, 0, K.text), n2 = U.label(c, "", 262, 8, 130, 32, 17, K.text, 2), p2 = U.img(c, "dot.png", 392, 4, 40, 40)}; H.rows[i].p2.flip_h = true end
  -- смерть
  H.dead = U.box(R, 0, 150, 620, 120, 4); H.dead.visible = false; U.nine(H.dead, "panel", 0, 0, 620, 120); H.dp = U.img(H.dead, "dot.png", 12, 10, 100, 100); H.dn = U.label(H.dead, "", 124, 14, 480, 34, 24, K.text); H.dt = U.label(H.dead, "", 124, 50, 480, 54, 32, K.gold)
  local hh = touch and 250 or 470; H.help = U.box(R, 20, 380, 490, hh); U.nine(H.help, "panel", 0, 0, 490, hh); H.keylist(H.help, 24, 14)
  H.build_shop(R, me); H.build_board(R, me); H.build_menu(R)
  H.t, H.acct, H.tw = 0, 0, nil; H.wire(me)
end

---------------------------------------------------------------- улучшения
-- что характеристика даёт сейчас
local NOW = {hp = function(u) return floor(u.maxhp) end, dmg = function(u) return floor(u.dmg + .5) end, armor = function(u) return floor(u.armor + .5) end, aspd = function(u) return string.format("%.2f в секунду", 1 / u.atk) end, power = function(u) return "+" .. floor(u.power * 100 + .5) .. " %" end,
  speed = function(u) return string.format("%.1f м/с", u.speed) end, stam = function(u) return floor(u.maxstam) end}
function H.build_shop(R, me)
  local c = U.box(R, 0, -30, 1320, 600, 4); H.shop = c; c.visible = false; U.nine(c, "panel", 0, 0, 1320, 600)
  U.label(c, "УЛУЧШЕНИЯ", 34, 16, 500, 50, 36); U.label(c, "Покупайте когда угодно, даже в полёте", 330, 24, 560, 40, 20, K.dim); H.sg = U.label(c, "", 800, 16, 440, 50, 34, K.gold, 2); U.img(c, "glyph/seed.png", 1246, 24, 36, 36, 0, K.gold); H.si = {}
  for i, q in ipairs(UP) do local x = 30 + (i - 1) * 181; local b = U.box(c, x, 84, 173, 384); local bg = U.nine(b, "slot", 0, 0, 173, 384); U.panel(b, 41, 20, 90, 90, C(.06, .10, .05, .8), 45, K.line, 2); U.img(b, "glyph/" .. q.icon .. ".png", 59, 38, 54, 54, 0, K.gold); U.label(b, tostring(i), 12, 8, 30, 28, 20, K.gold)
    U.label(b, q.name, 4, 118, 165, 30, q.name:len() > 26 and 16 or 20, K.text, 1); local now = U.label(b, "", 4, 150, 165, 30, 21, C(.86, .92, .72), 1); U.label(b, q.desc, 8, 182, 157, 62, 15, K.dim, 1, 0, {autowrap = true, vertical_alignment = 0, line_spacing = 1.2}); local pips = {}
    for j = 1, UP.MAX do pips[j] = U.panel(b, 15 + (j - 1) * 14.5, 262, 11, 22, C(.2, .22, .15, .9), 3) end
    local pr = U.label(b, "", 4, 306, 165, 44, 28, K.gold, 1); U.hot(b, 0, 0, 173, 384, function() P.buy(me, q.id); H.st = 0 end); H.si[i] = {q = q, b = b, now = now, pips = pips, pr = pr, bg = bg} end
  U.btn(c, Y.on and "УЛУЧШИТЬ ВСЁ" or "УЛУЧШИТЬ ВСЁ  [V]", 30, 492, 560, 80, function() P.buy(me, "all"); H.st = 0 end, "leaf", 0, 32); U.btn(c, "СЕМЕНА · " .. UP.SEEDS .. (Y.on and "" or "  [8]"), 608, 492, 320, 80, function() P.buy(me, "seeds"); H.st = 0 end); U.btn(c, Y.on and "ГОТОВО" or "ГОТОВО  [B]", 946, 492, 344, 80, function() H.toggle(nil) end)
end

---------------------------------------------------------------- таблица: стаи блоками; если их больше двух, сильнейшие поднимаются наверх
function H.build_board(R, me)
  local md, N = M.mode, S.mode.n; local c = U.box(R, 0, 10, 1360, 760, 4); H.board = c; c.visible = false; U.nine(c, "panel", 0, 0, 1360, 760); U.label(c, W.map.name .. "  ·  " .. md.name, 34, 14, 900, 44, 28); H.bt = U.label(c, "", 900, 14, 426, 44, 30, K.gold, 2); H.br, H.bg = {}, {}
  local X = {700, 762, 824, 890, 960}; local names = {"ПОЙМАЛ", "ПАЛ", "ПОМОЩЬ", "СТАЯ", "МОНЕТЫ"}; local solo = N == 1; local hh = S.NT > 2 and 30 or 36
  local rh = min(60, floor((682 - (solo and 1 or S.NT) * (hh + 4)) / (S.NT * N))); local big = rh >= 46; H.bh = solo and rh or hh + 4 + N * rh; H.by = solo and 62 + hh + 4 or 62
  local function head(p, y, col, text) U.rect(p, 0, y, 1308, hh - 2, a(col, .22)); U.label(p, text, 14, y, 500, hh - 2, 19, col); for i = 1, 5 do U.label(p, names[i], X[i] - 50, y, 100, hh - 2, 13, K.dim, 1) end; for i, q in ipairs(UP) do U.img(p, "glyph/" .. q.icon .. ".png", 1026 + (i - 1) * 38, y + 6, 22, 22, 0, K.dim) end end
  if solo then head(c, 62, K.gold, "ПТИЦЫ") end
  for t = 1, S.NT do local g = U.box(c, 26, H.by + (t - 1) * H.bh, 1308, H.bh); H.bg[t] = g; if not solo then head(g, 0, S.TEAM[t].col, "СТАЯ «" .. S.TEAM[t].name .. "»") end; local k = 0
    for _, h in ipairs(S.heroes) do if h.team == t then k = k + 1; local r = U.box(g, 0, (solo and 0 or hh + 2) + (k - 1) * rh, 1308, rh - 3); U.rect(r, 0, 0, 1308, rh - 3, h == me and C(1, .85, .4, .16) or C(0, 0, 0, .22)); local z = rh - 7; U.img(r, "birds/" .. h.def.id .. ".png", 6, 2, z, z)
      local nm = U.label(r, h.name, z + 18, big and 1 or 0, 250, big and 28 or rh - 3, big and 20 or 17, h == me and K.gold or solo and S.TEAM[t].col or K.text); U.label(r, h.def.name .. (big and " · " .. h.def.role or ""), big and z + 18 or 230, big and 27 or 0, 340, big and 24 or rh - 3, 15, K.dim)
      local s = min(44, rh - 6); U.img(r, "icons/" .. h.def.id .. "_q.png", 430, (rh - 3 - s) / 2, s, s); U.img(r, "icons/" .. h.def.id .. "_e.png", 434 + s, (rh - 3 - s) / 2, s, s); local f = big and 23 or 18
      local q = {h = h, nm = nm, lv = U.label(r, "1", 560, 0, 70, rh - 3, f + 2, K.gold, 1), up = {}}; for i = 1, 5 do q[i] = U.label(r, "0", X[i] - 50, 0, 100, rh - 3, f, K.text, 1) end; for i = 1, #UP do q.up[i] = U.label(r, "", 1016 + (i - 1) * 38, 0, 42, rh - 3, f - 3, K.dim, 1) end; H.br[#H.br + 1] = q end end
  end
end

function H.build_menu(R)
  local c = U.box(R, 0, 0, 460, 460, 4); H.menu = c; c.visible = false; U.nine(c, "panel", 0, 0, 460, 460); U.label(c, "ПРИВАЛ", 0, 20, 460, 50, 36, K.text, 1)
  U.btn(c, "ПРОДОЛЖИТЬ", 50, 96, 360, 66, function() H.toggle(nil) end, "leaf"); U.btn(c, "УПРАВЛЕНИЕ", 50, 176, 360, 66, function() H.keys.visible = not H.keys.visible end); U.btn(c, "ПОКИНУТЬ БОЙ", 50, 256, 360, 66, function() H.leave() end); U.text(c, "Бой продолжается: стаи не ждут. Если играете по сети и вы хозяин, ваш уход закончит бой для всех.", 50, 350, 360, 60, 18, K.dim)
  local k = U.box(c, 480, 0, 560, 460); H.keys = k; k.visible = false; U.nine(k, "panel", 0, 0, 560, 460); H.keylist(k, 30, 20)
end
H.KEYS = {{"Мышь", "взгляд и прицел"}, {"W A S D", "полёт"}, {"Пробел / Ctrl", "выше / ниже, над водой — нырнуть"}, {"Shift", "быстрый полёт"}, {"ЛКМ (держать)", "птица сама бросается на цель"}, {"Колесо нажать, R", "захват цели камерой"}, {"Q, E", "суперспособности"}, {"V", "улучшить всё за монеты"}, {"1 – 7", "улучшить одну характеристику"}, {"8 / F", "купить / съесть семена"}, {"B", "окно улучшений"}, {"Tab", "таблица боя"}, {"Колесо", "камера ближе / дальше"}, {"Esc", "привал"}}
function H.keylist(c, x, y) for i, k in ipairs(Y.on and Y.KEYS or H.KEYS) do U.label(c, k[1], x, y + (i - 1) * 32, 170, 30, 18, K.gold); U.label(c, k[2], x + 172, y + (i - 1) * 32, 320, 30, 18, K.text) end end

function H.toggle(w)                                                                     -- открыть окно: shop, menu или закрыть
  if H.open == w then w = nil end
  H.open = w; H.shop.visible = w == "shop"; H.menu.visible = w == "menu"; H.keys.visible = false; H.st = 0
  Input.set_mouse_mode(w and Input.MOUSE_MODE_VISIBLE or Input.MOUSE_MODE_CAPTURED); F.ui(w and "click" or "hover", .4)
end

---------------------------------------------------------------- сообщения
function H.say(t, col) H.msg.text = t; H.msg.font_color = col or K.text; H.msg_t = 2.2 end
function H.announce(t, sub, col, snd) H.banner_q[#H.banner_q + 1] = {t, sub or "", col or K.gold, snd} end
local function name(u) return u.hero and u.name or u.name or "?" end
local function pic(u) return u.def and "birds/" .. u.def.id .. ".png" or (u.kind == "boss" and "glyph/skull.png") or (S.struct(u) and "glyph/nest.png") or "glyph/leaf.png" end
function H.row(k, v, g, c1, c2, me) table.insert(H.feed, 1, {k = k, v = v, g = g, c1 = c1, c2 = c2, me = me, t = 7}); if #H.feed > 6 then H.feed[7] = nil end; H.fd = true end
local function number(u, txt, col, size) local l = table.remove(H.numpool); if not l then return end; l.text = txt; l.font_size = size; l.font_color = col; l.visible = true; H.nums[#H.nums + 1] = {l = l, x = u.x + (math.random() - .5) * 1.6, y = u.y + u.r + .6, z = u.z, t = 0, c = col} end

function H.wire(me)
  local on = S.on; local goal = S.mode.goal; local two = S.NT == 2
  local function flock(t) return S.mode.n == 1 and S.TEAM[t].name or "стая «" .. S.TEAM[t].name .. "»" end
  on.hit = function(u, src, d, o) local h = src and (src.owner or src); if h == me then H.acct = H.acct + 1; H.acc = H.acc or {}; local q = H.acc[u]; if o.crit or o.big or not q then if q then number(u, tostring(floor(q[1] + .5)), K.text, 24) end; H.acc[u] = {d, .12, o.crit, o.big} else q[1] = q[1] + d end; H.hitt = 1; if not o.burn then F.ui("hover", .25, 1.6) end
    elseif u == me and d > 1 then if src and src ~= me and not o.burn then local w = H.dirs[1]; for _, q in ipairs(H.dirs) do if q.src == src then w = q break end; if q.t < w.t then w = q end end; w.src, w.t = src, 1.3 end; H.hurt_a = min(1, (H.hurt_a or 0) + d / me.maxhp * 2.6 + .08); H.bs = min(1, (H.bs or 0) + d / me.maxhp * 2.2); if d > me.maxhp * .08 then P.shake(.35) end end end
  on.heal = function(u, v) if u == me and v > 12 then number(u, "+" .. floor(v), K.green, 22) end end
  on.miss = function(u, src) if src == me or u == me then number(u, "мимо", K.dim, 20) end end
  on.gold = function(h, n) if h == me and n >= 5 then H.gp = (H.gp or 0) + n; H.gpt = 1.4 end end
  on.level = function(h) if h == me then H.announce("УРОВЕНЬ " .. h.lvl, "", K.gold) end end
  on.deny = function(why) H.say(why, K.red); F.ui("error", .4) end
  on.say = function(u, t) if u == me then H.say(t, K.gold) end end
  on.status = function(u, n, t) if u == me and STNAME[n] then H.say(STNAME[n], K.red); H.msg_t = t; F.ui("debuff", .4); P.shake(.3) end end
  on.shake = function(u, v) local d = S.dist(u, me); if d < 40 then P.shake(v * (1 - d / 40)) end end
  on.crash = function(u, d) if u == me then P.shake(.8); H.say("Удар о препятствие: −" .. floor(d), K.red) end end
  on.turn = function(u, x, y, z) if u == me then P.yaw, P.pitch = math.atan(-x, -z), math.asin(max(-1, min(1, y))) end end
  on.rune = function(h, k) if h.team == me.team then H.say(h == me and k[2] or h.name .. ": " .. k[2], k[3]); H.msg_t = 3 end end
  on.start = function() H.announce("В НЕБО!", goal == "nest" and "Снесите вышку — откроется главное гнездо" or goal == "towers" and "Снесите все шесть вышек врага" or "Первый, кто поймает " .. M.mode.to .. " птиц, побеждает", K.gold, "horn") end
  on.extra = function() H.announce("НИКТО НЕ УСТУПИЛ", "Бой идёт, пока кто-то не вырвется вперёд", K.red, "horn") end
  on.fish = function(u) if u == me then H.say("Рыба! Здоровье, силы и 60 монет", K.blue) end end
  on.water = function(u, wet) if u == me and wet and not H.dived then H.dived = true; H.say("Вы под водой: следите за воздухом", K.blue); H.msg_t = 3 end end
  on.buy = function(u, id, n) if u == me and id == "all" then H.say(n == #UP and "Все характеристики выросли" or "Ступеней куплено: " .. n, K.gold) end end
  on.boss_up = function(b) H.announce("АРГЕНТАВИС ПРОСНУЛСЯ", "Древний великан кружит в центре. Победа даёт силу всей стае", C(1, .62, .32), "call_boss") end
  on.boss = function(u, t) H.row({name = S.TEAM[t].name, kind = "tower"}, u, "crown", S.TEAM[t].col, K.text); H.announce(t == me.team and "АРГЕНТАВИС ПОВЕРЖЕН" or "АРГЕНТАВИСА СВАЛИЛИ ДРУГИЕ", "+20 % урона и броня на 100 секунд", S.TEAM[t].col, t == me.team and "level" or "debuff") end
  on.tower = function(u, k) local mine = u.team == me.team; H.row(k or {name = "Стая", kind = "creep"}, u, "nest", S.TEAM[3 - u.team].col, S.TEAM[u.team].col); H.announce(mine and "НАША ВЫШКА ПАЛА" or "ВЫШКА ВРАГА РАЗРУШЕНА", goal == "nest" and (mine and "Наше гнездо открыто — защищайте его!" or "Гнездо врага открыто!") or u.name, mine and K.red or K.green, mine and "debuff" or "level") end
  on.kill = function(u, k, help)
    H.row(k or {name = "Стихия", kind = "creep"}, u, k and k.hero and "claw" or "nest", k and S.TEAM[k.team].col or K.dim, S.TEAM[u.team].col, k == me or u == me)
    if k == me then F.ui("kill", .8); local m = k.multi; H.announce(m >= 5 and "ГРОЗА НЕБЕС!" or m == 4 and "ЧЕТЫРЕ ПОДРЯД!" or m == 3 and "ТРОЙНАЯ ДОБЫЧА!" or m == 2 and "ДВОЙНАЯ ДОБЫЧА!" or "ПОЙМАН: " .. u.name, u.def.name .. "  ·  +" .. (210 + u.lvl * 14) .. " монет", K.gold)
    else for _, h in ipairs(help or {}) do if h == me then H.say("Помощь: " .. u.name .. " пойман", K.green) end end end
    if u == me then H.killer = k; set(H.dp, "texture", "res://ui/" .. (k and pic(k) or "glyph/skull.png")); H.dn.text = k and ("Вас поймал " .. name(k) .. (k.def and " — " .. k.def.name or "")) or "Вы разбились" end end
  on.cast = function(u, s) if u == me then H.say(u.def[s].name, u.def.color); H.msg_t = 1 end end
  on.over = function(t) H.big_t = 0; H.banner_q = {}; H.announce(t == me.team and "ПОБЕДА!" or "ПОРАЖЕНИЕ", not two and "Небо забирает " .. flock(t) or goal == "nest" and (t == me.team and "Гнездо врага разорено" or "Наше гнездо пало") or (t == me.team and "Вышек врага снесено больше" or "Враг снёс больше вышек"), t == me.team and K.gold or K.red, t == me.team and "victory" or "defeat") end
  on.note = function(t) H.say(t, K.gold); H.msg_t = 4 end
  on.name = function(h, s) for _, q in ipairs(H.br) do if q.h == h then q.nm.text = s end end end
  on.thermal = function(h) if h ~= me then return end; H.say("Восходящий поток: скорость и силы", C(1, .97, .8)) end
end

---------------------------------------------------------------- каждый кадр
local function seen_radar(h, me)
  if h.team == me.team then return true end
  if h.st.invis or h.st.hidden then return false end
  if h.st.reveal then return true end
  for _, q in ipairs(S.units) do if q.team == me.team and not q.dead then local x, z = q.x - h.x, q.z - h.z; if x * x + z * z < (S.struct(q) and 3600 or 4200) then return true end end end
  return false
end

function H.update(dt)
  local me, st = H.me, S.t; H.t = H.t + dt; local two, md = S.NT == 2, M.mode
  -- масштаб: из проекции точки прямо перед камерой
  local cam = P.cam; local cp, cy = cos(P.pitch), P.yaw; local f = V(-sin(cy) * cp, sin(P.pitch), -cos(cy) * cp)
  local mid = cam:unproject_position(P.cam.position + f * 10); H.sw_, H.sh_ = max(mid.x * 2, 320), max(mid.y * 2, 200)
  if cam.rotation.z == cam.rotation.z then local k = min(H.sw_ / U.W, H.sh_ / U.H); if not H.k or math.abs(k - H.k) > .02 then H.k = k end end
  local k = H.k or 1
  -- таблички
  H.pt = (H.pt or 0) - dt; if H.pt <= 0 then H.pt = .15; local L = {}
    for _, u in ipairs(S.units) do if not u.dead and u ~= me and S.seen(u, me.team) and not u.st.hidden then local d = S.dist(u, me); local lim = u.hero and (me.st.sight and 170 or 95) or u.kind == "decoy" and 95 or u.kind == "creep" and 46 or u.kind == "jungle" and 55 or u.locked and 60 or 130
      if d < lim and (u.hero and me.st.sight or d < 60 or W.clear(P.pos.x, P.pos.y, P.pos.z, u.x, u.y, u.z)) then L[#L + 1] = {u, (u.hero or S.struct(u) or u.kind == "boss") and d * .2 or d} end end end
    table.sort(L, function(x, y) return x[2] < y[2] end); H.L = L end
  for i, p in ipairs(H.plates) do local e = H.L[i]; local u = e and e[1]; local vis = false
    if u and not u.dead and not u.st.hidden then local w = V(u.x, u.y + (S.struct(u) and 3.6 or u.r + 1.0), u.z)
      if not cam:is_position_behind(w) then local s = cam:unproject_position(w); vis = true; local big = u.hero or u.kind == "decoy" or S.struct(u) or u.kind == "boss"; p.c.position = V2(s.x / k - 60, s.y / k - 34)
        local foe = u.team ~= me.team; set(p.n, "text", u.hero and (u.name .. "  " .. u.lvl) or u.kind == "decoy" and (u.name .. "  " .. u.owner.lvl) or (S.struct(u) or u.kind == "boss") and (u.name .. (u.locked and " (под защитой)" or "")) or "")
        set(p.n, "font_color", foe and ((u.team == 0 and C(.9, .9, .6) or not two and S.TEAM[u.team].col or C(1, .62, .52))) or C(.75, 1, .7), foe and u.team or 0); set(p.b, "fill_color", foe and (u.team == 0 and C(.85, .8, .3) or K.red) or K.green, foe and u.team or 0)
        set(p.b, "value", floor(u.hp / u.maxhp * 1000) / 10); set(p.b, "position", V2(big and 0 or 26, 22), big); set(p.b, "size", V2(big and 120 or 68, big and 8 or 5), big); local sh = u.st.shield and min(100, u.st.shield.v / u.maxhp * 100) or 0; set(p.s, "value", floor(sh)) end end
    set(p.c, "visible", vis) end
  -- числа урона
  if H.acc then for u, q in pairs(H.acc) do q[2] = q[2] - dt; if q[2] <= 0 then H.acc[u] = nil; if q[1] >= 1 then number(u, tostring(floor(q[1] + .5)), q[3] and C(1, .55, .15) or q[4] and C(1, .85, .4) or K.text, q[3] and 34 or q[4] and 32 or 24) end end end end
  for i = #H.nums, 1, -1 do local n = H.nums[i]; n.t = n.t + dt; local w = V(n.x, n.y + n.t * 1.8, n.z)
    if n.t > .9 or cam:is_position_behind(w) then n.l.visible = false; H.numpool[#H.numpool + 1] = n.l; table.remove(H.nums, i) else local s = cam:unproject_position(w); n.l.position = V2(s.x / k - 80, s.y / k - 20); n.l.modulate = C(1, 1, 1, min(1, (.9 - n.t) * 3)) end end
  -- счёт
  local prep = M.phase == "prep"; local left = md.time and md.time + M.PREP - st; set(H.clock, "text", U.time(prep and M.next - st or left and max(0, left) or st - M.PREP)); set(H.phase, "text", prep and "ГОТОВЬТЕСЬ" or left and left <= 0 and "РЕШАЮЩИЙ" or md.to and "до " .. md.to or md.goal == "towers" and "ВЫШКИ" or ""); for t = 1, S.NT do set(H.sc[t], "text", tostring(M.points(t))) end
  for _, q in ipairs(H.top) do local h = q.h; set(q.b, "value", h.dead and 0 or floor(h.hp / h.maxhp * 100)); set(q.lv, "text", tostring(h.lvl)); set(q.dt, "text", h.dead and tostring(max(1, math.ceil(h.respawn))) or ""); set(q.im, "modulate", h.dead and C(.25, .27, .25, .8) or C(1, 1, 1, 1), h.dead) end
  -- радар
  H.rt = (H.rt or 0) - dt
  if H.rt <= 0 then H.rt = .1; local n, vw = 0, W.VIEW; local function dot(x, z, s, col, tag, tex) n = n + 1; local d = H.dots[n]; if not d then return end; set(d, "texture", "res://ui/" .. (tex or "dot.png")); d.position = V2(9 + (x + vw) / vw * 139 - s / 2, 9 + (z + vw) / vw * 139 - s / 2); set(d, "size", V2(s, s), s); set(d, "modulate", col, tag); set(d, "visible", true) end
    for _, r in ipairs(S.runes) do if r.on then dot(r.x, r.z, 16, r.kind[3], r.kind[1], "glyph/star.png") end end
    if S.boss and not S.boss.dead then dot(S.boss.x, S.boss.z, 24, C(1, .6, .3), "boss", "glyph/skull.png") end
    for _, u in ipairs(S.units) do if not u.dead and u ~= me then local c = u.team == me.team and K.green or K.red; local tg = u.team == me.team and "a" or "e"
      if S.struct(u) then dot(u.x, u.z, u.kind == "nest" and 26 or 17, u.locked and a(c, .55) or c, tg .. tostring(u.locked), u.kind == "nest" and "glyph/nest.png" or "glyph/tower.png")
      elseif u.hero then if seen_radar(u, me) then dot(u.x, u.z, 24, u.team == me.team and C(1, 1, 1, 1) or C(1, .62, .55, 1), tg .. "h", "birds/" .. u.def.id .. ".png"); dot(u.x, u.z + 9, 6, c, tg) end
      elseif u.kind == "creep" and (u.team == me.team or (u.id + floor(H.t)) % 1 == 0) then if u.team == me.team or S.dist(u, me) < 90 or u.focus then dot(u.x, u.z, 6, a(c, .9), tg .. "c") end end end end
    for i = n + 1, #H.dots do set(H.dots[i], "visible", false) end
    set(H.info, "text", W.map.name .. (H.ping and "  ·  пинг " .. H.ping() .. " мс" or "")); set(H.info2, "text", S.boss and not S.boss.dead and "Аргентавис в небе" or "Аргентавис через " .. U.time(M.boss_t - st)) end
  H.arrow.position = V2(9 + (me.x + W.VIEW) / W.VIEW * 139 - 13, 9 + (me.z + W.VIEW) / W.VIEW * 139 - 13); set(H.arrow, "texture", "res://ui/arrows/" .. floor((-P.yaw / (2 * pi) * 24) % 24 + .5) % 24 .. ".png")
  -- здоровье
  set(H.hp, "text", tostring(math.ceil(me.hp))); set(H.hpm, "text", "/ " .. floor(me.maxhp)); local r = me.hp / me.maxhp; set(H.hpb, "value", floor(r * 200) / 2); set(H.hpb, "fill_color", r > .5 and K.green or r > .25 and C(1, .75, .25) or K.red, r > .5 and 1 or r > .25 and 2 or 3); set(H.shb, "value", me.st.shield and min(100, floor(me.st.shield.v / me.maxhp * 100)) or 0)
  set(H.arm, "text", tostring(floor(me.armor + (me.st.armor and me.st.armor.v or 0) - (me.st.weak and me.st.weak.v or 0)))); set(H.stl, "text", (me.tired and "УСТАЛОСТЬ  " or "ВЫНОСЛИВОСТЬ  ") .. floor(me.stam) .. " / " .. floor(me.maxstam)); set(H.stb, "value", floor(me.stam / me.maxstam * 200) / 2); set(H.stb, "fill_color", me.tired and K.red or C(1, .82, .32), me.tired)
  set(H.lv, "text", tostring(me.lvl)); set(H.xp, "value", me.lvl >= S.MAXLV and 100 or floor(me.xp / S.need(me.lvl) * 100))
  local n = 0; for s, d in pairs(STAT) do local q = me.st[s]; if q and n < 9 then n = n + 1; local w = H.stats[n]; set(w.c, "visible", true); set(w.g, "texture", "res://ui/glyph/" .. d[1] .. ".png"); set(w.g, "modulate", d[2], s); set(w.t, "text", q.t > 60 and "" or tostring(math.ceil(q.t))) end end; for i = n + 1, 9 do set(H.stats[i].c, "visible", false) end
  -- улучшения, монеты, способности
  for i = 0, 8 do local q = H.slots[i]; local up = me.up[q.id]; local full = up and up >= UP.MAX or i == 0 and me.ups >= UP.MAX * #UP or i == 8 and me.seeds >= 5; local p = full and 0 or S.price(me, q.id); local ok = not full and me.gold >= p
    set(q.pr, "text", full and (i == 8 and "" or "предел") or i == 0 and "от " .. p or tostring(p)); set(q.pr, "font_color", ok and K.gold or K.faint, ok); set(q.bg, "texture", (ok and i < 8) and "res://ui/panel_green.png" or "res://ui/slot.png"); if q.lv then set(q.lv, "text", i == 8 and tostring(me.seeds) or up > 0 and tostring(up) or "") end end
  set(H.slots[8].im, "modulate", me.seeds > 0 and C(1, 1, 1, 1) or C(.35, .35, .35, .8), me.seeds > 0)
  local wet = me.air < me.maxair - .05 and not me.dead; set(H.air, "visible", wet); if wet then set(H.airb, "value", floor(me.air / me.maxair * 200) / 2); local low = me.air < 2.5; set(H.airb, "fill_color", low and K.red or K.blue, low); set(H.airt, "font_color", low and K.red or K.blue, low); set(H.airt, "text", me.air <= 0 and "ВСПЛЫВАЙТЕ!" or "ВОЗДУХ " .. math.ceil(me.air) .. " с") end
  if H.gpt then H.gpt = H.gpt - dt; if H.gpt <= 0 then H.gpt, H.gp = nil, 0 end end; set(H.gold, "text", (H.gpt and "+" .. floor(H.gp) .. "   " or "") .. floor(me.gold))
  for s, q in pairs(H.ab) do local b = me.ab[s]; local d = me.def[s]; local rate = 1 - me.cdr; local fr = b.cd / d.cd; set(q.cd, "visible", b.cd > 0); if b.cd > 0 then local z = H.abz; q.cd.size = V2(z, z * min(1, fr)); q.cd.position = V2(q.o, q.o + z * (1 - min(1, fr))) end
    set(q.t, "text", b.cd > 0 and (b.cd * rate > 1 and tostring(math.ceil(b.cd * rate)) or string.format("%.1f", b.cd * rate)) or ""); set(q.im, "modulate", me.stam < d.cost and C(.55, .45, .32, 1) or C(1, 1, 1, 1), me.stam < d.cost) end
  local ac = max(0, min(1, me.acd / max(me.atk, .01))); H.acd.size = V2(H.acz, H.acz * ac); H.acd.position = V2(H.aco, H.aco + H.acz * (1 - ac))
  -- цель
  local e = P.focus; set(H.tg, "visible", e ~= nil); set(H.cross, "modulate", e and C(1, .45, .3, 1) or C(1, 1, .9, .85), e ~= nil); H.hitt = max(0, (H.hitt or 0) - dt * 5); H.hitm.modulate = C(1, .9, .6, H.hitt); H.hitm.size = V2(70 - H.hitt * 26, 70 - H.hitt * 26)
  if e then set(H.tgn, "text", e.hero and (e.name .. " — " .. e.def.name .. ", " .. e.lvl .. " ур.") or e.name or ""); set(H.tgb, "value", floor(e.hp / e.maxhp * 200) / 2); set(H.tgh, "text", min(math.ceil(e.hp), floor(e.maxhp)) .. " / " .. floor(e.maxhp)) end
  -- метка на цели: красная — достаёте, жёлтая — далеко; золотая с «ЗАХВАТ» — камера следит сама
  local on = false
  if e and not me.dead and not H.open then local w = V(e.x, e.y, e.z)
    if not cam:is_position_behind(w) then on = true; local s = cam:unproject_position(w); local c = cam.position; local d = max(1, math.sqrt((c.x - e.x) ^ 2 + (c.y - e.y) ^ 2 + (c.z - e.z) ^ 2)); local z = (S.struct(e) and 7 or (e.span or e.r * 2.2) * 1.15) / d * H.sh_ / (2 * math.tan(math.rad(P.fov) / 2)) / k
      z = max(58, min(330, z)) * (1 + H.hitt * .18); H.mark.position = V2(s.x / k - z / 2, s.y / k - z / 2); H.marki.size = V2(z, z); H.markt.position = V2(z / 2 - 110, z + 2); local col = P.hard and K.gold or P.reach and C(1, .34, .22) or C(1, .86, .45); set(H.marki, "modulate", col, P.hard and 1 or P.reach and 2 or 3)
      set(H.markt, "text", (P.hard and "ЗАХВАТ · " or "") .. floor(S.dist(e, me)) .. " м") end end
  set(H.mark, "visible", on)
  -- откуда бьют
  for _, q in ipairs(H.dirs) do q.t = q.t - dt; local vis = q.t > 0 and q.src and not me.dead; if vis then local s = q.src; local rel = math.atan(-(s.x - me.x), -(s.z - me.z)) - P.yaw; q.n.modulate = C(1, .22, .12, min(.95, q.t)); q.n.position = V2(-sin(rel) * 250, -cos(rel) * 250); set(q.n, "texture", "res://ui/arrows/" .. floor((-rel / (2 * pi) * 24) % 24 + .5) % 24 .. ".png") end; set(q.n, "visible", vis and true or false) end
  -- вышка взяла на прицел
  H.tt = (H.tt or 0) - dt; if H.tt <= 0 then H.tt = .3; local t; for _, u in ipairs(S.units) do if S.struct(u) and not u.dead and u.team ~= me.team and u.focus == me then t = u break end end; if t and not H.tw and not me.dead then H.say("Вышка бьёт по вам — отлетайте!", K.red); H.msg_t = 2.5; F.ui("debuff", .5) end; H.tw = t end
  -- сообщения
  if H.msg_t then H.msg_t = H.msg_t - dt; H.msg.modulate = C(1, 1, 1, max(0, min(1, H.msg_t * 3))); if H.msg_t <= 0 then H.msg_t = nil end end
  if H.big_t and H.big_t > 0 then H.big_t = H.big_t - dt; local v = min(1, H.big_t * 2.5, (H.big_d - H.big_t) * 6); H.big.modulate = C(1, 1, 1, v); H.sub.modulate = C(1, 1, 1, v) elseif #H.banner_q > 0 then local b = table.remove(H.banner_q, 1); H.big.text, H.sub.text = b[1], b[2]; H.big.font_color = b[3]; H.big_d = #H.banner_q > 1 and 1.5 or 2.8; H.big_t = H.big_d; if b[4] then F.ui(b[4], .7) end end
  -- лента
  for i = #H.feed, 1, -1 do H.feed[i].t = H.feed[i].t - dt; if H.feed[i].t <= 0 then table.remove(H.feed, i); H.fd = true end end
  if H.fd then H.fd = false; for i, r in ipairs(H.rows) do local q = H.feed[i]; r.c.visible = q ~= nil; if q then r.p1.texture = "res://ui/" .. pic(q.k); r.p2.texture = "res://ui/" .. pic(q.v); r.n1.text = name(q.k); r.n2.text = name(q.v); r.n1.font_color = q.c1; r.n2.font_color = q.c2; r.g.texture = "res://ui/glyph/" .. q.g .. ".png"; r.bg.texture = q.me and "res://ui/panel_hot.png" or "res://ui/slot.png" end end end
  -- раны
  H.bs = me.dead and 0 or max(r < .3 and .7 or r < .5 and .25 or 0, (H.bs or 0) - dt * .22); H.bscr.modulate = C(.55, .42, .42, BLOOD.on and H.bs * .92 or 0)
  H.hurt_a = max(0, (H.hurt_a or 0) - dt * 1.1); H.hurt.modulate = C(.85, .05, .02, (BLOOD.on and .45 or 1) * max(H.hurt_a * .8, (not me.dead and r < .3) and (.35 + .2 * sin(H.t * 6)) or 0))
  set(H.dead, "visible", me.dead and not S.over); if me.dead then set(H.dt, "text", "Возрождение через " .. max(1, math.ceil(me.respawn))) end
  set(H.hint, "text", H.open and "" or P.focus and H.acct < 6 and (Y.on and "Держите когти: птица сама догонит цель и ударит" or "Держите левую кнопку мыши: птица сама догонит цель и ударит") or me.gold >= S.price(me, "all") and me.ups < UP.MAX * #UP and (prep or me.gold > 500 or me.dead) and (Y.on and "«Улучшить» тратит монеты на все характеристики" or "V — потратить монеты и улучшить всё") or "")
  set(H.help, "visible", prep and not H.open)
  -- окна
  if H.open == "shop" then H.st = (H.st or 0) - dt; if H.st <= 0 then H.st = .15; set(H.sg, "text", tostring(floor(me.gold)))
    for _, q in ipairs(H.si) do local lv = me.up[q.q.id]; local full = lv >= UP.MAX; local p = UP.price(lv); local ok = not full and me.gold >= p; set(q.now, "text", tostring(NOW[q.q.id](me))); for j, n in ipairs(q.pips) do set(n, "color", j <= lv and K.gold or C(.2, .22, .15, .9), j <= lv) end
      set(q.pr, "text", full and "ПРЕДЕЛ" or tostring(p)); set(q.pr, "font_color", full and K.green or ok and K.gold or K.red, full and 2 or ok and 1 or 3); set(q.bg, "texture", ok and "res://ui/panel_green.png" or "res://ui/slot.png") end end end
  local tab = (Input.is_action_pressed("board") or H.board_on) and not H.open ; set(H.board, "visible", tab and true or false)
  if tab then set(H.bt, "text", (two and M.points(1) .. " : " .. M.points(2) .. "     " or "") .. U.time(st - M.PREP)); H.fill_board() end
end
function H.order() local L = {}; for t = 1, S.NT do L[t] = t end; if S.NT > 2 then local d = {}; for t = 1, S.NT do d[t] = 0 end; for _, h in ipairs(S.heroes) do d[h.team] = d[h.team] + h.deaths end; table.sort(L, function(x, y) local p, q = M.points(x), M.points(y); if p ~= q then return p > q end; if d[x] ~= d[y] then return d[x] < d[y] end; return x < y end) end; return L end
function H.fill_board()
  for _, q in ipairs(H.br) do local h = q.h; set(q.lv, "text", tostring(h.lvl)); local v = {h.kills, h.deaths, h.assists, h.cs, floor(h.earned)}; for i = 1, 5 do set(q[i], "text", tostring(v[i])) end; for i, p in ipairs(UP) do local lv = h.up[p.id]; set(q.up[i], "text", lv > 0 and tostring(lv) or "·"); set(q.up[i], "font_color", lv > 4 and K.gold or lv > 0 and K.text or K.faint, lv > 4 and 2 or lv > 0 and 1 or 0) end end
  if S.NT > 2 then for i, t in ipairs(H.order()) do H.bg[t].position = V2(26, H.by + (i - 1) * H.bh) end end
end

---------------------------------------------------------------- итог боя
function H.finish(win_team, done, label)
  local me = H.me; H.toggle(nil); Input.set_mouse_mode(Input.MOUSE_MODE_VISIBLE); H.open = "end"; local win = win_team == me.team; local col = win and K.gold or K.red
  for _, n in ipairs(H.root:get_children()) do n.visible = false end
  local best, bs; for _, h in ipairs(S.heroes) do local s = h.kills * 3 + h.assists * 1.2 - h.deaths * 1.4 + h.herodmg / 2500 + (h.team == win_team and 4 or 0); if not bs or s > bs then best, bs = h, s end end
  local two, place = S.NT == 2, 1; for i, t in ipairs(H.order()) do if t == me.team then place = i end end; if win then place = 1 elseif not two then place = max(2, place) end
  local E = U.full(H.root); U.mk("ColorRect", E, {anchor = 9, color = C(.01, .03, .02, .62)}); U.label(E, win and "ПОБЕДА" or two and "ПОРАЖЕНИЕ" or place .. "-е МЕСТО", 0, 34, 1200, 92, 84, col, 1, 1); U.label(E, W.map.name .. "  ·  " .. U.time(S.t - M.PREP) .. "  ·  " .. (two and M.points(1) .. " : " .. M.points(2) or "победу взяли: " .. S.TEAM[win_team].name), 0, 124, 1200, 36, 24, K.text, 1, 1)
  local c = U.box(E, 60, 190, 410, 700); U.nine(c, "panel_light", 0, 0, 410, 700); U.label(c, "ЛУЧШАЯ ПТИЦА", 0, 18, 410, 40, 26, K.gold, 1); U.img(c, "glow.png", 10, 60, 390, 390, 0, a(best.def.color, .5)); U.img(c, "birds/" .. best.def.id .. ".png", 25, 76, 360, 360); U.label(c, best.name, 0, 440, 410, 46, 34, S.TEAM[best.team].col, 1); U.label(c, best.def.name, 0, 484, 410, 30, 21, K.dim, 1)
  U.label(c, best.kills .. " / " .. best.deaths .. " / " .. best.assists, 0, 530, 410, 54, 42, K.text, 1); U.label(c, "урон птицам " .. floor(best.herodmg), 0, 590, 410, 30, 20, K.dim, 1); U.label(c, "монет собрано " .. floor(best.earned), 0, 620, 410, 30, 20, K.dim, 1)
  H.board:reparent(E); H.board.anchor = 0; H.board.position = V2(500, 170); H.board.visible = true; H.fill_board()
  U.btn(E, label or "В ГЛАВНОЕ МЕНЮ", -60, -40, label and 470 or 380, 80, done, "leaf", 8, 28)
end
function H.free() Y.free(); H.board_on = nil; if H.root and is_instance_valid(H.root) then H.root:queue_free() end; H.root = nil; H.open = nil; H.acc = nil; H.gp = 0 end
return H
