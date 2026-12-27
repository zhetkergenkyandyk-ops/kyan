-- интерфейс выезда: шкалы, оружие, сообщения, видоискатель, экранные эффекты
local U = require("scripts/util")

local H = {}
H.__index = H

local function full(parent, color)
  return U.rect(parent, { anchor = U.FULL, x = 0, y = 0, w = 0, h = 0, color = color })
end

function H.new(ui, G)
  local self = setmetatable({ ui = ui, G = G, toasts = {}, ov = {}, radio_t = 0 }, H)
  -- слой эффектов
  self.tint = full(ui, Color(0, 0, 0, 0))
  self.fx = U.group(ui)
  -- видоискатель
  local vf = U.group(ui)
  self.vf = vf
  local white = Color(1, 1, 1, 0.75)
  for _, c in ipairs({ { -360, -220, 1, 1 }, { 360, -220, -1, 1 }, { -360, 220, 1, -1 }, { 360, 220, -1, -1 } }) do
    U.rect(vf, { anchor = U.C, x = c[1] + c[3] * 22, y = c[2], w = 46, h = 3, color = white })
    U.rect(vf, { anchor = U.C, x = c[1], y = c[2] + c[4] * 22, w = 3, h = 46, color = white })
  end
  U.rect(vf, { anchor = U.C, x = 0, y = 0, w = 34, h = 2, color = white })
  U.rect(vf, { anchor = U.C, x = 0, y = 0, w = 2, h = 34, color = white })
  U.rect(vf, { anchor = U.TC, x = 0, y = 0, w = 1280, h = 62, color = Color(0, 0, 0, 0.92) })
  U.rect(vf, { anchor = U.BC, x = 0, y = 0, w = 1280, h = 62, color = Color(0, 0, 0, 0.92) })
  self.vf_info = U.label(vf, "", { anchor = U.TC, x = 0, y = 70, w = 700, h = 24, align = 1, font = 17 })
  U.label(vf, "REC   ISO 1600   f/1.8   1/250", { anchor = U.BC, x = 0, y = -72, w = 600, h = 24, align = 1, font = 16, color = Color(1, 0.35, 0.3, 1) })
  self.vf_ready = U.label(vf, "", { anchor = U.BC, x = 0, y = -100, w = 600, h = 24, align = 1, font = 16 })
  vf.visible = false

  -- прицел
  self.cross = U.rect(ui, { anchor = U.C, w = 4, h = 4, color = Color(1, 1, 1, 0.55) })

  -- шкалы
  local function bar(y, color, name)
    U.label(ui, name, { anchor = U.BL, x = 20, y = y, w = 90, h = 18, font = 14 })
    local b = Node.new("ProgressBar")
    b.anchor = U.BL
    b.position = Vector2(112, y - 2)
    b.size = Vector2(220, 13)
    b.fill_color = color
    b.back_color = Color(0, 0, 0, 0.55)
    b.show_percentage = false
    b.max_value = 100
    ui:add_child(b)
    return b
  end
  self.hp = bar(-72, Color(0.75, 0.08, 0.08, 1), "ЗДОРОВЬЕ")
  self.stam = bar(-50, Color(0.85, 0.8, 0.55, 1), "ДЫХАНИЕ")
  self.batt = bar(-28, Color(0.35, 0.7, 1.0, 1), "ФОНАРЬ")
  self.film = U.label(ui, "", { anchor = U.BL, x = 20, y = -102, w = 360, h = 24, font = 18, color = Color(1, 0.85, 0.35, 1) })

  self.slot_labels, self.slot_back = {}, {}
  for i = 1, 5 do
    local y = -28 - (5 - i) * 30
    self.slot_back[i] = U.rect(ui, { anchor = U.BR, x = -16, y = y + 4, w = 290, h = 27, color = Color(0, 0, 0, 0.5) })
    self.slot_labels[i] = U.label(ui, "", { anchor = U.BR, x = -24, y = y + 1, w = 276, h = 22, align = 2, font = 15 })
  end

  self.title = U.label(ui, "", { anchor = U.TL, x = 18, y = 14, w = 600, h = 24, font = 18 })
  self.goal = U.label(ui, "", { anchor = U.TL, x = 18, y = 40, w = 600, h = 24, font = 15, color = Color(0.8, 0.78, 0.7, 1) })
  self.radio_box = U.rect(ui, { anchor = U.TR, x = -16, y = 14, w = 420, h = 74, color = Color(0, 0, 0, 0.6) })
  self.radio_who = U.label(self.radio_box, "", { x = 10, y = 6, w = 400, h = 18, font = 13, color = Color(0.55, 1, 0.55, 1) })
  self.radio_text = U.label(self.radio_box, "", { x = 10, y = 24, w = 400, h = 48, font = 15, wrap = true })
  self.radio_box.visible = false
  self.timer_label = U.label(ui, "", { anchor = U.TC, x = 0, y = 92, w = 800, h = 30, align = 1, font = 24, color = Color(1, 0.3, 0.2, 1) })
  self.prompt = U.label(ui, "", { anchor = U.C, x = 0, y = 70, w = 800, h = 28, align = 1, font = 19, color = Color(1, 0.92, 0.6, 1) })
  self.toast_labels = {}
  for i = 1, 4 do
    self.toast_labels[i] = U.label(ui, "", { anchor = U.C, x = 0, y = 110 + i * 26, w = 900, h = 24, align = 1, font = 18 })
  end

  -- всплывающий снимок
  self.pop = U.rect(ui, { anchor = U.CR, x = -24, y = -40, w = 280, h = 232, color = Color(0.92, 0.9, 0.84, 1) })
  self.pop_img = U.image(self.pop, "", { x = 8, y = 8, w = 264, h = 160, stretch = 0 })
  self.pop_text = U.label(self.pop, "", { x = 8, y = 172, w = 264, h = 22, align = 1, font = 15, color = Color(0.1, 0.05, 0.05, 1), outline = false })
  local _, set_stars = U.stars(self.pop, 0, { anchor = U.TC, y = 196, size = 28 })
  self.set_stars = set_stars
  self.pop.visible = false
  self.flash_rect = full(ui, Color(1, 1, 1, 0))
  return self
