-- «Ловкость рук» — миссия 1: «Маскарад над городом».
-- Главный скрипт уровня: связывает игрока, людей, охрану, камеры, трюки, задания и интерфейс.
local U = require("scripts/lib/util")
local N = require("scripts/lib/nav")
local UI = require("scripts/lib/ui")
local P = require("scripts/lib/player")
local A = require("scripts/lib/agents")
local S = require("scripts/lib/security")
local F = require("scripts/lib/fx")
local Persist = require("scripts/lib/persist")
local SFX = require("scripts/lib/sfx")
local D = require("scripts/level_data")

local G = {}
local pl
local inter = {}          -- точки взаимодействия
local cur_inter = nil     -- выбранная
local hold_t = 0
local markers = {}        -- метки «чутья» у точек
local show_nodes = {}
local tick_w = 0
local tree
local instinct_on = false
local sliding = {}     -- двери, которые отъезжают
local show_card, show_t2 = nil, 0

local ITEM_NAMES = {
  fake_chip = "Фальшивый чип «ОКО» (точная копия)", oko_chip = "Настоящий чип «ОКО»", keycard = "Ключ-карта лаборатории",
  locker_key = "Ключ от шкафчика персонала", maint_key = "Ключ техобслуживания", vip_band = "VIP-браслет", lockpick = "Отмычки",
}
local ZONE_NAMES = {public = "общая", vip = "VIP", staff = "служебная", security = "охрана", lab = "лаборатория", vault = "хранилище"}
local ACCESS = {
  public = {guest = true, waiter = true, security = true},
  vip = {waiter = true, security = true},
  staff = {waiter = true, security = true},
  security = {security = true},
  lab = {security = true},
  vault = {},
}

-- ============================================================ правила
function G.player_hidden() return F.in_smoke(pl.x, pl.z) end

function G.allowed_here()
  local r = U.room_at(D, pl.x, pl.z)
  if not r then return true, "снаружи" end
  local z = r.zone
  if z == "vip" and G.items.vip_band then return true, ZONE_NAMES[z] end
  if pl.y > 0.6 and r.id == "hall" and pl.x > D.stage.x0 - 0.5 and pl.x < D.stage.x1 + 0.5 and pl.z < D.stage.z1 + 0.3 then
    return G.show_active, "сцена"
  end
  return ACCESS[z][pl.disguise] == true, ZONE_NAMES[z]
end

function G.trespassing()
  local ok, zn = G.allowed_here()
  if not ok then return true, "посторонний в зоне «" .. zn .. "»" end
  return false, ""
end

-- скорость роста подозрения у охранника, который видит игрока на расстоянии d
function G.suspicion_rate(a, d)
  if G.alert == 2 and G.wanted == pl.disguise then return 0, true, "вас узнали по приметам" end
  local k = (G.alert == 1) and 1.5 or 1.0
  local crowd = G.in_crowd and 0.4 or 1.0
  if pl.state == "hold" and cur_inter and cur_inter.sev then
    local sv = cur_inter.sev(cur_inter)
    if sv >= 1 and d < 14 then return 0, true, "подозрительные действия" end
    if sv > 0 then return sv * 1.2 * k * crowd, false, "что он там делает?" end
  end
  local bad, why = G.trespassing()
  if bad then
    local r = U.lerp(1.8, 0.4, U.clamp(d / 20, 0, 1)) * k
    if pl.sneaking then r = r * 0.75 end
    return r, false, why
  end
  if pl.sprinting and d < 10 then return 0.45 * k * crowd, false, "бегущий человек" end
  if pl.disguise == "security" and d < 3.2 and not pl.sneaking and a.state ~= "watch" then return 0.16 * k, false, "незнакомое лицо в форме" end
  if pl.y > 1.2 then return 0.35 * k, false, "человек лезет куда не надо" end
  return 0, false, nil
end

function G.set_alert(lv)
  if lv > G.alert then
    G.alert = lv
    G.alert_t = lv == 2 and 30 or 60
    if lv == 1 then UI.banner("ОХРАНА НАСТОРОЖЕ", Color(1, 0.8, 0.3), 2.5) SFX.play("spotted", 0.7) end
  elseif lv == G.alert then G.alert_t = math.max(G.alert_t, lv == 2 and 30 or 60) end
end

function G.raise_alarm(x, z, why, by, system)
  if G.alert < 2 then
    G.stats.alarms = G.stats.alarms + 1
    UI.banner("ТРЕВОГА: " .. (why or ""), Color(1, 0.3, 0.25), 3)
    SFX.play("alarm", 0.6)
  end
  G.set_alert(2)
  G.wanted = pl.disguise
  A.respond(x, z, system and 45 or 32, by)
  A.flee_from(pl.x, pl.z, 6)
end

function G.noise(x, z, r, s) A.noise(x, z, r, s) end
function G.grab(a)
  if pl.state == "hold" then pl.state = "free" hold_t = 0 end
  if pl.state ~= "grabbed" then SFX.play("grab", 0.9) end
  P.grab(G, pl, a)
end
function G.on_escape_grab(a)
  A.stagger(a, 2.2)
  UI.msg("Вывернулся! Бегите — второй раз будет труднее.", Color(0.7, 1, 0.7))
  G.stats.escapes = G.stats.escapes + 1
