-- поведение всех пятидесяти аномалий
local U = require("scripts/util")
local A = require("scripts/audio")
local DB = require("data/monsters")
local WP = require("data/weapons")

local Mon = {}
Mon.__index = Mon
local AI = {}   -- особенности по id: init, think, flash, hit, die

local VOICES = { "growl", "moan", "whisper", "roar", "cry", "laugh_low" }

local function model_path(id) return "res://assets/monsters/" .. id .. ".glb" end

local function make_model(id, parent)
  local m = Node.new("MeshInstance3D")
  m.mesh = 9
  m.mesh_file = model_path(id)
  m.animation = "idle"
  m.animation_autoplay = true
  parent:add_child(m)
  return m
end

------------------------------------------------------------------ создание
function Mon.spawn(G, id, pos, opts)
  local d = DB[id]
  local self = setmetatable({
    G = G, d = d, id = id, hp = d.hp, max_hp = d.hp, state = "idle", held = 0, stun = 0, flee = 0, rage = 0,
    cd = 2.0, t = 0, st = 0, seen_t = 0, unseen_t = 0, alert = 0, voice_t = 2 + math.random() * 5,
    fly_y = (d.move == "fly") and 0.35 or 0, anim_name = "", used = {}, speed_k = 1,
  }, Mon)
  self.body = Node.new("CharacterBody3D")
  self.body.position = Vector3(pos.x, self.fly_y, pos.z)
  G.root:add_child(self.body)
  self.shape = Node.new("CollisionShape3D")
  self.shape.shape = 2
  self.shape.radius = 0.3
  self.shape.height = U.clamp(d.h, 0.8, 1.8)
  self.shape.position = Vector3(0, U.clamp(d.h, 0.8, 1.8) / 2 + 0.02, 0)
  self.body:add_child(self.shape)
  self.model = make_model(id, self.body)
  self.home = Vector3(pos.x, 0, pos.z)
  self.summoned = opts and opts.summoned
  local ai = AI[id]
  if ai and ai.init then ai.init(self) end
  return self
end

function Mon:remove()
  if self.gone then return end
  self.gone = true
  for _, n in ipairs(self.extra or {}) do
    if is_instance_valid(n) then n:queue_free() end
  end
  self.body:queue_free()
end

