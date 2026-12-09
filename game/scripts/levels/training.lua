-- Пролог «Испытание»: полигон «Колоды», макет виллы в норвежском тумане.
-- Учит: обход по контейнерам (паркур), нейтрализация, переодевание, КПП, отмычка, фокусы.
local G = require("res://scripts/core/G.lua")
local UI = require("res://scripts/core/ui.lua")
local B = require("res://scripts/core/build.lua")
local PR = require("res://scripts/core/props.lua")
local NPC = require("res://scripts/core/npc.lua")

local L = {}
L.start_role = "agent"
L.start_disguise = "Костюм иллюзиониста"
L.map_scale = 3.2
L.nav_dist = 8

L.objectives = {
  { id = "pass", text = "Добыть пропуск или форму охраны полигона", required = false },
  { id = "brandt", text = "«Устранить» инструктора Брандта (маркером)", required = true },
  { id = "exit", text = "Вернуться к машине у южного въезда", required = true, hidden = true, start_hidden = true },
}

local brandt
local function npc(def) return NPC.new(B.parent, def) end
local function pt(n, x, y, z) G.points[n] = Vector3(x, y, z) end

local function build_world()
  B.box { pos = Vector3(0, -0.15, 0), size = Vector3(140, 0.3, 140), mat = "forest", name = "Земля", map = false }
  B.box { pos = Vector3(0, -0.02, 10), size = Vector3(8, 0.05, 90), mat = "gravel", name = "Дорога", map = false }
  B.box { pos = Vector3(0, -0.01, -10), size = Vector3(40, 0.04, 26), mat = "concrete", name = "Плац", map = false }
  -- ограда полигона
  for _, w in ipairs({ { 0, -40, 80, 0.3 }, { -40, 0, 0.3, 80 }, { 40, 0, 0.3, 80 } }) do
    B.box { pos = Vector3(w[1], 1.6, w[2]), size = Vector3(w[3], 3.2, w[4]), mat = "rust", name = "Ограда" }
  end
  B.box { pos = Vector3(-21, 1.6, 40), size = Vector3(38, 3.2, 0.3), mat = "rust", name = "Ограда" }
  B.box { pos = Vector3(21, 1.6, 40), size = Vector3(38, 3.2, 0.3), mat = "rust", name = "Ограда" }
  -- КПП
  B.room { name = "КПП", x = 3, z = 36, w = 4, d = 3, h = 2.8, floor = "concrete_sm", wall = "painted", ceil = "painted",
    doors = { w = { { at = 1.5, w = 1.0 } } } }
  B.box { pos = Vector3(0, 1.0, 37.5), size = Vector3(4, 0.12, 0.12), mat = "red_light", name = "Шлагбаум", col = false }
  B.ceiling_lamp(Vector3(5, 2.8, 37.5), Color(1, 0.9, 0.7), 1.2, 6)
  -- контейнеры (обход по крышам)
  for i, c in ipairs({ { -14, 30 }, { -14, 24 }, { -20, 27 }, { 16, 22 }, { 22, 22 }, { -26, 10 } }) do
    B.box { pos = Vector3(c[1], 1.3, c[2]), size = Vector3(2.4, 2.6, 6), mat = "container",
      tint = ({ Color(0.6, 0.15, 0.1), Color(0.15, 0.3, 0.55), Color(0.2, 0.45, 0.25) })[(i % 3) + 1], name = "Контейнер" }
  end
  B.box { pos = Vector3(-14, 0.5, 34.2), size = Vector3(1.2, 1.0, 1.2), mat = "planks_dark", name = "Ящик" }
  -- склад
  B.room { name = "Склад", x = -32, z = -8, w = 12, d = 14, h = 6, floor = "hangar", wall = "corrugated", ceil = "corrugated",
    doors = { e = { { at = 7, w = 3, h = 4 } }, s = { { at = 3, w = 1.2 } } } }
  B.prop("steel_frame_shelves_02", Vector3(-30.5, 0, -5), { rot = math.pi / 2 })
  B.prop("wooden_military_crate", Vector3(-27, 0, 2))
  B.prop("old_military_crate", Vector3(-25, 0, -4))
  B.ceiling_lamp(Vector3(-26, 6, -1), Color(0.9, 0.95, 1), 2.0, 12, "lamp_cold")
  -- макет виллы
  B.room { name = "Вилла: холл", x = 8, z = -24, w = 14, d = 10, h = 3.4, floor = "marble", wall = "plaster", ceil = "stucco",
    doors = { s = { { at = 7, w = 1.6 } }, n = { { at = 3, w = 1.2 } }, e = { { at = 5, w = 1.2 } } } }
  B.room { name = "Вилла: кабинет", x = 22, z = -24, w = 8, d = 10, h = 3.4, floor = "parquet", wall = "panel_wood", ceil = "stucco",
    skip = { w = true } }
  B.prop("metal_office_desk", Vector3(26.5, 0, -20), { rot = math.pi, col = Vector3(2, 0.8, 1) })
  B.prop("ArmChair_01", Vector3(26.5, 0, -18.8), { rot = math.pi })
  B.prop("Sofa_01", Vector3(14, 0, -22))
  B.ceiling_lamp(Vector3(15, 3.4, -19), Color(1, 0.85, 0.65), 1.6, 9)
  B.ceiling_lamp(Vector3(26, 3.4, -19), Color(1, 0.8, 0.6), 1.4, 7)
  -- прожекторы плаца
  for _, p in ipairs({ { -12, -2 }, { 12, -2 }, { 0, 30 } }) do
    B.prop("flood_lights", Vector3(p[1], 0, p[2]), { col = Vector3(0.6, 4, 0.6) })
    B.omni(Vector3(p[1], 4.5, p[2]), Color(0.9, 0.95, 1), 3.0, 16)
  end
  for i, p in ipairs({ { -34, 30 }, { 34, 30 }, { -34, -34 }, { 34, -34 }, { 30, 10 }, { -36, -20 } }) do
    B.prop(({ "pine_tree_01_a", "fir_tree_01_b", "pine_tree_01_c" })[(i % 3) + 1], Vector3(p[1], 0, p[2]), { rot = i, col = Vector3(0.8, 6, 0.8) })
  end
  B.prop("covered_car", Vector3(-3, 0, 52), { rot = 0.1, col = Vector3(1.8, 1.4, 4.4) })
