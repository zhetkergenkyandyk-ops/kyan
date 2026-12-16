-- Главное меню «Ловкость рук».
local UI = require("scripts/lib/ui")
local Persist = require("scripts/lib/persist")
local SFX = require("scripts/lib/sfx")

local tree
local t = 0
local cam, hero, holo
local menu_panel
local GOLD = Color(1.0, 0.78, 0.36)
local DIM = Color(0.66, 0.7, 0.78)

local CONTROLS = "WASD — движение   ·   Мышь — камера\nShift — бег (выносливость)   ·   Ctrl / C — тихий шаг   ·   Пробел — прыжок\n" ..
  "E (удерживать) — действие: карманная кража, переодевание, замки, подмена\n" ..
  "ПКМ — прицел   ·   Q или ЛКМ в прицеле — карта-приманка (шум отвлекает охрану)\n" ..
  "G — снотворная карта   ·   F — дымовая вспышка   ·   ЛКМ — толкнуть\n" ..
  "Tab (удерживать) — чутьё иллюзиониста   ·   J — журнал   ·   Esc — пауза\n\n" ..
  "Геймпад: левый стик — ходьба, правый — камера, A — прыжок, X — действие, LT/RT — прицел/бросок,\nRB — карта, LB — снотворная, Y — дым, B — тихий шаг, нажатие правого стика — чутьё."

local ABOUT = "Ян «Туз» Корвин, 24 года — уличный фокусник, которого корпорация «Гелиос Динамикс» когда-то разорила и выбросила на улицу. " ..
  "Он не боец: любой охранник скрутит его в два счёта. Зато Ян быстрее всех, видит людей насквозь и знает главный закон фокуса — " ..
  "внимание зрителя можно направить куда угодно.\n\n" ..
  "Сегодня «Гелиос» показывает миру «ОКО» — чип, который превращает камеры города в глаза корпорации. " ..
  "Ян собирается подменить его прямо на празднике, среди двух сотен гостей и охраны.\n\n" ..
  "Стелс-песочница: десятки способов пройти миссию — карманные кражи, чужая форма, отвлечения, отмычки, шоу на сцене. " ..
  "Пройдите тихо, чтобы получить рейтинг «ИЛЛЮЗИОНИСТ».\n\nДвижок: Quanta Engine (Vulkan, трассировка лучей). Все текстуры и уровень сгенерированы процедурно."

local function main_menu()
  if menu_panel then menu_panel:queue_free() end
  menu_panel = UI.mk(get_node("."), "Control", "МенюUI", {anchor = 9})
  local root = menu_panel
  UI.mk(root, "ColorRect", "Затемнение", {anchor = 3, position = Vector2(0, 0), size = Vector2(640, 900), color = Color(0.0, 0.0, 0.02, 0.5)})
  UI.label(root, "Название", "ЛОВКОСТЬ РУК", 90, -230, 700, 90, 78, 3, GOLD, 0)
  UI.label(root, "Подзаголовок", "Миссия 1 · Маскарад над городом", 94, -150, 700, 40, 26, 3, DIM, 0)
  UI.mk(root, "ColorRect", "Линия", {anchor = 3, position = Vector2(94, -105), size = Vector2(420, 2), color = Color(1, 0.78, 0.36, 0.5)})
  local items = {
    {"Начать миссию", function() tree:change_scene_to_file("res://scenes/mission1.tscn") end},
    {"Управление", function() UI.overlay("УПРАВЛЕНИЕ", CONTROLS, {{"Назад", UI.close_overlay}}, {w = 1200, h = 560, body_size = 20}) end},
    {"Об игре", function() UI.overlay("ОБ ИГРЕ", ABOUT, {{"Назад", UI.close_overlay}}, {w = 1100, h = 700, body_size = 20}) end},
    {"Выход", function() tree:quit() end},
  }
  for i, it in ipairs(items) do
    local b = UI.mk(root, "Button", "Кнопка" .. i, {text = it[1], position = Vector2(94, -60 + (i - 1) * 68), size = Vector2(380, 54), anchor = 3,
      font_size = 24, color_normal = Color(0.06, 0.07, 0.1, 0.85), color_hover = Color(0.32, 0.24, 0.1, 0.95), color_pressed = Color(0.5, 0.36, 0.12, 1),
      border_color = Color(1, 0.78, 0.36, 0.6), border_width = 1.5, corner_radius = 6, font_color = Color(1, 0.93, 0.82)})
    b:connect("pressed", it[2])
  end
  local best = Persist.get("mission1")
  if best then
    UI.label(root, "Рекорд", "Лучший результат: " .. best.score .. " очков · " .. best.rank, 94, 230, 700, 30, 20, 3, GOLD, 0)
  end
  UI.label(root, "Версия", "Quanta Engine · Vulkan RT", -24, -18, 400, 24, 14, 8, DIM, 2)
end

function _ready()
  tree = get_tree()
  t = 0
  cam = get_node("Камера") hero = get_node("Ян") holo = get_node("Голограмма")
  Input.set_mouse_mode(Input.MOUSE_MODE_VISIBLE)
  UI.set_root(get_node("."))
  SFX.init(get_node("."), {menu = true})
  main_menu()
end

function _process(dt)
  t = t + dt
  local a = 0.35 + math.sin(t * 0.08) * 0.3
  local r = 5.2 + math.sin(t * 0.13) * 0.5
  cam.position = Vector3(math.sin(a) * r + 1.2, 1.5 + math.sin(t * 0.21) * 0.2, math.cos(a) * r)
  cam:look_at(Vector3(-0.9, 1.7, 0))
  hero.animation = (math.floor(t / 6) % 3 == 1) and 5 or 1
  holo.position = Vector3(-1.2, 3.6 + math.sin(t * 1.3) * 0.15, -3.4)
end
