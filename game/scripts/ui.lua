-- Интерфейс: HUD, диалоги, меню. Макет рассчитан на 1280×720.
local U = require("res://scripts/util.lua")
local St = require("res://scripts/story.lua")

local UI = {}
UI.__index = UI

local TL, TC, TR, ML, CC, MR, BL, BC, BR, FULL = 0, 1, 2, 3, 4, 5, 6, 7, 8, 9

local function add(parent, class, anchor, x, y, w, h)
  local n = Node.new(class)
  n.anchor = anchor
  if anchor ~= FULL then n.position = Vector2(x, y) n.size = Vector2(w, h) end
  parent:add_child(n)
  return n
end

local function panel(parent, anchor, x, y, w, h, color, radius, border, borderColor)
  local p = add(parent, "Panel", anchor, x, y, w, h)
  p.color = color
  p.corner_radius = radius or 12
  p.border_width = border or 0
  if borderColor then p.border_color = borderColor end
  return p
end

local function label(parent, anchor, x, y, w, h, text, size, color, halign)
  local l = add(parent, "Label", anchor, x, y, w, h)
  l.text = text
  l.font_size = size or 24
  l.font_color = color or Color(1, 1, 1)
  l.horizontal_alignment = halign or 0
  l.vertical_alignment = 1
  return l
end

local GOLD = Color(1.0, 0.86, 0.38)
local MINT = Color(0.6, 1.0, 0.82)
local INK = Color(0.04, 0.09, 0.08, 0.86)

function UI.new(root, sfx)
  local u = setmetatable({ sfx = sfx }, UI)
  u.root = add(root, "Control", FULL)
  -- HUD
  u.hud = add(u.root, "Control", FULL)
  u.hearts = {}
  for i = 1, 4 do
    local back = panel(u.hud, TL, 18 + (i - 1) * 44, 18, 38, 38, Color(0.02, 0.05, 0.05, 0.65), 19, 2, Color(1, 1, 1, 0.35))
    u.hearts[i] = panel(back, TL, 6, 6, 26, 26, Color(1.0, 0.36, 0.52), 13)
    panel(u.hearts[i], TL, 6, 5, 8, 8, Color(1, 0.85, 0.9, 0.9), 4)
  end
  local sp = panel(u.hud, TR, -18, 18, 170, 44, INK, 22)
  panel(sp, ML, 14, 0, 20, 20, GOLD, 10, 3, Color(1, 1, 0.8, 0.8))
  u.sparkText = label(sp, FULL, 0, 0, 0, 0, "", 26, GOLD, 1)
  local ff = panel(u.hud, TR, -18, 70, 170, 40, INK, 20)
  u.flies = {}
  for i = 1, 3 do u.flies[i] = panel(ff, ML, 20 + (i - 1) * 34, 0, 22, 22, Color(0.2, 0.25, 0.25, 0.9), 11, 2, Color(0.7, 1, 0.8, 0.6)) end
  u.pageMark = panel(ff, MR, -18, 0, 20, 26, Color(0.25, 0.25, 0.25, 0.9), 3, 2, Color(1, 0.95, 0.8, 0.6))
  u.fliesBox = ff
  -- полоса босса
  u.bossBox = add(u.root, "Control", TC, 0, 16, 560, 64)
  u.bossName = label(u.bossBox, TC, 0, 0, 560, 28, "", 24, Color(1, 0.92, 0.85), 1)
  local bar = panel(u.bossBox, TC, 0, 32, 560, 20, Color(0.05, 0.02, 0.06, 0.8), 10, 2, Color(1, 0.8, 0.8, 0.5))
  u.bossFill = panel(bar, TL, 3, 3, 554, 14, Color(0.95, 0.26, 0.42), 7)
  u.bossBox.visible = false
  -- подсказка и баннер
  u.hintBox = panel(u.root, BC, 0, -26, 720, 46, Color(0.02, 0.08, 0.07, 0.8), 23, 1, Color(0.6, 1, 0.8, 0.45))
  u.hintText = label(u.hintBox, FULL, 0, 0, 0, 0, "", 22, Color(0.93, 1, 0.96), 1)
  u.hintBox.visible = false
  u.hintT = 0
  u.bannerBox = add(u.root, "Control", CC, 0, -150, 1000, 130)
  u.bannerTitle = label(u.bannerBox, TC, 0, 0, 1000, 70, "", 52, GOLD, 1)
  u.bannerSub = label(u.bannerBox, TC, 0, 74, 1000, 40, "", 26, Color(0.9, 1, 0.95), 1)
  u.bannerBox.visible = false
  u.bannerT = 0
  -- диалог
  u.dlg = panel(u.root, BC, 0, -22, 960, 178, Color(0.025, 0.075, 0.07, 0.93), 20, 2, Color(0.55, 0.9, 0.72, 0.6))
  u.dlgChip = panel(u.dlg, TL, 26, -18, 280, 38, Color(0.06, 0.18, 0.14, 1), 19, 2, Color(0.6, 0.95, 0.75, 0.8))
  u.dlgName = label(u.dlgChip, FULL, 0, 0, 0, 0, "", 22, MINT, 1)
  u.dlgText = label(u.dlg, TL, 34, 34, 892, 108, "", 25, Color(0.96, 0.98, 0.95))
  u.dlgText.autowrap = true
  u.dlgText.vertical_alignment = 0
  u.dlgNext = label(u.dlg, BR, -24, -8, 300, 28, "Пробел / E — дальше  »", 17, Color(0.7, 0.85, 0.78), 2)
  u.dlg.visible = false
  -- меню и затемнение
  u.menuLayer = add(u.root, "Control", FULL)
  u.fadeRect = add(u.root, "ColorRect", FULL)
  u.fadeRect.color = Color(0.01, 0.03, 0.025, 1)
  u.fadeA = 0
  u.fadeRect.visible = false
  return u
