-- Игрок: Ян «Туз» Корвин. Быстрый и ловкий, но в драке слаб — может только вырваться из захвата.
local U = require("scripts/lib/util")
local P = {}

P.OUTFITS = {
  guest = {name = "Гость (смокинг)", shirt = Color(0.09, 0.1, 0.22), pants = Color(0.04, 0.04, 0.05), shoes = Color(0.02, 0.02, 0.02)},
  waiter = {name = "Официант", shirt = Color(0.93, 0.93, 0.9), pants = Color(0.03, 0.03, 0.035), shoes = Color(0.02, 0.02, 0.02)},
  security = {name = "Охранник «Гелиоса»", shirt = Color(0.11, 0.11, 0.12), pants = Color(0.07, 0.07, 0.08), shoes = Color(0.02, 0.02, 0.02)},
}

local SPEED_WALK, SPEED_SNEAK, SPEED_SPRINT = 2.5, 1.3, 6.8
local GRAV, JUMP = 13.0, 4.8
local SENS = 0.0026

function P.init(G, root, x, z)
  local pl = {}
  G.player = pl
  local body = CharacterBody3D.new("Игрок")
  body.position = Vector3(x, 0.05, z)
  body.floor_snap_length = 0.25
  root:add_child(body)
  body:add_to_group("игрок")
  local shape = CollisionShape3D.new("Форма")
  shape.shape = 2 shape.radius = 0.3 shape.height = 1.75 shape.position = Vector3(0, 0.9, 0)
  body:add_child(shape)
  local h = Humanoid3D.new("Тело")
  h.face_motion = false h.height = 1.78
  h.skin_color = Color(0.86, 0.68, 0.56) h.hair_color = Color(0.1, 0.07, 0.05)
  body:add_child(h)
  local cam = Camera3D.new("Камера")
  cam.fov = 70 cam.near = 0.05 cam.far = 3000
  root:add_child(cam) cam:make_current()
  pl.body, pl.humanoid, pl.cam = body, h, cam
  pl.x, pl.y, pl.z = x, 0, z
  pl.yaw = math.pi * 0.5 pl.cam_yaw = -math.pi * 0.5 pl.cam_pitch = -0.18
  pl.vel_y = 0 pl.stamina = 1 pl.stamina_cd = 0
  pl.state = "free" pl.aiming = false pl.speed = 0 pl.sprinting = false pl.sneaking = false
  pl.disguise = "guest" pl.cam_dist = 3.2
  pl.escapes = 0
  P.set_outfit(pl, "guest")
  Input.set_mouse_mode(Input.MOUSE_MODE_CAPTURED)
  return pl
end

function P.set_outfit(pl, id)
  local o = P.OUTFITS[id]
  pl.disguise = id
  pl.humanoid.shirt_color = o.shirt pl.humanoid.pants_color = o.pants pl.humanoid.shoes_color = o.shoes
end

-- направление взгляда камеры
function P.look_dir(pl)
  local cp = math.cos(pl.cam_pitch)
  return -math.sin(pl.cam_yaw) * cp, math.sin(pl.cam_pitch), -math.cos(pl.cam_yaw) * cp
end

-- точка, в которую целится прицел (луч из камеры)
function P.aim_point(G, pl)
  local lx, ly, lz = P.look_dir(pl)
  local c = pl.cam.position
  local to = Vector3(c.x + lx * 45, c.y + ly * 45, c.z + lz * 45)
  local hit = Physics.raycast(c, to, G.vision_exclude)
  if hit then return hit.position end
  return to
end

local function update_camera(G, pl, dt)
  local m = Input.get_mouse_motion()
  local sx = Input.get_action_strength("look_right") - Input.get_action_strength("look_left")
  local sy = Input.get_action_strength("look_down") - Input.get_action_strength("look_up")
  if not G.paused then
    pl.cam_yaw = pl.cam_yaw - m.x * SENS - sx * 2.4 * dt
    pl.cam_pitch = U.clamp(pl.cam_pitch - m.y * SENS - sy * 1.8 * dt, -1.15, 0.75)
  end
  local want = pl.aiming and 1.6 or (pl.state == "done" and 5.5 or 3.2)
  pl.cam_dist = U.lerp(pl.cam_dist, want, 1 - math.exp(-dt * 8))
  local shoulder = pl.aiming and 0.55 or 0.42
  local lx, ly, lz = P.look_dir(pl)
  local rx, rz = math.cos(pl.cam_yaw), -math.sin(pl.cam_yaw)
  local pivot = Vector3(pl.x + rx * shoulder, pl.y + 1.62, pl.z + rz * shoulder)
  local desired = Vector3(pivot.x - lx * pl.cam_dist, pivot.y - ly * pl.cam_dist, pivot.z - lz * pl.cam_dist)
  local hit = Physics.raycast(Vector3(pl.x, pl.y + 1.62, pl.z), desired, {pl.body})
  if hit then
    local d = math.max(hit.distance - 0.25, 0.3)
    local dx, dy, dz = desired.x - pl.x, desired.y - (pl.y + 1.62), desired.z - pl.z
    local L = math.sqrt(dx * dx + dy * dy + dz * dz)
    local k = d / math.max(L, 0.001)
    desired = Vector3(pl.x + dx * k, pl.y + 1.62 + dy * k, pl.z + dz * k)
  end
  pl.cam.position = desired
  pl.cam:look_at(Vector3(desired.x + lx, desired.y + ly, desired.z + lz))
  pl.cam.fov = U.lerp(pl.cam.fov, pl.aiming and 56 or 70, 1 - math.exp(-dt * 10))
