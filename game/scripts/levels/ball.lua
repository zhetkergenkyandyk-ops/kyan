-- Миссия 1: «Зимний бал». Особняк Вальденбергов, Тироль, ночь, снегопад.
local G = require("res://scripts/core/G.lua")
local U = require("res://scripts/core/util.lua")
local UI = require("res://scripts/core/ui.lua")
local B = require("res://scripts/core/build.lua")
local PR = require("res://scripts/core/props.lua")
local MG = require("res://scripts/core/minigames.lua")
local NPC = require("res://scripts/core/npc.lua")

local L = {}
L.start_role = "guest"
L.start_disguise = "Гость бала (смокинг)"
L.map_scale = 2.6
L.nav_dist = 8

L.objectives = {
  { id = "baron", text = "Устранить барона Отто фон Вальденберга", required = true },
  { id = "book", text = "Забрать записную книжку из сейфа в кабинете барона", required = true },
  { id = "exit", text = "Покинуть особняк (машина у ворот или задний двор)", required = true, hidden = true, start_hidden = true },
  { id = "opp_poison", text = "Возможность: отравить бокал для полуночного тоста", hidden = true, start_hidden = true },
  { id = "opp_chandelier", text = "Возможность: ослабить крепление люстры над бальным залом", hidden = true, start_hidden = true },
  { id = "opp_note", text = "Возможность: выманить барона запиской графини в зимний сад", hidden = true, start_hidden = true },
}

local Y2 = 4.6           -- второй этаж
local pts = {}
local function pt(name, x, y, z) pts[name] = Vector3(x, y, z); G.points[name] = pts[name] end

local baron, bodyguard, butler, countess
local toast_t = 150      -- первый тост через 2.5 минуты, затем каждые 6 минут
local toast_state = "wait"
local poisoned, chandelier_loose, chandelier_dropped, note_planted = false, false, false, false
local chandelier_node
local safe_open = false

-- ===================================================================== геометрия
local function build_exterior()
  -- земля в снегу и подъездная площадь
  B.box { pos = Vector3(0, -0.19, 5), size = Vector3(160, 0.3, 150), mat = "snow_ground", name = "Снег", map = false }
  B.box { pos = Vector3(0, -0.02, 36), size = Vector3(26, 0.06, 32), mat = "cobble_wet", name = "Площадь", map = false }
  B.box { pos = Vector3(0, -0.01, 62), size = Vector3(8, 0.05, 24), mat = "cobble", name = "Аллея", map = false }
  -- ограда и ворота
  for _, x in ipairs({ -1, 1 }) do
    B.box { pos = Vector3(x * 21, 1.3, 52), size = Vector3(36, 2.6, 0.6), mat = "brick_dark", name = "Ограда" }
    B.box { pos = Vector3(x * 3.4, 1.6, 52), size = Vector3(0.9, 3.2, 0.9), mat = "brick_dark" }
  end
  B.box { pos = Vector3(-39, 1.3, 0), size = Vector3(0.6, 2.6, 104), mat = "brick_dark", name = "Ограда" }
  B.box { pos = Vector3(39, 1.3, 0), size = Vector3(0.6, 2.6, 104), mat = "brick_dark", name = "Ограда" }
  B.box { pos = Vector3(0, 1.3, -52), size = Vector3(78, 2.6, 0.6), mat = "brick_dark", name = "Ограда" }
  B.prop("large_iron_gate", Vector3(-1.5, 0, 52), { rot = 0.9 })
  B.prop("large_iron_gate", Vector3(1.5, 0, 52), { rot = -0.9 })
  -- фонтан
  B.cylinder { pos = Vector3(0, 0.35, 34), r = 3.2, h = 0.7, mat = "marble", seg = 48 }
  B.cylinder { pos = Vector3(0, 0.72, 34), r = 2.9, h = 0.06, mat = "water", col = false, seg = 48 }
  B.cylinder { pos = Vector3(0, 1.4, 34), r = 0.35, h = 2.0, mat = "marble" }
  B.prop("gothic_statue", Vector3(0, 2.4, 34), { scale = 0.9 })
  -- машины гостей
  B.prop("covered_car", Vector3(-9, 0, 42), { rot = 0.15, col = Vector3(1.8, 1.4, 4.4) })
  B.prop("covered_car", Vector3(-5.5, 0, 46), { rot = -0.1, col = Vector3(1.8, 1.4, 4.4) })
  B.prop("covered_car", Vector3(8, 0, 44), { rot = 3.0, col = Vector3(1.8, 1.4, 4.4) })
  -- фонари
  for _, p in ipairs({ { -6, 24 }, { 6, 24 }, { -6, 48 }, { 6, 48 }, { -12, 34 }, { 12, 34 } }) do
    B.prop("street_lamp_01", Vector3(p[1], 0, p[2]), { col = Vector3(0.3, 3.8, 0.3) })
    B.omni(Vector3(p[1], 3.7, p[2]), Color(1, 0.72, 0.42), 6.0, 15)
  end
  -- ели и кусты вокруг
  local trees = { { -28, 40 }, { -32, 18 }, { -30, -8 }, { -34, -34 }, { 28, 40 }, { 33, 20 }, { 31, -6 }, { 34, -36 },
    { -18, 48 }, { 18, 48 }, { -10, -45 }, { 12, -44 } }
  for i, p in ipairs(trees) do
    local v = ({ "fir_tree_01_a", "fir_tree_01_b", "pine_tree_01_c", "fir_tree_01_c" })[(i % 4) + 1]
    B.prop(v, Vector3(p[1], 0, p[2]), { rot = i * 1.7, scale = 0.8 + (i % 3) * 0.12, col = Vector3(0.8, 6, 0.8) })
  end
  for i, p in ipairs({ { -14, 22 }, { 14, 22 }, { -16, 28 }, { 16, 28 }, { -3, 22 }, { 3, 22 } }) do
    B.prop(({ "shrub_01", "shrub_02", "shrub_04" })[(i % 3) + 1], Vector3(p[1], 0, p[2]), { rot = i, scale = 1.2 })
  end
  -- сарай садовника на заднем дворе
  B.room { x = -34, z = -36, w = 8, d = 6, h = 3, floor = "planks_dark", wall = "planks_dark", ceil = "planks_dark",
    doors = { s = { { at = 4, w = 1.3 } } } }
  B.ceiling_lamp(Vector3(-30, 3, -33), Color(1, 0.8, 0.55), 1.2, 6)
  B.prop("steel_frame_shelves_01", Vector3(-32.5, 0, -35.4))
  B.prop("wooden_barrels_01", Vector3(-28, 0, -34.5), { col = Vector3(1.6, 1.2, 1.2) })
  -- поленница и ящики у восточной стены особняка (путь на балкон кабинета)
  B.prop("wine_barrel_01", Vector3(27.2, 0, 14.5), { col = Vector3(0.75, 0.9, 0.75) })
  B.box { pos = Vector3(27.4, 0.6, 12.6), size = Vector3(1.2, 1.2, 1.2), mat = "planks_dark", name = "Ящик" }
  B.box { pos = Vector3(27.4, 1.8, 11.2), size = Vector3(1.2, 1.2, 1.2), mat = "planks_dark", name = "Ящик" }
  B.box { pos = Vector3(27.4, 0.6, 11.2), size = Vector3(1.2, 1.2, 1.2), mat = "planks_dark", name = "Ящик" }
end