end

-- свидетели действия игрока: sev ≥ 1 — сразу тревога, иначе прибавка к подозрению
function G.witness(sev, what)
  local seen = false
  if G.player_hidden() then return false end
  for _, a in ipairs(A.guards()) do
    if not a.asleep and a.stun <= 0 and a.state ~= "chase" and a.state ~= "stagger" then
      local d = U.dist(a.x, a.z, pl.x, pl.z)
      if d < 18 and A.can_see(a, pl.x, pl.y + 1.2, pl.z, 18, math.rad(115)) then
        seen = true
        if sev >= 1 and d < 14 then A.start_chase(a, pl.x, pl.z, true) G.raise_alarm(pl.x, pl.z, what, a)
        else
          local add = math.min(sev, 0.9) * U.clamp(1.25 - d / 14, 0.15, 1) * (G.in_crowd and 0.5 or 1)
          a.sus = math.min(1, a.sus + add) a.why = what
          if a.sus >= 1 then A.start_chase(a, pl.x, pl.z, true) G.raise_alarm(pl.x, pl.z, what, a)
          elseif a.sus > 0.35 and a.state ~= "investigate" then a.state = "investigate" a.inv_x, a.inv_z = pl.x, pl.z a.inv_t = 0 A.go(a, pl.x, pl.z, 1.9) end
        end
      end
    end
  end
  if sev >= 1 then
    -- гражданские рядом пугаются и зовут охрану
    local n = 0
    for _, a in ipairs(A.all()) do
      if a.kind ~= "guard" and not a.asleep and U.dist2(a.x, a.z, pl.x, pl.z) < 49 then n = n + 1 end
    end
    if n > 0 then
      A.flee_from(pl.x, pl.z, 7)
      A.noise(pl.x, pl.z, 28, 0.7)
      UI.msg("Свидетели подняли шум!", Color(1, 0.6, 0.3))
    end
  end
  return seen
end

function G.on_card_hit_guard(kind, g)
  if kind == "sleep" then
    A.sleep(g, 150)
    G.stats.knockouts = G.stats.knockouts + 1
    UI.msg("Снотворная карта: охранник уснул на пару минут", Color(0.6, 0.85, 1))
    for _, o in ipairs(A.guards()) do
      if o ~= g and not o.asleep and o.state ~= "chase" and A.can_see(o, g.x, 1.0, g.z, 16, math.rad(115)) then
        o.state = "investigate" o.inv_x, o.inv_z = g.x, g.z o.inv_t = 0 A.go(o, g.x + 0.8, g.z, 2.6) o.sus = 0.8 o.wake_target = g
        g.found = true G.set_alert(1)
      end
    end
    for _, a in ipairs(A.all()) do
      if a.kind ~= "guard" and U.dist2(a.x, a.z, g.x, g.z) < 36 then A.flee_from(g.x, g.z, 6) A.noise(g.x, g.z, 22, 0.6) break end
    end
  else
    g.sus = math.min(1, g.sus + 0.45) g.why = "в него чем-то бросили"
    g.state = "investigate" g.inv_x, g.inv_z = pl.x, pl.z g.inv_t = 0 A.go(g, pl.x, pl.z, 2.0)
    UI.msg("Карта угодила в охранника — он оборачивается!", Color(1, 0.8, 0.4))
  end
end

function G.fail(text)
  if G.ended then return end
  G.ended = true pl.state = "done"
  G.stats.time = G.time
  SFX.play("fail", 0.9)
  Input.set_mouse_mode(Input.MOUSE_MODE_VISIBLE)
  UI.set_hud_visible(false)
  UI.overlay("ПРОВАЛ", text .. "\n\nВремя: " .. U.fmt_time(G.time) .. "\n\nСовет: охрана быстрее теряет вас в толпе и в дыму (F). Чутьё (Tab) покажет охрану и цели сквозь стены.",
    {{"Попробовать снова", function() tree:reload_current_scene() end}, {"Главное меню", function() tree:change_scene_to_file("res://scenes/menu.tscn") end}},
    {title_color = Color(1, 0.35, 0.3), h = 520})
end

