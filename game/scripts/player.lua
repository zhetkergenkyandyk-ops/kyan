-- Игрок: мышь ведёт взгляд, клавиши — крылья. Камера летит следом.
local S = require("res://scripts/sim.lua")
local W = require("res://scripts/world.lua")
local F = require("res://scripts/fx.lua")
local A = require("res://scripts/abilities.lua")
local P = {sens = 1, invert = false, zoom = 1, trauma = 0, assist = 1, LOCK = 75, FOV = 62}
local sin, cos, atan, max, min, sqrt, exp, pi = math.sin, math.cos, math.atan, math.max, math.min, math.sqrt, math.exp, math.pi
local V, C = Vector3, Color

function P.init(root, cam)
  P.cam = cam; P.yaw, P.pitch, P.d, P.fov, P.trauma, P.focus = 0, -.08, 6, P.FOV, 0, nil; P.hard, P.held, P.calm = nil, false, 1; P.look = nil
  P.wind = F.mk("GPUParticles3D", root, {amount = 130, lifetime = .55, emission_shape = 2, emission_box = V(26, 16, 26), spread = 0, direction = V(0, 0, 1), initial_velocity_min = 24, initial_velocity_max = 40, gravity = V(0, 0, 0), draw_mode = 0, scale_start = .018, scale_end = .01, stretch = .05,
    color_start = C(1, 1, 1, .32), color_end = C(1, 1, 1, 0), emission_energy = .8, emitting = false})
end

function P.buy(u, id) local ok, why = S.act.buy(u, id); if ok then F.ui("buy", .6) elseif why then S.ev("deny", why) end end

function P.face(yaw, pitch) P.yaw, P.pitch = yaw, pitch or -.05 end
function P.shake(v) P.trauma = min(1, P.trauma + v) end

-- Выбор цели: ближе к центру экрана — важнее; взятая цель держится, пока взгляд не увели на другую.
local function view(x, y, z)                                                            -- косинус угла от середины экрана и расстояние до камеры
  local c = P.pos; local cp = cos(P.pitch); local dx, dy, dz = x - c.x, y - c.y, z - c.z; local d = max(.1, sqrt(dx * dx + dy * dy + dz * dz))
  return (-dx * sin(P.yaw) * cp + dy * sin(P.pitch) - dz * cos(P.yaw) * cp) / d, d
end
local function valid(u, e) return e and not e.dead and S.can_hit(u, e) end
local function pick(u)
  local best, bs; local far = P.LOCK + (u.st.sight and 60 or 0)
  for _, t in ipairs(S.units) do
    if valid(u, t) then local d = S.dist(u, t) - t.r
      if d < far then local c = view(t.x, t.y, t.z); local near = d < 9
        if c > (t == P.focus and .55 or near and .45 or .80) then
          local s = (1 - c) * 130 + d * .42 - (t.hero and 16 or t.kind == "decoy" and 14 or 0) + (S.struct(t) and 8 or 0) + (t.kind == "jungle" and t.sleep and 12 or 0) - (t == P.focus and (P.held and 40 or 9) or 0) - (u.foe == t and S.t - (u.foe_t or -9) < 2 and 6 or 0)
          if (not best or s < bs) and (d < 45 or u.st.sight or W.clear(P.pos.x, P.pos.y, P.pos.z, t.x, t.y, t.z)) then best, bs = t, s end
        end end end
  end
  return best
end
-- повернуть взгляд игрока к цели: k — доля за этот кадр
local function pull(u, e, k)
  local c = P.pos; local lead = min(.25, S.dist(u, e) / 120); local dx, dy, dz = e.x + e.vx * lead - c.x, e.y + e.vy * lead - c.y, e.z + e.vz * lead - c.z
  local h = sqrt(dx * dx + dz * dz); if h < 1.5 then return end
  local dy_ = (atan(-dx, -dz) - P.yaw + pi) % (2 * pi) - pi; local dp = max(-1.1, min(.95, atan(dy, h))) - P.pitch; local m = k * min(1, h / 7)
  P.yaw = P.yaw + dy_ * m; P.pitch = P.pitch + dp * m
end

-- P.pad — пальцы вместо клавиш (touch.lua); клавиши геймпада и внешней клавиатуры работают и тогда
local function held(a) local p = P.pad; if p and (p.hold[a] or a == "attack") then return p.hold[a] or false end; return Input.is_action_pressed(a) end
local function just(a) if P.pad and P.pad.just[a] then return true end; return Input.is_action_just_pressed(a) end
local function motion() local p = P.pad; if p then return {x = p.dx, y = p.dy} end; return Input.get_mouse_motion() end

