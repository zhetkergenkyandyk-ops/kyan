-- Милый Офис: главный скрипт. Связывает правила (sim), офис (view) и интерфейс (ui).
local D = require("scripts/data")
local sim = require("scripts/sim")
local V = require("scripts/view")
local U = require("scripts/ui")

local G = { mode = "none", tab = "resume", page = {}, speed = 1, rev = 0, dirty = false }
local pending = {}
local players, lastPlayed = {}, {}
local music
local saveT, clock = 0, 0
local SAVE = "save.dat"

function G.queue(fn) pending[#pending + 1] = fn end

local function save()
  saveT = 0
  if save_data then save_data(SAVE, sim.serialize()) end
end

function G.sound(name)
  if not sim.S.sound then return end
  if lastPlayed[name] and clock - lastPlayed[name] < 0.09 then return end
  lastPlayed[name] = clock
  local p = players[name]
  if p then p:play() end
end

local function syncMusic()
  if sim.S.music and not music:is_playing() then music:play()
  elseif not sim.S.music and music:is_playing() then music:stop() end
end

-- что-то поменял игрок: перерисовать и сохранить
function G.changed()
  G.rev = G.rev + 1
  syncMusic()
  save()
end

function G.cancel()
  G.mode, G.placeKey, G.moving, G.choose = "none", nil, nil, nil
  G.rev = G.rev + 1
end

function G.select(w)
  G.cancel()
  G.selected = w
  G.selStation = nil
  if w then G.tab = "team"; V.floor = w.floor end
end

function G.startRoute(w)
  G.cancel()
  G.selected, G.mode = w, "route"
  V.floor = w.floor
  G.selStation = nil
end

function G.startPlace(key)
  G.cancel()
  G.mode, G.placeKey = "place", key
  G.selStation = nil
end

function G.startMove(st)
  G.cancel()
  G.mode, G.moving = "move", st
end

function G.confirm(text, yes) G.modal = { text = text, yes = yes } end

function G.restart()
  G.cancel()
  G.selected, G.selStation, G.modal, G.tab, G.page, G.clip = nil, nil, nil, "resume", {}, nil
  V.reset()
  G.rev = G.rev + 1
  save()
end

local function addStep(a)
  local c = G.choose or G.cell
  local w = G.selected
  if not w or not c then return end
  local ok, err = sim.addStep(w, c.x, c.y, a)
  G.choose = nil
  if not ok then U.toast(err, "#ffb0a0") else G.sound("click") end
  G.changed()
end
function G.pickAction(a) addStep(a) end

local function clickCell(x, y, mouse)
  local st = sim.stationAt(V.floor, x, y)
  if G.mode == "route" then
    local w = G.selected
    if w.floor ~= V.floor then return end
    local acts = sim.actionsAt(V.floor, x, y)
    if #acts == 0 then U.toast("Это украшение, тут работать нечего.", "#ffb0a0"); return end
    local name = st and D.stations[st.key].name or "пустой пол"
    G.cell = { x = x, y = y }
    if #acts == 1 then
      addStep(acts[1])
    else
      -- на кассе показываем только то, что фирма умеет делать
      local list = {}
      for _, a in ipairs(acts) do
        local g = D.actions[a].sell
        local need = D.actions[a].ins and D.actions[a].ins.video
        if (not g or g == "best" or g == "contract" or (sim.S.stats["made_" .. g] or 0) > 0 or sim.S.stock[g] > 0)
          and (not need or #sim.S.floors >= D.stations.camera.floor) then
          list[#list + 1] = a
        end
      end
      if #list == 1 then addStep(list[1])
      else G.choose = { x = x, y = y, actions = list, title = name } end
    end
  elseif G.mode == "place" then
    local ok, err = sim.buy(G.placeKey, V.floor, x, y)
    if ok then
      if sim.S.money < sim.stationCost(G.placeKey) then G.cancel() end
      G.changed()
    else U.toast(err, "#ffb0a0"); G.sound("oops") end
  elseif G.mode == "move" then
    local ok, err = sim.moveStation(V.floor, G.moving, x, y)
    if ok then G.cancel(); G.sound("place"); G.changed() else U.toast(err, "#ffb0a0") end
  end
end

local function rightClick()
  if G.choose then G.choose = nil; G.rev = G.rev + 1
  elseif G.mode == "route" and G.selected and #G.selected.route > 0 then sim.popStep(G.selected); G.changed()
  elseif G.mode ~= "none" then G.cancel()
  else G.selected, G.selStation = nil, nil; G.rev = G.rev + 1 end
end

function _input(event)
  if event.type ~= "mouse_button" or not event.pressed then return end
  if U.over(event.position) then return end
  if event.button_index == 2 then rightClick(); return end
  if event.button_index ~= 1 then return end
  if G.mode == "none" then
    local w = V.pickWorker(event.position, G.scale or 1)
    if w then G.select(w); G.sound("click"); return end
  end
  local x, y = V.pick(event.position)
  if G.mode == "none" then
    local st = x and sim.stationAt(V.floor, x, y)
    G.selStation = st or nil
    G.rev = G.rev + 1
    if st then G.sound("click") end
    return
  end
  if x then clickCell(x, y, event.position) end
end

local function hoverCell()
  local mouse = Input.get_mouse_position()
  if U.over(mouse) then V.setHover(nil); return end
  local x, y = V.pick(mouse)
  if not x then V.setHover(nil); return end
  local color = "#ffffff"
  if G.mode == "place" or G.mode == "move" then color = sim.canPlace(V.floor, x, y) and "#7dff9a" or "#ff7a7a"
  elseif G.mode == "route" then color = sim.stationAt(V.floor, x, y) and "#ff8fc0" or "#ffffff" end
  V.setHover(x, y, color)
end

local function hotkeys()
  if Input.is_action_just_pressed("pause") then
    if G.speed == 0 then G.speed = G.lastSpeed or 1 else G.lastSpeed, G.speed = G.speed, 0 end
  end
  for i = 1, 3 do if Input.is_action_just_pressed("speed" .. i) then G.speed = i end end
  if Input.is_action_just_pressed("cancel") then
    if G.modal then G.modal = nil; G.rev = G.rev + 1
    elseif G.mode ~= "none" or G.choose then G.cancel()
    else G.selected, G.selStation = nil, nil; G.rev = G.rev + 1 end
  end
end

function _ready()
  math.randomseed(os.time())
  local loaded = false
  if load_data then
    local text = load_data(SAVE)
    if text then loaded = sim.deserialize(text) end
  end
  if not loaded then
    sim.new(0)
    G.modal = { big = true }
  else
    G.tab = #sim.S.workers > 0 and "team" or "resume"
  end
  V.init(get_node("World"), get_node("Cam"))
  U.init(get_node("UI"), G)
  for _, name in ipairs({ "pop", "coin", "level", "join", "place", "oops", "ring", "click", "fanfare" }) do
    local p = AudioStreamPlayer.new()
    p.stream = "res://sounds/" .. name .. ".wav"
    p.volume_db = (name == "pop" or name == "click") and -12 or -7
    add_child(p)
    players[name] = p
  end
  music = AudioStreamPlayer.new()
  music.stream = "res://sounds/music.wav"
  music.loop = true
  music.volume_db = -13
  add_child(music)
  syncMusic()
  if not save_data then
    U.toast("Эта версия движка не умеет сохранять. Запусти игру через MilyOffice.exe.", "#ffb0a0")
  end
end

function _process(delta)
  clock = clock + delta
  local w, h = V.viewport()
  if w < 100 or h < 100 then return end
  local s = min(w / 1600, h / 900)
  G.scale = s
  V.fit(h, s)
  U.resize(w, h, s)

  hotkeys()
  if #pending > 0 then
    local list = pending
    pending = {}
    for _, f in ipairs(list) do f() end
    G.sound("click")
  end

  -- пока открыто окно или выбирается действие, время стоит
  local speed = (G.modal or G.choose) and 0 or G.speed
  local left = min(delta, 0.1) * speed
  while left > 0 do
    local step = min(left, 0.05)
    sim.update(step)
    left = left - step
  end

  if G.selected and not sim.workerById(G.selected.id) then G.selected = nil; G.cancel() end
  if G.mode == "route" and not G.selected then G.cancel() end

  for _, e in ipairs(sim.events) do
    if e.kind == "toast" then U.toast(e.text, e.color)
    elseif e.kind == "sound" then G.sound(e.name)
    elseif e.kind == "pop" then V.pop(e)
    elseif e.kind == "launch" then V.launch(e) end
  end
  sim.events = {}

  V.update(delta * max(speed, 0.0001), clock, G.selected)
  V.setRoute(G.selected)
  hoverCell()
  U.update(delta)

  saveT = saveT + delta
  if saveT > 4 then save() end
end

function _exit_tree() save() end
