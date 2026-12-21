-- Каталог машин и трасс (создан build_game.py)
local C = {}
C.cars = {
  {id = "komar", name = "Комар 965", cls = "D", price = 0, hp = 95, mass = 780, drive = "RWD", grip = 1.5, down = 0.4, vmax = 168, paint = false, desc = "Ржавая легенда двора: мотор сзади, характер — спереди. Начни с него.", color = {1, 1, 1}},
  {id = "aero", name = "Aero 037", cls = "C", price = 35000, hp = 300, mass = 1120, drive = "RWD", grip = 1.8, down = 0.9, vmax = 248, paint = true, desc = "Низкий клиновидный концепт из 80-х. Острый руль и злой заднеприводный характер.", color = {0.05, 0.16, 0.55}},
  {id = "vortex", name = "Vortex Concept", cls = "B", price = 95000, hp = 430, mass = 1320, drive = "AWD", grip = 1.95, down = 1.3, vmax = 272, paint = true, desc = "Футуристичный полноприводный концепт: цепкий и быстрый.", color = {0.67, 0.0, 0.0}},
  {id = "kaze", name = "Kaze GT300", cls = "A", price = 175000, hp = 530, mass = 1240, drive = "RWD", grip = 2.2, down = 2.1, vmax = 292, paint = true, desc = "Кузовной гоночный GT с огромным антикрылом и турбо-шестёркой.", color = {0.92, 0.92, 0.92}},
  {id = "strada", name = "Strada GT", cls = "A", price = 260000, hp = 620, mass = 1420, drive = "RWD", grip = 2.25, down = 1.9, vmax = 318, paint = true, desc = "Суперкар V8 с открытым верхом.", color = {0.75, 0.02, 0.02}},
  {id = "formula", name = "Formula 89", cls = "S", price = 420000, hp = 700, mass = 640, drive = "RWD", grip = 2.7, down = 3.2, vmax = 330, paint = true, desc = "Болид с открытыми колёсами: прижимная сила и бешеная тяга. Вершина гаража.", color = {0.85, 0.05, 0.03}},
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