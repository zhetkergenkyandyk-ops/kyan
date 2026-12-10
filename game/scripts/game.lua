-- «ИЛЛЮЗИЯ ТЕНИ» — главный скрипт. Меню, кампания, цикл миссии.
local G = require("res://scripts/core/G.lua")
local U = require("res://scripts/core/util.lua")
local UI = require("res://scripts/core/ui.lua")
local B = require("res://scripts/core/build.lua")
local NPC = require("res://scripts/core/npc.lua")
local Nav = require("res://scripts/core/nav.lua")
local P = require("res://scripts/core/player.lua")
local Story = require("res://scripts/story.lua")

G.game = self
G.player = P
local mode = "menu"
local mission_i = 1
local level = nil
local nav_pending = false
local listeners = {}
local env

-- ===================================================================== события
function G.emit(name, ...)
  if level and level.on_event then level.on_event(name, ...) end
  local st = G.stats
  if st then
    if name == "kill" then
      local npc, how = ...
      if npc.target then st.targets = st.targets + 1 else st.civil_kills = st.civil_kills + 1 end
      if how == "accident" or how == "poison" then st.accidents = st.accidents + 1 end
    elseif name == "knockout" then st.knockouts = st.knockouts + 1
    elseif name == "body_found" then st.bodies_found = st.bodies_found + 1
    elseif name == "combat" then st.combat = st.combat + 1
    elseif name == "witness" then st.witnesses = st.witnesses + 1
    elseif name == "player_dead" then
      G.after(1.5, function() G.fail("«Валет» погиб. Шоу окончено.") end)
    end
  end
end

function G.noise(pos, radius, kind)
  for _, n in ipairs(G.npcs) do n:hear(pos, radius, kind) end
end

function G.raise_alert(pos, why)
  G.alert_t = 60
  for _, n in ipairs(G.npcs) do
    if n.guard and not n.down and n.state ~= "combat" then
      local d = n:pos():distance_to(pos)
      if d < 35 then
        if why == "combat" and d < 30 then
          n.last_seen = pos
          n.state = "search"
          n.search_t = 30
          if n.gun then n.gun.visible = true end
        elseif n.state == "routine" then
          n:investigate(pos, true)
          n.search_t = 20
        end
      end
    end
  end
end

