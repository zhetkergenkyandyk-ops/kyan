-- Боевой экран: счёт сверху, радар слева, здоровье снизу слева, способности справа, лента побед — порядок как в CS2, фактура — кора и мох.
local BLOOD = require("res://scripts/blood.lua")
local U = require("res://scripts/ui.lua")
local S = require("res://scripts/sim.lua")
local W = require("res://scripts/world.lua")
local F = require("res://scripts/fx.lua")
local A = require("res://scripts/abilities.lua")
local P = require("res://scripts/player.lua")
local M = require("res://scripts/match.lua")
local ITEMS = require("res://scripts/items.lua")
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
  for i = 1, 26 do local c = U.box(H.world, 0, 0, 120, 34); c.visible = false; H.plates[i] = {c = c, n = U.label(c, "", -40, 0, 200, 20, 16, K.text, 1), b = U.bar(c, 0, 22, 120, 8, K.green), s = U.bar(c, 0, 22, 120, 3, C(1, 1, 1, .85), 0, K.none)} end
  H.numpool = {}; for i = 1, 26 do local l = U.label(H.world, "", 0, 0, 160, 40, 24, K.text, 1); l.visible = false; H.numpool[i] = l end
  -- счёт
  local T = U.box(R, 0, 8, 1010, 96, 1); H.top = {}
  U.nine(T, "panel", 405, 0, 200, 84); H.clock = U.label(T, "0:00", 405, 4, 200, 44, 34, K.text, 1); H.phase = U.label(T, "", 405, 52, 200, 24, 15, K.dim, 1)
  H.sc = {U.label(T, "0", 408, 44, 56, 36, 32, S.TEAM[1].col, 1), U.label(T, "0", 546, 44, 56, 36, 32, S.TEAM[2].col, 1)}
  for i, h in ipairs(S.heroes) do local k = h.slot; local x = h.team == 1 and (k - 1) * 80 + 2 or 612 + (k - 1) * 80; local c = U.box(T, x, 0, 76, 92); local col = S.TEAM[h.team].col
    U.panel(c, 0, 0, 76, 76, C(col.r * .28, col.g * .28, col.b * .28, .85), 10, h == me and C(1, .95, .7) or a(col, .75), h == me and 3 or 1.5); local im = U.img(c, "birds/" .. h.def.id .. ".png", 4, 4, 68, 68); if h.team == 2 then im.flip_h = true end
    H.top[i] = {h = h, im = im, b = U.bar(c, 0, 79, 76, 8, h.team == me.team and K.green or K.red), lv = U.label(c, "1", 50, 54, 24, 20, 16, K.gold, 2), dt = U.label(c, "", 0, 14, 76, 46, 32, K.text, 1)} end
  -- радар
  local r = U.box(R, 20, 20, 296, 296); H.radar = r; U.nine(r, "panel", 0, 0, 296, 296); U.img(r, "map_" .. W.id .. ".png", 9, 9, 278, 278, 0, C(.72, .74, .70, .97), 0); H.dots = {}
  for i = 1, 90 do local d = U.img(r, "dot.png", 0, 0, 8, 8); d.visible = false; H.dots[i] = d end
  H.arrow = U.img(r, "arrows/0.png", 0, 0, 26, 26); H.info = U.label(R, "", 24, 322, 290, 24, 17, K.dim); H.info2 = U.label(R, "", 24, 346, 290, 24, 17, K.dim)
  -- птица и здоровье
  local B = U.box(R, 24, -24, 640, 190, 6); U.nine(B, "panel", 0, 24, 560, 166); U.img(B, "birds/" .. me.def.id .. ".png", 6, 28, 158, 158); H.lv = U.label(B, "1", 118, 150, 44, 32, 28, K.gold, 1); H.xp = U.bar(B, 14, 182, 146, 5, K.gold)
  H.hp = U.label(B, "600", 172, 32, 120, 54, 46, K.text); H.hpm = U.label(B, "", 290, 48, 130, 30, 20, K.dim); H.hpb = U.bar(B, 172, 88, 374, 20, K.green); H.shb = U.bar(B, 172, 88, 374, 7, C(1, .93, .7, .9), 0, K.none)
  U.img(B, "glyph/shield.png", 430, 44, 28, 28, 0, K.dim); H.arm = U.label(B, "3", 462, 42, 80, 32, 24, K.text)
  H.stb = U.bar(B, 172, 122, 374, 18, C(1, .82, .32)); H.stl = U.label(B, "", 172, 144, 374, 24, 17, C(1, .88, .55))
  H.stats = {}; for i = 1, 9 do local c = U.box(B, 4 + (i - 1) * 46, -24, 42, 42); c.visible = false; U.nine(c, "slot", 0, 0, 42, 42); H.stats[i] = {c = c, g = U.img(c, "glyph/star.png", 6, 4, 30, 30), t = U.label(c, "", 0, 24, 40, 18, 13, K.text, 2)} end
  -- снаряжение
  local I = U.box(R, 0, -24, 520, 74, 7); H.slots = {}
  for i = 1, 7 do local c = U.box(I, (i - 1) * 74 + (i == 7 and 6 or 0), 0, 68, 68); U.nine(c, "slot", 0, 0, 68, 68); H.slots[i] = {im = U.img(c, "icons/item_seeds.png", 5, 5, 58, 58), t = i == 7 and U.label(c, "0", 24, 42, 40, 24, 20, K.gold, 2) or nil}; if i == 7 then U.label(c, "F", 6, 2, 30, 20, 16, K.text) end; if i < 7 then H.slots[i].im.visible = false end end
  -- способности и зёрна
  local Q = U.box(R, -24, -24, 440, 200, 8); H.ab = {}
  U.nine(Q, "slot", 262, -46, 178, 56); H.gold = U.label(Q, "600", 0, -42, 384, 48, 34, K.gold, 2); U.img(Q, "glyph/seed.png", 392, -36, 36, 36, 0, K.gold);
  for i, s in ipairs({"q", "e"}) do local x = 176 + (i - 1) * 134; local c = U.box(Q, x, 60, 128, 140); local d = me.def[s]; U.nine(c, "panel", 0, 0, 128, 128); local im = U.img(c, "icons/" .. me.def.id .. "_" .. s .. ".png", 10, 10, 108, 108); local cd = U.rect(c, 10, 10, 108, 108, C(.02, .04, .02, .72)); local t = U.label(c, "", 10, 34, 108, 60, 46, K.text, 1)
    U.panel(c, 4, 4, 34, 34, C(.05, .08, .05, .9), 8, K.line, 1); U.label(c, s == "q" and "Q" or "E", 4, 4, 34, 34, 22, K.text, 1); local pips = {}; for j = 1, 4 do pips[j] = U.panel(c, 22 + (j - 1) * 22, 117, 18, 6, C(.2, .22, .15, .9), 3) end
    local up = U.box(c, 34, -40, 60, 40); U.nine(up, "panel_green", 0, 0, 60, 38); U.label(up, "+ [" .. i .. "]", 0, 0, 60, 36, 19, K.text, 1); up.visible = false; U.label(c, tostring(d.cost), 80, 92, 36, 22, 17, C(1, .86, .42), 2)
    H.ab[s] = {im = im, cd = cd, t = t, pips = pips, up = up, c = c} end
  local at = U.box(Q, 66, 90, 98, 98); U.nine(at, "slot", 0, 0, 98, 98); U.img(at, "glyph/claw.png", 18, 14, 62, 62, 0, C(.95, .92, .8)); H.acd = U.rect(at, 6, 6, 86, 86, C(.02, .04, .02, .6)); U.label(at, "ЛКМ", 0, 74, 98, 20, 14, K.dim, 1)
  -- прицел и цель
  H.mark = U.box(R, 0, 0, 100, 100); H.mark.visible = false; H.marki = U.img(H.mark, "target.png", 0, 0, 100, 100, 0, K.red, 0); H.markt = U.label(H.mark, "", -60, 100, 220, 26, 18, K.text, 1)
  H.dirs = {}; for i = 1, 4 do local d = U.img(R, "arrows/0.png", 0, 0, 54, 54, 4, C(1, .2, .12, 0)); d.visible = false; H.dirs[i] = {n = d, t = 0} end
  H.cross = U.img(R, "cross.png", 0, 0, 58, 58, 4, C(1, 1, .9, .9)); H.hitm = U.img(R, "ring.png", 0, 0, 40, 40, 4, C(1, 1, 1, 0))
  local G = U.box(R, 0, 122, 380, 62, 1); H.tg = G; G.visible = false; U.nine(G, "panel", 0, 0, 380, 62); H.tgn = U.label(G, "", 14, 4, 352, 28, 20, K.text, 1); H.tgb = U.bar(G, 16, 36, 348, 14, K.red); H.tgh = U.label(G, "", 16, 32, 348, 20, 14, K.text, 1)
  H.msg = U.label(R, "", 0, 170, 900, 34, 24, K.text, 1, 4); H.big = U.label(R, "", 0, -210, 1200, 70, 54, K.gold, 1, 4); H.sub = U.label(R, "", 0, -156, 1200, 36, 24, K.text, 1, 4); H.hint = U.label(R, "", 0, -112, 1100, 30, 20, K.dim, 1, 7)
  H.feedbox = U.box(R, -20, 112, 440, 330, 2); H.rows = {}
  for i = 1, 6 do local c = U.box(H.feedbox, 0, (i - 1) * 52, 440, 48); c.visible = false; H.rows[i] = {c = c, bg = U.nine(c, "slot", 0, 0, 440, 48), p1 = U.img(c, "dot.png", 8, 4, 40, 40), n1 = U.label(c, "", 50, 8, 130, 32, 17), g = U.img(c, "glyph/claw.png", 204, 8, 32, 32, 0, K.text), n2 = U.label(c, "", 262, 8, 130, 32, 17, K.text, 2), p2 = U.img(c, "dot.png", 392, 4, 40, 40)}; H.rows[i].p2.flip_h = true end
  -- смерть
  H.dead = U.box(R, 0, 150, 620, 120, 4); H.dead.visible = false; U.nine(H.dead, "panel", 0, 0, 620, 120); H.dp = U.img(H.dead, "dot.png", 12, 10, 100, 100); H.dn = U.label(H.dead, "", 124, 14, 480, 34, 24, K.text); H.dt = U.label(H.dead, "", 124, 50, 480, 54, 32, K.gold)
  H.help = U.box(R, 20, 380, 490, 474); U.nine(H.help, "panel", 0, 0, 490, 474); H.keylist(H.help, 24, 14)
  H.build_shop(R, me); H.build_board(R, me); H.build_menu(R)
  H.t, H.acct, H.tw = 0, 0, nil; H.wire(me)