end

function UI:setHud(on) self.hud.visible = on end

function UI:updateHud(hp, sparks, flies, page, showFlies)
  if hp ~= self.lastHp then
    self.lastHp = hp
    for i = 1, 4 do self.hearts[i].visible = i <= hp end
  end
  if sparks ~= self.lastSparks then self.lastSparks = sparks self.sparkText.text = "   " .. sparks end
  self.fliesBox.visible = showFlies
  if showFlies then
    for i = 1, 3 do self.flies[i].color = flies[i] and Color(0.75, 1.0, 0.45) or Color(0.2, 0.25, 0.25, 0.9) end
    self.pageMark.color = page and Color(1.0, 0.92, 0.7) or Color(0.25, 0.25, 0.25, 0.9)
  end
end

function UI:boss(name, hp, max)
  if not name then self.bossBox.visible = false return end
  self.bossBox.visible = true
  self.bossName.text = name
  local w = math.max(0.001, 554 * hp / max)
  self.bossFill.size = Vector2(w, 14)
  self.bossFill.visible = hp > 0
end

function UI:hint(text, dur)
  self.hintText.text = text
  self.hintBox.visible = true
  self.hintT = dur or 3.5
end

function UI:banner(title, sub, dur)
  self.bannerTitle.text = title
  self.bannerSub.text = sub or ""
  self.bannerBox.visible = true
  self.bannerT = dur or 3
end

-- ───────────── диалоги ─────────────
function UI:say(lines, done)
  if not lines or #lines == 0 then if done then done() end return end
  self.lines, self.li, self.done = lines, 0, done
  self.dlg.visible = true
  self.hintBox.visible = false
  self:nextLine()
end

function UI:talking() return self.lines ~= nil end

function UI:nextLine()
  self.li = self.li + 1
  local l = self.lines[self.li]
  if not l then
    local done = self.done
    self.lines, self.done = nil, nil
    self.dlg.visible = false
    if done then done() end
    return
  end
  local who = l[1]
  local info = St.speakers[who] or St.speakers[""]
  self.full = l[2]
  self.total = utf8.len(l[2])
  self.shown, self.lastBlip = 0, 0
  self.pitch = info.pitch
  self.dlgChip.visible = who ~= ""
  self.dlgName.text = who
  self.dlgName.font_color = Color(info.color[1], info.color[2], info.color[3])
  self.dlgText.text = ""
end

function UI:advance()
  if not self.lines then return end
  if self.shown < self.total then
    self.shown = self.total
    self.dlgText.text = self.full
  else
    self:nextLine()
  end
end

-- ───────────── меню ─────────────
-- spec: {title, sub, items = {{text, fn, disabled, col, row, note}}, back, dim, width, grid, itemW, itemH, top, footer}
function UI:menu(spec, keep)
  local sel = keep and self.m and self.m.sel
  self:closeMenu()
  local m = { spec = spec, buttons = {} }
  self.bannerT, self.bannerBox.visible = 0, false
  self.m = m
  m.node = add(self.menuLayer, "Control", FULL)
  if spec.dim and spec.dim > 0 then
    local bg = add(m.node, "ColorRect", FULL)
    bg.color = Color(0.01, 0.05, 0.045, spec.dim)
  end
  if spec.title then
    local t = label(m.node, TC, 0, spec.titleY or 56, 1200, 80, spec.title, spec.titleSize or 52, GOLD, 1)
    t.outline_size = 0.08
  end
  if spec.sub then
    local s = label(m.node, TC, 0, (spec.titleY or 56) + 82, 1000, 70, spec.sub, 22, Color(0.88, 0.98, 0.92), 1)
    s.autowrap = true
  end
  local iw, ih = spec.itemW or 420, spec.itemH or 52
  local top = spec.top or 220
  for i, it in ipairs(spec.items) do
    local x, y = spec.x or 0, top + (i - 1) * (ih + 10)
    if spec.grid then
      x = (it.col - (spec.grid + 1) / 2) * (iw + 14)
      y = top + (it.row - 1) * (ih + 12)
    end
    local b = add(m.node, "Button", TC, x, y, iw, ih)
    b.text = it.text
    b.font_size = spec.fontSize or 24
    b.corner_radius = 14
    b.border_width = 2
    b.disabled = it.disabled or false
    b.color_hover = Color(0.14, 0.42, 0.32, 0.96)
    b.color_pressed = Color(0.08, 0.25, 0.2, 0.96)
    b.border_hover = GOLD
    b:connect("pressed", function() if self.m == m and not it.disabled then self.pending = i end end)
    b:connect("mouse_entered", function() if self.m == m and not it.disabled then self:select(i) end end)
    m.buttons[i] = b
  end
  if spec.footer then label(m.node, BC, 0, -18, 1200, 30, spec.footer, 18, Color(0.75, 0.88, 0.82), 1) end
  if not sel or not spec.items[sel] or spec.items[sel].disabled then
    sel = spec.start or 1
    if not spec.items[sel] or spec.items[sel].disabled then
      for i, it in ipairs(spec.items) do if not it.disabled then sel = i break end end
    end
  end
  m.sel = nil
  self:select(sel, true)
