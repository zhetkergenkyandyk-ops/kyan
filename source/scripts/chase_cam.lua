-- Камера за машиной: 4 вида (близко, далеко, капот, бампер) и свободная (5): вращение мышью / правым стиком / I J K L, колесо — ближе-дальше.
-- Плавное следование, поле зрения растёт со скоростью
target = nil
mode = 1
look_back = false
shake = 0
local pos = nil
local fwd_s = nil
local t = 0
local MODES = {{6.2, 2.0, 1.1}, {9.0, 3.0, 1.3}}
fly = false          -- облёт: камера летает сама по себе (из паузы), W A S D + мышь
local fly_t, fy, fp = nil, 0, 0
local fyaw, fpitch, fdist = nil, 0.32, 8.0   -- свободная камера: угол вокруг машины (мир), наклон, расстояние

function snap() pos = nil end

function _process(dt)
  if fly then   -- время гонки стоит, поэтому шаг берётся по настоящим часам
    local now = Time.get_ticks_msec(); local d = math.min((now - (fly_t or now)) / 1000, 0.1)
    if not fly_t then fy = rotation.y; fp = rotation.x end
    fly_t = now
    local mm = Input.get_mouse_motion()
    fy = fy - mm.x * 0.003 - Input.get_axis("cam_left", "cam_right") * d * 1.8
    fp = math.max(-1.5, math.min(1.5, fp - mm.y * 0.003 - Input.get_axis("cam_up", "cam_down") * d * 1.4))
    rotation = Vector3(fp, fy, 0)
    local B = global_basis
    local up = (Input.is_key_pressed("E") and 1 or 0) - (Input.is_key_pressed("Q") and 1 or 0)
    local mv = B.x * Input.get_axis("steer_left", "steer_right") - B.z * Input.get_axis("brake", "accelerate") + Vector3(0, up, 0)
    local want = global_position + mv * (d * (Input.is_key_pressed("Shift") and 45 or 14))
    local g = Physics.raycast(want + Vector3(0, 40, 0), want - Vector3(0, 1, 0), nil)
    if g and want.y < g.position.y + 0.3 and global_position.y >= g.position.y - 1 then want = Vector3(want.x, g.position.y + 0.3, want.z) end
    global_position = want
    pos = nil; return
  end
  fly_t = nil
  if not target or not is_instance_valid(target) then return end
  t = t + dt
  local B = target.global_basis
  local p = target.global_position
  local fwd = B.z * -1
  local flat = Vector3(fwd.x, 0, fwd.z)
  if flat:length() < 0.1 then flat = Vector3(0, 0, -1) end
  flat = flat:normalized()
  if not fwd_s then fwd_s = flat end
  fwd_s = fwd_s:lerp(flat, 1 - math.exp(-dt * 6)):normalized()
  local v = target.linear_velocity
  local speed = v:length()
  fov = math.min(62 + speed * 0.16, 88)
  if mode == 5 then
    if not fyaw then fyaw = math.atan(-flat.x, -flat.z) end
    local mm = Input.get_mouse_motion()
    local rs = Input.get_axis("cam_left", "cam_right"); local us = Input.get_axis("cam_up", "cam_down")
    fyaw = fyaw - mm.x * 0.006 - rs * dt * 2.4
    fpitch = math.max(-0.05, math.min(1.3, fpitch + mm.y * 0.004 + us * dt * 1.6))
    local w = Input.get_mouse_wheel and Input.get_mouse_wheel() or 0
    if type(w) ~= "number" then w = w.y or 0 end
    fdist = math.max(3.0, math.min(30.0, fdist * (1 - w * 0.1)))
    local off = Vector3(math.sin(fyaw) * math.cos(fpitch), math.sin(fpitch), math.cos(fyaw) * math.cos(fpitch)) * fdist
    local from = p + Vector3(0, 1.0, 0); local want = from + off
    local hit = Physics.raycast(from, want, target)
    global_position = hit and (hit.position + (from - want):normalized() * 0.3) or want
    look_at(from)
    pos = nil; return
  end
  fyaw = nil
  if mode <= 2 then
    local m = MODES[mode]
    local dir = look_back and (fwd_s * -1) or fwd_s
    local desired = p - dir * (m[1] + speed * 0.012) + Vector3(0, m[2], 0)
    if not pos then pos = desired end
    pos = pos:lerp(desired, 1 - math.exp(-dt * 9))
    -- не проваливаться в рельеф и стены
    local from = p + Vector3(0, 1.2, 0)
    local hit = Physics.raycast(from, pos, target)
    local cp = pos
    if hit then cp = hit.position + (from - pos):normalized() * 0.3 end
    local sh = Vector3(0, 0, 0)
    if shake > 0 then shake = math.max(0, shake - dt * 2); sh = Vector3(math.sin(t * 61) * shake * 0.05, math.sin(t * 47) * shake * 0.05, 0) end
    global_position = cp + sh
    look_at(p + dir * 3.0 + Vector3(0, m[3], 0))
  else
    local up = B.y
    local off = mode == 3 and (up * 1.18 + fwd * 0.2) or (up * 0.55 + fwd * (target.length or 2.2))
    if look_back then off = up * 1.25 - fwd * 0.5 end
    global_position = p + off
    local dir = look_back and (fwd * -1) or fwd
    look_at(global_position + dir * 20 + up * (mode == 3 and -0.4 or 0), up)
    pos = nil
  end
end
