-- первое знакомство с шефом
local U = require("scripts/util")
local A = require("scripts/audio")
local S = require("scripts/save")
local B = require("scripts/builder")
local C = require("screens/common")
local BOSS = require("data/boss")

local M = {}
local app, line, shown, full_text, text_label, t, head, chars

local function say(i)
  line = i
  full_text = BOSS.intro[i]
  chars = 0
  A.play("step1", -14, 0.6)
end

local function utf8_prefix(s, n)
  local off = utf8.offset(s, n + 1)
  return off and s:sub(1, off - 1) or s
end

local function advance()
  if chars < utf8.len(full_text) then chars = utf8.len(full_text) return end
  A.play("click", -4)
  if line >= #BOSS.intro then
    S.data.intro = true
    S.save()
    app.go("hub")
  else
    say(line + 1)
  end
end

-- кабинет шефа
function M.office(root)
  B.attach(root)
  C.night(root, { sky = Color(0, 0, 0), amb = 0.05, fogd = 0.01, vfog = 0.025 })
  B.block(Vector3(0, -0.3, -1), Vector3(9, 0.6, 9), { tex = "wood_floor" })
  B.block(Vector3(0, 1.8, -3.6), Vector3(9, 3.6, 0.3), { tex = "decrepit_wallpaper" })
  B.block(Vector3(-4.2, 1.8, -1), Vector3(0.3, 3.6, 9), { tex = "decrepit_wallpaper" })
  B.block(Vector3(4.2, 1.8, -1), Vector3(0.3, 3.6, 9), { tex = "decrepit_wallpaper" })
  B.prop("metal_office_desk", 0, -1.2, 0)
  B.prop("wooden_bookshelf_worn", -2.8, -3.1, 0)
  B.prop("painted_wooden_cabinet", 2.9, -3.1, 0)
  B.prop("vintage_oil_lamp", -0.75, -1.1, 0, 0.79, false)
  B.prop("Camera_01", 0.55, -0.95, 2.6, 0.8, false)
  B.prop("vintage_telephone_wall_clock", 1.5, -3.42, 0, 2.0, false)
  head = B.model("res://assets/monsters/shef.glb", Vector3(0, -0.02, -1.9), math.pi)
  head.animation = "idle"
  head.animation_autoplay = true
  B.light(Vector3(-0.75, 1.55, -0.9), Color(1.0, 0.66, 0.34), 3.2, 6, true, true)
  B.light(Vector3(2.5, 2.8, 1.0), Color(0.4, 0.5, 0.9), 1.4, 8)
  C.camera(root, Vector3(0.1, 1.55, 0.5), Vector3(0, 1.33, -1.9), 50)
end

function M.start(a)
  app, t = a, 0
  M.office(a.root)
  local ui = a.ui
  local box = U.rect(ui, { anchor = U.BC, y = -24, w = 1000, h = 190, color = Color(0.03, 0.025, 0.025, 0.9) })
  U.label(box, BOSS.name .. ", главный редактор", { x = 24, y = 14, w = 700, h = 26, font = 19, color = Color(1, 0.72, 0.3, 1) })
  text_label = U.label(box, "", { x = 24, y = 48, w = 952, h = 90, font = 21, wrap = true })
  U.button(box, "Дальше  [Пробел]", { anchor = U.BR, x = -16, y = -12, w = 230, h = 40, font = 18 }, advance)
  U.button(box, "Пропустить", { anchor = U.BL, x = 16, y = -12, w = 160, h = 40, font = 16 }, function() S.data.intro = true S.save() app.go("hub") end)
  A.loop("amb", "amb_indoor", -8)
  Input.set_mouse_mode(0)
  say(1)
end

function M.update(dt)
  t = t + dt
  B.animate_current(dt)
  local talking = chars < utf8.len(full_text)
  chars = math.min(utf8.len(full_text), chars + dt * 55)
  text_label.text = utf8_prefix(full_text, math.floor(chars))
  head.animation_speed = talking and 2.2 or 0.7
  if Input.is_action_just_pressed("ui_accept") then advance() end
end

return M
