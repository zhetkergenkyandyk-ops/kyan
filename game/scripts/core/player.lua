-- Игрок: иллюзионист «Валет». Камера от третьего лица, скрытное передвижение, паркур,
-- взаимодействие, нейтрализация, маскировка, тела, оружие, «чутьё».
local G = require("res://scripts/core/G.lua")
local U = require("res://scripts/core/util.lua")
local Human = require("res://scripts/core/human.lua")
local UI = require("res://scripts/core/ui.lua")

local P = {}

local WALK, RUN, CROUCH = 2.6, 5.4, 1.5

function P.spawn(world, pos, yaw, outfit)
  P.body = CharacterBody3D.new()
  P.body.name = "Игрок"
  P.body.position = pos
  P.body:add_to_group("игрок")
  world:add_child(P.body)
  local s = CollisionShape3D.new()
  s.shape = 2
  s.radius = 0.32
  s.height = 1.8
  s.position = Vector3(0, 0.9, 0)
  P.body:add_child(s)
  P.yaw = yaw or 0
  P.model_yaw = P.yaw
  P.pitch = -0.15
  P.outfit = outfit or "agent"
  P.model = Human.new(P.body, P.outfit, "agent")
  P.model.root.rotation = Vector3(0, P.yaw, 0)
  P.cam = Camera3D.new()
  P.cam.name = "КамераИгрока"
  P.cam.fov = 62
  P.cam.near = 0.05
  P.cam.far = 600
  world:add_child(P.cam)
  P.cam:make_current()
  P.cam_dist = 2.7
  P.health = 100
  P.crouch = false
  P.aiming = false
  P.busy = nil         -- активное действие (паркур, удушение, мини-игра)
  P.drag = nil         -- тело, которое тащим
  P.inv = { "Руки", "Пистолет «Тишина»", "Карты", "Дымовая хлопушка" }
  P.inv_count = { ["Карты"] = 8, ["Дымовая хлопушка"] = 2 }
  P.slot = 1
  P.ammo = 12
  P.items = {}         -- ключевые предметы: ключи, карты, коды
  P.illegal = 0        -- > 0: сейчас делаем что-то подозрительное (сек)
  P.noise_t = 0
  P.lethal = false
  P.vel = Vector3.ZERO
  P.speed = 0
  P.pos_prev = pos
  P.disguise_role = G.level and G.level.start_role or "agent"
  P.disguise_name = G.level and G.level.start_disguise or "Костюм агента"
  P.compromised = {}   -- маскировки, в которых нас уже раскрыли
  P.mouse = Vector2(0, 0)
  Input.mouse_mode = Input.MOUSE_MODE_CAPTURED
  return P
end

function P.pos() return P.body.position end
function P.head() return P.body.position + Vector3(0, P.crouch and 1.05 or 1.62, 0) end
function P.chest() return P.body.position + Vector3(0, P.crouch and 0.75 or 1.25, 0) end

function P.has(item) return P.items[item] ~= nil end
function P.give(item, label)
  P.items[item] = label or item
  UI.notify("Получено: " .. (label or item))
end
function P.take(item) P.items[item] = nil end