local timers = {}
function G.after(t, fn) timers[#timers + 1] = { t = t, fn = fn } end

function G.points_add(name, pos) G.points[name] = pos end

-- ===================================================================== меню
local function menu_bg(title, sub)
  UI.clear_menu()
  UI.rect(UI.menu, Vector2(0, 0), Vector2(4000, 3000), Color(0.015, 0.015, 0.02, 0.86), 0)
  UI.rect(UI.menu, Vector2(110, 120), Vector2(6, 150), Color(0.86, 0.12, 0.16, 1), 0)
  UI.label(UI.menu, title, 78, Vector2(140, 110), Vector2(1400, 100), Color(1, 1, 1, 1))
  UI.label(UI.menu, sub or "", 24, Vector2(144, 210), Vector2(1400, 40), Color(1, 1, 1, 0.6))
end

function G.main_menu()
  mode = "menu"
  Input.mouse_mode = Input.MOUSE_MODE_VISIBLE
  UI.hide_hud(true)
  menu_bg("ИЛЛЮЗИЯ ТЕНИ", "Стелс-экшен об иллюзионистах-аферистах и тайном Синоде")
  local y = 320
  UI.button(UI.menu, "Новая кампания", Vector2(144, y), nil, function() G.briefing(1) end)
  UI.button(UI.menu, "Выбор миссии", Vector2(144, y + 66), nil, function() G.mission_select() end)
  UI.button(UI.menu, "Управление", Vector2(144, y + 132), nil, function() G.controls() end)
  UI.button(UI.menu, "Выход", Vector2(144, y + 198), nil, function() get_tree():quit() end)
  UI.label(UI.menu, Story.tagline, 20, Vector2(144, y + 300), Vector2(1100, 200), Color(1, 1, 1, 0.55))
  UI.label(UI.menu, "Quanta Engine  •  модели и текстуры: Poly Haven (CC0), персонажи: MakeHuman (CC0)", 15,
    Vector2(144, -60), Vector2(1200, 30), Color(1, 1, 1, 0.35), 0, 6)
end

function G.controls()
  menu_bg("УПРАВЛЕНИЕ", "")
  UI.label(UI.menu, Story.controls, 21, Vector2(144, 290), Vector2(1500, 700), Color(1, 1, 1, 0.85))
  UI.button(UI.menu, "Назад", Vector2(144, -110), nil, function() G.main_menu() end, 6)
end

function G.mission_select()
  menu_bg("ВЫБОР МИССИИ", "Все операции кампании")
  for i, m in ipairs(Story.missions) do
    local best = G.progress.best[i]
    UI.button(UI.menu, string.format("%d. %s — %s%s", i, m.title, m.place, best and ("   [" .. best .. "]") or ""),
      Vector2(144, 280 + (i - 1) * 62), Vector2(900, 52), function() G.briefing(i) end)
  end
  UI.button(UI.menu, "Назад", Vector2(144, -110), nil, function() G.main_menu() end, 6)
end

function G.briefing(i)
  mission_i = i
  local m = Story.missions[i]
  menu_bg(m.title, m.place .. "   •   " .. m.time)
  local V = require("res://scripts/core/voice.lua")
  V.stop("all")
  V.play("vera", m.briefing, 1, "menu")
  UI.label(UI.menu, m.briefing, 21, Vector2(144, 280), Vector2(1450, 520), Color(1, 1, 1, 0.88))
  UI.button(UI.menu, "Начать операцию", Vector2(144, -180), nil, function() G.start(i) end, 6)
  UI.button(UI.menu, "Назад", Vector2(144, -110), nil, function() G.mission_select() end, 6)
end

-- ===================================================================== миссия
local function reset_world()
  if G.world then G.world:queue_free() end
  G.world = Node3D.new()
  G.world.name = "Мир"
  self:add_child(G.world)
  G.npcs, G.props, G.zones, G.points = {}, {}, {}, {}
  G.npc_by_id = {}
  G.nav = Nav.new()
  G.alert_t = 0
  timers = {}
  P.body = nil
  P.dead = false
  P.compromised = {}
end

function G.start(i)
  require("res://scripts/core/voice.lua").stop("all")
  mission_i = i
  local m = Story.missions[i]
  UI.clear_menu()
  reset_world()
  G.stats = { targets = 0, civil_kills = 0, knockouts = 0, bodies_found = 0, combat = 0, witnesses = 0,
    accidents = 0, time = 0, spotted = 0 }
  level = require(m.level)
  G.level = level
  B.begin(G.world)
  env = get_node("Окружение")
  local sun = get_node("Солнце")
  level.build({ world = G.world, env = env, sun = sun, B = B, NPC = NPC, P = P, UI = UI, G = G })
  for _, n in ipairs(G.npcs) do G.npc_by_id[n.id] = n end
  UI.build_map(B.solids, level.map_scale or 3)
  UI.hide_hud(false)
  UI.set_objectives(m.title, level.objectives)
  UI.banner(m.title, m.place, 4)
  nav_pending = true
  mode = "play"
  G.paused = false
  Input.mouse_mode = Input.MOUSE_MODE_CAPTURED
  if level.intro then level.intro() end
end

function G.objective_done(id)
  for _, o in ipairs(level.objectives) do
    if o.id == id and not o.done then
      o.done = true
      o.hidden = false
      UI.notify("Задача выполнена: " .. o.text)
    end
  end
  UI.set_objectives(Story.missions[mission_i].title, level.objectives)
end

function G.objective_show(id)
  for _, o in ipairs(level.objectives) do
    if o.id == id and o.hidden then
      o.hidden = false
      UI.notify("Новая задача: " .. o.text)
    end
  end
  UI.set_objectives(Story.missions[mission_i].title, level.objectives)
end

function G.objectives_complete()
  for _, o in ipairs(level.objectives) do
    if o.required and not o.done then return false end
  end
  return true
end

local function rating(st)
  if st.civil_kills == 0 and st.bodies_found == 0 and st.combat == 0 and st.witnesses == 0 and st.spotted == 0 then
    return "ТЕНЬ", "Бесшумный убийца: вас никто не видел."
  elseif st.civil_kills == 0 and st.combat == 0 then
    return "ПРИЗРАК", "Чисто, но остались следы."
  elseif st.civil_kills <= 2 then
    return "ПРОФЕССИОНАЛ", "Работа сделана. Шумно."
  end
  return "МЯСНИК", "«Колода» не любит крови: настоящий фокус — без жертв."
end

function G.finish()
  if mode ~= "play" then return end
  mode = "results"
  local st = G.stats
  local r, rdesc = rating(st)
  G.progress.best[mission_i] = r
  UI.hide_hud(true)
  Input.mouse_mode = Input.MOUSE_MODE_VISIBLE
  local m = Story.missions[mission_i]
  menu_bg("МИССИЯ ВЫПОЛНЕНА", m.title .. "  —  " .. m.place)
  UI.label(UI.menu, "Рейтинг:  " .. r, 44, Vector2(144, 280), Vector2(1200, 60), Color(1, 0.85, 0.4, 1))
  UI.label(UI.menu, rdesc, 22, Vector2(144, 340), Vector2(1200, 40), Color(1, 1, 1, 0.7))
  local lines = {
    "Время:  " .. U.fmt_time(st.time),
    "Цели устранены:  " .. st.targets,
    "Посторонние жертвы:  " .. st.civil_kills,
    "Нейтрализовано без убийства:  " .. st.knockouts,
    "Найдено тел:  " .. st.bodies_found,
    "Свидетели:  " .. st.witnesses,
    "Перестрелки:  " .. st.combat,
    "Несчастные случаи:  " .. st.accidents,
  }
  UI.label(UI.menu, table.concat(lines, "\n"), 22, Vector2(144, 400), Vector2(800, 400), Color(1, 1, 1, 0.85))
  require("res://scripts/core/voice.lua").play("vera", m.outro or "", 1, "menu")
  UI.label(UI.menu, m.outro or "", 21, Vector2(760, 400), Vector2(900, 420), Color(1, 1, 1, 0.8))
  if mission_i < #Story.missions then
    UI.button(UI.menu, "Следующая миссия", Vector2(144, -180), nil, function() G.briefing(mission_i + 1) end, 6)
  else
    UI.button(UI.menu, "Финал", Vector2(144, -180), nil, function() G.ending() end, 6)
  end
  UI.button(UI.menu, "В меню", Vector2(144, -110), nil, function() G.main_menu() end, 6)
end

function G.fail(why)
  if mode ~= "play" then return end
  mode = "results"
  UI.hide_hud(true)
  Input.mouse_mode = Input.MOUSE_MODE_VISIBLE
  menu_bg("МИССИЯ ПРОВАЛЕНА", why or "")
  UI.button(UI.menu, "Повторить", Vector2(144, 320), nil, function() G.start(mission_i) end)
  UI.button(UI.menu, "В меню", Vector2(144, 386), nil, function() G.main_menu() end)
end

function G.ending()
  menu_bg("ЭПИЛОГ", "")
  require("res://scripts/core/voice.lua").play("valet", Story.ending, 1, "menu")
  UI.label(UI.menu, Story.ending, 22, Vector2(144, 280), Vector2(1450, 600), Color(1, 1, 1, 0.88))
  UI.button(UI.menu, "В меню", Vector2(144, -110), nil, function() G.main_menu() end, 6)
end

function G.pause(on)
  G.paused = on
  if on then
    Input.mouse_mode = Input.MOUSE_MODE_VISIBLE
    menu_bg("ПАУЗА", Story.missions[mission_i].title)
    UI.label(UI.menu, Story.missions[mission_i].hint or "", 20, Vector2(144, 520), Vector2(1400, 300), Color(1, 1, 1, 0.75))
    UI.button(UI.menu, "Продолжить", Vector2(144, 290), nil, function() G.pause(false) end)
    UI.button(UI.menu, "Начать заново", Vector2(144, 356), nil, function() G.start(mission_i) end)
    UI.button(UI.menu, "В главное меню", Vector2(144, 422), nil, function() G.main_menu() end)
  else
    UI.clear_menu()
    Input.mouse_mode = Input.MOUSE_MODE_CAPTURED
  end
end

-- ===================================================================== HUD
local function update_status(dt)
  local maxm, combat, search, trespass = 0, false, false, false
  for _, n in ipairs(G.npcs) do
    if not n.down then
      if n.state == "combat" then combat = true end
      if n.state == "search" or (n.state == "investigate" and n.search_t) then search = true end
      if n.meter > maxm then maxm = n.meter end
    end
  end
  local allowed = NPC.player_allowed(nil, P)
  local comp = P.compromised[P.disguise_role]
  local text, col = "Скрыт", Color(0.9, 0.9, 0.9, 1)
  if combat then text, col = "ОБНАРУЖЕН — БОЙ", Color(1, 0.15, 0.15, 1)
  elseif search then text, col = "ПОИСК", Color(1, 0.55, 0.1, 1)
  elseif maxm > 0.05 then text, col = "ПОДОЗРЕНИЕ", Color(1, 0.85, 0.2, 1)
  elseif not allowed then text, col = "ЗАПРЕТНАЯ ЗОНА", Color(1, 0.6, 0.2, 1)
  end
  if comp then text = text .. "  •  облик раскрыт" end
  if combat and G.stats then G.stats.spotted = G.stats.spotted + dt end
  UI.set_status(P.disguise_name, text, col, combat and 1 or maxm)
end

local function update_markers()
  UI.begin_markers()
  local cam = P.cam
  if not cam then UI.end_markers() return end
  for _, n in ipairs(G.npcs) do
    if not n.hidden then
      local hp = n:pos() + Vector3(0, n.height + 0.25, 0)
      if not cam:is_position_behind(hp) then
        local d = cam.global_position:distance_to(hp)
        local s = cam:unproject_position(hp)
        if not n.down and (n.meter > 0.05 or n.state == "combat" or n.state == "search") and d < 40 then
          local col = n.state == "combat" and Color(1, 0.1, 0.1, 1) or Color(1, 0.9 - n.meter * 0.6, 0.2, 1)
          UI.marker(s, (n.state == "combat" or n.meter > 0.8) and "!" or "?", col, 30)
        elseif P.instinct and n.target and not n.down then
          UI.marker(s, "ЦЕЛЬ  " .. n.name, Color(1, 0.2, 0.2, 1), 20)
        elseif P.instinct and d < 30 and not n.down then
          local tag = n.guard and "охрана" or (n.enforcer and "узнаёт" or "")
          if n.enforcer and n.enforcer[P.disguise_role] then tag = "ВИДИТ СКВОЗЬ ОБЛИК" end
          if tag ~= "" then UI.marker(s, tag, Color(1, 1, 1, 0.75), 16) end
        elseif P.instinct and n.down and d < 30 then
          UI.marker(s, "тело", Color(0.7, 0.7, 0.7, 1), 16)
        end
      end
    end
  end
  if P.instinct then
    for _, it in ipairs(G.props) do
      if it.instinct and it.enabled ~= false and (not it.cond or it.cond()) then
        local hp = it.pos + Vector3(0, 0.3, 0)
        local d = cam.global_position:distance_to(hp)
        if d < 35 and not cam:is_position_behind(hp) then
          UI.marker(cam:unproject_position(hp), it.instinct, Color(1, 0.85, 0.35, 1), 16)
        end
      end
    end
  end
  UI.end_markers()
end

-- ===================================================================== цикл
function _ready()
  math.randomseed(os.time())
  UI.init(get_node("Интерфейс"))
  local ok, ap = pcall(require, "res://autopilot.lua")
  if ok and ap then G.autopilot = ap end
  G.main_menu()
  if G.autopilot and G.autopilot.start then G.autopilot.start(G) end
end

function _input(ev)
  if mode == "play" then
    if ev.type == "key" and ev.pressed and ev.keycode == "Escape" and not (P.busy and P.busy.input) then
      G.pause(not G.paused)
      return
    end
    if not G.paused then P.input(ev) end
  end
end

local map_t = 0
function _physics_process(dt)
  UI.update(dt)
  if G.autopilot and G.autopilot.step then G.autopilot.step(G, dt) end
  if mode ~= "play" or G.paused then return end
  if nav_pending then
    nav_pending = false
    local n = G.nav:build(level.nav_dist or 7)
    print("навигация: точек " .. #G.nav.pts .. ", рёбер " .. n)
    if level.ready then level.ready() end
  end
  G.time = G.time + dt
  G.stats.time = G.stats.time + dt
  for i = #timers, 1, -1 do
    local t = timers[i]
    t.t = t.t - dt
    if t.t <= 0 then table.remove(timers, i); t.fn() end
  end
  P.update(dt)
  local cp = P.cam and P.cam.global_position
  -- «толпа»: рядом много гостей — сложнее заметить
  local crowd = 0
  for _, n in ipairs(G.npcs) do
    n:update(dt, cp)
    if not n.down and not n.guard and n:pos():distance_to(P.pos()) < 3 then crowd = crowd + 1 end
  end
  P.crowd = crowd >= 3 and crowd or 0
  if G.alert_t then G.alert_t = math.max(0, G.alert_t - dt) end
  if level.update then level.update(dt) end
  update_status(dt)
  update_markers()
  map_t = map_t - dt
  if map_t <= 0 then
    map_t = 0.1
    local dots = { { pos = P.pos(), color = Color(1, 1, 1, 1), size = 8 } }
    for _, n in ipairs(G.npcs) do
      if not n.hidden then
        local c = n.down and Color(0.4, 0.4, 0.4, 1) or (n.target and Color(1, 0.1, 0.1, 1) or
          (n.guard and Color(0.3, 0.6, 1, 1) or Color(0.8, 0.8, 0.6, 0.8)))
        if n.state == "combat" then c = Color(1, 0.3, 0, 1) end
        dots[#dots + 1] = { pos = n:pos(), color = c, size = n.target and 8 or 5 }
      end
    end
    UI.update_map(P.pos(), P.yaw, dots)
  end
end
