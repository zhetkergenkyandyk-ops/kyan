-- Гонка: трасса, машины (игрок, боты, сетевые игроки), круги и позиции, интерфейс, пауза и итоги
local S = require("res://scripts/state.lua")
local NET = require("res://scripts/net.lua")
local U = require("res://scripts/ui.lua")
local CAT = S.cat

local R = S.race
local LT = require("res://scripts/lighting.lua")
local WX = require("res://scripts/weather.lua")
local PERF = require("res://scripts/perf.lua")
local STUNT = require("res://scripts/stunts.lua")
local SCENERY = require("res://scripts/scenery.lua")
local DEBRIS = require("res://scripts/debris.lua")
local RW = require("res://scripts/rewards.lua")
local WEATHER = "clear"
local T                -- данные трассы (data.lua)
local TI               -- описание трассы из каталога
local NP, STEP
local racers = {}
local me = nil
local cam
local hud = {}
AUTOPILOT = Save.read("race_autopilot") ~= nil
PHYS2 = Save.read("race_phys2") ~= nil
OFFROAD = Save.read("race_offroad") ~= nil
WALLTEST = tonumber(Save.read("race_walltest") or "")   -- проверка: машина игрока трётся о стену (искры, повреждения)
local phase = "intro"  -- intro / countdown / race / done
local clock = 0         -- время гонки
local cd = 4.0          -- обратный отсчёт
local intro_t = 0
local stunt_track        -- трасса, на которую ещё не поставлены предметы (ставятся после первого шага физики)
local paused = false
local results_shown = false
local first_finish_t = nil
local msg_t = 0
local send_t = 0
local wrong_t = 0
local finish_order = {}
local NAMES = {}; for i = 1, 12 do NAMES[i] = "Гонщик " .. i end   -- соперники без имён: «Гонщик 1», «Гонщик 2»…

-- ------------------------------------------------------------ трасса: ближайшая точка, касательная
local function pt(i) local p = T.pts[((i - 1) % NP) + 1]; return Vector3(p[1], p[2], p[3]) end
local function tangent(i) local a = pt(i - 1); local b = pt(i + 1); local d = b - a; d = Vector3(d.x, 0, d.z); return d:normalized() end
local function right_of(i) local t = tangent(i); return Vector3(-t.z, 0, t.x) end
local function curv(i) return T.curv[((i - 1) % NP) + 1] end

local function nearest(p, hint)
  local best, bi = 1e18, hint or 1
  if hint then
    for k = -40, 40 do
      local i = ((hint + k - 1) % NP) + 1; local q = T.pts[i]
      local dx, dz = p.x - q[1], p.z - q[3]; local d = dx * dx + dz * dz
      if d < best then best = d; bi = i end
    end
    if best < 60 * 60 then return bi, math.sqrt(best) end
  end
  best = 1e18
  for i = 1, NP do local q = T.pts[i]; local dx, dz = p.x - q[1], p.z - q[3]; local d = dx * dx + dz * dz; if d < best then best = d; bi = i end end
  return bi, math.sqrt(best)
end