end

function P.update(G, pl, dt)
  local body = pl.body
  local free = pl.state == "free" and not G.paused
  local mv = free and Input.get_vector("move_left", "move_right", "move_forward", "move_back") or Vector2(0, 0)
  pl.aiming = free and Input.is_action_pressed("aim")
  pl.sneaking = free and Input.is_action_pressed("sneak")
  local fx, fz = U.fwd(pl.cam_yaw)
  local rx, rz = math.cos(pl.cam_yaw), -math.sin(pl.cam_yaw)
  local dx, dz = rx * mv.x - fx * mv.y, rz * mv.x - fz * mv.y
  local amt = math.min(1, math.sqrt(dx * dx + dz * dz))
  -- бег и выносливость
  local want_sprint = free and Input.is_action_pressed("sprint") and amt > 0.1 and not pl.aiming and not pl.sneaking
  if want_sprint and pl.stamina > 0 then
    pl.sprinting = true pl.stamina = math.max(0, pl.stamina - dt / 7) pl.stamina_cd = 0.9
  else
    pl.sprinting = false
    if pl.stamina_cd > 0 then pl.stamina_cd = pl.stamina_cd - dt else pl.stamina = math.min(1, pl.stamina + dt / 4) end
  end
  local spd = pl.sprinting and SPEED_SPRINT or (pl.sneaking and SPEED_SNEAK or SPEED_WALK)
  if pl.aiming then spd = math.min(spd, 1.8) end
  if amt > 0.01 then dx, dz = dx / amt, dz / amt end
  local vx, vz = dx * spd * amt, dz * spd * amt
  -- гравитация и прыжок
  local on_floor = body:is_on_floor()
  if on_floor then
    pl.vel_y = -0.5
    if free and Input.is_action_just_pressed("jump") then pl.vel_y = JUMP G.stats.jumps = (G.stats.jumps or 0) + 1 end
  else pl.vel_y = pl.vel_y - GRAV * dt end
  -- лёгкое расталкивание толпы (люди — без физики)
  if G.agents_push then local px, pz = G.agents_push(pl.x, pl.z) vx = vx + px vz = vz + pz end
  body.velocity = Vector3(vx, pl.vel_y, vz)
  body:move_and_slide()
  local p = body.position
  pl.x, pl.y, pl.z = p.x, p.y, p.z
  if pl.y < -5 then body.position = Vector3(G.D.start.x, 0.1, G.D.start.z) body:reset_physics_interpolation() end
  pl.speed = math.sqrt(vx * vx + vz * vz)
  -- поворот тела
  local want = pl.yaw
  if pl.aiming or pl.state == "hold" then want = pl.face_yaw or pl.cam_yaw
  elseif amt > 0.1 and pl.state == "free" then want = U.yaw_of(dx, dz) end
  if pl.aiming then want = pl.cam_yaw end
  pl.yaw = U.turn(pl.yaw, want, 1 - math.exp(-dt * 14))
  pl.humanoid.rotation = Vector3(0, pl.yaw, 0)
  update_camera(G, pl, dt)
end

-- ------------- захват охранником: борьба -------------
function P.grab(G, pl, guard)
  if pl.state == "grabbed" or pl.state == "done" then return end
  pl.state = "grabbed"
  local need = 9 + pl.escapes * 3
  pl.grab = {guard = guard, need = need, have = 0, t = 3.2}
  G.ui.banner("ЗАХВАТ!", Color(1, 0.35, 0.3), 1.5)
end

function P.update_grab(G, pl, dt)
  local g = pl.grab if not g then return end
  if Input.is_action_just_pressed("interact") or Input.is_action_just_pressed("jump") then g.have = g.have + 1 end
  g.t = g.t - dt
  G.ui.struggle(true, "ВЫРВАТЬСЯ! Жмите E / Пробел  (" .. g.have .. "/" .. g.need .. ")", g.have / g.need)
  -- второй охранник рядом — шансов нет: Ян не боец
  local others = G.agents_near_guards and G.agents_near_guards(pl.x, pl.z, 1.4, g.guard) or 0
  if g.have >= g.need and others == 0 then
    pl.state = "free" pl.grab = nil pl.escapes = pl.escapes + 1
    G.ui.struggle(false)
    G.on_escape_grab(g.guard)
  elseif g.t <= 0 or others > 0 then
    G.ui.struggle(false)
    pl.grab = nil
    G.fail("Вас скрутила охрана «Гелиоса».\nЯн — фокусник, а не боец: в открытой драке ему не победить.")
  end
end

return P
