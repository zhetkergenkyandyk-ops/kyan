-- Интерфейс: всё рисуется узлами Control
local U = load("res://scripts/util.lua")
local H = {}
local G
local function mk(cls, parent, o) local n = cls.new(); for k, v in pairs(o) do n[k] = v end; parent:add_child(n); return n end
H.mk = mk
function H.init(g)
  G = g; local R = mk(Control, G.root, { anchor = 9 }); H.root = R
  H.blood = mk(TextureRect, R, { anchor = 9, texture = "res://ui/blood.png", stretch_mode = 0, modulate = Color(1, 1, 1, 0) })
  H.hurt = mk(ColorRect, R, { anchor = 9, color = Color(.5, 0, 0, 0) })
  H.dark = mk(TextureRect, R, { anchor = 9, texture = "res://ui/vign.png", stretch_mode = 0, modulate = Color(1, 1, 1, 0) })
  H.vhs = mk(TextureRect, R, { anchor = 9, texture = "res://ui/scan.png", stretch_mode = 0, modulate = Color(1, 1, 1, 0) })
  H.lens = {}; for i = 1, 6 do H.lens[i] = { a = 0, q = mk(TextureRect, R, { texture = "res://tex/d_splat" .. ((i - 1) % 4 + 1) .. ".png", stretch_mode = 0, visible = false, size = Vector2(200, 200) }) } end
  H.game = mk(Control, R, { anchor = 9 })
  local g_ = H.game
  H.rec = mk(Label, R, { anchor = 2, position = Vector2(-28, 22), size = Vector2(420, 30), horizontal_alignment = 2, font_size = 20, font_color = Color(.9, .9, .86, .75), text = "" })
  H.obj = mk(Label, g_, { anchor = 0, position = Vector2(28, 22), size = Vector2(620, 30), font_size = 19, font_color = Color(.92, .9, .84, .85), text = "" })
  H.hpback = mk(ColorRect, g_, { anchor = 6, position = Vector2(28, -30), size = Vector2(264, 12), color = Color(.03, .03, .03, .75) })
  H.hp = mk(ColorRect, g_, { anchor = 6, position = Vector2(30, -32), size = Vector2(260, 8), color = Color(.62, .06, .05, .95) })
  H.st = mk(ColorRect, g_, { anchor = 6, position = Vector2(30, -26), size = Vector2(260, 3), color = Color(.75, .75, .7, .5) })
  H.pills = mk(Label, g_, { anchor = 6, position = Vector2(30, -48), size = Vector2(500, 26), font_size = 18, font_color = Color(.9, .88, .82, .85), text = "" })
  H.wpn = mk(Label, g_, { anchor = 8, position = Vector2(-30, -26), size = Vector2(560, 30), horizontal_alignment = 2, font_size = 21, font_color = Color(.93, .91, .86, .9), text = "" })
  H.eye = mk(Label, g_, { anchor = 7, position = Vector2(0, -24), size = Vector2(300, 26), horizontal_alignment = 1, font_size = 18, text = "" })
  H.eb = mk(ColorRect, g_, { anchor = 7, position = Vector2(0, -16), size = Vector2(160, 4), color = Color(0, 0, 0, .6) }); H.ef = mk(ColorRect, g_, { anchor = 7, position = Vector2(0, -16), size = Vector2(2, 4), color = Color(1, 1, 1, .8) })
  H.prompt = mk(Label, g_, { anchor = 7, position = Vector2(0, -170), size = Vector2(900, 32), horizontal_alignment = 1, font_size = 23, text = "" })
  H.ring = mk(RadialProgress, g_, { anchor = 4, position = Vector2(0, 0), size = Vector2(64, 64), max_value = 1, value = 0, thickness = 5, show_percentage = false, visible = false })
  H.cross = mk(ColorRect, g_, { anchor = 4, position = Vector2(0, 0), size = Vector2(4, 4), color = Color(1, 1, 1, .8), visible = false })
  H.subb = mk(ColorRect, R, { anchor = 7, position = Vector2(0, -78), size = Vector2(980, 62), color = Color(0, 0, 0, .45), visible = false })
  H.sub = mk(Label, R, { anchor = 7, position = Vector2(0, -80), size = Vector2(940, 58), horizontal_alignment = 1, vertical_alignment = 1, autowrap = true, font_size = 22, text = "" })
  H.bossb = mk(ColorRect, g_, { anchor = 1, position = Vector2(0, 58), size = Vector2(604, 14), color = Color(0, 0, 0, .7), visible = false }); H.bossf = mk(ColorRect, H.bossb, { anchor = 3, position = Vector2(2, 0), size = Vector2(600, 10), color = Color(.7, .05, .04, 1) }); H.bosst = mk(Label, H.bossb, { anchor = 1, position = Vector2(0, -28), size = Vector2(600, 26), horizontal_alignment = 1, font_size = 20, text = "РЕЖИССЁР" })
  H.toast_ = mk(Label, g_, { anchor = 3, position = Vector2(30, 120), size = Vector2(700, 30), font_size = 21, font_color = Color(1, .95, .8, 0), text = "" })
  H.note = mk(ColorRect, R, { anchor = 9, color = Color(0, 0, 0, .82), visible = false }); local pg = mk(Panel, H.note, { anchor = 4, position = Vector2(0, -10), size = Vector2(620, 560) }); pcall(function() pg.color = Color(.78, .74, .62, 1); pg.border_color = Color(.3, .25, .18, 1) end)
  H.notet = mk(Label, pg, { anchor = 4, position = Vector2(0, 0), size = Vector2(540, 490), autowrap = true, outline = false, font_size = 23, font_color = Color(.12, .09, .07, 1), text = "" }); mk(Label, H.note, { anchor = 7, position = Vector2(0, -28), size = Vector2(400, 26), horizontal_alignment = 1, font_size = 18, text = "E — закрыть" })
  H.fade = mk(ColorRect, R, { anchor = 9, color = Color(0, 0, 0, 1) }); H.big = mk(Label, R, { anchor = 4, position = Vector2(0, -40), size = Vector2(1100, 90), horizontal_alignment = 1, vertical_alignment = 1, font_size = 60, text = "" }); H.small = mk(Label, R, { anchor = 4, position = Vector2(0, 50), size = Vector2(900, 200), horizontal_alignment = 1, autowrap = true, font_size = 24, font_color = Color(.85, .83, .78, 1), text = "" })
  H.pause = mk(ColorRect, R, { anchor = 9, color = Color(0, 0, 0, .72), visible = false }); mk(Label, H.pause, { anchor = 4, position = Vector2(0, -190), size = Vector2(700, 60), horizontal_alignment = 1, font_size = 48, text = "ПАУЗА" })
  mk(Label, H.pause, { anchor = 4, position = Vector2(0, 170), size = Vector2(900, 170), horizontal_alignment = 1, font_size = 18, font_color = Color(.8, .78, .74, 1), text = "WASD — идти    Shift — бежать    Ctrl / C — красться    Пробел — перекат, перелезть\nНа бегу: препятствия перемахиваются сами, Ctrl — подкат, ЛКМ — удар ногой, закрытые двери выбиваются\nЛКМ — удар, сзади удерживать — казнь    ПКМ — прицел\n1–6 или колесо — оружие    Q — бросить бутылку    F — обезболивающее\nE — действие    Esc — пауза" })
  H.btn = {}
  for i, b in ipairs { { "Продолжить", "resume" }, { "С контрольной точки", "retry" }, { "В главное меню", "menu" } } do local q = mk(Button, H.pause, { anchor = 4, position = Vector2(0, -120 + i * 58), size = Vector2(340, 46), text = b[1], corner_radius = 0, color_normal = Color(.08, .08, .08, .9), color_hover = Color(.35, .04, .04, .95), border_hover = Color(.8, .1, .1, 1) }); q:connect("pressed", function() G.pause_cmd = b[2] end) end
  H.fa, H.ft, H.fs = 1, 1, 1; H.subT, H.tt = nil, nil; H.vh, H.vt = 0, 0; H.hu = 0
