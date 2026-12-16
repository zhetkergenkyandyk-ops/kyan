-- Люди на этаже: гости (толпа), персонал и охрана. Один менеджер обновляет всех — так быстрее, чем скрипт на каждом.
local U = require("scripts/lib/util")
local N = require("scripts/lib/nav")
local A = {}

local G, D
local list = {}          -- все агенты
local guards = {}
local by_id = {}
local spots = {}         -- категория → {{x,z,tx,tz,kind,occ}}
local hash = {}
local frame = 0
local people             -- узел-контейнер

-- ----------------------------------------------------------------- внешность
local SKIN = {Color(0.93, 0.76, 0.62), Color(0.78, 0.58, 0.44), Color(0.55, 0.38, 0.26), Color(0.36, 0.24, 0.16), Color(0.96, 0.82, 0.7)}
local HAIR = {Color(0.06, 0.05, 0.04), Color(0.27, 0.18, 0.1), Color(0.75, 0.6, 0.35), Color(0.5, 0.2, 0.08), Color(0.6, 0.6, 0.62), Color(0.14, 0.1, 0.08)}
local SUITS = {   -- {кофта, брюки}
  {Color(0.05, 0.05, 0.06), Color(0.04, 0.04, 0.05)}, {Color(0.2, 0.2, 0.22), Color(0.12, 0.12, 0.13)}, {Color(0.08, 0.1, 0.25), Color(0.05, 0.05, 0.08)},
  {Color(0.35, 0.06, 0.1), Color(0.06, 0.05, 0.06)}, {Color(0.9, 0.88, 0.82), Color(0.08, 0.08, 0.09)}, {Color(0.55, 0.45, 0.32), Color(0.2, 0.16, 0.12)},
}
local DRESSES = {Color(0.75, 0.05, 0.1), Color(0.05, 0.4, 0.25), Color(0.85, 0.65, 0.25), Color(0.1, 0.2, 0.7), Color(0.03, 0.03, 0.04),
  Color(0.75, 0.75, 0.8), Color(0.4, 0.1, 0.4), Color(0.95, 0.92, 0.88), Color(0.95, 0.45, 0.55)}
local LOOK = {
  guard = {Color(0.11, 0.11, 0.12), Color(0.07, 0.07, 0.08)},
  waiter = {Color(0.93, 0.93, 0.9), Color(0.03, 0.03, 0.035)},
  chef = {Color(0.97, 0.97, 0.97), Color(0.75, 0.75, 0.75)},
  scientist = {Color(0.95, 0.97, 1.0), Color(0.15, 0.2, 0.35)},
  tech = {Color(0.9, 0.45, 0.1), Color(0.3, 0.3, 0.32)},
  staff = {Color(0.25, 0.08, 0.1), Color(0.05, 0.05, 0.06)},
}