end

function UI:select(i, silent)
  local m = self.m
  if not m or m.sel == i then return end
  local function paint(k, on)
    local b = m.buttons[k]
    if not b then return end
    b.color_normal = on and Color(0.12, 0.36, 0.28, 0.96) or INK
    b.border_color = on and GOLD or Color(0.45, 0.7, 0.6, 0.45)
    b.font_color = on and Color(1, 0.97, 0.82) or Color(0.9, 0.96, 0.93)
  end
  if m.sel then paint(m.sel, false) else for k = 1, #m.buttons do paint(k, false) end end
  m.sel = i
  paint(i, true)
  if not silent then self.sfx("ui_move") end
  if m.spec.onSelect then m.spec.onSelect(i) end
end

function UI:closeMenu()
  if self.m then self.m.node:queue_free() self.m = nil end
  self.pending = nil
end

function UI:inMenu() return self.m ~= nil end

function UI:navigate(dx, dy)
  local m = self.m
  local items = m.spec.items
  local cur = items[m.sel]
  if m.spec.grid then
    local best, bd
    for i, it in ipairs(items) do
      if not it.disabled and i ~= m.sel then
        local ddx, ddy = it.col - cur.col, it.row - cur.row
        local ok = (dx > 0 and ddx > 0) or (dx < 0 and ddx < 0) or (dy > 0 and ddy > 0) or (dy < 0 and ddy < 0)
        if ok then
          local d = dx ~= 0 and (math.abs(ddx) * 10 + math.abs(ddy)) or (math.abs(ddy) * 10 + math.abs(ddx))
          if not bd or d < bd then best, bd = i, d end
        end
      end
    end
    if best then self:select(best) end
  elseif dy ~= 0 then
    local i = m.sel
    for _ = 1, #items do
      i = (i - 1 + dy) % #items + 1
      if not items[i].disabled then break end
    end
    self:select(i)
  end
end

function UI:fade(a) self.fadeA = a end

function UI:update(dt, inp)
  if self.hintT > 0 then
    self.hintT = self.hintT - dt
    if self.hintT <= 0 then self.hintBox.visible = false end
  end
  if self.bannerT > 0 then
    self.bannerT = self.bannerT - dt
    self.bannerBox.modulate = Color(1, 1, 1, U.clamp(self.bannerT / 0.6, 0, 1))
    if self.bannerT <= 0 then self.bannerBox.visible = false end
  end
  if self.fadeA > 0 then
    self.fadeA = math.max(0, self.fadeA - dt * 1.8)
    self.fadeRect.visible = self.fadeA > 0
    self.fadeRect.color = Color(0.01, 0.03, 0.025, math.min(1, self.fadeA))
  end
  if self.lines then
    if self.shown < self.total then
      self.shown = math.min(self.total, self.shown + dt * 48)
      local n = math.floor(self.shown)
      self.dlgText.text = string.sub(self.full, 1, (utf8.offset(self.full, n + 1) or (#self.full + 1)) - 1)
      if n - self.lastBlip >= 3 then self.lastBlip = n self.sfx("talk", self.pitch * (0.92 + (n % 5) * 0.04)) end
    end
    if inp.advance then self:advance() end
    return
  end
  local m = self.m
  if not m then return end
  if inp.up then self:navigate(0, -1) end
  if inp.down then self:navigate(0, 1) end
  if inp.left then self:navigate(-1, 0) end
  if inp.right then self:navigate(1, 0) end
  if inp.accept and m.buttons[m.sel] then self.pending = m.sel end
  if inp.back and m.spec.back then
    self.sfx("ui_move")
    m.spec.back()
    return
  end
  if self.pending then
    local it = m.spec.items[self.pending]
    self.pending = nil
    if it and not it.disabled and it.fn then self.sfx("ui_ok") it.fn() end
  end
end

return UI
