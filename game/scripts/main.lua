-- «Мико и Сердце Джунглей»: состояния игры, камера, ввод и связь всех частей.
local U = require("res://scripts/util.lua")
local World = require("res://scripts/world.lua")
local E = require("res://scripts/entities.lua")
local S = require("res://scripts/segments.lua")
local L = require("res://scripts/levels.lua")
local B = require("res://scripts/bosses.lua")
local P = require("res://scripts/player.lua")
local UI = require("res://scripts/ui.lua")
local Fx = require("res://scripts/fx.lua")
local Au = require("res://scripts/audio.lua")
local Sv = require("res://scripts/save.lua")
local St = require("res://scripts/story.lua")
local Hub = require("res://scripts/hub.lua")

local TAU = U.TAU
local ORDER = { "drummer", "frog", "beetle", "morok" }

local root, ui, fx, au, save
local cam, env, sun, water, motes
local g = { time = 0, god = false }
local mode = "title"      -- title | hub | level | boss | results | credits
local level, chapter, run -- текущий уровень, глава и статистика забега
local camS = { h = 0, yawOff = 0, pitch = 0.36, idle = 9, ty = 0, x = 0, y = 5, z = 10, shake = 0, pi = 1 }
local prevAxis = {}
local timers = {}

local function after(t, fn) timers[#timers + 1] = { t = t, fn = fn, world = g.world } end
local function persist() Sv.write(save) end

local function abilities()
  return { double = save.bosses.drummer or false, dash = save.bosses.frog or false, light = save.bosses.beetle or false }
end

-- ───────────── что открыто ─────────────
local function chapterOpen(ch) return ch == 1 or save.bosses[ORDER[ch - 1]] == true end
local function levelOpen(lv)
  if not chapterOpen(lv.ch) then return false end
  if lv.trial then return Sv.fireflyCount(save) >= lv.need end
  local n = tonumber(string.sub(lv.id, 3))
  return n == 1 or save.done[lv.ch .. "-" .. (n - 1)] == true
end
local function bossOpen(ch) return chapterOpen(ch) and save.done[ch .. "-3"] == true end
local function progressChapter()
  for i = 1, 4 do if not save.bosses[ORDER[i]] then return i end end
  return 5
end

-- ───────────── сцена ─────────────
local function applyTheme(th)
  env.sky_top_color = Color(th.skyTop[1], th.skyTop[2], th.skyTop[3])
  env.sky_horizon_color = Color(th.skyHor[1], th.skyHor[2], th.skyHor[3])
  env.ground_horizon_color = Color(th.skyHor[1] * 0.7, th.skyHor[2] * 0.75, th.skyHor[3] * 0.7)
  env.ground_bottom_color = Color(th.fog[1] * 0.3, th.fog[2] * 0.3, th.fog[3] * 0.3)
  env.fog_light_color = Color(th.fog[1], th.fog[2], th.fog[3])
  env.fog_density = th.fogDensity
  env.ambient_light_energy = th.ambient
  env.clouds_enabled = th.clouds or false
  sun.light_color = Color(th.sun[1], th.sun[2], th.sun[3])
  sun.light_energy = th.sunEnergy
  sun.rotation = Vector3(th.sunRot[1], th.sunRot[2], 0)
  if water then water:queue_free() end
  water = MeshInstance3D.new("water")
  water.mesh = 5
  water.plane_size = Vector2(420, 420)
  local c = th.water
  if th.lava then
    water.albedo_texture = "res://assets/tex/lava.jpg"
    water.albedo_color = Color(1, 1, 1)
    water.shading_mode = 0
    water.uv1_scale = Vector3(18, 18, 1)
  else
    water.albedo_color = Color(c[1], c[2], c[3], c[4])
    water.transparency = 2
    water.water = true
    water.roughness = 0.08
    water.refraction = 0.12
  end
  water.cast_shadow = false
  root:add_child(water)
  fx:ambient(th.particles, th.lava)
end

local function newWorld(themeId, seed)
  if g.world then g.world:destroy() end
  timers = {}
  fx:clear()
  local th = L.themes[themeId]
  local w = World.new(root, th, seed)
  g.world = w
  applyTheme(th)
  return w
end

local function spawnPlayer(w)
  if g.player then g.player.m.root:queue_free() end
  g.player = P.new(root, save.hat, abilities())
  g.player:spawn(w.spawnX, w.spawnY + 0.05, w.spawnZ, w.spawnH)
  g.check = { w.spawnX, w.spawnY + 0.05, w.spawnZ, w.spawnH }
end

local function snapCamera(h)
  local p = g.player
  camS.h, camS.yawOff, camS.pitch, camS.idle, camS.pi = h, 0, 0.36, 9, 1
  camS.ty = p.y
  camS.x, camS.y, camS.z = p.x - math.sin(h) * 8, p.y + 4, p.z + math.cos(h) * 8
end

local function waterLevel(w)
  -- шаг в один тайл текстуры, чтобы лава не «ехала» вместе с игроком
  water.position = Vector3(math.floor(g.player.x / 23.3333) * 23.3333, w.killY, math.floor(g.player.z / 23.3333) * 23.3333)
  if w.theme.lava then water.uv1_offset = Vector3(g.time * 0.012 % 1, g.time * 0.007 % 1, 0) end
end

-- ───────────── интерфейс g для объектов ─────────────
g.sfx = function(name, x, z)
  if x and g.player and U.dist2(x, z, g.player.x, g.player.z) > 24 then return end
  au:play(name)
end
g.hint = function(text) ui:hint(text) end
g.say = function(who, text) ui:hint(who .. ": «" .. text .. "»", 4.5) au:play("talk", St.speakers[who] and St.speakers[who].pitch or 1) end
g.shake = function(a, x, z)
  if x and g.player then a = a * math.max(0, 1 - U.dist2(x, z, g.player.x, g.player.z) / 28) end
  camS.shake = math.min(0.9, math.max(camS.shake, a))
end
g.checkpoint = function(x, y, z, h)
  g.check = { x, y + 0.1, z, h }
  g.player.hp = g.player.maxHp
  ui:hint("Фонарик зажжён")
end

g.attack = function(kind, x, y, z, r)
  local ents = g.world.ents
  for i = 1, #ents do
    local e = ents[i]
    if e and not e.dead and e.hit and (not e.hitStamp or g.time - e.hitStamp > 0.42) then
      local reach = r + (e.hitR or 0.4)
      if math.abs(e.x - x) < reach and math.abs(e.z - z) < reach and U.dist2(e.x, e.z, x, z) < reach and math.abs(e.y - (y - 0.3)) < (e.hitH or 1.5) then
        e.hitStamp = g.time
        e:hit(g, kind)
      end
    end
  end
end

g.collect = function(kind, e)
  if kind == "spark" then
    run.sparks = run.sparks + 1
    save.sparks = save.sparks + 1
    run.combo = (g.time - (run.lastSpark or -9) < 0.8) and math.min((run.combo or 0) + 1, 10) or 0
    run.lastSpark = g.time
    au:play("spark", 1 + run.combo * 0.04)
    fx:burst(e.x, e.y, e.z, "spark")
  elseif kind == "firefly" then
    run.flies[e.id] = true
    au:play("firefly")
    fx:burst(e.x, e.y, e.z, "magic")
    ui:hint("Светлячок найден!")
    if level and not level.trial then
      save.fireflies[level.id] = save.fireflies[level.id] or {}
      save.fireflies[level.id][e.id] = true
      persist()
    end
  elseif kind == "page" and level then
    au:play("page")
    fx:burst(e.x, e.y, e.z, "magic")
    run.page = true
    save.pages[level.id] = true
    persist()
    if St.pages[level.id] then ui:say({ { "", "Страница памяти\n" .. St.pages[level.id] } }) end
  end
end

g.respawn = function()
  local c = g.check
  local w = g.world
  g.player:spawn(c[1], c[2], c[3], c[4])
  g.player.lastVine = nil
  for _, v in ipairs(w.vines or {}) do v.held = false end
  for _, e in ipairs(w.ents) do
    if e.reset then e.reset() end
    if e.projectile then E.kill(e) end
  end
  ui:fade(1)
  snapCamera(mode == "boss" and 0 or c[4])
  if run then run.deaths = run.deaths + 1 end
end

-- ───────────── меню ─────────────
local startHub, startLevel, startBoss, openMap, openTitle, pauseMenu, openShop, openOptions, startCredits

local function closeMenu()
  ui:closeMenu()
  g.paused = false
end

openOptions = function(back)
  local function onoff(v) return v and "вкл" or "выкл" end
  local function build()
    ui:menu({
      title = "Настройки", dim = 0.6, top = 220, back = back,
      items = {
        { text = "Музыка: " .. onoff(save.music), fn = function() save.music = not save.music au:setEnabled(save.music, save.sound) persist() build() end },
        { text = "Звуки: " .. onoff(save.sound), fn = function() save.sound = not save.sound au:setEnabled(save.music, save.sound) persist() build() end },
        { text = string.format("Чувствительность камеры: %.2f", save.sens), fn = function() save.sens = save.sens >= 2 and 0.5 or save.sens + 0.25 persist() build() end },
        { text = "Инверсия по вертикали: " .. onoff(save.invert), fn = function() save.invert = not save.invert persist() build() end },
        { text = "Назад", fn = back },
      },
      itemW = 480,
    }, true)
  end
  build()
end

openShop = function(back)
  local function build()
    local items = {}
    for _, h in ipairs(St.hats) do
      local owned = save.hats[h.id]
      local text = h.name .. (owned and (save.hat == h.id and "  — надета" or "") or ("  — " .. h.price .. " искр"))
      items[#items + 1] = { text = text, disabled = not owned and save.sparks < h.price, fn = function()
        if not save.hats[h.id] then
          save.sparks = save.sparks - h.price
          save.hats[h.id] = true
          au:play("buy")
        end
        save.hat = h.id
        P.setHat(g.player.m, h.id)
        persist()
        build()
      end }
    end
    items[#items + 1] = { text = "Назад", fn = back }
    ui:menu({ title = "Лавка шляп", sub = "Искорок в кармане: " .. save.sparks, dim = 0.25, items = items, back = back,
      itemW = 440, itemH = 44, x = -360, top = 190, fontSize = 22 }, true)
  end
  camS.shopView = true
  local old = back
  back = function() camS.shopView = false old() end
  build()
end

openMap = function(focusChapter, back)
  local items = {}
  local start
  for _, lv in ipairs(L.list) do
    local row = lv.trial and 5 or tonumber(string.sub(lv.id, 3))
    local open = levelOpen(lv)
    local text
    if lv.trial then
      text = open and (lv.name .. (save.done[lv.id] and "  — пройдено" or "")) or ("Нужно светлячков: " .. lv.need)
    else
      local n = 0
      for _, v in pairs(save.fireflies[lv.id] or {}) do if v then n = n + 1 end end
      text = open and (lv.name .. (save.done[lv.id] and " (пройден)" or "") .. "\nсветлячки " .. n .. "/3" .. (save.pages[lv.id] and " · стр." or "")) or "закрыто"
    end
    items[#items + 1] = { text = text, col = lv.ch, row = row, disabled = not open, fn = function() closeMenu() startLevel(lv) end }
    if focusChapter == lv.ch and open and not save.done[lv.id] and not start and not lv.trial then start = #items end
  end
  for ch = 1, 4 do
    local open = bossOpen(ch)
    local names = { "БОСС: Бум-Бума", "БОСС: Квакуша", "БОСС: Кузьмич", "БОСС: Морок" }
    items[#items + 1] = { text = open and (names[ch] .. (save.bosses[ORDER[ch]] and " (побеждён)" or "")) or "босс: закрыто", col = ch, row = 4, disabled = not open,
      fn = function() closeMenu() startBoss(ch) end }
    if focusChapter == ch and open and not save.bosses[ORDER[ch]] and not start then start = #items end
  end
  ui:menu({ title = "Карта джунглей", sub = "Заросли            Топи            Корни            Крона", items = items, grid = 4, dim = 0.75,
    itemW = 290, itemH = 68, top = 200, titleY = 40, fontSize = 20, start = start, back = back,
    footer = "Светлячков: " .. Sv.fireflyCount(save) .. " / 36      Искорок: " .. save.sparks .. "      Esc — назад" })
  g.paused = true
  Input.mouse_mode = Input.MOUSE_MODE_VISIBLE
end

pauseMenu = function()
  g.paused = true
  local function resume() closeMenu() end
  local items = { { text = "Продолжить", fn = resume } }
  if mode == "level" or mode == "boss" then
    items[#items + 1] = { text = "К последнему фонарику", fn = function() closeMenu() g.respawn() end }
    items[#items + 1] = { text = "Вернуться в деревню", fn = function() closeMenu() startHub() end }
  else
    items[#items + 1] = { text = "Карта джунглей", fn = function() openMap(progressChapter(), pauseMenu) end }
  end
  items[#items + 1] = { text = "Настройки", fn = function() openOptions(pauseMenu) end }
  items[#items + 1] = { text = "Главное меню", fn = function() closeMenu() openTitle() end }
  items[#items + 1] = { text = "Выйти из игры", fn = function() persist() get_tree():quit() end }
  ui:menu({ title = "Пауза", dim = 0.55, items = items, back = resume,
    footer = "WASD — бег · мышь — камера · Пробел — прыжок/паря · ЛКМ/J — вихрь · C/Ctrl — удар вниз · Shift/ПКМ — рывок · Q — свет · E — действие · R — к фонарику" })
  Input.mouse_mode = Input.MOUSE_MODE_VISIBLE
end

-- ───────────── хаб ─────────────
startHub = function()
  mode, level, run = "hub", nil, { sparks = 0, flies = {}, deaths = 0 }
  local pc = progressChapter()
  local w = newWorld(1, 4242) -- деревня всегда светлая
  Hub.build(w, {
    chapterOpen = chapterOpen, progress = pc, fireflies = Sv.fireflyCount(save),
    portal = function(ch) openMap(ch, closeMenu) end,
    talk = function()
      local lines = {}
      for _, l in ipairs(St.hub[pc] or St.hub[5]) do lines[#lines + 1] = l end
      lines[#lines + 1] = { "Бабушка Мшанка", St.chats[1 + math.floor(g.time) % #St.chats] }
      ui:say(lines, function()
        g.paused = true
        Input.mouse_mode = Input.MOUSE_MODE_VISIBLE
        ui:menu({ title = "Бабушка Мшанка", titleSize = 36, dim = 0.3, back = closeMenu, items = {
          { text = "Лавка шляп", fn = function() openShop(closeMenu) end },
          { text = "Карта джунглей", fn = function() openMap(math.min(pc, 4), closeMenu) end },
          { text = "Пока, бабушка!", fn = closeMenu },
        } })
      end)
    end,
  })
  spawnPlayer(w)
  snapCamera(0)
  ui:boss(nil)
  ui:setHud(true)
  ui:fade(1)
  au:music("hub")
  persist()
  if pc <= 4 and save.seen.hubChapter ~= pc and pc > 1 then
    save.seen.hubChapter = pc
    after(0.8, function() ui:say(St.chapters[pc].intro) end)
  end
end

-- ───────────── уровни ─────────────
startLevel = function(lv)
  mode, level, chapter = "level", lv, lv.ch
  run = { sparks = 0, flies = {}, page = false, deaths = 0, t = 0 }
  local w = newWorld(lv.ch, lv.index * 977)
  w.viewDist = 115
  lv.build(w, S)
  w:scenery()
  spawnPlayer(w)
  snapCamera(w.spawnH)
  ui:boss(nil)
  ui:setHud(true)
  ui:fade(1.2)
  au:music(w.theme.music)
  ui:banner(lv.name, lv.trial and "Испытание" or (St.chapters[lv.ch].title .. " · уровень " .. lv.id), 3.2)
  local intro = St.chapters[lv.ch].intro
  if lv.id == lv.ch .. "-1" and save.seen["intro" .. lv.ch] ~= true and lv.ch == 1 then
    save.seen["intro" .. lv.ch] = true
    ui:say(intro)
  end
end

local function formatTime(t) return string.format("%d:%05.2f", math.floor(t / 60), t % 60) end

local function finishLevel()
  if mode ~= "level" then return end
  mode = "results"
  au:music(nil)
  au:play("win")
  local lv = level
  save.done[lv.id] = true
  local best = save.best[lv.id]
  local record = not best or run.t < best
  if record then save.best[lv.id] = run.t end
  persist()
  local n = 0
  for _, v in pairs(save.fireflies[lv.id] or {}) do if v then n = n + 1 end end
  local sub = "Собрано искорок: " .. run.sparks
  if not lv.trial then sub = sub .. "     Светлячки: " .. n .. " из " .. g.world.fireflyTotal end
  sub = sub .. "\nВремя: " .. formatTime(run.t) .. (record and "  — рекорд!" or "") .. "     Падений: " .. run.deaths
  local items = {}
  local num = tonumber(string.sub(lv.id, 3))
  if not lv.trial and num < 3 then
    items[#items + 1] = { text = "Следующий уровень", fn = function() closeMenu() startLevel(L.byId[lv.ch .. "-" .. (num + 1)]) end }
  elseif not lv.trial and not save.bosses[ORDER[lv.ch]] then
    items[#items + 1] = { text = "К хранителю!", fn = function() closeMenu() startBoss(lv.ch) end }
  end
  items[#items + 1] = { text = "В деревню", fn = function() closeMenu() startHub() end }
  items[#items + 1] = { text = "Пройти ещё раз", fn = function() closeMenu() startLevel(lv) end }
  g.paused = true
  Input.mouse_mode = Input.MOUSE_MODE_VISIBLE
  ui:menu({ title = "Уровень пройден!", sub = sub, dim = 0.45, items = items, top = 280 })
end
g.finish = function() finishLevel() end

-- ───────────── боссы ─────────────
startBoss = function(ch)
  mode, level, chapter = "boss", nil, ch
  run = { sparks = 0, flies = {}, deaths = 0, t = 0 }
  local w = newWorld(ch, 7000 + ch)
  w.viewDist = 140
  B.build(w, ORDER[ch])
  w.killY = -5
  w:scenery(26)
  spawnPlayer(w)
  snapCamera(0)
  ui:setHud(true)
  ui:fade(1.2)
  au:music(ch == 4 and "final" or "boss")
  ui:banner(w.boss.name, St.chapters[ch].title, 3.5)
  if ch == 4 then g.player.lightT = 0 end
  local lines = {}
  if ch == 4 or not save.seen["intro" .. ch] then
    save.seen["intro" .. ch] = true
  end
  local bi = B.intro[ORDER[ch]]
  lines[#lines + 1] = bi
  ui:say(lines)
end

g.bossDefeated = function(boss)
  local ch = chapter
  local kind = ORDER[ch]
  au:music(nil)
  au:play("win")
  g.player.inv = 99
  g.shake(0.7)
  for i = 1, 8 do
    after(i * 0.18, function() fx:burst(boss.wx + math.sin(i * 2.4) * 2, boss.wy + (i % 3), boss.wz + math.cos(i * 2.4) * 2, i % 2 == 0 and "magic" or "poof") au:play("pop", 0.7 + i * 0.08) end)
  end
  after(2.2, function()
    local first = not save.bosses[kind]
    save.bosses[kind] = true
    save.sparks = save.sparks + 100
    persist()
    if ch == 4 then
      au:music("credits")
      ui:say(St.ending, function() startCredits() end)
    else
      local chap = St.chapters[ch]
      au:music("hub")
      ui:say(first and chap.outro or { { "", "Хранитель снова пришёл в себя. +100 искорок!" } }, function()
        if first then ui:say({ { "", chap.unlockText } }, function() startHub() end) else startHub() end
      end)
    end
  end)
end

startCredits = function()
  mode = "credits"
  g.paused = true
  Input.mouse_mode = Input.MOUSE_MODE_VISIBLE
  local n = Sv.fireflyCount(save)
  ui:menu({ title = "Конец", dim = 0.55, titleSize = 72,
    sub = "Мико и Сердце Джунглей. Спасибо, что дошли до конца!\nСветлячков: " .. n .. " / 36",
    top = 330, items = { { text = "Вернуться в деревню", fn = function() closeMenu() startHub() end } },
    footer = "Модели, музыка и звуки созданы для этой игры · природные материалы — Poly Haven (CC0) · движок Quanta" })
end

-- ───────────── главное меню ─────────────
openTitle = function()
  mode, level = "title", nil
  local w = newWorld(1, 4242)
  Hub.build(w, { title = true, chapterOpen = chapterOpen, progress = progressChapter(), fireflies = Sv.fireflyCount(save), portal = function() end, talk = function() end })
  spawnPlayer(w)
  g.player:spawn(0, 0.05, 2.2, math.pi)
  ui:boss(nil)
  ui:setHud(false)
  ui:fade(1.4)
  au:music("title")
  g.paused = false
  Input.mouse_mode = Input.MOUSE_MODE_VISIBLE
  local function main()
    local items = {}
    if save.started then items[#items + 1] = { text = "Продолжить", fn = function() closeMenu() startHub() end } end
    items[#items + 1] = { text = "Новая игра", fn = function()
      local function new()
        local keep = { music = save.music, sound = save.sound, sens = save.sens, invert = save.invert }
        save = Sv.fresh()
        for k, v in pairs(keep) do save[k] = v end
        save.started = true
        persist()
        closeMenu()
        ui:fade(1)
        ui:say(St.prologue, function() startHub() end)
      end
      if not save.started then new() return end
      ui:menu({ title = "Начать заново?", sub = "Весь прогресс будет стёрт.", dim = 0.6, back = main, items = {
        { text = "Нет, вернуться", fn = main }, { text = "Да, новая игра", fn = new } } })
    end }
    items[#items + 1] = { text = "Настройки", fn = function() openOptions(main) end }
    items[#items + 1] = { text = "Выйти", fn = function() get_tree():quit() end }
    ui:menu({ title = "Мико и Сердце Джунглей", titleSize = 66, titleY = 70, items = items, top = 446, x = 0, itemW = 340, itemH = 48,
      footer = "Приключение маленького ростка в четырёх главах" })
  end
  main()
end

-- ───────────── ввод ─────────────
local function just(a) return Input.is_action_just_pressed(a) end
local function held(a) return Input.is_action_pressed(a) end

local function readInput()
  local ix = Input.get_action_strength("move_right") - Input.get_action_strength("move_left")
  local iy = Input.get_action_strength("move_forward") - Input.get_action_strength("move_back")
  local l = math.sqrt(ix * ix + iy * iy)
  if l < 0.2 then ix, iy = 0, 0 elseif l > 1 then ix, iy = ix / l, iy / l end
  return ix, iy
end

-- ───────────── камера ─────────────
local function updateCamera(dt)
  local p = g.player
  local w = g.world
  if mode == "title" then
    -- Мико посреди деревни смотрит в камеру, камера плавно покачивается
    local a = math.sin(g.time * 0.11) * 0.55
    camS.x, camS.y, camS.z = math.sin(a) * 6.4, 2.3, 1 + math.cos(a) * 6.4
    cam.position = Vector3(camS.x, camS.y, camS.z)
    cam:look_at(Vector3(0, 0.75, 1))
    p.yaw = a * 0.7
    return
  end
  if camS.shopView then
    cam.position = Vector3(p.x + math.sin(p.yaw + 0.5) * 3.6, p.y + 1.9, p.z + math.cos(p.yaw + 0.5) * 3.6)
    cam:look_at(Vector3(p.x - math.cos(p.yaw + 0.5) * 0.9, p.y + 1.0, p.z + math.sin(p.yaw + 0.5) * 0.9))
    return
  end

  -- мышь и правый стик
  local look = Input.get_mouse_motion()
  local sx = Input.get_action_strength("look_right") - Input.get_action_strength("look_left")
  local sy = Input.get_action_strength("look_down") - Input.get_action_strength("look_up")
  local mx, my = look.x, look.y
  if Input.mouse_mode ~= Input.MOUSE_MODE_CAPTURED then mx, my = 0, 0 end
  if not g.paused and not ui:talking() then
    camS.yawOff = camS.yawOff + (mx * 0.0032 + sx * 2.6 * dt) * save.sens
    camS.pitch = U.clamp(camS.pitch + (my * 0.0028 + sy * 1.6 * dt) * save.sens * (save.invert and -1 or 1), -0.15, 1.15)
    if math.abs(mx) + math.abs(my) > 0.5 or math.abs(sx) + math.abs(sy) > 0.1 then camS.idle = 0 else camS.idle = camS.idle + dt end
  end

  local baseH, dist = camS.h, 8.2
  if mode == "boss" and w.boss then
    dist = 10.5
    local bx, bz = w.boss.wx or 0, w.boss.wz or -10
    local tx, tz = bx * 0.7, bz * 0.7 - 2
    local dx, dz = tx - p.x, tz - p.z
    if dx * dx + dz * dz > 6 then baseH = U.lerpAngle(camS.h, math.atan(dx, -dz), math.min(1, dt * 1.6)) end
  else
    -- курс уровня: ближайшая точка пути вокруг текущей
    local path = w.path
    if #path > 0 then
      local best, bd = camS.pi, 1e9
      for i = math.max(1, camS.pi - 3), math.min(#path, camS.pi + 6) do
        local q = path[i]
        local d = U.dist2(q.x, q.z, p.x, p.z) + math.abs(q.y - p.y) * 1.5
        if d < bd then best, bd = i, d end
      end
      if bd > 25 then
        for i = 1, #path do
          local q = path[i]
          local d = U.dist2(q.x, q.z, p.x, p.z) + math.abs(q.y - p.y) * 1.5
          if d < bd then best, bd = i, d end
        end
      end
      camS.pi = best
      local q = path[math.min(#path, best + 1)]
      local target = q.h
      if q.act == "climb" or path[best].act == "climb" then target = math.atan(q.x - p.x, -(q.z - p.z)) end
      baseH = U.lerpAngle(camS.h, mode == "hub" and camS.h or target, math.min(1, dt * 2.4))
    end
  end
  camS.h = baseH
  if camS.idle > 2.5 and mode ~= "hub" then camS.yawOff = U.lerpAngle(camS.yawOff % TAU, 0, math.min(1, dt * 1.8)) end

  local h = camS.h + camS.yawOff
  local fxd, fzd = math.sin(h), -math.cos(h)
  local follow = (p.ground or p.rail or p.vine or p.flight) and 7 or (p.y < camS.ty and 6 or 1.6)
  camS.ty = camS.ty + (p.y - camS.ty) * math.min(1, dt * follow)
  camS.ty = U.clamp(camS.ty, p.y - 3.5, p.y + 3.5)
  if p.dead then camS.ty = math.max(camS.ty, w.killY + 3) end
  local cp, sp = math.cos(camS.pitch), math.sin(camS.pitch)
  local gx = p.x - fxd * dist * cp
  local gy = camS.ty + 1.6 + dist * sp
  local gz = p.z - fzd * dist * cp
  local k = math.min(1, dt * 14)
  camS.x, camS.y, camS.z = U.lerp(camS.x, gx, k), U.lerp(camS.y, gy, k), U.lerp(camS.z, gz, k)
  local sh = camS.shake
  camS.shake = math.max(0, sh - dt * 1.8)
  cam.position = Vector3(camS.x + math.sin(g.time * 71) * sh * 0.3, camS.y + math.sin(g.time * 93) * sh * 0.3, camS.z)
  cam:look_at(Vector3(p.x + fxd * 2.2, camS.ty + 1.25, p.z + fzd * 2.2))
end

-- ───────────── цикл ─────────────
local function updateEntities(dt)
  local w, p = g.world, g.player
  local ents = w.ents
  local n = #ents
  local dead = 0
  for i = 1, n do
    local e = ents[i]
    if w ~= g.world then return end
    if e.dead then dead = dead + 1
    elseif e.update and (e.always or (math.abs(e.x - p.x) < e.range and math.abs(e.z - p.z) < e.range)) then
      e:update(g, dt)
    end
  end
  if dead > 40 then
    local keep = {}
    for i = 1, #ents do if not ents[i].dead then keep[#keep + 1] = ents[i] end end
    w.ents = keep
  end
  if w.pendingOpen then
    w.pendingOpen.open(g)
    ui:hint("Путь свободен!")
    w.pendingOpen = nil
  end
end

function _process(dt)
  dt = math.min(dt, 1 / 30)
  local inMenu = ui:inMenu()
  local talking = ui:talking()

  local uiIn = {
    up = just("ui_up") or just("move_forward"),
    down = just("ui_down") or just("move_back"),
    left = just("ui_left") or just("move_left"),
    right = just("ui_right") or just("move_right"),
    accept = just("ui_accept"), back = just("ui_cancel"),
    advance = just("jump") or just("interact") or just("ui_accept") or just("fire"),
  }
  if not inMenu and not talking and just("pause") and (mode == "hub" or mode == "level" or mode == "boss") then
    pauseMenu()
    uiIn.back = false
    inMenu = true
  end
  ui:update(dt, uiIn)

  -- курсор захвачен только во время самой игры
  local playing = (mode == "hub" or mode == "level" or mode == "boss") and not ui:inMenu() and not ui:talking()
  Input.mouse_mode = playing and Input.MOUSE_MODE_CAPTURED or Input.MOUSE_MODE_VISIBLE

  local frozen = g.paused or ui:talking() or talking or inMenu
  if not frozen or mode == "title" then
    g.time = g.time + dt
    for i = #timers, 1, -1 do
      local t = timers[i]
      if t then
        t.t = t.t - dt
        if t.t <= 0 then table.remove(timers, i) if t.world == g.world then t.fn() end end
      end
    end
  end

  local p = g.player
  if not frozen and mode ~= "title" and mode ~= "results" and mode ~= "credits" then
    local ix, iy = readInput()
    local h = camS.h + camS.yawOff
    local fxd, fzd = math.sin(h), -math.cos(h)
    local ctl = {
      mx = math.cos(h) * ix + fxd * iy, mz = math.sin(h) * ix + fzd * iy,
      jump = just("jump"), jumpHeld = held("jump"), spin = just("fire"), pound = just("pound"),
      dash = just("dash"), light = just("light"),
    }
    if just("restart") and mode ~= "hub" and not p.dead then p:die(g) end
    local world = g.world
    updateEntities(dt)
    if world == g.world then p:update(g, dt, ctl) end
    if run and run.t then run.t = run.t + dt end
    if mode == "hub" and world == g.world then Hub.update(g, dt, just("interact")) end
    if world == g.world then g.world:cull(p.x, p.z) end
  elseif mode == "title" then
    updateEntities(dt)
    p:animate(g, dt, {})
  elseif not (g.paused or inMenu) then
    p:animate(g, 0, {})
  end

  p = g.player
  updateCamera(dt)
  waterLevel(g.world)
  fx:update(dt, p.x, p.y, p.z)

  if mode ~= "title" then
    local flies = run and run.flies or {}
    local saved = level and save.fireflies[level.id] or {}
    ui:updateHud(math.max(0, p.hp), save.sparks, { flies[1] or saved[1], flies[2] or saved[2], flies[3] or saved[3] },
      level and save.pages[level.id], mode == "level" and not level.trial)
  end
  local boss = mode == "boss" and g.world.boss
  if boss then ui:boss(boss.name, boss.hp, boss.max) end
end

function _ready()
  root = self
  save = Sv.load()
  env = WorldEnvironment.new("env")
  env.background_mode = 2
  env.tonemap_mode = 4
  env.tonemap_exposure = 1.05
  env.ssao_enabled = true
  env.glow_enabled = true
  env.glow_intensity = 0.7
  env.fog_enabled = true
  env.fog_height = 2
  env.adjustment_enabled = true
  env.adjustment_saturation = 1.14
  env.adjustment_contrast = 1.04
  env.vignette = 0.25
  root:add_child(env)
  sun = DirectionalLight3D.new("sun")
  sun.shadow_enabled = true
  sun.directional_shadow_max_distance = 70
  root:add_child(sun)
  cam = Camera3D.new("camera")
  cam.fov = 62
  cam.far = 700
  root:add_child(cam)
  cam:make_current()
  au = Au.new(root)
  au:setEnabled(save.music, save.sound)
  fx = Fx.new(root)
  g.fx = {
    burst = function(x, y, z, kind) fx:burst(x, y, z, kind) end,
    ring = function(x, y, z, r) fx:ring(x, y, z, r) end,
  }
  ui = UI.new(root, function(n, pitch) au:play(n, pitch) end)
  openTitle()
end
