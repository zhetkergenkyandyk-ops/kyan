-- НПС: распорядок дня, восприятие (зрение, слух), подозрение, реакции, бой, тела.
local G = require("res://scripts/core/G.lua")
local U = require("res://scripts/core/util.lua")
local Human = require("res://scripts/core/human.lua")
local UI = require("res://scripts/core/ui.lua")

local NPC = {}
NPC.__index = NPC

local by_body = setmetatable({}, { __mode = "k" })
function G.npc_of(node)
  if not node then return nil end
  local n = by_body[node]
  if n then return n end
  local p = node.get_parent and node:get_parent()
  if p then return by_body[p] end
  return nil
end

-- характеры: как быстро замечают, как реагируют
NPC.TRAITS = {
  bditelny  = { sight = 1.35, hear = 1.2, courage = 1.0, label = "бдительный" },
  lenivy    = { sight = 0.65, hear = 0.7, courage = 0.8, label = "ленивый" },
  nervny    = { sight = 1.1, hear = 1.4, courage = 0.4, label = "нервный" },
  p_yany    = { sight = 0.5, hear = 0.6, courage = 1.2, label = "подвыпивший" },
  boltun    = { sight = 0.8, hear = 0.9, courage = 0.7, label = "болтливый" },
  hrabry    = { sight = 1.0, hear = 1.0, courage = 1.6, label = "храбрый" },
  lyubopyt  = { sight = 1.0, hear = 1.3, courage = 0.9, label = "любопытный", curious = true },
  vazhny    = { sight = 0.9, hear = 0.8, courage = 0.6, label = "надменный" },
  obychny   = { sight = 1.0, hear = 1.0, courage = 1.0, label = "обычный" },
}

