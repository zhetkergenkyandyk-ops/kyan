-- оружие в руках: броски, круги, лучи, выстрелы, удары
local U = require("scripts/util")
local A = require("scripts/audio")
local WP = require("data/weapons")

local Ars = {}
Ars.__index = Ars

local function model_path(w)
  if w.model == "lighter" then return "res://assets/props/vintage_lighter.glb" end
  if w.model == "revolver" then return "res://assets/props/pistol.glb" end
  if w.model == "crowbar" then return "res://assets/props/crowbar_01.glb" end
  if w.model == "hatchet" then return "res://assets/props/hatchet.glb" end
  if w.model == "katana" then return "res://assets/props/antique_katana_01.glb" end
  return "res://assets/models/" .. w.model .. ".glb"
end
Ars.model_path = model_path

-- положение в руке: позиция, поворот (градусы), масштаб
local GRIP = {
  revolver = { 0, 0.0, 0.02, 0, 90, 0, 1.0 },
  crowbar = { 0, 0.02, 0, -35, 0, 12, 0.9 },
  hatchet = { 0, 0.0, 0, -30, 0, 10, 1.3 },
  katana = { 0, -0.02, 0, -50, 0, 25, 0.75 },
  lighter = { 0, 0.05, -0.02, 0, 0, 0, 1.6 },
  crossbow = { -0.03, 0.02, -0.08, 0, 0, 0, 0.75 },
  shotgun = { -0.02, 0.0, 0.0, 0, 0, 0, 0.9 },
  net = { 0, 0.04, -0.03, 0, 0, 0, 0.8 },
  bell = { 0, 0.14, 0, 0, 0, 0, 1.0 },
  censer = { 0, 0.16, 0, 0, 0, 0, 1.0 },
  chains = { 0, 0.14, 0, 0, 0, 0, 1.0 },
  uvlamp = { 0, 0.07, -0.02, 0, 0, 0, 1.2 },
  recorder = { 0, 0.07, 0, -20, 0, 0, 1.0 },
  scroll = { 0, 0.07, 0, 0, 0, 0, 1.2 },
  tumar = { 0, 0.1, 0, 0, 0, 0, 1.2 },
  scissors = { 0, 0.05, 0, 0, 0, 0, 1.3 },
  flashbang = { 0, 0.05, 0, 0, 0, 0, 1.0 },
}