-- ui_open: мышь занята окном
function P.control(u, dt, ui_open)
  if ui_open ~= "menu" then for i = 1, 8 do if just("buy" .. i) then P.buy(u, i == 8 and "seeds" or S.UP[i].id) end end; if just("buyall") then P.buy(u, "all") end end      -- монеты тратятся прямо в полёте
  if u.dead then P.focus, P.hard = nil, nil; return end
  P.pos = P.pos or V(u.x, u.y, u.z); local hands = 0
  if not ui_open then
    local m = motion(); local k = .0021 * P.sens * (P.fov / 74); hands = math.abs(m.x) + math.abs(m.y)
    P.yaw = P.yaw - m.x * k; P.pitch = max(-1.35, min(1.25, P.pitch - m.y * k * (P.invert and -1 or 1)))
    local w = Input.get_mouse_wheel(); w = type(w) == "number" and w or (w and w.y) or 0; if w ~= 0 then P.zoom = max(.7, min(1.8, P.zoom - w * .1)) end
  end
  local atk = not ui_open and held("attack"); P.held = atk
  -- цель: обновляется часто, но не дёргается
  P.ft = (P.ft or 0) - dt; if P.focus and not valid(u, P.focus) then P.focus = nil; P.hard = nil; P.ft = 0 end
  if P.hard and S.dist(u, P.hard) > P.LOCK + 25 then P.hard = nil end
  if P.hard then P.focus = P.hard elseif P.ft <= 0 then P.ft = .08; P.focus = pick(u) end
  if not ui_open and just("lock") then                             -- захват: камера сама следит за целью
    if P.hard then P.hard = nil; F.ui("hover", .4) elseif P.focus then P.hard = P.focus; F.ui("click", .5) else S.ev("deny", "Рядом нет цели") end end
  local e = P.focus; u.focus = e; local d = e and S.dist(u, e) - e.r or 999; local reach = S.reach(u); P.reach = d < reach
  -- помощь в прицеливании: пока бьёте или держите захват, взгляд ведёт за целью; резкое движение мыши её перебивает
  P.calm = min(1, (P.calm or 1) + dt * 3); if hands > 30 then P.calm = .15 end
  if e and not ui_open and P.assist > 0 and (atk or P.hard) then pull(u, e, (1 - exp(-dt * (P.hard and 9 or 6.5) * P.assist)) * P.calm) end
  local cx, cy, cz = -sin(P.yaw) * cos(P.pitch), sin(P.pitch), -cos(P.yaw) * cos(P.pitch)
  -- точка под прицелом: взгляд камеры, а не птицы; рядом с целью клюв доворачивает на неё
  local c = P.pos; local tx, ty, tz = c.x + cx * 65, c.y + cy * 65, c.z + cz * 65
  if e and P.assist > 0 and view(e.x, e.y, e.z) > (P.hard and .5 or .88) then local lead = min(.5, d / 75); tx, ty, tz = e.x + e.vx * lead, e.y + e.vy * lead, e.z + e.vz * lead end
  local ax, ay, az = tx - u.x, ty - u.y, tz - u.z; local l = max(.1, sqrt(ax * ax + ay * ay + az * az)); u.ax, u.ay, u.az = ax / l, ay / l, az / l
  local f = (held("fwd") and 1 or 0) - (held("back") and .65 or 0)
  local r = (held("right") and .8 or 0) - (held("left") and .8 or 0)
  local v = (held("up") and .75 or 0) - (held("down") and .75 or 0)
  if P.pad and (P.pad.x ~= 0 or P.pad.y ~= 0) then f, r = -P.pad.y * (P.pad.y > 0 and .65 or 1), P.pad.x * .9 end
  if ui_open == "menu" then f, r, v = 0, 0, 0 end
  u.wx, u.wy, u.wz = cx * f + cos(P.yaw) * r, cy * f + v, cz * f - sin(P.yaw) * r
  P.chase = atk and e and d > reach * .8 and f >= 0                                          -- держите удар — птица сама летит к цели
  if P.chase then u.wx, u.wy, u.wz = u.wx * .5 + u.ax, u.wy * .5 + u.ay, u.wz * .5 + u.az; if u.y < ((e.wet or u.wet) and W.height or W.floor)(u.x + u.ax * 7, u.z + u.az * 7) + 2.5 then u.wy = max(u.wy, .55) end end
  local free = u.st.free; u.boosting = held("boost") and (free or (not u.tired and u.stam > 1)) and (f > 0 or P.chase) or false
  if ui_open then return end
  if atk and (d < reach or not e or d > P.LOCK * .6) then S.act.attack(u, d < reach and e or nil) end
  for s, act in pairs({q = "ab1", e = "ab2"}) do if just(act) then local ok, why = S.act.cast(u, s); if not ok and why then S.ev("deny", why, s) end end end
  if just("seeds") then if not S.act.seeds(u) then S.ev("deny", u.seeds <= 0 and (P.pad and "Семян нет" or "Семян нет — купите: клавиша 8") or "Ещё действуют") end end