-- ============================================================ двери
local function open_door(id)
  local path = D.door_nodes[id]
  if not path then return end
  local n = get_node_or_null(path)
  if not n then return end
  local f = n:get_node_or_null("Форма") if f then f.disabled = true end
  local p = n.position
  sliding[#sliding + 1] = {n = n, x = p.x, y0 = p.y, z = p.z, t = 0}
  SFX.play("door", 0.8)
  N.set_locked(id, false)
end
local function update_doors(dt)
  for i = #sliding, 1, -1 do
    local d = sliding[i]
    d.t = math.min(1, d.t + dt / 1.3)
    local k = d.t * d.t * (3 - 2 * d.t)
    d.n.position = Vector3(d.x, d.y0 + 2.75 * k, d.z)
    if d.t >= 1 then table.remove(sliding, i) end
  end
end

-- ============================================================ взаимодействия
local function add_inter(t) inter[#inter + 1] = t return t end

local function has(item) return G.items[item] == true end
local function give(item, from)
  G.items[item] = true
  UI.msg("Получено: " .. ITEM_NAMES[item] .. (from and (" — " .. from) or ""), Color(1, 0.85, 0.45))
end

local function update_objectives()
  local t = {}
  if not G.swapped then
    t[#t + 1] = (G.vault_open and "✓ " or "• ") .. "Проникнуть в хранилище лаборатории"
    if not G.vault_open then t[#t + 1] = has("keycard") and "    ключ-карта у вас" or "    нужна ключ-карта (у начальника охраны Вейла)" end
    t[#t + 1] = "• Подменить чип «ОКО» фальшивкой"
    if S.lasers_on then t[#t + 1] = "    лазеры: щиток в серверной или проскочить в паузе" end
  else
    t[#t + 1] = "✓ Чип «ОКО» подменён"
    t[#t + 1] = "• Уйти: главный лифт (лобби), служебный лифт"
    t[#t + 1] = "    (хозблок) или люлька мойщиков окон (терраса)"
  end
  if S.cams_on then t[#t + 1] = "• Доп.: отключить камеры (пост охраны)" end
  local s = table.concat(t, "\n")
  UI.objectives(s, "ЦЕЛИ  ·  " .. (G.swapped and "ОТХОД" or "ПОДМЕНА"))
end

local function behind(a, maxd)
  local dx, dz = pl.x - a.x, pl.z - a.z
  local d = math.sqrt(dx * dx + dz * dz)
  if d > maxd or d < 0.2 then return false end
  local fx, fz = U.fwd(a.yaw)
  return (dx * fx + dz * fz) / d < 0.25
end

local function complete(exit_id, exit_name)
  if G.ended then return end
  G.ended = true pl.state = "done"
  G.stats.time = G.time
  Input.set_mouse_mode(Input.MOUSE_MODE_VISIBLE)
  UI.set_hud_visible(false)
  SFX.play("success", 0.9)
  local st = G.stats
  local rec = G.recorded and not st.erased
  local rank, rcol
  if st.spotted == 0 and st.alarms == 0 and st.knockouts == 0 and not rec then rank = "ИЛЛЮЗИОНИСТ" rcol = Color(1, 0.82, 0.35)
  elseif st.alarms == 0 and st.knockouts <= 1 then rank = "МАСТЕР ТРЮКА" rcol = Color(0.8, 0.9, 1)
  elseif st.alarms <= 2 then rank = "ФОКУСНИК" rcol = Color(0.7, 0.9, 0.7)
  else rank = "УЛИЧНЫЙ ЛОВКАЧ" rcol = Color(0.9, 0.7, 0.6) end
  local score = 10000 - st.spotted * 600 - st.alarms * 1500 - st.knockouts * 500 - (rec and 1500 or 0) + st.pickpockets * 250 + (st.show and 500 or 0)
    + math.max(0, 1800 - math.floor(G.time)) * 2
  score = math.max(0, score)
  local best = Persist.record("mission1", score, rank, G.time)
  local body = string.format(
    "Ян «Туз» Корвин растворился в ночном городе: %s.\nВ хранилище «Гелиоса» лежит идеальная подделка — и никто не заметит подмены.\n\n" ..
    "Время: %s\nЗамечен охраной: %d раз   ·   Тревог: %d   ·   Усыплено: %d\nКарманных краж: %d   ·   Смен образа: %d   ·   Вырвался из захвата: %d\n" ..
    "Видеозаписи: %s   ·   Шоу на сцене: %s\n\nРЕЙТИНГ: %s   ·   ОЧКИ: %d%s",
    exit_name, U.fmt_time(G.time), st.spotted, st.alarms, st.knockouts, st.pickpockets, st.disguises, st.escapes,
    rec and "вас записали" or (st.erased and "стёрты" or "чисто"), st.show and "да" or "нет", rank, score,
    best and ("\nЛучший результат за сеанс: " .. best.score .. " (" .. best.rank .. ")") or "")
  UI.overlay("МИССИЯ ВЫПОЛНЕНА", body,
    {{"Сыграть снова", function() tree:reload_current_scene() end}, {"Главное меню", function() tree:change_scene_to_file("res://scenes/menu.tscn") end}},
    {h = 600, w = 1060})
end

local function start_show()
  G.show_active = true G.show_t = 75 G.stats.show = true
  UI.banner("ГОЛОГРАФИЧЕСКОЕ ШОУ «ТУЗ»", Color(0.6, 0.85, 1), 4)
  UI.msg("Все взгляды прикованы к сцене — у вас ~75 секунд", Color(0.6, 0.85, 1))
  local fx = get_node("Эффекты")
  local holo = Node3D.new("Голограмма") holo.position = Vector3(-8, 4.6, -20) fx:add_child(holo)
  local card = Sprite3D.new("ТузГолограмма") card.texture = "res://textures/card_ace.png" card.pixel_size = 3.2 card.billboard = 2
  card.modulate = Color(0.6, 0.9, 1.0, 0.9) holo:add_child(card)
  local ring = MeshInstance3D.new("Кольцо") ring.mesh = 7 ring.inner_radius = 2.6 ring.outer_radius = 2.75
  ring.albedo_color = Color(0.3, 0.8, 1) ring.emission = Color(0.3, 0.8, 1) ring.emission_energy = 14 holo:add_child(ring)
  local rot = Rotator3D.new("Вращение") rot.speed = Vector3(40, 70, 0) ring:add_child(rot)
  local l = OmniLight3D.new("СветШоу") l.light_color = Color(0.4, 0.8, 1) l.light_energy = 160 l.omni_range = 26 holo:add_child(l)
  local p = GPUParticles3D.new("Искры") p.amount = 2500 p.lifetime = 2.5 p.emission_shape = 3 p.emission_radius = 2.7
  p.color_start = Color(0.5, 0.9, 1) p.color_end = Color(0.8, 0.4, 1, 0) p.emission_energy = 4 p.initial_velocity_min = 0.2 p.initial_velocity_max = 1.2
  holo:add_child(p)
  show_nodes = {holo}
  show_card = card show_t2 = 0
end
local function end_show()
  G.show_active = false
  for _, n in ipairs(show_nodes) do n:queue_free() end
  show_nodes = {} show_card = nil
  UI.msg("Шоу закончилось — публика аплодирует", Color(0.7, 0.8, 1))
end

local function build_interactions()
  inter = {}
  local I = D.interact
  -- карманные кражи (у людей с ценными вещами)
  add_inter({id = "pick", dynamic = true, hold = 1.1,
    find = function()
      for _, a in ipairs(A.all()) do
        if a.item and not a.stolen and not a.asleep and behind(a, 1.35) then return a end
      end
    end,
    text = function(s, a) return "Обчистить карман: " .. a.name end,
    sev = function(s) return 0.6 end,
    done = function(s, a)
      a.stolen = true SFX.play("pickpocket", 0.8) give(a.item, a.name) G.stats.pickpockets = G.stats.pickpockets + 1
      if a.name_label then a.name_label.font_color = Color(0.6, 0.6, 0.6) end
      update_objectives()
    end})
  -- форма спящего охранника
  add_inter({id = "uniform", dynamic = true, hold = 2.2,
    find = function()
      for _, a in ipairs(A.guards()) do
        if a.asleep and not a.stripped and U.dist2(a.x, a.z, pl.x, pl.z) < 2.0 then return a end
      end
    end,
    text = function(s, a) return pl.disguise == "security" and "Спрятать спящего за мебель (уже в форме)" or "Взять форму охранника" end,
    sev = function(s) return 1 end,
    done = function(s, a)
      a.stripped = true
      if pl.disguise ~= "security" then P.set_outfit(pl, "security") G.stats.disguises = G.stats.disguises + 1 UI.msg("Вы переоделись охранником «Гелиоса»", Color(0.8, 0.9, 1)) end
      a.found = true
    end})
  local function fixed(id, t)
    local p = I[id] t.x, t.z, t.r = p.x, p.z, p.r t.id = id return add_inter(t)
  end
  fixed("vault_door", {hold = 1.2, text = function() return G.vault_open and nil or "Приложить ключ-карту к замку хранилища" end,
    can = function() if G.vault_open then return false, nil end return has("keycard"), "Нужна ключ-карта лаборатории — она у Маркуса Вейла" end,
    sev = function() return 0 end,
    done = function() G.vault_open = true open_door("vault") UI.msg("Дверь хранилища открыта", Color(0.6, 1, 0.7)) update_objectives() end})
  fixed("lab_glass", {hold = 6.5, text = function() return not G.lab_glass_open and "Вскрыть стеклянную дверь отмычкой" or nil end,
    can = function() return not G.lab_glass_open, nil end,
    sev = function() return 0.5 end, noisy = true,
    done = function() G.lab_glass_open = true open_door("lab_glass") UI.msg("Замок поддался. Путь в лабораторию с террасы открыт", Color(0.6, 1, 0.7)) end})
  fixed("balcony", {hold = 1.5, text = function() return not G.balcony_open and "Открыть дверь на балкон мойщиков окон" or nil end,
    can = function() if G.balcony_open then return false end return has("maint_key"), "Заперто. Нужен ключ техобслуживания (серверная или техник Олег)" end,
    sev = function() return 0.3 end,
    done = function() G.balcony_open = true open_door("balcony") UI.msg("Балкон открыт. Там люлька мойщиков окон — отличный путь отхода", Color(0.6, 1, 0.7)) end})
  fixed("pedestal", {hold = 3.0, text = function() return not G.swapped and "Ловкость рук: подменить чип «ОКО»" or nil end,
    can = function() return not G.swapped, nil end,
    sev = function() return 1 end,
    done = function()
      G.swapped = true G.items.fake_chip = nil G.items.oko_chip = true G.stats.swap_time = G.time
      UI.banner("ПОДМЕНА СОВЕРШЕНА", Color(1, 0.82, 0.35), 4) SFX.play("swap", 0.9)
      UI.msg("Подделка неотличима. Теперь — красиво уйти.", Color(1, 0.85, 0.45))
      update_objectives()
    end})
  fixed("fusebox", {hold = 2.0, text = function() return S.lasers_on and "Обесточить лазеры хранилища" or nil end,
    can = function() return S.lasers_on, nil end,
    sev = function() return pl.disguise == "security" and 0 or 0.6 end,
    done = function() S.disable_lasers() SFX.play("laser", 0.8) UI.msg("Лазерная решётка хранилища обесточена", Color(0.6, 1, 0.7)) update_objectives() end})
  fixed("terminal", {hold = 2.5,
    text = function() if S.cams_on then return "Отключить камеры наблюдения" elseif G.recorded and not G.stats.erased then return "Стереть видеозаписи" end end,
    can = function() return true, nil end,
    sev = function() return pl.disguise == "security" and 0 or 0.7 end,
    done = function()
      if S.cams_on then S.disable_cams() UI.msg("Камеры отключены", Color(0.6, 1, 0.7)) G.stats.cams_off = true
      else G.stats.erased = true UI.msg("Записи с вашим лицом стёрты", Color(0.6, 1, 0.7)) end
      update_objectives()
    end})
  fixed("sec_locker", {hold = 1.6, text = function() return pl.disguise ~= "security" and "Взять запасную форму охраны" or nil end,
    can = function() return true, nil end,
    sev = function() return 0.8 end,
    done = function() P.set_outfit(pl, "security") G.stats.disguises = G.stats.disguises + 1 UI.msg("Вы в форме охраны «Гелиоса»", Color(0.8, 0.9, 1)) end})
  fixed("locker", {hold = 1.0, text = function()
      if pl.disguise == "waiter" then return nil end
      return has("locker_key") and "Открыть шкафчик Тимура: форма официанта" or "Вскрыть шкафчик отмычкой: форма официанта"
    end,
    can = function() return true, nil end,
    holdfn = function() return has("locker_key") and 1.0 or 5.5 end,
    sev = function() return has("locker_key") and 0.2 or 0.6 end,
    done = function() P.set_outfit(pl, "waiter") G.stats.disguises = G.stats.disguises + 1 UI.msg("Вы переоделись официантом", Color(0.8, 0.9, 1)) end})
  fixed("projector", {hold = 2.0, text = function() return not G.show_active and not G.show_done and "Запустить голографическое шоу (отвлечение)" or nil end,
    can = function() return not G.show_active and not G.show_done, nil end,
    sev = function() return 0.4 end,
    done = function() G.show_done = true start_show() end})
  fixed("maint_shelf", {hold = 0.8, text = function() return not has("maint_key") and "Взять ключ техобслуживания" or nil end,
    can = function() return true, nil end,
    sev = function() return 0.3 end,
    done = function() give("maint_key", "стеллаж серверной") end})
  local function exit_ok()
    if not G.swapped then return false, "Сначала подмените чип «ОКО» в хранилище" end
    return true, nil
  end
  fixed("exit_main", {hold = 1.5, text = function() return "Вызвать лифт и уйти" end,
    can = function() local ok, why = exit_ok() if not ok then return ok, why end if G.alert == 2 then return false, "Лифты заблокированы, пока объявлена тревога" end return true end,
    sev = function() return 0 end, done = function() complete("main", "спокойно уехал на главном лифте вместе с гостями") end})
  fixed("exit_service", {hold = 1.5, text = function() return "Уехать на служебном лифте" end,
    can = exit_ok, sev = function() return 0 end, done = function() complete("service", "уехал на служебном лифте среди тележек с посудой") end})
  fixed("exit_cradle", {hold = 2.0, text = function() return "Спуститься в люльке мойщиков окон" end,
    can = exit_ok, sev = function() return 0 end, done = function() complete("cradle", "спустился в люльке мойщиков окон вдоль стеклянного фасада") end})
  -- метки для «чутья»
  markers = {}
  local names = {vault_door = "Хранилище", lab_glass = "Стеклянная дверь", balcony = "Балкон", pedestal = "Чип «ОКО»", fusebox = "Щиток лазеров",
    terminal = "Пульт камер", sec_locker = "Форма охраны", locker = "Шкафчик Тимура", projector = "Голопроектор", maint_shelf = "Ключ техобслуживания",
    exit_main = "Выход: лифт", exit_service = "Выход: служебный лифт", exit_cradle = "Выход: люлька"}
  local fx = get_node("Эффекты")
  for id, nm in pairs(names) do
    local p = I[id]
    local l = Label3D.new("Метка_" .. id) l.position = Vector3(p.x, 2.2, p.z) l.text = nm l.font_size = 0.2 l.fixed_size = true
    l.font_color = id:sub(1, 4) == "exit" and Color(0.4, 1, 0.5) or Color(1, 0.85, 0.4) l.hide_occluded = false l.visible = false l.max_distance = 200
    fx:add_child(l) markers[#markers + 1] = l
  end
end

local function choose_interaction()
  local best, bd, ba = nil, 1e9, nil
  for _, it in ipairs(inter) do
    if it.dynamic then
      local a = it.find()
      if a then local d = U.dist2(a.x, a.z, pl.x, pl.z) if d < bd then best, bd, ba = it, d, a end end
    else
      local d = U.dist2(it.x, it.z, pl.x, pl.z)
      if d < it.r * it.r and d < bd and it.text(it) then best, bd, ba = it, d, nil end
    end
  end
  return best, ba
end

local function update_interaction(dt)
  if pl.state ~= "free" and pl.state ~= "hold" then UI.prompt("") return end
  local it, a = choose_interaction()
  if it ~= cur_inter or a ~= G.inter_agent then hold_t = 0 if pl.state == "hold" then pl.state = "free" end end
  cur_inter, G.inter_agent = it, a
  if not it then UI.prompt("") return end
  local label = it.text(it, a)
  local ok, why = true, nil
  if it.can then ok, why = it.can(it) end
  if not ok then UI.prompt(why and ("✕ " .. why) or "") pl.state = "free" hold_t = 0 return end
  local need = it.holdfn and it.holdfn() or it.hold
  if Input.is_action_pressed("interact") then
    pl.state = "hold"
    if a then pl.face_yaw = U.yaw_of(a.x - pl.x, a.z - pl.z) elseif it.x then pl.face_yaw = U.yaw_of(it.x - pl.x, it.z - pl.z) end
    hold_t = hold_t + dt
    -- свидетели
    tick_w = tick_w - dt
    local sev = it.sev and it.sev(it) or 0
    if tick_w <= 0 then
      tick_w = 0.3
      if sev >= 1 then G.witness(1, "подозрительные действия") end
      if it.noisy and math.random() < 0.25 then A.noise(pl.x, pl.z, 6, 0.3) end
    end
    UI.prompt("[E] " .. label, hold_t / need)
    if hold_t >= need then
      hold_t = 0 pl.state = "free"
      it.done(it, a)
    end
  else
    if pl.state == "hold" then pl.state = "free" end
    hold_t = 0
    UI.prompt("[E] " .. label)
  end
end

-- ============================================================ окна
local function resume()
  UI.close_overlay() G.paused = false
  Input.set_mouse_mode(Input.MOUSE_MODE_CAPTURED)
end
local CONTROLS = "WASD — движение   ·   Мышь — камера   ·   Shift — бег (выносливость)   ·   Ctrl / C — тихий шаг\n" ..
  "Пробел — прыжок   ·   E (удерживать) — действие: карманная кража, переодевание, замки, подмена\n" ..
  "ПКМ — прицел   ·   Q или ЛКМ в прицеле — карта-приманка (шум отвлекает охрану)\n" ..
  "G — снотворная карта (усыпляет охранника)   ·   F — дымовая вспышка (оглушает рядом, скрывает вас, срывает захват)\n" ..
  "ЛКМ без прицела — толкнуть   ·   Tab (удерживать) — чутьё иллюзиониста: охрана и цели сквозь стены\n" ..
  "J — журнал   ·   Esc — пауза"

local function journal()
  G.paused = true Input.set_mouse_mode(Input.MOUSE_MODE_VISIBLE)
  local it = {}
  for k, v in pairs(G.items) do if v then it[#it + 1] = "• " .. ITEM_NAMES[k] end end
  local body = "ВОЗМОЖНОСТИ\n" ..
    "• Ключ-карта лаборатории — у начальника охраны Маркуса Вейла (седой, в тёмном костюме). Он ходит между VIP-залом, бальным залом и постом охраны. Подойдите сзади и удерживайте E.\n" ..
    "• Форма официанта — в раздевалке персонала (хозблок, юго-восток). Ключ от шкафчика у официанта Тимура; без ключа — отмычки (долго).\n" ..
    "• Форма охраны — в шкафчиках на посту охраны или на усыплённом охраннике.\n" ..
    "• Камеры отключаются на пульте поста охраны. Лазеры хранилища — щиток в серверной; без этого — проскочите, пока решётка гаснет.\n" ..
    "• Голопроектор за сценой (вход справа от сцены) запускает шоу: на 75 секунд гости и охрана зала смотрят только на сцену.\n" ..
    "• Стеклянная дверь из террасы в лабораторию вскрывается отмычкой — тихий обходной путь.\n" ..
    "• Ключ техобслуживания (люлька мойщиков окон) — на стеллаже серверной или у техника Олега.\n\n" ..
    "ПРЕДМЕТЫ\n" .. table.concat(it, "\n") .. "\n\nПЛАН ЭТАЖА\nЗапад: лобби с лифтами, VIP-зал. Центр: бальный зал со сценой, на севере — терраса с видом на город, на юге — галерея.\n" ..
    "Восток: служебный коридор → кухня, пост охраны, серверная, лаборатория и хранилище; на юго-востоке — хозблок и раздевалка."
  UI.overlay("ЖУРНАЛ", body, {{"Вернуться", resume}}, {w = 1200, h = 820, body_size = 18})
end

local function pause_menu()
  G.paused = true Input.set_mouse_mode(Input.MOUSE_MODE_VISIBLE)
  UI.overlay("ПАУЗА", "Управление\n\n" .. CONTROLS, {
    {"Продолжить", resume},
    {"Заново", function() tree:reload_current_scene() end},
    {"Главное меню", function() tree:change_scene_to_file("res://scenes/menu.tscn") end},
  }, {w = 1200, h = 560, body_size = 18})
end

local function briefing()
  G.paused = true Input.set_mouse_mode(Input.MOUSE_MODE_VISIBLE)
  UI.overlay("МАСКАРАД НАД ГОРОДОМ",
    "Башня «Гелиос», 52-й этаж. 23:40.\n\n" ..
    "Сегодня «Гелиос Динамикс» празднует запуск «ОКО» — чипа, который превращает любую камеру города в глаз корпорации. " ..
    "Прототип лежит в хранилище лаборатории, в двадцати метрах от бального зала, полного гостей.\n\n" ..
    "Ян «Туз» Корвин, 24 года. Бывший уличный фокусник. Работает один. Драться не умеет — зато быстрее любого охранника, " ..
    "читает людей как открытые карты и умеет сделать так, чтобы все смотрели не туда.\n\n" ..
    "Задача: подменить чип «ОКО» идеальной копией и уйти так, будто вас здесь не было.\n" ..
    "Путей много: карманы, чужая форма, шоу на сцене, отмычки, дым. Выбирайте сами.\n\n" ..
    "Подсказка: J — журнал с возможностями, Tab — чутьё, Esc — управление.",
    {{"Начать", resume}, {"Главное меню", function() tree:change_scene_to_file("res://scenes/menu.tscn") end}},
    {w = 1100, h = 720, body_size = 20})
end

-- ============================================================ жизненный цикл
function _ready()
  tree = get_tree()
  math.randomseed(os.time())
  sliding = {} show_card = nil instinct_on = false
  G.D = D G.tree = tree G.ui = UI
  G.alert, G.alert_t = 0, 0
  G.time = 0 G.paused = false G.ended = false
  G.items = {fake_chip = true, lockpick = true}
  G.gadgets = {sleep = 2, smoke = 3}
  G.cd_card = 0
  G.stats = {spotted = 0, alarms = 0, knockouts = 0, pickpockets = 0, disguises = 0, escapes = 0, bodies_found = 0, camera_hits = 0, lasers = 0, jumps = 0}
  G.recorded = false G.show_active = false G.show_done = false G.swapped = false G.vault_open = false
  N.init(D)
  pl = P.init(G, self, D.start.x, D.start.z)
  -- исключения для лучей зрения: сам игрок, стекло, стеклянные двери
  local ex = {pl.body}
  for _, n in ipairs(tree:get_nodes_in_group("glass")) do ex[#ex + 1] = n end
  local gd = get_node_or_null("Двери/Дверь_lab_glass") if gd then ex[#ex + 1] = gd end
  local bd = get_node_or_null("Двери/Дверь_balcony") if bd then ex[#ex + 1] = bd end
  G.vision_exclude = ex
  G.vision_exclude_player_only = {pl.body}
  G.agents = A
  G.agents_push = function(x, z) return A.push_player(x, z) end
  G.agents_near_guards = function(x, z, r, ex) return A.guards_near(x, z, r, ex) end
  UI.init(self)
  A.init(G, D, get_node("Люди"))
  S.init(G, D, get_node("Эффекты"))
  F.init(G, get_node("Эффекты"))
  build_interactions()
  update_objectives()
  SFX.init(get_node("Эффекты"), {crowd_at = {Vector3(-16, 1.5, 0), Vector3(-30, 1.5, 6), Vector3(-20, 1.5, -32), Vector3(-20, 1.5, 38)}})
  if not (TEST_MODE) then briefing() end
end

local function hud_state()
  local sus, why, chasing = A.max_sus()
  local r = U.room_at(D, pl.x, pl.z)
  local ok, zn = G.allowed_here()
  local items = {}
  for _, k in ipairs({"oko_chip", "fake_chip", "keycard", "vip_band", "locker_key", "maint_key"}) do if G.items[k] then items[#items + 1] = ITEM_NAMES[k] end end
  local gad = string.format("Q  карта-приманка  ·  G  снотворная ×%d\nF  дымовая вспышка ×%d  ·  ПКМ прицел", G.gadgets.sleep, G.gadgets.smoke)
  if G.cd_card > 0 then gad = gad .. "  ·  карта " .. string.format("%.1f", G.cd_card) end
  local sus_text = ""
  if chasing then sus_text = "Вас преследуют!" elseif sus > 0.02 then sus_text = (why or "подозрение") end
  return {alert = G.alert, alert_t = G.alert_t, sus = chasing and 1 or sus, sus_text = sus_text, time = G.time,
    disguise = P.OUTFITS[pl.disguise].name, zone = (r and r.name or "снаружи") .. " (" .. zn .. ")", allowed = ok,
    items = "Предметы: " .. table.concat(items, ", "), gadgets = gad, stamina = pl.stamina, aiming = pl.aiming, crowd = G.in_crowd, smoke = G.player_hidden()}
end

local function count_crowd()
  local n = 0
  for _, a in ipairs(A.all()) do
    if a.kind == "guest" and U.dist2(a.x, a.z, pl.x, pl.z) < 2.4 * 2.4 then n = n + 1 if n >= 3 then return true end end
  end
  return false
end

local function gadgets(dt)
  G.cd_card = math.max(0, G.cd_card - dt)
  local aim_throw = pl.aiming and Input.is_action_just_pressed("fire")
  local function throw(kind)
    local t = P.aim_point(G, pl)
    local lx, ly, lz = P.look_dir(pl)
    local rx, rz = math.cos(pl.cam_yaw), -math.sin(pl.cam_yaw)
    F.throw(kind, pl.x + rx * 0.3 + lx * 0.4, pl.y + 1.45, pl.z + rz * 0.3 + lz * 0.4, t.x, t.y, t.z)
    pl.face_yaw = pl.cam_yaw pl.yaw = pl.cam_yaw
  end
  if (Input.is_action_just_pressed("throw_card") or aim_throw) and G.cd_card <= 0 then
    throw("card") G.cd_card = 1.2 SFX.play("card_throw", 0.7, 0.9 + math.random() * 0.2)
    G.witness(0.35, "швыряется картами")
  end
  if Input.is_action_just_pressed("sleep_card") then
    if G.gadgets.sleep > 0 then throw("sleep") SFX.play("card_throw", 0.7, 0.8) G.gadgets.sleep = G.gadgets.sleep - 1 G.witness(1, "нападение на охрану")
    else UI.msg("Снотворные карты закончились", Color(1, 0.6, 0.5)) end
  end
  if Input.is_action_just_pressed("smoke") then
    if G.gadgets.smoke > 0 then
      G.gadgets.smoke = G.gadgets.smoke - 1
      F.smoke(pl.x, pl.y, pl.z) SFX.play("smoke", 1.0)
      for _, a in ipairs(A.guards()) do
        if U.dist2(a.x, a.z, pl.x, pl.z) < 6 * 6 then A.stun(a, 5) end
      end
      A.flee_from(pl.x, pl.z, 7)
      A.noise(pl.x, pl.z, 16, 0.5)
      UI.msg("Дымовая вспышка! Вы исчезли из виду", Color(0.8, 0.85, 1))
      if pl.state == "grabbed" then pl.state = "free" pl.grab = nil UI.struggle(false) UI.msg("Захват сорван дымом", Color(0.7, 1, 0.7)) end
    else UI.msg("Дымовые вспышки закончились", Color(1, 0.6, 0.5)) end
  end
  -- толчок
  if not pl.aiming and Input.is_action_just_pressed("fire") and pl.state == "free" then
    local fx, fz = U.fwd(pl.yaw)
    local best, bd = nil, 2.6
    for _, a in ipairs(A.all()) do
      if not a.asleep then
        local dx, dz = a.x - pl.x, a.z - pl.z local d2 = dx * dx + dz * dz
        if d2 < bd and (dx * fx + dz * fz) > 0 then best, bd = a, d2 end
      end
    end
    if best then
      SFX.play("woosh", 0.6)
      local dx, dz = best.x - pl.x, best.z - pl.z local d = math.max(math.sqrt(dx * dx + dz * dz), 0.1)
      best.x = best.x + dx / d * 0.8 best.z = best.z + dz / d * 0.8
      if best.kind == "guard" then
        A.stagger(best, 0.9) A.start_chase(best, pl.x, pl.z, true) G.raise_alarm(pl.x, pl.z, "нападение на охрану", best)
        UI.msg("Толкнуть охранника — плохая идея для фокусника…", Color(1, 0.5, 0.4))
      else
        G.witness(0.5, "грубит гостям")
        A.flee_from(pl.x, pl.z, 2.5)
      end
    end
  end
end

function _process(dt)
  if G.ended then SFX.update(dt, 0, true) UI.update(dt, hud_state()) P.update(G, pl, dt) return end
  if Input.is_action_just_pressed("pause") then
    if G.paused then resume() else pause_menu() end
  end
  if G.paused then SFX.update(dt, 0, true) return end
  if Input.is_action_just_pressed("journal") then journal() return end
  G.time = G.time + dt
  local r = U.room_at(D, pl.x, pl.z)
  G.player_room = r and r.id or nil
  G.in_crowd = count_crowd()
  -- чутьё
  local inst = Input.is_action_pressed("instinct")
  if inst ~= instinct_on then
    instinct_on = inst A.set_instinct(inst)
    for _, m in ipairs(markers) do m.visible = inst end
    get_node("Окружение/Окружение").adjustment_saturation = inst and 0.25 or 1.08
  end
  if pl.state == "grabbed" then P.update_grab(G, pl, dt) end
  if pl.state == "free" or pl.state == "hold" then gadgets(dt) end
  update_interaction(dt)
  P.update(G, pl, dt)
  A.update(dt)
  S.update(dt)
  F.update(dt)
  -- шоу
  if G.show_active then
    G.show_t = G.show_t - dt
    show_t2 = show_t2 + dt
    if show_card then local k = 0.5 + 0.5 * math.sin(show_t2 * 2.1) show_card.modulate = Color(U.lerp(0.6, 1, k), U.lerp(0.9, 0.8, k), U.lerp(1, 0.5, k), 0.9) end
    if G.show_t <= 0 then end_show() end
  end
  update_doors(dt)
  -- спад тревоги
  if G.alert == 2 then
    if A.any_chasing_sees() then G.alert_t = 30 else G.alert_t = G.alert_t - dt end
    if G.alert_t <= 0 then
      G.alert = 1 G.alert_t = 60 A.calm_all()
      UI.banner("Охрана прекратила погоню", Color(1, 0.85, 0.4), 3)
    end
  elseif G.alert == 1 then
    G.alert_t = G.alert_t - dt
    if G.alert_t <= 0 then G.alert = 0 G.wanted = nil UI.msg("Охрана успокоилась", Color(0.6, 0.9, 0.7)) end
  end
  local sus = A.max_sus()
  SFX.update(dt, G.alert == 2 and 1 or math.max(G.alert == 1 and 0.4 or 0, sus * 0.7), false)
  UI.update(dt, hud_state())
end
