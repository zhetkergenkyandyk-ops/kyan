-- выезд на локацию: игрок, фотоаппарат, монстры
local U = require("scripts/util")
local A = require("scripts/audio")
local S = require("scripts/save")
local Builder = require("scripts/builder")
local Mon = require("scripts/monsters")
local Ars = require("scripts/arsenal")
local Hud = require("scripts/hud")
local LOC = require("data/locations")
local DB = require("data/monsters")
local BOSS = require("data/boss")

local Game = {}

local app, root, ui, G, hud, ars, loc
local player, cam, lamp, flash_light
local P        -- состояние игрока
local particles, projectiles, puddles, clouds, drops
local shots    -- снимки за выезд
local rings

local function set_mouse_mode_safe(m) Input.set_mouse_mode(m) end
local panel    -- открытая панель (пауза, досье, фургон)
local mouse_dx, mouse_dy = 0, 0

local EYE = 1.62

------------------------------------------------------------------ помощники мира
local function eye() local p = player.global_position return Vector3(p.x, p.y + P.eye + P.bob.y, p.z) end
local function look_dir()
  local cp = math.cos(P.pitch)
  return Vector3(-math.sin(P.yaw) * cp, math.sin(P.pitch), -math.cos(P.yaw) * cp)
end

local function ray_exclude()
  local ex = { player }
  for _, m in ipairs(G.monsters) do if not m.gone then ex[#ex + 1] = m.body end end
  return ex
end

local function los(a, b) return Physics.raycast(a, b, ray_exclude()) == nil end

local function angle_to(point)
  local to = point - eye()
  local l = to:length()
  if l < 0.001 then return 0, 0 end
  return math.deg(math.acos(U.clamp((to / l):dot(look_dir()), -1, 1))), l
end

local function observed_point(p)
  local a, d = angle_to(p)
  local limit = P.viewfinder and 25 or 46
  return a < limit and d < 34 and los(eye(), p)
end

local function particle(node, vel, life, grav, grow)
  particles[#particles + 1] = { node = node, vel = vel, life = life, max = life, grav = grav or 0, grow = grow }
  if #particles > 260 then
    particles[1].node:queue_free()
    table.remove(particles, 1)
  end
end

local function dot(pos, size, color, glow, energy)
  return Builder.mesh(1, pos, { size = Vector3(size, size, size), color = color, glow = glow, energy = energy, noshadow = true }, root)
end

------------------------------------------------------------------ интерфейс для монстров и оружия
local function make_api()
  G = { root = root, builder = Builder, monsters = {}, time = 0 }
  G.player_pos = function() return U.flat(player.global_position) end
  G.player_eye = eye
  G.player_yaw = function() return P.yaw end
  G.player_vel = function() return P.vel end
  G.look_dir = look_dir
  G.bob = function() return P.bob end
  G.sprinting = function() return P.sprinting end
  G.crouching = function() return P.crouching end
  G.noise = function() return P.noise end
  G.make_noise = function(v) P.noise = math.max(P.noise, v) end
  G.los = los
  G.ray_exclude = ray_exclude
  G.observed_point = observed_point
  G.observed = function(m)
    if m.hidden or m.under then return false end
    return observed_point(m:chest()) or observed_point(m:head())
  end
  G.flashlight_on = function() return P.lamp_on and P.battery > 0 and P.blackout <= 0 end
  G.flashlight_hits = function(m)
    if not G.flashlight_on() or m.under then return false end
    local a, d = angle_to(m:chest())
    return a < 24 and d < 17 and los(eye(), m:chest())
  end
  G.uv_on = function(m) return (m.uv or 0) > 0 end
  G.camera_raised = function() return P.viewfinder end
  G.hurt = function(n, src, silent)
    if P.dead or P.hp <= 0 then return end
    for _, sl in ipairs(ars.slots) do if sl.w.kind == "passive" then n = n * 0.67 end end
    P.hp = P.hp - n
    if silent then
      P.pain = math.max(P.pain, 0.25)
    else
      P.pain = 1
      A.play("pain", 0, randf_range(0.9, 1.1))
      A.play("flesh", -2)
      G.shake(0.05, 0.35)
      for i = 1, 5 do G.blood_drop(G.player_pos() + Vector3(randf_range(-0.5, 0.5), 0, randf_range(-0.5, 0.5))) end
      if math.random() < 0.25 then hud:radio(BOSS.name, U.pick(BOSS.radio.hurt)) end
    end
    if P.hp <= 0 then
      P.hp = 0
      P.dead = 2.6
      A.play("scream", 0, 0.8)
      A.play("thud", 4)
    end
  end
  G.shake = function(amt, dur) if amt > P.shake or P.shake_t <= 0 then P.shake = amt end P.shake_t = math.max(P.shake_t, dur) end
  G.exhaust = function() P.stamina = 0 end
  G.toast = function(t, c) hud:toast(t, c) end
  G.radio = function(text, who, pos)
    hud:radio(who or BOSS.name, text)
    A.play("static", -8)
  end
  G.slow = function(k, sec)
    if k < P.slow or P.slow_t <= 0 then P.slow = k end
    P.slow_t = math.max(P.slow_t, sec)
  end
  G.drain_battery = function(n) P.battery = math.max(0, P.battery - n) end
  G.grab = function(m, presses)
    if P.grab or P.dead then return false end
    P.grab = { m = m, left = presses }
    return true
  end
  G.grabbed = function(m) return P.grab ~= nil and P.grab.m == m end
  G.reverse = function() P.reversed = 0.3 end
  G.static = function(k) P.static = math.max(P.static, k) end
  G.pull = function(v) P.pull = v end
  G.overlay = function(kind, sec) hud:overlay(kind, sec) end
  G.timer = function(label, t) P.timer = { label = label, t = t, keep = 0.2 } end
  G.after = U.after
  G.blackout = function(sec) P.blackout = sec A.play("thud", 4, 0.5) end

  G.blood_pool = function(p, size)
    drops[#drops + 1] = Builder.blood(p.x, p.z, size, 0, "pool")
    if #drops > 90 then drops[1]:queue_free() table.remove(drops, 1) end
  end
  G.blood_drop = function(p)
    drops[#drops + 1] = Builder.blood(p.x + randf_range(-0.2, 0.2), p.z + randf_range(-0.2, 0.2), randf_range(0.18, 0.45), 0, "blood" .. math.random(4))
    if #drops > 90 then drops[1]:queue_free() table.remove(drops, 1) end
  end
  G.blood_burst = function(p, n)
    for i = 1, n or 12 do
      local m = dot(p, randf_range(0.015, 0.05), Color(0.35, 0.0, 0.0, 1))
      m.roughness = 0.15
      particle(m, Vector3(randf_range(-2, 2), randf_range(-0.5, 3), randf_range(-2, 2)), randf_range(0.4, 0.9), 9.8)
    end
    if math.random() < 0.6 then G.blood_drop(p) end
  end
  G.splash = function(p, color)
    for i = 1, 22 do
      particle(dot(p + Vector3(0, 0.2, 0), 0.03, color, color, 1.5), Vector3(randf_range(-2.5, 2.5), randf_range(0.5, 3.5), randf_range(-2.5, 2.5)), randf_range(0.3, 0.7), 9.8)
    end
  end
  G.spark = function(p, color)
    for i = 1, 3 do
      local c = color or Color(1, 0.75, 0.35)
      particle(dot(p, 0.012, c, c, 5), Vector3(randf_range(-1.5, 1.5), randf_range(0, 2), randf_range(-1.5, 1.5)), 0.35, 6)
    end
  end
  G.flame = function(p, v)
    local c = Color(1.0, randf_range(0.3, 0.65), 0.08)
    particle(dot(p, 0.05, c, c, 6), v, randf_range(0.35, 0.6), -1.5, 3.5)
  end
  G.smoke_puff = function(p)
    local m = Builder.mesh(2, p, { radius = 0.35, height = 0.5, color = Color(0.8, 0.78, 0.7, 0.08), noshadow = true }, root)
    m.transparency = 2
    particle(m, Vector3(randf_range(-0.3, 0.3), 0.25, randf_range(-0.3, 0.3)), 2.5, 0, 0.8)
  end
  G.ring = function(p, radius, color)
    local m = Builder.mesh(7, Vector3(p.x, 0.15, p.z), { inner = 0.92, outer = 1.0, color = color, glow = color, energy = 3, noshadow = true }, root)
    rings[#rings + 1] = { node = m, r = radius, t = 0 }
  end
  G.flash_light = function(p, energy, range, dur)
    local l = Node.new("OmniLight3D")
    l.position = p
    l.light_color = Color(1, 0.97, 0.92)
    l.light_energy = energy
    l.omni_range = range
    root:add_child(l)
    U.after(dur, function() l:queue_free() end)
  end
  G.add_puddle = function(p, r)
    local m = Builder.mesh(4, Vector3(p.x, 0.008 + math.random() * 0.006, p.z), { top = r, bottom = r, height = 0.004, color = Color(0.02, 0.05, 0.05), rough = 0.02, metal = 0.7, noshadow = true }, root)
    puddles[#puddles + 1] = { node = m, x = p.x, z = p.z, r = r, t = 28 }
  end
  G.cloud = function(p, r, dps, dur)
    local nodes = {}
    for i = 1, 4 do
      local s = Builder.mesh(2, Vector3(p.x + randf_range(-1, 1), 0.5 + math.random() * 0.6, p.z + randf_range(-1, 1)),
        { radius = r * 0.55, height = r * 0.8, color = Color(0.4, 0.55, 0.1, 0.1), noshadow = true }, root)
      s.transparency = 2
      s.cull_mode = 2
      nodes[i] = s
    end
    clouds[#clouds + 1] = { x = p.x, z = p.z, r = r, dps = dps, t = dur, nodes = nodes }
  end
  G.projectile = function(o)
    local from = o.from
    local target = eye() - Vector3(0, 0.25, 0)
    local dir = (target - from):normalized()
    local node = Builder.mesh(1, from, { size = o.size, color = o.color, glow = o.glow and o.color or nil, energy = 0.7, noshadow = true }, root)
    node:look_at(target)
    projectiles[#projectiles + 1] = { node = node, pos = from, vel = dir * o.speed, o = o, t = 0 }
    A.at(o.sound, from, 2)
  end
  G.ward_at = function(p, kind) return ars:ward_at(p, kind) end
  G.summon = function(id, pos)
    if not los(Vector3(pos.x, 1, pos.z), eye()) and U.fdist(pos, G.player_pos()) > 30 then return end
    local m = Mon.spawn(G, id, pos, { summoned = true })
    m.alert = 30
    G.monsters[#G.monsters + 1] = m
    A.at("banish", pos, 2, 0.6)
  end
  G.count_summoned = function()
    local n = 0
    for _, m in ipairs(G.monsters) do if m.summoned and m:alive() then n = n + 1 end end
    return n
  end
  G.on_spotted = function(m)
    local first = not S.data.seen[m.id]
    S.data.seen[m.id] = (S.data.seen[m.id] or 0) + 1
    if first then hud:toast("Новая запись в досье [Tab]: " .. m.d.name, Color(0.7, 0.85, 1, 1)) end
    if math.random() < 0.5 then hud:radio(BOSS.name, U.pick(BOSS.radio.seen)) end
    A.play("heartbeat", 0)
  end
  G.on_monster_dead = function(m)
    if not m.d.special then return end
    hud:radio(BOSS.name, "Легенда повержена?! Сфоткай, пока лежит!")
  end
end

------------------------------------------------------------------ съёмка
-- где монстр в кадре: nil, если не виден
local function frame_subject(m, vw, vh)
  if m.gone or m.hidden or m.under then return end
  local e = eye()
  local f = look_dir()
  local p = m:pos()
  local h = m.disguised and m.fake_h or m:height()
  if m.state == "dead" then h = 0.5 end
  local chest = Vector3(p.x, p.y + h * 0.65, p.z)
  local head = Vector3(p.x, p.y + h * 0.95, p.z)
  local feet = Vector3(p.x, p.y + 0.05, p.z)
  local dist = (chest - e):length()
  if dist > 24 then return end
  local function on_screen(pt)
    if (pt - e):dot(f) <= 0.15 then return nil end
    local s = cam:unproject_position(pt)
    if s.x < 0 or s.y < 0 or s.x > vw or s.y > vh then return nil end
    return s
  end
  local sc, sh, sf = on_screen(chest), on_screen(head), on_screen(feet)
  local visible = (sc and los(e, chest)) or (sh and los(e, head))
  if not visible then return end
  local ref = sc or sh
  local top = cam:unproject_position(head)
  local bot = cam:unproject_position(feet)
  local tall = math.abs(bot.y - top.y) / vh
  if (feet - e):dot(f) <= 0.15 then tall = 1.3 end
  local dx, dy = (ref.x - vw / 2) / (vw / 2), (ref.y - vh / 2) / (vh / 2)
  local center = 1 - U.clamp(math.sqrt(dx * dx + dy * dy), 0, 1)
  local size = tall < 0.55 and U.clamp(tall / 0.55, 0, 1) or (tall <= 1.25 and 1 or U.clamp(1 - (tall - 1.25) * 0.6, 0.45, 1))
  local whole = (sh and sf) and 1 or (sh and 0.6 or 0.2)
  local facing = m:forward():dot((e - chest):normalized()) > 0.45 and 1 or 0
  local q = size * 0.52 + center * 0.26 + whole * 0.12 + facing * 0.10
  return { m = m, q = q, dist = dist, size = size, facing = facing }
end

local function viewport()
  local s = cam:unproject_position(cam.global_position + look_dir() * 2)
  return s.x * 2, s.y * 2
end

local function best_subject()
  local vw, vh = viewport()
  local best
  for _, m in ipairs(G.monsters) do
    local f = frame_subject(m, vw, vh)
    if f and (not best or f.q * (1 + m.d.r * 0.15) > best.q * (1 + best.m.d.r * 0.15)) then best = f end
  end
  return best, vw, vh
end

local function take_photo()
  if P.recharge > 0 then return end
  if P.film <= 0 then A.play("empty") hud:toast("Плёнка кончилась!", Color(1, 0.6, 0.4, 1)) return end
  P.film = P.film - 1
  P.recharge = 1.15
  P.photo_hide = 0.05
  ars:set_visible(false)
  S.data.shots = S.data.shots + 1
  A.play("shutter", 4)
  U.after(0.5, function() A.play("flash_ready", -8) end)
  G.make_noise(0.6)

  -- вспышка освещает кадр
  for _, m in ipairs(G.monsters) do
    if m.id == "ten" and m:alive() and U.fdist(m:pos(), G.player_pos()) < 12 then m.lit = 1.2 m.model.visible = true m.hidden = false end
  end
  flash_light.light_energy = 9
  P.flash_t = 0.12

  local best, vw, vh = best_subject()
  local others = 0
  for _, m in ipairs(G.monsters) do if frame_subject(m, vw, vh) then others = others + 1 end end

  local info
  if best then
    local m = best.m
    local bonus, label = m:shot_bonus()
    local q = best.q
    local stars = q > 0.86 and 5 or q > 0.72 and 4 or q > 0.56 and 3 or q > 0.38 and 2 or 1
    if bonus >= 1.3 and stars < 5 and q > 0.5 then stars = stars + 1 end
    local rar = DB.rarity[m.d.r]
    local value = rar.value * (0.25 + q) * bonus
    if others > 1 then value = value * 1.2 label = (label and (label .. ", ") or "") .. "толпа" end
    if m.id == "graf" and not G.uv_on(m) and m.state ~= "dead" then
      value = 0 stars = 1 label = "на плёнке ПУСТО (нужен УФ)"
      m.hidden_for_photo = true
    end
    info = { mon = m, id = m.id, stars = stars, value = math.floor(value), label = label, new = not S.data.best[m.id] }
  end

  local file
  P.photo_hide = 0.05
  if capture_photo then
    S.data.photo_no = (S.data.photo_no % 400) + 1
    local name = "photo_" .. S.data.photo_no .. ".png"
    if info and info.value == 0 and info.id == "graf" then
      local g = info.mon
      g.model.visible = false
      U.after(0.06, function() if not g.gone then g.model.visible = true end end)
    end
    file = capture_photo(name)
  end
  if info then
    info.file = file or ("res://assets/portraits/" .. info.id .. ".jpg")
    shots[#shots + 1] = info
    local cap = info.mon.d.name .. (info.label and (" — " .. info.label) or "")
    hud:popup(info.file, cap, info.stars)
    if info.value > 0 then
      if info.new then hud:toast("НОВЫЙ ВИД!  " .. info.mon.d.name, Color(1, 0.8, 0.25, 1)) end
      if info.stars >= 4 then hud:radio(BOSS.name, U.pick(BOSS.radio.good)) A.play("stars", 0) end
    end
  elseif file then
    hud:popup(file, "просто кадр", 0)
  end

  -- вспышка действует на тварей
  U.after(0.08, function()
    for _, m in ipairs(G.monsters) do
      if m:alive() and not m.under then
        local a, d = angle_to(m:chest())
        if a < 38 and d < 14 and los(eye(), m:chest()) then m:flash(d) end
      end
    end
  end)
end

------------------------------------------------------------------ панели
local function close_panel()
  if panel then panel:queue_free() panel = nil end
  set_mouse_mode_safe(2)
end

local function open_panel(w, h)
  if panel then panel:queue_free() end
  set_mouse_mode_safe(0)
  panel = U.group(ui)
  U.rect(panel, { anchor = U.FULL, w = 0, h = 0, color = Color(0, 0, 0, 0.66) })
  local box = U.rect(panel, { anchor = U.C, w = w, h = h, color = Color(0.07, 0.06, 0.07, 0.97) })
  return box
end

local function finish(dead)
  if P.leaving then return end
  P.leaving = true
  set_mouse_mode_safe(0)
  app.go("results", { loc = loc.id, shots = dead and {} or shots, died = dead })
end

local function van_menu()
  local box = open_panel(520, 340)
  U.label(box, "ФУРГОН", { anchor = U.TC, y = 18, w = 480, h = 34, align = 1, font = 28 })
  local n = 0
  for _, s in ipairs(shots) do if s.value > 0 then n = n + 1 end end
  U.label(box, "Снимков с аномалиями: " .. n .. "\nПлёнки осталось: " .. P.film, { anchor = U.TC, y = 70, w = 460, h = 60, align = 1, font = 18 })
  U.button(box, "Отвезти плёнку в редакцию", { anchor = U.TC, y = 150, w = 400, h = 44 }, function() A.play("engine", 0) finish(false) end)
  U.button(box, "Пополнить припасы (один раз)", { anchor = U.TC, y = 204, w = 400, h = 44 }, function()
    if P.restocked then hud:toast("Полки уже пустые") return end
    P.restocked = true
    ars:refill(1)
    P.film = P.film + 8
    P.battery = 100
    A.play("click")
    hud:toast("Припасы пополнены")
    close_panel()
  end)
  U.button(box, "Остаться", { anchor = U.TC, y = 258, w = 400, h = 44 }, close_panel)
end

local function pause_menu()
  local box = open_panel(520, 420)
  U.label(box, "ПАУЗА", { anchor = U.TC, y = 16, w = 480, h = 34, align = 1, font = 28 })
  U.label(box, "WASD — ходить, Shift — бежать, Ctrl — красться\nМышь — смотреть, F — фонарь, Q — аптечка\nПКМ — поднять камеру, ЛКМ — снять / применить\n1–5 и колесо — оружие, E — действие, Tab — досье",
    { anchor = U.TC, y = 62, w = 490, h = 110, align = 1, font = 16 })
  U.button(box, "Продолжить", { anchor = U.TC, y = 200, w = 380, h = 44 }, close_panel)
  local sens = S.data.sens or 1
  U.button(box, "Чувствительность мыши: " .. string.format("%.1f", sens), { anchor = U.TC, y = 254, w = 380, h = 44 }, function()
    S.data.sens = (sens >= 2 and 0.4 or sens + 0.2)
    pause_menu()
  end)
  U.button(box, "Бросить выезд (снимки пропадут)", { anchor = U.TC, y = 308, w = 380, h = 44 }, function() finish(true) end)
end

local journal_index = 1
local function journal()
  local box = open_panel(980, 600)
  local list, have = {}, {}
  for _, m in ipairs(G.monsters) do
    if S.data.seen[m.id] and not have[m.id] then have[m.id] = true list[#list + 1] = m.d end
  end
  U.label(box, "ДОСЬЕ — " .. loc.name, { x = 24, y = 14, w = 900, h = 30, font = 24 })
  if #list == 0 then
    U.label(box, "Пока никого не встретил. Шеф пишет:\n\n" .. loc.boss .. "\n\n" .. loc.desc, { x = 24, y = 70, w = 920, h = 400, font = 18, wrap = true })
  else
    journal_index = U.clamp(journal_index, 1, #list)
    for i, d in ipairs(list) do
      U.button(box, d.name, { x = 20, y = 20 + i * 46, w = 240, h = 40, font = 16, bg = i == journal_index and Color(0.35, 0.06, 0.05, 1) or nil }, function()
        journal_index = i
        journal()
      end)
    end
    local d = list[journal_index]
    U.image(box, "res://assets/portraits/" .. d.id .. ".jpg", { x = 280, y = 66, w = 250, h = 312 })
    U.label(box, d.name, { x = 550, y = 66, w = 410, h = 34, font = 24 })
    U.label(box, DB.rarity[d.r].name .. " · " .. d.class, { x = 550, y = 104, w = 410, h = 24, font = 16, color = Color(1, 0.75, 0.3, 1) })
    U.label(box, d.dossier, { x = 550, y = 140, w = 405, h = 160, font = 16, wrap = true })
    U.label(box, "КАК НАПАДАЕТ: " .. d.attack, { x = 550, y = 312, w = 405, h = 70, font = 16, wrap = true, color = Color(1, 0.6, 0.55, 1) })
    U.label(box, "ЧЕМ БРАТЬ: " .. d.hint, { x = 280, y = 396, w = 675, h = 90, font = 17, wrap = true, color = Color(0.65, 1, 0.65, 1) })
  end
  U.button(box, "Закрыть [Tab]", { anchor = U.BC, y = -16, w = 240, h = 40, font = 17 }, close_panel)
end

------------------------------------------------------------------ запуск
local function weighted(pool, n)
  local bag, out = {}, {}
  for _, e in ipairs(pool) do bag[#bag + 1] = { e[1], e[2] } end
  while #out < n and #bag > 0 do
    local total = 0
    for _, e in ipairs(bag) do total = total + e[2] end
    local r = math.random() * total
    for i, e in ipairs(bag) do
      r = r - e[2]
      if r <= 0 then out[#out + 1] = e[1] table.remove(bag, i) break end
    end
  end
  return out
end

function Game.start(a, args)
  app, root, ui = a, a.root, a.ui
  loc = LOC[args.loc]
  particles, projectiles, puddles, clouds, drops, shots = {}, {}, {}, {}, {}, {}
  rings = {}
  panel = nil
  make_api()
  local world = Builder.build(loc, root)
  G.world = world

  player = Node.new("CharacterBody3D")
  player.position = world.start
  root:add_child(player)
  local c = Node.new("CollisionShape3D")
  c.shape = 2
  c.radius = 0.32
  c.height = 1.7
  c.position = Vector3(0, 0.87, 0)
  player:add_child(c)
  cam = Node.new("Camera3D")
  cam.fov = 72
  cam.near = 0.05
  cam.far = 220
  cam.position = Vector3(0, EYE, 0)
  player:add_child(cam)
  cam.current = true
  G.camera = cam
  lamp = Node.new("SpotLight3D")
  lamp.position = Vector3(0.12, -0.08, -0.7)
  lamp.light_color = Color(1.0, 0.94, 0.82)
  lamp.light_energy = 7
  lamp.spot_range = 22
  lamp.spot_angle = 34
  lamp.shadow_enabled = true
  cam:add_child(lamp)
  flash_light = Node.new("OmniLight3D")
  flash_light.light_color = Color(1, 0.98, 0.95)
  flash_light.omni_range = 16
  flash_light.light_energy = 0
  flash_light.position = Vector3(0, 0.05, -0.3)
  cam:add_child(flash_light)

  P = { hp = 100, stamina = 100, battery = 100, film = 24, medkits = 2, yaw = world.start_yaw, pitch = 0, vel = Vector3(0, 0, 0), bob = Vector3(0, 0, 0),
    eye = EYE, lamp_on = true, viewfinder = false, sprinting = false, crouching = false, noise = 0, slow = 1, slow_t = 0, shake = 0, shake_t = 0,
    pain = 0, static = 0, recharge = 0, flash_t = 0, step = 0, reversed = 0, blackout = 0, phase = 0, pull = nil, timer = nil, photo_hide = 0, amb_t = 6 }

  hud = Hud.new(ui, G)
  G.hud = hud
  ars = Ars.new(G, S.data.loadout)
  ars:build_view(cam)

  -- монстры этого выезда
  local count = math.min(#loc.pool, 3 + math.floor(loc.danger / 2))
  local ids = args.force or weighted(loc.pool, count)
  local spots = {}
  for _, s in ipairs(world.spawns) do if U.fdist(s, world.start) > 11 then spots[#spots + 1] = s end end
  if #spots == 0 then spots = world.spawns end
  local used = {}
  for _, id in ipairs(ids) do
    local p
    for _ = 1, 12 do
      p = U.pick(spots)
      if not used[p] then break end
    end
    used[p] = true
    G.monsters[#G.monsters + 1] = Mon.spawn(G, id, p)
  end

  hud.title.text = loc.name
  hud.goal.text = "Найди аномалии, сними их и вернись к фургону."
  hud:radio(BOSS.name, U.pick(BOSS.radio.start))
  A.loop("amb", loc.sound, -6)
  set_mouse_mode_safe(2)
  Game.api = G
  Game.state = P
end

function Game.stop()
  A.stop_all()
end

function Game.input(ev)
  if ev.type == "mouse_motion" then
    mouse_dx = mouse_dx + ev.relative.x
    mouse_dy = mouse_dy + ev.relative.y
  elseif ev.type == "mouse_wheel" and not panel then
    local n = #ars.slots
    local w = Input.get_mouse_wheel()
    ars:select((ars.cur - 1 + (w > 0 and -1 or 1)) % n + 1)
  end
end

------------------------------------------------------------------ такт
local function move(dt)
  local sens = 0.0022 * (S.data.sens or 1) * (P.viewfinder and 0.55 or 1)
  local mv = Input.get_mouse_motion()
  P.yaw = P.yaw - mv.x * sens
  P.pitch = U.clamp(P.pitch - mv.y * sens, -1.45, 1.45)

  local x, z = 0, 0
  if Input.is_action_pressed("move_forward") then z = z + 1 end
  if Input.is_action_pressed("move_back") then z = z - 1 end
  if Input.is_action_pressed("move_right") then x = x + 1 end
  if Input.is_action_pressed("move_left") then x = x - 1 end
  if P.reversed > 0 then x, z = -x, -z end
  if P.grab then x, z = 0, 0 end
  local moving = x ~= 0 or z ~= 0
  P.crouching = Input.is_action_pressed("crouch")
  P.sprinting = moving and Input.is_action_pressed("sprint") and not P.crouching and not P.viewfinder and P.stamina > 2 and z >= 0
  local speed = P.sprinting and 5.2 or (P.crouching and 1.5 or (P.viewfinder and 1.8 or 2.9))
  if P.slow_t > 0 then speed = speed * P.slow end
  for _, pd in ipairs(puddles) do
    local p = player.global_position
    if (p.x - pd.x) ^ 2 + (p.z - pd.z) ^ 2 < pd.r * pd.r then speed = speed * 0.6 break end
  end
  for _, w in ipairs(G.world.water) do
    local p = player.global_position
    if (p.x - w.x) ^ 2 + (p.z - w.z) ^ 2 < w.r * w.r then speed = speed * 0.65 break end
  end
  if P.sprinting then P.stamina = math.max(0, P.stamina - dt * 17)
  else P.stamina = math.min(100, P.stamina + dt * (moving and 8 or 15)) end

  local f = U.forward(P.yaw)
  local r = Vector3(-f.z, 0, f.x)
  local dir = f * z + r * x
  if moving then dir = dir:normalized() end
  local v = dir * speed
  if P.pull then v = v + P.pull P.pull = nil end
  P.vel = v
  player.velocity = Vector3(v.x, -5, v.z)
  player:move_and_slide()
  local p = player.global_position
  if p.y < -0.05 or p.y > 0.3 then player.global_position = Vector3(p.x, 0, p.z) end

  -- шаги и покачивание
  if moving and not P.grab then
    local prev = math.floor(P.phase / math.pi)
    P.phase = P.phase + dt * speed * 2.6
    if math.floor(P.phase / math.pi) ~= prev then
      A.play("step" .. math.random(2), P.crouching and -16 or (P.sprinting and -2 or -9), randf_range(0.85, 1.15))
    end
    P.bob = Vector3(math.cos(P.phase) * 0.014, math.abs(math.sin(P.phase)) * (P.sprinting and 0.06 or 0.035), 0)
  else
    P.bob = P.bob:lerp(Vector3(0, math.sin(G.time * 1.6) * 0.006, 0), math.min(1, dt * 6))
  end

  P.eye = lerp(P.eye, P.crouching and 1.05 or EYE, math.min(1, dt * 10))
  local sx, sy = 0, 0
  if P.shake_t > 0 then
    P.shake_t = P.shake_t - dt
    sx, sy = (math.random() - 0.5) * P.shake, (math.random() - 0.5) * P.shake
  end
  cam.position = Vector3(P.bob.x + sx, P.eye + P.bob.y + sy, 0)
  cam.rotation = Vector3(P.pitch + sy * 0.3, 0, sx * 0.4)
  player.rotation = Vector3(0, P.yaw, 0)
end

local function update_world(dt)
  for i = #particles, 1, -1 do
    local p = particles[i]
    p.life = p.life - dt
    p.vel = p.vel - Vector3(0, p.grav * dt, 0)
    local n = p.node.position + p.vel * dt
    if n.y < 0.02 then n = Vector3(n.x, 0.02, n.z) p.vel = Vector3(0, 0, 0) end
    p.node.position = n
    if p.grow then
      local k = 1 + (1 - p.life / p.max) * p.grow
      p.node.scale = Vector3(k, k, k)
    end
    if p.life <= 0 then p.node:queue_free() table.remove(particles, i) end
  end
  for i = #rings, 1, -1 do
    local r = rings[i]
    r.t = r.t + dt
    local k = r.r * r.t / 0.5
    r.node.scale = Vector3(k, 1, k)
    if r.t > 0.5 then r.node:queue_free() table.remove(rings, i) end
  end
  for i = #projectiles, 1, -1 do
    local p = projectiles[i]
    p.t = p.t + dt
    local new = p.pos + p.vel * dt
    local e = eye()
    local hit = U.fdist(new, player.global_position) < 0.42 and new.y > 0.1 and new.y < e.y + 0.25
    local wall = Physics.raycast(p.pos, new, ray_exclude())
    p.pos = new
    p.node.position = new
    if hit then
      G.hurt(p.o.dmg, p.o.src)
      if p.o.on_hit then p.o.on_hit() end
    end
    if hit or wall or p.t > 3 then p.node:queue_free() table.remove(projectiles, i) end
  end
  for i = #puddles, 1, -1 do
    local p = puddles[i]
    p.t = p.t - dt
    if p.t <= 0 then p.node:queue_free() table.remove(puddles, i) end
  end
  for i = #clouds, 1, -1 do
    local c = clouds[i]
    c.t = c.t - dt
    local p = player.global_position
    if (p.x - c.x) ^ 2 + (p.z - c.z) ^ 2 < c.r * c.r then
      G.hurt(c.dps * dt, nil, true)
      hud:overlay("gas", 0.2)
    end
    if c.t <= 0 then
      for _, n in ipairs(c.nodes) do n:queue_free() end
      table.remove(clouds, i)
    end
  end
end

local function pickups()
  local p = player.global_position
  for i = #G.world.pickups, 1, -1 do
    local it = G.world.pickups[i]
    it.node.rotation = Vector3(0, G.time * 1.4, 0)
    if U.fdist(it.pos, p) < 0.85 then
      if it.kind == "film" then P.film = P.film + 6 hud:toast("+6 кадров плёнки", Color(1, 0.85, 0.3, 1))
      elseif it.kind == "battery" then P.battery = math.min(100, P.battery + 50) hud:toast("+ батарейки", Color(0.5, 0.85, 1, 1))
      elseif it.kind == "medkit" then P.medkits = P.medkits + 1 hud:toast("+ аптечка", Color(1, 0.5, 0.5, 1))
      else ars:refill(0.34) hud:toast("+ припасы для оружия", Color(0.7, 1, 0.6, 1)) end
      A.play("click", 0, 1.4)
      it.node:queue_free()
      table.remove(G.world.pickups, i)
    end
  end
end

function Game.update(dt)
  if not P or P.leaving then return end
  if Input.is_action_just_pressed("ui_cancel") then
    if panel then close_panel() else pause_menu() end
  end
  if Input.is_action_just_pressed("journal") then
    if panel then close_panel() else journal() end
  end
  if panel then Input.get_mouse_motion() return end

  dt = math.min(dt, 0.05)
  G.time = G.time + dt

  if P.dead then
    P.dead = P.dead - dt
    cam.position = Vector3(0, math.max(0.3, cam.position.y - dt * 1.4), 0)
    cam.rotation = Vector3(P.pitch * 0.5, 0, math.min(1.2, cam.rotation.z + dt * 1.2))
    P.pain = 1
    ars:set_visible(false)
    hud.prompt.text = "ТЫ ТЕРЯЕШЬ СОЗНАНИЕ..."
    hud:update(dt, { hp = 0, stamina = 0, battery = P.battery, film = P.film, medkits = P.medkits, arsenal = ars, viewfinder = false, pain = 1, white = 0, static = 0, recharge = 0, prompt = "ТЫ ТЕРЯЕШЬ СОЗНАНИЕ..." })
    if P.dead <= 0 then finish(true) end
    return
  end

  P.noise = math.max(0, P.noise - dt * 0.7)
  P.pain = math.max(0, P.pain - dt * 1.6)
  P.static = 0
  P.reversed = P.reversed - dt
  P.slow_t = P.slow_t - dt
  P.recharge = math.max(0, P.recharge - dt)
  if P.blackout > 0 then P.blackout = P.blackout - dt end
  if P.timer then
    P.timer.keep = P.timer.keep - dt
    if P.timer.keep <= 0 then P.timer = nil end
  end

  P.viewfinder = Input.is_action_pressed("aim") and not P.grab
  cam.fov = lerp(cam.fov, P.viewfinder and 44 or (P.sprinting and 79 or 72), math.min(1, dt * 12))

  move(dt)

  -- фонарь
  if Input.is_action_just_pressed("flashlight") then P.lamp_on = not P.lamp_on A.play("click", 0, 0.9) end
  if G.flashlight_on() then P.battery = math.max(0, P.battery - dt * 0.32) end
  local e = 0
  if G.flashlight_on() then
    e = 8
    if P.battery < 15 and math.random() < 0.12 then e = 1.5 end
  end
  if P.flash_t > 0 then P.flash_t = P.flash_t - dt if P.flash_t <= 0 then flash_light.light_energy = 0 end end
  lamp.light_energy = e
  for _, m in ipairs(G.monsters) do if m.uv then m.uv = m.uv - dt end end

  if Input.is_action_just_pressed("medkit") then
    if P.medkits > 0 and P.hp < 100 then
      P.medkits = P.medkits - 1
      P.hp = math.min(100, P.hp + 45)
      A.play("heal")
    end
  end

  -- захват дантиста
  local prompt = ""
  if P.grab then
    prompt = "СХВАТИЛ! Жми E!  (" .. P.grab.left .. ")"
    if Input.is_action_just_pressed("interact") then
      P.grab.left = P.grab.left - 1
      A.play("click", 0, 0.6)
    end
    if P.grab.left <= 0 or not P.grab.m:alive() or P.grab.m.held > 0 or P.grab.m.stun > 0 then P.grab = nil end
  else
    local near_van = U.fdist(player.global_position, G.world.van) < 3.6
    if near_van then
      prompt = "[E] Фургон"
      if Input.is_action_just_pressed("interact") then van_menu() end
    end
  end

  -- оружие
  for i = 1, 5 do if Input.is_action_just_pressed("weapon" .. i) then ars:select(i) end end
  ars:set_visible(not P.viewfinder and P.photo_hide <= 0)
  P.photo_hide = P.photo_hide - dt
  local holding = not P.viewfinder and not P.grab and (Input.is_action_pressed("fire") or Game.force_hold)
  if Input.is_action_just_pressed("fire") and not P.grab then
    if P.viewfinder then take_photo() else ars:fire() end
  end
  ars:update(dt, holding)

  for i = #G.monsters, 1, -1 do
    local m = G.monsters[i]
    if m.gone then table.remove(G.monsters, i)
    else
      m:update(dt)
      if m.burning and m.burning > 0 then
        m.burning = m.burning - dt
        if math.random() < 0.6 and m:alive() then G.flame(m:chest() + Vector3(randf_range(-0.3, 0.3), randf_range(-0.5, 0.3), randf_range(-0.3, 0.3)), Vector3(0, 1.2, 0)) end
      end
    end
  end
  update_world(dt)
  pickups()

  -- сердцебиение, если тварь рядом, и случайные звуки
  local near = 99
  for _, m in ipairs(G.monsters) do
    if m:alive() and not m.disguised then near = math.min(near, U.fdist(m:pos(), player.global_position)) end
  end
  P.beat = (P.beat or 0) - dt
  if (near < 7 or P.hp < 30) and P.beat <= 0 then
    P.beat = 0.45 + U.clamp(near / 7, 0, 1) * 0.8
    A.play("heartbeat", -4)
  end
  P.amb_t = P.amb_t - dt
  if P.amb_t <= 0 then
    P.amb_t = randf_range(9, 22)
    local a = math.random() * 6.283
    local at = eye() + Vector3(math.cos(a) * 9, 0, math.sin(a) * 9)
    A.at(U.pick({ "door", "moan", "whisper", "thud", "cry", "laugh_low", "static" }), at, -6, randf_range(0.7, 1.1))
  end

  Builder.animate(G.world, dt, P.blackout > 0 and 0.05 or 1)

  local subject
  if P.viewfinder then
    local best = best_subject()
    if best then subject = S.data.seen[best.m.id] and best.m.d.name or "???" end
  end
  hud:update(dt, { hp = P.hp, stamina = P.stamina, battery = P.battery, film = P.film, medkits = P.medkits, arsenal = ars,
    viewfinder = P.viewfinder, pain = P.pain, white = P.flash_t > 0 and 0.0 or 0, static = P.static, recharge = P.recharge,
    subject = subject, prompt = prompt, timer = P.timer })
end

-- для автотестов
Game.debug = {
  photo = function() take_photo() end,
  fire = function() ars:fire() end,
  select = function(i) ars:select(i) end,
  player = function() return player end,
  look = function(yaw, pitch) P.yaw = yaw P.pitch = pitch or 0 end,
  shots = function() return shots end,
  journal = journal,
  ars = function() return ars end,
  van = van_menu,
  close = close_panel,
}

return Game
