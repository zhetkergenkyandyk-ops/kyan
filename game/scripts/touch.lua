-- Управление пальцами: слева рычаг, справа взгляд и кнопки. Работает на телефонах и планшетах; на компьютере этого файла как будто нет.
local U = require("res://scripts/ui.lua")
local S = require("res://scripts/sim.lua")
local P = require("res://scripts/player.lua")
local F = require("res://scripts/fx.lua")
local Y = {on = Input.has_touch and Input.has_touch() or false}
local V2, C, K = Vector2, Color, U.col
local max, min, sqrt = math.max, math.min, math.sqrt
local R = 125                                                                            -- радиус рычага; ниже места кнопок: отступ от правого нижнего угла и радиус
local SPOT = {attack = {-205, -205, 108}, ab1 = {-425, -150, 80}, ab2 = {-392, -345, 80}, lock = {-205, -412, 62}, boost = {-590, -108, 62}, up = {-72, -430, 56}, down = {-72, -306, 56}}
local pad = {x = 0, y = 0, dx = 0, dy = 0, hold = {}, just = {}}

local function disc(parent, x, y, r, a, icon, z, col)                                       -- круглая кнопка: тёмный круг с тонким ободком и знаком
  local c = U.box(parent, x, y, r * 2, r * 2, a); local bg = U.panel(c, 0, 0, r * 2, r * 2, C(.04, .07, .04, .55), r, C(.85, .90, .62, .55), 3)
  local im = icon and U.img(c, icon, r - z / 2, r - z / 2, z, z, 0, col or C(.95, .92, .8, .95)); return {c = c, bg = bg, im = im, r = r}
end

-- вместо клавиатурной части экрана боя
function Y.build(H, root, me)
  Y.H, Y.me = H, me; P.pad = pad; pad.x, pad.y, pad.hold, pad.just = 0, 0, {}, {}; Y.joy, Y.look, Y.own, Y.b, Y.sprint = nil, nil, {}, {}, false; Y.root = U.full(root); local T = Y.root
  for k, q in pairs(SPOT) do local r = q[3]; local s = me.def[k == "ab1" and "q" or "e"]
    if k == "ab1" or k == "ab2" then local id = k == "ab1" and "q" or "e"; local z = H.abz; local b = disc(T, q[1] + r, q[2] + r, r, 8); b.im = U.img(b.c, "icons/" .. me.def.id .. "_" .. id .. ".png", r - z / 2, r - z / 2, z, z); local cd = U.rect(b.c, r - z / 2, r - z / 2, z, z, C(.02, .04, .02, .72)); b.w = U.box(b.c, 0, 0, r * 2, r * 2)
      H.ab[id] = {im = b.im, cd = cd, t = U.label(b.c, "", 0, 0, r * 2, r * 2, 44, K.text, 1), c = b.c, o = r - z / 2}; U.label(b.c, tostring(s.cost), 0, r * 2 - 30, r * 2, 26, 20, C(1, .86, .42), 1); Y.b[k] = b
    else Y.b[k] = disc(T, q[1] + r, q[2] + r, r, 8, ({attack = "glyph/claw.png", lock = "target.png", boost = "glyph/speed.png", up = "arrows/0.png", down = "arrows/12.png"})[k], r * 1.1) end end
  local at = Y.b.attack; H.acd = U.rect(at.c, 40, 40, 136, 136, C(.02, .04, .02, .45)); H.acz, H.aco = 136, 40
  -- улучшить всё, семена и монеты — у полосы здоровья
  local g = U.box(T, -490, -24, 190, 118, 7); U.nine(g, "panel_green", 0, 0, 190, 118); H.gold = U.label(g, "600", 12, 10, 120, 44, 34, K.gold, 2); U.img(g, "glyph/seed.png", 138, 16, 34, 34, 0, K.gold); U.label(g, "УЛУЧШИТЬ", 0, 56, 190, 30, 22, K.text, 1); Y.pr = U.label(g, "", 0, 84, 190, 24, 17, K.gold, 1); Y.up = g
  local s = U.box(T, -338, -24, 100, 118, 7); U.nine(s, "slot", 0, 0, 100, 118); Y.si = U.img(s, "icons/item_seeds.png", 16, 10, 68, 68); Y.sn = U.label(s, "", 0, 80, 100, 30, 20, K.text, 1); Y.seed = s
  -- верхний угол: пауза, таблица, улучшения по одному
  Y.top = {}; for i, q in ipairs({{"menu", "glyph/exit.png"}, {"board", "glyph/crown.png"}, {"shop", "glyph/star.png"}}) do local c = U.box(T, -24 - (i - 1) * 100, 16, 88, 88, 2); U.nine(c, "slot", 0, 0, 88, 88); U.img(c, q[2], 20, 20, 48, 48, 0, C(.95, .92, .8)); Y.top[q[1]] = c end
  -- рычаг
  Y.jb = U.panel(T, 0, 0, R * 2, R * 2, C(.04, .07, .04, .35), R, C(.85, .90, .62, .45), 3); Y.jk = U.panel(T, 0, 0, 108, 108, C(.85, .88, .66, .55), 54, K.none); Y.jt = U.label(T, "", 0, 0, 260, 30, 21, K.gold, 1)
end

