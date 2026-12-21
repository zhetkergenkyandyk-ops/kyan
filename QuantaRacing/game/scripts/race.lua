-- Гонка: трасса, машины (игрок, боты, сетевые игроки), круги и позиции, интерфейс, пауза и итоги
local S = require("res://scripts/state.lua")
local NET = require("res://scripts/net.lua")
local U = require("res://scripts/ui.lua")
local CAT = S.cat

local R = S.race
local LT = require("res://scripts/lighting.lua")
local WX = require("res://scripts/weather.lua")
local WEATHER = "clear"
local T                -- данные трассы (data.lua)
local TI               -- описание трассы из каталога
local NP, STEP
local racers = {}
local me = nil
local cam
local hud = {}
local phase = "intro"  -- intro / countdown / race / done
local clock = 0         -- время гонки
local cd = 4.0          -- обратный отсчёт
local intro_t = 0
local paused = false
local results_shown = false
local first_finish_t = nil
local msg_t = 0
local send_t = 0
local wrong_t = 0
local finish_order = {}
local NAMES = {"Макс", "Лена", "Артём", "Ника", "Дима", "Соня", "Тимур", "Ева", "Рома", "Алиса", "Гоша", "Вика"}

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
  local car = load("res://cars/" .. id .. "/car.tscn"):instantiate()
  car.position = Vector3(g[1], g[2] + 0.3, g[3])
  car.rotation = Vector3(0, g[4], 0)
  add_child(car)
  local s2 = {}; for k, v in pairs(stats) do s2[k] = v end
  s2.grip = (s2.grip or 1) * (WX.grip[WEATHER] or 1)
  car.setup(id, s2)
  local info = CAT.car_by_id[id]
  if info.paint and color then local p = car:get_node_or_null("Paint"); if p then p.albedo_color = Color(color[1], color[2], color[3], 1) end end
  if TI.night or WEATHER == "rain" or WEATHER == "storm" or WEATHER == "fog" then car.set_lights(true) end
  WX.add_spray(car, 4.4)
  return car
end

