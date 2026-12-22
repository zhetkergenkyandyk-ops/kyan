-- Каталог машин и трасс (создан build_game.py)
local C = {}
C.cars = {
  {id = "komar", name = "Комар 965", cls = "D", price = 0, hp = 95, mass = 780, drive = "RWD", grip = 1.5, down = 0.4, vmax = 168, paint = false, desc = "Ржавая легенда двора: мотор сзади, характер — спереди. Начни с него.", color = {1, 1, 1}},
  {id = "trophy", name = "Трофи 4x4", cls = "D", price = 18000, hp = 285, mass = 2000, drive = "AWD", grip = 1.65, down = 0.2, vmax = 178, paint = true, desc = "Рамный внедорожник без дверей: полный привод, огромные шины и непробиваемая подвеска.", color = {0.1, 0.105, 0.11}},
  {id = "ostwind30", name = "Ostwind 30", cls = "C", price = 35000, hp = 238, mass = 1200, drive = "RWD", grip = 1.75, down = 0.5, vmax = 241, paint = true, desc = "Омологационный седан конца 80-х: короткий руль, высокие обороты и вечный занос.", color = {0.04, 0.13, 0.4}},
  {id = "rotor7", name = "Rotor 7", cls = "B", price = 80000, hp = 280, mass = 1280, drive = "RWD", grip = 1.9, down = 0.8, vmax = 258, paint = true, desc = "Лёгкое японское купе с роторным мотором и двумя турбинами, рождено для дрифта.", color = {0.75, 0.52, 0.03}},
  {id = "ostwind36", name = "Ostwind 36", cls = "B", price = 95000, hp = 321, mass = 1460, drive = "RWD", grip = 1.95, down = 0.7, vmax = 262, paint = true, desc = "Купе 90-х с рядной шестёркой: широкие арки, кованые диски, стабильный и быстрый.", color = {0.6, 0.61, 0.62}},
  {id = "classic", name = "Corsa 13", cls = "B", price = 120000, hp = 500, mass = 1000, drive = "RWD", grip = 1.9, down = 0.7, vmax = 285, paint = true, desc = "Прототип для Ле-Мана из 60-х: алюминиевый кузов-капля и двенадцать цилиндров за спиной.", color = {0.04, 0.16, 0.07}},
  {id = "kaze", name = "Kaze GT300", cls = "A", price = 175000, hp = 530, mass = 1240, drive = "RWD", grip = 2.2, down = 2.1, vmax = 292, paint = true, desc = "Кузовной гоночный GT с огромным антикрылом и турбо-шестёркой.", color = {0.78, 0.78, 0.76}},
  {id = "strada", name = "Strada GT", cls = "A", price = 260000, hp = 620, mass = 1420, drive = "RWD", grip = 2.25, down = 1.9, vmax = 318, paint = true, desc = "Суперкар V8 с открытым верхом.", color = {0.42, 0.03, 0.03}},
  {id = "vento", name = "Vento GT3", cls = "A", price = 310000, hp = 585, mass = 1250, drive = "RWD", grip = 2.4, down = 2.4, vmax = 300, paint = true, desc = "Заводской болид класса GT3: каркас, антикрыло, диффузор и атмосферная десятка.", color = {0.62, 0.2, 0.03}},
  {id = "fulmine", name = "Fulmine Ibrida", cls = "S", price = 380000, hp = 960, mass = 1300, drive = "RWD", grip = 2.35, down = 1.6, vmax = 345, paint = true, desc = "Гибридный гиперкар с открытым верхом: двенадцать цилиндров плюс электромотор.", color = {0.42, 0.03, 0.03}},
  {id = "formula", name = "Formula 89", cls = "S", price = 420000, hp = 700, mass = 640, drive = "RWD", grip = 2.7, down = 3.2, vmax = 330, paint = true, desc = "Болид с открытыми колёсами: прижимная сила и бешеная тяга. Вершина гаража.", color = {0.5, 0.04, 0.03}},
}
C.tracks = {
  {id = "gp", name = "Гран-при «Велокс»", length = 4761, desc = "Кольцевая трасса с трибунами и поребриками.", tod = "День", diff = 2, night = false, map_lo = {-670.342, -452.9579}, map_scale = 0.3521, map_off = {20.0, 96.7395}, map_size = 512},
  {id = "coast", name = "Лазурное побережье", length = 4548, desc = "Дорога вдоль моря, пляжи и скалы.", tod = "Утро", diff = 1, night = false, map_lo = {-610.0549, -842.8372}, map_scale = 0.3207, map_off = {46.2438, 20.0}, map_size = 512},
  {id = "canyon", name = "Красный каньон", length = 5386, desc = "Скоростная дорога через красные столовые горы.", tod = "Закат", diff = 1, night = false, map_lo = {-839.3563, -735.7046}, map_scale = 0.2949, map_off = {20.0, 21.003}, map_size = 512},
  {id = "alpine", name = "Альпийский перевал", length = 5306, desc = "Серпантин среди елей и снежных вершин.", tod = "День", diff = 2, night = false, map_lo = {-750.842, -722.9384}, map_scale = 0.2988, map_off = {36.664, 20.0}, map_size = 512},
  {id = "autumn", name = "Осенний лес", length = 4609, desc = "Узкая дорога сквозь золотой лес, туман.", tod = "День", diff = 3, night = false, map_lo = {-722.1464, -742.8774}, map_scale = 0.3145, map_off = {30.5963, 20.0}, map_size = 512},
  {id = "neon", name = "Неоновый город", length = 5559, desc = "Ночные улицы мегаполиса, мокрый асфальт, неон.", tod = "Ночь", diff = 3, night = true, map_lo = {-750.2697, -700.2699}, map_scale = 0.3146, map_off = {20.0, 35.7276}, map_size = 512},
  {id = "frozen", name = "Ледяная долина", length = 4334, desc = "Скользкая трасса вокруг замёрзшего озера.", tod = "День", diff = 3, night = false, map_lo = {-639.267, -641.2371}, map_scale = 0.3415, map_off = {20.0, 27.5988}, map_size = 512},
  {id = "port", name = "Порт на закате", length = 5358, desc = "Контейнерный терминал на закате.", tod = "Закат", diff = 2, night = true, map_lo = {-750.2693, -450.2699}, map_scale = 0.3146, map_off = {20.0, 114.366}, map_size = 512},
  {id = "pines", name = "Сосновый бор", length = 4770, desc = "Горная дорога через густой сосновый лес, утренняя дымка.", tod = "Утро", diff = 2, night = false, map_lo = {-829.8632, -680.3299}, map_scale = 0.3049, map_off = {20.0, 55.7232}, map_size = 512},
  {id = "dunes", name = "Песчаные дюны", length = 6261, desc = "Широкое шоссе среди песков: длинные дуги на огромной скорости.", tod = "Полдень", diff = 1, night = false, map_lo = {-1376.0487, -555.0928}, map_scale = 0.1797, map_off = {20.0, 148.652}, map_size = 512},
  {id = "lakes", name = "Озёрный край", length = 4140, desc = "Холмы вокруг озера, вечернее солнце над водой.", tod = "Вечер", diff = 2, night = false, map_lo = {-702.3023, -656.3553}, map_scale = 0.3444, map_off = {20.0, 46.724}, map_size = 512},
}
-- заводские автомобильные краски (альбедо sRGB): насыщенные, но не «игрушечные» — под лаком их делают глубокими отражения
C.paints = {{0.42, 0.03, 0.03}, {0.62, 0.2, 0.03}, {0.7, 0.52, 0.05}, {0.04, 0.16, 0.07}, {0.03, 0.08, 0.3}, {0.12, 0.28, 0.45},
            {0.2, 0.035, 0.06}, {0.012, 0.012, 0.014}, {0.1, 0.105, 0.11}, {0.5, 0.51, 0.52}, {0.78, 0.78, 0.76}, {0.3, 0.2, 0.1}}
-- соперники: как на дороге — больше чёрных, серых, белых и серебристых
C.bot_paints = {8, 8, 9, 9, 10, 10, 11, 11, 1, 1, 5, 5, 6, 4, 7, 2, 3, 12}
C.car_by_id = {}; for i, c in ipairs(C.cars) do C.car_by_id[c.id] = c; c.index = i end
C.track_by_id = {}; for i, t in ipairs(C.tracks) do C.track_by_id[t.id] = t; t.index = i end
return C