function P.add_inv(name, count)
  if not U.contains(P.inv, name) then P.inv[#P.inv + 1] = name end
  if count then P.inv_count[name] = (P.inv_count[name] or 0) + count end
  UI.notify("Снаряжение: " .. name)
end

function P.cur_item() return P.inv[P.slot] end

-- смена маскировки: char — модель персонажа, role — роль для зон, name — подпись
function P.set_disguise(char, role, name)
  P.outfit = char
  P.model:set_outfit(char, "agent")
  P.disguise_role = role
  P.disguise_name = name
  UI.notify("Новый облик: " .. name)
  G.emit("disguise", role)
end

-- ===================================================================== ввод
function P.input(ev)
  if P.busy and P.busy.input then
    if P.busy.input(ev) then return end
  end
  if ev.type == "mouse_motion" and Input.mouse_mode == Input.MOUSE_MODE_CAPTURED then
    local sens = (P.aiming and 0.0016 or 0.0028)
    P.yaw = P.yaw - ev.relative.x * sens
    P.pitch = U.clamp(P.pitch - ev.relative.y * sens, -1.25, 0.9)
  elseif ev.type == "mouse_wheel" then
    P.next_slot(ev.relative and ev.relative.y or 1)
  elseif ev.type == "mouse_button" and ev.pressed and Input.mouse_mode ~= Input.MOUSE_MODE_CAPTURED and not G.paused then
    Input.mouse_mode = Input.MOUSE_MODE_CAPTURED
  end
end

function P.next_slot(d)
  local n = #P.inv
  P.slot = ((P.slot - 1 + (d > 0 and 1 or -1)) % n) + 1
end

-- ===================================================================== физика
local function ray(a, b, ex)
  return Physics.raycast(a, b, ex or P.body)
end

-- распознавание паркура перед игроком
local function parkour_probe()
  local p = P.body.position
  local f = U.forward(P.model_yaw)
  local low = ray(p + Vector3(0, 0.45, 0), p + Vector3(0, 0.45, 0) + f * 0.85)
  if not low or (low.collider.get_class and low.collider:get_class() == "CharacterBody3D") then return nil end
  local d = low.distance
  -- верх препятствия: луч сверху вниз чуть за стенкой
  local probe = p + f * (d + 0.25)
  local top = ray(probe + Vector3(0, 2.6, 0), probe + Vector3(0, 0.2, 0))
  if not top then return nil end
  local h = top.position.y - p.y
  if h < 0.35 then return nil end
  -- свободно ли над краем (голова пролезет)
  local head = ray(Vector3(probe.x, top.position.y + 0.1, probe.z), Vector3(probe.x, top.position.y + 1.7, probe.z))
  if h <= 1.3 then
    -- перелезание: смотрим, есть ли пол за препятствием (тонкая стенка/перила)
    local far = p + f * (d + 1.1)
    local land = ray(far + Vector3(0, h + 0.3, 0), far + Vector3(0, -3.5, 0))
    local thick = ray(probe + Vector3(0, h - 0.15, 0) + f * 0.6, probe + Vector3(0, h - 0.15, 0) - f * 0.1)
    if land and land.position.y < top.position.y - 0.25 and not ray(p + Vector3(0, h + 0.4, 0), far + Vector3(0, h + 0.4, 0)) then
      return { kind = "vault", from = p, to = Vector3(far.x, land.position.y, far.z), top = top.position.y }
    end
    if not head then
      return { kind = "climb", from = p, to = Vector3(probe.x, top.position.y, probe.z) + f * 0.2, top = top.position.y }
    end
  elseif h <= 2.45 and not head then
    return { kind = "climb", from = p, to = Vector3(probe.x, top.position.y, probe.z) + f * 0.25, top = top.position.y }
  end
  return nil
end

local function do_parkour(pk)
  local dur = pk.kind == "vault" and 0.75 or (pk.top - pk.from.y > 1.4 and 1.25 or 0.85)
  local t = 0
  P.busy = { name = pk.kind, illegal = true }
  P.illegal = math.max(P.illegal, dur + 0.5)
  P.model.state = pk.kind == "vault" and "vault" or "climb"
  P.busy.step = function(dt)
    t = t + dt
    local k = U.clamp(t / dur, 0, 1)
    P.model.climb_k = k
    local from, to = pk.from, pk.to
    local pos
    if pk.kind == "vault" then
      local hy = pk.top + 0.05 - from.y
      local y = from.y + (to.y - from.y) * k + math.sin(k * math.pi) * hy
      pos = Vector3(from.x + (to.x - from.x) * k, math.max(y, from.y + (pk.top - from.y) * math.sin(k * math.pi)), from.z + (to.z - from.z) * k)
    else
      -- сначала вверх, потом вперёд
      local ky = U.clamp(k / 0.7, 0, 1)
      local kf = U.clamp((k - 0.55) / 0.45, 0, 1)
      pos = Vector3(from.x + (to.x - from.x) * kf, from.y + (to.y + 0.02 - from.y) * ky, from.z + (to.z - from.z) * kf)
    end
    P.body.position = pos
    P.body.velocity = Vector3.ZERO
    if k >= 1 then P.busy = nil end
  end
  P.busy.anim = P.model.state
end

function P.find_interact()
  local p = P.body.position
  local f = U.forward(P.model_yaw)
  local camf = U.forward(P.yaw)
  local best, bs = nil, 1e9
  for _, it in ipairs(G.props) do
    if it.enabled ~= false and (not it.cond or it.cond()) then
      local ip = it.pos
      local d = p:distance_to(ip) - (math.abs(ip.y - p.y - 1) * 0.3)
      if d < (it.r or 1.5) and math.abs(ip.y - p.y) < 2.2 then
        local dir = U.flat(ip - p)
        local facing = 0
        if dir:length() > 0.05 then facing = 1 - dir:normalized():dot(camf) end
        local score = d + facing * 0.8
        if score < bs then best, bs = it, score end
      end
    end
  end
  -- тела и НПС для нейтрализации
  local npc_best, nd = nil, 1e9
  for _, n in ipairs(G.npcs) do
    if n.body and is_instance_valid(n.body) then
      local d = U.dist2d(n:pos(), p)
      if d < 1.7 and math.abs(n:pos().y - p.y) < 1 then
        local dir = U.flat(n:pos() - p):normalized()
        if dir:dot(camf) > 0.3 and d < nd then npc_best, nd = n, d end
      end
    end
  end
  return best, npc_best
end

-- нейтрализация: удушение сзади (тихо) или удар (громче)
local function takedown(npc, lethal)
  local behind = U.forward(npc.yaw):dot(U.flat(npc:pos() - P.body.position):normalized()) > 0.2
  local dur = behind and 2.2 or 1.0
  local t = 0
  P.busy = { name = "takedown", illegal = true }
  P.illegal = dur + 1
  npc:grabbed()
  P.model.state = behind and "strangle" or "aim"
  P.busy.anim = P.model.state
  -- ставим НПС перед игроком
  local face = U.yaw_to(P.body.position, npc:pos())
  P.model_yaw = face
  P.busy.step = function(dt)
    t = t + dt
    if t >= dur then
      P.busy = nil
      npc:knockout(lethal, behind and "strangle" or "melee")
      if not behind then G.noise(P.body.position, 7, "fight") end
    end
  end
end

local function fire()
  if P.ammo <= 0 then UI.notify("Нет патронов"); return end
  P.ammo = P.ammo - 1
  local from = P.cam.global_position
  local dir = -P.cam.global_basis.z
  local to = from + dir * 120
  local ex = { P.body }
  local hit = Physics.raycast(from, to, ex)
  G.noise(P.body.position, 9, "shot_silenced")
  P.illegal = 3
  G.emit("shot", P.body.position)
  if hit then
    local npc = G.npc_of and G.npc_of(hit.collider)
    if npc then
      local headshot = hit.position.y - npc:pos().y > npc.height * 0.82
      npc:shot(headshot, hit.position)
    else
      G.emit("shot_object", hit.collider, hit.position)
      G.noise(hit.position, 6, "impact")
    end
  end
end

-- фокус «Карта»: бросок игральной карты — отвлекает всех, кто слышит
local function throw_coin()
  local c = P.inv_count["Карты"] or 0
  if c <= 0 then UI.notify("Колода пуста"); return end
  P.inv_count["Карты"] = c - 1
  local from = P.cam.global_position
  local dir = -P.cam.global_basis.z
  local hit = Physics.raycast(from, from + dir * 18, { P.body })
  local at = hit and hit.position or (from + dir * 14)
  -- монета падает на пол
  local down = Physics.raycast(at + Vector3(0, 0.3, 0), at + Vector3(0, -10, 0), { P.body })
  if down then at = down.position end
  G.noise(at, 8, "coin")
  local card = MeshInstance3D.new()
  card.size = Vector3(0.063, 0.002, 0.088)
  card.albedo_color = Color(0.95, 0.93, 0.9)
  card.position = at + Vector3(0, 0.01, 0)
  card.rotation = Vector3(0, math.random() * 6.28, 0)
  G.world:add_child(card)
  UI.notify("Карта брошена: все смотрят туда")
end

-- фокус «Дым»: облако скрывает игрока, свидетели теряют его из виду
G.smokes = G.smokes or {}
local function smoke_bomb()
  local c = P.inv_count["Дымовая хлопушка"] or 0
  if c <= 0 then UI.notify("Хлопушек не осталось"); return end
  P.inv_count["Дымовая хлопушка"] = c - 1
  local at = P.body.position
  local puff = {}
  for i = 1, 7 do
    local m = MeshInstance3D.new()
    m.mesh = 2
    local r = 0.9 + math.random() * 0.8
    m.size = Vector3(r * 2, r * 2, r * 2)
    m.albedo_color = Color(0.75, 0.75, 0.78)
    m.roughness = 1
    m.cast_shadow = false
    m.position = at + Vector3(math.random() * 2.4 - 1.2, 0.6 + math.random() * 1.4, math.random() * 2.4 - 1.2)
    G.world:add_child(m)
    puff[#puff + 1] = m
  end
  G.smokes[#G.smokes + 1] = { pos = at + Vector3(0, 1, 0), r = 2.6, t = 9, nodes = puff }
  G.noise(at, 10, "pop")
  for _, n in ipairs(G.npcs) do
    if not n.down and n:pos():distance_to(at) < 14 then
      n.meter = 0
      if n.state == "combat" or n.state == "search" then
        n.last_seen = at
        n.state = "search"
        n.search_t = 12
      end
    end
  end
  P.illegal = 0
  if P.compromised and P.disguise_role then P.compromised[P.disguise_role] = nil end
  UI.notify("Пуф! — и Валета нет")
end

function P.update_smokes(dt)
  for i = #G.smokes, 1, -1 do
    local s = G.smokes[i]
    s.t = s.t - dt
    for _, m in ipairs(s.nodes) do
      if is_instance_valid(m) then
        m.position = m.position + Vector3(0, dt * 0.15, 0)
        if s.t < 2 then m.scale = Vector3(1, 1, 1) * math.max(0.05, s.t / 2) end
      end
    end
    if s.t <= 0 then
      for _, m in ipairs(s.nodes) do if is_instance_valid(m) then m:queue_free() end end
      table.remove(G.smokes, i)
    end
  end
end

-- дым на линии взгляда?
function G.smoke_blocks(a, b)
  for _, s in ipairs(G.smokes or {}) do
    local ab = b - a
    local L = ab:length()
    if L > 0.01 then
      local t = U.clamp((s.pos - a):dot(ab) / (L * L), 0, 1)
      if (a + ab * t):distance_to(s.pos) < s.r then return true end
    end
  end
  return false
end

function P.update(dt)
  if not P.body then return end
  local b = P.body
  P.illegal = math.max(0, P.illegal - dt)
  -- активное действие блокирует управление
  if P.busy then
    if P.busy.step then P.busy.step(dt) end
    if P.busy and P.busy.anim then P.model.state = P.busy.anim end
    P.update_camera(dt)
    P.model:update(dt, P.model.state, 0)
    P.model.root.rotation = Vector3(0, P.model_yaw, 0)
    return
  end
  local cap = Input.mouse_mode == Input.MOUSE_MODE_CAPTURED
  if Input.is_action_just_pressed("crouch") then P.crouch = not P.crouch end
  P.aiming = cap and Input.is_action_pressed("aim") and P.cur_item() ~= "Руки" and not P.drag
  local mv = Input.get_vector("move_left", "move_right", "move_forward", "move_back")
  local fwd = U.forward(P.yaw)
  local right = Vector3(-fwd.z, 0, fwd.x)
  local dir = right * mv.x - fwd * mv.y
  local running = Input.is_action_pressed("sprint") and not P.crouch and not P.aiming and not P.drag
  local sp = P.drag and 1.3 or (P.crouch and CROUCH or (running and RUN or WALK))
  if P.aiming then sp = math.min(sp, 2.0) end
  local v = b.velocity
  local target = Vector3.ZERO
  if dir:length() > 0.05 then
    dir = dir:normalized()
    target = dir * sp
  end
  local acc = 1 - math.exp(-dt * 12)
  local nv = Vector3(v.x + (target.x - v.x) * acc, v.y, v.z + (target.z - v.z) * acc)
  if not b:is_on_floor() then nv.y = v.y - 9.8 * dt else nv.y = -0.5 end
  b.velocity = nv
  b:move_and_slide()
  local hs = Vector3(b.velocity.x, 0, b.velocity.z):length()
  P.speed = hs
  -- поворот модели
  if P.aiming then
    P.model_yaw = U.approach_angle(P.model_yaw, P.yaw, dt * 12)
  elseif hs > 0.3 then
    local want = math.atan(-b.velocity.x, -b.velocity.z)
    P.model_yaw = U.approach_angle(P.model_yaw, want, dt * 9)
  end
  P.model.root.rotation = Vector3(0, P.model_yaw, 0)
  -- падение с высоты
  if b:is_on_floor() then
    if P.fall_from and P.fall_from - b.position.y > 4.5 then
      P.damage((P.fall_from - b.position.y - 4.5) * 25, "падение")
    end
    P.fall_from = nil
  elseif not P.fall_from or b.position.y > P.fall_from then
    P.fall_from = b.position.y
  end
  -- поза
  local st
  if P.drag then st = "drag"
  elseif P.aiming then st = hs > 0.3 and "aim_walk" or "aim"
  elseif P.crouch then st = hs > 0.2 and "crouch_walk" or "crouch"
  elseif hs > 3.5 then st = "run"
  elseif hs > 0.25 then st = "walk"
  else st = (P.cur_item() == "Пистолет «Тишина»") and "pistol_low" or "idle" end
  P.model.aim_pitch = P.pitch
  P.model:update(dt, st, hs)
  -- бег и пистолет на виду — подозрительно
  if running and hs > 3 then G.noise(b.position, 4, "run") end
  if P.cur_item() == "Пистолет «Тишина»" and not P.aiming then P.illegal = math.max(P.illegal, 0.3) end
  if P.aiming then P.illegal = math.max(P.illegal, 0.5) end
  -- тело следует за игроком
  if P.drag then
    P.drag:drag_to(P.body.position - U.forward(P.model_yaw) * 1.05, P.model_yaw)
    P.illegal = math.max(P.illegal, 0.5)
  end
  -- действия
  local it, npc = P.find_interact()
  local prompt = ""
  if P.drag then
    prompt = "[E] Бросить тело"
    local hide = nil
    for _, c in ipairs(G.props) do
      if c.container and c.enabled ~= false and c.pos:distance_to(P.body.position) < (c.r or 1.6) and not c.full then hide = c end
    end
    if hide then prompt = "[E] Спрятать тело (" .. hide.container .. ")" end
    if Input.is_action_just_pressed("interact") then
      if hide then
        P.drag:hide_in(hide)
        hide.full = true
        UI.notify("Тело спрятано")
        G.emit("body_hidden", P.drag)
      else
        P.drag:drop()
      end
      P.drag = nil
    end
  elseif npc and npc.down and not npc.hidden then
    local can_change = npc.outfit_role and npc.char ~= P.outfit
    prompt = (can_change and "[E] Переодеться: " .. npc.disguise_name .. "    " or "") .. "[F] Тащить тело"
    if can_change and Input.is_action_just_pressed("interact") then
      P.change_clothes(npc)
    elseif Input.is_action_just_pressed("takedown") then
      P.drag = npc
      npc:start_drag()
    end
  elseif npc and not npc.down and npc.state ~= "combat" and not npc.dead then
    local behind = U.forward(npc.yaw):dot(U.flat(npc:pos() - P.body.position):normalized()) > 0.2
    prompt = behind and "[F] Обезвредить (удушающий)" or "[F] Вырубить ударом"
    if P.lethal then prompt = prompt .. " — летально" end
    if it then prompt = prompt .. "    [E] " .. it.text end
    if Input.is_action_just_pressed("takedown") then takedown(npc, P.lethal) end
    if it and Input.is_action_just_pressed("interact") then P.use(it) end
  elseif it then
    prompt = "[E] " .. it.text
    if it.need and not P.has(it.need) and not (it.need_item and P.cur_item() == it.need_item) then
      prompt = prompt .. "  (нужно: " .. (it.need_label or it.need) .. ")"
    end
    if Input.is_action_just_pressed("interact") then P.use(it) end
  else
    local pk = (not P.aiming) and parkour_probe() or nil
    if pk then
      prompt = pk.kind == "vault" and "[Пробел] Перелезть" or "[Пробел] Забраться"
      if Input.is_action_just_pressed("jump") then do_parkour(pk) end
    end
  end
  UI.set_prompt(prompt)
  -- оружие и предметы
  if Input.is_action_just_pressed("next_item") then P.next_slot(1) end
  if Input.is_action_just_pressed("lethal") then
    P.lethal = not P.lethal
    UI.notify(P.lethal and "Режим: летальный" or "Режим: нелетальный")
  end
  if cap and Input.is_action_just_pressed("fire") then
    local cur = P.cur_item()
    if cur == "Пистолет «Тишина»" and P.aiming then fire()
    elseif cur == "Карты" then throw_coin()
    elseif cur == "Дымовая хлопушка" then smoke_bomb()
    elseif P.item_use and P.item_use[cur] then P.item_use[cur]() end
  end
  P.update_smokes(dt)
  P.instinct = Input.is_action_pressed("instinct")
  P.update_camera(dt)
  local cur = P.cur_item()
  local wtext = cur
  if cur == "Пистолет «Тишина»" then wtext = cur .. "   " .. P.ammo .. "/12" end
  if P.inv_count[cur] then wtext = cur .. "  x" .. P.inv_count[cur] end
  UI.weapon.text = wtext .. (P.lethal and "   •  летально" or "")
  local keys = {}
  for k, v in pairs(P.items) do keys[#keys + 1] = v end
  table.sort(keys)
  UI.items.text = (#keys > 0) and ("Предметы: " .. table.concat(keys, ", ")) or ""
  UI.hp.value = P.health
  UI.cross.visible = P.aiming or cur == "Карты"
end

function P.use(it)
  if it.need and not P.has(it.need) and not (it.need_item and P.cur_item() == it.need_item) then
    UI.notify("Нужно: " .. (it.need_label or it.need))
    return
  end
  if it.illegal then P.illegal = math.max(P.illegal, (it.time or 1) + 1) end
  if it.time and it.time > 0 then
    -- действие с удержанием времени (взлом, отравление, саботаж)
    local t = 0
    P.busy = { name = "use", anim = it.anim or "work" }
    P.model_yaw = U.yaw_to(P.body.position, it.pos)
    P.busy.step = function(dt)
      t = t + dt
      UI.set_prompt(string.format("%s  %d%%", it.text, math.floor(t / it.time * 100)))
      if it.illegal then P.illegal = 1 end
      if t >= it.time then
        P.busy = nil
        it.act(it)
      end
    end
  else
    it.act(it)
  end
end

function P.change_clothes(npc)
  local t = 0
  P.busy = { name = "change", anim = "crouch" }
  P.busy.step = function(dt)
    t = t + dt
    P.illegal = 1
    UI.set_prompt("Переодевание…")
    if t >= 1.6 then
      P.busy = nil
      local old_char, old_role, old_name = P.outfit, P.disguise_role, P.disguise_name
      P.set_disguise(npc.char, npc.outfit_role, npc.disguise_name)
      npc:take_clothes(old_char)
    end
  end
end

function P.damage(amount, src)
  P.health = math.max(0, P.health - amount)
  UI.hp.value = P.health
  if P.health <= 0 and not P.dead then
    P.dead = true
    G.emit("player_dead", src)
  end
end

-- ===================================================================== камера
function P.update_camera(dt)
  local target_d = P.aiming and 1.25 or (P.crouch and 2.1 or 2.8)
  P.cam_dist = P.cam_dist + (target_d - P.cam_dist) * (1 - math.exp(-dt * 8))
  local pivot = P.body.position + Vector3(0, P.crouch and 1.15 or 1.6, 0)
  local f = U.forward(P.yaw)
  local right = Vector3(-f.z, 0, f.x)
  local shoulder = P.aiming and 0.5 or 0.38
  local cp, sp = math.cos(P.pitch), math.sin(P.pitch)
  local back = Vector3(-f.x * cp, -sp, -f.z * cp)
  local desired = pivot + right * shoulder + back * P.cam_dist
  local ex = { P.body }
  if P.drag and P.drag.body then ex[#ex + 1] = P.drag.body end
  local hit = Physics.raycast(pivot + right * 0.1, desired, ex)
  if hit then desired = hit.position + (pivot - hit.position):normalized() * 0.18 end
  local cur = P.cam.position
  local k = 1 - math.exp(-dt * 25)
  P.cam.position = cur + (desired - cur) * k
  local look = pivot + right * shoulder + Vector3(-f.x * cp, sp, -f.z * cp) * 6
  P.cam:look_at(look, Vector3.UP)
  P.cam.fov = P.aiming and 48 or 62
end

return P
