-- Главное меню
local t, busy = 0, false
local set = { vol = 9, sens = 5, q = 3, fs = true, dif = 1 }
local DN = { [0] = "Лёгкая", "Обычная", "Жёсткая" }
local Q = { "Минимальная", "Низкая", "Средняя", "Высокая", "Ультра", "Предел" }
local lamp, hero, btn, back, hum
local function mk(cls, par, o) local n = cls.new(); for k, v in pairs(o) do n[k] = v end; par:add_child(n); return n end
local function db(v) return v <= .001 and -80 or 20 * math.log(v, 10) end
local function store() if save_data then save_data((game_get("save", "")) .. "\n" .. table.concat({ set.vol, set.sens, set.q, set.fs and 1 or 0, set.dif }, ",")) end end
local function apply() game_set("volume", set.vol / 10); game_set("sens", set.sens / 5); game_set("dif", set.dif); if set_quality then set_quality(set.q) end; if set_fullscreen then set_fullscreen(set.fs) end; hum.volume_db = db(set.vol / 10 * .6) end
local function go(scene) if busy then return end; busy = true; tween(back, "color", Color(0, 0, 0, 1), .8); get_tree():create_timer(.9, function() get_tree():change_scene_to_file(scene) end) end
local function label() return { "Продолжить", "Новая игра", "Сложность: " .. DN[set.dif], "Громкость: " .. set.vol * 10 .. "%", "Мышь: " .. set.sens, "Графика: " .. Q[set.q + 1], "Полный экран: " .. (set.fs and "да" or "нет"), "Выход" } end
local function relabel() for i, s in ipairs(label()) do btn[i].text = s end end
function _ready()
  Engine.time_scale = 1; Input.mouse_mode = 0; get_tree().paused = false
  local s = load_data and load_data() or ""; if game_get("cp", "") ~= "" and game_get("cp", 0) ~= 0 and game_get("save", "") == "" and s ~= "" then end
  local save, opt = (s or ""):match("^([^\n]*)\n?([^\n]*)"); if opt and opt ~= "" then local v = {}; for x in opt:gmatch("[^,]+") do v[#v + 1] = tonumber(x) end; if #v >= 4 then set.dif = math.max(0, math.min(2, math.floor(v[5] or 1))); set.vol, set.sens, set.q, set.fs = math.floor(v[1]), math.floor(v[2]), math.floor(v[3]), v[4] == 1 end end
  if save and save ~= "" then game_set("save", save); local f = {}; for x in (save .. ";"):gmatch("([^;]*);") do f[#f + 1] = x end; if #f >= 7 then game_set("cp", f[1]); game_set("cp_has", f[2]); game_set("cp_n", f[3]); game_set("cp_w", f[4]); game_set("cp_items", f[5]); game_set("cp_key", tonumber(f[6]) or 0); game_set("cp_reel", tonumber(f[7]) or 0) end end
  local cam = mk(Camera3D, self, { fov = 40, position = Vector3(.55, 1.5, -10.6) }); cam:look_at(Vector3(-.55, 1.42, -13.2)); cam.current = true; lamp = get_node("Lamp")
  hero = mk(MeshInstance3D, self, { mesh = 9, mesh_file = "res://models/hero.glb", position = Vector3(.05, 0, -13.1), rotation = Vector3(0, math.pi * 1.06, 0) }); hero:play_animation("idle", 0, .8, true, 0)
  local at = BoneAttachment3D.new(); at.bone = "grip_r"; hero:add_child(at); mk(MeshInstance3D, at, { mesh = 9, mesh_file = "res://props/w_axe.glb" })
  local e = mk(MeshInstance3D, self, { mesh = 9, mesh_file = "res://models/hunter.glb", position = Vector3(.6, 0, -18.2), rotation = Vector3(0, 0, 0), hidden_parts = "cap_head,cap_arm_r,cap_arm_l" }); e:play_animation("idle", 0, .7, true, 1)
  mk(SpotLight3D, self, { position = Vector3(.73, 1.36, -17.94), rotation = Vector3(.03, math.pi + .10, 0), light_color = Color(.86, .94, 1, 1), light_energy = 22, spot_range = 16, spot_angle = 24, light_size = .03, shadow_enabled = true }); mk(MeshInstance3D, self, { mesh = 2, radius = .03, height = .06, shading_mode = 0, albedo_color = Color(1, 1, 1, 1), emission = Color(.86, .94, 1, 1), emission_energy = 14, cast_shadow = false, position = Vector3(.73, 1.36, -17.96) })
  hum = mk(AudioStreamPlayer, self, { stream = "res://sfx/music_box.flac", loop = true, volume_db = -6 }); hum:play(); local a = mk(AudioStreamPlayer, self, { stream = "res://sfx/amb.flac", loop = true, volume_db = -9 }); a:play()
  local R = mk(Control, self, { anchor = 9 }); mk(TextureRect, R, { anchor = 9, texture = "res://ui/scan.png", stretch_mode = 0, modulate = Color(1, 1, 1, .35) })
  mk(Label, R, { anchor = 0, position = Vector2(80, 86), size = Vector2(700, 100), font_size = 84, font_color = Color(.93, .9, .84, 1), text = "ЭФИР" }); mk(Label, R, { anchor = 0, position = Vector2(84, 178), size = Vector2(700, 40), font_size = 30, font_color = Color(.78, .1, .08, 1), text = "04:44  —  ПРЯМОЕ ВКЛЮЧЕНИЕ" })
  btn = {}; for i, s in ipairs(label()) do btn[i] = mk(Button, R, { anchor = 0, position = Vector2(80, 232 + i * 46), size = Vector2(330, 40), text = s, font_size = 21, horizontal_alignment = 0, corner_radius = 0, border_width = 0, color_normal = Color(0, 0, 0, .35), color_hover = Color(.42, .04, .04, .9), color_pressed = Color(.2, .02, .02, 1) }) end
  local has = game_get("cp", "") ~= "" and game_get("cp", "") ~= 0; btn[1].disabled = not has
  btn[1]:connect("pressed", function() store(); go("res://main.tscn") end)
  btn[2]:connect("pressed", function() game_set("cp", ""); game_set("save", ""); store(); go("res://main.tscn") end)
  btn[3]:connect("pressed", function() set.dif = (set.dif + 1) % 3; apply(); relabel(); store() end)
  btn[4]:connect("pressed", function() set.vol = (set.vol + 1) % 11; apply(); relabel(); store() end)
  btn[5]:connect("pressed", function() set.sens = set.sens % 10 + 1; apply(); relabel(); store() end)
  btn[6]:connect("pressed", function() set.q = (set.q + 1) % 6; apply(); relabel(); store() end)
  btn[7]:connect("pressed", function() set.fs = not set.fs; apply(); relabel(); store() end)
  btn[8]:connect("pressed", function() get_tree():quit() end)
  mk(Label, R, { anchor = 6, position = Vector2(80, -22), size = Vector2(900, 24), font_size = 15, font_color = Color(.6, .58, .54, .9), text = "18+. Игра содержит сцены жестокости. Все события и персонажи вымышлены." })
  back = mk(ColorRect, R, { anchor = 9, color = Color(0, 0, 0, 1) }); back.visible = true; tween(back, "color", Color(0, 0, 0, 0), 2); apply(); relabel()
end
function _process(dt) t = t + dt; local s = math.sin(t * 13) * math.sin(t * 7.7) * math.sin(t * 2.1); lamp.light_energy = s > .5 and 2 + 4 * randf() or 9 end