-- def: {name, char, role, pos, yaw, routine, trait, guard, enforcer, target, disguise, outfit_role, bio, armed}
function NPC.new(world, def)
  local self = setmetatable({}, NPC)
  self.def = def
  self.id = def.id or def.name
  self.name = def.name or "Гость"
  self.char = def.char
  self.role = def.role or "guest"
  self.outfit_role = def.outfit_role
  self.disguise_name = def.disguise or def.name
  self.trait = NPC.TRAITS[def.trait or "obychny"] or NPC.TRAITS.obychny
  self.guard = def.guard
  self.armed = def.armed or def.guard
  self.enforcer = def.enforcer
  self.target = def.target
  self.bio = def.bio
  self.state = "routine"
  self.meter = 0
  self.alert = 0
  self.hp = def.hp or 100
  self.routine = def.routine or { { "idle" } }
  self.ri = 1
  self.wait_t = 0
  self.path = nil
  self.speed_walk = def.speed or (1.2 + math.random() * 0.25)
  self.yaw = def.yaw or 0
  self.body = CharacterBody3D.new()
  self.body.name = def.id or "НПС"
  self.body.position = def.pos
  world:add_child(self.body)
  self.shape = CollisionShape3D.new()
  self.shape.shape = 2
  self.shape.radius = 0.3
  self.shape.height = 1.8
  self.shape.position = Vector3(0, 0.9, 0)
  self.body:add_child(self.shape)
  self.model = Human.new(self.body, self.char)
  self.height = self.model.height or 1.75
  self.model.root.rotation = Vector3(0, self.yaw, 0)
  if self.armed then
    local gun = Node3D.new()
    local m = MeshInstance3D.new()
    m.mesh = 9
    m.mesh_file = "res://assets/models/service_pistol/service_pistol.gltf"
    m.rotation = Vector3(0, math.pi * 0.5, -math.pi * 0.5)
    gun:add_child(m)
    self.model:hold("R", gun, Vector3(0, -0.09, -0.02))
    gun.visible = false
    self.gun = gun
  end
  if def.hold then def.hold(self) end
  by_body[self.body] = self
  self.perc_t = math.random() * 0.2
  self.anim = def.anim or "idle"
  G.npcs[#G.npcs + 1] = self
  return self
end

function NPC:pos() return self.body.position end
function NPC:eye() return self.body.position + Vector3(0, self.height * 0.93, 0) end

function NPC:say(text, dur, force)
  local p = G.player
  if not p or not p.body then return end
  local d = self:pos():distance_to(p.pos())
  if force or d < 9 then
    UI.say(self.name, text, dur, false)
    require("res://scripts/core/voice.lua").npc(self, text)
  end
end

-- ===================================================================== движение
function NPC:go_to(pos, run)
  self.path = G.nav and G.nav:path(self:pos(), pos) or { pos }
  self.pi = 1
  self.run = run
end

function NPC:follow_path(dt)
  if not self.path then return true end
  local tgt = self.path[self.pi]
  if not tgt then self.path = nil return true end
  local p = self:pos()
  local d = U.dist2d(p, tgt)
  if d < (self.pi == #self.path and 0.35 or 0.7) then
    self.pi = self.pi + 1
    if self.pi > #self.path then self.path = nil return true end
    tgt = self.path[self.pi]
  end
  local dir = U.flat(tgt - p)
  if dir:length() > 0.01 then dir = dir:normalized() end
  local sp = self.run and 4.2 or self.speed_walk
  self.yaw = U.approach_angle(self.yaw, math.atan(-dir.x, -dir.z), dt * 7)
  local v = self.body.velocity
  self.body.velocity = Vector3(dir.x * sp, self.body:is_on_floor() and -0.5 or v.y - 9.8 * dt, dir.z * sp)
  self.body:move_and_slide()
  self.cur_speed = sp
  -- застрял — пропускаем точку
  self.stuck = (self.stuck or 0) + dt
  if self.last_p and self.last_p:distance_to(p) > 0.05 * sp then self.stuck = 0 end
  self.last_p = p
  if self.stuck > 2.5 then self.pi = self.pi + 1; self.stuck = 0 end
  return false
end

function NPC:face(pos, dt)
  local want = U.yaw_to(self:pos(), pos)
  self.yaw = U.approach_angle(self.yaw, want, (dt or 0.016) * 5)
end

function NPC:stand(dt)
  self.body.velocity = Vector3(0, self.body:is_on_floor() and -0.5 or self.body.velocity.y - 9.8 * dt, 0)
  self.body:move_and_slide()
  self.cur_speed = 0
end

-- ===================================================================== распорядок
-- шаги: {"go", Vector3|"имя_точки", anim?}, {"wait", сек, anim}, {"face", yaw},
--       {"chat", partner_id, lines={{кто, текст},...}}, {"call", fn}, {"loop"}, {"stay", anim}
function NPC:routine_step(dt)
  local st = self.routine[self.ri]
  if not st then self.ri = 1 return end
  local kind = st[1]
  if kind == "go" then
    if not self.step_started then
      local p = st[2]
      if type(p) == "string" then p = G.points[p] end
      self:go_to(p, st.run)
      self.step_started = true
    end
    self.anim = st.anim_walk or "walk"
    if self:follow_path(dt) then self:next_step() end
  elseif kind == "wait" or kind == "stay" then
    self:stand(dt)
    self.anim = st[3] or st.anim or "idle"
    if st.yaw then self.yaw = U.approach_angle(self.yaw, st.yaw, dt * 4) end
    if st.look and G.points[st.look] then self:face(G.points[st.look], dt) end
    if kind == "wait" then
      self.wait_t = self.wait_t + dt
      if self.wait_t >= st[2] then self:next_step() end
    end
  elseif kind == "chat" then
    self:stand(dt)
    local partner = G.npc_by_id and G.npc_by_id[st[2]]
    if partner and not partner.down then self:face(partner:pos(), dt) end
    self.chat_t = (self.chat_t or 0) + dt
    local lines = st.lines
    local per = st.per or 4.2
    local idx = math.floor(self.chat_t / per) + 1
    if idx ~= self.chat_idx then
      self.chat_idx = idx
      local ln = lines[idx]
      if ln then
        local who = (ln[1] == 1) and self or partner
        if who and not who.down then
          who:say(ln[2], per - 0.3)
          if who == self then self.anim = "talk" else self.anim = "listen" end
          if partner and not partner.down then partner.anim_override = (who == partner) and "talk" or "listen" end
          if ln.event then G.emit(ln.event, self) end
        end
      end
    end
    if idx > #lines + (st.pause or 2) then
      self.chat_t = 0
      self.chat_idx = nil
      if partner then partner.anim_override = nil end
      self:next_step()
    end
  elseif kind == "follow" then
    -- телохранитель: держится рядом с подопечным
    local boss = G.npc_by_id and G.npc_by_id[st[2]]
    if not boss or boss.down then self:stand(dt) self.anim = "guard" return end
    local bp = boss:pos()
    local off = U.forward(boss.yaw + (st.side or 2.4)) * (st.dist or 1.8)
    local want = bp + off
    if self:pos():distance_to(want) > 1.2 then
      if not self.path or (self.follow_t or 0) <= 0 then
        self:go_to(want, self:pos():distance_to(want) > 6)
        self.follow_t = 1.0
      end
      self.follow_t = (self.follow_t or 0) - dt
      self.anim = "walk"
      self:follow_path(dt)
    else
      self.path = nil
      self:stand(dt)
      self:face(bp + U.forward(boss.yaw) * 4, dt)
      self.anim = "guard"
    end
  elseif kind == "face" then
    self.yaw = st[2]
    self:next_step()
  elseif kind == "call" then
    st[2](self)
    self:next_step()
  elseif kind == "idle" then
    self:stand(dt)
    self.anim = st[2] or self.def.anim or "idle"
  elseif kind == "loop" then
    self.ri = st[2] or 1
    self.step_started = false
    self.wait_t = 0
  else
    self:next_step()
  end
end

function NPC:next_step()
  self.ri = self.ri + 1
  if self.ri > #self.routine then self.ri = 1 end
  self.step_started = false
  self.wait_t = 0
end

-- заменить распорядок (сценарии уровня)
function NPC:set_routine(r, keep_state)
  self.routine = r
  self.ri = 1
  self.step_started = false
  self.wait_t = 0
  self.path = nil
  if not keep_state then self.state = "routine" end
end

-- ===================================================================== восприятие
local function player_allowed(self, P)
  -- можно ли игроку находиться здесь в текущем облике
  local pp = P.pos()
  for _, z in ipairs(G.zones) do
    if U.in_box(pp, z.box) then
      if z.hostile then return false, z end
      if not U.contains(z.allowed, P.disguise_role) then return false, z end
    end
  end
  return true
end
NPC.player_allowed = player_allowed

function NPC:can_see(point, range)
  local eye = self:eye()
  local to = point - eye
  local d = to:length()
  if d > range then return false end
  local f = U.forward(self.yaw)
  local fl = U.flat(to)
  if fl:length() > 0.3 then
    local cosang = fl:normalized():dot(f)
    -- центральное зрение 120°, периферия до 160° на близкой дистанции
    if cosang < 0.5 and not (d < 4 and cosang > -0.17) then return false end
  end
  if G.smoke_blocks and G.smoke_blocks(eye, point) then return false end
  local ex = { self.body }
  if G.player and G.player.body then ex[#ex + 1] = G.player.body end
  if G.player and G.player.drag and G.player.drag.body then ex[#ex + 1] = G.player.drag.body end
  local hit = Physics.raycast(eye, point, ex)
  if hit then
    local n = G.npc_of(hit.collider)
    if not n then return false end
  end
  return true, d
end

function NPC:perceive(dt)
  local P = G.player
  if not P or not P.body or P.dead then return end
  local range = 24 * self.trait.sight * (G.level and G.level.sight or 1)
  local seen, d = self:can_see(P.head(), range)
  if not seen and not P.crouch then seen, d = self:can_see(P.chest(), range) end
  self.sees_player = seen
  if seen then
    self.last_seen = P.pos()
    local rate = 0
    local closeness = U.clamp(1.6 - d / 12, 0.35, 1.6)
    local allowed, zone = player_allowed(self, P)
    local compromised = P.compromised[P.disguise_role]
    if P.illegal > 0 then
      rate = 3.5
      self.saw_illegal = true
    elseif P.aiming then
      rate = 6
      self.saw_illegal = true
    elseif compromised and (self.guard or self.role == compromised) then
      rate = 1.5
      self.saw_illegal = true
    elseif not allowed then
      if self.guard then rate = 1.0
      elseif self.role == "staff" or self.role == "waiter" or self.role == "security" then rate = 0.45
      elseif zone and zone.public == false then rate = 0.25 end
      self.saw_trespass = true
    elseif self.enforcer and self.enforcer[P.disguise_role] and d < 9 then
      rate = 0.55 + (9 - d) * 0.08
      self.saw_enforce = true
    elseif P.speed > 3.6 and d < 10 then
      rate = 0.25
    elseif P.crouch and d < 6 and (self.guard) then
      rate = 0.3
    end
    rate = rate * closeness * self.trait.sight
    if P.crowd and P.crowd > 0 and not P.illegal then rate = rate * 0.4 end
    if rate > 0 then
      self.meter = math.min(1.2, self.meter + rate * dt)
    else
      self.meter = math.max(0, self.meter - dt * 0.25)
    end
  else
    self.meter = math.max(0, self.meter - dt * 0.18)
  end
  -- тела
  if not self.body_seen then
    for _, n in ipairs(G.npcs) do
      if n ~= self and n.down and not n.hidden and not n.found_by then
        local bp = n:pos() + Vector3(0, 0.3, 0)
        if self:pos():distance_to(bp) < 16 and self:can_see(bp, 16) then
          self:found_body(n)
          break
        end
      end
    end
  end
end

-- шум: kind — coin, run, fight, shot_silenced, shot, impact, alarm, radio, glass
function NPC:hear(pos, radius, kind)
  if self.down or self.state == "combat" or self.state == "flee" then return end
  local d = self:pos():distance_to(pos)
  if d > radius * self.trait.hear then return end
  if kind == "run" then
    if d < 4 and self.guard then self.meter = math.min(1, self.meter + 0.08) end
    return
  end
  if kind == "shot" or kind == "fight" or kind == "scream" then
    if self.guard then
      self:investigate(pos, true, "Что это было?!")
    elseif self.trait.courage < 1.3 then
      self:flee(pos)
    end
    return
  end
  -- монета, шорох, стекло — любопытство
  if self.state == "routine" or self.state == "investigate" then
    if self.role ~= "target" or self.trait.curious then
      self:investigate(pos, false, U.choice({ "Хм? Что это?", "Кто здесь?", "Показалось?..", "Что там упало?" }))
    elseif self.target then
      self:say(U.choice({ "Кто-нибудь, посмотрите, что там!", "Охрана? Что за шум?" }))
    end
  end
end

-- ===================================================================== реакции
function NPC:investigate(pos, urgent, line)
  if self.down or self.state == "combat" then return end
  if self.state ~= "investigate" then
    self.prev_state = "routine"
  end
  self.state = "investigate"
  self.inv_pos = pos
  self.inv_t = 0
  self.inv_phase = "go"
  if line then self:say(line) end
  self:go_to(pos, urgent)
end

function NPC:found_body(n)
  n.found_by = self
  self.body_seen = n
  self:say(U.choice({ "О боже! Тело!", "Здесь человек! Он не дышит!", "Охрана! Сюда, быстро!", "Чёрт… Он лежит без сознания!" }), 3, true)
  G.emit("body_found", n, self)
  if self.guard then
    self:investigate(n:pos(), true)
    self.search_t = 40
    G.raise_alert(n:pos(), "body")
  else
    self:flee(n:pos(), true)
  end
end

function NPC:flee(from, report)
  if self.down or self.state == "flee" then return end
  self.state = "flee"
  self.flee_from = from
  self.report = report ~= false
  self:say(U.choice({ "Помогите!", "Он вооружён! Бегите!", "Охрана!!!", "Нет-нет-нет!" }), 2)
  -- бежим к ближайшему охраннику или выходу
  local best, bd = nil, 1e9
  for _, g in ipairs(G.npcs) do
    if g.guard and not g.down then
      local d = g:pos():distance_to(self:pos())
      if d < bd then best, bd = g, d end
    end
  end
  self.flee_to = best
  local target = best and best:pos() or (G.points.exit or self:pos())
  self:go_to(target, true)
end

function NPC:spotted()
  -- шкала заполнена
  local P = G.player
  if self.guard then
    if self.saw_illegal or P.compromised[P.disguise_role] then
      self:enter_combat()
    elseif self.saw_trespass then
      if not self.warned then
        self.warned = true
        self.warn_t = 6
        self:say(U.choice({ "Эй! Вам сюда нельзя. Покиньте помещение!", "Стоять. Это закрытая зона. На выход!", "Вы заблудились? Разворачивайтесь, сэр." }), 3, true)
        self.state = "warn"
      end
    elseif self.saw_enforce then
      self:say(U.choice({ "Подожди… Я тебя не знаю. Ты из какой смены?", "Эй, ты! Покажи пропуск. Что-то я тебя не помню." }), 3, true)
      P.compromised[P.disguise_role] = self.role
      UI.notify("Маскировка раскрыта: " .. P.disguise_name)
      self:enter_combat()
    else
      self.meter = 0.6
      self:investigate(P.pos(), false, "Эй, вы! Подойдите-ка.")
    end
  else
    if self.saw_illegal then
      self:flee(P.pos(), true)
      P.compromised[P.disguise_role] = self.role
      G.emit("witness", self)
    elseif self.saw_trespass or self.saw_enforce then
      self.state = "report"
      self:say(U.choice({ "Я позову охрану…", "Посторонний! Где охрана?", "Подозрительный тип… Надо сказать охране." }), 3)
      self.flee_to = nil
      self:flee(P.pos(), true)
      self.state = "report"
    else
      self.meter = 0.5
    end
  end
  self.saw_illegal, self.saw_trespass, self.saw_enforce = false, false, false
end

function NPC:enter_combat()
  if self.down then return end
  if not self.armed then self:flee(G.player.pos(), true) return end
  if self.state ~= "combat" then
    self:say(U.choice({ "Стоять! Руки вверх!", "Он вооружён! Огонь!", "Нарушитель! Открываю огонь!", "Вот он! Взять его!" }), 2.5, true)
    G.emit("combat", self)
  end
  self.state = "combat"
  self.fire_t = 0.8 + math.random() * 0.6
  self.lost_t = 0
  if self.gun then self.gun.visible = true end
  G.raise_alert(G.player.pos(), "combat")
end

function NPC:combat(dt)
  local P = G.player
  if P.dead then self.state = "search" self.search_t = 10 return end
  local pp = P.pos()
  if self.sees_player then
    self.lost_t = 0
    self.last_seen = pp
    self:face(pp, dt * 2)
    local d = self:pos():distance_to(pp)
    if d > 14 then
      self.path = nil
      self:go_to(pp, true)
      self:follow_path(dt)
      self.anim = "aim_walk"
    else
      self:stand(dt)
      self.anim = "aim"
    end
    self.fire_t = self.fire_t - dt
    if self.fire_t <= 0 then
      self.fire_t = 0.9 + math.random() * 0.9
      local hitc = U.clamp(0.75 - d * 0.025 - P.speed * 0.06 - (P.crouch and 0.1 or 0), 0.12, 0.8)
      G.noise(self:pos(), 35, "shot")
      if math.random() < hitc then P.damage(10 + math.random() * 8, self.name) end
      G.emit("guard_shot", self)
    end
  else
    self.lost_t = self.lost_t + dt
    if self.last_seen and (not self.path) then self:go_to(self.last_seen, true) end
    if self:follow_path(dt) then self:stand(dt) end
    self.anim = self.path and "aim_walk" or "aim"
    if self.lost_t > 9 then
      self.state = "search"
      self.search_t = 30
      self:say(U.choice({ "Потерял его. Прочёсываем этаж!", "Куда он делся?.. Ищите!", "Цель вне видимости. Продолжаю поиск." }), 3, true)
    end
  end
end

function NPC:search(dt)
  self.search_t = (self.search_t or 20) - dt
  if not self.path then
    local base = self.last_seen or self:pos()
    local r = Vector3(math.random() * 10 - 5, 0, math.random() * 10 - 5)
    self:go_to(base + r, false)
    self.look_t = 2 + math.random() * 2
  end
  if self:follow_path(dt) then
    self:stand(dt)
    self.look_t = (self.look_t or 0) - dt
    self.yaw = self.yaw + dt * 1.2
    if self.look_t <= 0 then self.path = nil end
  end
  self.anim = self.armed and (self.path and "aim_walk" or "aim") or (self.path and "walk" or "idle")
  if self.search_t <= 0 then
    self.state = "routine"
    self.step_started = false
    if self.gun then self.gun.visible = false end
    self.meter = 0
    self:say(U.choice({ "Чисто. Возвращаюсь на пост.", "Никого. Но я начеку.", "Ладно… Отбой." }))
  end
end

-- ===================================================================== урон и тела
function NPC:grabbed()
  self.state = "grabbed"
  self.path = nil
end

function NPC:make_body(lethal, how)
  self.down = true
  self.dead = lethal
  self.how = how
  self.state = "down"
  self.meter = 0
  self.shape.disabled = true
  if self.gun then self.gun.visible = false end
  self.body.velocity = Vector3.ZERO
  self.anim = "dead"
  self.model.blend_rate = 7
end

function NPC:knockout(lethal, how)
  self:make_body(lethal, how)
  G.emit(lethal and "kill" or "knockout", self, how or "melee")
end

function NPC:shot(headshot, pos)
  if self.down then return end
  self.hp = self.hp - (headshot and 200 or 60)
  if self.hp <= 0 then
    self:make_body(true, "shot")
    G.emit("kill", self, "shot")
    -- свидетели слышат падение
    G.noise(self:pos(), 5, "fight")
  else
    self:say("А-а-а!", 1.5, true)
    if self.armed then self:enter_combat() else self:flee(pos, true) end
  end
end

-- несчастный случай / отравление / сценарная смерть
function NPC:die(how)
  if self.down then return end
  self:make_body(true, how or "accident")
  G.emit("kill", self, how or "accident")
end

function NPC:start_drag()
  self.dragged = true
  self.anim = "dragged"
end

function NPC:drag_to(pos, yaw)
  self.body.position = Vector3(pos.x, pos.y, pos.z)
  self.yaw = yaw + math.pi
end

function NPC:drop()
  self.dragged = false
  self.anim = "dead"
end

function NPC:hide_in(container)
  self.hidden = true
  self.dragged = false
  self.body.visible = false
  self.body.position = container.pos + Vector3(0, -20, 0)
end

function NPC:take_clothes(new_char)
  local old = self.char
  self.char = new_char
  self.model:set_outfit(new_char, old)
  local role, name = self.outfit_role, self.disguise_name
  self.outfit_role = G.player and G.player.prev_role or "agent"
  self.disguise_name = "Костюм агента"
end

-- ===================================================================== кадр
function NPC:update(dt, cam_pos)
  if self.down then
    self:stand(dt)
    self.model:update(dt, self.dragged and "dragged" or "dead", 0)
    self.model.root.rotation = Vector3(0, self.yaw, 0)
    return
  end
  if self.state == "grabbed" then
    self:stand(dt)
    self.model:update(dt, "cower", 0)
    self.model.root.rotation = Vector3(0, self.yaw, 0)
    return
  end
  self.perc_t = self.perc_t - dt
  if self.perc_t <= 0 then
    local pd = 0.12
    self.perc_t = pd
    if self.state ~= "flee" and self.state ~= "scripted" then self:perceive(pd) end
    if self.meter >= 1 and self.state ~= "combat" and self.state ~= "flee" and self.state ~= "report" then
      self:spotted()
    end
  end
  local st = self.state
  self.cur_speed = 0
  if st == "routine" then
    self:routine_step(dt)
    -- лёгкое подозрение: смотрит на игрока
    if self.meter > 0.15 and G.player then
      self:face(G.player.pos(), dt)
      self.anim = (self.anim == "walk") and "walk" or "idle"
      if self.meter > 0.35 and not self.path then
        self:stand(dt)
      end
    end
  elseif st == "warn" then
    self.warn_t = self.warn_t - dt
    self:stand(dt)
    self:face(G.player.pos(), dt)
    self.anim = "guard"
    local ok = player_allowed(self, G.player)
    if ok then
      self.state = "routine"
      self.warned = false
      self.meter = 0
    elseif self.warn_t <= 0 and self.sees_player then
      G.player.compromised[G.player.disguise_role] = "trespass"
      self:enter_combat()
    elseif self.warn_t <= 0 then
      self.state = "routine"
      self.warned = false
    end
  elseif st == "investigate" then
    self.inv_t = self.inv_t + dt
    if self.inv_phase == "go" then
      self.anim = self.run and "run" or "walk"
      if self:follow_path(dt) or self.inv_t > 25 then
        self.inv_phase = "look"
        self.look_t = 4 + math.random() * 2
      end
    else
      self:stand(dt)
      self.anim = "idle"
      self.yaw = self.yaw + math.sin(self.inv_t * 1.3) * dt * 1.4
      self.look_t = self.look_t - dt
      if self.look_t <= 0 then
        if self.search_t and self.search_t > 0 then
          self.state = "search"
        else
          self.state = "routine"
          self.step_started = false
          self.meter = 0
          self:say(U.choice({ "Ничего… Показалось.", "Странно. Ладно.", "Наверное, сквозняк." }))
        end
      end
    end
  elseif st == "flee" or st == "report" then
    self.anim = "run"
    local arrived = self:follow_path(dt)
    if arrived then
      self:stand(dt)
      self.anim = "talk"
      if self.report and self.flee_to and not self.flee_to.down then
        local g = self.flee_to
        self:say("Там! Там подозрительный человек!", 2.5)
        g:investigate(self.flee_from or self:pos(), true, "Понял. Иду проверить.")
        g.search_t = 25
        if G.player and G.player.compromised[G.player.disguise_role] then g.saw_illegal = true end
        self.report = false
      end
      self.calm_t = (self.calm_t or 0) + dt
      if self.calm_t > 12 then
        self.calm_t = 0
        self.state = "routine"
        self.step_started = false
        self.meter = 0
      else
        self.anim = "cower"
      end
    end
  elseif st == "combat" then
    self:combat(dt)
  elseif st == "search" then
    self:search(dt)
  elseif st == "scripted" then
    if self.script_fn then self.script_fn(self, dt) else self:stand(dt) end
  end
  local anim = self.anim_override or self.anim
  local dist = cam_pos and cam_pos:distance_to(self:pos()) or 0
  self.model:update(dt, anim, self.cur_speed or 0, dist)
  self.model.root.rotation = Vector3(0, self.yaw, 0)
end

return NPC
