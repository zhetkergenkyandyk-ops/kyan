-- Каталог машин и трасс (создан build_game.py)
local C = {}
C.cars = {
  {id = "kiwi", name = "Kiwi R1", cls = "D", price = 0, hp = 135, mass = 930, drive = "FWD", grip = 1.55, down = 0.6, vmax = 192, paint = false, desc = "Лёгкий хэтчбек для старта. Прощает ошибки.", color = {1, 1, 1}},
  {id = "chispa", name = "Chispa GT2", cls = "D", price = 18000, hp = 185, mass = 980, drive = "FWD", grip = 1.65, down = 0.7, vmax = 210, paint = false, desc = "Резвое переднеприводное купе.", color = {1, 1, 1}},
  {id = "brasa", name = "Brasa 24", cls = "C", price = 42000, hp = 255, mass = 1050, drive = "RWD", grip = 1.7, down = 0.8, vmax = 232, paint = false, desc = "Заднеприводное купе: любит заносы.", color = {1, 1, 1}},
  {id = "trovao", name = "Trovão AWD", cls = "C", price = 68000, hp = 320, mass = 1300, drive = "AWD", grip = 1.8, down = 0.9, vmax = 245, paint = false, desc = "Полноприводный седан: цепкий на любой трассе.", color = {1, 1, 1}},
  {id = "basalto", name = "Basalto S5", cls = "B", price = 98000, hp = 390, mass = 1130, drive = "AWD", grip = 1.9, down = 1.1, vmax = 262, paint = false, desc = "Раллийный монстр с турбо.", color = {1, 1, 1}},
  {id = "redemoinho", name = "Redemoinho X", cls = "B", price = 145000, hp = 470, mass = 1080, drive = "AWD", grip = 2.0, down = 1.3, vmax = 275, paint = false, desc = "Группа «Б» без ограничений.", color = {1, 1, 1}},
  {id = "vortex", name = "Vortex Concept", cls = "A", price = 240000, hp = 580, mass = 1350, drive = "RWD", grip = 2.15, down = 1.8, vmax = 305, paint = true, desc = "Концепт-кар: футуристичный и злой.", color = {0.67, 0.0, 0.0}},
  {id = "strada", name = "Strada GT", cls = "S", price = 380000, hp = 640, mass = 1430, drive = "RWD", grip = 2.3, down = 2.2, vmax = 325, paint = true, desc = "Суперкар V8 с открытым верхом. Вершина гаража.", color = {0.75, 0.02, 0.02}},
}
C.tracks = {
  {id = "gp", name = "Гран-при «Квант»", length = 4761, desc = "Кольцевая трасса с трибунами и поребриками.", tod = "День", diff = 2, night = false, map_lo = {-670.342, -452.9579}, map_scale = 0.3521, map_off = {20.0, 96.7395}, map_size = 512},
  {id = "coast", name = "Лазурное побережье", length = 4548, desc = "Дорога вдоль моря, пляжи и скалы.", tod = "Утро", diff = 1, night = false, map_lo = {-610.0549, -842.8372}, map_scale = 0.3207, map_off = {46.2438, 20.0}, map_size = 512},
  {id = "canyon", name = "Красный каньон", length = 5386, desc = "Скоростная дорога через красные столовые горы.", tod = "Закат", diff = 1, night = false, map_lo = {-839.3563, -735.7046}, map_scale = 0.2949, map_off = {20.0, 21.003}, map_size = 512},
  {id = "alpine", name = "Альпийский перевал", length = 5306, desc = "Серпантин среди елей и снежных вершин.", tod = "День", diff = 2, night = false, map_lo = {-750.842, -722.9384}, map_scale = 0.2988, map_off = {36.664, 20.0}, map_size = 512},
  {id = "autumn", name = "Осенний лес", length = 4609, desc = "Узкая дорога сквозь золотой лес, туман.", tod = "День", diff = 3, night = false, map_lo = {-722.1464, -742.8774}, map_scale = 0.3145, map_off = {30.5963, 20.0}, map_size = 512},
  {id = "neon", name = "Неоновый город", length = 5559, desc = "Ночные улицы мегаполиса, мокрый асфальт, неон.", tod = "Ночь", diff = 3, night = true, map_lo = {-750.2697, -700.2699}, map_scale = 0.3146, map_off = {20.0, 35.7276}, map_size = 512},
  {id = "frozen", name = "Ледяная долина", length = 4334, desc = "Скользкая трасса вокруг замёрзшего озера.", tod = "День", diff = 3, night = false, map_lo = {-639.267, -641.2371}, map_scale = 0.3415, map_off = {20.0, 27.5988}, map_size = 512},
  {id = "port", name = "Порт на закате", length = 5358, desc = "Контейнерный терминал на закате.", tod = "Закат", diff = 2, night = true, map_lo = {-750.2693, -450.2699}, map_scale = 0.3146, map_off = {20.0, 114.366}, map_size = 512},
}
C.car_by_id = {}; for i, c in ipairs(C.cars) do C.car_by_id[c.id] = c; c.index = i end
C.track_by_id = {}; for i, t in ipairs(C.tracks) do C.track_by_id[t.id] = t; t.index = i end
return C