local function new_racer(kind, id, name, slot, stats, color, net_id)
  local car = spawn_car(id, slot, stats, color)
  local r = {kind = kind, car = car, car_id = id, name = name, lap = 0, idx = nil, half = true, finished = false, time = 0, best = nil, lap_start = 0,
             stuck = 0, flip = 0, offset = (math.random() - 0.5) * T.width * 0.4, skill = 1, net_id = net_id, last_lap = nil, total = 0, prog = 0}
  r.idx = nearest(car.global_position)
  car.driver = kind
  racers[#racers + 1] = r
  return r
end

local function respawn(r)
  local i = r.idx
  local p = pt(i); local t = tangent(i)
  local yaw = math.atan(-t.x, -t.z)
  r.car.respawn(p + Vector3(0, 1.2, 0), yaw)
  r.stuck = 0; r.flip = 0
  if r == me then cam.snap() end
end

-- ------------------------------------------------------------ интерфейс
local function build_hud()
  local root = U.add(self, "Control", {anchor = 9})
  hud.root = root
  -- позиция, круг, время
  local tl = U.panel(root, 0, 30, 30, 360, 190)
  hud.pos = U.label(tl, "1/8", 24, 10, 72, {font_color = U.TEXT, w = 200})
  hud.pos_l = U.label(tl, "МЕСТО", 26, 96, 18, {font_color = U.DIM})
  hud.lap = U.label(tl, "КРУГ 1/3", 190, 22, 30, {w = 170})
  hud.time = U.label(tl, "0:00.000", 190, 62, 26, {font_color = U.DIM, w = 170})
  hud.best = U.label(tl, "ЛУЧШИЙ --:--.---", 24, 140, 20, {font_color = U.GOLD, w = 330})
  -- таблица гонщиков
  hud.board = U.panel(root, 0, 30, 236, 360, 40 + 34 * math.min(#racers, 8))
  hud.rows = {}
  for i = 1, math.min(#racers, 8) do
    hud.rows[i] = U.label(hud.board, "", 18, 12 + (i - 1) * 34, 22, {w = 330})
  end
  -- мини-карта
  local ms = 320
  local mp = U.panel(root, 2, -30, 30, ms + 20, ms + 20, {color = Color(0.02, 0.03, 0.05, 0.55)})
  hud.map = U.add(mp, "TextureRect", {texture = "res://tracks/" .. R.track .. "/map.png", position = Vector2(10, 10), size = Vector2(ms, ms), stretch_mode = 0})
  hud.dots = {}
  hud.map_k = ms / TI.map_size
  for i, r in ipairs(racers) do
    local col = r == me and U.ACCENT2 or (r.kind == "remote" and Color(0.3, 1, 0.5, 1) or Color(1, 1, 1, 0.9))
    hud.dots[i] = U.rect(hud.map, 0, 0, r == me and 16 or 11, r == me and 16 or 11, col)
  end
  -- спидометр
  local sp = U.add(root, "Control", {anchor = 8, position = Vector2(-40, -40), size = Vector2(300, 300)})
  U.add(sp, "Panel", {position = Vector2(0, 0), size = Vector2(300, 300), color = Color(0.02, 0.03, 0.05, 0.6), corner_radius = 150, border_width = 0})
  hud.rpm = U.add(sp, "RadialProgress", {position = Vector2(14, 14), size = Vector2(272, 272), value = 0, max_value = 100, thickness = 14, show_percentage = false,
                                          fill_color = U.ACCENT, back_color = Color(1, 1, 1, 0.08)})
  hud.speed = U.label(sp, "0", 0, 80, 96, {w = 300, horizontal_alignment = 1})
  hud.unit = U.label(sp, "км/ч", 0, 186, 22, {w = 300, horizontal_alignment = 1, font_color = U.DIM})
  hud.gear = U.label(sp, "1", 0, 30, 40, {w = 300, horizontal_alignment = 1, font_color = U.GOLD})
  hud.nitro = U.bar(root, -40, -350, 300, 16, 100, 100, Color(0.3, 0.7, 1, 1), {anchor = 8})
  U.label(root, "НИТРО  [Shift]", -40, -380, 18, {anchor = 8, w = 300, horizontal_alignment = 2, font_color = U.DIM})
  -- центр: отсчёт и сообщения
  hud.big = U.label(root, "", 0, -120, 200, {anchor = 4, w = 1000, h = 260, horizontal_alignment = 1, vertical_alignment = 1, outline = true, outline_size = 0.04})
  hud.msg = U.label(root, "", 0, 170, 40, {anchor = 4, w = 1400, h = 60, horizontal_alignment = 1, outline = true, font_color = U.GOLD})
  hud.hint = U.label(root, "W/S — газ/тормоз · A/D — руль · Пробел — ручник · Shift — нитро · C — камера · Q — назад · R — на трассу · Esc — пауза",
                     0, -18, 18, {anchor = 7, w = 1600, h = 30, horizontal_alignment = 1, font_color = Color(1, 1, 1, 0.55)})
  hud.title = U.label(root, TI.name, 0, 60, 54, {anchor = 1, w = 1200, h = 70, horizontal_alignment = 1, outline = true})
  hud.sub = U.label(root, TI.desc .. "  ·  " .. string.format("%.1f км", TI.length / 1000) .. "  ·  кругов: " .. R.laps .. "  ·  " .. WX.names[WEATHER], 0, 130, 24,
                    {anchor = 1, w = 1400, h = 40, horizontal_alignment = 1, font_color = U.DIM, outline = true})
  hud.netlog = U.label(root, "", -40, 380, 18, {anchor = 2, w = 420, h = 160, horizontal_alignment = 2, font_color = U.DIM})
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
  if on then
    pause_ui = U.add(self, "Control", {anchor = 9})
    U.rect(pause_ui, 0, 0, 1920, 1080, Color(0, 0, 0, 0.55), {anchor = 9})
    local p = U.panel(pause_ui, 4, 0, 0, 520, 420)
    U.label(p, "ПАУЗА", 0, 30, 54, {w = 520, horizontal_alignment = 1})
    U.button(p, "Продолжить", 60, 130, 400, 64, function() set_pause(false) end)
    U.button(p, "Начать заново", 60, 210, 400, 64, function() Engine.time_scale = 1; if R.mode == "net" then return end get_tree():reload_current_scene() end,
             {disabled = R.mode == "net"})
    U.button(p, "Выйти в меню", 60, 290, 400, 64, function()
      Engine.time_scale = 1
      if R.mode == "net" then NET.broadcast_peers({t = "bye", id = NET.me}); NET.leave() end
      get_tree():change_scene_to_file("res://scenes/menu.tscn") end)
  end
end

local function show_results()
  if results_shown then return end
  results_shown = true
  local list = standings()
  local place = 1
  for i, r in ipairs(list) do if r == me then place = i end end
  local reward = S.place_reward(place, #list, TI.length, R.laps)
  if R.mode == "net" then reward = math.floor(reward * 1.5) end
  S.data.money = S.data.money + reward
  S.data.races = S.data.races + 1
  if place == 1 then S.data.wins = S.data.wins + 1 end
  if me.best then local b = S.data.best[R.track]; if not b or me.best < b then S.data.best[R.track] = me.best end end
  S.save()
  local ui = U.add(self, "Control", {anchor = 9}); hud.results = ui
  U.rect(ui, 0, 0, 1920, 1080, Color(0, 0, 0, 0.45), {anchor = 9})
  local h = 230 + 52 * #list
  local p = U.panel(ui, 4, 0, 0, 1000, h)
  U.label(p, place == 1 and "ПОБЕДА!" or ("ФИНИШ: " .. place .. " МЕСТО"), 0, 26, 56, {w = 1000, horizontal_alignment = 1, font_color = place == 1 and U.GOLD or U.TEXT})
  U.label(p, "МЕСТО", 50, 110, 20, {font_color = U.DIM}); U.label(p, "ГОНЩИК", 160, 110, 20, {font_color = U.DIM})
  U.label(p, "ВРЕМЯ", 560, 110, 20, {font_color = U.DIM}); U.label(p, "ЛУЧШИЙ КРУГ", 760, 110, 20, {font_color = U.DIM})
  for i, r in ipairs(list) do
    local y = 140 + (i - 1) * 52
    if r == me then U.rect(p, 30, y - 4, 940, 46, Color(0.12, 0.62, 1.0, 0.22)) end
    U.label(p, tostring(i), 60, y, 30)
    U.label(p, r.name .. "  ·  " .. CAT.car_by_id[r.car_id].name, 160, y + 4, 24, {w = 400})
    U.label(p, r.finished and S.fmt_time(r.time) or "не финишировал", 560, y + 4, 24, {w = 200})
    U.label(p, S.fmt_time(r.best), 760, y + 4, 24, {w = 200, font_color = U.GOLD})
  end
  U.label(p, "Награда: +" .. S.fmt_money(reward), 50, h - 76, 30, {font_color = U.GOLD, w = 500})
  if R.mode ~= "net" then U.button(p, "Ещё раз", 560, h - 86, 190, 60, function() get_tree():reload_current_scene() end) end
  U.button(p, "В меню", 770, h - 86, 190, 60, function()
    if R.mode == "net" and NET.host then NET.broadcast_peers({t = "end"}); NET.lobby.started = false end
    NET.racing = false
    get_tree():change_scene_to_file("res://scenes/menu.tscn") end)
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
  local want = r.offset
  for _, o in ipairs(racers) do
    if o ~= r then
      local d = o.car.global_position - p
      local ahead = d:dot(fwd)
      if ahead > 0 and ahead < 14 + speed * 0.3 then
        local side = d:dot(right_of(r.idx))
        if math.abs(side) < 2.4 then want = (side > 0) and (side - 3.2) or (side + 3.2) end
      end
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
  car.steer_in = math.max(-1, math.min(1, ang * 2.4))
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
    vt = vt * (1 + math.max(-0.06, math.min(0.08, gap / NP * 0.25)))
  end
  if speed < vt - 0.5 then car.throttle = 1; car.brakev = 0
  elseif speed > vt + 1.5 then car.throttle = 0; car.brakev = math.min((speed - vt) / 6, 1)
  else car.throttle = 0.4; car.brakev = 0 end
  car.hand = false
  car.nitro_on = vt > speed + 15 and speed > 20 and math.abs(ang) < 0.08
end

-- ------------------------------------------------------------ сеть
local remote_by_id = {}
local function on_state(id, f)
  local r = remote_by_id[id]; if not r then return end
  r.seen = true
  -- f: x y z rx ry rz vx vy vz steer rpm gear nitro lap idx fin time best
  r.car.net_target(Vector3(f[1], f[2], f[3]), Vector3(f[4], f[5], f[6]), Vector3(f[7], f[8], f[9]), f[10], f[11], f[12], f[13] == 1)
  r.lap = f[14]; r.idx = f[15]
  if f[16] == 1 and not r.finished then r.finished = true; r.time = f[17] end
  r.best = (f[18] or 0) > 0 and f[18] or r.best
end
local function send_my_state()
  local c = me.car; local p = c.global_position; local rr = c.global_rotation; local v = c.linear_velocity
  local function n(x) return string.format("%.3f", x) end
  NET.send_state({n(p.x), n(p.y), n(p.z), n(rr.x), n(rr.y), n(rr.z), n(v.x), n(v.y), n(v.z), n(c.steering), math.floor(c.rpm), c.gear, c.nitro_active and 1 or 0,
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
  cam = get_node("Cam")
  WEATHER = WX.resolve(R.weather or "clear", R.track)
  LT.apply(track, R.track, TI.night)
  WX.setup(self, track, WEATHER, TI.night and TI.tod == "Ночь", (S.data.settings.volume or 0) - 4)
  local diff = ({0.84, 0.93, 1.0})[R.difficulty or 2]
  if R.mode == "net" then
    local slot = 1
    for _, id in ipairs(R.order) do
      local p = NET.peers[id]
      if p then
        if id == NET.me then
          me = new_racer("player", S.data.car, S.data.name, slot, S.stats(S.data.car), S.color(S.data.car))
        else
          local stats = S.stats(p.car)
          if p.up then local c = CAT.car_by_id[p.car]; stats.hp = c.hp * (1 + 0.08 * (p.up.engine or 0)); stats.grip = c.grip * (1 + 0.05 * (p.up.tires or 0)) end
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
    for i = #pool, 2, -1 do local j = math.random(1, i); pool[i], pool[j] = pool[j], pool[i] end
    for b = 1, nb do
      local ci = math.max(1, math.min(#CAT.cars, mine + math.random(-1, 2)))
      local cid = CAT.cars[ci].id
      local st = S.stats(cid)
      local u = S.upgrades(S.data.car); st.hp = st.hp * (1 + 0.06 * (u.engine or 0)); st.grip = st.grip * (1 + 0.04 * (u.tires or 0))
      local col = CAT.paints[CAT.bot_paints[math.random(1, #CAT.bot_paints)]]
      local r = new_racer("ai", cid, pool[b], b, st, col)
      r.skill = diff * (0.95 + math.random() * 0.06)
      r.car.grip_k = st.grip
    end
    me = new_racer("player", S.data.car, S.data.name, player_slot, S.stats(S.data.car), S.color(S.data.car))
  end
  for _, r in ipairs(racers) do r.car.grip_k = (r.car.grip_k or CAT.car_by_id[r.car_id].grip) * (WX.grip[WEATHER] or 1) end
  cam.target = me.car
  cam.mode = S.data.settings.camera or 1
  build_hud()
  get_node("Music").volume_db = (S.data.settings.music or -10) - 6
  get_node("Music"):play()
  phase = "intro"; intro_t = 0
end

function _process(dt)
  -- ввод, общий для всех фаз
  if Input.is_action_just_pressed("pause") and not results_shown then set_pause(not paused) end
  if Input.is_action_just_pressed("camera") then cam.mode = cam.mode % 4 + 1; S.data.settings.camera = cam.mode end
  cam.look_back = Input.is_action_pressed("look_back")
  if paused and R.mode ~= "net" then return end
  if me and me.car and is_instance_valid(me.car) then WX.update(dt, cam.global_position, me.car.linear_velocity) end
  -- фаза представления трассы
  if phase == "intro" then
    intro_t = intro_t + dt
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
  -- управление
  for _, r in ipairs(racers) do
    local c = r.car
    if r.kind == "player" and not r.finished then
      c.throttle = Input.get_action_strength("accelerate")
      c.brakev = Input.get_action_strength("brake")
      c.steer_in = Input.get_axis("steer_left", "steer_right")
      c.hand = Input.is_action_pressed("handbrake")
      c.nitro_on = Input.is_action_pressed("nitro")
      if Input.is_action_just_pressed("nitro") and c.nitro > 0.05 and racing then get_node("NitroSnd"):play() end
      if Input.is_action_just_pressed("reset") and racing then respawn(r) end
    elseif r.kind == "ai" or (r.kind == "player" and r.finished) then
      if racing then ai_drive(r, dt) end
    end
    if not racing and r.kind ~= "remote" then c.brakev = 0; c.hand = true; c.steer_in = 0; c.nitro_on = false; c.prestart = true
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
            if not r.best or lt < r.best then r.best = lt; if r == me and r.lap >= 1 then show_msg("ЛУЧШИЙ КРУГ  " .. S.fmt_time(lt), 2.5) end end
          end
          r.lap = r.lap + 1; r.lap_start = clock
          if r.lap > R.laps then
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
        if r.flip > 2.0 or r.stuck > (r.kind == "ai" and 3 or 6) or p.y < pt(i).y - 25 or dist > T.width * 4 + 40 then respawn(r) end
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
  -- конец гонки
  if me.finished and not results_shown then
    local all = true; for _, r in ipairs(racers) do if not r.finished then all = false end end
    if all or clock - first_finish_t > (R.mode == "net" and 40 or 4) then show_results() end
  end
  -- интерфейс
  local c = me.car
  local list = standings()
  local myplace = 1; for i, r in ipairs(list) do if r == me then myplace = i end end
  hud.pos.text = myplace .. "/" .. #list
  hud.lap.text = "КРУГ " .. math.max(1, math.min(me.lap, R.laps)) .. "/" .. R.laps
  hud.time.text = S.fmt_time(racing and (me.finished and me.time or clock) or 0)
  hud.best.text = "ЛУЧШИЙ " .. S.fmt_time(me.best) .. ((S.data.best[R.track] and ("   РЕКОРД " .. S.fmt_time(S.data.best[R.track]))) or "")
  for i = 1, #hud.rows do
    local r = list[i]
    if r then
      local gap = ""
      if r.finished then gap = S.fmt_time(r.time) end
      hud.rows[i].text = i .. ".  " .. r.name .. "   " .. gap
      hud.rows[i].font_color = r == me and U.ACCENT2 or (r.kind == "remote" and Color(0.4, 1, 0.6, 1) or U.TEXT)
    else hud.rows[i].text = "" end
  end
  hud.speed.text = tostring(math.floor(c.kmh + 0.5))
  hud.gear.text = c.in_reverse and "R" or tostring(c.gear)
  hud.rpm.value = c.rpm / 7600 * 100
  hud.rpm.fill_color = c.rpm > 7000 and Color(1, 0.25, 0.2, 1) or U.ACCENT
  hud.nitro.value = c.nitro * 100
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
  NET.listener = nil
  Engine.time_scale = 1
end