end

function P.camera(u, dt)
  local t = u; local dead = u.dead
  if dead then P.dead_t = (P.dead_t or 0) + dt
    if P.dead_t > 2.6 then local b; for _, h in ipairs(S.heroes) do if h.team == u.team and h ~= u and not h.dead then if h == P.spec then b = h; break end; b = b or h end end; P.spec = b; t = b or u end
    local m = motion(); P.yaw = P.yaw - m.x * .002 * P.sens; P.pitch = max(-1.2, min(.9, P.pitch - m.y * .002 * P.sens))
  else P.dead_t, P.spec = 0, nil end
  local sp = sqrt(u.vx * u.vx + u.vy * u.vy + u.vz * u.vz); local dive = u.mo and u.mo.name == "stoop"
  local span = (t.span or 2); local want = (2.6 + span * 1.0) * P.zoom + min(1.4, sp * .03) + (dead and 3 or 0)
  P.d = P.d + (want - P.d) * (1 - exp(-dt * 5)); local cp = cos(P.pitch); local bx, by, bz = sin(P.yaw) * cp, -sin(P.pitch), cos(P.yaw) * cp
  local h = .75 + span * .30; local ox, oy, oz = t.x, t.y + h, t.z
  P.sx, P.sy, P.sz = P.sx or ox, P.sy or oy, P.sz or oz
  local k = 1 - exp(-dt * 16); if (ox - P.sx) ^ 2 + (oz - P.sz) ^ 2 > 1600 then k = 1 end
  P.sx, P.sy, P.sz = P.sx + (ox - P.sx) * k, P.sy + (oy - P.sy) * k, P.sz + (oz - P.sz) * k
  -- под водой камера ныряет следом: либо вся над гладью, либо вся под ней, чтобы граница не резала кадр
  if t.wet and (t.y < -1.6 or P.under and t.y < -.8) then P.under = true elseif P.under then P.under = false end
  local fl = P.under and W.height or W.floor; local d = P.d
  for i = 1, 6 do local q = P.d * i / 6; local x, y, z = P.sx + bx * q, P.sy + by * q, P.sz + bz * q; if y < fl(x, z) + .55 then d = max(1.6, q - P.d / 6); break end end
  P.cd = P.cd and P.cd + (d - P.cd) * (d < P.cd and 1 or 1 - exp(-dt * 4)) or d
  local x, y, z = P.sx + bx * P.cd, P.sy + by * P.cd, P.sz + bz * P.cd; y = max(y, fl(x, z) + .5); if P.under then y = min(y, -.5) elseif W.height(x, z) < 0 then y = max(y, .75) end
  P.trauma = max(0, P.trauma - dt * 1.5); local s = P.trauma ^ 2; local n = S.t * 34
  P.pos = V(x, y, z); P.cam.position = V(x + sin(n * 1.3) * s * .35, y + sin(n * 1.7) * s * .35, z); P.cam.rotation = V(P.pitch + sin(n) * s * .035, P.yaw + sin(n * 1.13) * s * .035, sin(n * .9) * s * .04 - (u.roll or 0) * .045 + (P.under and sin(S.t * 1.1) * .012 or 0))
  local ff = P.FOV + min(13, max(0, sp - u.speed * .95) * .6) + (dive and 12 or 0); P.fov = P.fov + (ff - P.fov) * (1 - exp(-dt * 4)); P.cam.fov = P.fov
  local fast = sp > 24 and not dead and not P.under; if fast ~= P.fast then P.fast = fast; P.wind.emitting = fast end
  if fast then P.wind.position = V(x + u.vx * .35, y + u.vy * .35, z + u.vz * .35); P.wind.direction = V(-u.vx / sp, -u.vy / sp, -u.vz / sp) end
end
return P