local function new_agent(kind, role, x, z, look)
  local h = Humanoid3D.new("Человек" .. (#list + 1))
  h.face_motion = false
  h.skin_color = U.choice(SKIN)
  h.hair_color = U.choice(HAIR)
  if look then h.shirt_color = look[1] h.pants_color = look[2]
  elseif math.random() < 0.5 then local s = U.choice(SUITS) h.shirt_color = s[1] h.pants_color = s[2]
  else local c = U.choice(DRESSES) h.shirt_color = c h.pants_color = c end
  h.height = kind == "guard" and U.rand(1.78, 1.92) or U.rand(1.62, 1.88)
  h.position = Vector3(x, 0, z)
  people:add_child(h)
  local a = {kind = kind, role = role, node = h, x = x, z = z, y = 0, yaw = U.rand(-3, 3), spd = 0, want = 1.3, path = nil, pi = 1,
    state = "idle", t = U.rand(0.5, 6), anim = 0, sus = 0, look_yaw = nil, id = #list + 1, stun = 0, upd_acc = 0}
  list[#list + 1] = a
  return a
end

-- ----------------------------------------------------------------- места
local function take_spot(cats, a)
  local pool = {}
  for _, c in ipairs(cats) do for _, s in ipairs(spots[c] or {}) do
    local cap = s.kind == "group" and 4 or 1
    if s.occ < cap then pool[#pool + 1] = s end
  end end
  if #pool == 0 then return nil end
  local s = U.choice(pool)
  s.occ = s.occ + 1
  local x, z, tx, tz = s.x, s.z, s.tx, s.tz
  if s.kind == "group" then
    local ang = s.occ * 1.7 + U.rand(-0.3, 0.3)
    x, z = s.x + math.cos(ang) * 0.75, s.z + math.sin(ang) * 0.75 tx, tz = s.x, s.z
  elseif s.kind == "dance" or s.kind == "watch" then
    x, z = s.x + U.rand(-0.6, 0.6), s.z + U.rand(-0.6, 0.6)
  end
  return s, x, z, tx, tz
end
local function free_spot(a) if a.spot then a.spot.occ = math.max(0, a.spot.occ - 1) a.spot = nil end end

-- ----------------------------------------------------------------- движение
local function go(a, tx, tz, speed, allow_locked)
  a.path = N.route(a.x, a.z, tx, tz, allow_locked)
  if not a.path then a.path = {{tx, tz}} end
  a.pi = 1 a.want = speed or a.want
end
A.go = go

local function set_anim(a, k) if a.anim ~= k then a.anim = k a.node.animation = k end end

local CELL = 1.5
local function hkey(x, z) return math.floor(x / CELL) * 100003 + math.floor(z / CELL) end
local function rebuild_hash()
  hash = {}
  for _, a in ipairs(list) do
    if not a.asleep then
      local k = hkey(a.x, a.z) local b = hash[k] if not b then b = {} hash[k] = b end b[#b + 1] = a
    end
  end
end
local function neighbors(x, z, fn)
  local cx, cz = math.floor(x / CELL), math.floor(z / CELL)
  for ix = cx - 1, cx + 1 do for iz = cz - 1, cz + 1 do
    local b = hash[ix * 100003 + iz] if b then for _, o in ipairs(b) do fn(o) end end
  end end
end

-- толкание игрока толпой (возвращает добавку к скорости игрока)
function A.push_player(px, pz)
  local vx, vz = 0, 0
  neighbors(px, pz, function(o)
    local dx, dz = px - o.x, pz - o.z local d2 = dx * dx + dz * dz
    if d2 < 0.36 and d2 > 1e-4 then local d = math.sqrt(d2) local k = (0.6 - d) * 4 vx = vx + dx / d * k vz = vz + dz / d * k end
  end)
  return vx, vz
end

local function move(a, dt)
  local moving = false
  if a.path then
    local p = a.path[a.pi]
    if not p then a.path = nil else
      local dx, dz = p[1] - a.x, p[2] - a.z
      local d = math.sqrt(dx * dx + dz * dz)
      local last = a.pi == #a.path
      if d < (last and 0.15 or 0.6) then
        a.pi = a.pi + 1
        if a.pi > #a.path then a.path = nil end
      else
        a.spd = math.min(a.want, a.spd + dt * 4)
        local step = math.min(d, a.spd * dt)
        local vx, vz = dx / d, dz / d
        -- расталкивание
        local sx, sz = 0, 0
        neighbors(a.x, a.z, function(o)
          if o ~= a then
            local ox, oz = a.x - o.x, a.z - o.z local d2 = ox * ox + oz * oz
            if d2 < 0.42 and d2 > 1e-5 then local dd = math.sqrt(d2) sx = sx + ox / dd * (0.65 - dd) sz = sz + oz / dd * (0.65 - dd) end
          end
        end)
        local pl = G.player
        local ox, oz = a.x - pl.x, a.z - pl.z local d2 = ox * ox + oz * oz
        if d2 < 0.5 and d2 > 1e-5 then local dd = math.sqrt(d2) sx = sx + ox / dd * (0.7 - dd) * 1.5 sz = sz + oz / dd * (0.7 - dd) * 1.5 end
        a.x = a.x + vx * step + sx * dt * 2.5
        a.z = a.z + vz * step + sz * dt * 2.5
        a.yaw = U.turn(a.yaw, U.yaw_of(vx, vz), 1 - math.exp(-dt * 8))
        moving = true
      end
    end
  end
  if not moving then
    a.spd = 0
    if a.look_yaw then a.yaw = U.turn(a.yaw, a.look_yaw, 1 - math.exp(-dt * 4)) end
  end
  return moving
end

local function apply(a)
  a.node.position = Vector3(a.x, a.y, a.z)
  a.node.rotation = Vector3(0, a.yaw, 0)
end

-- ----------------------------------------------------------------- гости и персонал
local PUBLIC_AREAS = {
  hall = {"hall", "hall_group", "bar", "dance"}, gallery = {"gallery"}, lobby = {"lobby", "lobby"}, terrace = {"terrace"}, vip = {"vip"},
}
local AREA_LIST = {"hall", "hall", "hall", "gallery", "terrace", "lobby"}

local function civilian_next(a)
  free_spot(a)
  set_anim(a, 0)
  local cats
  if G.show_active and a.kind == "guest" and (a.area == "hall" or math.random() < 0.3) and a.area ~= "vip" then
    cats = {"stage_watch"} a.area = "hall"
  elseif a.role == "waiter" then
    a.wstep = (a.wstep or 0) + 1
    if a.item == "locker_key" and a.wstep % 5 == 0 then cats = {"lockers"}
    elseif a.wstep % 2 == 1 then cats = {"waiter_pickup"} else cats = {"hall", "terrace", "gallery"} end
  elseif a.roles_cats then cats = a.roles_cats
  else
    if a.area ~= "vip" and math.random() < 0.12 then a.area = U.choice(AREA_LIST) end
    cats = PUBLIC_AREAS[a.area] or PUBLIC_AREAS.hall
  end
  local s, x, z, tx, tz = take_spot(cats, a)
  if not s then
    local i = N.random_in(a.home_room or "hall")
    if i then local n = N.node(i) go(a, n[1], n[2], a.walk) end
    a.state = "walk" a.after = nil return
  end
  a.spot = s a.tx, a.tz = tx, tz
  go(a, x, z, a.walk)
  a.state = "walk"
end

local function civilian_update(a, dt)
  if a.flee_t and a.flee_t > 0 then
    a.flee_t = a.flee_t - dt
    if not a.path then a.flee_t = 0 end
    if a.flee_t <= 0 then a.state = "idle" a.t = U.rand(2, 5) a.want = a.walk end
    return
  end
  if a.state == "walk" then
    if not a.path then
      a.state = "idle" a.t = a.role == "waiter" and U.rand(3, 7) or U.rand(10, 45)
      if a.tx then a.look_yaw = U.yaw_of(a.tx - a.x, a.tz - a.z) else a.look_yaw = nil end
      if a.spot and a.spot.kind == "dance" then set_anim(a, 6) a.t = U.rand(15, 40) end
      if a.tray then a.tray.visible = a.spot and a.spot.kind == "pickup" or (a.wstep or 0) % 2 == 1 end
    end
  elseif a.state == "idle" then
    a.t = a.t - dt
    if a.anim == 0 and math.random() < dt * 0.012 and a.kind == "guest" then set_anim(a, 5) a.wave_t = 2.2 end
    if a.wave_t then a.wave_t = a.wave_t - dt if a.wave_t <= 0 then a.wave_t = nil set_anim(a, 0) end end
    if a.t <= 0 then civilian_next(a) end
    -- показ на сцене начался — гости зала идут смотреть
    if G.show_active and a.kind == "guest" and a.area == "hall" and not (a.spot and a.spot.kind == "watch") and math.random() < dt * 0.6 then civilian_next(a) end
  end
end

function A.flee_from(x, z, r, reason)
  for _, a in ipairs(list) do
    if a.kind ~= "guard" and not a.asleep and U.dist2(a.x, a.z, x, z) < r * r then
      free_spot(a) set_anim(a, 0)
      local dx, dz = a.x - x, a.z - z local d = math.max(math.sqrt(dx * dx + dz * dz), 0.1)
      local tx, tz = a.x + dx / d * 7, a.z + dz / d * 7
      local room = U.room_at(D, a.x, a.z)
      local i = N.nearest(tx, tz, room and room.id)
      if i then local n = N.node(i) go(a, n[1], n[2], 3.8) a.flee_t = 5 a.state = "flee" end
    end
  end
end

-- ----------------------------------------------------------------- охрана
local function guard_label(a)
  local l = Label3D.new("Метка")
  l.position = Vector3(0, 2.3, 0) l.font_size = 0.42 l.text = "" l.max_distance = 45 l.fixed_size = false
  a.node:add_child(l) a.label = l
end
local function set_label(a, t, c)
  if a.label_text ~= t then a.label_text = t a.label.text = t end
  if c and a.label_col ~= c then a.label_col = c a.label.font_color = c end
end

local function guard_home(a)
  if a.route then
    a.ri = a.ri or 1
    local p = a.route[a.ri]
    go(a, p[1], p[2], a.boss and 1.3 or 1.45)
    a.state = "patrol"
  else
    go(a, a.post[1], a.post[2], 1.5)
    a.state = "to_post"
  end
end

local function can_see(a, tx, ty, tz, maxd, fov)
  local dx, dz = tx - a.x, tz - a.z
  local d = math.sqrt(dx * dx + dz * dz)
  if d > maxd then return false, d end
  if d > 1.8 then
    local fx, fz = U.fwd(a.yaw)
    if (dx * fx + dz * fz) / d < math.cos(fov * 0.5) then return false, d end
  end
  local hit = Physics.raycast(Vector3(a.x, 1.68, a.z), Vector3(tx, ty, tz), G.vision_exclude)
  return hit == nil, d
end
A.can_see = can_see

function A.start_chase(a, x, z, seen)
  if a.asleep then return end
  if a.state ~= "chase" and seen then G.stats.spotted = G.stats.spotted + 1 end
  a.state = "chase" a.cx, a.cz = x, z a.lost = 0 a.repath = 0 a.sus = 1
  set_label(a, "!", Color(1, 0.25, 0.2))
end

local function guard_vision(a, dt)
  local pl = G.player
  local fov = a.state == "watch" and math.rad(50) or math.rad(115)
  local maxd = a.state == "chase" and 30 or 21
  local seen, d = false, 99
  if not G.player_hidden() then
    seen, d = can_see(a, pl.x, pl.y + 1.25, pl.z, maxd, fov)
  end
  a.sees = seen
  if seen then
    a.last_x, a.last_z = pl.x, pl.z
    if a.state == "chase" then a.cx, a.cz = pl.x, pl.z a.lost = 0 return end
    local rate, instant, why = G.suspicion_rate(a, d)
    if instant then
      A.start_chase(a, pl.x, pl.z, true) G.raise_alarm(pl.x, pl.z, why, a) return
    end
    if rate > 0 then
      a.sus = math.min(1, a.sus + rate * dt)
      a.why = why
      if a.sus >= 1 then A.start_chase(a, pl.x, pl.z, true) G.raise_alarm(pl.x, pl.z, why, a) return end
      if a.sus >= 0.35 and a.state ~= "investigate" then
        a.state = "investigate" a.inv_x, a.inv_z = pl.x, pl.z a.inv_t = 0 go(a, pl.x, pl.z, 1.9)
        set_label(a, "?", Color(1, 0.82, 0.25))
      end
      if a.state == "investigate" then a.inv_x, a.inv_z = pl.x, pl.z end
      return
    end
  end
  a.sus = math.max(0, a.sus - dt * 0.08)
  -- спящие коллеги
  if a.state ~= "chase" then
    for _, o in ipairs(guards) do
      if o.asleep and not o.found and U.dist2(a.x, a.z, o.x, o.z) < 144 then
        if can_see(a, o.x, 0.3, o.z, 12, fov) then
          o.found = true G.stats.bodies_found = G.stats.bodies_found + 1
          G.ui.msg("Охранник нашёл усыплённого коллегу — охрана настороже", Color(1, 0.7, 0.3))
          G.set_alert(1)
          a.state = "investigate" a.inv_x, a.inv_z = o.x, o.z a.inv_t = 0 go(a, o.x + 0.8, o.z, 2.4) a.wake_target = o
          set_label(a, "?", Color(1, 0.82, 0.25))
          break
        end
      end
    end
  end
end

local function guard_update(a, dt, near)
  -- сон и оглушение
  if a.asleep then
    a.sleep_t = a.sleep_t - dt
    if a.sleep_t <= 0 then A.wake(a) end
    return
  end
  if a.stun > 0 then
    a.stun = a.stun - dt a.path = nil set_label(a, "*", Color(0.8, 0.8, 1)) set_anim(a, 1)
    if a.stun <= 0 then set_anim(a, 0) if a.state ~= "chase" then a.state = "search" a.search_t = 12 a.path = nil end end
    return
  end
  -- зрение (раз в ~0.15 с, ближним — чаще)
  a.vis_t = (a.vis_t or U.rand(0, 0.15)) - dt
  if a.vis_t <= 0 and (near or a.state == "chase") then
    local step = 0.15 - a.vis_t
    a.vis_t = 0.15
    guard_vision(a, step)
  end
  local st = a.state
  if st == "patrol" then
    set_label(a, a.sus > 0.05 and "?" or "", Color(1, 0.9, 0.5, 0.5 + a.sus))
    if not a.path then
      a.wait = (a.wait or (a.route_wait or 1.5)) - dt
      if a.wait <= 0 then
        a.wait = nil
        a.ri = a.ri % #a.route + 1
        local p = a.route[a.ri] go(a, p[1], p[2], a.boss and 1.3 or 1.45)
      elseif a.wait < 1.2 then a.look_yaw = a.yaw + math.sin(a.wait * 3) * 0.4 end
    end
    if G.show_active and a.in_hall then a.state = "watch" a.path = nil end
  elseif st == "to_post" then
    if not a.path then a.state = "post" a.look_yaw = a.post_yaw end
  elseif st == "post" then
    set_label(a, a.sus > 0.05 and "?" or "", Color(1, 0.9, 0.5, 0.5 + a.sus))
    a.glance = (a.glance or U.rand(3, 8)) - dt
    if a.glance <= 0 then a.glance = U.rand(4, 9) a.look_yaw = a.post_yaw + U.rand(-0.7, 0.7) end
    if G.show_active and a.in_hall then a.state = "watch" end
  elseif st == "watch" then
    set_label(a, "", nil)
    a.path = nil
    a.look_yaw = U.yaw_of(-8 - a.x, -20 - a.z)
    if not G.show_active then guard_home(a) end
  elseif st == "investigate" then
    if not a.path then
      a.inv_t = a.inv_t + dt
      a.look_yaw = a.yaw + math.sin(a.inv_t * 2.2) * 0.9
      if a.wake_target and a.inv_t > 3 then A.wake(a.wake_target) a.wake_target = nil end
      if a.inv_t > 4.5 then a.sus = math.min(a.sus, 0.3) set_label(a, "", nil) guard_home(a) end
    elseif a.inv_x and U.dist2(a.inv_x, a.inv_z, a.path[#a.path][1], a.path[#a.path][2]) > 4 then
      go(a, a.inv_x, a.inv_z, 1.9)
    end
  elseif st == "chase" then
    set_label(a, "!", Color(1, 0.25, 0.2))
    local pl = G.player
    a.lost = a.sees and 0 or (a.lost + dt)
    local d = U.dist(a.x, a.z, pl.x, pl.z)
    if a.sees and d < 1.25 and pl.state ~= "done" and math.abs(pl.y) < 0.7 then
      a.path = nil G.grab(a) return
    end
    a.repath = a.repath - dt
    if a.repath <= 0 then
      a.repath = 0.7
      local tx, tz = a.cx, a.cz
      local clear = a.sees and Physics.raycast(Vector3(a.x, 0.5, a.z), Vector3(tx, 0.5, tz), G.vision_exclude) == nil
      if clear then a.path = {{tx, tz}} a.pi = 1 a.want = 5.6 else go(a, tx, tz, 5.6) end
    end
    if a.lost > 2.5 and not a.path then a.state = "search" a.search_t = 18 a.path = nil set_label(a, "?", Color(1, 0.6, 0.2)) end
    if a.lost > 12 then a.state = "search" a.search_t = 12 a.path = nil end
  elseif st == "search" then
    set_label(a, "?", Color(1, 0.6, 0.2))
    a.search_t = a.search_t - dt
    if not a.path then
      local room = U.room_at(D, a.x, a.z)
      local i = N.nearest(a.x + U.rand(-9, 9), a.z + U.rand(-9, 9), room and room.id)
      if i then local n = N.node(i) go(a, n[1], n[2], 2.6) end
    end
    if a.search_t <= 0 then a.sus = 0.2 set_label(a, "", nil) guard_home(a) end
  elseif st == "stagger" then
    a.st_t = a.st_t - dt
    if a.st_t <= 0 then a.state = "chase" a.repath = 0 end
  end
end

function A.wake(a)
  if not a.asleep then return end
  a.asleep = false a.node.visible = true
  if a.body then a.body:queue_free() a.body = nil end
  a.state = "search" a.search_t = 15 a.sus = 0.6 a.path = nil
  G.set_alert(math.max(G.alert, 1))
  if a.item and a.stolen then a.item = nil end
end

function A.sleep(a, secs)
  if a.asleep then return end
  free_spot(a)
  a.asleep = true a.sleep_t = secs or 120 a.path = nil a.state = "sleep" a.found = false
  a.node.visible = false
  -- лежащее тело
  local b = Node3D.new("Спящий")
  b.position = Vector3(a.x, 0, a.z) b.rotation = Vector3(0, a.yaw, 0)
  local torso = MeshInstance3D.new("Торс") torso.mesh = 3 torso.radius = 0.2 torso.height = 1.2
  torso.rotation = Vector3(math.pi / 2, 0, 0) torso.position = Vector3(0, 0.2, 0.15) torso.albedo_color = a.node.shirt_color torso.roughness = 0.7
  local legs = MeshInstance3D.new("Ноги") legs.mesh = 3 legs.radius = 0.16 legs.height = 0.95
  legs.rotation = Vector3(math.pi / 2, 0, 0) legs.position = Vector3(0, 0.16, 0.95) legs.albedo_color = a.node.pants_color
  local head = MeshInstance3D.new("Голова") head.mesh = 2 head.radius = 0.12 head.height = 0.24
  head.position = Vector3(0, 0.18, -0.55) head.albedo_color = a.node.skin_color
  b:add_child(torso) b:add_child(legs) b:add_child(head)
  people:add_child(b)
  a.body = b
end

function A.stun(a, t)
  if a.asleep then return end
  a.stun = t a.path = nil
  if a.state == "chase" then a.cx, a.cz = a.x, a.z a.lost = 99 end
end

function A.stagger(a, t) a.state = "stagger" a.st_t = t a.path = nil set_label(a, "!", Color(1, 0.25, 0.2)) end

-- шум: охрана поблизости идёт проверить
function A.noise(x, z, r, strength)
  for _, a in ipairs(guards) do
    if not a.asleep and a.stun <= 0 and a.state ~= "chase" then
      local d2 = U.dist2(a.x, a.z, x, z)
      if d2 < r * r then
        a.state = "investigate" a.inv_x, a.inv_z = x, z a.inv_t = 0 a.sus = math.max(a.sus, strength or 0.35)
        go(a, x, z, 2.0) set_label(a, "?", Color(1, 0.82, 0.25))
      end
    end
  end
end

-- тревога: охрана в радиусе бежит к точке
function A.respond(x, z, r, except)
  for _, a in ipairs(guards) do
    if a ~= except and not a.asleep and a.state ~= "chase" and U.dist2(a.x, a.z, x, z) < r * r then
      A.start_chase(a, x, z, false) a.lost = 3 a.repath = 0
    end
  end
end

function A.calm_all()
  for _, a in ipairs(guards) do
    if not a.asleep and (a.state == "chase" or a.state == "search") then a.sus = 0.1 set_label(a, "", nil) guard_home(a) end
  end
end

-- ----------------------------------------------------------------- создание всех
function A.init(game, data, parent)
  G, D = game, data
  list, guards, by_id, hash, frame = {}, {}, {}, {}, 0
  people = parent
  spots = {}
  for cat, lst in pairs(D.spots) do
    spots[cat] = {}
    for _, s in ipairs(lst) do
      spots[cat][#spots[cat] + 1] = {x = s[1], z = s[2], tx = s[3], tz = s[4], kind = s[5] or "spot", occ = 0}
    end
  end
  -- группы в зале
  for _, s in ipairs(spots.hall_group) do s.kind = "group" end
  for _, s in ipairs(spots.lobby or {}) do if s.tx == nil then s.kind = "group" end end
  for _, s in ipairs(spots.stage_watch) do s.kind = "watch" end
  for _, s in ipairs(spots.dance) do s.kind = "dance" end

  local function spawn_guest(area, n)
    for _ = 1, n do
      local cats = PUBLIC_AREAS[area]
      local s, x, z, tx, tz = take_spot(cats, nil)
      if not s then local i = N.random_in(area) local nd = N.node(i) x, z = nd[1], nd[2] end
      local a = new_agent("guest", "guest", x, z)
      a.area = area a.walk = U.rand(1.1, 1.45) a.home_room = area
      a.spot = s if tx then a.tx, a.tz = tx, tz a.look_yaw = U.yaw_of(tx - x, tz - z) a.yaw = a.look_yaw end
      a.state = "walk" a.path = nil
      if s and s.kind == "dance" then set_anim(a, 6) end
    end
  end
  spawn_guest("hall", 74) spawn_guest("gallery", 16) spawn_guest("lobby", 12) spawn_guest("terrace", 22) spawn_guest("vip", 10)

  local function staff(role, look, cats, x, z, opts)
    local a = new_agent("staff", role, x, z, look)
    a.walk = 1.35 a.roles_cats = cats a.state = "idle" a.t = U.rand(0.5, 4)
    for k, v in pairs(opts or {}) do a[k] = v end
    return a
  end
  for i = 1, 10 do
    local w = staff("waiter", LOOK.waiter, nil, U.rand(31, 34), U.rand(8, 20))
    w.roles_cats = nil w.walk = 1.6 w.home_room = "kitchen"
    local tray = MeshInstance3D.new("Поднос") tray.mesh = 4 tray.top_radius = 0.22 tray.bottom_radius = 0.22 tray.height = 0.02
    tray.position = Vector3(0.28, 1.28, -0.2) tray.albedo_color = Color(0.85, 0.85, 0.88) tray.metallic = 1 tray.roughness = 0.2
    w.node:add_child(tray) w.tray = tray
    if i == 1 then w.name = "Тимур (официант)" w.item = "locker_key" w.node.hair_color = Color(0.05, 0.04, 0.03) end
  end
  for _, s in ipairs(spots.bartender) do local b = staff("bartender", LOOK.staff, {"bartender"}, s.x, s.z) b.home_room = "hall" end
  for i = 1, 4 do staff("chef", LOOK.chef, {"kitchen"}, U.rand(34, 54), U.rand(6, 20)) end
  for _, s in ipairs(spots.reception) do staff("staff", LOOK.staff, {"reception"}, s.x, s.z) end
  for i = 1, 5 do staff("scientist", LOOK.scientist, {"lab"}, U.rand(23, 44), U.rand(-38, -27)) end
  local tech = staff("tech", LOOK.tech, {"lab", "security_desk", "kitchen"}, 40, -18)
  tech.name = "Олег (техник)" tech.item = "maint_key"
  -- VIP с браслетом
  local vip = by_id.vip
  for _, a in ipairs(list) do if a.area == "vip" then vip = a break end end
  if vip then vip.name = "Виктор Ланской (VIP)" vip.item = "vip_band" vip.node.shirt_color = Color(0.75, 0.6, 0.2) vip.node.pants_color = Color(0.05, 0.05, 0.05) end
  -- охрана
  for _, gd in ipairs(D.guards) do
    local x, z
    if gd.route then x, z = gd.route[1][1], gd.route[1][2] else x, z = gd.post[1], gd.post[2] end
    local a = new_agent("guard", "guard", x, z, LOOK.guard)
    a.gid = gd.id a.boss = gd.boss a.walk = 1.45
    a.node.hair_color = U.choice({Color(0.05, 0.05, 0.05), Color(0.3, 0.3, 0.3), a.node.skin_color})
    if gd.route then
      a.route = {} for _, p in ipairs(gd.route) do a.route[#a.route + 1] = {p[1], p[2]} end
      a.ri = 1 a.route_wait = gd.wait or 1.5 a.state = "patrol" a.wait = U.rand(0, 3)
    else
      a.post = {gd.post[1], gd.post[2]} a.post_yaw = U.yaw_of(gd.look[1] - x, gd.look[2] - z)
      a.state = "post" a.yaw = a.post_yaw a.look_yaw = a.post_yaw
    end
    local room = U.room_at(D, x, z) a.home = room and room.id
    a.in_hall = a.home == "hall"
    if gd.boss then
      a.name = gd.name a.item = "keycard"
      a.node.shirt_color = Color(0.16, 0.16, 0.18) a.node.hair_color = Color(0.55, 0.55, 0.57) a.node.height = 1.93
    end
    guard_label(a)
    guards[#guards + 1] = a
    by_id[gd.id] = a
  end
  -- имена над важными людьми (видны в «чутье»)
  for _, a in ipairs(list) do
    if a.name then
      local l = Label3D.new("Имя") l.position = Vector3(0, 2.6, 0) l.font_size = 0.17 l.fixed_size = true l.text = a.name
      l.font_color = Color(1, 0.8, 0.35) l.hide_occluded = false l.visible = false l.max_distance = 80
      a.node:add_child(l) a.name_label = l
    end
  end
  for _, a in ipairs(list) do apply(a) end
  print("агентов:", #list, "охраны:", #guards)
end

function A.all() return list end
function A.guards() return guards end
function A.by_gid(id) return by_id[id] end

function A.set_instinct(on)
  for _, a in ipairs(list) do
    if a.name_label then a.name_label.visible = on end
    if a.kind == "guard" and a.label then
      a.label.hide_occluded = not on
      a.label.fixed_size = on a.label.font_size = on and 0.2 or 0.42 a.label.max_distance = on and 120 or 45
      if on and (a.label_text or "") == "" then a.label.text = "охрана" a.label.font_color = Color(1, 0.35, 0.3, 0.9) a.inst = true
      elseif not on and a.inst then a.inst = nil a.label.text = a.label_text or "" a.label.font_color = a.label_col or Color(1, 1, 1) end
      if on then
        if not a.shirt0 then a.shirt0 = a.node.shirt_color end
        a.node.shirt_color = a.asleep and Color(0.35, 0.45, 1.0) or Color(1.0, 0.12, 0.08)
      elseif a.shirt0 then a.node.shirt_color = a.shirt0 a.shirt0 = nil end
    end
  end
end

-- охранники рядом (кроме указанного) — для захвата
function A.guards_near(x, z, r, except)
  local n = 0
  for _, a in ipairs(guards) do
    if a ~= except and not a.asleep and a.stun <= 0 and a.state == "chase" and U.dist2(a.x, a.z, x, z) < r * r then n = n + 1 end
  end
  return n
end

-- максимальное подозрение (для HUD)
function A.max_sus()
  local m, why, ch = 0, nil, false
  for _, a in ipairs(guards) do
    if not a.asleep then
      if a.state == "chase" then ch = true end
      if a.sus > m then m = a.sus why = a.why end
    end
  end
  return m, why, ch
end

function A.any_chasing_sees()
  for _, a in ipairs(guards) do if a.state == "chase" and a.sees then return true end end
  return false
end

-- ----------------------------------------------------------------- кадр
function A.update(dt)
  frame = frame + 1
  if frame % 2 == 0 then rebuild_hash() end
  local pl = G.player
  for i, a in ipairs(list) do
    local d2 = U.dist2(a.x, a.z, pl.x, pl.z)
    local near = d2 < 32 * 32
    -- дальние люди обновляются реже (экономия процессора)
    local skip = (not near) and a.kind ~= "guard" and ((i + frame) % 3 ~= 0)
    a.upd_acc = a.upd_acc + dt
    if not skip then
      local step = a.upd_acc a.upd_acc = 0
      if a.kind == "guard" then guard_update(a, step, d2 < 26 * 26)
      else civilian_update(a, step) end
      if not a.asleep then
        local moved = move(a, step)
        apply(a)
      end
    end
  end
end

return A