end
function H.fadeto(a, spd) H.ft = a; H.fs = spd or 1 end
function H.toast(t) H.toast_.text = t; H.tt = 3 end
function H.say(txt, t, who) local n = ({ anna = "ВЕРА: ", director = "РЕЖИССЁР: ", brother = "ДАНИЛ: ", hero = "МАРК: " })[who or ""] or ""; H.sub.text = n .. txt; H.subb.visible = true; H.subT = t; H.sub.font_color = who == "hero" and Color(.82, .88, 1, 1) or Color(1, 1, .96, 1) end
-- капли на объективе
function H.splat(n) for _ = 1, n do H.li = (H.li or 0) % #H.lens + 1; local l = H.lens[H.li]; local s = randf_range(70, 260); local a = randf() * 6.28; l.x, l.y = 640 + math.cos(a) * randf_range(330, 640) - s / 2, 360 + math.sin(a) * randf_range(170, 340) - s / 2; l.a = randf_range(1, 1.5); l.q.size = Vector2(s, s); l.q.position = Vector2(l.x, l.y); l.q.visible = true end end
function H.step(dt)
  local P = G.pl
  if H.fa ~= H.ft then H.fa = move_toward(H.fa, H.ft, dt * H.fs); H.fade.color = Color(0, 0, 0, H.fa) end
  if H.subT then H.subT = H.subT - dt; if H.subT <= 0 then H.subT = nil; H.sub.text = ""; H.subb.visible = false end end
  if H.tt then H.tt = H.tt - dt; H.toast_.font_color = Color(1, .95, .8, clamp(H.tt, 0, 1)); if H.tt <= 0 then H.tt = nil end end
  H.vh = move_toward(H.vh, H.vt, dt * 4); H.vhs.modulate = Color(1, 1, 1, H.vh * (.24 + .10 * randf()))
  for _, l in ipairs(H.lens) do if l.a > 0 then l.a = math.max(l.a - dt * .30, 0); l.y = l.y + dt * 9 * l.a; l.q.position = Vector2(l.x, l.y); l.q.modulate = Color(1, 1, 1, math.min(l.a, 1) * .85); if l.a <= 0 then l.q.visible = false end end end
  H.hu = math.max(H.hu - dt * 1.6, 0); H.hurt.color = Color(.45, 0, 0, H.hu * .35)
  if not P then return end
  local show = P.busy ~= "exec" and not G.cine and not G.over; if H.game.visible ~= show then H.game.visible = show end
  local low = 1 - P.hp / 100; H.blood.modulate = Color(1, 1, 1, clamp(low * 1.25 - .25 + H.hu * .5, 0, .95))
  H.hp.size = Vector2(math.max(260 * P.hp / 100, 0), 8); H.st.size = Vector2(260 * P.stam, 3); H.st.visible = P.stam < .98
  H.pills.text = "Обезболивающее [F]: " .. P.pills .. "    Бутылки [Q]: " .. P.bottles
  local w = P.WN[P.weapon]; H.wpn.text = w .. (P.weapon == "pistol" and ("   " .. P.mag .. " / " .. P.ammo) or "")
  local al = G.alarm or 0; local hid = P.hidden
  H.eye.text = al >= 1 and "ТЕБЯ ВИДЯТ" or hid and "ТЕНЬ" or ""; H.eye.font_color = al >= 1 and Color(1, .2, .15, 1) or Color(.55, .75, 1, .9); H.dark.modulate = Color(1, 1, 1, lerp(H.dark.modulate.a or 0, hid and .55 or 0, math.min(dt * 4, 1)))
  local s = clamp(math.max(al, 0), 0, 1); H.eb.visible = s > .02; H.ef.visible = s > .02; H.ef.size = Vector2(160 * s, 4); H.ef.color = Color(1, 1 - s * .85, 1 - s * .9, .95)
end
return H