local function inside(x, y, X, Y0, w, h) return x >= X and x < X + w and y >= Y0 and y < Y0 + h end
-- что под пальцем
local function what(x, y, W, HH)
  if y < 116 then for i, k in ipairs({"menu", "board", "shop"}) do if inside(x, y, W - 24 - 88 - (i - 1) * 100 - 6, 4, 100, 112) then return k end end end
  if inside(x, y, W / 2 - 490 - 95, HH - 150, 190, 150) then return "buyall" end; if inside(x, y, W / 2 - 338 - 52, HH - 150, 104, 150) then return "seeds" end
  local best, bs; for k, q in pairs(SPOT) do local dx, dy = x - W - q[1], y - HH - q[2]; local d = sqrt(dx * dx + dy * dy) / q[3]; if d < 1.16 and (not bs or d < bs) then best, bs = k, d end end
  return best or (x < W * .42 and y > HH * .32 and "joy") or "look"
end

-- раз в кадр, до управления птицей
function Y.step(dt)
  if not Y.root then return end; local H = Y.H; local L, W, HH = Input.get_touches(); if not W or W < 100 then W, HH = U.W, U.H end
  pad.dx, pad.dy, pad.just = 0, 0, {}; local shut = H.open ~= nil; Y.root.visible = not shut and not (H.board_on)
  if shut then Y.own, Y.joy, pad.x, pad.y, pad.hold, Y.sprint = {}, nil, 0, 0, {}, false; for _, f in ipairs(L) do Y.own[f.id] = {k = "none", x = f.x, y = f.y} end; return end
  local hold = {}
  for _, f in ipairs(L) do local o = Y.own[f.id]
    if not o then local k = H.board_on and "board" or what(f.x, f.y, W, HH); o = {k = k, x = f.x, y = f.y, x0 = f.x, y0 = f.y, t = 0}; Y.own[f.id] = o
      if k == "joy" then if Y.joy then o.k = "none" else Y.joy = f.id; o.x0, o.y0 = max(R + 20, f.x), min(HH - R - 20, f.y) end
      elseif k == "menu" or k == "shop" then H.toggle(k); o.k = "none"; return elseif k == "board" then H.board_on = not H.board_on; o.k = "none"; F.ui("click", .4)
      elseif k == "boost" then Y.sprint = not Y.sprint; F.ui("click", .3) elseif k ~= "look" then pad.just[k] = true end end
    local k = o.k
    if k == "joy" then local x, y = (f.x - o.x0) / R, (f.y - o.y0) / R; local l = sqrt(x * x + y * y); o.l = l; if l > 1 then x, y = x / l, y / l end; if l < .14 then x, y = 0, 0 end; pad.x, pad.y = x, y
      if l > 1.45 and y < -.5 then hold.boost = true end
    elseif k == "look" or k == "attack" or k == "ab1" or k == "ab2" then pad.dx, pad.dy = pad.dx + (f.x - o.x) * 2.1, pad.dy + (f.y - o.y) * 2.1 end      -- взгляд ведёт и палец, который держит удар
    if k == "attack" or k == "up" or k == "down" then hold[k] = true end
    o.x, o.y = f.x, f.y; if f.up then if Y.joy == f.id then Y.joy = nil; pad.x, pad.y = 0, 0 end; Y.own[f.id] = nil end
  end
  local live = {}; for _, f in ipairs(L) do live[f.id] = true end; for i in pairs(Y.own) do if not live[i] then if Y.joy == i then Y.joy = nil; pad.x, pad.y = 0, 0 end; Y.own[i] = nil end end
  if Y.sprint then local me = Y.me; if me.tired or me.dead then Y.sprint = false else hold.boost = true end end; pad.hold = hold
  -- картинка
  local j = Y.joy and Y.own[Y.joy]; local cx, cy = j and j.x0 or R + 95, j and j.y0 or HH - R - 95; Y.jb.position = V2(cx - R, cy - R); Y.jk.position = V2(cx + pad.x * R * .7 - 54, cy + pad.y * R * .7 - 54)
  U.set(Y.jt, "text", j and (hold.boost and "БЫСТРО" or "дальше — быстрее") or ""); Y.jt.position = V2(cx - 130, cy - R - 40)
  for k, b in pairs(Y.b) do local on = hold[k] or false; U.set(b.bg, "color", on and C(.55, .62, .25, .7) or C(.04, .07, .04, .55), on); if k == "lock" then U.set(b.im, "modulate", P.hard and K.gold or C(.95, .92, .8, .9), P.hard and 1 or 2) end end
  local me = Y.me; local p = S.price(me, "all"); local full = me.ups >= S.UP.MAX * #S.UP; local ok = not full and me.gold >= p; U.set(Y.pr, "text", full and "предел" or "от " .. p); U.set(Y.up, "modulate", ok and C(1, 1, 1, 1) or C(.6, .6, .6, .85), ok)
  U.set(Y.sn, "text", me.seeds > 0 and "×" .. me.seeds or tostring(S.price(me, "seeds"))); U.set(Y.si, "modulate", me.seeds > 0 and C(1, 1, 1, 1) or C(.45, .45, .45, .8), me.seeds > 0)
  if pad.just.seeds and me.seeds <= 0 then pad.just.seeds = nil; P.buy(me, "seeds") end                -- семян нет — касание их покупает
end
function Y.free() Y.root = nil; P.pad = nil end
Y.KEYS = {{"Левый палец", "полёт; дальше — быстрее"}, {"Правый палец", "взгляд"}, {"Когти", "держите: птица сама бьёт"}, {"Две картинки", "суперспособности"}, {"Мишень", "захват цели камерой"}, {"Стрелки", "выше и ниже, нырнуть"}, {"Улучшить", "монеты в силу"}}
return Y
