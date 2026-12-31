-- Игрок: мышь ведёт взгляд, клавиши — крылья. Камера летит следом.
local S = require("res://scripts/sim.lua")
local W = require("res://scripts/world.lua")
local F = require("res://scripts/fx.lua")
local A = require("res://scripts/abilities.lua")
local P = {sens = 1, invert = false, zoom = 1, trauma = 0}
local sin, cos, max, min, sqrt, exp, pi = math.sin, math.cos, math.max, math.min, math.sqrt, math.exp, math.pi
local V, C = Vector3, Color

function P.init(root, cam)
  P.cam = cam; P.yaw, P.pitch, P.d, P.fov, P.trauma, P.focus = 0, -.08, 9, 74, 0, nil; P.look = nil
  P.wind = F.mk("GPUParticles3D", root, {amount = 130, lifetime = .55, emission_shape = 2, emission_box = V(26, 16, 26), spread = 0, direction = V(0, 0, 1), initial_velocity_min = 24, initial_velocity_max = 40, gravity = V(0, 0, 0), draw_mode = 0, scale_start = .018, scale_end = .01, stretch = .05,
    color_start = C(1, 1, 1, .32), color_end = C(1, 1, 1, 0), emission_energy = .8, emitting = false})
end

function P.face(yaw, pitch) P.yaw, P.pitch = yaw, pitch or -.05 end
function P.shake(v) P.trauma = min(1, P.trauma + v) end

-- ui_open: мышь занята окном
function P.control(u, dt, ui_open)
  if ui_open ~= "menu" then for i, s in ipairs({"q", "e"}) do if Input.is_action_just_pressed("learn" .. i) then if S.learn(u, s) then F.ui("buy", .5) elseif u.points > 0 then S.ev("deny", "Этот уровень пока закрыт") end end end end
  if u.dead then return end
  if not ui_open then
    local m = Input.get_mouse_motion(); local k = .0021 * P.sens * (P.fov / 74)
    P.yaw = P.yaw - m.x * k; P.pitch = max(-1.35, min(1.25, P.pitch - m.y * k * (P.invert and -1 or 1)))
    local w = Input.get_mouse_wheel(); w = type(w) == "number" and w or (w and w.y) or 0; if w ~= 0 then P.zoom = max(.7, min(1.7, P.zoom - w * .1)) end
  end
  local cx, cy, cz = -sin(P.yaw) * cos(P.pitch), sin(P.pitch), -cos(P.yaw) * cos(P.pitch)
  -- точка под прицелом: взгляд камеры, а не птицы
  local c = P.pos or V(u.x, u.y, u.z); local tx, ty, tz = c.x + cx * 65, c.y + cy * 65, c.z + cz * 65
  local ax, ay, az = tx - u.x, ty - u.y, tz - u.z; local l = sqrt(ax * ax + ay * ay + az * az); u.ax, u.ay, u.az = ax / l, ay / l, az / l
  local f = (Input.is_action_pressed("fwd") and 1 or 0) - (Input.is_action_pressed("back") and .65 or 0)
  local r = (Input.is_action_pressed("right") and .8 or 0) - (Input.is_action_pressed("left") and .8 or 0)
  local v = (Input.is_action_pressed("up") and .75 or 0) - (Input.is_action_pressed("down") and .75 or 0)
  if ui_open == "menu" then f, r, v = 0, 0, 0 end
  u.wx, u.wy, u.wz = cx * f + cos(P.yaw) * r, cy * f + v, cz * f - sin(P.yaw) * r
  local free = u.st.free; u.boosting = Input.is_action_pressed("boost") and (free or (not u.tired and u.stam > 1)) and f > 0
  P.ft = (P.ft or 0) - dt
  if P.ft <= 0 then P.ft = .06; P.focus = S.aim(u, u.range + (u.st.eye and 6 or 0) + 1.5, u.range < 15 and .80 or .965, nil, true); u.focus = P.focus end
  local e = P.focus; if e and (e.dead or not S.can_hit(u, e)) then P.focus = nil; e = nil end
  if ui_open then return end
  if Input.is_action_pressed("attack") then S.attack(u, e) end
  for s, act in pairs({q = "ab1", e = "ab2"}) do if Input.is_action_just_pressed(act) then local ok, why = A.cast(u, s); if not ok and why then S.ev("deny", why, s) end end end
  if Input.is_action_just_pressed("seeds") then if not S.seeds(u) then S.ev("deny", u.seeds <= 0 and "Семян нет — купите в гнезде" or "Ещё действуют") end end
