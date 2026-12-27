-- Четыре хранителя. Каждый босс: {name, hp, max, x,y,z, update(g,dt), reset()}.
local U = require("res://scripts/util.lua")
local E = require("res://scripts/entities.lua")
local TAU = U.TAU

local B = {}

-- ───────────── метки и волны ─────────────
local function flat(parent, kind, color)
  local m = MeshInstance3D.new("fx")
  if kind == "ring" then m.mesh = 7 m.inner_radius = 0.9 m.outer_radius = 1.0
  elseif kind == "disc" then m.mesh = 4 m.top_radius = 1 m.bottom_radius = 1 m.height = 0.06
  else m.mesh = 1 m.size = Vector3(1, 0.06, 1) end
  m.albedo_color = color
  m.emission = Color(color.r, color.g, color.b)
  m.emission_energy = 2.2
  m.transparency = 1
  m.cast_shadow = false
  m.visible = false
  parent:add_child(m)
  return m
end

local function kit(w)
  local holder = w.root
  local k = { waves = {}, pool = {}, falls = {} }
  -- расходящаяся ударная волна: надо перепрыгнуть
  function k.wave(x, y, z, speed, maxR, color)
    local n = table.remove(k.pool) or flat(holder, "ring", color or Color(1.0, 0.7, 0.2, 0.85))
    n.visible = true
    k.waves[#k.waves + 1] = { x = x, y = y, z = z, r = 1, speed = speed, max = maxR, n = n }
  end
  function k.clear()
    for _, v in ipairs(k.waves) do v.n.visible = false k.pool[#k.pool + 1] = v.n end
    k.waves = {}
  end
  function k.update(g, dt)
    local p = g.player
    for i = #k.waves, 1, -1 do
      local v = k.waves[i]
      v.r = v.r + v.speed * dt
      v.n.position = Vector3(v.x, v.y + 0.12, v.z)
      v.n.scale = Vector3(v.r, 4, v.r)
      if p.y < v.y + 0.55 and p.y > v.y - 1.5 and math.abs(U.dist2(p.x, p.z, v.x, v.z) - v.r) < 0.55 then p:hurt(g, v.x, v.z) end
      if v.r > v.max then
        v.n.visible = false
        k.pool[#k.pool + 1] = v.n
        table.remove(k.waves, i)
      end
    end
  end
  return k
end

local function register(w, boss)
  local e = { x = boss.x, y = boss.y, z = boss.z, range = 1e9, always = true, boss = true }
  e.update = function(_, g, dt)
    if boss.done then return end
    boss.kit.update(g, dt)
    boss.update(g, dt)
    e.x, e.y, e.z = boss.wx or boss.x, boss.wy or boss.y, boss.wz or boss.z
    e.hitR, e.hitH = boss.hitR, boss.hitH
  end
  e.hit = function(_, g, kind) if not boss.done and boss.hit then boss.hit(g, kind) end end
  e.reset = function() boss.reset() end
  E.add(w, e)
  w.boss = boss
  return boss
end

local function damage(g, boss)
  boss.hp = boss.hp - 1
  g.sfx("bosshit")
  g.shake(0.6)
  g.fx.burst(boss.wx or boss.x, boss.wy or boss.y, boss.wz or boss.z, "magic")
  -- за каждый удачный удар герою возвращается сердечко
  g.player.hp = math.min(g.player.maxHp, g.player.hp + 1)
  if boss.hp <= 0 then
    boss.done = true
    boss.kit.clear()
    g.bossDefeated(boss)
    return true
  end
  return false
end

-- ═════════ 1. Бум-Бума, барабанщик ═════════
function B.drummer(w, cx, cy, cz)
  local bz = cz - 11
  local root = U.node(w.root, cx, cy, bz)
  local body = U.node(root)
  U.model(body, "ape_body", 0, 0, 0)
  local head = U.node(body, 0, 3.6, 0.35)
  U.model(head, "ape_head", 0, 0, 0)
  U.model(head, "ape_feathers", 0, 0.1, -0.2)
  local armR = U.model(body, "ape_arm_r", 2.1, 3.1, 0)
  local armL = U.model(body, "ape_arm_l", -2.1, 3.1, 0)
  local drum = U.model(root, "drum", 0, 0, 2.5, 1.25)
  w:collider({ x = cx, y = cy + 4.5, z = bz - 0.6, r = 2.1, h = 4.5 })

  local boss = { name = "Бум-Бума, Хранитель Голоса", max = 4, hp = 4, x = cx, y = cy, z = bz, hitR = 2.2, hitH = 2.4 }
  boss.kit = kit(w)
  local st, t, beat, nuts, golden = "intro", 0, 0, {}, nil
  local function set(s) st, t, beat = s, 0, 0 end

  local function clearNuts()
    for _, n in ipairs(nuts) do n.node:queue_free() n.mark.visible = false n.mark:queue_free() end
    nuts = {}
    if golden then E.kill(golden) golden = nil end
  end

  local function throwNut(g, tx, tz)
    local n = U.model(w.root, "coconut", cx, cy + 6, bz)
    local mark = flat(w.root, "disc", Color(1.0, 0.2, 0.1, 0.45))
    mark.visible = true
    mark.position = Vector3(tx, cy + 0.08, tz)
    nuts[#nuts + 1] = { node = n, mark = mark, t = 0, T = 1.25, tx = tx, tz = tz }
    g.sfx("throw")
  end

  local function throwGolden(g)
    local a = (g.time * 1.7) % 2 - 1
    local tx, tz = cx + a * 5, cz + 2
    local n = U.model(w.root, "coconut_gold", cx, cy + 6, bz)
    local e = { x = cx, y = cy + 6, z = bz, node = n, range = 1e9, always = true, hitR = 0.6, t = 0, state = "fall" }
    e.update = function(e, g2, dt)
      e.t = e.t + dt
      if e.state == "fall" then
        local k = math.min(1, e.t / 1.3)
        e.x, e.z = U.lerp(cx, tx, k), U.lerp(bz, tz, k)
        e.y = U.lerp(cy + 6, cy + 0.7, k) + math.sin(k * math.pi) * 6
        if k >= 1 then e.state, e.t = "lie", 0 g2.sfx("thud") end
      elseif e.state == "lie" then
        e.y = cy + 0.7 + math.abs(math.sin(g2.time * 4)) * 0.2
        if e.t > 6 then E.kill(e) golden = nil return end
      else
        local k = math.min(1, e.t / 0.6)
        e.x, e.z = U.lerp(e.sx, cx, k), U.lerp(e.sz, bz + 0.6, k)
        e.y = U.lerp(cy + 0.7, cy + 4.6, k) + math.sin(k * math.pi) * 2
        if k >= 1 then
          E.kill(e)
          golden = nil
          set("stun")
          g2.sfx("bosshit")
          g2.shake(0.4)
          g2.hint("Он оглушён! Бей вихрем по голове!")
          return
        end
      end
      e.node.position = Vector3(e.x, e.y, e.z)
      e.node.rotation = Vector3(e.t * 5, e.t * 3, 0)
    end
    e.hit = function(e, g2)
      if e.state == "lie" then e.state, e.t, e.sx, e.sz = "back", 0, e.x, e.z g2.sfx("pop") end
    end
    golden = E.add(w, e)
    g.hint("Золотой кокос! Отбей его вихрем обратно!")
  end

  boss.reset = function()
    boss.hp = boss.max
    boss.kit.clear()
    clearNuts()
    set("intro")
  end

  boss.update = function(g, dt)
    t = t + dt
    local p = g.player
    local fury = boss.max - boss.hp
    local armA, armB, lean, hy, hz = 0, 0, 0, 3.6, 0.35
    boss.wx, boss.wy, boss.wz = cx, cy + 5, bz
    if st == "intro" then
      if t > 1.5 then set("drum") end
    elseif st == "drum" then
      local period = 1.45 - fury * 0.14
      local phase = (t % period) / period
      local side = math.floor(t / period) % 2
      local lift = phase < 0.75 and U.smooth(phase / 0.75) or 1 - U.smooth((phase - 0.75) / 0.25)
      armA = side == 0 and -2.2 * lift - 0.3 or -0.5
      armB = side == 1 and -2.2 * lift - 0.3 or -0.5
      if math.floor(t / period) > beat then
        beat = math.floor(t / period)
        boss.kit.wave(cx, cy, bz + 2.5, 8 + fury * 1.1, 30)
        g.sfx("drum")
        g.shake(0.18)
        if beat >= 4 + fury then set("throw") end
      end
    elseif st == "throw" then
      local period = 0.85 - fury * 0.08
      armA = -2.6 + math.sin(t * TAU / period) * 1.3
      lean = math.sin(t * TAU / period) * 0.12
      if math.floor(t / period) > beat then
        beat = math.floor(t / period)
        if beat <= 3 + fury then
          throwNut(g, p.x + p.vx * 0.5, p.z + p.vz * 0.5)
        elseif beat == 5 + fury and not golden then
          throwGolden(g)
        end
      end
      if beat > 5 + fury and not golden and #nuts == 0 then set("drum") end
      if t > 14 then set("drum") end
    elseif st == "stun" then
      local k = U.smooth(t / 0.5) * (1 - U.smooth((t - 4.6) / 0.6))
      lean = k * 0.75
      hy, hz = 3.6 - k * 2.2, 0.35 + k * 2.6
      armA, armB = k * -0.9, k * -0.9
      boss.wx, boss.wy, boss.wz = cx, cy + 1.6, bz + 0.35 + k * 4.2
      if t > 5.4 then set("drum") end
    elseif st == "roar" then
      armA, armB = -2.8, -2.8
      root.position = Vector3(cx + math.sin(t * 40) * 0.12, cy, bz)
      if t > 1.4 then root.position = Vector3(cx, cy, bz) set("drum") end
    end
    armR.rotation = Vector3(armA, 0, 0)
    armL.rotation = Vector3(armB, 0, 0)
    body.rotation = Vector3(lean * 0.55, 0, 0)
    head.position = Vector3(0, hy, hz + (st == "stun" and lean * 1.2 or 0))
    head.rotation = Vector3(st == "stun" and 0.2 or math.sin(t * 3) * 0.08, math.atan(p.x - cx, p.z - bz) * 0.5, st == "stun" and math.sin(t * 6) * 0.15 or 0)
    drum.visible = st ~= "stun"
    for i = #nuts, 1, -1 do
      local n = nuts[i]
      n.t = n.t + dt
      local k = math.min(1, n.t / n.T)
      local x, z = U.lerp(cx, n.tx, k), U.lerp(bz, n.tz, k)
      local y = U.lerp(cy + 6, cy + 0.4, k) + math.sin(k * math.pi) * 6
      n.node.position = Vector3(x, y, z)
      n.node.rotation = Vector3(n.t * 6, n.t * 4, 0)
      n.mark.scale = Vector3(1.4, 1, 1.4)
      if k >= 1 then
        if U.dist2(p.x, p.z, n.tx, n.tz) < 1.7 and p.y < cy + 1.4 then p:hurt(g, n.tx, n.tz) end
        g.fx.burst(n.tx, cy + 0.3, n.tz, "dust")
        g.sfx("thud")
        n.node:queue_free()
        n.mark:queue_free()
        table.remove(nuts, i)
      end
    end
  end

  boss.hit = function(g, kind)
    if st ~= "stun" then return end
    if not damage(g, boss) then
      set("roar")
      g.sfx("roar")
    else
      clearNuts()
    end
  end
  boss.state = function() return st end
  boss.golden = function() return golden end
  return register(w, boss)
end

-- ═════════ 2. Квакуша, царица топей ═════════
function B.frog(w, cx, cy, cz)
  local root = U.node(w.root, cx, cy, cz - 7)
  local body = U.node(root)
  U.model(body, "frog_body", 0, 0, 0)
  U.model(body, "frog_eye", -0.95, 3.1, 1.15)
  U.model(body, "frog_eye", 0.95, 3.1, 1.15)
  U.model(body, "hat_crown", 0, 3.45, 0.1, 2.2)
  local tongue = U.model(root, "frog_tongue", 0, 1.8, 2)
  tongue.visible = false
  local shadow = flat(w.root, "disc", Color(0.05, 0.0, 0.1, 0.55))
  local line = flat(w.root, "box", Color(1.0, 0.25, 0.4, 0.4))

  local boss = { name = "Квакуша, Хранительница Тепла", max = 4, hp = 4, x = cx, y = cy, z = cz - 7, hitR = 2.4, hitH = 2.6 }
  boss.kit = kit(w)
  local st, t, count = "intro", 0, 0
  local fx_, fz_ = cx, cz - 7
  local sx, sz, tx, tz = fx_, fz_, fx_, fz_
  local yaw, height = 0, 0
  local function set(s) st, t = s, 0 end

  boss.reset = function()
    boss.hp = boss.max
    boss.kit.clear()
    fx_, fz_, height, count = cx, cz - 7, 0, 0
    shadow.visible, line.visible, tongue.visible = false, false, false
    set("intro")
  end

  boss.update = function(g, dt)
    t = t + dt
    local p = g.player
    local fury = boss.max - boss.hp
    local sq = 0
    if st == "intro" then
      if t > 1.6 then set("aim") count = 0 end
    elseif st == "aim" then
      sq = U.smooth(t / 0.55) * 0.25
      yaw = U.lerpAngle(yaw, math.atan(p.x - fx_, p.z - fz_), dt * 8)
      if t > 0.75 - fury * 0.1 then
        sx, sz = fx_, fz_
        local dx, dz = p.x - cx, p.z - cz
        local d = math.sqrt(dx * dx + dz * dz)
        local k = d > 11 and 11 / d or 1
        tx, tz = cx + dx * k, cz + dz * k
        set("jump")
        g.sfx("boing")
      end
    elseif st == "jump" then
      local T = 1.15 - fury * 0.07
      local k = math.min(1, t / T)
      fx_, fz_ = U.lerp(sx, tx, k), U.lerp(sz, tz, k)
      height = math.sin(k * math.pi) * 9
      sq = -0.15
      shadow.visible = true
      shadow.position = Vector3(tx, cy + 0.08, tz)
      local r = 1 + k * 2.2
      shadow.scale = Vector3(r, 1, r)
      if k >= 1 then
        height = 0
        shadow.visible = false
        g.sfx("thud")
        g.shake(0.6)
        boss.kit.wave(fx_, cy, fz_, 9 + fury, 22, Color(0.35, 0.9, 1.0, 0.85))
        if U.dist2(p.x, p.z, fx_, fz_) < 3.0 and p.y < cy + 2.5 then p:hurt(g, fx_, fz_) end
        count = count + 1
        set("landed")
      end
    elseif st == "landed" then
      sq = math.max(0, 0.35 - t) * 1.2
      if t > 0.9 - fury * 0.08 then
        if count >= 3 then set("tongueAim") count = 0 else set("aim") end
      end
    elseif st == "tongueAim" then
      yaw = t < 0.6 and U.lerpAngle(yaw, math.atan(p.x - fx_, p.z - fz_), dt * 9) or yaw
      line.visible = true
      line.position = Vector3(fx_ + math.sin(yaw) * 8, cy + 0.09, fz_ + math.cos(yaw) * 8)
      line.rotation = Vector3(0, yaw, 0)
      line.scale = Vector3(1.3, 1, 13)
      if t > 0.95 - fury * 0.08 then set("tongue") g.sfx("throw") end
    elseif st == "tongue" then
      local len = t < 0.18 and t / 0.18 * 13 or (t < 0.4 and 13 or math.max(0, 13 * (1 - (t - 0.4) / 0.25)))
      line.visible = false
      tongue.visible = true
      tongue.scale = Vector3(2, 2, math.max(0.1, len))
      local dx, dz = math.sin(yaw), math.cos(yaw)
      local along = (p.x - fx_) * dx + (p.z - fz_) * dz
      local across = math.abs((p.x - fx_) * dz - (p.z - fz_) * dx)
      if along > 1 and along < len + 2 and across < 0.85 and p.y < cy + 1.6 then p:hurt(g, fx_, fz_) end
      if t > 0.7 then
        tongue.visible = false
        count = count + 1
        if count >= 2 then
          set("tired")
          count = 0
          g.hint("Квакуша устала! Атакуй брюшко!")
        else set("tongueAim") end
      end
    elseif st == "tired" then
      sq = 0.2 + math.sin(t * 5) * 0.05
      if t > 5 then set("aim") count = 0 end
    elseif st == "hurt" then
      sq = math.sin(t * 20) * 0.2
      if t > 1.2 then
        set("aim")
        count = 0
        for i = -1, 1, 2 do E.bug(w, fx_ + i * 4, cy, fz_, 1, 0, 2) end
      end
    end
    root.position = Vector3(fx_, cy + height, fz_)
    root.rotation = Vector3(0, yaw, 0)
    body.scale = Vector3(1 + sq * 0.6, 1 - sq, 1 + sq * 0.6)
    body.rotation = Vector3(st == "tired" and -0.18 or 0, 0, st == "tired" and math.sin(t * 2) * 0.06 or 0)
    boss.wx, boss.wy, boss.wz = fx_, cy + 1.4 + height, fz_
    if st ~= "jump" and st ~= "tired" and st ~= "hurt" and U.dist2(p.x, p.z, fx_, fz_) < 2.5 and p.y < cy + 2.6 then p:hurt(g, fx_, fz_) end
  end

  boss.hit = function(g, kind)
    if st ~= "tired" then return end
    if not damage(g, boss) then set("hurt") g.sfx("roar") else shadow.visible, line.visible = false, false end
  end
  boss.state = function() return st end
  return register(w, boss)
end

-- ═════════ 3. Кузьмич, жук-кузнец ═════════
function B.beetle(w, cx, cy, cz)
  local root = U.node(w.root, cx, cy, cz - 8)
  local body = U.node(root)
  U.model(body, "beetle_body", 0, 0, 0)
  local core = U.model(body, "beetle_core", 0, 3.0, -0.6)
  U.model(body, "beetle_head", 0, 1.35, 2.2)
  local legs = {}
  for _, s in ipairs({ -1, 1 }) do
    for i, z in ipairs({ -1.8, -0.3, 1.2 }) do
      legs[#legs + 1] = { n = U.model(body, s > 0 and "beetle_leg_r" or "beetle_leg_l", s * 1.6, 1.1, z), s = s, i = i }
    end
  end
  local line = flat(w.root, "box", Color(1.0, 0.35, 0.05, 0.4))
  local back = w:collider({ x = cx, y = -200, z = cz, r = 2.2, h = 1.2, dynamic = true })

  local boss = { name = "Кузьмич, Хранитель Движения", max = 4, hp = 4, x = cx, y = cy, z = cz - 8, hitR = 2.6, hitH = 3.5 }
  boss.kit = kit(w)
  local st, t = "intro", 0
  local bx, bz, yaw = cx, cz - 8, 0
  local fires, fireT = {}, 0
  local function set(s) st, t = s, 0 end

  -- каменные столбы: жук врезается в них и глохнет
  local pillars = {}
  local function buildPillar(px, pz)
    local n = U.model(w.root, "column", px, cy, pz, 1.35)
    local col = w:collider({ x = px, y = cy + 6, z = pz, r = 1.0, h = 6, dynamic = true })
    pillars[#pillars + 1] = { x = px, z = pz, n = n, col = col, up = true }
  end
  for i = 0, 3 do
    local a = i / 4 * TAU + TAU / 8
    buildPillar(cx + math.cos(a) * 8, cz + math.sin(a) * 8)
  end
  local function raise()
    for _, p in ipairs(pillars) do p.up, p.col.on, p.n.visible = true, true, true end
  end

  local function damageNow(g)
    if st ~= "stun" then return end
    back.on = false
    g.player:bounce(14)
    local dx, dz = g.player.x - bx, g.player.z - bz
    local d = math.max(0.1, math.sqrt(dx * dx + dz * dz))
    g.player.vx, g.player.vz = dx / d * 9, dz / d * 9
    g.player.knock = 0.35
    if not damage(g, boss) then set("rage") g.sfx("roar") else line.visible = false end
  end
  back.onPound = damageNow

  local function clearFires()
    for _, f in ipairs(fires) do f.n:queue_free() end
    fires = {}
  end

  boss.reset = function()
    boss.hp = boss.max
    boss.kit.clear()
    bx, bz = cx, cz - 8
    line.visible = false
    back.on = false
    raise()
    clearFires()
    set("intro")
  end

  boss.update = function(g, dt)
    t = t + dt
    local p = g.player
    local fury = boss.max - boss.hp
    local speed, lift, shake = 0, 0, 0
    if st == "intro" then
      if t > 1.6 then set("aim") end
    elseif st == "aim" then
      yaw = U.lerpAngle(yaw, math.atan(p.x - bx, p.z - bz), math.min(1, dt * (t < 0.8 and 6 or 0)))
      line.visible = true
      line.position = Vector3(bx + math.sin(yaw) * 11, cy + 0.09, bz + math.cos(yaw) * 11)
      line.rotation = Vector3(0, yaw, 0)
      line.scale = Vector3(3.6, 1, 20)
      shake = t > 0.7 and 0.08 or 0
      if t > 1.25 - fury * 0.12 then set("charge") line.visible = false g.sfx("roar") end
    elseif st == "charge" then
      speed = 17 + fury * 2.5
      bx, bz = bx + math.sin(yaw) * speed * dt, bz + math.cos(yaw) * speed * dt
      if U.dist2(p.x, p.z, bx, bz) < 2.7 and p.y < cy + 2.2 then p:hurt(g, bx, bz) end
      fireT = fireT - dt
      if fury > 0 and fireT <= 0 then
        fireT = 0.14
        local n = U.model(w.root, "flame", bx, cy, bz, 0.7, 0.45, 0.7)
        fires[#fires + 1] = { n = n, x = bx, z = bz, life = 2.6 + fury }
      end
      for _, pl in ipairs(pillars) do
        if pl.up and U.dist2(bx, bz, pl.x, pl.z) < 3.0 then
          pl.up, pl.col.on, pl.n.visible = false, false, false
          g.fx.burst(pl.x, cy + 2, pl.z, "dust")
          g.fx.burst(pl.x, cy + 4, pl.z, "dust")
          g.sfx("thud")
          g.shake(0.8)
          bx, bz = bx - math.sin(yaw) * 0.8, bz - math.cos(yaw) * 0.8
          set("stun")
          g.hint("Оглушён! Запрыгни на спину и ударь сверху (C)")
          break
        end
      end
      if st == "charge" and (U.dist2(bx, bz, cx, cz) > 12 or t > 1.6) then
        local dx, dz = bx - cx, bz - cz
        local d = math.sqrt(dx * dx + dz * dz)
        if d > 12 then bx, bz = cx + dx / d * 12, cz + dz / d * 12 end
        set("rest")
      end
    elseif st == "rest" then
      if t > 0.8 - fury * 0.1 then
        local any = false
        for _, pl in ipairs(pillars) do any = any or pl.up end
        if not any then raise() g.sfx("gate") end
        set("aim")
      end
    elseif st == "stun" then
      lift = -0.55
      if t > 5 then back.on = false set("aim") end
    elseif st == "rage" then
      shake = 0.15
      if t > 0.5 and not boss.waved then boss.waved = true boss.kit.wave(bx, cy, bz, 10, 26) g.shake(0.5) end
      if t > 1.6 then boss.waved = false set("aim") end
    end
    if st == "stun" and t > 0.3 then
      back.on, back.x, back.y, back.z = true, bx - math.sin(yaw) * 0.6, cy + 1.6, bz - math.cos(yaw) * 0.6
    else
      back.on = false
    end
    root.position = Vector3(bx + math.sin(g.time * 50) * shake, cy + lift, bz)
    root.rotation = Vector3(0, yaw, st == "stun" and math.sin(t * 3) * 0.04 or 0)
    local run = st == "charge" and 28 or (st == "stun" and 0 or 5)
    for i, l in ipairs(legs) do
      l.n.rotation = Vector3(math.sin(g.time * run + l.i * 2.1) * 0.35, 0, l.s * (st == "stun" and 0.45 or math.cos(g.time * run + l.i * 2.1) * 0.12))
    end
    local pulse = st == "stun" and 1.3 + math.sin(t * 8) * 0.25 or 1
    core.scale = Vector3(pulse, pulse, pulse)
    boss.wx, boss.wy, boss.wz = bx, cy + 2, bz
    for i = #fires, 1, -1 do
      local f = fires[i]
      f.life = f.life - dt
      if U.dist2(p.x, p.z, f.x, f.z) < 0.8 and p.y < cy + 0.8 then p:hurt(g, f.x, f.z) end
      if f.life <= 0 then f.n:queue_free() table.remove(fires, i) end
    end
    if (st == "aim" or st == "rest") and U.dist2(p.x, p.z, bx, bz) < 2.6 and p.y < cy + 2.2 then p:hurt(g, bx, bz) end
  end

  boss.state = function() return st end
  boss.pillars = pillars
  return register(w, boss)
end

-- ═════════ 4. Морок ═════════
function B.morok(w, cx, cy, cz)
  local root = U.node(w.root, cx, cy + 3, cz - 13)
  local body = U.node(root)
  U.model(body, "morok_body", 0, 1.5, 0)
  local head = U.node(body, 0, 3.0, 0)
  U.model(head, "morok_head", 0, 0, 0)
  local heart = U.model(body, "heart_gem", 0, 1.6, 1.2, 1.1)
  local hands = {
    { n = U.model(w.root, "morok_hand", cx - 7, cy + 4, cz - 11, 1.6), side = -1 },
    { n = U.model(w.root, "morok_hand", cx + 7, cy + 4, cz - 11, 1.6), side = 1 },
  }
  local mark = flat(w.root, "disc", Color(0.6, 0.1, 1.0, 0.5))
  local beams = {}
  for i = 1, 3 do beams[i] = flat(w.root, "box", Color(0.75, 0.2, 1.0, 0.75)) end

  local boss = { name = "Морок, забытый росток", max = 10, hp = 10, x = cx, y = cy, z = cz - 13, hitR = 2, hitH = 3 }
  boss.kit = kit(w)
  local st, t, count, phase = "intro", 0, 0, 1
  local orbs = {}
  local ax, az, hand = 0, 0, 1
  local beamA, shotT, calm = 0, 0, 0
  local function set(s) st, t = s, 0 end

  local function clearOrbs()
    for _, o in ipairs(orbs) do if not o.dead then E.kill(o) end end
    orbs = {}
  end

  local function shoot(g, angle, light)
    local x, y, z = cx, cy + 4, cz - 11
    local p = g.player
    local d = math.max(1, U.dist2(p.x, p.z, x, z))
    local base = math.atan(p.x - x, p.z - z) + angle
    local sp = light and 7 or 9
    local T = d / sp
    local n = U.model(w.root, light and "orb_light" or "orb", x, y, z, light and 1.5 or 1.1)
    local e = { x = x, y = y, z = z, node = n, range = 1e9, always = true, life = T + 3, vx = math.sin(base) * sp, vz = math.cos(base) * sp, vy = (cy + 0.8 - y) / T, light = light, hitR = light and 0.9 or 0.5 }
    e.update = function(e, g2, dt)
      e.life = e.life - dt
      e.x, e.y, e.z = e.x + e.vx * dt, e.y + e.vy * dt, e.z + e.vz * dt
      if e.y < cy + 0.8 and not e.back then e.y, e.vy = cy + 0.8, 0 end
      e.node.position = Vector3(e.x, e.y, e.z)
      if e.back then
        if U.dist2(e.x, e.z, cx, cz - 13) < 2.6 then
          E.kill(e)
          if damage(g2, boss) then return end
          if boss.hp <= 7 then
            clearOrbs()
            phase = 2
            set("shift")
            g2.hint("Морок бьёт руками! Атакуй руку, когда она застрянет")
          else set("hurt") end
        end
      else
        local q = g2.player
        if U.dist2(e.x, e.z, q.x, q.z) < 0.8 and math.abs(q.y + 0.6 - e.y) < 0.9 then q:hurt(g2, e.x - e.vx, e.z - e.vz) E.kill(e) return end
      end
      if e.life <= 0 then E.kill(e) end
    end
    e.hit = function(e, g2)
      if e.back then return end
      if not e.light then g2.fx.burst(e.x, e.y, e.z, "poof") E.kill(e) return end
      e.back = true
      local dx, dy, dz = cx - e.x, cy + 4.5 - e.y, cz - 13 - e.z
      local T2 = math.sqrt(dx * dx + dz * dz) / 22
      e.vx, e.vy, e.vz, e.life = dx / T2, dy / T2, dz / T2, 3
      g2.sfx("chime")
    end
    orbs[#orbs + 1] = E.add(w, e)
  end

  boss.reset = function()
    clearOrbs()
    boss.kit.clear()
    mark.visible = false
    for _, b in ipairs(beams) do b.visible = false end
    if phase == 1 then boss.hp = boss.max elseif phase == 2 then boss.hp = 7 else boss.hp = 3 end
    set("intro")
  end

  boss.update = function(g, dt)
    t = t + dt
    local p = g.player
    local bob = math.sin(g.time * 1.4) * 0.4
    local rx, ry, rz = cx, cy + 3 + bob, cz - 13
    local hp = { { cx - 7, cy + 4 + bob, cz - 11 }, { cx + 7, cy + 4 - bob, cz - 11 } }
    boss.wx, boss.wy, boss.wz = rx, cy + 4, rz
    for i = #orbs, 1, -1 do if orbs[i].dead then table.remove(orbs, i) end end

    if st == "intro" then
      if t > 1.8 then set(phase == 1 and "volley" or phase == 2 and "slamAim" or "weak") count = 0 end
    elseif st == "volley" then
      local period = 1.25 - (10 - boss.hp) * 0.08
      if math.floor(t / period) > count then
        count = math.floor(t / period)
        if count % 4 == 0 then
          shoot(g, 0, true)
          g.hint("Отбей зелёную сферу вихрем!")
        else
          local n = count % 4 == 2 and 2 or 1
          for i = -n, n do shoot(g, i * 0.24, false) end
        end
        g.sfx("spit")
      end
    elseif st == "hurt" then
      rx = rx + math.sin(t * 45) * 0.25
      if t > 1.2 then set("volley") count = 0 end
    elseif st == "shift" then
      rx = rx + math.sin(t * 45) * 0.35
      if t > 2 then set("slamAim") count = 0 end
    elseif st == "slamAim" then
      local h = hands[hand]
      if t < 0.85 then ax, az = p.x, p.z end
      mark.visible = true
      mark.position = Vector3(ax, cy + 0.08, az)
      local r = 2.4 * U.smooth(t / 0.5)
      mark.scale = Vector3(r, 1, r)
      local k = U.smooth(t / 0.9)
      hp[hand] = { U.lerp(cx + h.side * 7, ax, k), U.lerp(cy + 4, cy + 7.5, k), U.lerp(cz - 11, az, k) }
      if t > 1.3 - (7 - boss.hp) * 0.08 then set("slam") end
    elseif st == "slam" then
      local k = U.smooth(t / 0.16)
      hp[hand] = { ax, U.lerp(cy + 7.5, cy + 1.0, k), az }
      if t >= 0.16 then
        mark.visible = false
        g.sfx("thud")
        g.shake(0.7)
        if U.dist2(p.x, p.z, ax, az) < 2.4 and p.y < cy + 2 then p:hurt(g, ax, az) end
        boss.kit.wave(ax, cy, az, 9, 20, Color(0.7, 0.25, 1.0, 0.85))
        set("stuck")
      end
    elseif st == "stuck" then
      hp[hand] = { ax + math.sin(t * 30) * 0.06, cy + 1.0, az }
      boss.wx, boss.wy, boss.wz = ax, cy + 1.0, az
      if t > 3.2 then set("slamAim") hand = 3 - hand end
    elseif st == "weak" then
      -- третья фаза: Морок опускается в центр, лучи теней вращаются; нужен свет вблизи
      rx, ry, rz = cx, cy - 0.3, cz - 3
      boss.wx, boss.wy, boss.wz = rx, cy + 1, rz
      beamA = beamA + dt * (0.55 + (3 - boss.hp) * 0.14)
      for i, b in ipairs(beams) do
        local a = beamA + i * TAU / 3
        local dx, dz = math.sin(a), math.cos(a)
        b.visible = t > 0.6
        b.position = Vector3(rx + dx * 9, cy + 0.35, rz + dz * 9)
        b.rotation = Vector3(0, a, 0)
        b.scale = Vector3(0.55, 7, 14)
        local along = (p.x - rx) * dx + (p.z - rz) * dz
        local across = math.abs((p.x - rx) * dz - (p.z - rz) * dx)
        if t > 1.2 and along > 2 and along < 16 and across < 0.55 and p.y < cy + 0.65 then p:hurt(g, rx, rz) end
      end
      shotT = shotT + dt
      if shotT > 4.5 then
        shotT = 0
        E.wasp(w, rx + 5, cy + 0.9, rz + 4)
      end
      calm = math.max(0, calm - dt)
      if calm <= 0 and p.lightT > 4.5 and U.dist2(p.x, p.z, rx, rz) < 7 then
        calm = 2
        if damage(g, boss) then
          for _, b in ipairs(beams) do b.visible = false end
          return
        end
        g.say("Морок", boss.hp == 2 and "Не свети… Я привык, что меня не видят." or "Почему… почему ты не уходишь?")
        local dx, dz = p.x - rx, p.z - rz
        local d = math.max(0.1, math.sqrt(dx * dx + dz * dz))
        p.vx, p.vz, p.vy, p.knock, p.ground = dx / d * 11, dz / d * 11, 8, 0.4, nil
        p.lightT = 0
        set("push")
      end
      if t > 1 and math.floor(t) % 9 == 3 then g.hint("Подойди к Мороку и зажги свет (Q)") end
    elseif st == "push" then
      rx, ry, rz = cx, cy - 0.3, cz - 3
      for _, b in ipairs(beams) do b.visible = false end
      if t > 1.6 then set("weak") end
    end

    if phase == 2 and boss.hp <= 3 then
      phase = 3
      mark.visible = false
      boss.kit.clear()
      set("intro")
      g.say("Мико", "Он не злой. Он просто один в темноте. Надо ему посветить!")
      g.hint("Прыгай через лучи и зажги свет (Q) рядом с Мороком")
    end

    root.position = Vector3(rx, ry, rz)
    local s = phase == 3 and 0.75 or 1
    root.scale = Vector3(s, s, s)
    head.rotation = Vector3(phase == 3 and 0.3 or 0, math.atan(p.x - rx, p.z - rz) * 0.6, math.sin(g.time) * 0.06)
    heart.rotation = Vector3(0, g.time * 2, 0)
    for i, h in ipairs(hands) do
      h.n.position = Vector3(hp[i][1], hp[i][2], hp[i][3])
      h.n.visible = phase < 3
    end
    if st == "stuck" then boss.hitR, boss.hitH = 1.4, 1.8 else boss.hitR, boss.hitH = 2, 3 end
  end

  boss.hit = function(g, kind)
    if st ~= "stuck" then return end
    if not damage(g, boss) then set("slamAim") hand = 3 - hand end
  end
  boss.state = function() return st end
  boss.phase = function() return phase end
  boss.orbs = function() return orbs end
  boss.center = function() return cx, cz - 3 end
  return register(w, boss)
end

-- арена: круглый остров и декорации вокруг
function B.build(w, kind)
  w:round(0, 0, 0, 15, true)
  for i = 0, 11 do
    local a = i / 12 * TAU
    local x, z = math.cos(a) * 13.6, math.sin(a) * 13.6
    if z < 8 or math.abs(x) > 6 then
      U.ph(w.root, "fern_02", x, -0.02, z, 1.4, a)
      if i % 2 == 0 then U.model(w.root, w.theme.big[1 + i % #w.theme.big], x * 1.08, -0.3, z * 1.08, 0.5, nil, nil, a) end
      if i % 3 == 0 then
        U.model(w.root, "torch", x * 0.96, 1.4, z * 0.96)
      end
    end
  end
  -- путь для камеры и фоновых деревьев
  for i = -3, 3 do w:way(0, 0, -i * 7) end
  w.spawnX, w.spawnY, w.spawnZ, w.spawnH = 0, 0.1, 11, 0
  w.killY = -10
  B[kind](w, 0, 0, 0)
end

B.intro = {
  drummer = { "Бум-Бума", "БУМ! БУМ! Кто топчет мои заросли? Голос Сердца мой! Теперь меня слышат ВСЕ!" },
  frog = { "Квакуша", "Ква-а-ак! Мне так тепло с этим осколком… Не отдам! Холодно — это для головастиков!" },
  beetle = { "Кузьмич", "Я двести лет стоял у наковальни. А теперь хочу только БЕЖАТЬ! С дороги, росток!" },
  morok = { "Морок", "Значит, Древо всё-таки вырастило нового. Конечно. Меня ведь так легко заменить…" },
}

return B