function Ars.new(G, loadout)
  local self = setmetatable({ G = G, slots = {}, cur = 1, cd = 0, wards = {}, shots = {}, clouds = {}, swing = 0, beaming = false }, Ars)
  for _, id in ipairs(loadout) do
    local w = WP[id]
    if w then self.slots[#self.slots + 1] = { w = w, ammo = w.ammo, charge = w.charge or w.battery or 0, max = w.charge or w.battery or 0 } end
  end
  return self
end

function Ars:build_view(cam)
  self.holder = Node.new("Node3D")
  cam:add_child(self.holder)
  local fill = Node.new("OmniLight3D")   -- чтобы оружие в руке было видно и в темноте
  fill.position = Vector3(0.05, 0.05, -0.2)
  fill.light_color = Color(0.75, 0.78, 0.9)
  fill.light_energy = 0.35
  fill.omni_range = 0.85
  self.holder:add_child(fill)
  self:select(1, true)
end

function Ars:slot() return self.slots[self.cur] end

function Ars:select(i, force)
  if not self.slots[i] or (i == self.cur and not force) then return end
  self.cur = i
  if self.view then self.view:queue_free() end
  local w = self.slots[i].w
  self.view = Node.new("Node3D")
  self.view.position = Vector3(0.21, -0.18, -0.48)
  self.holder:add_child(self.view)
  local hand = Node.new("MeshInstance3D")
  hand.mesh = 9
  hand.mesh_file = "res://assets/models/hand.glb"
  hand.cast_shadow = false
  self.view:add_child(hand)
  local m = Node.new("MeshInstance3D")
  m.mesh = 9
  m.mesh_file = model_path(w)
  m.cast_shadow = false
  local g = GRIP[w.model]
  if g then
    m.position = Vector3(g[1], g[2], g[3])
    m.rotation_degrees = Vector3(g[4], g[5], g[6])
    m.scale = Vector3(g[7], g[7], g[7])
  end
  self.view:add_child(m)
  if w.model == "lighter" then
    local can = Node.new("MeshInstance3D")
    can.mesh = 9
    can.mesh_file = "res://assets/models/spraycan.glb"
    can.position = Vector3(0.06, -0.06, 0.05)
    can.cast_shadow = false
    self.view:add_child(can)
  end
  self.raise = 1
  A.play("click", -6, 1.2)
end

function Ars:set_visible(v) if self.holder then self.holder.visible = v end end

function Ars:refill(frac)
  for _, s in ipairs(self.slots) do
    if s.w.ammo > 0 then s.ammo = math.min(s.w.ammo, s.ammo + math.max(1, math.floor(s.w.ammo * frac))) end
  end
end

------------------------------------------------------------------ помощники
local function targets_near(G, pos, radius)
  local out = {}
  for _, m in ipairs(G.monsters) do
    if m:alive() then
      local c = m:chest()
      if U.fdist(c, pos) <= radius + 0.35 then out[#out + 1] = m end
    end
  end
  return out
end

local function in_cone(G, range, angle)
  local eye, f = G.player_eye(), G.look_dir()
  local out = {}
  local cosa = math.cos(math.rad(angle))
  for _, m in ipairs(G.monsters) do
    if m:alive() then
      for _, pt in ipairs({ m:chest(), m:head() }) do
        local to = pt - eye
        local d = to:length()
        if d <= range and (to / math.max(d, 0.001)):dot(f) >= (d < 1.8 and 0.55 or cosa) and G.los(eye, pt) then
          out[#out + 1] = { m = m, d = d }
          break
        end
      end
    end
  end
  table.sort(out, function(a, b) return a.d < b.d end)
  return out
end

------------------------------------------------------------------ применение
function Ars:throw(w)
  local G = self.G
  local f = G.look_dir()
  local node = G.builder.model(model_path(w), G.player_eye() + f * 0.5 - Vector3(0, 0.15, 0), 0, 1.0, G.root)
  self.shots[#self.shots + 1] = { node = node, pos = node.position, vel = f * 12 + Vector3(0, 2.2, 0), w = w, t = 0, spin = 0 }
  A.play("swing", -4)
end

function Ars:burst(w, pos)
  local G = self.G
  A.at(w.sound, pos, 6)
  if w.light or w.smoke or w.id == "flashbang" then
    if w.id == "flashbang" then
      G.flash_light(pos, 30, 14, 0.25)
      if U.fdist(pos, G.player_pos()) < 6 then G.overlay("white", 0.6) end
    end
    if w.light or w.smoke then self:cloud(pos, w) end
  end
  if w.id == "holywater" then G.splash(pos, Color(0.55, 0.75, 1.0)) end
  if w.id == "garlic" then G.splash(pos, Color(0.9, 0.85, 0.7)) end
  local hit = targets_near(G, pos, w.radius or 1.5)
  for _, m in ipairs(hit) do
    if w.id == "garlic" and not m.d.weak.garlic and not m.d.immune.garlic then m.flee = 2 end
    m:apply(w.id, 1)
  end
  if (w.id == "chains" or w.id == "net") and #hit == 0 then A.at("chains", pos, 2) end
end

function Ars:cloud(pos, w)
  local G = self.G
  local c = { pos = Vector3(pos.x, 0.3, pos.z), w = w, t = w.dur or 8, tick = 1.0, nodes = {} }
  if w.light then
    c.light = Node.new("OmniLight3D")
    c.light.position = c.pos
    c.light.light_color = Color(w.light[1], w.light[2], w.light[3])
    c.light.light_energy = 6
    c.light.omni_range = 9
    G.root:add_child(c.light)
    c.nodes[#c.nodes + 1] = G.builder.mesh(2, c.pos - Vector3(0, 0.22, 0), { radius = 0.06, height = 0.12, color = Color(1, 0.4, 0.3), glow = Color(1, 0.3, 0.15), energy = 10, noshadow = true }, G.root)
  else
    for i = 1, 5 do
      local r = 0.6 + math.random() * 0.7
      local s = G.builder.mesh(2, c.pos + Vector3(math.random() * 2 - 1, math.random() * 0.8, math.random() * 2 - 1),
        { radius = r, height = r * 1.6, color = Color(0.75, 0.72, 0.65, 0.09), noshadow = true }, G.root)
      s.transparency = 2
      s.cull_mode = 2
      c.nodes[#c.nodes + 1] = s
    end
  end
  self.clouds[#self.clouds + 1] = c
end

function Ars:place(w)
  local G = self.G
  local p = G.player_pos() + U.forward(G.player_yaw()) * 1.6
  if not G.los(G.player_eye(), p + Vector3(0, 0.3, 0)) then p = G.player_pos() end
  local ward = { w = w, pos = Vector3(p.x, 0, p.z), r = w.radius, t = w.dur, nodes = {}, hit = {} }
  if w.lure then
    ward.nodes[1] = G.builder.model(model_path(w), Vector3(p.x, 0.18, p.z), G.player_yaw() + math.pi, 1.5, G.root)
    ward.voice = 0
  else
    local col = Color(w.color[1], w.color[2], w.color[3])
    local n = 56
    for i = 1, n do
      local a = i / n * 6.283
      ward.nodes[i] = G.builder.mesh(1, Vector3(p.x + math.cos(a) * w.radius, 0.015, p.z + math.sin(a) * w.radius),
        { size = Vector3(0.03 + math.random() * 0.03, 0.012, w.radius * 6.283 / n * 1.05), color = col, glow = col, energy = w.id == "chalk" and 0.9 or 0.25,
          yaw = -a, noshadow = true }, G.root)
    end
  end
  self.wards[#self.wards + 1] = ward
  A.play(w.id == "recorder" and "click" or w.sound, -2)
end

function Ars:ward_at(p, kind)
  for _, wd in ipairs(self.wards) do
    if wd.w.id == kind and U.fdist(p, wd.pos) <= wd.r then return true end
  end
  return false
end

function Ars:aura(w)
  local G = self.G
  A.play(w.sound, 3)
  if w.dur then
    self.censing = { w = w, t = w.dur, tick = 0 }
  else
    G.ring(G.player_pos(), w.radius, Color(1.0, 0.85, 0.4))
    for _, m in ipairs(targets_near(G, G.player_pos(), w.radius)) do m:apply(w.id, 1) end
  end
end

function Ars:shoot(w)
  local G = self.G
  A.play(w.sound, w.quiet and -4 or 4)
  if not w.quiet then G.make_noise(1.0) G.flash_light(G.player_eye() + G.look_dir() * 0.6, 6, 6, 0.07) end
  self.kick = 1
  local eye = G.player_eye()
  local f = G.look_dir()
  local right = f:cross(Vector3(0, 1, 0)):normalized()
  local up = right:cross(f)
  local hits = {}
  for i = 1, w.pellets do
    local d = (f + right * ((math.random() - 0.5) * 2 * w.spread) + up * ((math.random() - 0.5) * 2 * w.spread)):normalized()
    local wall = Physics.raycast(eye, eye + d * w.range, G.ray_exclude())
    local maxd = wall and wall.distance or w.range
    local best, bd = nil, maxd
    for _, m in ipairs(G.monsters) do
      if m:alive() and not (m.under) then
        local p = m:pos()
        -- ближайшая точка луча к вертикальной оси тела
        local hx, hz = p.x - eye.x, p.z - eye.z
        local horiz = d.x * d.x + d.z * d.z
        local t = horiz > 0.001 and (hx * d.x + hz * d.z) / horiz or 0
        if t > 0 and t < bd then
          local q = eye + d * t
          local dx, dz = q.x - p.x, q.z - p.z
          if dx * dx + dz * dz < 0.22 and q.y > p.y - 0.1 and q.y < p.y + m:height() + 0.1 then best, bd = m, t end
        end
      end
    end
    if best then hits[best] = (hits[best] or 0) + 1
    elseif wall and i <= 4 then
      G.spark(wall.position + wall.normal * 0.02)
    end
  end
  for m, n in pairs(hits) do m:apply(w.id, n, false) end
end

function Ars:melee(w)
  local G = self.G
  A.play("swing", 0)
  self.swing = 0.45
  self.swing_w = w
  G.after(0.17, function()
    local list = in_cone(G, w.range, 48)
    if list[1] then
      list[1].m:apply(w.id, 1)
      A.at("flesh", list[1].m:chest(), 4)
      G.shake(0.02, 0.15)
    end
  end)
end

-- нажатие ЛКМ
function Ars:fire()
  local s = self:slot()
  if not s or self.cd > 0 then return end
  local w, G = s.w, self.G
  if w.kind == "beam" then return end
  if w.ammo > 0 and s.ammo <= 0 then A.play("empty") G.toast("Пусто!", Color(1, 0.6, 0.4, 1)) return end
  if w.kind == "throw" then self:throw(w) s.ammo = s.ammo - 1 self.cd = 0.8 self.swing = 0.35
  elseif w.kind == "place" then self:place(w) s.ammo = s.ammo - 1 self.cd = 0.8 self.swing = 0.35
  elseif w.kind == "aura" then
    if w.ammo > 0 then s.ammo = s.ammo - 1 end
    self:aura(w) self.cd = w.cooldown or 2 self.swing = 0.35
  elseif w.kind == "gun" then self:shoot(w) s.ammo = s.ammo - 1 self.cd = w.rate
  elseif w.kind == "melee" then self:melee(w) self.cd = 0.65
  elseif w.kind == "use" then
    local list = in_cone(G, w.range, 25)
    if not list[1] then G.toast("Некому читать свиток", Color(0.8, 0.8, 0.8, 1)) return end
    s.ammo = s.ammo - 1
    self.cd = 2.5
    self.swing = 0.35
    A.play(w.sound, 4, 0.8)
    G.ring(list[1].m:pos(), 1.6, Color(1.0, 0.8, 0.3))
    list[1].m:apply(w.id, 1)
  elseif w.kind == "passive" then
    self.cd = 8
    A.play(w.sound, 0, 1.3)
    G.ring(G.player_pos(), w.radius + 1, Color(0.5, 0.9, 1.0))
    for _, m in ipairs(targets_near(G, G.player_pos(), w.radius + 1)) do m:apply(w.id, 1) end
  end
end

function Ars:beam_tick(w, dt)
  local G = self.G
  for _, e in ipairs(in_cone(G, w.range, w.angle)) do
    local m = e.m
    m.beam_t = (m.beam_t or 0) + dt
    if w.id == "uvlamp" then m.uv = 0.2 end
    if w.id == "flamer" then m.burning = 0.3 end
    if w.id == "cross" or w.id == "mirror" then
      -- удержание наступает после короткой выдержки
      if m.beam_t > 0.6 and m.held <= 0 then
        m.beam_t = 0
        m:apply(w.id, 0.4)
      end
    elseif m.beam_t > 0.25 then
      m.beam_t = 0
      m:apply(w.id, 0.25, true)
    end
  end
end

function Ars:update(dt, holding)
  local G = self.G
  self.cd = self.cd - dt
  local s = self:slot()

  -- луч
  local beam = false
  for i, sl in ipairs(self.slots) do
    local w = sl.w
    if w.kind == "beam" then
      local active = holding and i == self.cur and (w.fuel and sl.ammo > 0 or (not w.fuel and sl.charge > 0.05))
      if active then
        beam = w
        if w.fuel then
          self.fuel_acc = (self.fuel_acc or 0) + dt * 12
          while self.fuel_acc >= 1 and sl.ammo > 0 do sl.ammo = sl.ammo - 1 self.fuel_acc = self.fuel_acc - 1 end
        else
          sl.charge = math.max(0, sl.charge - dt * (w.battery and 6 or 1))
        end
        self:beam_tick(w, dt)
      elseif w.charge then
        sl.charge = math.min(sl.max, sl.charge + dt * 0.5)
      end
    end
  end
  self:beam_fx(beam)

  -- снаряды
  for i = #self.shots, 1, -1 do
    local p = self.shots[i]
    p.t = p.t + dt
    local old = p.pos
    p.vel = p.vel - Vector3(0, 9.8 * dt, 0)
    local new = old + p.vel * dt
    local hit = nil
    local r = Physics.raycast(old, new, G.ray_exclude())
    if r then hit = r.position end
    for _, m in ipairs(G.monsters) do
      if m:alive() and not m.under then
        local mp = m:pos()
        if U.fdist(new, mp) < 0.55 and new.y > mp.y - 0.1 and new.y < mp.y + m:height() + 0.2 then hit = new break end
      end
    end
    if new.y <= 0.05 then hit = Vector3(new.x, 0.05, new.z) end
    p.pos = new
    p.node.position = new
    p.node.rotation = Vector3(p.t * 9, p.t * 4, 0)
    if hit or p.t > 3 then
      self:burst(p.w, hit or new)
      p.node:queue_free()
      table.remove(self.shots, i)
    end
  end

  -- круги и приманки
  for i = #self.wards, 1, -1 do
    local wd = self.wards[i]
    wd.t = wd.t - dt
    local w = wd.w
    if w.lure then
      wd.voice = wd.voice - dt
      if wd.voice <= 0 then wd.voice = 5 A.at(w.sound, wd.pos, 4) end
      for _, m in ipairs(G.monsters) do
        if m:alive() and m.d.weak[w.id] and U.fdist(m:pos(), wd.pos) < w.radius + 3 and not wd.hit[m] then
          wd.hit[m] = true
          m.lure = { pos = wd.pos, t = w.hold + 4 }
          m.alert = 20
          G.toast("Идёт на приманку:  " .. m.d.name, Color(0.7, 1, 0.8, 1))
        end
      end
    else
      for _, m in ipairs(G.monsters) do
        if m:alive() and not wd.hit[m] and not m.under and m.d.move ~= "fly" and U.fdist(m:pos(), wd.pos) <= wd.r then
          wd.hit[m] = true
          m:apply(w.id, 1)
        elseif m:alive() and not wd.hit[m] and m.d.move == "fly" and m.d.weak[w.id] and U.fdist(m:pos(), wd.pos) <= wd.r then
          wd.hit[m] = true
          m:apply(w.id, 1)
        end
      end
    end
    if wd.t <= 0 then
      for _, n in ipairs(wd.nodes) do n:queue_free() end
      table.remove(self.wards, i)
    end
  end

  -- шашки и дым
  for i = #self.clouds, 1, -1 do
    local c = self.clouds[i]
    c.t = c.t - dt
    c.tick = c.tick - dt
    if c.light then
      c.light.light_energy = 5 + math.random() * 2.5
      if math.random() < 0.3 then G.spark(c.pos, Color(1, 0.35, 0.2)) end
    end
    if c.tick <= 0 then
      c.tick = 1.2
      for _, m in ipairs(targets_near(G, c.pos, c.w.radius)) do
        if c.w.light then
          if m.d.weak.flare and m.held <= 0 and m.flee <= 0 then m:apply(c.w.id, 1) end
        else
          m:apply(c.w.id, 0.5, true)
          if not m.d.immune[c.w.id] and not m.d.weak[c.w.id] then m.stun = math.max(m.stun, 0.3) end
        end
      end
    end
    if c.t <= 0 then
      if c.light then c.light:queue_free() end
      for _, n in ipairs(c.nodes) do n:queue_free() end
      table.remove(self.clouds, i)
    end
  end

  -- кадило
  if self.censing then
    local c = self.censing
    c.t = c.t - dt
    c.tick = c.tick - dt
    if c.tick <= 0 then
      c.tick = 1.0
      G.smoke_puff(G.player_pos() + U.forward(G.player_yaw()) * 0.8)
      for _, m in ipairs(targets_near(G, G.player_pos(), c.w.radius)) do m:apply(c.w.id, 0.5, true) end
    end
    if c.t <= 0 then self.censing = nil end
  end

  -- оберег
  for _, sl in ipairs(self.slots) do
    if sl.w.kind == "passive" then
      self.tumar_t = (self.tumar_t or 0) - dt
      if self.tumar_t <= 0 then
        self.tumar_t = 2.5
        for _, m in ipairs(targets_near(G, G.player_pos(), sl.w.radius)) do
          if m.d.weak.tumar then m:apply("tumar", 0.5, true) end
        end
      end
    end
  end

  -- анимация рук
  if self.view then
    self.raise = math.max(0, (self.raise or 0) - dt * 4)
    self.kick = math.max(0, (self.kick or 0) - dt * 5)
    self.swing = math.max(0, self.swing - dt)
    local sw = math.sin(U.clamp(1 - self.swing / 0.45, 0, 1) * math.pi) * (self.swing > 0 and 1 or 0)
    local bob = G.bob()
    local melee = s and s.w.kind == "melee"
    self.view.position = Vector3(0.21 + bob.x - sw * (melee and 0.22 or 0.02), -0.18 + bob.y - self.raise * 0.3 + sw * (melee and 0.05 or 0.02),
      -0.48 + self.kick * 0.07 - sw * 0.12 - (beam and 0.08 or 0))
    self.view.rotation = Vector3(-sw * (melee and 1.3 or 0.4) + self.kick * 0.35, sw * (melee and 0.8 or 0), sw * (melee and 0.5 or 0))
  end
end

function Ars:beam_fx(w)
  local G = self.G
  if not self.beam_light then
    self.beam_light = Node.new("SpotLight3D")
    self.beam_light.light_energy = 0
    self.beam_light.spot_range = 12
    G.camera:add_child(self.beam_light)
    self.beam_light.position = Vector3(0.18, -0.15, -0.5)
  end
  local l = self.beam_light
  if not w then
    l.light_energy = 0
    A.loop("beam", nil)
    return
  end
  local col, e, sound = Color(1, 0.9, 0.6), 6, "choir"
  if w.id == "uvlamp" then col, e, sound = Color(0.45, 0.1, 1.0), 14, "buzz"
  elseif w.id == "flamer" then col, e, sound = Color(1.0, 0.5, 0.15), 12 + math.random() * 6, "fire"
  elseif w.id == "mirror" then col, e = Color(0.75, 0.85, 1.0), 7 end
  l.light_color = col
  l.light_energy = e
  l.spot_angle = w.angle
  l.spot_range = w.range + 2
  A.loop("beam", sound, -4)
  if w.id == "flamer" then
    local f = G.look_dir()
    for i = 1, 2 do
      G.flame(G.player_eye() + f * 0.6 - Vector3(0, 0.15, 0), f * (6 + math.random() * 3) + Vector3(math.random() - 0.5, math.random() - 0.3, math.random() - 0.5) * 1.4)
    end
  end
end

return Ars