local function build_mansion()
  local H1 = 4.4
  -- фасад: цоколь и карниз
  B.box { pos = Vector3(0, 0.25, 20.6), size = Vector3(50.6, 0.5, 1.0), mat = "granite", name = "Цоколь", map = false }
  B.box { pos = Vector3(0, 9.5, 20.4), size = Vector3(50.6, 0.6, 0.8), mat = "stucco", name = "Карниз", map = false }
  -- ступени крыльца
  B.stairs(Vector3(0, -0.6, 24), "-z", 0.6, 3, 8, "granite", 4)
  -- крыша (плита) и скатная кровля под снегом
  B.box { pos = Vector3(0, 9.9, 0), size = Vector3(51, 0.4, 43), mat = "slate", name = "Крыша", map = false }
  B.prism { pos = Vector3(0, 12.4, -1), size = Vector3(44, 4.6, 51.6), rot = Vector3(0, math.pi / 2, 0), mat = "roof_slate" }
  B.prism { pos = Vector3(0, 12.47, -1), size = Vector3(43.4, 4.5, 51.9), rot = Vector3(0, math.pi / 2, 0), mat = "snow", shadow = false }
  B.box { pos = Vector3(0, 9.75, 20.75), size = Vector3(51.4, 0.5, 1.0), mat = "stucco", name = "Карниз", map = false }
  for _, x in ipairs({ -16, -6, 9, 19 }) do
    B.box { pos = Vector3(x, 13.2, 4), size = Vector3(1.2, 3.2, 1.2), mat = "brick_dark", name = "Труба", map = false }
    B.box { pos = Vector3(x, 14.85, 4), size = Vector3(1.5, 0.15, 1.5), mat = "snow", col = false }
  end
  -- портик: колонны, антаблемент, фронтон
  for _, x in ipairs({ -4.6, -1.6, 1.6, 4.6 }) do
    B.cylinder { pos = Vector3(x, 2.3, 23.0), r = 0.34, h = 4.6, mat = "marble" }
    B.box { pos = Vector3(x, 0.15, 23.0), size = Vector3(0.95, 0.3, 0.95), mat = "granite", map = false }
    B.box { pos = Vector3(x, 4.5, 23.0), size = Vector3(0.9, 0.2, 0.9), mat = "stucco", col = false }
  end
  B.box { pos = Vector3(0, 4.9, 21.9), size = Vector3(11.2, 0.6, 2.6), mat = "stucco", name = "Антаблемент", map = false }
  B.prism { pos = Vector3(0, 6.1, 21.9), size = Vector3(11.4, 1.8, 2.5), mat = "stucco" }
  B.prism { pos = Vector3(0, 6.2, 21.9), size = Vector3(11.8, 1.9, 2.3), mat = "snow", shadow = false }
  B.omni(Vector3(0, 4.2, 22.6), Color(1, 0.78, 0.5), 3.5, 8)

  -- ВЕСТИБЮЛЬ (двойная высота)
  B.room { name = "Вестибюль", x = -7, z = 6, w = 14, d = 14, h = 9, floor = "marble_polish", wall = "stucco_cream", ceil = "stucco", trim = "gold",
    wainscot = { mat = "cherry", h = 1.2 }, coffer = 2.8,
    doors = { s = { { at = 7, w = 3.2, h = 3.6 } }, n = { { at = 7, w = 4, h = 4.2 } },
      w = { { at = 7, w = 1.6 }, { at = 2, w = 1.6, h = 2.4, sill = Y2 } }, e = { { at = 7, w = 1.6 }, { at = 2, w = 1.6, h = 2.4, sill = Y2 } } } }
  -- галерея второго этажа
  B.box { pos = Vector3(0, Y2 - 0.15, 8.0), size = Vector3(13.8, 0.3, 4.0), mat = "marble", name = "Галерея", map = false }
  B.box { pos = Vector3(0, Y2 + 0.5, 10.0), size = Vector3(6.6, 1.0, 0.12), mat = "gold", name = "Перила" }
  -- парадные лестницы вдоль стен
  B.stairs(Vector3(-5.6, 0, 19.2), "-z", Y2, 9.0, 2.4, "marble_white", 26)
  B.stairs(Vector3(5.6, 0, 19.2), "-z", Y2, 9.0, 2.4, "marble_white", 26)
  for _, rx in ipairs({ -4.35, 4.35 }) do
    B.box { pos = Vector3(rx, Y2 * 0.5 + 0.95, 14.7), size = Vector3(0.09, 0.09, 10.2), mat = "gold", rot = Vector3(0.47, 0, 0), col = false, name = "Поручень" }
    for k = 0, 16 do
      local zz = 19.0 - k * 0.53
      local yy = Y2 * (19.2 - zz) / 9.0
      B.cylinder { pos = Vector3(rx, yy + 0.47, zz), r = 0.035, h = 0.94, mat = "marble_white", col = false, seg = 8 }
    end
  end
  -- колонны и люстра
  for _, x in ipairs({ -3.2, 3.2 }) do
    B.cylinder { pos = Vector3(x, Y2 / 2, 10.3), r = 0.35, h = Y2, mat = "marble" }
  end
  B.prop("Chandelier_03", Vector3(0, 9, 14), { scale = 2.4 })
  B.omni(Vector3(0, 7.2, 14), Color(1, 0.8, 0.55), 2.6, 14)
  B.omni(Vector3(0, 3, 17), Color(1, 0.82, 0.6), 2.0, 10)
  B.prop("ornate_mirror_01", Vector3(-6.85, 1.2, 4 + 13), { rot = math.pi / 2, scale = 1.4 })
  B.prop("vintage_grandfather_clock_01", Vector3(6.6, 0, 16), { rot = -math.pi / 2, col = Vector3(0.6, 2.2, 0.5) })
  B.prop("marble_bust_01", Vector3(-2.5, 1.1, 18.8), { rot = math.pi, scale = 1.6 })
  B.box { pos = Vector3(-2.5, 0.55, 18.8), size = Vector3(0.5, 1.1, 0.5), mat = "marble" }
  B.prop("marble_bust_01", Vector3(2.5, 1.1, 18.8), { rot = math.pi, scale = 1.6 })
  B.box { pos = Vector3(2.5, 0.55, 18.8), size = Vector3(0.5, 1.1, 0.5), mat = "marble" }
  B.prop("potted_plant_02", Vector3(-6, 0, 7), { scale = 1.5 })
  B.prop("potted_plant_02", Vector3(6, 0, 7), { scale = 1.5 })
  -- ковёр
  B.box { pos = Vector3(0, 0.012, 13), size = Vector3(3.2, 0.02, 13), mat = "velvet_red", col = false, map = false }
  -- портрет основателя (подсказка к сейфу) на галерее
  B.prop("fancy_picture_frame_01", Vector3(0, Y2 + 1.6, 6.15), { scale = 2.2 })
  PR.note(Vector3(0, Y2 + 1.0, 6.6), "Портрет основателя",
    "Масло, холст. Латунная табличка под рамой:\n\n«ИОГАНН ФОН ВАЛЬДЕНБЕРГ\nОсновал наш дом 12 декабря 1784 года.\nЧесть. Терпение. Тишина.»\n\nКто-то карандашом приписал на раме: «день — век — год».",
    { instinct = "портрет (подсказка)", on_read = function() G.player.known_combo = "12 — 17 — 84"; UI.notify("Возможная комбинация сейфа: 12-17-84") end })

  -- БАЛЬНЫЙ ЗАЛ
  B.room { name = "Бальный зал", x = -11, z = -16, w = 22, d = 22, h = 9, floor = "marble_polish", wall = "stucco_cream", ceil = "stucco", trim = "gold",
    wainscot = { mat = "cherry", h = 1.3 }, coffer = 3.66,
    skip = { s = true },
    doors = { w = { { at = 11, w = 2.2, h = 3.2 } }, e = { { at = 11, w = 2.2, h = 3.2 } },
      n = { { at = 3, w = 1.2 } } } }
  -- стены вестибюля к залу уже есть (общая стена z=6), добавим колонны по периметру
  for i = 0, 4 do
    local z = -13 + i * 4.4
    B.cylinder { pos = Vector3(-10.2, 4.5, z), r = 0.42, h = 9, mat = "marble" }
    B.cylinder { pos = Vector3(10.2, 4.5, z), r = 0.42, h = 9, mat = "marble" }
  end
  -- зеркала в золочёных рамах между колоннами и бархатные портьеры за сценой
  for _, side in ipairs({ -1, 1 }) do
    local wx = side * 10.86
    for _, mz in ipairs({ -10.8, -1.95, 2.45 }) do
      B.box { pos = Vector3(wx, 3.8, mz), size = Vector3(0.04, 4.6, 1.7), mat = "mirror", col = false, shadow = false, name = "Зеркало" }
      B.box { pos = Vector3(wx - side * 0.02, 3.8, mz), size = Vector3(0.06, 4.9, 2.0), mat = "gold", col = false, name = "Рама" }
      B.box { pos = Vector3(wx - side * 0.05, 6.55, mz), size = Vector3(0.12, 0.5, 2.3), mat = "gold", col = false, name = "Картуш" }
    end
  end
  for i = 0, 21 do
    local x = -10.5 + i * 1.0
    B.box { pos = Vector3(x, 4.6, -15.72 + (i % 2) * 0.12), size = Vector3(1.08, 9.0, 0.18), mat = "velvet_red", col = false, name = "Портьера" }
  end
  B.box { pos = Vector3(0, 8.6, -15.55), size = Vector3(22, 0.8, 0.3), mat = "gold", col = false, name = "Ламбрекен" }
  -- настенные бра между зеркалами
  for _, side in ipairs({ -1, 1 }) do
    for _, bz in ipairs({ -13, -8.6, -0.2, 4.4 }) do
      local bx = side * 10.6
      B.box { pos = Vector3(bx, 3.6, bz + 0.7), size = Vector3(0.18, 0.32, 0.18), mat = "lamp", col = false, shadow = false }
      B.box { pos = Vector3(bx, 3.6, bz - 0.7), size = Vector3(0.18, 0.32, 0.18), mat = "lamp", col = false, shadow = false }
      B.omni(Vector3(bx - side * 0.5, 3.7, bz), Color(1, 0.72, 0.45), 1.3, 7)
    end
  end

  -- сцена оркестра
  B.box { pos = Vector3(0, 0.3, -14), size = Vector3(12, 0.6, 4), mat = "planks_dark", name = "Сцена" }
  B.stairs(Vector3(0, 0, -11.6), "-z", 0.6, 0.8, 3, "planks_dark", 3)
  -- столик тоста и стулья вдоль стен
  B.box { pos = Vector3(0, 0.45, -9.2), size = Vector3(2.4, 0.9, 0.9), mat = "cloth_white", name = "Стол тоста" }
  B.prop("brass_goblets", Vector3(0.4, 0.9, -9.2))
  B.prop("brass_candleholders", Vector3(-0.6, 0.9, -9.2))
  for i = 0, 5 do
    B.prop("dining_chair_02", Vector3(-9.3, 0, -10 + i * 2.8), { rot = -math.pi / 2 })
    B.prop("dining_chair_02", Vector3(9.3, 0, -10 + i * 2.8), { rot = math.pi / 2 })
  end
  -- главная люстра (ослабляемая) и боковые
  chandelier_node = B.prop("Chandelier_01", Vector3(0, 9, -3), { scale = 3.2 })
  B.prop("Chandelier_01", Vector3(-6, 9, -3), { scale = 2.2 })
  B.prop("Chandelier_01", Vector3(6, 9, -3), { scale = 2.2 })
  B.omni(Vector3(0, 6.2, -3), Color(1, 0.8, 0.55), 5, 18)
  B.omni(Vector3(-6, 6.8, -3), Color(1, 0.8, 0.55), 2.5, 11)
  B.omni(Vector3(6, 6.8, -3), Color(1, 0.8, 0.55), 2.5, 11)
  B.omni(Vector3(0, 4.5, -10.5), Color(1, 0.75, 0.5), 1.4, 9)
  -- инструменты оркестра
  B.box { pos = Vector3(-3.5, 1.1, -14.5), size = Vector3(1.6, 1.0, 0.7), mat = "black_gloss", name = "Рояль" }
  B.box { pos = Vector3(-3.5, 0.75, -14.5), size = Vector3(0.2, 0.3, 0.2), mat = "black_gloss", col = false }

  -- ГАРДЕРОБ (запад от вестибюля) и КУРИТЕЛЬНАЯ (восток)
  B.room { name = "Гардероб", x = -11, z = 6, w = 4, d = 14, h = H1, floor = "parquet_diag", wall = "panel_wood", ceil = "stucco",
    skip = { e = true }, doors = { w = { { at = 10, w = 1.2 } }, n = { { at = 2, w = 1.4 } } } }
  B.prop("GothicCabinet_01", Vector3(-10.5, 0, 17), { rot = math.pi / 2, col = Vector3(1.7, 2.3, 0.9) })
  PR.container(Vector3(-9.8, 1, 17), "шкаф гардероба")
  B.prop("GothicCabinet_01", Vector3(-10.5, 0, 9.5), { rot = math.pi / 2, col = Vector3(1.7, 2.3, 0.9) })
  B.ceiling_lamp(Vector3(-9, H1, 13), Color(1, 0.8, 0.6), 1.2, 7)
  B.room { name = "Курительная", x = 7, z = 6, w = 4, d = 14, h = H1, floor = "parquet_diag", wall = "panel_wood", ceil = "stucco",
    skip = { w = true }, doors = { e = { { at = 7, w = 1.2 } } } }
  B.prop("ArmChair_01", Vector3(9.5, 0, 10), { rot = -math.pi / 2 })
  B.prop("ArmChair_01", Vector3(9.5, 0, 12), { rot = -math.pi / 2 })
  B.prop("chess_set", Vector3(9.3, 0.55, 11))
  B.box { pos = Vector3(9.3, 0.27, 11), size = Vector3(0.6, 0.55, 0.6), mat = "cherry" }
  B.ceiling_lamp(Vector3(9, H1, 13), Color(1, 0.75, 0.5), 1.0, 7)

  -- СТОЛОВАЯ (запад) — фуршет
  B.room { name = "Столовая", x = -25, z = -16, w = 14, d = 18, h = H1, floor = "parquet", wall = "jacquard", ceil = "stucco", trim = "gold",
    skip = { e = true }, doors = { s = { { at = 11, w = 1.3 } }, n = { { at = 7, w = 1.2 } } } }
  for i = 0, 2 do
    B.prop("dining_table", Vector3(-18, 0, -12 + i * 5), { col = Vector3(2.2, 0.9, 1.4) })
    B.prop("strawberry_chocolate_cake", Vector3(-18.4, 0.87, -12 + i * 5))
    B.prop("carrot_cake", Vector3(-17.4, 0.87, -12 + i * 5))
    B.prop("wine_bottles_01", Vector3(-18.9, 0.87, -11.8 + i * 5))
    B.prop("brass_candleholders", Vector3(-17.8, 0.87, -12.3 + i * 5))
  end
  B.prop("Chandelier_02", Vector3(-18, H1 - 0.95, -7), { scale = 1.4 })
  B.omni(Vector3(-18, 3.2, -7), Color(1, 0.78, 0.55), 3, 12)
  B.prop("vintage_cabinet_01", Vector3(-24.4, 0, -6), { rot = math.pi / 2 })
  B.prop("fancy_picture_frame_02", Vector3(-24.85, 1.6, -11), { rot = math.pi / 2, scale = 1.6 })

  -- КУХНЯ (запад, юг)
  B.room { name = "Кухня", x = -25, z = 2, w = 14, d = 18, h = H1, floor = "tiles", wall = "tiles", ceil = "painted",
    skip = { n = true }, doors = { e = { { at = 14, w = 1.2 } }, w = { { at = 4, w = 1.3 } } } }
  B.wall("x", 2, -25.1, -10.9, 0, H1, 0.2, "jacquard", { { at = -14, w = 1.3 } })
  for i = 0, 2 do
    B.box { pos = Vector3(-18, 0.45, 8 + i * 3.4), size = Vector3(4.5, 0.9, 1.1), mat = "steel", name = "Стол повара" }
  end
  B.box { pos = Vector3(-24.4, 0.45, 12), size = Vector3(1.0, 0.9, 12), mat = "steel", name = "Плиты" }
  B.prop("CashRegister_01", Vector3(-18, 0.9, 14.8))
  B.prop("brass_vase_01", Vector3(-24.4, 0.9, 9))
  B.prop("wine_bottles_01", Vector3(-17, 0.9, 8))
  B.prop("croissant", Vector3(-19, 0.9, 11.4))
  B.prop("food_apple_01", Vector3(-18.5, 0.9, 11.6))
  B.ceiling_lamp(Vector3(-18, H1, 7), Color(0.95, 0.97, 1), 2.5, 9, "lamp_cold")
  B.ceiling_lamp(Vector3(-18, H1, 15), Color(0.95, 0.97, 1), 2.5, 9, "lamp_cold")
  B.prop("plastic_crate_01", Vector3(-12, 0, 19))
  PR.container(Vector3(-24, 1, 17.5), "холодильная камера")
  B.box { pos = Vector3(-24.2, 1.1, 17.5), size = Vector3(1.4, 2.2, 2.2), mat = "steel", name = "Холодильник" }

  -- ЗИМНИЙ САД (восток, север) — стеклянные стены
  B.room { name = "Зимний сад", x = 11, z = -16, w = 14, d = 18, h = 6.5, floor = "granite", wall = "stucco", ceil = "glass", skip = { w = true, e = true },
    doors = { s = { { at = 7, w = 1.4 } }, n = { { at = 7, w = 1.2 } } } }
  B.wall("z", 25, -15.9, 1.9, 0, 6.5, 0.2, "stucco", { { at = -12, w = 3, h = 4.5, sill = 0.8, glass = true }, { at = -7, w = 3, h = 4.5, sill = 0.8, glass = true }, { at = -2, w = 3, h = 4.5, sill = 0.8, glass = true } })
  B.prop("island_tree_01_a", Vector3(18, 0, -8), { scale = 0.9, col = Vector3(0.6, 3, 0.6) })
  B.cylinder { pos = Vector3(18, 0.25, -8), r = 2.2, h = 0.5, mat = "granite" }
  for i, p in ipairs({ { 13, -14 }, { 23, -14 }, { 13, -1 }, { 23, -1 }, { 14, -5 }, { 22, -11 } }) do
    B.prop(({ "potted_plant_01", "potted_plant_04", "potted_plant_02" })[(i % 2) + 1], Vector3(p[1], 0, p[2]), { scale = 1.6 })
  end
  B.prop("sofa_02", Vector3(21, 0, -3.5), { rot = math.pi })
  B.prop("gothic_coffee_table", Vector3(21, 0, -2.4))
  B.omni(Vector3(18, 5, -8), Color(0.75, 0.85, 1), 2.0, 14)
  B.omni(Vector3(21, 2.5, -2), Color(1, 0.75, 0.5), 1.2, 6)

  -- БИБЛИОТЕКА (восток, юг)
  B.room { name = "Библиотека", x = 11, z = 2, w = 14, d = 18, h = H1, floor = "planks_dark", wall = "panel_wood", ceil = "panel_wood", trim = "gold",
    skip = { n = true, w = true }, doors = {} }
  B.wall("z", 11, 2.1, 19.9, 0, H1, 0.2, "panel_wood", { { at = 13, w = 1.2 } })
  for i = 0, 5 do
    B.prop("wooden_bookshelf_worn", Vector3(24.5, 0, 4 + i * 2.6), { rot = -math.pi / 2, col = Vector3(1.8, 2.2, 0.5) })
  end
  B.prop("Sofa_01", Vector3(17, 0, 10), { rot = 0 })
  B.prop("ArmChair_01", Vector3(15, 0, 13), { rot = math.pi * 0.75 })
  B.prop("WoodenTable_01", Vector3(17, 0, 12))
  B.prop("book_encyclopedia_set_01", Vector3(17, 0.78, 12))
  B.prop("mantel_clock_01", Vector3(14, 0, 19.4))
  B.prop("scandinavian_masonry_heater", Vector3(13, 0, 19), { col = Vector3(1.2, 2.5, 1.0) })
  B.ceiling_lamp(Vector3(17, H1, 11), Color(1, 0.75, 0.5), 1.8, 10)
  B.omni(Vector3(13, 1.2, 18.2), Color(1, 0.5, 0.2), 1.5, 5)

  -- СЛУЖЕБНЫЙ КОРИДОР (север)
  B.room { name = "Служебный коридор", x = -25, z = -22, w = 50, d = 6, h = H1, floor = "concrete_sm", wall = "painted", ceil = "painted",
    skip = { s = true }, doors = { n = { { at = 5, w = 1.4 } } } }
  B.wall("x", -16, -25.1, -11, 0, H1, 0.2, "jacquard", { { at = -18, w = 1.2 } })
  B.wall("x", -16, 11, 25.1, 0, H1, 0.2, "stucco", { { at = 18, w = 1.2 } })
  B.ceiling_lamp(Vector3(-12, H1, -19), Color(0.95, 0.97, 1), 1.2, 8, "lamp_cold")
  B.ceiling_lamp(Vector3(6, H1, -19), Color(0.95, 0.97, 1), 1.2, 8, "lamp_cold")
  B.prop("metal_trash_can", Vector3(-20, 0, -21.4))
  B.prop("cardboard_box_01", Vector3(-3, 0, -21.3))
  B.prop("WetFloorSign_01", Vector3(2, 0, -18))
  B.prop("wooden_ladder", Vector3(0, 0, -21.6), { rot = 0 })
  PR.container(Vector3(-6, 1, -21), "бельевой ящик")
  B.box { pos = Vector3(-6, 0.5, -21.3), size = Vector3(1.6, 1.0, 0.9), mat = "planks_dark", name = "Ящик" }

  -- ВТОРОЙ ЭТАЖ: западное крыло (гостевые покои) и восточное (кабинет барона)
  B.room { name = "Коридор (2 эт.)", x = -11, z = 6, w = 4, d = 14, y = Y2, h = 3.6, floor = "parquet", wall = "jacquard", ceil = "stucco",
    skip = { e = true }, doors = { w = { { at = 10, w = 1.2 } } } }
  B.room { name = "Покои графини", x = -25, z = 2, w = 14, d = 18, y = Y2, h = 3.6, floor = "parquet", wall = "jacquard", ceil = "stucco", trim = "gold",
    doors = {} }
  B.prop("GothicBed_01", Vector3(-20, Y2, 6), { col = Vector3(2, 1, 2.3) })
  B.prop("GothicCommode_01", Vector3(-24.4, Y2, 12), { rot = math.pi / 2 })
  B.prop("ornate_mirror_01", Vector3(-24.85, Y2 + 1.4, 12), { rot = math.pi / 2 })
  B.ceiling_lamp(Vector3(-18, Y2 + 3.6, 11), Color(1, 0.8, 0.6), 1.5, 9)
  PR.container(Vector3(-15, Y2 + 1, 4), "платяной шкаф")
  B.prop("GothicCabinet_01", Vector3(-15, Y2, 2.5), { col = Vector3(1.7, 2.3, 0.9) })
  B.room { name = "Коридор кабинета", x = 7, z = 6, w = 4, d = 14, y = Y2, h = 3.6, floor = "parquet", wall = "panel_wood", ceil = "stucco",
    skip = { w = true }, doors = {} }
  B.room { name = "Кабинет барона", x = 11, z = 2, w = 14, d = 18, y = Y2, h = 3.6, floor = "parquet", wall = "panel_wood", ceil = "panel_wood", trim = "gold",
    skip = { w = true }, doors = { e = { { at = 9, w = 1.4, h = 2.4 } } } }
  -- общая стена коридор/кабинет с запертой дверью
  B.wall("z", 11, 2.1, 19.9, Y2, 3.6, 0.2, "panel_wood", { { at = 13, w = 1.2 } })
  B.prop("metal_office_desk", Vector3(18, Y2, 10), { rot = math.pi, col = Vector3(2, 0.8, 1) })
  B.prop("ArmChair_01", Vector3(18, Y2, 11.2), { rot = math.pi })
  B.prop("desk_lamp_arm_01", Vector3(17.2, Y2 + 0.79, 9.8))
  B.prop("classic_laptop", Vector3(18.4, Y2 + 0.79, 9.9))
  B.prop("wooden_bookshelf_worn", Vector3(24.5, Y2, 4), { rot = -math.pi / 2 })
  B.prop("horse_statue_01", Vector3(18.9, Y2 + 0.79, 9.6), { scale = 1.5 })
  B.prop("fancy_picture_frame_02", Vector3(12, Y2 + 1.7, 19.85), { scale = 1.6, rot = math.pi })
  B.ceiling_lamp(Vector3(18, Y2 + 3.6, 10), Color(1, 0.78, 0.55), 1.8, 10)
  -- сейф
  B.box { pos = Vector3(13.2, Y2 + 0.6, 2.5), size = Vector3(1.0, 1.2, 0.8), mat = "steel", name = "Сейф" }
  PR.action(Vector3(13.2, Y2 + 0.8, 3.1), "Вскрыть сейф", function()
    if safe_open then return end
    MG.safe(G.player, { 12, 17, 84 }, function(ok)
      if ok then
        safe_open = true
        G.player.give("book", "записная книжка барона")
        G.objective_done("book")
        UI.say("Валет", "Книжка у меня. Одно имя: «Вортекс». Неон. Код у него в голове.", 5)
      end
    end)
  end, { illegal = true, instinct = "сейф", cond = function() return not safe_open end })
  -- балкон кабинета (вход снаружи по ящикам)
  B.box { pos = Vector3(26.4, Y2 - 0.15, 11), size = Vector3(2.6, 0.3, 6), mat = "granite", name = "Балкон", map = false }
  B.box { pos = Vector3(27.6, Y2 + 0.5, 11), size = Vector3(0.12, 1.0, 6), mat = "granite", name = "Балюстрада" }
  B.box { pos = Vector3(26.4, Y2 + 0.5, 8.05), size = Vector3(2.6, 1.0, 0.12), mat = "granite", name = "Балюстрада" }
  B.box { pos = Vector3(26.4, Y2 + 0.5, 13.95), size = Vector3(2.6, 1.0, 0.12), mat = "granite", name = "Балюстрада" }

  -- ЧЕРДАК над бальным залом: мостки и лебёдка люстры
  B.box { pos = Vector3(0, 9.35, -3), size = Vector3(3, 0.2, 10), mat = "planks_dark", name = "Мостки", map = false }
  B.room { name = "Чердак", x = -3, z = -8, w = 6, d = 10, y = 9.45, h = 2.4, floor = false, wall = "planks_dark", ceil = "planks_dark" }
  B.box { pos = Vector3(1.6, 10.0, -3), size = Vector3(0.8, 1.0, 0.8), mat = "rust", name = "Лебёдка" }
  B.omni(Vector3(0, 11, -3), Color(1, 0.75, 0.45), 0.7, 6)

  -- внешняя «кожа» фасада: штукатурка с оконными проёмами, рамы, тёплый свет изнутри
  local wins = { -21.5, -17.5, -13.5, 13.5, 17.5, 21.5 }
  local holes = { { at = 0, w = 3.2, h = 3.6 } }
  for _, x in ipairs(wins) do holes[#holes + 1] = { at = x, w = 1.7, h = 2.5, sill = 0.9 } end
  B.wall("x", 20.35, -25.3, 25.3, 0, Y2, 0.3, "stucco", holes)
  local holes2 = {}
  for _, x in ipairs(wins) do holes2[#holes2 + 1] = { at = x, w = 1.7, h = 2.2, sill = 0.7 } end
  for _, x in ipairs({ -3.5, 3.5 }) do holes2[#holes2 + 1] = { at = x, w = 1.7, h = 3.4, sill = 0.5 } end
  B.wall("x", 20.35, -25.3, 25.3, Y2, 9.6 - Y2, 0.3, "stucco", holes2)
  B.box { pos = Vector3(0, Y2 - 0.1, 20.55), size = Vector3(50.6, 0.25, 0.5), mat = "stucco", name = "Пояс", map = false }
  local function window(x, y, w, h)
    B.box { pos = Vector3(x, y + h / 2, 20.14), size = Vector3(w, h, 0.04), mat = "window_warm", col = false, shadow = false }
    B.box { pos = Vector3(x, y + h / 2, 20.3), size = Vector3(0.07, h, 0.07), mat = "cherry", col = false }
    B.box { pos = Vector3(x, y + h * 0.62, 20.3), size = Vector3(w, 0.07, 0.07), mat = "cherry", col = false }
    B.box { pos = Vector3(x, y - 0.06, 20.62), size = Vector3(w + 0.3, 0.12, 0.35), mat = "stucco", col = false }
    B.box { pos = Vector3(x, y + h + 0.18, 20.55), size = Vector3(w + 0.4, 0.3, 0.25), mat = "stucco", col = false }
  end
  for _, x in ipairs(wins) do
    window(x, 0.9, 1.7, 2.5)
    window(x, Y2 + 0.7, 1.7, 2.2)
  end
  for _, x in ipairs({ -3.5, 3.5 }) do window(x, Y2 + 0.5, 1.7, 3.4) end
  -- тёплый свет из окон на снег
  for _, x in ipairs({ -17.5, 17.5 }) do B.omni(Vector3(x, 1.8, 22), Color(1, 0.65, 0.35), 2.2, 7) end
  -- архитектурная подсветка фасада снизу
  for _, x in ipairs({ -23.5, -11, 11, 23.5 }) do
    B.spot(Vector3(x, 0.2, 21.6), Vector3(1.3, 0, 0), Color(1, 0.82, 0.6), 9, 14, 38)
  end
  -- фонари у входа
  for _, x in ipairs({ -2.4, 2.4 }) do
    B.prop("street_lamp_02", Vector3(x, 0, 21.2), { scale = 0.7 })
  end
  B.omni(Vector3(0, 3.6, 22.4), Color(1, 0.75, 0.45), 4.0, 10)
  B.omni(Vector3(0, 4, 23), Color(1, 0.8, 0.55), 3.5, 10)
  -- заполняющий свет интерьеров (вместо глобального освещения)
  B.fill(-11, -16, 11, 6, 5.5, 7.3, Color(1, 0.78, 0.55), 0.3, 12)     -- бальный зал
  B.fill(-7, 6, 7, 20, 5.0, 7, Color(1, 0.78, 0.55), 0.3, 11)          -- вестибюль
  B.fill(-25, -16, -11, 20, 2.6, 9, Color(1, 0.8, 0.6), 0.25, 10)      -- столовая, кухня
  B.fill(11, -16, 25, 20, 2.6, 9, Color(0.95, 0.85, 0.7), 0.25, 10)    -- сад, библиотека
  -- холодный лунный заполняющий свет двора
  B.fill(-24, 24, 24, 50, 7, 16, Color(0.45, 0.55, 0.85), 0.35, 22)
  -- пилястры и руст фасада
  for _, x in ipairs({ -24.9, -19.5, -15.5, -11.5, -7.6, 7.6, 11.5, 15.5, 19.5, 24.9 }) do
    B.box { pos = Vector3(x, 4.8, 20.6), size = Vector3(0.6, 9.4, 0.22), mat = "stucco", col = false, name = "Пилястра" }
  end
  for k = 0, 7 do
    B.box { pos = Vector3(0, 0.25 + k * 0.55, 20.52), size = Vector3(50.8, 0.05, 0.06), mat = "stucco", tint = Color(0.6, 0.6, 0.62), col = false, shadow = false }
  end
  -- снег: карнизы, подоконники, пояс, бортик фонтана, сугробы по краям двора
  B.snow(Vector3(0, 10.0, 20.85), Vector3(51.2, 0.14, 0.75))
  B.snow(Vector3(0, Y2 + 0.03, 20.7), Vector3(50.6, 0.08, 0.4))
  for _, x in ipairs({ -21.5, -17.5, -13.5, 13.5, 17.5, 21.5 }) do
    B.snow(Vector3(x, 0.9, 20.68), Vector3(1.95, 0.07, 0.3))
    B.snow(Vector3(x, Y2 + 0.7, 20.68), Vector3(1.95, 0.07, 0.3))
  end
  B.snow(Vector3(0, 5.2, 21.9), Vector3(11.2, 0.1, 2.6))
  for _, p in ipairs({ { -12.5, 36, 1.2, 30 }, { 12.5, 36, 1.2, 30 }, { -8, 51, 9, 1.0 }, { 8, 51, 9, 1.0 } }) do
    B.box { pos = Vector3(p[1], 0.12, p[2]), size = Vector3(p[3], 0.3, p[4]), mat = "snow", col = false, shadow = false, map = false, name = "Сугроб" }
  end
end

-- двери, предметы, возможности
local function build_interactives()
  local D = PR.door
  -- дверь кабинета (заперта, ключ у дворецкого или отмычка)
  D(Vector3(11, Y2, 15), "z", { label = "кабинет барона", locked = "study_key", need_label = "ключ от кабинета", pickable = true, pins = 5 })
  -- балконная дверь кабинета
  D(Vector3(25, Y2, 11), "z", { label = "балконная дверь", locked = "pick", pins = 3, mat = "glass" })
  -- дверь кухни из гардероба
  D(Vector3(-11, 0, 16), "z", { label = "кухня (служебная)" })
  -- сарай садовника
  D(Vector3(-30, 0, -30), "x", { label = "сарай садовника", locked = "pick", pins = 3, mat = "planks_dark" })
  -- задняя дверь служебного коридора
  D(Vector3(-20, 0, -22), "x", { label = "задний двор" })

  -- яд садовника
  PR.pickup(Vector3(-32.5, 1.0, -35.2), "poison", "крысиный яд", { model = "plastic_container", scale = 0.5, illegal = false,
    on_take = function() G.objective_show("opp_poison") end })
  -- гаечный ключ (для люстры)
  PR.pickup(Vector3(-28.5, 1.25, -34.3), "wrench", "разводной ключ", { model = "pliers",
    on_take = function() G.objective_show("opp_chandelier") end })
  -- рвотное в кладовой кухни
  PR.pickup(Vector3(-24.2, 1.0, 9.2), "emetic", "рвотный корень (ипекакуана)", { model = "medical_box" })

  -- бокал тоста: стоит на подносе в кухне
  B.prop("brass_goblets", Vector3(-15.5, 0.9, 14.8))
  PR.action(Vector3(-15.5, 1.0, 14.8), "Отравить бокал барона (яд)", function()
    poisoned = "lethal"
    G.player.take("poison")
    UI.notify("Бокал для тоста отравлен")
    G.objective_show("opp_poison")
  end, { need = "poison", need_label = "яд", time = 2.5, illegal = true, instinct = "бокал барона",
    cond = function() return not poisoned and G.player.has("poison") end })
  PR.action(Vector3(-15.5, 1.0, 14.8), "Подмешать рвотное в бокал барона", function()
    poisoned = "emetic"
    G.player.take("emetic")
    UI.notify("Барону станет плохо во время тоста — он побежит в уборную")
  end, { need = "emetic", time = 2.0, illegal = true,
    cond = function() return not poisoned and G.player.has("emetic") end })
  PR.note(Vector3(-17, 1.0, 15.2), "Распоряжение мажордома",
    "Полночный тост — в бальном зале, у стола под главной люстрой.\nБокал барона — ТОЛЬКО с подноса у кассы, хрусталь с гербом.\nПодаёт официант Лука. Не перепутайте, как в прошлом году!\n\nКлюч от кабинета — у меня. Кто его попросит без приказа барона — уволю.\n                                  — Мажордом Фельдман",
    { instinct = "записка", on_read = function() G.objective_show("opp_poison") end })

  -- лебёдка люстры
  PR.action(Vector3(1.6, 10.2, -3), "Ослабить крепление люстры", function()
    chandelier_loose = true
    UI.notify("Крепление ослаблено. Рычаг лебёдки сбросит люстру.")
    G.objective_show("opp_chandelier")
  end, { need = "wrench", need_label = "разводной ключ", time = 3, illegal = true, instinct = "лебёдка люстры",
    cond = function() return not chandelier_loose end })
  PR.action(Vector3(1.6, 10.2, -3), "Дёрнуть рычаг: сбросить люстру", function() L.drop_chandelier() end,
    { illegal = true, cond = function() return chandelier_loose and not chandelier_dropped end })
  -- лестница на чердак
  PR.action(Vector3(0, 1, -21), "Подняться на чердак", function()
    UI.fade_target = 1
    G.after(0.6, function()
      G.player.body.position = Vector3(0, 9.5, -6.5)
      UI.fade_target = 0
    end)
  end, { instinct = "лестница на чердак" })
  PR.action(Vector3(0, 10.2, -7.2), "Спуститься по лестнице", function()
    UI.fade_target = 1
    G.after(0.6, function()
      G.player.body.position = Vector3(0, 0.1, -20.2)
      UI.fade_target = 0
    end)
  end)

  -- записка графини (сумочка в зимнем саду)
  B.prop("vintage_suitcase", Vector3(21.6, 0.45, -2.4), { scale = 0.5 })
  PR.action(Vector3(21.6, 0.7, -2.4), "Взять записку из сумочки графини", function()
    G.player.give("note", "записка графини")
    G.objective_show("opp_note")
    UI.say("Валет", "«Отто, жду тебя в зимнем саду. Наедине. — И.» Идеально.", 4)
  end, { time = 1.2, illegal = true, instinct = "сумочка графини",
    cond = function() return not G.player.has("note") and not note_planted end })
  PR.action(Vector3(0, 1, 9.5), "Передать записку дворецкому для барона", function()
    note_planted = true
    G.player.take("note")
    butler:say("Конечно. Я немедленно передам господину барону.", 3, true)
    G.after(5, function() L.baron_to_garden() end)
  end, { r = 2.4, cond = function()
    return G.player.has("note") and butler and not butler.down and butler:pos():distance_to(G.player.pos()) < 2.5
  end })

  -- выход
  PR.action(Vector3(-9, 0.8, 42), "Уехать на машине гостя", function() G.finish() end,
    { cond = function() return G.objectives_complete() end, instinct = "выход" })
  PR.action(Vector3(-30, 1, -40), "Уйти через задний двор", function() G.finish() end,
    { r = 3, cond = function() return G.objectives_complete() end })
end

-- ===================================================================== люди
local function npc(def) return NPC.new(B.parent, def) end

local function build_people()
  local W = G.world
  -- точки
  pt("hall_c", 0, 0, 14); pt("hall_door", 0, 0, 18.5); pt("gate", 0, 0, 50)
  pt("ball_c", 0, 0, -3); pt("ball_toast", 0, 0, -8.2); pt("ball_n", 0, 0, -10)
  pt("ball_w", -7, 0, -2); pt("ball_e", 7, 0, -2); pt("ball_sw", -6, 0, 3); pt("ball_se", 6, 0, 3)
  pt("dining", -18, 0, -4); pt("dining_n", -18, 0, -14); pt("kitchen", -16, 0, 12); pt("kitchen_tray", -15.5, 0, 14)
  pt("cloak", -9, 0, 13); pt("smoke", 9, 0, 13); pt("library", 17, 0, 14); pt("garden", 18, 0, -3); pt("garden_n", 18, 0, -13)
  pt("service_w", -18, 0, -19); pt("service_e", 18, 0, -19); pt("service_c", 0, 0, -19)
  pt("gallery", 0, Y2, 8); pt("corr_e", 9, Y2, 13); pt("study", 18, Y2, 12); pt("study_safe", 13.5, Y2, 4)
  pt("corr_w", -9, Y2, 13); pt("suite", -18, Y2, 10); pt("yard", 0, 0, 30); pt("yard_w", -12, 0, 30)
  pt("yard_e", 12, 0, 30); pt("back", -20, 0, -27); pt("shed", -30, 0, -28); pt("exit", 0, 0, 48)
  pt("stairs_w_top", -5.6, Y2, 9.8); pt("stairs_e_top", 5.6, Y2, 9.8)

  -- навигационные точки (сетки по комнатам)
  local N = G.nav
  N:grid(-5, 8, 5, 19, 0, 2.5)              -- вестибюль
  N:grid(-9, -11, 9, 4, 0, 2.6)             -- бальный зал
  N:grid(-4, -14, 4, -13, 0.6, 2.5)         -- сцена
  N:grid(-23, -14, -13, 0, 0, 2.6)          -- столовая
  N:grid(-23, 4, -13, 18, 0, 2.6)           -- кухня
  N:grid(-9.5, 7.5, -8.5, 19, 0, 2.2)       -- гардероб
  N:grid(8.5, 7.5, 9.5, 19, 0, 2.2)         -- курительная
  N:grid(13, -14, 23, 0, 0, 2.6)            -- зимний сад
  N:grid(13, 4, 22, 18, 0, 2.6)             -- библиотека
  N:grid(-23, -20, 23, -18, 0, 3)           -- служебный коридор
  N:grid(-22, 22, 22, 50, 0, 4)             -- двор
  N:grid(-34, -46, 34, -24, 0, 5)           -- задний двор
  N:grid(-36, -44, -36, 46, 0, 6)
  N:grid(36, -44, 36, 46, 0, 6)
  N:grid(-5, 7, 5, 9, Y2, 2.5)              -- галерея
  N:grid(-9.5, 7.5, -8.5, 19, Y2, 2.2)      -- коридор 2 эт. запад
  N:grid(8.5, 7.5, 9.5, 19, Y2, 2.2)        -- коридор 2 эт. восток
  N:grid(-23, 4, -13, 18, Y2, 2.6)          -- покои графини
  N:grid(13, 4, 23, 18, Y2, 2.6)            -- кабинет
  -- лестницы
  local a = N:add(Vector3(-5.6, 0, 18.5)); local b = N:add(Vector3(-5.6, Y2, 10.2)); N:link(a, b)
  local c = N:add(Vector3(5.6, 0, 18.5)); local d = N:add(Vector3(5.6, Y2, 10.2)); N:link(c, d)
  -- переходы через проёмы
  for _, pr in ipairs({ { -7.8, 0, 13, -6.2, 0, 13 }, { 7.8, 0, 13, 6.2, 0, 13 }, { -11.8, 0, -5, -10.2, 0, -5 }, { 11.8, 0, -5, 10.2, 0, -5 },
    { 0, 0, 5.2, 0, 0, 6.8 }, { -9, 0, 5.2, -9, 0, 6.8 }, { -10.2, 0, 16, -11.8, 0, 16 }, { -14, 0, 1.2, -14, 0, 2.8 },
    { -18, 0, -15.2, -18, 0, -16.8 }, { 18, 0, -15.2, 18, 0, -16.8 }, { -8, 0, -15.2, -8, 0, -16.8 }, { 18, 0, 1.2, 18, 0, 2.8 },
    { 0, 0, 19.2, 0, 0, 21.5 }, { -20, 0, -21.2, -20, 0, -23 }, { 10.2, 0, 13, 11.8, 0, 13 }, { -7.8, Y2, 8, -6.2, Y2, 8 },
    { 7.8, Y2, 8, 6.2, Y2, 8 }, { -11.8, Y2, 16, -10.2, Y2, 16 }, { 10.2, Y2, 15, 11.8, Y2, 15 }, { -30, 0, -29.2, -30, 0, -31 } }) do
    local p1 = N:add(Vector3(pr[1], pr[2], pr[3]))
    local p2 = N:add(Vector3(pr[4], pr[5], pr[6]))
    N:link(p1, p2)
  end

  -- ЦЕЛЬ: барон
  baron = npc { id = "baron", name = "Барон фон Вальденберг", char = "valdenberg", role = "vip", target = true, trait = "vazhny",
    pos = Vector3(0, 0, 12), yaw = math.pi, speed = 1.05,
    bio = "Торговец оружием. Первое кресло Синода.",
    routine = {
      { "wait", 25, "talk", look = "hall_door" },
      { "go", "ball_c" }, { "wait", 30, "talk" },
      { "go", "dining" }, { "wait", 20, "drink" },
      { "go", "stairs_w_top" }, { "go", "corr_e" }, { "go", "study" }, { "wait", 35, "type" },
      { "go", "corr_e" }, { "go", "stairs_e_top" }, { "go", "library" }, { "wait", 25, "idle" },
      { "go", "ball_e" }, { "wait", 20, "talk" },
      { "go", "hall_c" }, { "loop" },
    } }
  bodyguard = npc { id = "bodyguard", name = "Ганс (телохранитель)", char = "merc_b", role = "security", guard = true, trait = "bditelny",
    pos = Vector3(1.5, 0, 13), outfit_role = "security", disguise = "Телохранитель «Цербер»",
    enforcer = { security = true },
    routine = { { "follow", "baron", dist = 2.0, side = 2.6 } } }
  butler = npc { id = "butler", name = "Мажордом Фельдман", char = "guest_m4", role = "staff", trait = "bditelny",
    pos = Vector3(-2, 0, 17), yaw = math.pi, outfit_role = "staff", disguise = "Мажордом",
    routine = { { "wait", 40, "guard", look = "gate" }, { "go", "cloak" }, { "wait", 15, "idle" }, { "go", "hall_door" }, { "loop" } } }
  PR.loot(butler, "study_key", "ключ от кабинета барона")
  PR.pickpocket(butler, "study_key", "ключ от кабинета", function() UI.say("Валет", "Ключ мажордома. Он даже не почувствовал.", 3) end)
  countess = npc { id = "countess", name = "Графиня Изабелла Морау", char = "countess", role = "vip", trait = "vazhny",
    pos = Vector3(21, 0, -1.5), yaw = 0,
    routine = { { "wait", 60, "drink" }, { "go", "garden_n" }, { "wait", 20, "idle" }, { "go", "garden" }, { "loop" } } }

  -- охрана «Цербер»
  local guard_chars = { "guard_a", "guard_b", "guard_c" }
  local guard_lines = {
    { { 1, "Слышал, барон опять поднял охрану вдвое?" }, { 2, "После того, что случилось с Делакруа… Я бы тоже." }, { 1, "Говорят, Делакруа нашли в собственном бассейне." }, { 2, "Говорят. Смотри в оба." } },
  }
  local gdefs = {
    { "g_gate", Vector3(-2, 0, 49), { { "wait", 30, "guard", yaw = 0 }, { "go", "yard_w" }, { "wait", 6 }, { "go", "gate" }, { "loop" } } },
    { "g_door", Vector3(2.4, 0, 21.5), { { "stay", nil, "guard", yaw = 0 } } },
    { "g_yard", Vector3(12, 0, 30), { { "go", "yard_e" }, { "wait", 8 }, { "go", Vector3(30, 0, 12) }, { "wait", 8 }, { "go", Vector3(30, 0, -20) }, { "wait", 5 }, { "go", "back" }, { "wait", 8 }, { "go", "yard_w" }, { "loop" } } },
    { "g_service", Vector3(-12, 0, -19), { { "go", "service_w" }, { "wait", 10 }, { "go", "service_e" }, { "wait", 10 }, { "loop" } } },
    { "g_study", Vector3(9, Y2, 16), { { "stay", nil, "guard", yaw = math.pi / 2 } } },
    { "g_corr", Vector3(9, Y2, 9), { { "go", "corr_e" }, { "wait", 12, "guard" }, { "go", "gallery" }, { "wait", 10, "guard" }, { "loop" } } },
    { "g_ball", Vector3(-8, 0, -12), { { "go", "ball_w" }, { "wait", 20, "guard" }, { "go", "ball_n" }, { "wait", 15, "guard" }, { "loop" } } },
    { "g_kitchen", Vector3(-12, 0, 18.5), { { "stay", nil, "guard", yaw = math.pi } } },
  }
  for i, gd in ipairs(gdefs) do
    npc { id = gd[1], name = "Охранник «Цербер»", char = guard_chars[(i % 3) + 1], role = "guard", guard = true,
      trait = ({ "bditelny", "lenivy", "obychny", "obychny", "bditelny", "lenivy", "obychny", "nervny" })[i],
      pos = gd[2], outfit_role = "guard", disguise = "Охрана «Цербер»", routine = gd[3], enforcer = { guard = true } }
  end
  -- два охранника у ворот беседуют
  npc { id = "g_chat1", name = "Охранник Бруно", char = "guard_b", role = "guard", guard = true, trait = "boltun", pos = Vector3(4, 0, 46), yaw = 1.5,
    outfit_role = "guard", disguise = "Охрана «Цербер»", enforcer = { guard = true },
    routine = { { "chat", "g_chat2", lines = guard_lines[1], per = 4.5, pause = 6 } } }
  npc { id = "g_chat2", name = "Охранник Клаус", char = "guard_a", role = "guard", guard = true, trait = "lenivy", pos = Vector3(5.5, 0, 46), yaw = -1.5,
    outfit_role = "guard", disguise = "Охрана «Цербер»", enforcer = { guard = true },
    routine = { { "idle", "listen" } } }

  -- официанты
  local wroutes = {
    { "kitchen_tray", "ball_sw", "ball_c", "ball_se", "hall_c", "kitchen_tray" },
    { "kitchen", "dining", "ball_w", "ball_c", "kitchen" },
    { "kitchen_tray", "hall_c", "smoke", "library", "garden", "ball_e", "kitchen_tray" },
  }
  for i, r in ipairs(wroutes) do
    local rt = {}
    for _, p in ipairs(r) do rt[#rt + 1] = { "go", p, anim_walk = "tray_walk" }; rt[#rt + 1] = { "wait", 6 + i * 2, "tray" } end
    rt[#rt + 1] = { "loop" }
    npc { id = "waiter" .. i, name = ({ "Официант Лука", "Официант Пьер", "Официант Тобиас" })[i], char = "waiter_m", role = "waiter",
      pos = pts[r[1]] + Vector3(i, 0, 0), outfit_role = "waiter", disguise = "Официант", routine = rt,
      trait = ({ "boltun", "obychny", "nervny" })[i], enforcer = i == 1 and { waiter = true } or nil }
  end
  npc { id = "maid1", name = "Горничная Ханна", char = "waiter_f", role = "staff", pos = Vector3(-20, 0, -10), outfit_role = "staff", disguise = "Прислуга",
    routine = { { "go", "dining" }, { "wait", 12, "work" }, { "go", "dining_n" }, { "wait", 10, "work" }, { "go", "suite" }, { "wait", 20, "work" }, { "loop" } } }
  npc { id = "chef", name = "Шеф-повар Марсель", char = "chef", role = "staff", pos = Vector3(-18, 0, 9.5), yaw = 0, outfit_role = "staff", disguise = "Повар",
    enforcer = { staff = true }, trait = "bditelny",
    routine = { { "wait", 15, "work" }, { "go", Vector3(-21, 0, 12) }, { "wait", 10, "work" }, { "go", Vector3(-18, 0, 9.5) }, { "loop" } } }
  npc { id = "gardener", name = "Садовник Йозеф", char = "janitor", role = "staff", trait = "p_yany", pos = Vector3(-30, 0, -28),
    outfit_role = "staff", disguise = "Садовник",
    routine = { { "wait", 25, "smoke" }, { "go", "back" }, { "wait", 20, "work" }, { "go", "shed" }, { "loop" } } }

  -- музыканты
  for i, x in ipairs({ -1.5, 0.5, 2.5, 4 }) do
    npc { id = "mus" .. i, name = "Музыкант", char = "musician", role = "musician", pos = Vector3(x, 0.6, -14), yaw = 0,
      outfit_role = "musician", disguise = "Музыкант оркестра",
      routine = { { "idle", i == 1 and "play_piano" or "violin" } } }
  end

  -- гости
  local gchars = { "guest_m1", "guest_f1", "guest_m2", "guest_f2", "guest_m3", "guest_f3", "guest_f4", "guest_m1", "guest_f2", "guest_m2", "guest_f1", "guest_m3" }
  local talks = {
    { { 1, "Отто сегодня в ударе. Говорят, у него новые… партнёры." }, { 2, "Партнёры? Мне сказали — покупатели. Из Кигали." }, { 1, "Тише, ради бога. Здесь стены слышат." } },
    { { 1, "Вы видели люстру? Венецианское стекло, восемнадцатый век." }, { 2, "Барон хвастался, что она держится на одном болте — для «драматизма»." }, { 1, "Очень по-австрийски." } },
    { { 1, "Графиня Морау опять приехала одна." }, { 2, "Она всегда одна. И всегда уезжает последней." }, { 1, "Говорят, это она дергает за ниточки, а не барон." } },
    { { 1, "Мой муж сказал, что тост будет ровно в полночь. Под люстрой. Как всегда." }, { 2, "Двадцать лет одно и то же. Шампанское шестьдесят первого года." } },
    { { 1, "Кабинет барона? Наверху, в восточном крыле. Туда даже горничных не пускают." }, { 2, "Только мажордом с ключом. Фельдман его на шее носит." } },
  }
  local spots = { { -4, -6 }, { -3, -6 }, { 4, -1 }, { 5, -1 }, { -16, -9 }, { -15, -9 }, { 3, 14 }, { 4, 14.5 },
    { 15, 9 }, { 16, 9 }, { -5, 2 }, { -4, 2 } }
  for i = 1, #spots, 2 do
    local k = (i + 1) // 2
    local a = npc { id = "guest" .. i, name = "Гость", char = gchars[i], role = "guest", pos = Vector3(spots[i][1], 0, spots[i][2]),
      outfit_role = (i % 4 == 1) and "guest" or nil, disguise = "Гость бала", trait = ({ "boltun", "lyubopyt", "p_yany", "obychny", "vazhny", "nervny" })[k],
      routine = { { "chat", "guest" .. (i + 1), lines = talks[(k - 1) % #talks + 1], per = 4.5, pause = 5 } } }
    local b = npc { id = "guest" .. (i + 1), name = "Гостья", char = gchars[i + 1], role = "guest", pos = Vector3(spots[i + 1][1], 0, spots[i + 1][2]),
      disguise = "Гость бала", routine = { { "idle", "listen" } } }
  end
  -- танцующие пары (вальс)
  for i = 0, 3 do
    local x, z = -3 + i * 2.2, 0.5 + (i % 2) * 1.5
    local a = npc { id = "dancer" .. i .. "a", name = "Гость", char = ({ "guest_m1", "guest_m3", "guest_m2", "musician" })[i + 1], role = "guest",
      pos = Vector3(x, 0, z), yaw = 0, routine = { { "idle", "waltz" } } }
    local b = npc { id = "dancer" .. i .. "b", name = "Гостья", char = ({ "guest_f3", "guest_f1", "guest_f4", "guest_f2" })[i + 1], role = "guest",
      pos = Vector3(x, 0, z - 0.6), yaw = math.pi, routine = { { "idle", "waltz" } } }
    a.model.dance_off = i
    b.model.dance_off = i
  end
  -- одиночные гости у фуршета и в библиотеке
  npc { id = "lone1", name = "Гость", char = "guest_m2", role = "guest", pos = Vector3(-19.5, 0, -9.6), yaw = 0, routine = { { "idle", "drink" } } }
  npc { id = "lone2", name = "Гостья", char = "guest_f3", role = "guest", pos = Vector3(17, 0, 9.8), yaw = math.pi, routine = { { "idle", "sit" } } }
  npc { id = "lone3", name = "Гость", char = "guest_m4", role = "guest", pos = Vector3(9.4, 0, 10), yaw = -math.pi / 2, routine = { { "idle", "sit" } } }
  npc { id = "smoker", name = "Гость", char = "guest_m3", role = "guest", pos = Vector3(-2, 0, 27), yaw = math.pi, routine = { { "idle", "smoke" } } }

  -- зоны доступа
  local public = { "guest", "waiter", "staff", "guard", "security", "musician" }
  local service = { "waiter", "staff", "guard", "security" }
  B.zone("Особняк", { -40, -55, 40, 55, -5, 30 }, public, { public = true })
  B.zone("Кухня", { -25, 2, -11, 20, -1, 4 }, service)
  B.zone("Служебный коридор", { -25, -22, 25, -16, -1, 4 }, service)
  B.zone("Задний двор", { -40, -55, 40, -22, -1, 4 }, { "staff", "guard", "security" })
  B.zone("Гостевые покои", { -25, 2, -7, 20, Y2 - 0.5, Y2 + 4 }, { "staff", "guard", "security" })
  B.zone("Восточное крыло 2 эт.", { 7, 2, 28, 20, Y2 - 0.5, Y2 + 4 }, { "security" })
  B.zone("Чердак", { -4, -9, 4, 3, 9, 14 }, { "staff", "guard", "security" })
  B.zone("Сцена", { -6, -16, 6, -12, 0.3, 3 }, { "musician", "staff", "security" })
end

-- ===================================================================== сценарии
function L.drop_chandelier()
  if chandelier_dropped then return end
  chandelier_dropped = true
  UI.notify("Люстра сорвалась!")
  local start = chandelier_node.position
  local t = 0
  local victims = {}
  for _, n in ipairs(G.npcs) do
    if not n.down and U.dist2d(n:pos(), Vector3(0, 0, -3)) < 2.4 and n:pos().y < 1 then victims[#victims + 1] = n end
  end
  local fall = {}
  fall.step = function(dt)
    t = t + dt
    local y = math.max(0.2, 9 - 0.5 * 9.8 * t * t)
    chandelier_node.position = Vector3(start.x, y, start.z)
    if y <= 0.2 then
      G.noise(Vector3(0, 0, -3), 40, "scream")
      for _, n in ipairs(victims) do n:die("accident") end
      return true
    end
  end
  L.anim = fall
end

function L.baron_to_garden()
  if baron.down then return end
  baron:say("Изабелла хочет поговорить наедине? Хм. Ганс, останься здесь.", 4, true)
  baron:set_routine({ { "go", "garden_n" }, { "wait", 70, "idle" }, { "go", "ball_c" }, { "loop", 1 } })
  baron.ri = 1
  bodyguard:set_routine({ { "go", "ball_e" }, { "stay", nil, "guard" } })
  G.objective_show("opp_note")
end

local function toast_update(dt)
  if baron.down then return end
  toast_t = toast_t - dt
  if toast_state == "wait" and toast_t <= 0 then
    toast_state = "going"
    UI.notify("Мажордом: «Дамы и господа, полночный тост!»")
    baron:set_routine({ { "go", "ball_toast" }, { "wait", 40, "talk", look = "ball_c" }, { "call", function() toast_state = "done" end }, { "go", "hall_c" }, { "loop", 1 } })
    for _, n in ipairs(G.npcs) do
      if n.role == "guest" and not n.down and n.state == "routine" and math.random() < 0.6 and n:pos():distance_to(pts.ball_c) < 25 then
        n:set_routine({ { "go", Vector3(math.random() * 8 - 4, 0, -3 + math.random() * 6) }, { "idle", "listen" } })
        n.toast_listener = true
      end
    end
  elseif toast_state == "going" and baron:pos():distance_to(pts.ball_toast) < 1.2 then
    toast_state = "speech"
    L.speech_t = 0
  elseif toast_state == "speech" then
    L.speech_t = L.speech_t + dt
    local lines = {
      { 1, "Друзья! Двадцать первый Зимний бал дома Вальденбергов!" },
      { 6, "Двести тридцать лет мы храним три слова: честь, терпение, тишина." },
      { 12, "За тех, кто не задаёт лишних вопросов. Prosit!" },
    }
    for _, ln in ipairs(lines) do
      if L.speech_t >= ln[1] and L.speech_t - dt < ln[1] then baron:say(ln[2], 5, true) end
    end
    if L.speech_t >= 15 and L.speech_t - dt < 15 then
      -- барон пьёт
      if poisoned == "lethal" then
        baron:say("Кха… кх…", 2, true)
        G.after(2.5, function() baron:die("poison"); G.noise(baron:pos(), 30, "scream") end)
      elseif poisoned == "emetic" then
        baron:say("Простите… мне… нехорошо…", 3, true)
        baron:set_routine({ { "go", "service_e", run = true }, { "go", Vector3(22, 0, -20) }, { "wait", 60, "cower" }, { "go", "ball_c" }, { "loop", 1 } })
        bodyguard:set_routine({ { "go", "ball_e" }, { "stay", nil, "guard" } })
      end
      if chandelier_loose then
        UI.notify("Барон стоит прямо под люстрой…")
      end
    end
    if toast_state == "speech" and L.speech_t > 40 then
      toast_state = "done"
    end
  elseif toast_state == "done" then
    toast_state = "wait"
    toast_t = 360
    for _, n in ipairs(G.npcs) do
      if n.toast_listener and not n.down then
        n:set_routine(n.def.routine)
        n.toast_listener = nil
      end
    end
  end
end

-- ===================================================================== точки входа
function L.build(ctx)
  local env, sun = ctx.env, ctx.sun
  toast_t, toast_state = 150, "wait"
  poisoned, chandelier_loose, chandelier_dropped, note_planted, safe_open = false, false, false, false, false
  L.anim, L.exit_shown = nil, nil
  for _, o in ipairs(L.objectives) do o.done = nil; o.hidden = o.start_hidden end
  -- ночь, снег, луна: тёмное небо, холодный лунный свет, тёплые окна
  env.background_mode = 2
  env.sky_type = 0
  env.sky_top_color = Color(0.004, 0.006, 0.016)
  env.sky_horizon_color = Color(0.03, 0.035, 0.06)
  env.ground_bottom_color = Color(0.01, 0.01, 0.015)
  env.ground_horizon_color = Color(0.03, 0.035, 0.05)
  env.auto_exposure = false
  env.ambient_light_source = 2
  env.ambient_light_color = Color(0.32, 0.38, 0.55)
  env.ambient_light_energy = 0.22
  env.reflected_light_energy = 0.6
  env.fog_enabled = true
  env.fog_light_color = Color(0.05, 0.065, 0.11)
  env.fog_density = 0.0045
  env.fog_sun_scatter = 0.15
  env.tonemap_mode = 4
  env.tonemap_exposure = 1.65
  env.glow_enabled = true
  env.glow_intensity = 0.9
  env.glow_hdr_threshold = 0.9
  env.ssr_enabled = true
  env.ssao_enabled = true
  env.ssao_intensity = 1.6
  env.adjustment_enabled = true
  env.adjustment_contrast = 1.05
  env.adjustment_brightness = 1.03
  env.adjustment_saturation = 1.0
  env.vignette = 0.45
  sun.light_color = Color(0.5, 0.6, 1.0)
  sun.light_energy = 0.5
  sun.shadow_enabled = true
  sun.shadow_soft = true
  sun.rotation = Vector3(-0.75, 2.6, 0)
  B.light_mul, B.range_mul, B.attenuation = 2.6, 1.15, 0.55
  B.night_sky(Vector3(-0.45, 0.55, -0.7), 280)
  build_exterior()
  build_mansion()
  build_interactives()
  build_people()
  ctx.P.spawn(ctx.world, Vector3(0, 0.1, 49), 0, "agent_tux")
  ctx.P.yaw = 0
end

function L.intro()
  UI.say("Вера", "Ты внутри периметра. Сегодня ты — Лео Сорель, иллюзионист, приглашённый развлекать гостей. Улыбайся, Валет.", 6)
  G.after(7, function() UI.say("Вера", "Барон в вестибюле встречает гостей. Его телохранитель Ганс не отходит ни на шаг.", 6) end)
end

function L.update(dt)
  toast_update(dt)
  if L.anim then
    if L.anim.step(dt) then L.anim = nil end
  end
  if not L.exit_shown and baron.down and safe_open then
    L.exit_shown = true
    G.objective_show("exit")
    UI.say("Вера", "Отличная работа. Уходи тем же путём, каким пришёл.", 5)
  end
end

function L.on_event(name, a, b)
  if (name == "kill") and a == baron then
    G.objective_done("baron")
    local how = b
    if how == "accident" then UI.notify("Несчастный случай: люстра")
    elseif how == "poison" then UI.notify("Барон отравлен") end
    UI.say("Вера", "Цель устранена. Подтверждаю.", 4)
  end
  if name == "knockout" and a == baron then
    UI.notify("Барон без сознания — его нужно устранить окончательно")
  end
end

return L
