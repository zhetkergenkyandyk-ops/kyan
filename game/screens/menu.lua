-- главное меню
local U = require("scripts/util")
local A = require("scripts/audio")
local S = require("scripts/save")
local B = require("scripts/builder")
local C = require("screens/common")
local DB = require("data/monsters")

local M = {}
local app, cam, monster, t, flash, next_flash

function M.start(a)
  app, t, next_flash = a, 0, 3
  local root = a.root
  B.attach(root)
  C.night(root, { fogd = 0.035, vfog = 0.02 })
  C.moon(root, 0.35)
  B.block(Vector3(0, -0.5, 0), Vector3(80, 1, 80), { tex = "asphalt_02", scale = 0.3 })
  B.model("res://assets/models/van.glb", Vector3(3.2, 0, -1.5), 0.7)
  B.prop("street_lamp_01", -0.5, -3.5, 0.3)
  B.light(Vector3(-0.5, 3.6, -3.5), Color(1.0, 0.72, 0.36), 7, 12, true)
  B.light(Vector3(3.0, 2.2, 0.2), Color(1.0, 0.8, 0.55), 2, 5)
  local id = DB[math.random(#DB)].id
  monster = B.model("res://assets/monsters/" .. id .. ".glb", Vector3(-1.9, 0, -6.2), math.pi + 0.25)
  monster.animation = "idle"
  monster.animation_autoplay = true
  B.blood(-1.7, -5.4, 2.6, 0, "pool")
  B.blood(0.2, -2.0, 1.2, 0, "blood2")
  for i = 1, 14 do B.prop(U.pick({ "trashbag", "cardboard_box_01", "Barrel_01", "old_tyre" }), -9 + i * 1.4, -10 - math.random() * 2, math.random() * 6) end
  cam = C.camera(root, Vector3(0, 1.55, 4.6), Vector3(0.2, 1.3, -3), 52)
  flash = Node.new("OmniLight3D")
  flash.position = Vector3(-0.6, 1.8, -3.5)
  flash.omni_range = 10
  flash.light_energy = 0
  root:add_child(flash)

  local ui = a.ui
  U.label(ui, "ПОСЛЕДНИЙ КАДР", { anchor = U.TL, x = 70, y = 70, w = 800, h = 80, font = 66, color = Color(0.93, 0.9, 0.84, 1) })
  U.label(ui, "ночной фотограф газеты «Вечерний Мрак»", { anchor = U.TL, x = 74, y = 152, w = 700, h = 28, font = 20, color = Color(0.8, 0.2, 0.18, 1) })
  local y = 240
  local function add(text, fn)
    U.button(ui, text, { anchor = U.TL, x = 74, y = y, w = 330, h = 52, font = 22 }, function() A.play("click") fn() end)
    y = y + 64
  end
  if S.exists() then add("Продолжить", function() S.load() app.go(S.data.intro and "hub" or "boss") end) end
  add("Новая игра", function() S.reset() app.go("boss") end)
  add("Выход", app.quit)
  U.label(ui, "50 аномалий · 20 мест · 26 видов оружия", { anchor = U.BL, x = 74, y = -30, w = 700, h = 24, font = 16, color = Color(0.7, 0.7, 0.72, 1) })
  A.loop("amb", "amb_menu", -4)
  Input.set_mouse_mode(0)
end

function M.update(dt)
  t = t + dt
  B.animate_current(dt)
  cam.position = Vector3(math.sin(t * 0.13) * 0.35, 1.55 + math.sin(t * 0.21) * 0.05, 4.6)
  cam:look_at(Vector3(0.2, 1.3, -3))
  next_flash = next_flash - dt
  if next_flash <= 0 then
    next_flash = randf_range(6, 12)
    flash.light_energy = 14
    A.play("shutter", -4)
    U.after(0.1, function() flash.light_energy = 0 end)
  end
end

return M