end

function P.camera(u, dt)
  local t = u; local dead = u.dead
  if dead then P.dead_t = (P.dead_t or 0) + dt
    if P.dead_t > 2.6 then local b; for _, h in ipairs(S.heroes) do if h.team == u.team and h ~= u and not h.dead then if h == P.spec then b = h; break end; b = b or h end end; P.spec = b; t = b or u end
    local m = Input.get_mouse_motion(); P.yaw = P.yaw - m.x * .002 * P.sens; P.pitch = max(-1.2, min(.9, P.pitch - m.y * .002 * P.sens))
  else P.dead_t, P.spec = 0, nil end
  local sp = sqrt(u.vx * u.vx + u.vy * u.vy + u.vz * u.vz); local dive = u.mo and u.mo.name == "stoop"
  local span = (t.span or 2); local want = (4.3 + span * 1.45) * P.zoom + min(3, sp * .06) + (dead and 3 or 0)
  P.d = P.d + (want - P.d) * (1 - exp(-dt * 5)); local cp = cos(P.pitch); local bx, by, bz = sin(P.yaw) * cp, -sin(P.pitch), cos(P.yaw) * cp
  local h = 1.0 + span * .42; local ox, oy, oz = t.x, t.y + h, t.z
  P.sx, P.sy, P.sz = P.sx or ox, P.sy or oy, P.sz or oz
  local k = 1 - exp(-dt * 16); if (ox - P.sx) ^ 2 + (oz - P.sz) ^ 2 > 1600 then k = 1 end
  P.sx, P.sy, P.sz = P.sx + (ox - P.sx) * k, P.sy + (oy - P.sy) * k, P.sz + (oz - P.sz) * k
  local d = P.d
  for i = 1, 6 do local q = P.d * i / 6; local x, y, z = P.sx + bx * q, P.sy + by * q, P.sz + bz * q; if y < W.floor(x, z) + .55 then d = max(1.6, q - P.d / 6); break end end
  P.cd = P.cd and P.cd + (d - P.cd) * (d < P.cd and 1 or 1 - exp(-dt * 4)) or d
  local x, y, z = P.sx + bx * P.cd, P.sy + by * P.cd, P.sz + bz * P.cd; y = max(y, W.floor(x, z) + .5)
  P.trauma = max(0, P.trauma - dt * 1.5); local s = P.trauma ^ 2; local n = S.t * 34
  P.pos = V(x, y, z); P.cam.position = V(x + sin(n * 1.3) * s * .35, y + sin(n * 1.7) * s * .35, z); P.cam.rotation = V(P.pitch + sin(n) * s * .035, P.yaw + sin(n * 1.13) * s * .035, sin(n * .9) * s * .04 - (u.roll or 0) * .045)
  local ff = 74 + min(16, max(0, sp - u.speed * .9) * .75) + (dive and 12 or 0); P.fov = P.fov + (ff - P.fov) * (1 - exp(-dt * 4)); P.cam.fov = P.fov
  local fast = sp > 24 and not dead; if fast ~= P.fast then P.fast = fast; P.wind.emitting = fast end
  if fast then P.wind.position = V(x + u.vx * .35, y + u.vy * .35, z + u.vz * .35); P.wind.direction = V(-u.vx / sp, -u.vy / sp, -u.vz / sp) end
end
return P