end

---------------------------------------------------------------- магазин
local CAT = {"КОГТИ", "ПЕРО", "КРЫЛО", "ЧАРЫ"}; local CATD = {"атака", "защита", "полёт", "способности"}
function H.build_shop(R, me)
  local c = U.box(R, 0, -10, 1320, 800, 4); H.shop = c; c.visible = false; U.nine(c, "panel", 0, 0, 1320, 800)
  U.label(c, "СНАРЯЖЕНИЕ", 34, 16, 500, 50, 36); H.sg = U.label(c, "", 800, 16, 440, 50, 34, K.gold, 2); U.img(c, "glyph/seed.png", 1246, 24, 36, 36, 0, K.gold); H.sw = U.label(c, "", 420, 22, 460, 40, 19, K.dim)
  H.si = {}; local row = {0, 0, 0, 0}
  for k = 1, 4 do local x = 30 + (k - 1) * 318; U.label(c, CAT[k], x, 78, 200, 34, 24, K.gold); U.label(c, CATD[k], x + 120, 82, 170, 30, 17, K.faint, 2); U.rect(c, x, 114, 300, 2, K.line) end
  for _, it in ipairs(ITEMS) do local k = it.cat; local y = 126 + row[k] * 102; row[k] = row[k] + 1; local x = 30 + (k - 1) * 318; local b = U.box(c, x, y, 304, 96); local bg = U.nine(b, "slot", 0, 0, 304, 96); U.img(b, "icons/item_" .. it.id .. ".png", 10, 12, 72, 72)
    U.label(b, it.name, 92, 8, 206, 26, 18); U.text(b, it.desc, 92, 34, 206, 40, 13, K.dim); local pr = U.label(b, tostring(it.price), 92, 68, 200, 24, 19, K.gold, 2); local own = U.img(b, "glyph/check.png", 262, 8, 28, 28, 0, K.green); own.visible = false
    U.hot(b, 0, 0, 304, 96, function() if not H.can_shop() then F.ui("error", .5); H.say("Покупать можно только у гнезда", K.red); return end; local ok, why = S.buy(me, it.id); if ok then F.ui("buy", .6) else F.ui("error", .5); H.say(why, K.red) end end)
    H.si[#H.si + 1] = {it = it, b = b, pr = pr, own = own, bg = bg} end
  U.label(c, "В КОГТЯХ — нажмите, чтобы продать за 60 %", 34, 668, 700, 28, 17, K.faint); H.own = {}
  for i = 1, 6 do local b = U.box(c, 34 + (i - 1) * 92, 700, 84, 84); U.nine(b, "slot", 0, 0, 84, 84); local im = U.img(b, "icons/item_claws.png", 6, 6, 72, 72); im.visible = false; U.hot(b, 0, 0, 84, 84, function() if me.items[i] and H.can_shop() then S.sell(me, i); F.ui("coin", .6) end end); H.own[i] = im end
  U.btn(c, "ГОТОВО  [B]", 1040, 714, 250, 62, function() H.toggle(nil) end, "leaf")
end
function H.can_shop() return H.me.dead or S.home(H.me) end

---------------------------------------------------------------- таблица
function H.build_board(R, me)
  local c = U.box(R, 0, 10, 1360, 760, 4); H.board = c; c.visible = false; U.nine(c, "panel", 0, 0, 1360, 760); U.label(c, W.map.name, 34, 14, 700, 44, 30); H.bt = U.label(c, "", 900, 14, 426, 44, 30, K.gold, 2); H.br = {}
  local X = {700, 762, 824, 890, 960}; local N = {"ПОЙМАЛ", "ПАЛ", "ПОМОЩЬ", "СТАЯ", "ЗЁРНА"}
  for t = 1, 2 do local y = 64 + (t - 1) * 346; local col = S.TEAM[t].col; U.rect(c, 26, y, 1308, 34, a(col, .22)); U.label(c, "СТАЯ «" .. S.TEAM[t].name .. "»", 40, y, 400, 34, 20, col); for i = 1, 5 do U.label(c, N[i], X[i] - 24, y, 100, 34, 13, K.dim, 1) end; U.label(c, "СНАРЯЖЕНИЕ", 1066, y, 260, 34, 13, K.dim)
    for k = 1, 5 do local h = S.heroes[(t - 1) * 5 + k]; local r = U.box(c, 26, y + 38 + (k - 1) * 60, 1308, 56); U.rect(r, 0, 0, 1308, 56, h == me and C(1, .85, .4, .16) or C(0, 0, 0, .22)); U.img(r, "birds/" .. h.def.id .. ".png", 6, 2, 52, 52); U.label(r, h.name, 70, 2, 250, 28, 20, h == me and K.gold or K.text); U.label(r, h.def.name .. " · " .. h.def.role, 70, 28, 340, 24, 15, K.dim)
      U.img(r, "icons/" .. h.def.id .. "_q.png", 430, 6, 44, 44); U.img(r, "icons/" .. h.def.id .. "_e.png", 480, 6, 44, 44); local q = {h = h, lv = U.label(r, "1", 560, 6, 70, 44, 26, K.gold, 1), it = {}}; for i = 1, 5 do q[i] = U.label(r, "0", X[i] - 50, 6, 100, 44, 23, K.text, 1) end; for i = 1, 6 do q.it[i] = U.img(r, "icons/item_claws.png", 1040 + (i - 1) * 43, 8, 40, 40); q.it[i].visible = false end; H.br[#H.br + 1] = q end
  end
end

function H.build_menu(R)
  local c = U.box(R, 0, 0, 460, 460, 4); H.menu = c; c.visible = false; U.nine(c, "panel", 0, 0, 460, 460); U.label(c, "ПРИВАЛ", 0, 20, 460, 50, 36, K.text, 1)
  U.btn(c, "ПРОДОЛЖИТЬ", 50, 96, 360, 66, function() H.toggle(nil) end, "leaf"); U.btn(c, "УПРАВЛЕНИЕ", 50, 176, 360, 66, function() H.keys.visible = not H.keys.visible end); U.btn(c, "ПОКИНУТЬ БОЙ", 50, 256, 360, 66, function() H.leave() end); U.text(c, "Бой продолжается: стаи не ждут.", 50, 350, 360, 60, 18, K.dim)
  local k = U.box(c, 480, 0, 560, 460); H.keys = k; k.visible = false; U.nine(k, "panel", 0, 0, 560, 460); H.keylist(k, 30, 20)
end
H.KEYS = {{"Мышь", "взгляд и прицел"}, {"W A S D", "полёт"}, {"Пробел / Ctrl", "выше / ниже"}, {"Shift", "быстрый полёт"}, {"ЛКМ (держать)", "птица сама бросается на цель"}, {"Колесо нажать, R", "захват цели камерой"}, {"Q, E", "суперспособности"}, {"1, 2", "усилить способность"}, {"F", "съесть семена (лечение)"}, {"B", "снаряжение у гнезда"}, {"Tab", "таблица боя"}, {"Колесо", "камера ближе / дальше"}, {"Esc", "привал"}}
function H.keylist(c, x, y) for i, k in ipairs(H.KEYS) do U.label(c, k[1], x, y + (i - 1) * 34, 180, 30, 18, K.gold); U.label(c, k[2], x + 180, y + (i - 1) * 34, 320, 30, 19, K.text) end end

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
  local on = S.on; local et = 3 - me.team
  on.hit = function(u, src, d, o) local h = src and (src.owner or src); if h == me then H.acct = H.acct + 1; H.acc = H.acc or {}; local q = H.acc[u]; if o.crit or o.big or not q then if q then number(u, tostring(floor(q[1] + .5)), K.text, 24) end; H.acc[u] = {d, .12, o.crit, o.big} else q[1] = q[1] + d end; H.hitt = 1; if not o.burn then F.ui("hover", .25, 1.6) end
    elseif u == me and d > 1 then if src and src ~= me and not o.burn then local w = H.dirs[1]; for _, q in ipairs(H.dirs) do if q.src == src then w = q break end; if q.t < w.t then w = q end end; w.src, w.t = src, 1.3 end; H.hurt_a = min(1, (H.hurt_a or 0) + d / me.maxhp * 2.6 + .08); H.bs = min(1, (H.bs or 0) + d / me.maxhp * 2.2); if d > me.maxhp * .08 then P.shake(.35) end end end
  on.heal = function(u, v) if u == me and v > 12 then number(u, "+" .. floor(v), K.green, 22) end end
  on.miss = function(u, src) if src == me or u == me then number(u, "мимо", K.dim, 20) end end
  on.gold = function(h, n) if h == me and n >= 5 then H.gp = (H.gp or 0) + n; H.gpt = 1.4 end end
  on.level = function(h) if h == me then H.announce("УРОВЕНЬ " .. h.lvl, h.points > 0 and "Клавиши 1 и 2 усиливают способности" or "", K.gold) end end
  on.deny = function(why) H.say(why, K.red); F.ui("error", .4) end
  on.say = function(u, t) if u == me then H.say(t, K.gold) end end
  on.status = function(u, n, t) if u == me and STNAME[n] then H.say(STNAME[n], K.red); H.msg_t = t; F.ui("debuff", .4); P.shake(.3) end end
  on.shake = function(u, v) local d = S.dist(u, me); if d < 40 then P.shake(v * (1 - d / 40)) end end
  on.crash = function(u, d) if u == me then P.shake(.8); H.say("Удар о препятствие: −" .. floor(d), K.red) end end
  on.turn = function(u, x, y, z) if u == me then P.yaw, P.pitch = math.atan(-x, -z), math.asin(max(-1, min(1, y))) end end
  on.rune = function(h, k) if h.team == me.team then H.say(h == me and k[2] or h.name .. ": " .. k[2], k[3]); H.msg_t = 3 end end
  on.start = function() H.announce("В НЕБО!", "Стаи вылетели к чужим гнёздам", K.gold, "horn") end
  on.boss_up = function(b) H.announce("АРГЕНТАВИС ПРОСНУЛСЯ", "Древний великан кружит в центре. Победа даёт силу всей стае", C(1, .62, .32), "call_boss") end
  on.boss = function(u, t) H.row({name = "Стая «" .. S.TEAM[t].name .. "»", kind = "tower"}, u, "crown", S.TEAM[t].col, K.text); H.announce(t == me.team and "АРГЕНТАВИС ПОВЕРЖЕН" or "ВРАГ СВАЛИЛ АРГЕНТАВИСА", "+20 % урона и броня на 100 секунд", S.TEAM[t].col, t == me.team and "level" or "debuff") end
  on.tower = function(u, k) local mine = u.team == me.team; H.row(k or {name = "Стая", kind = "creep"}, u, "nest", S.TEAM[3 - u.team].col, S.TEAM[u.team].col); H.announce(mine and "НАША ВЫШКА ПАЛА" or "ВЫШКА ВРАГА РАЗРУШЕНА", u.name, mine and K.red or K.green, mine and "debuff" or "level") end
  on.kill = function(u, k, help)
    H.row(k or {name = "Стихия", kind = "creep"}, u, k and k.hero and "claw" or "nest", k and S.TEAM[k.team].col or K.dim, S.TEAM[u.team].col, k == me or u == me)
    if k == me then F.ui("kill", .8); local m = k.multi; H.announce(m >= 5 and "ГРОЗА НЕБЕС!" or m == 4 and "ЧЕТЫРЕ ПОДРЯД!" or m == 3 and "ТРОЙНАЯ ДОБЫЧА!" or m == 2 and "ДВОЙНАЯ ДОБЫЧА!" or "ПОЙМАН: " .. u.name, u.def.name .. "  ·  +" .. (210 + u.lvl * 14) .. " зёрен", K.gold)
    else for _, h in ipairs(help or {}) do if h == me then H.say("Помощь: " .. u.name .. " пойман", K.green) end end end
    if u == me then H.killer = k; set(H.dp, "texture", "res://ui/" .. (k and pic(k) or "glyph/skull.png")); H.dn.text = k and ("Вас поймал " .. name(k) .. (k.def and " — " .. k.def.name or "")) or "Вы разбились" end end
  on.cast = function(u, s) if u == me then H.say(u.def[s].name, u.def.color); H.msg_t = 1 end end
  on.over = function(t) H.big_t = 0; H.banner_q = {}; H.announce(t == me.team and "ПОБЕДА!" or "ПОРАЖЕНИЕ", t == me.team and "Гнездо врага разорено" or "Наше гнездо пало", t == me.team and K.gold or K.red, t == me.team and "victory" or "defeat") end
  on.thermal = function() H.say("Восходящий поток: скорость и силы", C(1, .97, .8)) end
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
  local me, st = H.me, S.t; H.t = H.t + dt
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
        set(p.n, "font_color", foe and (u.team == 3 and C(.9, .9, .6) or C(1, .62, .52)) or C(.75, 1, .7), foe and u.team or 0); set(p.b, "fill_color", foe and (u.team == 3 and C(.85, .8, .3) or K.red) or K.green, foe and u.team or 0)
        set(p.b, "value", floor(u.hp / u.maxhp * 1000) / 10); set(p.b, "position", V2(big and 0 or 26, 22), big); set(p.b, "size", V2(big and 120 or 68, big and 8 or 5), big); local sh = u.st.shield and min(100, u.st.shield.v / u.maxhp * 100) or 0; set(p.s, "value", floor(sh)) end end
    set(p.c, "visible", vis) end
  -- числа урона
  if H.acc then for u, q in pairs(H.acc) do q[2] = q[2] - dt; if q[2] <= 0 then H.acc[u] = nil; if q[1] >= 1 then number(u, tostring(floor(q[1] + .5)), q[3] and C(1, .55, .15) or q[4] and C(1, .85, .4) or K.text, q[3] and 34 or q[4] and 32 or 24) end end end end
  for i = #H.nums, 1, -1 do local n = H.nums[i]; n.t = n.t + dt; local w = V(n.x, n.y + n.t * 1.8, n.z)
    if n.t > .9 or cam:is_position_behind(w) then n.l.visible = false; H.numpool[#H.numpool + 1] = n.l; table.remove(H.nums, i) else local s = cam:unproject_position(w); n.l.position = V2(s.x / k - 80, s.y / k - 20); n.l.modulate = C(1, 1, 1, min(1, (.9 - n.t) * 3)) end end
  -- счёт
  local prep = M.phase == "prep"; set(H.clock, "text", U.time(prep and M.next - st or st - M.PREP)); set(H.phase, "text", prep and "ЗАКУПКА" or ""); for t = 1, 2 do set(H.sc[t], "text", tostring(S.score[t])) end
  for _, q in ipairs(H.top) do local h = q.h; set(q.b, "value", h.dead and 0 or floor(h.hp / h.maxhp * 100)); set(q.lv, "text", tostring(h.lvl)); set(q.dt, "text", h.dead and tostring(max(1, math.ceil(h.respawn))) or ""); set(q.im, "modulate", h.dead and C(.25, .27, .25, .8) or C(1, 1, 1, 1), h.dead) end
  -- радар
  H.rt = (H.rt or 0) - dt
  if H.rt <= 0 then H.rt = .1; local n = 0; local function dot(x, z, s, col, tag, tex) n = n + 1; local d = H.dots[n]; if not d then return end; set(d, "texture", "res://ui/" .. (tex or "dot.png")); d.position = V2(9 + (x + 290) / 580 * 278 - s / 2, 9 + (z + 290) / 580 * 278 - s / 2); set(d, "size", V2(s, s), s); set(d, "modulate", col, tag); set(d, "visible", true) end
    for _, r in ipairs(S.runes) do if r.on then dot(r.x, r.z, 16, r.kind[3], r.kind[1], "glyph/star.png") end end
    if S.boss and not S.boss.dead then dot(S.boss.x, S.boss.z, 24, C(1, .6, .3), "boss", "glyph/skull.png") end
    for _, u in ipairs(S.units) do if not u.dead and u ~= me then local c = u.team == me.team and K.green or K.red; local tg = u.team == me.team and "a" or "e"
      if S.struct(u) then dot(u.x, u.z, u.kind == "nest" and 26 or 17, u.locked and a(c, .55) or c, tg .. tostring(u.locked), u.kind == "nest" and "glyph/nest.png" or "glyph/tower.png")
      elseif u.hero then if seen_radar(u, me) then dot(u.x, u.z, 24, u.team == me.team and C(1, 1, 1, 1) or C(1, .62, .55, 1), tg .. "h", "birds/" .. u.def.id .. ".png"); dot(u.x, u.z + 9, 6, c, tg) end
      elseif u.kind == "creep" and (u.team == me.team or (u.id + floor(H.t)) % 1 == 0) then if u.team == me.team or S.dist(u, me) < 90 or u.focus then dot(u.x, u.z, 6, a(c, .9), tg .. "c") end end end end
    for i = n + 1, #H.dots do set(H.dots[i], "visible", false) end
    set(H.info, "text", W.map.name); set(H.info2, "text", S.boss and not S.boss.dead and "Аргентавис в небе" or "Аргентавис через " .. U.time(M.boss_t - st)) end
  H.arrow.position = V2(9 + (me.x + 290) / 580 * 278 - 13, 9 + (me.z + 290) / 580 * 278 - 13); set(H.arrow, "texture", "res://ui/arrows/" .. floor((-P.yaw / (2 * pi) * 24) % 24 + .5) % 24 .. ".png")
  -- здоровье
  set(H.hp, "text", tostring(math.ceil(me.hp))); set(H.hpm, "text", "/ " .. floor(me.maxhp)); local r = me.hp / me.maxhp; set(H.hpb, "value", floor(r * 200) / 2); set(H.hpb, "fill_color", r > .5 and K.green or r > .25 and C(1, .75, .25) or K.red, r > .5 and 1 or r > .25 and 2 or 3); set(H.shb, "value", me.st.shield and min(100, floor(me.st.shield.v / me.maxhp * 100)) or 0)
  set(H.arm, "text", tostring(floor(me.armor + (me.st.armor and me.st.armor.v or 0) - (me.st.weak and me.st.weak.v or 0)))); set(H.stl, "text", (me.tired and "УСТАЛОСТЬ  " or "ВЫНОСЛИВОСТЬ  ") .. floor(me.stam) .. " / " .. floor(me.maxstam)); set(H.stb, "value", floor(me.stam / me.maxstam * 200) / 2); set(H.stb, "fill_color", me.tired and K.red or C(1, .82, .32), me.tired)
  set(H.lv, "text", tostring(me.lvl)); set(H.xp, "value", me.lvl >= S.MAXLV and 100 or floor(me.xp / S.need(me.lvl) * 100))
  local n = 0; for s, d in pairs(STAT) do local q = me.st[s]; if q and n < 9 then n = n + 1; local w = H.stats[n]; set(w.c, "visible", true); set(w.g, "texture", "res://ui/glyph/" .. d[1] .. ".png"); set(w.g, "modulate", d[2], s); set(w.t, "text", q.t > 60 and "" or tostring(math.ceil(q.t))) end end; for i = n + 1, 9 do set(H.stats[i].c, "visible", false) end
  -- предметы, зёрна, способности
  for i = 1, 6 do local id = me.items[i]; set(H.slots[i].im, "visible", id ~= nil); if id then set(H.slots[i].im, "texture", "res://ui/icons/item_" .. id .. ".png") end end; set(H.slots[7].t, "text", tostring(me.seeds)); set(H.slots[7].im, "modulate", me.seeds > 0 and C(1, 1, 1, 1) or C(.35, .35, .35, .8), me.seeds > 0)
  if H.gpt then H.gpt = H.gpt - dt; if H.gpt <= 0 then H.gpt, H.gp = nil, 0 end end; set(H.gold, "text", (H.gpt and "+" .. floor(H.gp) .. "   " or "") .. floor(me.gold))
  for s, q in pairs(H.ab) do local b = me.ab[s]; local d = me.def[s]; local rate = 1 - me.cdr; local fr = b.lv == 0 and 1 or b.cd / d.cd; set(q.cd, "visible", b.lv == 0 or b.cd > 0); if b.cd > 0 then q.cd.size = V2(108, 108 * min(1, fr)); q.cd.position = V2(10, 10 + 108 * (1 - min(1, fr))) elseif b.lv == 0 then set(q.cd, "size", V2(108, 108), "full"); q.cd.position = V2(10, 10) end
    set(q.t, "text", b.cd > 0 and (b.cd * rate > 1 and tostring(math.ceil(b.cd * rate)) or string.format("%.1f", b.cd * rate)) or ""); set(q.im, "modulate", me.stam < d.cost and C(.55, .45, .32, 1) or C(1, 1, 1, 1), me.stam < d.cost)
    for i = 1, 4 do set(q.pips[i], "color", i <= b.lv and K.gold or C(.2, .22, .15, .9), i <= b.lv) end; set(q.up, "visible", S.can_learn(me, s)) end
  local ac = max(0, min(1, me.acd / max(me.atk, .01))); H.acd.size = V2(86, 86 * ac); H.acd.position = V2(6, 6 + 86 * (1 - ac))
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
  set(H.hint, "text", H.open and "" or me.points > 0 and (S.can_learn(me, "q") or S.can_learn(me, "e")) and "Усилить способность: 1 — «" .. me.def.q.name .. "», 2 — «" .. me.def.e.name .. "»" or P.focus and H.acct < 6 and "Держите левую кнопку мыши: птица сама догонит цель и ударит" or H.can_shop() and (prep or me.gold > 450) and "B — снаряжение" or "")
  set(H.help, "visible", prep and not H.open)
  -- окна
  if H.open == "shop" then H.st = (H.st or 0) - dt; if H.st <= 0 then H.st = .15; set(H.sg, "text", tostring(floor(me.gold))); local can = H.can_shop(); set(H.sw, "text", can and "Вы у гнезда — покупайте" or "Вернитесь к гнезду, чтобы покупать"); set(H.sw, "font_color", can and K.green or K.red, can)
    for _, q in ipairs(H.si) do local own = false; for _, id in ipairs(me.items) do if id == q.it.id then own = true end end; set(q.own, "visible", own); local ok = me.gold >= q.it.price and not own; set(q.pr, "font_color", ok and K.gold or own and K.green or K.red, ok and 1 or own and 2 or 3); set(q.b, "modulate", (ok and can or own) and C(1, 1, 1, 1) or C(.62, .62, .62, 1), ok and can or own) end
    for i = 1, 6 do local id = me.items[i]; set(H.own[i], "visible", id ~= nil); if id then set(H.own[i], "texture", "res://ui/icons/item_" .. id .. ".png") end end end end
  local tab = Input.is_action_pressed("board") and not H.open ; set(H.board, "visible", tab and true or false)
  if tab then set(H.bt, "text", S.score[1] .. " : " .. S.score[2] .. "     " .. U.time(st - M.PREP)); H.fill_board() end
end
function H.fill_board() for _, q in ipairs(H.br) do local h = q.h; set(q.lv, "text", tostring(h.lvl)); local v = {h.kills, h.deaths, h.assists, h.cs, floor(h.earned)}; for i = 1, 5 do set(q[i], "text", tostring(v[i])) end; for i = 1, 6 do local id = h.items[i]; set(q.it[i], "visible", id ~= nil); if id then set(q.it[i], "texture", "res://ui/icons/item_" .. id .. ".png") end end end end

---------------------------------------------------------------- итог боя
function H.finish(win_team, done)
  local me = H.me; H.toggle(nil); Input.set_mouse_mode(Input.MOUSE_MODE_VISIBLE); H.open = "end"; local win = win_team == me.team; local col = win and K.gold or K.red
  for _, n in ipairs(H.root:get_children()) do n.visible = false end
  local best, bs; for _, h in ipairs(S.heroes) do local s = h.kills * 3 + h.assists * 1.2 - h.deaths * 1.4 + h.herodmg / 2500 + (h.team == win_team and 4 or 0); if not bs or s > bs then best, bs = h, s end end
  local E = U.full(H.root); U.mk("ColorRect", E, {anchor = 9, color = C(.01, .03, .02, .62)}); U.label(E, win and "ПОБЕДА" or "ПОРАЖЕНИЕ", 0, 34, 1200, 92, 84, col, 1, 1); U.label(E, W.map.name .. "  ·  " .. U.time(S.t - M.PREP) .. "  ·  " .. S.score[1] .. " : " .. S.score[2], 0, 124, 1200, 36, 24, K.text, 1, 1)
  local c = U.box(E, 60, 190, 410, 700); U.nine(c, "panel_light", 0, 0, 410, 700); U.label(c, "ЛУЧШАЯ ПТИЦА", 0, 18, 410, 40, 26, K.gold, 1); U.img(c, "glow.png", 10, 60, 390, 390, 0, a(best.def.color, .5)); U.img(c, "birds/" .. best.def.id .. ".png", 25, 76, 360, 360); U.label(c, best.name, 0, 440, 410, 46, 34, S.TEAM[best.team].col, 1); U.label(c, best.def.name, 0, 484, 410, 30, 21, K.dim, 1)
  U.label(c, best.kills .. " / " .. best.deaths .. " / " .. best.assists, 0, 530, 410, 54, 42, K.text, 1); U.label(c, "урон птицам " .. floor(best.herodmg), 0, 590, 410, 30, 20, K.dim, 1); U.label(c, "зёрен собрано " .. floor(best.earned), 0, 620, 410, 30, 20, K.dim, 1)
  H.board:reparent(E); H.board.anchor = 0; H.board.position = V2(500, 170); H.board.visible = true; H.fill_board()
  U.btn(E, "В ГЛАВНОЕ МЕНЮ", -60, -40, 380, 80, done, "leaf", 8, 28)
end
function H.free() if H.root and is_instance_valid(H.root) then H.root:queue_free() end; H.root = nil; H.open = nil; H.acc = nil; H.gp = 0 end
return H
