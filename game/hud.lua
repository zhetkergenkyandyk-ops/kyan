-- Экран: нагрудная камера, субтитры, подсказки, вид с дронов.
local G = require("core")
local H = {}
local C = Color
local root, E = nil, {}
local AN = {tl = "Слева сверху", t = "Сверху по центру", tr = "Справа сверху", l = "Слева по центру", c = "По центру", r = "Справа по центру", bl = "Слева снизу", b = "Снизу по центру", br = "Справа снизу", full = "Во весь экран (родителя)"}
H.AN = AN
local function label(o) local l = Label.new(); l.text = o.text or ""; l.font_size = o.fs or 20; l.anchor = AN[o.a or "tl"]; l.position = Vector2(o.x or 0, o.y or 0); l.size = Vector2(o.w or 400, o.h or 30); l.font_color = o.col or C(.92, .93, .90, .9); l.horizontal_alignment = o.al or "Слева"; l.vertical_alignment = o.va or "Сверху"; l.outline = o.ol ~= false; l.outline_size = .05; l.outline_color = C(0, 0, 0, .75); l.autowrap = o.wrap or false; (o.p or root):add_child(l); return l end
local function rect(o) local r = ColorRect.new(); r.anchor = AN[o.a or "tl"]; r.position = Vector2(o.x or 0, o.y or 0); r.size = Vector2(o.w or 10, o.h or 10); r.color = o.col or C(0, 0, 0, 1); (o.p or root):add_child(r); return r end
H.label, H.rect = label, rect
function H.init(parent)
  root = Control.new(); root.anchor = AN.full; parent:add_child(root); H.root = root
  E.game = Control.new(); E.game.anchor = AN.full; root:add_child(E.game); local g = E.game
  E.rec = label{p = g, text = "REC", fs = 17, x = 52, y = 26, col = C(.95, .25, .2, .9)}; E.recd = rect{p = g, x = 34, y = 33, w = 10, h = 10, col = C(.95, .2, .15, .95)}; E.cam = label{p = g, text = "BODYCAM 07   4K60", fs = 15, x = 100, y = 28, col = C(.9, .92, .9, .6)}
  E.date = label{p = g, a = "tr", x = -34, y = 26, fs = 16, al = "Справа", w = 420, col = C(.9, .92, .9, .75)}; E.bat = label{p = g, a = "tr", x = -34, y = 48, fs = 13, al = "Справа", w = 420, col = C(.9, .92, .9, .45)}
  E.ammo = label{p = g, a = "br", x = -40, y = -58, fs = 26, al = "Справа", w = 300, h = 34}; E.ammo2 = label{p = g, a = "br", x = -40, y = -34, fs = 15, al = "Справа", w = 500, h = 24, col = C(.9, .92, .9, .6)}
  E.gun = label{p = g, a = "br", x = -40, y = -84, fs = 14, al = "Справа", w = 400, h = 22, col = C(1, .9, .62, .75)}
  E.obj = label{p = g, x = 34, y = 74, fs = 18, w = 640, h = 60, col = C(1, .9, .62, .95)}; E.mark = label{p = g, a = "tl", fs = 15, al = "По центру", w = 160, h = 40, col = C(1, .9, .62, .9)}
  E.tip = label{p = g, a = "b", y = -190, fs = 20, al = "По центру", w = 1100, h = 30, col = C(1, 1, 1, .95)}; E.prompt = label{p = g, a = "c", y = 90, fs = 19, al = "По центру", w = 700, h = 28}
  E.dirs = {}; for i = 1, 4 do E.dirs[i] = {n = rect{p = g, a = "c", w = 90, h = 5, col = C(.8, .06, .04, 0)}, t = 0} end
  E.dot = rect{p = g, a = "c", w = 3, h = 3, col = C(1, 1, 1, 0)}
  E.mb = rect{p = g, a = "b", y = -34, w = 260, h = 8, col = C(0, 0, 0, .55)}; E.mf = rect{p = g, a = "bl", w = 0, h = 6, col = C(1, .6, .2, .95)}; E.mt = label{p = g, a = "b", y = -46, fs = 14, al = "По центру", w = 400, h = 22}; H.meter(nil)
  E.fpv = Control.new(); E.fpv.anchor = AN.full; root:add_child(E.fpv); E.fpv.visible = false; local f = E.fpv; local W = C(.95, .97, .95, .95)
  E.f1 = label{p = f, a = "bl", x = 50, y = -70, fs = 24, w = 400, h = 60, col = W}; E.f2 = label{p = f, a = "br", x = -50, y = -70, fs = 24, w = 400, h = 60, al = "Справа", col = W}; E.f3 = label{p = f, a = "t", y = 40, fs = 22, w = 900, al = "По центру", col = W}; E.f4 = label{p = f, a = "tr", x = -50, y = 40, fs = 22, w = 400, h = 60, al = "Справа", col = W}
  for _, s in ipairs{-1, 1} do rect{p = f, a = "c", x = s * 34, w = 36, h = 2, col = W}; rect{p = f, a = "c", y = s * 26, w = 2, h = 20, col = C(.95, .97, .95, .5)} end
  E.rc = Control.new(); E.rc.anchor = AN.full; root:add_child(E.rc); E.rc.visible = false; local r = E.rc
  E.r1 = label{p = r, x = 50, y = 40, fs = 20, w = 600, h = 80, col = W}; E.r2 = label{p = r, a = "tr", x = -50, y = 40, fs = 20, w = 600, h = 80, al = "Справа", col = W}; E.r3 = label{p = r, a = "b", y = -110, fs = 18, w = 1200, h = 30, al = "По центру", col = W}; E.rb = {}
  for _, q in ipairs{{-1, -1}, {1, -1}, {-1, 1}, {1, 1}} do E.rb[#E.rb + 1] = rect{p = r, a = "c", x = q[1] * 52, y = q[2] * 40, w = 24, h = 2, col = W}; E.rb[#E.rb + 1] = rect{p = r, a = "c", x = q[1] * 64, y = q[2] * 32, w = 2, h = 18, col = W} end
  E.black = rect{a = "full", col = C(0, 0, 0, 0)}
  E.bars = {rect{a = "t", w = 4000, h = 0}, rect{a = "b", w = 4000, h = 0}}
  E.sub = label{a = "b", y = -92, fs = 25, w = 1250, h = 80, al = "По центру", va = "Снизу", wrap = true, col = C(1, 1, 1, 1)}; E.who = label{a = "b", y = -176, fs = 17, w = 1000, h = 24, al = "По центру", col = C(1, .82, .5, 1)}
  E.orig = label{a = "b", y = -50, fs = 16, w = 1250, h = 24, al = "По центру", col = C(.8, .82, .85, .6)}
  E.title = label{a = "c", y = -20, fs = 64, w = 1500, h = 90, al = "По центру", col = C(1, 1, 1, 0)}; E.title2 = label{a = "c", y = 48, fs = 22, w = 1500, h = 90, al = "По центру", wrap = true, col = C(.85, .85, .82, 0)}
  E.big = label{a = "c", fs = 27, w = 1150, h = 420, al = "По центру", va = "По центру", wrap = true, col = C(.92, .92, .9, 0)}
  H.time = 0; H.base = 0
end
function H.meter(k, t) if not E.mb then return end; local on = k ~= nil; E.mb.visible = on; E.mf.visible = on; E.mt.visible = on; if on then E.mt.text = t or ""; E.mf.anchor = AN.b; E.mf.size = Vector2(math.max(1, 256 * k), 6); E.mf.position = Vector2(-(256 - 256 * k) / 2, -35); E.mf.color = k > .75 and C(1, .15, .08, 1) or C(1, .62, .2, .95) end end
function H.gun(t) if t then H.tip(t, 1.5) end end
function H.show(b) E.game.visible = b end
function H.fpv(b, t) E.fpv.visible = b; E.game.visible = not b; E.f3.text = t or "" end
function H.fpvData(t, v, a, s, d) E.f1.text = string.format("%4.1fV\n%02d:%02d", 21 + t * .05, math.floor(math.max(t, 0) / 60), math.floor(math.max(t, 0) % 60)); E.f2.text = string.format("%d км/ч\n%d м", math.floor(v), math.floor(a)); E.f4.text = string.format("RSSI %d\n%d м", math.floor(s * 99), math.floor(d)) end
function H.recon(b) E.rc.visible = b; E.game.visible = not b end
function H.reconData(s, t, a) E.r1.text = string.format("H %d м   Б %d%%\nзум ×%.1f", math.floor(a), math.floor(t), s.fz); E.r2.text = s.drops > 0 and ("ВОГ: " .. s.drops) or ""; E.r3.text = s.aimT and "ЛКМ — отметить: " .. s.aimT.name or "WASD — полёт   Пробел/Ctrl — высота   ПКМ, колесо — зум" .. (s.drops > 0 and "   G — сброс" or ""); local c = s.aimT and C(1, .35, .25, 1) or C(.95, .97, .95, .8); for _, r in ipairs(E.rb) do r.color = c end end
function H.objective(t, sub) H.objText = t; E.obj.text = t and ("—  " .. t) or ""; E.obj.modulate = C(1, 1, 1, 0); tween(E.obj, "modulate", C(1, 1, 1, 1), .6); if t then G.snd("beep", .25) end end
function H.marker(p, t) H.mk = p; H.mkT = t end
local tipT = 0
local shown = {}
function H.tip(t, d, key) if key then if shown[key] and G.time - shown[key] < 25 then return end shown[key] = G.time end E.tip.text = t; tipT = d or 4 end
function H.prompt(t) E.prompt.text = t or "" end
function H.dir(d) local b = E.dirs[1]; for _, x in ipairs(E.dirs) do if x.t < b.t then b = x end end; b.t = 1.4; b.d = d end
function H.sub(who, t) E.who.text = who or ""; E.sub.text = t or "" end
function H.orig(t) E.orig.text = t or "" end
function H.fade(a, t) if t and t > 0 then tween(E.black, "color", C(0, 0, 0, a), t) else E.black.color = C(0, 0, 0, a) end end
function H.white(t) E.black.color = C(1, 1, 1, .95); tween(E.black, "color", C(1, 1, 1, 0), t or 2.5) end
function H.cine(b) for _, r in ipairs(E.bars) do tween(r, "size", Vector2(4000, b and 86 or 0), .7) end end
function H.title(a, b, t) E.title.text = a; E.title2.text = b or ""; for _, l in ipairs{E.title, E.title2} do local c = l.font_color; l.font_color = C(c.r, c.g, c.b, 0); tween(l, "font_color", C(c.r, c.g, c.b, 1), 1.4) end; G.task(function() G.W(t or 4.5); for _, l in ipairs{E.title, E.title2} do local c = l.font_color; tween(l, "font_color", C(c.r, c.g, c.b, 0), 1.2) end end) end
function H.big(t, a) E.big.text = t or ""; tween(E.big, "font_color", C(.92, .92, .9, a or (t and 1 or 0)), 1) end
function H.reset() H.sub(); H.orig(); H.prompt(); H.objective(); H.marker(); tipT = 0; E.tip.text = ""; E.fpv.visible = false; E.rc.visible = false; E.game.visible = true; E.big.text = ""; E.big.font_color = C(.92, .92, .9, 0); E.title.font_color = C(1, 1, 1, 0); E.title2.font_color = C(.85, .85, .82, 0); for _, r in ipairs(E.bars) do r.size = Vector2(4000, 0) end; for _, d in ipairs(E.dirs) do d.t = 0 end end
function H.update(dt)
  H.time = H.time + dt; local s = H.base + math.floor(H.time); E.recd.visible = H.time % 1.4 < .9; E.date.text = string.format("%s  %02d:%02d:%02d", H.day or "", math.floor(s / 3600) % 24, math.floor(s / 60) % 60, s % 60); E.bat.text = "ID 0" .. "17-Т   АКБ " .. math.max(9, 96 - math.floor(H.time / 45)) .. "%"
  tipT = tipT - dt; E.tip.modulate = C(1, 1, 1, math.max(0, math.min(1, tipT * 2)))
  for _, l in ipairs{E.title, E.title2, E.big} do l.modulate = C(1, 1, 1, l.font_color.a); l.visible = l.font_color.a > .01 end -- тень текста гаснет вместе с текстом
  local p = G.pl; if not p then return end
  E.ammo.visible = p.armed; E.ammo2.visible = p.armed or p.bleed > 0; E.gun.visible = p.armed; E.gun.text = p.g.name .. (#p.guns > 1 and "   [колесо]" or ""); E.ammo.text = p.mag .. " / " .. p.ammo; E.ammo.font_color = p.mag < p.g.cap * .27 and C(1, .45, .3, .95) or C(.92, .93, .9, .9); E.ammo2.text = (p.bleed > 0 and "КРОВЬ   " or "") .. "гранаты " .. p.nades .. "   жгуты " .. p.tq
  for _, d in ipairs(E.dirs) do d.t = math.max(0, d.t - dt); if d.t > 0 then local a = math.atan(-d.d.x, -d.d.z) - p.yaw; local x, y = math.sin(-a), math.cos(a); d.n.position = Vector2(-math.sin(a) * -1 * 210, math.cos(a) * 210 * 1); local hz = math.abs(math.sin(a)) > .7; d.n.size = hz and Vector2(6, 90) or Vector2(90, 6); d.n.color = C(.8, .06, .04, math.min(.8, d.t)) end end
  local m = H.mk; if type(m) == "function" then m = m() end
  if m and G.cam and not G.fpv and not G.cam:is_position_behind(m) then local q = G.cam:unproject_position(m); local d = m:distance_to(G.cam.global_position); E.mark.visible = d > 2.5; local k = H.scale or 1; E.mark.position = Vector2(q.x / k - 80, q.y / k - 20); E.mark.text = "V\n" .. (H.mkT and H.mkT .. " " or "") .. math.floor(d) .. " м" else E.mark.visible = false end
end
return H