function Mon:own(node)
  self.extra = self.extra or {}
  self.extra[#self.extra + 1] = node
  return node
end

function Mon:pos() return self.body.global_position end
function Mon:set_pos(p) self.body.global_position = Vector3(p.x, p.y or self.fly_y, p.z) end
function Mon:height()
  if self.d.move == "crawl" then return 0.9 end
  return self.d.h
end
function Mon:chest()
  local p = self:pos()
  return Vector3(p.x, p.y + self:height() * 0.68, p.z)
end
function Mon:head()
  local p = self:pos()
  return Vector3(p.x, p.y + self:height() * 0.9, p.z)
end
function Mon:alive() return self.state ~= "dead" and not self.gone end
function Mon:dist() return U.fdist(self:pos(), self.G.player_pos()) end

function Mon:anim(name, loop, speed)
  if self.anim_name == name then
    if speed then self.model.animation_speed = speed end
    return
  end
  self.anim_name = name
  self.model.animation_loop = loop ~= false
  self.model.animation_speed = speed or 1
  self.model.animation = name
end

function Mon:say(sound, vol, pitch)
  A.at(sound, self:chest(), vol or 2, pitch or (1.6 - math.min(self.d.h, 3) * 0.3), 30)
end

function Mon:face(target, dt, rate)
  local dir, l = U.fdir(self:pos(), target)
  if l < 0.05 then return end
  local r = self.body.rotation
  local yaw = U.yaw_to(dir)
  self.body.rotation = Vector3(0, dt and lerp_angle(r.y, yaw, math.min(1, dt * (rate or 8))) or yaw, 0)
end

function Mon:forward() return U.forward(self.body.rotation.y) end

-- идти к точке; возвращает расстояние
function Mon:go(target, speed, dt, direct)
  local p = self:pos()
  local way = direct and target or self.G.world.path(p, target)
  local dir = U.fdir(p, way)
  speed = speed * self.speed_k * (self.rage > 0 and 1.5 or 1)
  local vy = 0
  if self.d.move == "fly" then vy = (self.fly_y - p.y) * 4 elseif p.y > 0.01 then vy = -6 end
  self.body.velocity = Vector3(dir.x * speed, vy, dir.z * speed)
  self.body:move_and_slide()
  local np = self:pos()
  if self.d.move ~= "fly" and np.y ~= 0 then self.body.global_position = Vector3(np.x, 0, np.z) end
  -- застрял — шаг вбок
  self.stuck = (U.fdist(np, p) < speed * dt * 0.25) and ((self.stuck or 0) + dt) or 0
  if self.stuck > 0.5 then
    self.stuck = 0.2
    local side = math.random() < 0.5 and -1 or 1
    self.body.velocity = Vector3(-dir.z * side * speed * 3, 0, dir.x * side * speed * 3)
    self.body:move_and_slide()
  end
  self:face(way, dt)
  self:anim(speed > 3.4 and "run" or "walk", true, U.clamp(speed / (speed > 3.4 and 4.2 or 2.0), 0.6, 2.2))
  return U.fdist(self:pos(), target)
end

function Mon:idle_anim() self:anim("idle") end
function Mon:stop(anim)
  self.body.velocity = Vector3(0, 0, 0)
  self:anim(anim or "idle")
end

function Mon:wander(dt)
  self.wt = (self.wt or 0) - dt
  if self.wt <= 0 then
    self.wt = 3 + math.random() * 5
    local a = math.random() * 6.283
    self.wp = math.random() < 0.4 and U.pick(self.G.world.spawns) or Vector3(self.home.x + math.cos(a) * 3, 0, self.home.z + math.sin(a) * 3)
    if math.random() < 0.3 then self.wp = nil end
  end
  if self.wp and U.fdist(self:pos(), self.wp) > 0.6 then self:go(self.wp, self.d.spd * 0.4, dt) else self:stop() end
end

function Mon:observed() return self.G.observed(self) end
function Mon:los() return self.G.los(self:chest(), self.G.player_eye()) end

function Mon:melee(dmg, reach, delay)
  self.state = "attack"
  self.st = 0
  self.strike = { at = delay or 0.45, dmg = dmg or self.d.dmg, reach = reach or 1.9 }
  self.anim_name = ""
  self:anim("attack", false)
  self:say(U.pick({ "growl", "screech", "roar" }), 0)
end

-- обычная охота: подойти и ударить
function Mon:chase(dt, speed, reach)
  local P = self.G.player_pos()
  local dist = self:dist()
  if dist < (reach or 1.35) then
    self:face(P, dt, 10)
    if self.cd <= 0 then self:melee() else self:stop() end
  else
    self:go(P, speed or self.d.spd, dt, dist < 3 and self:los())
  end
  return dist
end

function Mon:teleport(p, sound)
  self.body.global_position = Vector3(p.x, self.fly_y, p.z)
  self:face(self.G.player_pos())
  if sound then self:say(sound, 4) end
end

-- точка позади игрока, если там свободно
function Mon:behind_player(dist)
  local G = self.G
  local eye = G.player_eye()
  local f = U.forward(G.player_yaw())
  local to = eye - f * dist
  if G.los(eye, to) then return Vector3(to.x, 0, to.z) end
end

------------------------------------------------------------------ получение урона
function Mon:die()
  if self.state == "dead" then return end
  self.state = "dead"
  self.st = 0
  self.hp = 0
  self.model.visible = true
  self.anim_name = ""
  self:anim("death", false)
  self.body.velocity = Vector3(0, 0, 0)
  self.shape.disabled = true
  local p = self:pos()
  self.body.global_position = Vector3(p.x, 0, p.z)
  self:say("moan", 4)
  A.at("banish", self:chest(), 2)
  self.G.blood_pool(p, 1.8)
  local ai = AI[self.id]
  if ai and ai.die then ai.die(self) end
  self.G.on_monster_dead(self)
end

function Mon:damage(n)
  if not self:alive() then return end
  self.hp = self.hp - n
  if self.hp <= 0 then self:die() end
end

function Mon:hold(sec, label)
  self.held = math.max(self.held, sec)
  self.strike = nil
  self.state = "held"
  self.anim_name = ""
  self:anim("special", true, 0.5)
  self.G.toast((label or "Держит!") .. "  " .. self.d.name, Color(0.6, 0.85, 1, 1))
end

function Mon:effect(kind, sec)
  if kind == "hold" then self:hold(sec)
  elseif kind == "stun" then
    self.stun = math.max(self.stun, sec * 0.6)
    self.strike = nil
    self.anim_name = ""
    self:anim("hit", true, 0.6)
    self.G.toast("Оглушён!", Color(1, 0.9, 0.5, 1))
  elseif kind == "repel" then
    self.flee = math.max(self.flee, 7)
    self.strike = nil
    self.G.toast("Отступает!", Color(0.7, 1, 0.7, 1))
  elseif kind == "kill" then
    self.G.toast("Изгнан!", Color(1, 0.8, 0.3, 1))
    self:die()
  end
end

-- попадание оружием. power: доля урона (для лучей — урон за тик)
function Mon:apply(wid, power, quiet)
  if not self:alive() then return end
  local d, w, G = self.d, WP[wid], self.G
  local ai = AI[self.id]
  self.alert = 25
  if ai and ai.hit and ai.hit(self, wid) then return end
  if d.immune[wid] then
    if not quiet then G.toast(w.name .. " не действует!", Color(1, 0.5, 0.4, 1)) end
    return
  end
  if d.enrage and d.enrage[wid] then
    self.rage = 10
    if not quiet then
      G.toast("ЭТО ЕГО РАЗЪЯРИЛО!", Color(1, 0.3, 0.2, 1))
      self:say("roar", 6)
    end
    return
  end
  local effect = d.weak[wid]
  local dmg = w.dmg * (power or 1)

  if d.special == "angel" then
    if effect then
      if self.last_weapon == wid then
        if not quiet or self.held <= 0 then G.toast("Он уже выучил этот приём — смени оружие!", Color(1, 0.6, 0.2, 1)) end
        return
      end
      self.last_weapon = wid
      self:hold(4.5, "Клинок замер!")
      self:damage(math.max(dmg, 18))
    end
    return
  end
  if d.special == "head" then
    if not self.used[wid] then
      self.used[wid] = true
      self.n_used = (self.n_used or 0) + 1
      if self.n_used >= 3 then
        self:hold(12, "Все три головы скованы!")
        self:damage(self.max_hp * 0.4)
      else
        self:hold(1.5, "Голова " .. self.n_used .. " из 3!")
        self:damage(self.max_hp * 0.2)
      end
    elseif self.n_used >= 3 then
      self:damage(dmg)
    elseif not quiet then
      G.toast("Эта голова уже знает это оружие — нужно другое", Color(1, 0.6, 0.2, 1))
    end
    return
  end

  if effect == "hurt" then dmg = dmg * 3 end
  if self.held > 0 then dmg = dmg * (w.held_bonus or 1.3) end
  if not effect then
    dmg = dmg * 0.6
    if wid == "chalk" then self:hold(3.5) end
    if wid == "salt" then self.stun = math.max(self.stun, 0.8) end
    if w.kind == "gun" or w.kind == "melee" then
      self.stun = math.max(self.stun, 0.25)
    end
  elseif effect == "hurt" then
    if not quiet then G.toast("Слабое место!", Color(1, 0.75, 0.3, 1)) end
    if w.kind ~= "beam" then self.stun = math.max(self.stun, 0.8) end
  else
    self:effect(effect, w.hold and w.hold > 0 and w.hold or 5)
    if effect == "kill" then return end
  end
  if dmg > 0 then
    if (w.kind == "gun" or w.kind == "melee") then G.blood_burst(self:chest()) end
    self:damage(dmg)
    if self:alive() and not quiet and self.held <= 0 and self.stun > 0 then
      self.anim_name = ""
      self:anim("hit", false)
    end
  end
end

-- вспышка фотоаппарата
function Mon:flash(dist)
  if not self:alive() then return end
  self.alert = 25
  local ai = AI[self.id]
  if ai and ai.flash and ai.flash(self, dist) then return end
  if dist > 9 then return end
  if self.d.enrage and self.d.enrage.camera then self.rage = 8 return end
  local e = self.d.weak.camera
  if not e or (self.flash_cd or 0) > 0 then return end
  self.flash_cd = 6
  if e == "hurt" then
    self.G.toast("Вспышка жжёт!", Color(1, 0.75, 0.3, 1))
    self.stun = 1.2
    self:damage(30)
  else
    self:effect(e, 4)
  end
end

------------------------------------------------------------------ главный такт
function Mon:update(dt)
  if self.gone then return end
  local G = self.G
  self.t = self.t + dt
  self.st = self.st + dt
  self.cd = self.cd - dt
  self.flash_cd = (self.flash_cd or 0) - dt
  self.rage = self.rage - dt
  self.alert = self.alert - dt
  local ai = AI[self.id]

  if self.state == "dead" then
    if self.st > 9 then
      local k = 1 - (self.st - 9) / 2
      if k <= 0 then self:remove() return end
      self.model.scale = Vector3(1, k, 1)
    end
    return
  end

  if self.observed_cache == nil or math.floor(self.t * 12) ~= self.obs_tick then
    self.obs_tick = math.floor(self.t * 12)
    self.observed_cache = self:observed()
  end
  if self.observed_cache then self.seen_t = self.seen_t + dt self.unseen_t = 0
  else self.unseen_t = self.unseen_t + dt self.seen_t = 0 end

  if ai and ai.always then ai.always(self, dt) end

  self.voice_t = self.voice_t - dt
  if self.voice_t <= 0 then
    self.voice_t = 5 + math.random() * 8
    self:say(self.d.voice or VOICES[(#self.id % #VOICES) + 1], -2)
  end

  if self.held > 0 then
    self.held = self.held - dt
    self.state = "held"
    self.body.velocity = Vector3(0, 0, 0)
    if self.held <= 0 then self.state = "hunt" self.cd = 1.0 end
    return
  end
  if self.stun > 0 then
    self.stun = self.stun - dt
    self.body.velocity = Vector3(0, 0, 0)
    if self.stun <= 0 then self.state = "hunt" self.anim_name = "" end
    return
  end
  if self.flee > 0 then
    self.flee = self.flee - dt
    local away = U.fdir(G.player_pos(), self:pos())
    self:go(self:pos() + away * 4, self.d.spd * 1.3, dt, true)
    return
  end
  if self.lure then
    self.lure.t = self.lure.t - dt
    if self.lure.t <= 0 then self.lure = nil
    else
      if U.fdist(self:pos(), self.lure.pos) > 1.1 then self:go(self.lure.pos, self.d.spd * 0.8, dt)
      else self:face(self.lure.pos, dt) self:stop("special") end
      return
    end
  end

  if self.state == "attack" then
    self.body.velocity = Vector3(0, 0, 0)
    self:face(G.player_pos(), dt, 6)
    local s = self.strike
    if s and self.st >= s.at then
      self.strike = nil
      if self:dist() <= s.reach then
        G.hurt(s.dmg * (self.rage > 0 and 1.4 or 1), self)
        if ai and ai.landed then ai.landed(self) end
      end
    end
    if self.st > 1.1 then
      self.state = "hunt"
      self.cd = 1.4
      self.anim_name = ""
    end
    return
  end

  -- заметил ли игрока
  if self.alert <= 0 and self.st > 0.3 then
    local dist = self:dist()
    if dist < 4 or (dist < 16 and self:los()) then
      self.alert = 18
      if not self.greeted then
        self.greeted = true
        self:say(U.pick({ "screech", "growl", "whisper" }), 2)
        G.on_spotted(self)
      end
    end
  elseif self.alert > 0 and self.alert < 4 and self:dist() < 18 and self:los() then
    self.alert = 12
  end

  if ai and ai.think then
    if ai.think(self, dt) then return end
  end
  if self.alert > 0 then self:chase(dt) else self:wander(dt) end
end

-- множитель цены снимка и подпись «что на кадре»
function Mon:shot_bonus()
  local ai = AI[self.id]
  local k, label = 1, nil
  if self.state == "dead" then return 0.45, "тело" end
  if self.disguised then return 0.8, "маскировка" end
  if self.state == "attack" then k, label = 1.6, "в броске!"
  elseif self.acting then k, label = 1.6, self.acting
  elseif self.held > 0 then k, label = 1.15, "в оковах"
  elseif self.rage > 0 then k, label = 1.4, "в ярости" end
  if ai and ai.shot then
    local k2, l2 = ai.shot(self)
    if k2 then k = k * k2 label = l2 or label end
  end
  return k, label
end

------------------------------------------------------------------ 16 обычных
AI.kopirshik = {
  init = function(self)
    local loc = self.G.world.loc
    local name = U.pick(loc.props)
    local b = self.G.builder
    local w, h, d, s, miny = b.prop_size(name)
    if h > 2.2 or w > 2 or d > 2.2 then name = "wooden_crate_01" w, h, d, s, miny = b.prop_size(name) end
    local folder = (name == "balbal" or name:match("^grave")) and "models" or "props"
    local p = self:pos()
    local fake = b.model("res://assets/" .. folder .. "/" .. name .. ".glb", Vector3(p.x, -miny * 1.12, p.z), math.random() * 6, s * 1.12, self.G.root)
    fake.rotation = Vector3(0.05, math.random() * 6, 0.09)
    self.fake = self:own(fake)
    self.fake_h = h
    self.model.visible = false
    self.disguised = true
  end,
  reveal = function(self)
    if not self.disguised then return end
    self.disguised = false
    self.fake.visible = false
    self.model.visible = true
    self.alert = 30
    self.acting = "раскрылся!"
    self.act_t = 2.5
    self:say("screech", 6)
  end,
  always = function(self, dt)
    if self.disguised and self:dist() < 2.2 then AI.kopirshik.reveal(self) end
    if self.act_t then self.act_t = self.act_t - dt if self.act_t <= 0 then self.acting = nil self.act_t = nil end end
  end,
  hit = function(self) if self.disguised then AI.kopirshik.reveal(self) end end,
  flash = function(self, dist) if self.disguised and dist < 9 then self.G.after(0.35, function() if self:alive() then AI.kopirshik.reveal(self) end end) return true end end,
  think = function(self)
    if self.disguised then
      self.body.velocity = Vector3(0, 0, 0)
      -- изредка «дышит»
      self.fake.position = Vector3(self:pos().x, self.fake.position.y + math.sin(self.t * 2.2) * 0.0006, self:pos().z)
      return true
    end
  end,
}

AI.polzun = {
  think = function(self, dt)
    if self.alert <= 0 then return false end
    local dist = self:dist()
    local P = self.G.player_pos()
    if self.leap then
      self.leap = self.leap - dt
      self.acting = "в прыжке!"
      self.body.velocity = Vector3(self.leap_dir.x * 8.5, 0, self.leap_dir.z * 8.5)
      self.body:move_and_slide()
      self.model.position = Vector3(0, math.sin((0.5 - self.leap) / 0.5 * 3.14) * 0.9, 0)
      if not self.bit and self:dist() < 1.1 then self.bit = true self.G.hurt(self.d.dmg, self) end
      if self.leap <= 0 then self.leap = nil self.acting = nil self.model.position = Vector3(0, 0, 0) self.cd = 2.2 end
      return true
    end
    if dist > 2.6 and dist < 5 and self.cd <= 0 and self:los() then
      self.leap, self.bit = 0.5, false
      self.leap_dir = U.fdir(self:pos(), P)
      self:face(P)
      self.anim_name = ""
      self:anim("attack", false)
      self:say("screech", 3)
      return true
    end
    if dist > 2.5 then
      local dir = U.fdir(self:pos(), P)
      local way = self.G.world.path(self:pos(), P)
      local zig = math.sin(self.t * 4.2) * 1.3
      self:go(way + Vector3(-dir.z * zig, 0, dir.x * zig), self.d.spd, dt, true)
      return true
    end
  end,
}

AI.utoplennik = {
  always = function(self, dt)
    self.drip = (self.drip or 0) - dt
    if self.drip <= 0 then
      self.drip = 1.6
      local p = self:pos()
      self.G.add_puddle(p, 0.9)
    end
  end,
}

AI.poveshenny = {
  init = function(self)
    local loc = self.G.world.loc
    local top = loc.kind == "outdoor" and 4.2 or (loc.height - 0.03)
    self.hang_y = math.max(0.25, top - self.d.h - 0.1)
    if loc.kind == "outdoor" then self.hang_y = 1.3 end
    self.hanging = true
    self.fly_y = self.hang_y
    self.body.global_position = Vector3(self:pos().x, self.hang_y, self:pos().z)
    local len = math.max(0.2, top - self.hang_y - self.d.h + 0.6)
    self.rope = self:own(self.G.builder.mesh(4, Vector3(self:pos().x, self.hang_y + self.d.h - 0.3 + len / 2, self:pos().z),
      { top = 0.018, bottom = 0.018, height = len, color = Color(0.35, 0.27, 0.16) }, self.G.root))
  end,
  drop = function(self)
    if not self.hanging then return end
    self.hanging = false
    self.fly_y = 0
    self.rope.visible = false
    local p = self:pos()
    self.body.global_position = Vector3(p.x, 0, p.z)
    self.alert = 30
    self.cd = 0.8
    self:say("screech", 6)
    A.at("thud", p, 6)
  end,
  think = function(self, dt)
    if self.hanging then
      self:anim("idle", true, 0.4)
      local p = self:pos()
      self.body.rotation = Vector3(0, self.body.rotation.y + math.sin(self.t * 0.7) * dt * 0.5, 0)
      if self:dist() < 1.5 then
        AI.poveshenny.drop(self)
        if self:dist() < 1.5 then self.G.hurt(self.d.dmg, self) end
      end
      return true
    end
  end,
  hit = function(self, wid)
    if self.hanging and wid == "scissors" then
      AI.poveshenny.drop(self)
      self.G.toast("Верёвка перерезана!", Color(1, 0.8, 0.3, 1))
      self:die()
      return true
    end
    if self.hanging and wid ~= "cross" then AI.poveshenny.drop(self) end
  end,
  shot = function(self) if self.hanging then return 1.25, "в петле" end end,
}

AI.krikunya = {
  think = function(self, dt)
    if self.alert <= 0 then return false end
    if self.scream then
      self.scream = self.scream - dt
      self.body.velocity = Vector3(0, 0, 0)
      self:face(self.G.player_pos(), dt)
      if self.scream <= 0 then self.scream = nil self.acting = nil self.cd2 = 7 end
      return true
    end
    self.cd2 = (self.cd2 or 1) - dt
    if self.cd2 <= 0 and self:dist() < 6 and self:los() then
      self.scream = 2.0
      self.acting = "кричит!"
      self.anim_name = ""
      self:anim("special", true)
      self:say("scream", 8, 1.1)
      self.G.shake(0.05, 2.0)
      self.G.exhaust()
      self.G.hurt(self.d.dmg, self)
      return true
    end
  end,
  flash = function(self, dist)
    if self.scream and dist < 10 then
      self.scream = nil self.acting = nil self.cd2 = 10
      self:hold(5, "Крик оборван!")
      return true
    end
  end,
}

AI.gvozdar = {
  think = function(self, dt)
    if self.alert <= 0 then return false end
    local dist = self:dist()
    if dist > 2.2 and dist < 11 and self:los() then
      self:face(self.G.player_pos(), dt)
      if self.cd <= 0 then
        self.cd = 2.6
        self.acting, self.act_t = "мечет гвозди!", 0.8
        self.anim_name = ""
        self:anim("attack", false)
        self.G.after(0.45, function()
          if self:alive() and self.held <= 0 then
            self.G.projectile({ from = self:head(), speed = 13, dmg = self.d.dmg, size = Vector3(0.025, 0.025, 0.24), color = Color(0.25, 0.22, 0.2), sound = "bolt", src = self })
          end
        end)
      end
      if self.act_t and self.act_t > 0 then self.act_t = self.act_t - dt
      else
        self.acting = nil
        if dist > 7 then self:go(self.G.player_pos(), self.d.spd, dt) else self:stop() end
      end
      return true
    end
  end,
}

AI.sheptun = {
  think = function(self, dt)
    if self.alert <= 0 then return false end
    if self.observed_cache and self.seen_t < 1.2 and self:dist() > 1.6 then self:stop() self:face(self.G.player_pos(), dt) return true end
    self.tp = (self.tp or 4) - dt
    if self.tp <= 0 and not self.observed_cache and self:dist() > 2.5 then
      local p = self:behind_player(1.7)
      if p then
        self.tp = 8
        self.cd = 1.0
        self:teleport(p, "whisper")
      end
    end
  end,
}

AI.razduty = {
  die = function(self)
    self.G.after(0.7, function()
      if self.gone then return end
      A.at("bang", self:chest(), 8, 0.7)
      A.at("flesh", self:chest(), 8, 0.6)
      self.G.blood_burst(self:chest(), 40)
      self.G.shake(0.08, 0.8)
      local p = self:pos()
      for i = 1, 8 do self.G.blood_pool(p + Vector3(randf_range(-2.5, 2.5), 0, randf_range(-2.5, 2.5)), randf_range(0.6, 1.8)) end
      if self:dist() < 3.8 then self.G.hurt(40, self) end
      self.model.visible = false
    end)
  end,
}

AI.medsestra = {
  init = function(self) self.d.voice = "moan" end,
  think = function(self, dt)
    local G = self.G
    local dist = self:dist()
    if (G.sprinting() and dist < 20) or dist < 2.0 or (G.noise() > 0.8 and dist < 25) then
      self.heard = 6
      self.last = G.player_pos()
      if not self.greeted then self.greeted = true G.on_spotted(self) end
    end
    self.heard = (self.heard or 0) - dt
    if self.heard > 0 then
      if dist < 1.5 then
        if self.cd <= 0 then self:melee() else self:stop() end
      else
        self:go(self.heard > 4.5 and G.player_pos() or self.last, self.d.spd * 1.25, dt)
      end
    else
      self:wander(dt)
    end
    return true
  end,
}

AI.malchik = {
  think = function(self, dt)
    if self.alert <= 0 then return false end
    local G = self.G
    local dist = self:dist()
    self.alert = 10
    if self.hide then
      if U.fdist(self:pos(), self.hide) > 0.8 then self:go(self.hide, self.d.spd * 1.3, dt) else self:stop() end
      self.hide_t = self.hide_t - dt
      if self.hide_t <= 0 and not self.observed_cache then self.hide = nil end
      if dist < 1.8 then self.hide = nil end
      return true
    end
    if self.observed_cache and self.seen_t > 0.6 and dist < 9 and dist > 1.6 then
      local best, bd = nil, -1
      for i = 1, 5 do
        local s = U.pick(G.world.spawns)
        local v = U.fdist(s, G.player_pos()) - U.fdist(s, self:pos()) * 0.4
        if v > bd then best, bd = s, v end
      end
      self.hide, self.hide_t = best, 6
      self:say("laugh_child", 5, 1)
      return true
    end
  end,
  landed = function(self) self.hide, self.hide_t = U.pick(self.G.world.spawns), 7 self:say("laugh_child", 6, 1.05) end,
}

AI.babka = {
  think = function(self, dt)
    if self.alert <= 0 then return false end
    self.pie = (self.pie or 2) - dt
    local dist = self:dist()
    if self.pie <= 0 and dist > 2 and dist < 12 and self:los() then
      self.pie = 4.5
      self.acting, self.act_t = "угощает!", 1.0
      self.anim_name = ""
      self:anim("special", false)
      self:say("laugh_low", 4, 1.4)
      self.G.after(0.4, function()
        if self:alive() then
          self.G.projectile({ from = self:chest(), speed = 8, dmg = 6, size = Vector3(0.22, 0.1, 0.14), color = Color(0.55, 0.3, 0.1), sound = "swing", src = self,
            on_hit = function() self.G.slow(0.45, 5) self.G.toast("Пирожок был... не с капустой", Color(0.7, 0.9, 0.4, 1)) end })
        end
      end)
    end
    if self.act_t and self.act_t > 0 then self.act_t = self.act_t - dt self:face(self.G.player_pos(), dt) return true end
    self.acting = nil
  end,
}

AI.motyl = {
  init = function(self) self.fly_y = 0.55 self.d.voice = "skitter" end,
  think = function(self, dt)
    if self.G.flashlight_on() and self:dist() < 18 then
      self.alert = 8
      self.fly_y = 0.35 + math.sin(self.t * 5) * 0.2
      self.acting = "летит на свет!"
      self:chase(dt, self.d.spd * 1.5, 1.2)
    else
      self.acting = nil
      self.fly_y = 1.0 + math.sin(self.t * 2) * 0.3
      self:wander(dt)
    end
    return true
  end,
}

AI.osvezhevanny = {
  think = function(self, dt)
    if self.alert <= 0 then return false end
    local run = self.G.sprinting()
    self.boost = run and 3 or math.max(0, (self.boost or 0) - dt)
    self.acting = self.boost > 0 and "несётся!" or nil
    self:chase(dt, self.boost > 0 and self.d.spd * 1.8 or self.d.spd * 0.55)
    return true
  end,
}

AI.istukan = {
  think = function(self, dt)
    if self.alert <= 0 and not self.observed_cache then return false end
    self.alert = 20
    if self.observed_cache then
      self.thud = (self.thud or 0) - dt
      if self.thud <= 0 then self.thud = 0.7 A.at("thud", self:pos(), 0, 0.8) end
      self:chase(dt)
    else
      self.body.velocity = Vector3(0, 0, 0)
      self.model.animation_speed = 0
    end
    return true
  end,
}

AI.pugalo = {
  think = function(self, dt)
    if self.G.camera_raised() and self:dist() < 22 and (self.alert > 0 or self.observed_cache) then
      self.alert = 20
      self.acting = "сорвался с шеста!"
      self:chase(dt, self.d.spd * 1.9)
    else
      self.acting = nil
      self.body.velocity = Vector3(0, 0, 0)
      if self:dist() < 1.6 and self.cd <= 0 then self:melee() return true end
      self.model.animation_speed = 0.0
    end
    return true
  end,
}

AI.krysolov = {
  init = function(self) self.rats = {} end,
  think = function(self, dt)
    if self.alert <= 0 then return false end
    local dist = self:dist()
    self.summon = (self.summon or 1.5) - dt
    if self.summon <= 0 and #self.rats < 9 then
      self.summon = 7
      self.acting, self.act_t = "свистит крысам!", 1.6
      self.anim_name = ""
      self:anim("special", true)
      self:say("lullaby", 0, 2.0)
      for i = 1, 3 do
        local p = self:pos()
        local rat = self:own(self.G.builder.model("res://assets/props/street_rat.glb", Vector3(p.x + randf_range(-1, 1), 0, p.z + randf_range(-1, 1)), 0, 5, self.G.root))
        self.rats[#self.rats + 1] = { node = rat, bite = 0, life = 14 }
      end
      A.at("skitter", self:pos(), 4)
    end
    if self.act_t and self.act_t > 0 then self.act_t = self.act_t - dt return true end
    self.acting = nil
    if dist > 7 then self:go(self.G.player_pos(), self.d.spd, dt)
    elseif dist < 4 then self:chase(dt)
    else self:stop() self:face(self.G.player_pos(), dt) end
    return true
  end,
  always = function(self, dt)
    local P = self.G.player_pos()
    for i = #self.rats, 1, -1 do
      local r = self.rats[i]
      local p = r.node.position
      local dir, l = U.fdir(p, P)
      r.life = r.life - dt
      r.bite = r.bite - dt
      if l > 0.5 then
        local np = p + dir * (3.2 * dt)
        if not self.G.ward_at(np, "salt") then r.node.position = np end
        r.node.rotation = Vector3(0, math.atan(dir.x, dir.z), 0)
      elseif r.bite <= 0 then
        r.bite = 1.2
        self.G.hurt(3, self, true)
      end
      if r.life <= 0 then r.node:queue_free() table.remove(self.rats, i) end
    end
  end,
  die = function(self)
    for _, r in ipairs(self.rats) do r.node.visible = false end
    self.rats = {}
  end,
}

------------------------------------------------------------------ 14 необычных
AI.zheztyrnak = {
  think = function(self, dt)
    if self.alert <= 0 then return false end
    local dist = self:dist()
    if self.observed_cache and self.G.flashlight_on() and dist > 2.5 and (self.patience or 0) < 6 then
      self.patience = (self.patience or 0) + dt
      if dist < 6 then
        local away = U.fdir(self.G.player_pos(), self:pos())
        self:go(self:pos() + away * 2, self.d.spd * 0.5, dt, true)
        self:face(self.G.player_pos())
      else self:stop() self:face(self.G.player_pos(), dt) end
    else
      if self.patience and self.patience >= 6 then self.acting = "когти наружу!" end
      self:chase(dt, self.d.spd * 1.5)
    end
    return true
  end,
  landed = function(self) self.patience = 0 self.acting = nil self.flee = 3 A.at("laugh_low", self:pos(), 4, 1.6) end,
}

AI.dvoynik = {
  think = function(self, dt)
    if self.alert <= 0 then return false end
    local G = self.G
    local v = G.player_vel()
    local dist = self:dist()
    local toward = U.fdir(self:pos(), G.player_pos())
    if dist < 1.4 then
      if self.cd <= 0 then self:melee() else self:stop() end
      return true
    end
    -- шагаю как ты, только навстречу
    local mx, mz = -v.x + toward.x * 0.7, -v.z + toward.z * 0.7
    local sp = math.sqrt(mx * mx + mz * mz)
    self:go(self:pos() + Vector3(mx, 0, mz), sp, dt, true)
    self:face(G.player_pos())
    return true
  end,
  shot = function(self) if self:dist() < 3 then return 1.3, "лицо в лицо" end end,
}

AI.pochtalyon = {
  think = function(self, dt)
    if self.alert <= 0 then return false end
    self.mail = (self.mail or 2) - dt
    if self.mail <= 0 and self:dist() < 12 and self:los() then
      self.mail = 8
      self.acting, self.act_t = "рассылает письма!", 1.2
      self.anim_name = ""
      self:anim("special", false)
      self.G.after(0.5, function() if self:alive() then self.G.overlay("letters", 3.5) end end)
    end
    if self.act_t and self.act_t > 0 then self.act_t = self.act_t - dt return true end
    self.acting = nil
  end,
}

AI.protivogaz = {
  init = function(self)
    self.gas = {}
    for i = 1, 3 do
      local s = self.G.builder.mesh(2, Vector3(0, 0, 0), { radius = 0.9 + i * 0.5, height = (0.9 + i * 0.5) * 1.4, color = Color(0.35, 0.55, 0.15, 0.07), noshadow = true }, self.G.root)
      s.transparency = 2
      s.cull_mode = 2
      self.gas[i] = self:own(s)
    end
  end,
  always = function(self, dt)
    local p = self:pos()
    for i, s in ipairs(self.gas) do
      s.position = Vector3(p.x + math.sin(self.t * 0.9 + i * 2) * 0.3, 1.0, p.z + math.cos(self.t * 0.7 + i) * 0.3)
    end
    if self:dist() < 2.8 then
      self.G.hurt(4 * dt, self, true)
      self.G.overlay("gas", 0.2)
      self.cough = (self.cough or 0) - dt
      if self.cough <= 0 then self.cough = 2 A.play("breath", 4, 1.3) end
    end
  end,
  die = function(self) for _, s in ipairs(self.gas) do s.visible = false end self.gas = {} end,
}

AI.marionetka = {
  think = function(self, dt)
    if self.alert <= 0 then return false end
    self.beat = ((self.beat or 0) + dt) % 0.85
    if self.beat < 0.5 or self:dist() < 1.6 then
      self:chase(dt, self.d.spd * 1.7)
    else
      self.body.velocity = Vector3(0, 0, 0)
      self.model.animation_speed = 0
    end
    return true
  end,
}

AI.dantist = {
  think = function(self, dt)
    if self.alert <= 0 then return false end
    if self.gripping then
      if not self.G.grabbed(self) then
        self.gripping = false
        self.acting = nil
        self.stun = 2
        return true
      end
      self:face(self.G.player_pos())
      self.body.velocity = Vector3(0, 0, 0)
      self.G.hurt(6 * dt, self, true)
      return true
    end
    if self:dist() < 1.4 and self.cd <= 0 and self.G.grab(self, 8) then
      self.gripping = true
      self.acting = "лечит!"
      self.cd = 6
      self.anim_name = ""
      self:anim("special", true, 1.6)
      A.play("snip", 4, 0.7)
      return true
    end
  end,
}

local function charger(speed, label)
  return function(self, dt)
    if self.alert <= 0 then return false end
    local dist = self:dist()
    if self.windup then
      self.windup = self.windup - dt
      self:face(self.G.player_pos(), dt, 5)
      self.body.velocity = Vector3(0, 0, 0)
      if self.windup <= 0 then
        self.windup = nil
        self.charge = 1.7
        self.charge_dir = U.fdir(self:pos(), self.G.player_pos())
        self.hit_done = false
      end
      return true
    end
    if self.charge then
      self.charge = self.charge - dt
      local before = self:pos()
      local dir = self.charge_dir
      self:face(before + dir)
      self:go(before + dir * 3, speed, dt, true)
      self.acting = label
      if not self.hit_done and self:dist() < 1.4 then
        self.hit_done = true
        self.G.hurt(self.d.dmg, self)
        self.G.shake(0.07, 0.6)
      end
      local moved = U.fdist(before, self:pos())
      if moved < speed * dt * 0.3 and self.charge < 1.55 then
        self.charge = nil self.acting = nil
        self.stun = 2.4
        self.anim_name = ""
        self:anim("hit", true, 0.5)
        A.at("bang", self:pos(), 8, 0.6)
        self.G.shake(0.05, 0.4)
      end
      if self.charge and self.charge <= 0 then self.charge = nil self.acting = nil self.cd = 2.5 end
      return true
    end
    if dist > 3.5 and dist < 13 and self.cd <= 0 and self:los() then
      self.windup = 1.0
      self.cd = 5
      self.anim_name = ""
      self:anim("special", false)
      self:say("roar", 8)
      return true
    end
  end
end

AI.myasnik = { think = charger(8.0, "таран!") }

AI.nevesta = {
  init = function(self) self.d.voice = "cry" self.gaze = 0 end,
  think = function(self, dt)
    if self.fury then
      self.fury = self.fury - dt
      self.alert = 10
      self:chase(dt, self.d.spd * 2.0)
      if self.fury <= 0 then self.fury = nil self.gaze = 0 self.acting = nil self.d.voice = "cry" end
      return true
    end
    self.gaze = self.observed_cache and self:dist() < 12 and (self.gaze + dt) or math.max(0, self.gaze - dt * 0.6)
    if self.gaze > 2.0 and not self.warned then self.warned = true self.G.toast("Не смотри на неё так долго...", Color(1, 0.6, 0.6, 1)) end
    if self.gaze > 3.8 then
      self.fury = 9
      self.acting = "в ярости!"
      self:say("scream", 8, 1.2)
      self.warned = false
    else
      self:stop("special")
    end
    return true
  end,
  hit = function(self, wid) if not self.fury and wid ~= "mirror" then self.gaze = 5 end end,
  shot = function(self) if not self.fury then return 1.0, "плачет" end end,
}

AI.telegolovy = {
  always = function(self, dt)
    local d = self:dist()
    if d < 10 then
      local k = 1 - d / 10
      self.G.static(k)
      if k > 0.3 then self.G.shake(0.012 * k, 0.1) end
    end
  end,
}

AI.ten = {
  init = function(self) self.model.visible = false self.d.voice = "breath" end,
  always = function(self, dt)
    self.lit = math.max(0, (self.lit or 0) - dt)
    local beam = self.G.flashlight_hits(self) or self.held > 0
    self.model.visible = beam or self.lit > 0 or self.state == "dead"
    self.hidden = not self.model.visible
  end,
  hit = function(self) self.lit = 2.5 self.model.visible = true end,
  flash = function(self) self.lit = 1.2 self.model.visible = true return false end,
}

AI.piyavochnik = {
  landed = function(self) self.G.drain_battery(28) self.G.toast("Высасывает батарею!", Color(1, 0.6, 0.4, 1)) self.hp = math.min(self.max_hp, self.hp + 15) end,
}

AI.sshity = {
  always = function(self)
    if not self.split and self.hp < self.max_hp * 0.5 then
      self.split = true
      self.speed_k = 1.8
      self.acting = "швы лопнули!"
      self:say("scream", 6, 0.8)
      self.G.blood_burst(self:chest(), 16)
    end
  end,
}

AI.slepoy = {
  think = function(self, dt)
    local G = self.G
    local dist = self:dist()
    local v = G.player_vel()
    local speed = math.sqrt(v.x * v.x + v.z * v.z)
    local heard = (G.sprinting() and dist < 20) or (speed > 0.5 and not G.crouching() and dist < 7) or (G.noise() > 0.5 and dist < 30) or (speed > 0.3 and dist < 2) or dist < 0.9
    if heard then
      if self.ear == nil or self.ear <= 0 then self:say("growl", 4) end
      self.ear = 4
      self.target = G.player_pos()
      if not self.greeted then self.greeted = true G.on_spotted(self) end
    end
    self.ear = (self.ear or 0) - dt
    if dist < 1.5 and self.ear > 2.5 then
      if self.cd <= 0 then self:melee() else self:stop() end
    elseif self.ear > 0 and U.fdist(self:pos(), self.target) > 0.8 then
      self:go(self.target, self.d.spd * 1.3, dt)
    elseif self.ear > 0 then
      self:stop("special")
    else
      self:wander(dt)
    end
    return true
  end,
}

AI.zemleroy = {
  init = function(self)
    self.mound = self:own(self.G.builder.mesh(14, Vector3(0, -5, 0), { radius = 0.55, height = 0.4, tex = "brown_mud_03" }, self.G.root))
    self.d.voice = "skitter"
  end,
  think = function(self, dt)
    if self.alert <= 0 and not self.under then return false end
    local G = self.G
    if self.under then
      self.under = self.under - dt
      local P = G.player_pos()
      local dir, l = U.fdir(self.under_pos, P)
      local step = math.min(l, 4.2 * dt)
      self.under_pos = self.under_pos + dir * step
      self.mound.position = Vector3(self.under_pos.x, 0, self.under_pos.z)
      self.body.global_position = Vector3(self.under_pos.x, -3.5, self.under_pos.z)
      G.shake(0.008, 0.05)
      if self.under <= 0 then
        local warded = G.ward_at(self.under_pos, "salt")
        self.under = nil
        self.mound.position = Vector3(0, -5, 0)
        self.body.global_position = Vector3(self.under_pos.x, 0, self.under_pos.z)
        self.model.visible = true
        self.shape.disabled = false
        self.cd2 = 9
        self.acting, self.act_t = "вырывается из земли!", 1.4
        self.anim_name = ""
        self:anim("special", false)
        A.at("bang", self:pos(), 4, 0.5)
        G.blood_burst(self:pos() + Vector3(0, 0.3, 0), 6)
        if warded then
          self:hold(5, "Соль не пускает!")
        elseif self:dist() < 1.3 then
          G.hurt(self.d.dmg, self)
          G.shake(0.06, 0.5)
        end
      end
      return true
    end
    if self.act_t and self.act_t > 0 then self.act_t = self.act_t - dt return true end
    self.acting = nil
    self.cd2 = (self.cd2 or 4) - dt
    if self.cd2 <= 0 and self:dist() > 2 then
      self.under = 2.6
      self.under_pos = self:pos()
      self.model.visible = false
      self.shape.disabled = true
      A.at("thud", self:pos(), 4, 0.6)
      return true
    end
  end,
}

------------------------------------------------------------------ 10 редких
AI.albasty = {
  think = function(self, dt)
    if self.alert <= 0 then return false end
    local dist = self:dist()
    local see = dist < 15 and self:los()
    self.acting = nil
    if see then
      self.G.hurt(2.4 * dt, self, true)
      self.G.overlay("drain", 0.2)
      self.acting = "пьёт жизнь"
    end
    if not see or dist > 10 then self:go(self.G.player_pos(), self.d.spd, dt)
    elseif dist < 2.0 then self:chase(dt)
    elseif dist < 5 then
      local away = U.fdir(self.G.player_pos(), self:pos())
      self:go(self:pos() + away * 2, self.d.spd * 0.8, dt, true)
      self:face(self.G.player_pos())
    else self:face(self.G.player_pos(), dt) self:stop("special") end
    return true
  end,
}

AI.mystan = {
  always = function(self)
    if self.held <= 0 and self.stun <= 0 and self.alert > 0 and self:dist() < 9 then self.G.reverse() end
  end,
}

AI.glaz = {
  init = function(self) self.d.voice = "whisper" end,
  think = function(self, dt)
    if self.alert <= 0 then return false end
    if self.observed_cache then
      self.body.velocity = Vector3(0, 0, 0)
      self.model.animation_speed = 0.05
      self.was_seen = true
      return true
    end
    if self.was_seen then self.was_seen = false self:say("skitter", 6, 1.4) end
    self.fly_y = 0.25
    if self:dist() < 1.3 then
      if self.cd <= 0 then self:melee(nil, 1.9, 0.2) end
    else
      self:go(self.G.player_pos(), self.d.spd * 2.4, dt)
    end
    return true
  end,
  shot = function(self) if self:dist() < 3 then return 1.4, "в шаге от тебя" end end,
}

AI.tonky = {
  think = function(self, dt)
    if self.alert <= 0 then return false end
    local G = self.G
    local dist = self:dist()
    if self.observed_cache then
      self:stop()
      self:face(G.player_pos(), dt)
      if self.seen_t > 1.5 then
        G.hurt(3.5 * dt, self, true)
        G.static(0.6)
      end
      return true
    end
    self.tp = (self.tp or 2) - dt
    if self.tp <= 0 and dist > 2.4 then
      self.tp = 2.8
      local P = G.player_pos()
      local dir = U.fdir(P, self:pos())
      local to = P + dir * math.max(1.8, dist * 0.6)
      if G.los(G.player_eye(), to + Vector3(0, 1.5, 0)) then self:teleport(to, "static")
      else self:teleport(G.world.path(self:pos(), P), "static") end
    elseif dist <= 2.4 then
      self:chase(dt, self.d.spd, 2.0)
    else
      self:stop()
    end
    return true
  end,
}

AI.chumnoy = {
  think = function(self, dt)
    if self.alert <= 0 then return false end
    self.flask = (self.flask or 2) - dt
    local dist = self:dist()
    if self.flask <= 0 and dist > 2 and dist < 12 and self:los() then
      self.flask = 6
      self.acting, self.act_t = "бросает склянку!", 1.0
      self.anim_name = ""
      self:anim("attack", false)
      local at = self.G.player_pos()
      self.G.after(0.7, function() if self:alive() then self.G.cloud(at, 2.4, 6, 7) A.at("splash", at, 4, 0.7) end end)
    end
    if self.act_t and self.act_t > 0 then self.act_t = self.act_t - dt self:face(self.G.player_pos(), dt) return true end
    self.acting = nil
  end,
}

AI.pauchiha = {
  think = function(self, dt)
    if self.alert <= 0 then return false end
    local dist = self:dist()
    if self.leap then
      self.leap = self.leap - dt
      self:go(self:pos() + self.leap_dir * 2, 9, dt, true)
      self.model.position = Vector3(0, math.sin((0.55 - self.leap) / 0.55 * 3.14) * 1.2, 0)
      self.acting = "в прыжке!"
      if not self.bit and self:dist() < 1.3 then self.bit = true self.G.hurt(self.d.dmg, self) end
      if self.leap <= 0 then self.leap = nil self.acting = nil self.model.position = Vector3(0, 0, 0) self.cd = 3 end
      return true
    end
    self.web = (self.web or 2) - dt
    if self.web <= 0 and dist > 3 and dist < 13 and self:los() then
      self.web = 6
      self:face(self.G.player_pos())
      self.G.projectile({ from = self:chest(), speed = 11, dmg = 4, size = Vector3(0.22, 0.22, 0.22), color = Color(0.85, 0.85, 0.88), glow = true, sound = "swing", src = self,
        on_hit = function() self.G.slow(0.25, 3.5) self.G.overlay("web", 3.5) end })
    end
    if dist > 2.5 and dist < 5.5 and self.cd <= 0 and self:los() then
      self.leap, self.bit = 0.55, false
      self.leap_dir = U.fdir(self:pos(), self.G.player_pos())
      self.anim_name = ""
      self:anim("attack", false)
      self:say("screech", 3)
      return true
    end
  end,
}

AI.klown = {
  init = function(self)
    self.d.voice = "laugh_low"
    self.decoys = {}
    local spawns = self.G.world.spawns
    for i = 1, 2 do
      local p = self:pos()
      local near = Vector3(p.x + (i == 1 and 1.6 or -1.6), 0, p.z + randf_range(-1, 1))
      local m = make_model("klown", self.G.root)
      m.position = near
      self.decoys[i] = { node = self:own(m), pos = near }
    end
    self.drip = 0
  end,
  always = function(self, dt)
    self.drip = self.drip - dt
    if self.drip <= 0 then self.drip = 1.1 self.G.blood_drop(self:pos()) end
    local P = self.G.player_pos()
    for _, c in ipairs(self.decoys) do
      if c.node.visible then
        local dir, l = U.fdir(c.pos, P)
        if self.alert > 0 and l > 2.0 then
          c.pos = self.G.world.path(c.pos, P) and c.pos + U.fdir(c.pos, self.G.world.path(c.pos, P)) * (self.d.spd * 0.8 * dt) or c.pos
          if c.anim ~= "walk" then c.anim = "walk" c.node.animation = "walk" end
        elseif c.anim ~= "idle" then c.anim = "idle" c.node.animation = "idle" end
        c.node.position = c.pos
        c.node.rotation = Vector3(0, U.yaw_to(dir), 0)
      end
    end
  end,
  flash = function(self, dist)
    for _, c in ipairs(self.decoys) do
      if c.node.visible and U.fdist(c.pos, self.G.player_pos()) < 9 and self.G.observed_point(c.pos + Vector3(0, 1.3, 0)) then
        self.G.after(0.3, function() if not self.gone then c.node.visible = false A.at("laugh_low", c.pos, 4, 1.5) end end)
      end
    end
  end,
  die = function(self) for _, c in ipairs(self.decoys) do c.node.visible = false end end,
}

AI.svyashennik = { init = function(self) self.d.voice = "choir" end }

AI.snezhnaya = {
  init = function(self) self.d.voice = "whisper" end,
  always = function(self, dt)
    local d = self:dist()
    if self.held <= 0 and d < 7 then
      self.G.slow(0.55, 0.2)
      self.G.overlay("frost", 0.2)
      if d < 3 then self.G.hurt(3 * dt, self, true) end
    end
  end,
}

AI.kukla = {
  init = function(self) self.d.voice = "laugh_child" end,
  think = function(self, dt)
    if self.alert <= 0 then return false end
    if self.G.flashlight_hits(self) then
      self.body.velocity = Vector3(0, 0, 0)
      self.model.animation_speed = 0
      return true
    end
    self.fast = (self.fast or 0) - dt
    if self.fast <= 0 then self.fast = 1.5 A.at("skitter", self:pos(), 2, 1.6) end
    self:chase(dt, self.d.spd * 1.6, 1.1)
    return true
  end,
}

------------------------------------------------------------------ 6 эпических
AI.byk = { think = charger(10.5, "несётся на рогах!") }

AI.graf = {
  landed = function(self) self.hp = math.min(self.max_hp, self.hp + 30) self.G.toast("Граф пьёт твою кровь", Color(1, 0.3, 0.3, 1)) end,
  always = function(self)
    self.visible_on_film = self.G.uv_on(self)
  end,
  think = function(self, dt)
    if self.alert <= 0 then return false end
    self.tp = (self.tp or 6) - dt
    if self.tp <= 0 and self:dist() > 4 then
      local p = self:behind_player(2.4)
      if p then self.tp = 9 self:teleport(p, "whisper") end
    end
  end,
}

AI.zhnica = {
  think = function(self, dt)
    if self.alert <= 0 and not self.timer then return false end
    self.alert = 20
    self.timer = self.timer or 30
    self.timer = self.timer - dt
    self.G.timer("ЖНИЦА ЗАНОСИТ КОСУ", self.timer)
    if self.timer <= 0 then
      local p = self:behind_player(1.4) or self.G.player_pos()
      self:teleport(p, "bell")
      self:melee(80, 2.6, 0.7)
      self.timer = 35
      return true
    end
    if self.timer < 8 then self.acting = "готовит удар" else self.acting = nil end
    self:chase(dt, self.d.spd * 0.7)
    return true
  end,
  always = function(self, dt) if self.held > 0 and self.timer then self.timer = 30 end end,
}

local LURES = { "Это шеф! Я у фургона, что ли... иди на голос, тут кадр!", "Фотограф! Сюда! Я всё снял за тебя, забирай!", "Помоги... это я, Петрович... ногу сломал..." }
AI.vendigo = {
  think = function(self, dt)
    local G = self.G
    local dist = self:dist()
    if self.pounce then
      self.alert = 15
      self:chase(dt, self.d.spd * 1.6, 2.0)
      return true
    end
    self.lure_t = (self.lure_t or 3) - dt
    self.body.velocity = Vector3(0, 0, 0)
    if self.lure_t <= 0 then
      self.lure_t = 11
      G.radio(U.pick(LURES), "???", self:pos())
      A.at("static", self:chest(), 6)
    end
    self:stop()
    self:face(G.player_pos(), dt)
    if dist < 7 or self.hp < self.max_hp or (self.observed_cache and dist < 11) then
      self.pounce = true
      self.acting = "сбросил маску!"
      self:say("roar", 10, 0.7)
      G.shake(0.05, 1)
    end
    return true
  end,
  flash = function(self) self.pounce = true end,
}

AI.sirena = {
  init = function(self) self.d.voice = "moan" end,
  think = function(self, dt)
    if self.alert <= 0 then return false end
    local G = self.G
    self.song = (self.song or 3) - dt
    if self.singing then
      self.singing = self.singing - dt
      self:stop("special")
      self:face(G.player_pos(), dt)
      if self:dist() > 1.5 and self:los() then
        local dir = U.fdir(G.player_pos(), self:pos())
        G.pull(dir * 2.6)
        G.overlay("song", 0.2)
      end
      if self:dist() < 1.6 and self.cd <= 0 then self:melee() end
      if self.singing <= 0 then self.singing = nil self.acting = nil self.song = 6 end
      return true
    end
    if self.song <= 0 and self:dist() < 16 and self:los() then
      self.singing = 4.5
      self.acting = "поёт"
      self:say("siren_song", 8, 1)
      return true
    end
  end,
  hit = function(self, wid) if wid == "bell" then self.singing = nil self.acting = nil self.song = 10 end end,
}

------------------------------------------------------------------ 4 легендарных
AI.angel = {
  init = function(self) self.fly_y = 1.1 self.d.voice = "choir" self.orbit = math.random() * 6 end,
  think = function(self, dt)
    if self.alert <= 0 then return false end
    local G = self.G
    local P = G.player_pos()
    if self.dash then
      self.dash = self.dash - dt
      self.fly_y = 0.15
      self.acting = "пикирует с мечом!"
      self:face(self:pos() + self.dash_dir)
      self:go(self:pos() + self.dash_dir * 4, 15, dt, true)
      self:anim("attack", false)
      if not self.hit_done and self:dist() < 1.6 then
        self.hit_done = true
        G.hurt(self.d.dmg, self)
        G.shake(0.07, 0.5)
        A.play("swing", 6, 0.6)
      end
      if self.dash <= 0 then self.dash = nil self.acting = nil self.cd = 3.5 end
      return true
    end
    self.fly_y = 1.1 + math.sin(self.t * 3) * 0.2
    if self.cd <= 0 and self:los() and self:dist() > 3 then
      self.dash = 0.8
      self.hit_done = false
      self.dash_dir = U.fdir(self:pos(), P)
      self.anim_name = ""
      self:say("swing", 8, 0.5)
      return true
    end
    self.orbit = self.orbit + dt * 1.8
    local target = Vector3(P.x + math.cos(self.orbit) * 6, 0, P.z + math.sin(self.orbit) * 6)
    if not self:los() then target = P end
    self:go(target, self.d.spd, dt, self:los())
    self:face(P)
    return true
  end,
  shot = function(self) if self.dash then return 1.3 end end,
}

AI.ubyr = {
  think = function(self, dt)
    if self.alert <= 0 then return false end
    self.summon = (self.summon or 4) - dt
    if self.summon <= 0 and self.G.count_summoned() < 2 then
      self.summon = 14
      self.acting, self.act_t = "зовёт мертвецов!", 2.0
      self.anim_name = ""
      self:anim("special", true)
      self:say("roar", 10, 0.6)
      self.G.after(1.2, function()
        if self:alive() then
          local p = self:pos()
          self.G.summon(U.pick({ "polzun", "malchik", "razduty" }), Vector3(p.x + randf_range(-1.5, 1.5), 0, p.z + randf_range(-1.5, 1.5)))
        end
      end)
    end
    if self.act_t and self.act_t > 0 then self.act_t = self.act_t - dt return true end
    self.acting = nil
  end,
  landed = function(self) self.hp = math.min(self.max_hp, self.hp + 20) end,
}

AI.fotograf = {
  init = function(self) self.d.voice = "static" end,
  think = function(self, dt)
    if self.alert <= 0 then return false end
    local G = self.G
    if self.raising then
      self.raising = self.raising - dt
      self:stop("special")
      self:face(G.player_pos(), dt)
      G.timer("ОН НАВОДИТ ОБЪЕКТИВ — СНИМИ ПЕРВЫМ", self.raising)
      if self.raising <= 0 then
        self.raising = nil self.acting = nil self.cd = 5
        A.at("shutter", self:head(), 10, 0.6)
        G.overlay("enemy_flash", 1.2)
        if self:los() then G.hurt(self.d.dmg, self) end
      end
      return true
    end
    if self.cd <= 0 and self:dist() > 2.5 and self:dist() < 14 and self:los() then
      self.raising = 2.2
      self.acting = "целится в тебя!"
      self.anim_name = ""
      A.at("flash_ready", self:head(), 8, 0.6)
      return true
    end
  end,
  flash = function(self, dist)
    if self.raising and dist < 14 then
      self.raising = nil self.acting = nil self.cd = 9
      self:hold(6, "Ты снял первым!")
      self:damage(45)
      return true
    end
    return true
  end,
}

AI.mater = {
  init = function(self) self.d.voice = "lullaby" end,
  think = function(self, dt)
    if self.alert <= 0 then return false end
    self.dark = (self.dark or 5) - dt
    if self.dark <= 0 then
      self.dark = 14
      self.G.blackout(4.5)
      self:say("lullaby", 8, 0.7)
      self.G.toast("Мать гасит свет...", Color(0.8, 0.5, 1, 1))
    end
    self.summon = (self.summon or 9) - dt
    if self.summon <= 0 and self.G.count_summoned() < 2 then
      self.summon = 18
      local p = self:pos()
      self.G.summon(U.pick({ "malchik", "kukla" }), Vector3(p.x + randf_range(-2, 2), 0, p.z + randf_range(-2, 2)))
    end
  end,
}

return Mon