-- ------------------------------------------------------------ машины
local function spawn_car(id, slot, stats, color)
  local g = T.grid[slot] or T.grid[#T.grid]
  local car = load(S.car_scene(id)):instantiate()
  car.position = Vector3(g[1], g[2] + 0.3, g[3])
  car.rotation = Vector3(0, g[4], 0)
  add_child(car)
  local s2 = {}; for k, v in pairs(stats) do s2[k] = v end
  s2.grip = (s2.grip or 1) * (WX.grip[WEATHER] or 1)
  car.setup(id, s2)
  local info = CAT.car_by_id[id]
  local pc = (info.paint and color) or info.color
  car.paint_col = Color(pc[1], pc[2], pc[3], 1)
  if info.paint and color then local p = car:get_node_or_null("Paint"); if p then p.albedo_color = Color(color[1], color[2], color[3], 1) end end
  if TI.night or WEATHER == "rain" or WEATHER == "storm" or WEATHER == "fog" then car.set_lights(true) end
  WX.add_spray(car, 4.4)
  return car
end

local function new_racer(kind, id, name, slot, stats, color, net_id)
  if kind == "player" and (not name or name == "" or name == "Гонщик") then name = "Вы" end   -- соперники — «Гонщик N», игрок — «Вы»
  local car = spawn_car(id, slot, stats, color)
  local r = {kind = kind, car = car, car_id = id, name = name, lap = 0, idx = nil, half = true, finished = false, time = 0, best = nil, lap_start = 0,
             stuck = 0, flip = 0, offset = (math.random() - 0.5) * 2 * math.max(T.width / 2 - 2.6, 1), skill = 1, net_id = net_id, last_lap = nil, total = 0, prog = 0}
  r.idx = nearest(car.global_position)
  car.driver = kind
  racers[#racers + 1] = r
  return r
end

local function respawn(r)
  r.resp = (r.resp or 0) + 1
  local i = r.idx
  local p = pt(i); local t = tangent(i)
  local yaw = math.atan(-t.x, -t.z)
  local rt = Vector3(-t.z, 0, t.x)   -- вправо по ходу
  p = p + rt * STUNT.free_lane(T, i); STUNT.clear(p, 9)
  r.car.respawn(p + Vector3(0, 1.2, 0), yaw)
  r.stuck = 0; r.flip = 0
  if r == me then cam.snap() end
end

-- ------------------------------------------------------------ интерфейс
local function build_hud()
  local root = U.add(self, "Control", {anchor = 9})
  hud.root = root
  -- позиция, круг, время: наклонная плашка
  local tl = U.panel(root, 0, 34, 30, 470, 150, {skew = true})
  hud.pos = U.title(tl, "1", 34, 2, 104, {w = 120, h = 130})
  hud.pos_of = U.title(tl, "/8", 120, 62, 36, {w = 90, font_color = U.DIM})
  U.rect(tl, 208, 22, 3, 104, Color(1, 1, 1, 0.15), {skew = 30})
  hud.lap = U.title(tl, "КРУГ 1/3", 232, 18, 34, {w = 230})
  hud.time = U.title(tl, "0:00.000", 232, 66, 28, {w = 230, font_color = U.DIM})
  hud.best = U.label(tl, "", 232, 106, 18, {w = 240, font_color = U.ACCENT})
  -- таблица гонщиков: наклонные строки
  hud.rows = {}; hud.row_bg = {}
  for i = 1, math.min(#racers, 8) do
    local y = 198 + (i - 1) * 40
    hud.row_bg[i] = U.rect(root, 40 - (i - 1) * 4, y, 330, 34, Color(0.05, 0.06, 0.08, 0.7), {skew = 11, gradient = 2, color2 = Color(0.05, 0.06, 0.08, 0.15)})
    hud.rows[i] = U.title(hud.row_bg[i], "", 16, 5, 20, {w = 310})
  end
  -- мини-карта
  local ms = 300
  local mp = U.panel(root, 2, -34, 30, ms + 20, ms + 20, {color = Color(0.03, 0.035, 0.05, 0.55), color2 = Color(0.03, 0.035, 0.05, 0.35), corner_radius = 10})
  hud.map = U.add(mp, "TextureRect", {texture = "res://tracks/" .. R.track .. "/map.png", position = Vector2(10, 10), size = Vector2(ms, ms), stretch_mode = 0})
  hud.dots = {}
  hud.map_k = ms / TI.map_size
  for i, r in ipairs(racers) do
    local col = r == me and U.ACCENT or (r.kind == "remote" and Color(0.3, 1, 0.5, 1) or Color(1, 1, 1, 0.9))
    hud.dots[i] = U.rect(hud.map, 0, 0, r == me and 16 or 11, r == me and 16 or 11, col)
  end
  -- спидометр: крупные цифры, передача в жёлтой плашке, сегментная шкала оборотов
  local sp = U.add(root, "Control", {anchor = 8, position = Vector2(-40, -36), size = Vector2(470, 230)})
  U.rect(sp, 0, 0, 470, 230, Color(0.03, 0.035, 0.05, 0.12), {gradient = 2, color2 = Color(0.03, 0.035, 0.05, 0.72), skew = 74})
  hud.seg = {}
  local NSEG = 22
  for k = 1, NSEG do
    local h = 14 + k * 1.6
    hud.seg[k] = U.rect(sp, 40 + (k - 1) * 19, 56 - h, 14, h, Color(1, 1, 1, 0.16), {skew = 6})
  end
  hud.speed = U.title(sp, "0", 30, 60, 120, {w = 300, h = 150, horizontal_alignment = 2, italic = 0.14})
  hud.unit = U.title(sp, "КМ/Ч", 360, 140, 24, {w = 100, font_color = U.DIM})
  local gb = U.panel(sp, 0, 366, 72, 72, 62, {skew = 20, color = U.ACCENT, color2 = U.ACCENT_D, border_width = 0, corner_radius = 0})
  hud.gear = U.title(gb, "1", 0, 4, 44, {w = 72, h = 56, horizontal_alignment = 1, font_color = U.DARK})
  -- центр: отсчёт и сообщения
  hud.big = U.title(root, "", 0, -120, 200, {anchor = 4, w = 1000, h = 260, horizontal_alignment = 1, vertical_alignment = 1, outline = true, outline_size = 0.03, italic = 0.15})
  hud.msg = U.title(root, "", 0, 170, 40, {anchor = 4, w = 1400, h = 60, horizontal_alignment = 1, outline = true, font_color = U.ACCENT})
  hud.hint = U.label(root, "W/S — газ/тормоз · A/D — руль · Пробел — ручник · C — камера · F — свободная камера · Q — назад · R — на трассу · Esc — пауза",
                     0, -14, 17, {anchor = 7, w = 1400, h = 30, horizontal_alignment = 1, font_color = Color(1, 1, 1, 0.4)})
  hud.title = U.title(root, TI.name, 0, 70, 64, {anchor = 1, w = 1400, h = 84, horizontal_alignment = 1, outline = true, outline_size = 0.04})
  hud.sub = U.label(root, TI.desc .. "  ·  " .. string.format("%.1f км", TI.length / 1000) .. "  ·  кругов: " .. R.laps .. "  ·  " .. WX.names[WEATHER], 0, 156, 24,
                    {anchor = 1, w = 1400, h = 40, horizontal_alignment = 1, font_color = U.TEXT, outline = true})
  hud.netlog = U.label(root, "", -40, 370, 18, {anchor = 2, w = 420, h = 160, horizontal_alignment = 2, font_color = U.DIM})
end

local function show_msg(text, t) hud.msg.text = text; msg_t = t or 2.5 end

local function standings()
  local list = {}
  for _, r in ipairs(racers) do list[#list + 1] = r end
  table.sort(list, function(a, b)
    if a.finished ~= b.finished then return a.finished end
    if a.finished and b.finished then return a.time < b.time end
    return a.total > b.total
  end)
  return list
end

local pause_ui = nil
local function set_pause(on)
  paused = on
  WX.set_paused(on)
  if R.mode ~= "net" then Engine.time_scale = on and 0 or 1 end
  if pause_ui then pause_ui:queue_free(); pause_ui = nil end
  cam.fly = false; if hud.root then hud.root.visible = true end
  Input.mouse_mode = (not on and cam.mode == 5) and Input.MOUSE_MODE_CAPTURED or Input.MOUSE_MODE_VISIBLE
  if on then
    pause_ui = U.add(self, "Control", {anchor = 9})
    U.rect(pause_ui, 0, 0, 1920, 1080, Color(0, 0, 0, 0.55), {anchor = 9})
    local p = U.panel(pause_ui, 4, 0, 0, 560, 520, {skew = 40})
    U.title(p, "ПАУЗА", 0, 34, 60, {w = 560, horizontal_alignment = 1})
    U.button(p, "ПРОДОЛЖИТЬ", 80, 140, 400, 68, function() set_pause(false) end, {style = "primary", font_size = 28})
    U.button(p, "СВОБОДНАЯ КАМЕРА", 80, 226, 400, 64, function()   -- облёт трассы на паузе: без интерфейса, Esc — обратно
      pause_ui:queue_free(); pause_ui = nil; hud.root.visible = false; cam.fly = true; Input.mouse_mode = Input.MOUSE_MODE_CAPTURED end, {disabled = R.mode == "net"})
    U.button(p, "НАЧАТЬ ЗАНОВО", 80, 308, 400, 64, function() Engine.time_scale = 1; if R.mode == "net" then return end get_tree():reload_current_scene() end,
             {disabled = R.mode == "net"})
    U.button(p, "ВЫЙТИ В МЕНЮ", 80, 390, 400, 64, function()
      Engine.time_scale = 1
      if R.mode == "net" then NET.broadcast_peers({t = "bye", id = NET.me}); NET.leave() end
      get_tree():change_scene_to_file("res://scenes/menu.tscn") end)
  end
end

local function show_results()
  if results_shown then return end
  results_shown = true
  Input.mouse_mode = Input.MOUSE_MODE_VISIBLE
  local list = standings()
  local place = 1
  for i, r in ipairs(list) do if r == me then place = i end end
  local reward = S.place_reward(place, #list, TI.length, R.laps)
  if R.mode == "net" then reward = math.floor(reward * 1.5) end
  -- карьера: зачёт заезда, награда главы, машина босса
  local career_line, career_ok, patch_new, patch_id = nil, nil, nil, nil
  if R.mode == "career" and R.event then
    local CR = require("res://scripts/career.lua")
    local e, ch = CR.find(R.event)
    career_ok = place <= e.need
    if CR.award(S, e.id, place) then patch_new = place end   -- нашивка: 1 — золото, 2 — серебро, 3 — бронза
    patch_id = e.id
    if career_ok then
      local first = not CR.done(S, e.id)
      CR.state(S).done[e.id] = true
      if first then
        reward = reward + e.reward
        if e.type == "boss" and e.boss_car and not S.data.owned[e.boss_car] then
          S.data.owned[e.boss_car] = true
          career_line = "Машина босса теперь твоя: " .. CAT.car_by_id[e.boss_car].name
        end
        if e.win then CR.state(S).pending = e.id end
      end
    end
    S.menu_return = "career"
  end
  local tricks = RW.total
  S.data.money = S.data.money + reward + tricks
  S.data.races = S.data.races + 1
  if place == 1 then S.data.wins = S.data.wins + 1 end
  if me.best then local b = S.data.best[R.track]; if not b or me.best < b then S.data.best[R.track] = me.best end end
  S.save()
  local ui = U.add(self, "Control", {anchor = 9}); hud.results = ui
  U.rect(ui, 0, 0, 1920, 1080, Color(0, 0, 0, 0.45), {anchor = 9})
  local h = 230 + 52 * #list + ((career_line or career_ok == false) and 64 or 0) + (tricks > 0 and 52 or 0)
  local p = U.panel(ui, 4, 0, 0, 1040, h, {skew = 50})
  local head = place == 1 and "ПОБЕДА!" or ("ФИНИШ: " .. place .. " МЕСТО")
  if career_ok == false then head = "НЕ ЗАЧТЕНО: " .. place .. " МЕСТО" end
  U.title(p, head, 0, 22, 64, {w = 1040, horizontal_alignment = 1, font_color = (career_ok == false) and U.RED or (place == 1 and U.ACCENT or U.TEXT)})
  if patch_id then   -- нашивка заезда: новая — крупно и в цвете, иначе лучшая полученная (или тёмная)
    local CR = require("res://scripts/career.lua"); local md = CR.patch(S, patch_id)
    U.add(p, "TextureRect", {position = Vector2(-70, -60), size = Vector2(patch_new and 210 or 150, patch_new and 210 or 150), texture = CR.patch_tex(patch_id .. "_" .. (md or 1)), stretch_mode = 1,
          modulate = md and Color(1, 1, 1, 1) or Color(0.15, 0.16, 0.2, 0.9)})
    if patch_new then U.title(p, "НОВАЯ НАШИВКА: " .. CR.MEDAL[patch_new], 0, 84, 24, {w = 1040, horizontal_alignment = 1, font_color = CR.MEDAL_COL[patch_new]}) end
  end
  U.label(p, "МЕСТО", 50, 110, 20, {font_color = U.DIM}); U.label(p, "ГОНЩИК", 160, 110, 20, {font_color = U.DIM})
  U.label(p, "ВРЕМЯ", 580, 110, 20, {font_color = U.DIM}); U.label(p, "ЛУЧШИЙ КРУГ", 790, 110, 20, {font_color = U.DIM})
  for i, r in ipairs(list) do
    local y = 140 + (i - 1) * 52
    U.rect(p, 34, y - 4, 970, 46, r == me and Color(1.0, 0.76, 0.1, 0.22) or Color(1, 1, 1, 0.04), {skew = 14})
    U.title(p, tostring(i), 60, y, 30)
    U.label(p, r.name .. "  ·  " .. CAT.car_by_id[r.car_id].name, 160, y + 4, 24, {w = 400})
    U.title(p, r.finished and S.fmt_time(r.time) or "—", 580, y + 2, 24, {w = 200})
    U.title(p, S.fmt_time(r.best), 790, y + 2, 24, {w = 200, font_color = U.ACCENT})
  end
  U.title(p, "НАГРАДА  +" .. S.fmt_money(reward + tricks), 60, h - 80, 34, {font_color = U.ACCENT, w = 520})
  if tricks > 0 then
    local yy = 148 + 52 * #list
    U.title(p, "ТРЮКИ  +" .. S.fmt_money(tricks), 60, yy, 26, {font_color = U.GREEN, w = 280})
    U.label(p, RW.summary(), 340, yy + 4, 18, {w = 660, font_color = U.DIM})
  end
  if career_line then U.title(p, career_line, 0, h - 150, 28, {w = 1040, horizontal_alignment = 1, font_color = U.GREEN}) end
  if career_ok == false then
    local CR = require("res://scripts/career.lua"); local e = CR.find(R.event)
    U.label(p, "Для зачёта нужно место не ниже " .. e.need .. "-го. Попробуй ещё раз.", 0, h - 146, 24, {w = 1040, horizontal_alignment = 1, font_color = U.DIM})
  end
  if R.mode ~= "net" then U.button(p, "ЕЩЁ РАЗ", 580, h - 92, 200, 64, function() get_tree():reload_current_scene() end) end
  U.button(p, "В МЕНЮ", 800, h - 92, 200, 64, function()
    if R.mode == "net" and NET.host then NET.broadcast_peers({t = "end"}); NET.lobby.started = false end
    NET.racing = false
    get_tree():change_scene_to_file("res://scenes/menu.tscn") end, {style = "primary"})
end

-- ------------------------------------------------------------ бот
local function ai_drive(r, dt)
  local car = r.car
  local p = car.global_position
  local v = car.linear_velocity; local speed = v:length()
  local look = 8 + speed * 0.55
  local ti = r.idx + math.floor(look / STEP + 0.5)
  -- объезд соседей
  local fwd = car.global_basis.z * -1
  local want = r.offset; local follow = nil
  for _, o in ipairs(racers) do
    if o ~= r then
      local d = o.car.global_position - p
      local ahead = d:dot(fwd)
      if ahead > -4 and ahead < 14 + speed * 0.45 then   -- впереди и рядом: объехать
        local side = d:dot(right_of(r.idx))
        if math.abs(side) < 2.7 then
          want = (side > 0) and (side - 3.4) or (side + 3.4)
          -- вплотную позади: не таранить — скорость не выше, чем у того, кто впереди
          if ahead > 0 and ahead < 7 + speed * 0.3 then local ov = o.car.linear_velocity:length(); follow = math.min(follow or 999, ov * 0.97 + ahead * 0.15) end
        end
      end
    end
  end
  -- трамплины: бот заранее решает — прыгать (ровно по клину) или объехать по второй полосе (наполовину на клин не заезжает)
  for _, rp in ipairs(STUNT.ramps or {}) do
    local di = (rp.idx - r.idx) % NP
    if di < (70 + speed * 1.2) / STEP or di > NP - 4 then
      r.jump = r.jump or {}
      local j = r.jump[rp.idx]; if j == nil then j = (PHYS2 and r.kind == "player") or (math.random() < 0.55 and speed > 27); r.jump[rp.idx] = j end   -- медленный бот препятствие не перепрыгнет — объезжает
      want = j and rp.lat or (rp.lat > 0 and rp.lat - 4.8 or rp.lat + 4.8)
    end
  end
  local hw = T.width / 2 - 1.6
  want = math.max(-hw, math.min(hw, want))
  r.lane = (r.lane or want) + (want - (r.lane or want)) * math.min(dt * 1.5, 1)
  local target = pt(ti) + right_of(ti) * r.lane
  local d = target - p; d = Vector3(d.x, 0, d.z):normalized()
  local f = Vector3(fwd.x, 0, fwd.z):normalized()
  local cross = f.x * d.z - f.z * d.x
  local ang = math.atan(cross, f:dot(d))
  car.steer_in = math.max(-1, math.min(1, ang * 2.4 / (1 + speed / 40)))   -- на скорости плавнее: без срыва в занос при перестроении
  -- скорость по кривизне впереди
  local g = 9.8 * (0.62 + 0.2 * car.grip_k) * (T.grip or 1) * r.skill
  local vt = 200
  local n_ahead = math.floor((speed * speed / 14 + 40) / STEP)
  for k = 1, n_ahead, 2 do
    local c = math.abs(curv(r.idx + k))
    if c > 1e-4 then
      local vmax = math.sqrt(g / c)
      local allowed = math.sqrt(vmax * vmax + 2 * 7.5 * k * STEP)
      if allowed < vt then vt = allowed end
    end
  end
  -- догонялки: отстающие боты чуть быстрее
  if me and not me.finished then
    local gap = me.total - r.total
    vt = vt * (1 + math.max(-0.14, math.min(0.05, gap / NP * 0.3)))   -- впереди игрока боты заметно сбавляют, позади — догоняют слабо
  end
  if follow then vt = math.min(vt, follow) end
  if speed < vt - 0.5 then car.throttle = 1; car.brakev = 0
  elseif speed > vt + 1.5 then car.throttle = 0; car.brakev = math.min((speed - vt) / 6, 1)
  else car.throttle = 0.4; car.brakev = 0 end
  car.hand = false
end

-- ------------------------------------------------------------ сеть
local remote_by_id = {}
local function on_state(id, f)
  local r = remote_by_id[id]; if not r then return end
  r.seen = true
  -- f: x y z rx ry rz vx vy vz steer rpm gear (резерв) lap idx fin time best
  r.car.net_target(Vector3(f[1], f[2], f[3]), Vector3(f[4], f[5], f[6]), Vector3(f[7], f[8], f[9]), f[10], f[11], f[12])
  r.lap = f[14]; r.idx = f[15]
  if f[16] == 1 and not r.finished then r.finished = true; r.time = f[17] end
  r.best = (f[18] or 0) > 0 and f[18] or r.best
end
local function send_my_state()
  local c = me.car; local p = c.global_position; local rr = c.global_rotation; local v = c.linear_velocity
  local function n(x) return string.format("%.3f", x) end
  NET.send_state({n(p.x), n(p.y), n(p.z), n(rr.x), n(rr.y), n(rr.z), n(v.x), n(v.y), n(v.z), n(c.steering), math.floor(c.rpm), c.gear, 0,
                  me.lap, me.idx, me.finished and 1 or 0, n(me.time), n(me.best or 0)})
end

-- ------------------------------------------------------------ старт
function _ready()
  if Engine.time_scale < 0.01 then Engine.time_scale = 1 end
  TI = CAT.track_by_id[R.track]
  T = require("res://tracks/" .. R.track .. "/data.lua")
  NP = #T.pts; STEP = T.step
  local track = load("res://tracks/" .. R.track .. "/track.tscn"):instantiate()
  add_child(track)
  stunt_track = track
  DEBRIS.reset()
  cam = get_node("Cam")
  WEATHER = WX.resolve(R.weather or "clear", R.track)
  LT.apply(track, R.track, TI.night)
  SCENERY.setup(track, R.track)
  WX.setup(self, track, WEATHER, TI.night and TI.tod == "Ночь", (S.data.settings.volume or 0) - 4)
  PERF.setup(track:get_node_or_null("Env"), track:get_node_or_null("Sun"), WEATHER == "fog")   -- автоподстройка под видеокарту — после света и погоды
  local diff = ({0.8, 0.88, 0.95})[R.difficulty or 2]   -- уровни ботов мягче (игра легче)
  if R.mode == "net" then
    local slot = 1
    for _, id in ipairs(R.order) do
      local p = NET.peers[id]
      if p then
        if id == NET.me then
          me = new_racer("player", S.data.car, S.data.name, slot, S.stats(S.data.car), S.color(S.data.car))
        else
          if not CAT.car_by_id[p.car] then p.car = "komar" end   -- машина из мода, которого у нас нет
          local stats = S.stats(p.car)
          if p.up then local c = CAT.car_by_id[p.car]; stats.hp = c.hp * (1 + 0.08 * (p.up.engine or 0)); stats.grip = c.grip * (1 + 0.05 * (p.up.tires or 0)); stats.mass = c.mass * (1 - 0.04 * (p.up.weight or 0)) end
          local r = new_racer("remote", p.car, p.name, slot, stats, p.color, id)
          r.car.set_remote(true); remote_by_id[id] = r
        end
        slot = slot + 1
      end
    end
    NET.listener = {state = on_state, go = function() if phase == "intro" or phase == "wait" then go_now = true end end,
      fin = function(m) local r = remote_by_id[m.id]; if r and not r.finished then r.finished = true; r.time = m.time; r.best = m.best end end,
      left = function(id) local r = remote_by_id[id]; if r then show_msg(r.name .. " покинул гонку", 3); r.car:queue_free(); remote_by_id[id] = nil
        for i, x in ipairs(racers) do if x == r then table.remove(racers, i); break end end end end}
  else
    -- соперники: машины близкого класса
    local mine = CAT.car_by_id[S.data.car].index
    local nb = R.bots or 5
    local player_slot = nb + 1
    local pool = {}; for i = 1, #NAMES do pool[i] = NAMES[i] end
    if R.opponents then nb = #R.opponents; player_slot = nb + 1 end
    if R.player_first then player_slot = 1 end   -- для проверки при сборке: игрок на поуле
    for b = 1, nb do
      local ci = math.max(1, math.min(#CAT.cars, mine + math.random(-1, 2)))
      local cid = CAT.cars[ci].id
      local opp = R.opponents and R.opponents[b]
      if opp then cid = opp.car; pool[b] = opp.name end
      local st = S.stats(cid)
      local u = S.upgrades(S.data.car); st.hp = st.hp * (1 + 0.06 * (u.engine or 0)); st.grip = st.grip * (1 + 0.04 * (u.tires or 0))
      local col = CAT.paints[CAT.bot_paints[math.random(1, #CAT.bot_paints)]]
      local r = new_racer("ai", cid, pool[b], R.player_first and b + 1 or b, st, col)
      r.skill = diff * (0.95 + math.random() * 0.06)
      if opp then r.skill = diff * opp.skill; r.boss = opp.boss end
      r.car.grip_k = st.grip
    end
    me = new_racer("player", S.data.car, S.data.name, player_slot, S.stats(S.data.car), S.color(S.data.car))
  end
  for _, r in ipairs(racers) do r.car.grip_k = (r.car.grip_k or CAT.car_by_id[r.car_id].grip) * (WX.grip[WEATHER] or 1) end
  if R.mode ~= "net" and me then me.car.grip_k = me.car.grip_k * 1.06 end   -- игра легче: машина игрока чуть цепче (в сетевой — честно)
  cam.target = me.car
  cam.sens = S.data.settings.cam_sens or 1
  cam.mode = S.data.settings.camera or 1
  build_hud()
  RW.start(hud.root)
  get_node("Music").volume_db = (S.data.settings.music or -10) - 6
  get_node("Music"):play()
  phase = "intro"; intro_t = 0
end

function _process(dt)
  -- ввод, общий для всех фаз
  if Input.is_action_just_pressed("pause") and not results_shown then set_pause(cam.fly or not paused) end   -- из облёта Esc возвращает в меню паузы
  if Input.is_action_just_pressed("camera") then cam.mode = (cam.mode >= 4) and 1 or (cam.mode + 1); S.data.settings.camera = cam.mode; if not paused then Input.mouse_mode = Input.MOUSE_MODE_VISIBLE end end
  if Input.is_action_just_pressed("free_cam") and not paused and not results_shown then   -- свободная камера: вкл/выкл, вид за машиной запоминается
    if cam.mode == 5 then cam.mode = S.data.settings.camera or 1 else cam.mode = 5 end
    show_msg(cam.mode == 5 and "Свободная камера: мышь / правый стик / I J K L, колесо — ближе и дальше" or "Камера за машиной", 2.5)
    Input.mouse_mode = cam.mode == 5 and Input.MOUSE_MODE_CAPTURED or Input.MOUSE_MODE_VISIBLE
  end
  cam.look_back = Input.is_action_pressed("look_back")
  if paused and R.mode ~= "net" then return end
  PERF.update()
  DEBRIS.update(dt)
  STUNT.update(dt)
  SCENERY.update(dt)
  if me and me.car and is_instance_valid(me.car) then WX.update(dt, cam.global_position, me.car.linear_velocity) end
  -- фаза представления трассы
  if phase == "intro" then
    intro_t = intro_t + dt
    if stunt_track and intro_t > 0.1 then STUNT.build_ramps(stunt_track, T, R.track); STUNT.build_props(stunt_track, T, R.track); stunt_track = nil end
    local ready = intro_t > 2.2 or Input.is_action_just_pressed("ui_accept")
    if R.mode == "net" and ready then
      -- сетевая гонка: хост ждёт, пока все загрузят трассу, и даёт общий старт
      if NET.host then
        local all = true; for _, r in pairs(remote_by_id) do if not r.seen then all = false end end
        if all or intro_t > 15 then NET.broadcast_peers({t = "go"}); go_now = true end
      elseif intro_t > 25 then go_now = true end
      if not go_now then hud.sub.text = "Ожидание игроков…" end
      ready = go_now
    end
    if ready then phase = "countdown"; cd = 3.99; hud.title.visible = false; hud.sub.visible = false end
  elseif phase == "countdown" then
    if R.mode == "net" and NET.host and cd > 2.5 then NET.broadcast_peers({t = "go"}) end   -- повтор на случай потери пакета
    local before = math.ceil(cd)
    cd = cd - dt
    local now = math.ceil(cd)
    if now ~= before and now > 0 then hud.big.text = tostring(now); hud.big.font_color = U.TEXT; get_node("Beep"):play() end
    if cd <= 0 then phase = "race"; hud.big.text = "СТАРТ!"; hud.big.font_color = U.ACCENT; msg_t = 0; get_node("BeepGo"):play(); go_t = 1.0
      for _, r in ipairs(racers) do r.lap_start = 0 end end
  end
  if phase == "race" or phase == "done" then
    clock = clock + dt
    if go_t then go_t = go_t - dt; if go_t <= 0 then hud.big.text = ""; go_t = nil end end
  end
  local racing = phase == "race" or phase == "done"
  if AUTOPILOT and racing and PHYS2 then   -- проверка подвески: крен, тангаж, боковое ускорение машины игрока
    local r = racers[#racers]; for _, q in ipairs(racers) do if q.kind == "player" then r = q end end
    local c = r.car; local B = c.global_basis; local v = c.linear_velocity
    P2 = P2 or {t = 0, roll = 0, pitch = 0, lat = 0, flips = 0, lv = v, lines = {}}
    local acc = (v - P2.lv) / math.max(dt, 1e-3); P2.lv = v
    P2.sp = P2.sp or {}; table.insert(P2.sp, 1, c.kmh); P2.sp[16] = nil
    if (P2.sp[15] or 0) - c.kmh > 45 and (P2.crash_t or -9) < clock - 2 then P2.crash_t = clock   -- резкая остановка: кто рядом
      local near = {}; local p0 = c.global_position
      for _, o in ipairs(racers) do if o ~= r then local d = o.car.global_position - p0; if d:length() < 9 then near[#near + 1] = string.format("%s d%.1f h%.1f %.0fkm/h", o.name, d:length(), d.y, o.car.kmh) end end end
      for _, b in ipairs(STUNT.bodies and STUNT.bodies() or {}) do local d = b.global_position - p0; if d:length() < 7 then near[#near + 1] = string.format("предмет %.0fкг d%.1f h%.1f", b.mass, d:length(), d.y) end end
      P2.lines[#P2.lines + 1] = string.format("УДАР T=%.1f %.0f->%.0f поз %.1f %.1f %.1f дорога y%.1f: ", clock, P2.sp[15], c.kmh, p0.x, p0.y, p0.z, pt(r.idx).y) .. table.concat(near, "; ") end
    local roll = math.deg(math.asin(math.max(-1, math.min(1, B.x.y)))); local pitch = math.deg(math.asin(math.max(-1, math.min(1, -B.z.y))))
    local lat = acc:dot(B.x) / 9.81
    P2.alat = (P2.alat or 0) + (lat - (P2.alat or 0)) * math.min(dt * 8, 1)
    if c.kmh > 30 then P2.roll = math.max(P2.roll, math.abs(roll)); P2.pitch = math.max(P2.pitch, math.abs(pitch)); P2.lat = math.max(P2.lat, math.abs(P2.alat)) end
    if B.y.y < 0.5 then P2.flips = P2.flips + dt end
    local hy = c.global_position.y - pt(r.idx).y
    if c.airborne then P2.at = (P2.at or 0) + dt; P2.ah = math.max(P2.ah or 0, hy)
    elseif (P2.at or 0) > 0.2 then P2.jumps = (P2.jumps or "") .. string.format(" [%.0f%% air%.2fs h%.1f %.0fkm/h]", r.idx / NP * 100, P2.at, P2.ah, c.kmh); P2.at = 0; P2.ah = 0
    else P2.at = 0; P2.ah = 0 end
    P2.t = P2.t - dt
    if P2.t <= 0 then P2.t = 0.5
      P2.lines[#P2.lines + 1] = string.format("T=%.1f %.0fkm/h L%d %.0f%% roll%.1f pitch%.1f latg%.2f sk%.2f sa%.2f rs%d up%.2f st%.2f th%.2f br%.2f",
        clock, c.kmh, r.lap, r.idx / NP * 100, roll, pitch, P2.alat, c.skid, c.slip_angle or 0, r.resp or 0, B.y.y, c.steering or 0, c.throttle, c.brakev)
      P2.lines[#P2.lines + 1] = "  tricks " .. RW.total .. ": " .. RW.summary() .. " hits=" .. (c.hit_count or 0) .. " dmg=" .. string.format("%.1f", c.damage_total or 0)
      P2.lines[#P2.lines + 1] = string.format("  max: roll%.1f pitch%.1f latg%.2f flip%.1fs laps%s ramps%d props%d jumps:%s", P2.roll, P2.pitch, P2.lat, P2.flips, table.concat(P2.laps or {}, ","), #(STUNT.ramps or {}), STUNT.nprops or -1, P2.jumps or "")
      Save.write("phys_log.txt", table.concat(P2.lines, "\n")); table.remove(P2.lines); table.remove(P2.lines) end
  end
  if AUTOPILOT and racing and not PHYS2 then   -- проверка физики при сборке: журнал скоростей, заносов и возвратов на трассу
    log_t = (log_t or 0) - dt
    if log_t <= 0 then log_t = (clock > 3.5 and clock < 7) and 0.1 or (OFFROAD or clock < 10) and 0.5 or 5
      local out = string.format("T=%.0f", clock)
      for _, r in ipairs(racers) do
        local P0 = r.car.global_position; local nd = 999
        for _, o in ipairs(racers) do if o ~= r then nd = math.min(nd, (o.car.global_position - P0):length()) end end
        out = out .. string.format(" | %s %s %.0fkm/h L%d %.0f%% sk%.2f sa%.2f rs%d up%.2f near%.1f x%.0f z%.0f", r.name, r.car_id, r.car.kmh, r.lap, r.idx / NP * 100, r.car.skid, r.car.slip_angle or 0, r.resp or 0, r.car.global_basis.y.y, nd, P0.x, P0.z) .. string.format(" th%.2f br%.2f st%.2f g%d air%s", r.car.throttle, r.car.brakev, r.car.steering or 0, r.car.gear or 0, tostring(r.car.airborne)) .. (r.kind == "player" and (" W:" .. r.car.dbg_wheels() .. string.format(" vy%.1f", r.car.linear_velocity.y)) or "")
        if r.kind == "player" then local pp = r.car.global_position; local q = pt(r.idx); out = out .. string.format(" y%.1f road_y%.1f off%.0fm", pp.y, q.y, math.sqrt((pp.x - q.x)^2 + (pp.z - q.z)^2)) end end
      PHYS_LOG = (PHYS_LOG or "") .. out .. "\n"; Save.write("phys_log.txt", PHYS_LOG) end
  end
  -- управление
  for _, r in ipairs(racers) do
    local c = r.car
    if r.kind == "player" and not r.finished and not AUTOPILOT then
      c.throttle = Input.get_action_strength("accelerate")
      c.brakev = Input.get_action_strength("brake")
      c.steer_in = Input.get_axis("steer_left", "steer_right")
      c.hand = Input.is_action_pressed("handbrake")
      if Input.is_action_just_pressed("reset") and racing then respawn(r) end
    elseif r.kind == "ai" or (r.kind == "player" and (r.finished or AUTOPILOT)) then
      if racing then ai_drive(r, dt) end
      if OFFROAD and r.kind == "player" and racing and clock > 4 and clock < 6.5 then c.steer_in = 0.35; c.throttle = 0.7; c.brakev = 0 end   -- проверка: съезд на землю
      if WALLTEST and r.kind == "player" and racing and clock > 0.2 and clock < WALLTEST then c.steer_in = 0.12; c.throttle = 0.8; c.brakev = 0 end
    end
    if not racing and r.kind ~= "remote" then c.brakev = 0; c.hand = true; c.steer_in = 0; c.prestart = true
      if r.kind ~= "player" then c.throttle = 0 end
    elseif c.prestart then c.prestart = false end
  end
  -- прогресс по трассе
  for _, r in ipairs(racers) do
    if r.kind ~= "remote" then
      local p = r.car.global_position
      local prev = r.idx
      local i, dist = nearest(p, r.idx)
      r.idx = i
      if racing and not r.finished then
        if i > NP * 0.4 and i < NP * 0.6 then r.half = true end
        if prev > NP * 0.85 and i < NP * 0.15 and r.half then
          r.half = false
          if r.lap >= 1 then
            local lt = clock - r.lap_start
            r.last_lap = lt
            if PHYS2 and r.kind == "player" and P2 then P2.laps = P2.laps or {}; P2.laps[#P2.laps + 1] = string.format("%.1f", lt) end
            if not r.best or lt < r.best then r.best = lt; if r == me and r.lap >= 1 then show_msg("ЛУЧШИЙ КРУГ  " .. S.fmt_time(lt), 2.5) end end
          end
          r.lap = r.lap + 1; r.lap_start = clock
          if r.lap > R.laps then
            if r == me then RW.finish(me, R.laps) end
            r.finished = true; r.time = clock
            finish_order[#finish_order + 1] = r
            if r == me then
              phase = "done"; first_finish_t = first_finish_t or clock
              hud.big.text = "ФИНИШ"; hud.big.font_color = U.GOLD; go_t = 3
              if R.mode == "net" then NET.broadcast_peers({t = "fin", id = NET.me, time = r.time, best = r.best}) end
            end
          elseif r == me and r.lap == R.laps and R.laps > 1 then show_msg("ПОСЛЕДНИЙ КРУГ", 2.5) end
        end
      end
      -- застрял / перевернулся / упал
      local c = r.car
      if racing then
        if c.global_basis.y.y < 0.25 then r.flip = r.flip + dt else r.flip = 0 end
        if c.kmh < 4 and (c.throttle > 0.5 or r.kind == "ai") then r.stuck = r.stuck + dt else r.stuck = math.max(0, r.stuck - dt) end
        if r.flip > 2.0 or r.stuck > (r.kind == "ai" and 3 or 4) or p.y < pt(i).y - 25 or dist > T.width * 4 + 40 then respawn(r) end
      end
    end
    r.total = r.lap * NP + ((r.idx - 1) % NP)
  end
  -- неправильное направление
  if racing and not me.finished then
    local f = me.car.global_basis.z * -1
    if f:dot(tangent(me.idx)) < -0.4 and me.car.kmh > 10 then wrong_t = wrong_t + dt else wrong_t = 0 end
    if wrong_t > 1.5 then show_msg("НЕВЕРНОЕ НАПРАВЛЕНИЕ!", 0.3) end
  end
  -- сеть
  if R.mode == "net" then
    send_t = send_t + dt
    if send_t >= 1 / 30 then send_t = 0; send_my_state() end
    local log = ""; for i = 1, math.min(3, #NET.log) do log = log .. NET.log[i] .. "\n" end; hud.netlog.text = log
    if NET.host_gone and not NET.host and not results_shown then show_msg("Хост отключился — гонка продолжается", 3) end
  end
  RW.update(dt, {me = me, racers = racers, T = T, NP = NP, pt = pt, right_of = right_of, tangent = tangent, curv = curv, clock = clock,
                 racing = racing, accel = Input.get_action_strength("accelerate")})
  -- конец гонки
  if me.finished and not results_shown then
    local all = true; for _, r in ipairs(racers) do if not r.finished then all = false end end
    if all or clock - first_finish_t > (R.mode == "net" and 40 or 4) then show_results() end
  end
  -- интерфейс
  local c = me.car
  local list = standings()
  local myplace = 1; for i, r in ipairs(list) do if r == me then myplace = i end end
  hud.pos.text = tostring(myplace); hud.pos_of.text = "/" .. #list
  hud.lap.text = "КРУГ " .. math.max(1, math.min(me.lap, R.laps)) .. "/" .. R.laps
  hud.time.text = S.fmt_time(racing and (me.finished and me.time or clock) or 0)
  hud.best.text = me.best and ("ЛУЧШИЙ " .. S.fmt_time(me.best)) or (S.data.best[R.track] and ("РЕКОРД " .. S.fmt_time(S.data.best[R.track])) or "")
  for i = 1, #hud.rows do
    local r = list[i]
    if r then
      local gap = r.finished and ("   " .. S.fmt_time(r.time)) or ""
      hud.rows[i].text = i .. "   " .. r.name .. gap
      local mine = r == me
      hud.rows[i].font_color = mine and U.DARK or (r.kind == "remote" and Color(0.45, 1, 0.6, 1) or U.TEXT)
      hud.row_bg[i].color = mine and U.ACCENT or Color(0.05, 0.06, 0.08, 0.7)
      hud.row_bg[i].color2 = mine and Color(1.0, 0.76, 0.1, 0.5) or Color(0.05, 0.06, 0.08, 0.15)
      hud.row_bg[i].visible = true
    else hud.rows[i].text = ""; hud.row_bg[i].visible = false end
  end
  hud.speed.text = tostring(math.floor(c.kmh + 0.5))
  hud.gear.text = c.in_reverse and "R" or tostring(c.gear)
  local x = c.rpm / 7600
  local lit = math.floor(x * #hud.seg + 0.5)
  for k, sg in ipairs(hud.seg) do
    if k <= lit then sg.color = (k > #hud.seg * 0.86) and U.RED or (k > #hud.seg * 0.66 and U.ACCENT or U.ACCENT2)
    else sg.color = Color(1, 1, 1, 0.16) end
  end
  for i, r in ipairs(racers) do
    local d = hud.dots[i]
    if d and is_instance_valid(r.car) then
      local p = r.car.global_position
      local x = ((p.x - TI.map_lo[1]) * TI.map_scale + TI.map_off[1]) * hud.map_k
      local y = ((p.z - TI.map_lo[2]) * TI.map_scale + TI.map_off[2]) * hud.map_k
      local s = d.size.x
      d.position = Vector2(x - s / 2, y - s / 2)
    elseif d then d.visible = false end
  end
  if msg_t > 0 then msg_t = msg_t - dt; if msg_t <= 0 then hud.msg.text = "" end end
end

function _exit_tree()
  PERF.stop()
  NET.listener = nil
  Engine.time_scale = 1
end