end

function H:toast(text, color)
  for _, t in ipairs(self.toasts) do
    if t.text == text then t.t = 2.6 return end
  end
  table.insert(self.toasts, 1, { text = text, color = color or Color(1, 1, 1, 1), t = 2.6 })
  self.toasts[5] = nil
end

function H:radio(who, text)
  self.radio_box.visible = true
  self.radio_who.text = "РАЦИЯ — " .. who
  self.radio_text.text = text
  self.radio_t = 6
end

function H:popup(path, caption, stars)
  self.pop.visible = true
  self.pop_t = 4.5
  self.pop_path, self.pop_wait = path, 0.35
  self.pop_img.texture = ""
  self.pop_text.text = caption
  self.set_stars(stars)
end

function H:overlay(kind, sec) self.ov[kind] = math.max(self.ov[kind] or 0, sec) end

-- частицы экранных эффектов
local function layer(self, kind, n, make)
  self.layers = self.layers or {}
  local l = self.layers[kind]
  if not l then
    l = U.group(self.fx)
    self.layers[kind] = { node = l, items = {} }
    for i = 1, n do self.layers[kind].items[i] = make(l, i) end
    return self.layers[kind]
  end
  return l
end

function H:update(dt, s)
  local G = self.G
  self.hp.value = s.hp
  self.stam.value = s.stamina
  self.batt.value = s.battery
  self.film.text = "ПЛЁНКА " .. s.film .. "    АПТЕЧКИ " .. s.medkits .. " [Q]"
  for i = 1, 5 do
    local sl = s.arsenal.slots[i]
    local l, b = self.slot_labels[i], self.slot_back[i]
    l.visible, b.visible = sl ~= nil, sl ~= nil
    if sl then
      local w = sl.w
      local amount = ""
      if w.ammo > 0 then amount = "  ×" .. sl.ammo
      elseif sl.max > 0 then amount = "  " .. math.floor(sl.charge / sl.max * 100) .. "%" end
      l.text = w.name .. amount .. "   [" .. i .. "]"
      local on = i == s.arsenal.cur
      l.font_color = on and Color(1, 0.9, 0.55, 1) or Color(0.75, 0.73, 0.7, 1)
      b.color = on and Color(0.3, 0.05, 0.04, 0.8) or Color(0, 0, 0, 0.45)
    end
  end
  -- сообщения
  for i = #self.toasts, 1, -1 do
    self.toasts[i].t = self.toasts[i].t - dt
    if self.toasts[i].t <= 0 then table.remove(self.toasts, i) end
  end
  for i = 1, 4 do
    local t, l = self.toasts[i], self.toast_labels[i]
    l.visible = t ~= nil
    if t then
      l.text = t.text
      l.font_color = t.color
      l.modulate = Color(1, 1, 1, math.min(1, t.t))
    end
  end
  if self.radio_t > 0 then
    self.radio_t = self.radio_t - dt
    if self.radio_t <= 0 then self.radio_box.visible = false end
  end
  if s.timer then
    self.timer_label.text = s.timer.label .. ": " .. string.format("%.1f", math.max(0, s.timer.t))
  else
    self.timer_label.text = ""
  end
  self.prompt.text = s.prompt or ""
  self.cross.visible = not s.viewfinder
  self.vf.visible = s.viewfinder
  if s.viewfinder then
    self.vf_info.text = "КАДРОВ: " .. s.film .. (s.subject and ("      В КАДРЕ: " .. s.subject) or "")
    self.vf_ready.text = s.recharge > 0 and "вспышка заряжается..." or "ЛКМ — СНИМАТЬ"
  end
  if self.pop.visible then
    self.pop_t = self.pop_t - dt
    if self.pop_wait then
      self.pop_wait = self.pop_wait - dt
      if self.pop_wait <= 0 then self.pop_img.texture = self.pop_path self.pop_wait = nil end
    end
    if self.pop_t <= 0 then self.pop.visible = false end
  end
  self.flash_rect.color = Color(1, 1, 1, math.max(0, s.white))

  -- тон экрана
  local r, g, b, a = 0, 0, 0, 0
  local function mix(cr, cg, cb, ca)
    if ca <= 0 then return end
    local na = a + ca * (1 - a)
    r = (r * a * (1 - ca) + cr * ca) / na
    g = (g * a * (1 - ca) + cg * ca) / na
    b = (b * a * (1 - ca) + cb * ca) / na
    a = na
  end
  if s.hp < 35 then mix(0.35, 0, 0, (35 - s.hp) / 35 * 0.28 * (0.75 + 0.25 * math.sin(G.time * 5))) end
  mix(0.45, 0, 0, s.pain * 0.45)
  local ov = self.ov
  for k, v in pairs(ov) do ov[k] = v - dt if ov[k] <= 0 then ov[k] = nil end end
  if ov.gas then mix(0.2, 0.35, 0.05, 0.22) end
  if ov.frost then mix(0.55, 0.75, 1.0, 0.16) end
  if ov.drain then mix(0.25, 0.0, 0.3, 0.2 + 0.08 * math.sin(G.time * 8)) end
  if ov.song then mix(0.1, 0.35, 0.45, 0.18 + 0.1 * math.sin(G.time * 4)) end
  if ov.web then mix(0.85, 0.85, 0.9, 0.14) end
  if ov.white then mix(1, 1, 1, math.min(1, ov.white * 1.6)) end
  if ov.enemy_flash then mix(1, 0.95, 0.9, math.min(1, ov.enemy_flash)) end
  self.tint.color = Color(r, g, b, a)

  -- письма
  if ov.letters then
    local l = layer(self, "letters", 7, function(p, i)
      local paper = U.rect(p, { anchor = U.C, x = math.random(-430, 430), y = math.random(-240, 240), w = 230, h = 150, color = Color(0.86, 0.82, 0.7, 0.97) })
      U.label(paper, U.pick({ "Адресат выбыл", "ТЫ СЛЕДУЮЩИЙ", "Вернуть отправителю", "Дорогой сынок...", "Откройте, это почта", "Мы знаем твой адрес", "ПОВЕСТКА" }),
        { x = 10, y = 55, w = 210, h = 40, align = 1, font = 18, color = Color(0.2, 0.05, 0.05, 1), outline = false })
      return paper
    end)
    l.node.visible = true
  elseif self.layers and self.layers.letters then
    self.layers.letters.node:queue_free()
    self.layers.letters = nil
  end
  -- помехи
  local st = s.static or 0
  if st > 0.05 or ov.static then
    local l = layer(self, "static", 90, function(p)
      return U.rect(p, { x = 0, y = 0, w = 30, h = 2, color = Color(1, 1, 1, 0.4) })
    end)
    l.node.visible = true
    for i, it in ipairs(l.items) do
      it.visible = i <= 90 * math.min(1, st + 0.1)
      it.position = Vector2(math.random(0, 1500), math.random(0, 720))
      it.size = Vector2(math.random(3, 120), math.random(1, 3))
      it.color = Color(math.random(), math.random(), math.random(), 0.35)
    end
  elseif self.layers and self.layers.static then
    self.layers.static.node.visible = false
  end
end

return H