end

local function build_interactives()
  PR.door(Vector3(22, 0, -19), "z", { label = "кабинет Брандта", locked = "pick", pins = 3 })
  PR.door(Vector3(15, 0, -14), "x", { label = "вилла", locked = "card", need_label = "пропуск полигона", pickable = true, pins = 4 })
  PR.pickup(Vector3(-29.5, 1.0, -5), "card", "пропуск полигона", { model = "clipboard",
    on_take = function() G.objective_done("pass") end })
  PR.container(Vector3(-27, 0.8, 2), "ящик с инвентарём")
  PR.note(Vector3(-25, 1.0, -4), "Памятка новобранцу",
    "1. Охрана узнаёт чужаков в форме своей смены — держись подальше от командиров.\n2. Брось карту (ЛКМ), чтобы отвлечь часового.\n3. Тело в ящик — и никто ничего не видел.\n4. Хлопушка — на крайний случай.\n                        — Т. Брандт, «Король»",
    { instinct = "памятка" })
  PR.action(Vector3(-3, 0.9, 52), "Сесть в машину (завершить испытание)", function() G.finish() end,
    { r = 3, cond = function() return G.objectives_complete() end, instinct = "выход" })
end

local function build_people()
  pt("gate", 0, 0, 38); pt("yard", 0, 0, -8); pt("store", -26, 0, -1); pt("villa", 15, 0, -11); pt("office", 26, 0, -19)
  pt("cont", -17, 0, 27); pt("east", 20, 0, 15)
  local N = G.nav
  N:grid(-36, -36, 36, 36, 0, 4)
  N:grid(-30, -6, -22, 4, 0, 2.5)
  N:grid(10, -22, 20, -16, 0, 2.5)
  N:grid(23, -22, 28, -16, 0, 2.2)
  local a, b = N:add(Vector3(-20.8, 0, -1)), N:add(Vector3(-19.2, 0, -1)); N:link(a, b)
  a, b = N:add(Vector3(15, 0, -14.8)), N:add(Vector3(15, 0, -13.2)); N:link(a, b)
  a, b = N:add(Vector3(21.2, 0, -19)), N:add(Vector3(22.8, 0, -19)); N:link(a, b)

  brandt = npc { id = "brandt", name = "Инструктор Брандт", char = "handler", role = "vip", target = true, trait = "bditelny",
    pos = Vector3(26.5, 0, -18.6), yaw = math.pi, bio = "Тео Брандт, «Король». Сегодня играет мишень. Ворчит.",
    routine = { { "wait", 30, "type" }, { "go", "villa" }, { "wait", 15, "idle" }, { "go", "office" }, { "loop" } } }
  brandt.voice = "m2"
  local defs = {
    { "t_gate", Vector3(1.5, 0, 36), { { "stay", nil, "guard", yaw = 0 } }, "bditelny" },
    { "t_store", Vector3(-20, 0, -4), { { "go", "store" }, { "wait", 12, "guard" }, { "go", "yard" }, { "wait", 10 }, { "loop" } }, "lenivy" },
    { "t_yard", Vector3(4, 0, -6), { { "go", "yard" }, { "wait", 8 }, { "go", "east" }, { "wait", 8 }, { "go", "cont" }, { "wait", 6 }, { "loop" } }, "obychny" },
    { "t_villa", Vector3(15, 0, -12.5), { { "stay", nil, "guard", yaw = 0 } }, "obychny" },
    { "t_cont", Vector3(-17, 0, 20), { { "go", "cont" }, { "wait", 10 }, { "go", "gate" }, { "wait", 6 }, { "loop" } }, "nervny" },
  }
  for i, d in ipairs(defs) do
    npc { id = d[1], name = "Охранник полигона", char = ({ "guard_a", "guard_b", "guard_c" })[(i % 3) + 1], role = "guard", guard = true,
      trait = d[4], pos = d[2], routine = d[3], outfit_role = "guard", disguise = "Охрана полигона",
      enforcer = (i == 1) and { guard = true } or nil }
  end
  B.zone("Полигон", { -40, -40, 40, 40, -2, 10 }, { "guard" }, {})
  B.zone("Подъезд", { -40, 36, 40, 70, -2, 10 }, { "agent", "guard" }, { public = true })
