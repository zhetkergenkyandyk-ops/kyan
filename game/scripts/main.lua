-- Милый Офис: главный скрипт. Ввод, режимы, найм; правила в sim, картинка в view, панели в ui.
local D = require("scripts/data")
local G_ = require("scripts/gen")
local sim = require("scripts/sim")
local V = require("scripts/view")
local U = require("scripts/ui")

local floor, min, max, abs = math.floor, math.min, math.max, math.abs
local SAVE = "save2.dat"

local G = { mode = "idle", panel = nil, buildTab = "work", buildPage = 1, teamPage = 1, speed = 1, rev = 0,
  draw = {}, chunks = {}, rot = 0, notes = {}, say = "", offer = 0 }

local pending, players, lastPlayed = {}, {}, {}
local music, saveT, clock, scale = nil, 0, 0, 1
local lastTile, pressed = nil, false

function G.queue(fn) pending[#pending + 1] = fn end

local function save()
  saveT = 0
  if save_data then save_data(SAVE, sim.serialize()) end
end

local function sound(name)
  if not sim.S.sound then return end
  if lastPlayed[name] and clock - lastPlayed[name] < 0.12 then return end
  lastPlayed[name] = clock
  if players[name] then players[name]:play() end
end

local function syncMusic()
  if sim.S.music and not music:is_playing() then music:play()
  elseif not sim.S.music and music:is_playing() then music:stop() end
end

function G.changed()
  G.rev = G.rev + 1
  syncMusic()
  save()
end

-- ====================================================================== режимы и панели
local function idleMode()
  G.mode, G.placeId, G.moving, G.paintFin, G.drawW = "idle", nil, nil, nil, nil
  G.draw, G.chunks = {}, {}
end

function G.cancel(close)
  idleMode()
  if close then G.panel, G.selW, G.selItem = nil, nil, nil end
  G.rev = G.rev + 1
end

function G.openPanel(name)
  local was = G.panel
  G.cancel(true)
  if was ~= name then G.panel = name end
end

function G.selectWorker(w)
  G.cancel(true)
  G.panel, G.selW = "worker", w.id
  if w.floor ~= V.floor then G.setFloor(w.floor) end
  sound("click")
end

function G.selectItem(it)
  G.cancel(true)
  G.panel, G.selItem = "item", it.uid
  sound("click")
end

function G.startBuild(id)
  idleMode()
  G.mode, G.placeId = "build", id
  G.rev = G.rev + 1
end

function G.startMove(it)
  idleMode()
  G.mode, G.moving, G.rot = "move", it, it.rot
  G.rev = G.rev + 1
end

function G.rotateItem()
  G.rot = (G.rot + 1) % 4
  sound("click")
end

function G.startPaint(fin)
  idleMode()
  G.mode, G.paintFin = "paint", fin
  G.rev = G.rev + 1
end

function G.startDraw(w)
  idleMode()
  G.mode, G.drawW, G.panel, G.selW = "draw", w.id, "worker", w.id
  G.rev = G.rev + 1
end

function G.setFloor(n)
  n = max(1, min(#sim.S.floors, n))
  if n == V.floor then return end
  V.floor = n
  if G.mode == "draw" then G.draw, G.chunks = {}, {} end
  if G.panel == "item" then G.cancel(true) end
  G.rev = G.rev + 1
end

function G.confirm(text, yes) G.modal = { kind = "ask", text = text, yes = yes } end

-- ====================================================================== маршрут
local function cellStop(c)
  if c.act == "skip" then return nil end
  for _, it in ipairs(sim.usersAt(V.floor, c.x, c.y)) do
    if D.items[it.id].acts then return it end
  end
end

local function addCells(list)
  local room = D.MAX_PATH - #G.draw
  if room <= 0 then U.toast("Маршрут слишком длинный", "#e29a92"); return end
  local n = min(#list, room)
  for i = 1, n do G.draw[#G.draw + 1] = list[i] end
  G.chunks[#G.chunks + 1] = n
  sound("click")
end

function G.undoDraw()
  local n = table.remove(G.chunks)
  if not n then return end
  for _ = 1, n do table.remove(G.draw) end
end

function G.finishDraw()
  local w = sim.workerById(G.drawW)
  if w and #G.draw > 0 then
    sim.setPath(w, V.floor, G.draw)
    local stops = 0
    for _, s in ipairs(sim.stops(w)) do if not s.skip then stops = stops + 1 end end
    if stops == 0 then U.toast("На маршруте нет рабочих мест: проведи его через кресла у столов.", "#cfae6b")
    else U.toast(w.name .. ": маршрут принят, остановок: " .. stops, "#9fd3a8") end
  end
  idleMode()
  G.changed()
end

-- провести маршрут до клетки (tx, ty); click — нажали, а не провели мышью
local function extend(tx, ty, click)
  local n = #G.draw
  local last = G.draw[n]
  if not sim.walkable(V.floor, tx, ty) then
    if click then U.toast("Здесь стоит мебель: веди по свободным клеткам или щёлкни по самому столу.", "#e29a92") end
    return
  end
  if n == 0 then addCells({ { x = tx, y = ty } }); return end
  if last.x == tx and last.y == ty then return end
  if n > 1 and G.draw[n - 1].x == tx and G.draw[n - 1].y == ty then   -- шаг назад
    table.remove(G.draw)
    G.chunks[#G.chunks] = G.chunks[#G.chunks] - 1
    if G.chunks[#G.chunks] <= 0 then table.remove(G.chunks) end
    return
  end
  local closing = click and n > 2 and G.draw[1].x == tx and G.draw[1].y == ty
  local route
  if abs(last.x - tx) + abs(last.y - ty) == 1 then route = { { x = tx, y = ty } }
  else route = sim.route(V.floor, last.x, last.y, tx, ty) end
  if not route then
    if click then U.toast("Туда не пройти", "#e29a92") end
    return
  end
  -- кресла, мимо которых просто проходим, не становятся остановками
  for i = 1, #route - 1 do
    if #sim.usersAt(V.floor, route[i].x, route[i].y) > 0 then route[i].act = "skip" end
  end
  if closing then
    table.remove(route)
    addCells(route)
    G.finishDraw()
  else
    addCells(route)
  end
end

local function drawClick(mouse)
  local tx, ty = V.tile(mouse)
  local it = V.pickItem(mouse)
  if it then
    local ux, uy = sim.useCell(it)
    if ux then tx, ty = ux, uy end
  end
  if tx then
    lastTile = tx .. ":" .. ty
    local t2x, t2y = V.tile(mouse)
    if t2x then lastTile = t2x .. ":" .. t2y end
    extend(tx, ty, true)
  end
end

-- ====================================================================== найм
local function greet(c)
  local hello = { cheerful = "Здравствуйте! Ох, как у вас уютно!", shy = "Здравствуйте… Я по поводу работы.",
    confident = "Добрый день. Считайте, вам повезло.", nervous = "З-здравствуйте. Я немного волнуюсь.",
    serious = "Добрый день. Готов" .. (c.sex == "f" and "а" or "") .. " к вопросам.", funny = "Привет! Это тут раздают зарплату?" }
  return hello[c.temper]
end

function G.openRoom(c)
  c = c or sim.S.candidates[1]
  if not c then U.toast("Новых резюме пока нет: они приходят в конце дня.", "#cfae6b"); return end
  if G.room == c and not G.hired then return end
  G.cancel(true)
  c.notes = c.notes or {}
  G.room, G.notes, G.hired, G.leaveT = c, c.notes, false, nil
  G.say = greet(c)
  G.offer = floor(c.ask / 5 + 0.5) * 5
  V.showRoom(c)
  sound("click")
end

function G.closeRoom()
  local w = G.hired and sim.workerById(G.room.id) or nil
  G.room, G.hired, G.leaveT = nil, false, nil
  V.showRoom(nil)
  G.rev = G.rev + 1
  if w then
    G.selectWorker(w)
    U.toast("Теперь нарисуй маршрут: кнопка справа.", "#cfae6b")
  end
end

local function nextCandidate()
  G.room, G.leaveT = nil, nil
  if sim.S.candidates[1] then G.openRoom(sim.S.candidates[1])
  else V.showRoom(nil); G.rev = G.rev + 1; U.toast("Это был последний кандидат.", "#cfae6b") end
end

function G.roomAsk(id)
  local c = G.room
  if not c or G.hired or G.leaveT or c.asked[id] then return end
  local n = 0
  for _ in pairs(c.asked) do n = n + 1 end
  if n >= G_.QUESTION_LIMIT then U.toast("Вопросы закончились — пора решать.", "#cfae6b"); return end
  local a, learned = G_.ask(c, id)
  G.say = a
  if learned then c.notes[#c.notes + 1] = learned end
  V.roomAct("talk", 2.8)
  sound("click")
  G.changed()
end

function G.roomOffer()
  local c = G.room
  if not c or G.hired or G.leaveT then return end
  if #sim.S.workers >= sim.capacity() then U.toast("Нет мест. Расширь офис или купи этаж.", "#e29a92"); return end
  local ok, text = G_.offer(c, G.offer)
  G.say = text
  if ok then
    local w, err = sim.hire(c, G.offer, V.floor)
    if not w then U.toast(err, "#e29a92"); return end
    G.hired = true
    V.roomAct("happy", 30)
  elseif ok == false then
    V.roomAct("talk", 2.4)
    sound("oops")
  else
    V.roomAct("sad", 30)
    sound("oops")
    sim.dismiss(c)
    G.leaveT = 2.2
  end
  G.changed()
end

function G.roomReject()
  local c = G.room
  if not c or G.hired or G.leaveT then return end
  sim.dismiss(c)
  nextCandidate()
  G.changed()
end

function G.newGame()
  sim.new()
  V.reset()
  G.modal, G.room, G.hired, G.leaveT = { kind = "welcome" }, nil, false, nil
  G.cancel(true)
  save()
end

-- ====================================================================== ввод
local function itemOrigin(mouse, id, rot)
  local _, _, fx, fy = V.tile(mouse)
  if not fx then return nil end
  local fp = sim.foot(id, rot)
  local W, H = sim.sizeOf(V.floor)
  local x, y = floor(fx - fp.W / 2 + 0.5), floor(fy - fp.H / 2 + 0.5)
  if fx < -1.5 or fy < -1.5 or fx > W + 1.5 or fy > H + 1.5 then return nil end
  return max(0, min(W - fp.W, x)), max(0, min(H - fp.H, y))
end

local function leftClick(mouse)
  if G.mode == "build" then
    local x, y = itemOrigin(mouse, G.placeId, G.rot)
    if not x then return end
    local it, err = sim.place(V.floor, G.placeId, x, y, G.rot)
    if not it then U.toast(err, "#e29a92"); sound("oops"); return end
    if sim.S.money < D.items[G.placeId].cost then G.cancel() end
    G.changed()
  elseif G.mode == "move" then
    local x, y = itemOrigin(mouse, G.moving.id, G.rot)
    if not x then return end
    local ok, err = sim.move(V.floor, G.moving, x, y, G.rot)
    if not ok then U.toast(err, "#e29a92"); sound("oops"); return end
    local it = G.moving
    idleMode()
    G.selectItem(it)
    G.changed()
  elseif G.mode == "draw" then
    drawClick(mouse)
  elseif G.mode == "idle" then
    local w = V.pickWorker(mouse, scale)
    if w then G.selectWorker(w); return end
    local it = V.pickItem(mouse)
    if it then G.selectItem(it); return end
    if G.panel == "worker" or G.panel == "item" then G.cancel(true) end
  end
end

local function rightClick()
  if G.mode == "draw" and #G.draw > 0 then G.undoDraw()
  elseif G.mode ~= "idle" then G.cancel()
  elseif G.panel then G.cancel(true) end
end

function _input(event)
  if event.type ~= "mouse_button" or not event.pressed then return end
  if U.over(event.position) then return end
  if event.button_index == 2 then rightClick()
  elseif event.button_index == 1 then
    pressed = true
    lastTile = nil
    leftClick(event.position)
  end
end

local function hotkeys(dt)
  if G.room ~= nil or G.modal then
    if Input.is_action_just_pressed("cancel") then
      if G.modal and G.modal.kind == "ask" then G.modal = nil
      elseif G.room ~= nil and not G.modal then G.closeRoom() end
    end
    return
  end
  if Input.is_action_just_pressed("pause") then
    if G.speed == 0 then G.speed = G.lastSpeed or 1 else G.lastSpeed, G.speed = G.speed, 0 end
  end
  for i = 1, 3 do if Input.is_action_just_pressed("speed" .. i) then G.speed = i end end
  if Input.is_action_just_pressed("cancel") then
    if G.mode ~= "idle" then G.cancel() else G.cancel(true) end
  end
  if Input.is_action_just_pressed("rotate") and (G.mode == "build" or G.mode == "move") then G.rotateItem() end
  if Input.is_action_just_pressed("turn_left") then V.rotate(-1) end
  if Input.is_action_just_pressed("turn_right") then V.rotate(1) end
  local s = 3.5 * dt / V.zoom
  if Input.is_action_pressed("pan_left") then V.pan(-s, 0) end
  if Input.is_action_pressed("pan_right") then V.pan(s, 0) end
  if Input.is_action_pressed("pan_up") then V.pan(0, -s) end
  if Input.is_action_pressed("pan_down") then V.pan(0, s) end
  local mouse = Input.get_mouse_position()
  local wheel = Input.get_mouse_wheel()
  if wheel ~= 0 and not U.over(mouse) then V.zoom = max(0.8, min(3, V.zoom * (wheel > 0 and 1.12 or 1 / 1.12))) end
  if Input.is_mouse_button_pressed(3) then
    local m = Input.get_mouse_motion()
    V.pan(-m.x * 0.006 / V.zoom, -m.y * 0.008 / V.zoom)
  end
end

-- ====================================================================== подсветка под мышью
local function footCells(it)
  local fp = sim.foot(it.id, it.rot)
  local r = {}
  for _, b in ipairs(fp.body) do r[#r + 1] = { it.x + b[1], it.y + b[2] } end
  return r
end

local function hover()
  local mouse = Input.get_mouse_position()
  local free = not U.over(mouse) and G.room == nil and not G.modal
  G.hoverName = nil
  local ghosted, cells, color = false, nil, nil
  if free and (G.mode == "build" or G.mode == "move") then
    local id = G.mode == "build" and G.placeId or G.moving.id
    local x, y = itemOrigin(mouse, id, G.rot)
    if x then
      local ok = sim.canPlace(V.floor, id, x, y, G.rot, G.moving)
      if G.mode == "build" and sim.S.money < D.items[id].cost then ok = false end
      V.setGhost(id, x, y, G.rot, ok)
      ghosted = true
    end
  end
  if not ghosted then V.setGhost(nil) end
  V.setGrid(G.mode ~= "idle" and G.room == nil)

  if free and G.mode == "paint" then
    local tx, ty = V.tile(mouse)
    if tx then cells, color = { { tx, ty } }, "#e6c36a" end
  elseif free and G.mode == "draw" then
    local tx, ty = V.tile(mouse)
    local it = V.pickItem(mouse)
    if it and sim.useCell(it) then tx, ty = sim.useCell(it) end
    if tx then cells, color = { { tx, ty } }, sim.walkable(V.floor, tx, ty) and "#7fb4e8" or "#e8786c" end
  elseif G.mode == "idle" and G.room == nil then
    local it = free and not V.pickWorker(mouse, scale) and V.pickItem(mouse)
    if it then
      cells, color = footCells(it), "#d8dce6"
      if G.selItem ~= it.uid then G.hoverName = D.items[it.id].name end
    end
    if G.selItem then
      for _, x in ipairs(sim.S.floors[V.floor].items) do
        if x.uid == G.selItem then cells, color = footCells(x), "#e6c36a" end
      end
    end
  end
  V.mark(cells, color)

  -- маршрут выбранного или рисуемого
  G.stopMarks = nil
  local path, stops, loop, fl
  if G.mode == "draw" then
    path, fl = G.draw, V.floor
    local a, b = path[1], path[#path]
    loop = #path > 2 and abs(a.x - b.x) + abs(a.y - b.y) == 1
    stops = {}
    for i, c in ipairs(path) do if cellStop(c) then stops[i] = true end end
  elseif G.selW and G.room == nil then
    local w = sim.workerById(G.selW)
    if w and #w.path > 0 then
      path, fl, loop, stops = w.path, w.floor, sim.isLoop(w.path), {}
      for _, s in ipairs(sim.stops(w)) do if not s.skip then stops[s.i] = true end end
    end
  end
  V.setPath(path, stops or {}, loop, fl)
  if path and fl == V.floor then
    local marks, n = {}, 0
    for i, c in ipairs(path) do
      if stops[i] then n = n + 1; marks[#marks + 1] = { x = c.x, y = c.y, text = tostring(n) } end
    end
    G.stopMarks = marks
  end
end

local function drag()
  if not Input.is_mouse_button_pressed(1) then pressed = false; return end
  if not pressed or G.room ~= nil or G.modal then return end
  local mouse = Input.get_mouse_position()
  if U.over(mouse) then return end
  if G.mode ~= "draw" and G.mode ~= "paint" then return end
  local tx, ty = V.tile(mouse)
  if not tx then return end
  local key = tx .. ":" .. ty
  if G.mode == "draw" then
    if key ~= lastTile then
      lastTile = key
      extend(tx, ty, false)
    end
  elseif key ~= lastTile or sim.finishAt(V.floor, tx, ty) ~= G.paintFin then
    lastTile = key
    local ok, err = sim.paint(V.floor, tx, ty, G.paintFin)
    if err then U.toast(err, "#e29a92"); pressed = false
    elseif ok then sound("click"); saveT = max(saveT, 8) end
  end
end

-- ====================================================================== жизнь
local function events()
  for _, e in ipairs(sim.events) do
    if e.kind == "toast" then U.toast(e.text, e.color)
    elseif e.kind == "sound" then sound(e.name)
    elseif e.kind == "ring" then sound("ring")
    elseif e.kind == "pop" then
      local w = sim.workerById(e.id)
      if w and w.floor == V.floor and G.room == nil then U.pop(e.id, e.text, e.color) end
    elseif e.kind == "report" then
      local r = e.report
      U.toast("День " .. r.day .. " окончен: " .. (r.profit >= 0 and "+" or "") .. sim.money(r.profit),
        r.profit >= 0 and "#9fd3a8" or "#e29a92")
      G.rev = G.rev + 1
      save()
    elseif e.kind == "level" then G.rev = G.rev + 1
    elseif e.kind == "over" then G.modal = { kind = "over" } end
  end
  sim.events = {}
end

function _ready()
  math.randomseed(os.time())
  local loaded = false
  if load_data then
    local text = load_data(SAVE)
    if text then loaded = sim.deserialize(text) end
  end
  if not loaded then
    sim.new()
    G.modal = { kind = "welcome" }
  elseif sim.S.over then G.modal = { kind = "over" } end
  V.init(get_node("World"), get_node("Room"), get_node("Cam"))
  U.init(get_node("UI"), G)
  for _, name in ipairs({ "pop", "coin", "level", "join", "place", "oops", "ring", "click", "fanfare" }) do
    local p = AudioStreamPlayer.new()
    p.stream = "res://sounds/" .. name .. ".wav"
    p.volume_db = (name == "pop" or name == "click" or name == "ring") and -16 or -9
    add_child(p)
    players[name] = p
  end
  music = AudioStreamPlayer.new()
  music.stream = "res://sounds/music.wav"
  music.loop = true
  music.volume_db = -15
  add_child(music)
  syncMusic()
  if not save_data then
    U.toast("Эта версия движка не умеет сохранять. Запусти игру через MilyOffice.exe.", "#e29a92")
  end
end

function _process(delta)
  clock = clock + delta
  local w, h = V.viewport()
  if w < 100 or h < 100 then
    V.update_camera(delta, 1600, 900, 1)
    return
  end
  scale = min(w / 1600, h / 900)
  U.resize(w, h, scale)

  hotkeys(delta)
  if #pending > 0 then
    local list = pending
    pending = {}
    for _, f in ipairs(list) do f() end
  end
  drag()

  -- пока открыт кабинет или окно, время в офисе стоит
  local speed = (G.modal or G.room ~= nil) and 0 or G.speed
  local left = min(delta, 0.1) * speed
  while left > 0 do
    local step = min(left, 0.05)
    sim.update(step)
    left = left - step
  end
  if G.selW and not sim.workerById(G.selW) then G.cancel(true) end
  if G.leaveT then
    G.leaveT = G.leaveT - delta
    if G.leaveT <= 0 then nextCandidate() end
  end
  events()

  V.shift = G.panel and 390 or 0
  V.update(delta * speed, sim.workerById(G.selW or -1))
  hover()
  V.update_camera(delta, w, h, scale)
  U.update(delta)

  saveT = saveT + delta
  if saveT > 10 then save() end
end

function _exit_tree() save() end
