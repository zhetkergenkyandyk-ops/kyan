-- Камера за машиной: 4 вида (близко, далеко, капот, бампер), плавное следование, поле зрения растёт со скоростью
target = nil
mode = 1
look_back = false
shake = 0
local pos = nil
local fwd_s = nil
local t = 0
local MODES = {{6.2, 2.0, 1.1}, {9.0, 3.0, 1.3}}

function snap() pos = nil end

function _process(dt)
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
  local nit = target.nitro_active
  fov = math.min(62 + speed * 0.16 + (nit and 6 or 0), 92)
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
    if nit then sh = sh + Vector3(math.sin(t * 73) * 0.012, math.sin(t * 59) * 0.012, 0) end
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
