-- кадр для проверки при сборке: трамплин и предметы на трассе (сцена view.tscn с узлом Track)
local STUNT = require("res://scripts/stunts.lua")
local T, built, t = nil, false, 0
function _ready()
  local id = Save.read("view_track"):gsub("%s", "")
  T = require("res://tracks/" .. id .. "/data.lua")
  STUNT.build_ramps(get_node("Track"), T, id)
  local rp = STUNT.ramps[tonumber((Save.read("view_ramp") or "1"):match("%d+")) or 1]
  local n = #T.pts; local a = T.pts[(rp.idx - 6 - 1) % n + 1]; local b = T.pts[(rp.idx - 1) % n + 1]
  local f = Vector3(b[1] - a[1], 0, b[3] - a[3]):normalized(); local r = Vector3(-f.z, 0, f.x)
  local cam = get_node("Cam")
  cam.position = rp.p - f * 16 - r * (rp.lat > 0 and 3 or -3) + Vector3(0, 2.2, 0)
  cam.rotation = Vector3(-0.08, math.atan(-f.x, -f.z) + (rp.lat > 0 and -0.12 or 0.12), 0)
end
function _process(dt)
  t = t + dt
  if not built and t > 0.05 then built = true; STUNT.build_props(get_node("Track"), T, Save.read("view_track"):gsub("%s", "")) end
end