end

function L.build(ctx)
  for _, o in ipairs(L.objectives) do o.done = nil; o.hidden = o.start_hidden end
  local env, sun = ctx.env, ctx.sun
  env.background_mode = 2
  env.sky_type = 0
  env.sky_top_color = Color(0.25, 0.3, 0.36)
  env.sky_horizon_color = Color(0.55, 0.58, 0.6)
  env.auto_exposure = false
  env.ambient_light_source = 2
  env.ambient_light_color = Color(0.6, 0.65, 0.72)
  env.ambient_light_energy = 0.35
  env.fog_enabled = true
  env.fog_light_color = Color(0.5, 0.53, 0.56)
  env.fog_density = 0.03
  env.tonemap_exposure = 1.0
  sun.light_color = Color(0.85, 0.88, 0.95)
  sun.light_energy = 0.6
  sun.rotation = Vector3(-0.35, 0.4, 0)
  build_world()
  build_interactives()
  build_people()
  ctx.P.spawn(ctx.world, Vector3(-2, 0.1, 50), 0, "agent")
end

function L.intro()
  UI.say("Вера", "Утро, Лео. Внутри — Брандт и пятеро часовых с холостыми. Пропуск лежит на складе. Покажи, как ты исчезаешь.", 7)
end

function L.on_event(name, a)
  if (name == "kill" or name == "knockout") and a == brandt then
    G.objective_done("brandt")
    UI.say("Вера", "Есть. Брандт «мёртв» и очень недоволен. Возвращайся к машине.", 5)
    G.objective_show("exit")
  end
end

return L
