-- 25 птиц. Настоящие данные: size — размах крыльев (см), kg — вес, kmh — скорость (у сапсана — в пике), life — срок жизни.
-- Игровые: hp, armor, dmg, atk (секунд между ударами), range (м), speed (м/с), turn (вёрткость), stam (выносливость).
-- q и e — две суперспособности: name, desc, icon, cd (перезарядка, с), cost (выносливость).
local B = {}
local L = {}
local function bird(t) B[t.id] = t; L[#L + 1] = t end

bird{id="peregrine", name="Сапсан", latin="Falco peregrinus", role="Охотник", hard=2, color=Color(.45,.62,.80),
  size=105, kg=0.9, kmh=389, life=15, hp=600, armor=3, dmg=62, atk=.95, range=7, speed=21, turn=1.15, stam=175, call="falcon",
  fact="Самое быстрое животное планеты: в пике разгоняется до 389 км/ч.",
  q={name="Ставка", icon="crow-dive", cd=13, cost=30, desc="Пикирует на жертву на огромной скорости. Чем больше высота и расстояние — тем сильнее удар. Оглушает."},
  e={name="Соколиный глаз", icon="hunter-eyes", cd=18, cost=25, desc="Видит врагов сквозь скалы и лес. Три следующих удара — критические и достают дальше."}}

bird{id="hummingbird", name="Колибри", latin="Archilochus colubris", role="Ассасин", hard=3, color=Color(.20,.85,.45),
  size=10, kg=0.0035, kmh=98, life=5, hp=440, armor=1, dmg=40, atk=.50, range=8, speed=23, turn=1.7, stam=185, call="hummer",
  fact="До 80 взмахов крыльев в секунду. Единственная птица, умеющая летать назад.",
  q={name="Сверхскорость", icon="hummingbird", cd=12, cost=30, desc="4 секунды летит в 2,6 раза быстрее, не тратя сил, и бьёт чаще."},
  e={name="Неуловимость", icon="whirlpool-shuriken", cd=17, cost=30, desc="3 секунды уворачивается от всего: удары, снаряды, способности, скалы и деревья проходят мимо."}}

bird{id="golden_eagle", name="Беркут", latin="Aquila chrysaetos", role="Боец", hard=1, color=Color(.80,.58,.25),
  size=210, kg=4.5, kmh=320, life=30, hp=820, armor=5, dmg=66, atk=1.15, range=8, speed=19, turn=.9, stam=165, call="eagle",
  fact="Сила сжатия когтей — около 40 кг на см². Живёт на гербе Казахстана.",
  q={name="Хватка когтей", icon="bird-claw", cd=14, cost=35, desc="Хватает врага, уносит с собой 1,6 секунды и швыряет о землю."},
  e={name="Владыка гор", icon="eagle-emblem", cd=22, cost=30, desc="8 секунд: броня и урон растут у вас и у всех союзников рядом."}}

bird{id="bald_eagle", name="Белоголовый орлан", latin="Haliaeetus leucocephalus", role="Боец", hard=1, color=Color(.92,.90,.82),
  size=215, kg=5.0, kmh=160, life=28, hp=840, armor=5, dmg=62, atk=1.10, range=8, speed=18.5, turn=.9, stam=175, call="eagle",
  fact="Строит самые большие гнёзда: рекорд — почти три тонны.",
  q={name="Перехват добычи", icon="snatch", cd=12, cost=30, desc="Мощный удар, который отнимает у врага монеты и выносливость."},
  e={name="Клич свободы", icon="sonic-shout", cd=20, cost=35, desc="Клич заставляет врагов замолчать на 2,5 секунды, а союзников — ускориться."}}

bird{id="eagle_owl", name="Филин", latin="Bubo bubo", role="Ассасин", hard=2, color=Color(.80,.52,.20),
  size=170, kg=2.8, kmh=70, life=20, hp=700, armor=4, dmg=68, atk=1.10, range=7, speed=18, turn=1.0, stam=180, call="owl",
  fact="Бахрома на перьях гасит звук: крупная сова летит совершенно бесшумно.",
  q={name="Бесшумный полёт", icon="invisible", cd=16, cost=30, desc="Исчезает на 5 секунд. Первый удар из невидимости — тройной."},
  e={name="Ночная тьма", icon="moon", cd=22, cost=40, desc="Накрывает место тьмой: враги внутри слепнут, промахиваются и летят медленнее."}}

bird{id="barn_owl", name="Сипуха", latin="Tyto alba", role="Охотник", hard=2, color=Color(.95,.80,.55),
  size=90, kg=0.35, kmh=80, life=6, hp=560, armor=2, dmg=54, atk=.90, range=8, speed=19.5, turn=1.2, stam=185, call="barnowl",
  fact="Ловит мышь в полной темноте: уши стоят на разной высоте и слышат в объёме.",
  q={name="Абсолютный слух", icon="sound-waves", cd=13, cost=25, desc="Слышит всех врагов вокруг. Следующий удар сам находит цель и бьёт вдвое сильнее."},
  e={name="Крик банши", icon="screaming", cd=18, cost=35, desc="Леденящий крик: враги рядом в страхе разлетаются на 2 секунды."}}

bird{id="snowy_owl", name="Белая сова", latin="Bubo scandiacus", role="Маг", hard=2, color=Color(.85,.93,1.0),
  size=150, kg=2.0, kmh=80, life=10, hp=640, armor=3, dmg=46, atk=1.15, range=26, speed=17.5, turn=1.0, stam=210, call="owl",
  fact="Оперение доходит до когтей — греет при −50 °C.",
  q={name="Ледяной взмах", icon="snowflake-1", cd=8, cost=30, desc="Волна мороза перед вами: урон и сильное замедление."},
  e={name="Метель", icon="snowing", cd=22, cost=50, desc="6 секунд вокруг бушует метель: ранит и сковывает врагов."}}

bird{id="raven", name="Ворон", latin="Corvus corax", role="Хитрец", hard=3, color=Color(.35,.38,.62),
  size=130, kg=1.2, kmh=80, life=23, hp=620, armor=3, dmg=52, atk=.95, range=22, speed=18.5, turn=1.1, stam=195, call="raven",
  fact="Решает задачи на уровне семилетнего ребёнка и помнит обидчиков в лицо.",
  q={name="Обман", icon="crow-nest", cd=14, cost=30, desc="Отскакивает назад и оставляет двух двойников, которых бьют вместо него."},
  e={name="Воронья стая", icon="raven", cd=24, cost=50, desc="Созывает четырёх воронов: 9 секунд они терзают врагов рядом."}}

bird{id="magpie", name="Сорока", latin="Pica pica", role="Хитрец", hard=2, color=Color(.25,.50,.95),
  size=60, kg=0.22, kmh=60, life=5, hp=540, armor=2, dmg=46, atk=.75, range=8, speed=20, turn=1.4, stam=185, call="magpie",
  fact="Узнаёт себя в зеркале — среди птиц такое умеют единицы.",
  q={name="Воровка", icon="coins", cd=11, cost=25, desc="Крадёт у врага монеты и все его усиления, забирая их себе."},
  e={name="Слепящий блеск", icon="sun", cd=16, cost=30, desc="Зеркальная вспышка: враги перед вами оглушены и слепнут."}}

bird{id="albatross", name="Странствующий альбатрос", latin="Diomedea exulans", role="Странник", hard=2, color=Color(.75,.88,.95),
  size=350, kg=8.5, kmh=127, life=50, hp=860, armor=4, dmg=56, atk=1.25, range=24, speed=20, turn=.75, stam=185, call="gull",
  fact="Самый большой размах крыльев — до 3,5 м. Может облететь Землю за 46 дней.",
  q={name="Динамическое парение", icon="feathered-wing", cd=18, cost=25, desc="7 секунд скользит на ветре: +60 % скорости без усталости, след крыльев ранит врагов."},
  e={name="Океанский вал", icon="big-wave", cd=16, cost=45, desc="Гонит вперёд штормовой вал: урон и отбрасывание всех на пути."}}

bird{id="harpy", name="Гарпия", latin="Harpia harpyja", role="Танк", hard=2, color=Color(.62,.65,.70),
  size=200, kg=8.0, kmh=80, life=30, hp=960, armor=7, dmg=72, atk=1.30, range=8, speed=17, turn=.95, stam=165, call="eagle",
  fact="Когти длиннее, чем у медведя гризли, — до 13 см.",
  q={name="Сокрушающие когти", icon="wolverine-claws", cd=11, cost=30, desc="Страшный удар, который ломает броню цели на 6 секунд."},
  e={name="Засада", icon="monstera-leaf", cd=15, cost=30, desc="Мгновенно выныривает за спиной цели и обездвиживает её."}}

bird{id="osprey", name="Скопа", latin="Pandion haliaetus", role="Охотник", hard=2, color=Color(.60,.70,.75),
  size=170, kg=1.6, kmh=130, life=20, hp=680, armor=3, dmg=58, atk=1.0, range=8, speed=19, turn=1.05, stam=180, call="falcon",
  fact="Ныряет за рыбой с 40 метров; наружный палец поворачивается назад — рыба не выскользнет.",
  q={name="Нырок", icon="splash", cd=13, cost=30, desc="Обрушивается вниз: ударная волна ранит и оглушает всех у точки падения."},
  e={name="Хват рыболова", icon="fishing-hook", cd=14, cost=30, desc="Выбрасывает когти-крюк: первый задетый враг подтягивается к вам."}}

bird{id="kingfisher", name="Зимородок", latin="Alcedo atthis", role="Ассасин", hard=2, color=Color(.10,.62,.85),
  size=25, kg=0.035, kmh=45, life=7, hp=480, armor=2, dmg=52, atk=.70, range=8, speed=21.5, turn=1.45, stam=185, call="kingfisher",
  fact="Форму его клюва повторили в носу японского скоростного поезда.",
  q={name="Синяя игла", icon="spear-feather", cd=9, cost=25, desc="Рывок-игла насквозь через врагов. Убийство сразу возвращает способность."},
  e={name="Водяное зеркало", icon="water-drop", cd=17, cost=30, desc="Водяной щит поглощает урон и возвращает половину обидчику."}}

bird{id="toco_toucan", name="Тукан токо", latin="Ramphastos toco", role="Маг", hard=1, color=Color(1.0,.55,.12),
  size=120, kg=0.7, kmh=64, life=18, hp=640, armor=3, dmg=48, atk=1.05, range=25, speed=17.5, turn=1.0, stam=210, call="toucan",
  fact="Клюв — радиатор: через него уходит до 60 % тепла тела.",
  q={name="Жар клюва", icon="flaming-claw", cd=9, cost=30, desc="Струя раскалённого воздуха поджигает врагов перед вами."},
  e={name="Фруктовый град", icon="fruit-bowl", cd=15, cost=40, desc="Швыряет шесть плодов: врагов ранят, союзников лечат."}}

bird{id="scarlet_macaw", name="Красный ара", latin="Ara macao", role="Поддержка", hard=1, color=Color(.95,.20,.18),
  size=100, kg=1.0, kmh=56, life=50, hp=660, armor=3, dmg=46, atk=1.0, range=24, speed=18, turn=1.1, stam=210, call="macaw",
  fact="Пара не расстаётся всю жизнь; ест глину, чтобы обезвредить яды плодов.",
  q={name="Крик джунглей", icon="parrot-head", cd=11, cost=30, desc="Звуковой удар конусом: урон и немота."},
  e={name="Целебная глина", icon="healing", cd=16, cost=45, desc="Лечит вас и союзников рядом, снимает все дурные эффекты."}}

bird{id="flamingo", name="Розовый фламинго", latin="Phoenicopterus roseus", role="Поддержка", hard=1, color=Color(1.0,.50,.62),
  size=155, kg=3.0, kmh=60, life=40, hp=700, armor=3, dmg=48, atk=1.1, range=23, speed=17.5, turn=.95, stam=205, call="flamingo",
  fact="Розовым его делает рачок-артемия; в неволе без него фламинго бледнеет.",
  q={name="Соляной вихрь", icon="whirlwind", cd=11, cost=30, desc="Закручивает солёный смерч: ранит вокруг и разъедает броню."},
  e={name="Марш стаи", icon="two-feathers", cd=20, cost=45, desc="Союзники рядом летят и бьют быстрее, понемногу лечатся — 7 секунд."}}

bird{id="peacock", name="Павлин", latin="Pavo cristatus", role="Маг", hard=2, color=Color(.05,.55,.62),
  size=150, kg=5.0, kmh=45, life=20, hp=720, armor=4, dmg=48, atk=1.15, range=24, speed=16.5, turn=.95, stam=215, call="peacock",
  fact="В хвосте около 150 перьев-глаз; самка видит, как они дрожат.",
  q={name="Сотня глаз", icon="all-seeing-eye", cd=15, cost=40, desc="Раскрытый веер завораживает: враги перед вами застывают на 1,8 секунды."},
  e={name="Радужный щит", icon="rainbow-star", cd=17, cost=40, desc="Щиты из перьев прикрывают вас и ближайших союзников."}}

bird{id="mute_swan", name="Лебедь-шипун", latin="Cygnus olor", role="Танк", hard=1, color=Color(.96,.97,1.0),
  size=230, kg=11.0, kmh=80, life=20, hp=980, armor=6, dmg=58, atk=1.30, range=9, speed=17, turn=.8, stam=185, call="swan",
  fact="Одна из самых тяжёлых летающих птиц: разбегается по воде, чтобы взлететь.",
  q={name="Удар крылом", icon="wing-cloak", cd=11, cost=30, desc="Сокрушительный взмах: урон, отбрасывание и оглушение вокруг."},
  e={name="Лебединая верность", icon="heart-wings", cd=20, cost=45, desc="Лечит себя и самого раненого союзника, делая его неуязвимым на 1,5 секунды."}}

bird{id="pelican", name="Розовый пеликан", latin="Pelecanus onocrotalus", role="Танк", hard=2, color=Color(1.0,.82,.45),
  size=300, kg=10.0, kmh=56, life=25, hp=1000, armor=5, dmg=56, atk=1.30, range=9, speed=17, turn=.75, stam=185, call="pelican",
  fact="В горловой мешок входит до 13 литров воды.",
  q={name="Глубокий мешок", icon="eating-pelican", cd=16, cost=40, desc="Проглатывает врага на 2,2 секунды и выплёвывает с уроном."},
  e={name="Водяная бомба", icon="water-splash", cd=12, cost=35, desc="Сбрасывает мешок воды: урон по площади и замедление."}}

bird{id="swift", name="Чёрный стриж", latin="Apus apus", role="Ассасин", hard=3, color=Color(.50,.48,.55),
  size=42, kg=0.04, kmh=170, life=9, hp=470, armor=1, dmg=44, atk=.60, range=7, speed=23.5, turn=1.5, stam=185, call="swift",
  fact="Не садится до 10 месяцев подряд: ест, пьёт и спит в полёте.",
  q={name="Серпокрыл", icon="supersonic-arrow", cd=4.5, cost=15, desc="Стремительный рывок, режущий всех на пути. Очень короткая перезарядка."},
  e={name="Вечный полёт", icon="infinity", cd=20, cost=35, desc="6 секунд: удары вдвое чаще, силы не кончаются, каждый удар лечит."}}

bird{id="woodpecker", name="Большой пёстрый дятел", latin="Dendrocopos major", role="Боец", hard=2, color=Color(.90,.25,.22),
  size=44, kg=0.09, kmh=50, life=11, hp=650, armor=5, dmg=36, atk=.55, range=7, speed=18.5, turn=1.25, stam=175, call="woodpecker",
  fact="Бьёт клювом до 20 раз в секунду с перегрузкой 1000 g — и без сотрясения.",
  q={name="Барабанная дробь", icon="drum", cd=13, cost=30, desc="Прилипает к цели и наносит 16 ударов подряд. По вышкам и гнезду — вдвое больнее."},
  e={name="Амортизатор", icon="cracked-shield", cd=16, cost=25, desc="4 секунды получает на 60 % меньше урона, оглушение не действует."}}

bird{id="red_crane", name="Японский журавль", latin="Grus japonensis", role="Боец", hard=3, color=Color(.95,.95,.95),
  size=240, kg=9.0, kmh=70, life=40, hp=760, armor=4, dmg=58, atk=1.05, range=9, speed=18, turn=1.05, stam=190, call="crane",
  fact="Танцует всю жизнь; в Японии — символ тысячи лет счастья.",
  q={name="Танец журавля", icon="ballerina-shoes", cd=17, cost=45, desc="Пять стремительных ударов по врагам вокруг. Во время танца неуязвим."},
  e={name="Тысяча журавлей", icon="paper-crane", cd=16, cost=40, desc="Семь журавлей-духов сами находят цели: врагов ранят, союзников лечат."}}

bird{id="condor", name="Андский кондор", latin="Vultur gryphus", role="Танк", hard=2, color=Color(.55,.55,.58),
  size=320, kg=12.0, kmh=70, life=60, hp=1050, armor=6, dmg=60, atk=1.35, range=9, speed=17, turn=.7, stam=180, call="condor",
  fact="Пролетает 170 км, ни разу не взмахнув крыльями.",
  q={name="Восходящий поток", icon="tornado", cd=16, cost=35, desc="Создаёт столб воздуха: союзники внутри летят быстрее и лечатся, врагов подбрасывает."},
  e={name="Санитар Анд", icon="vulture", cd=20, cost=30, desc="8 секунд бьёт раненых врагов намного больнее; каждая смерть рядом лечит."}}

bird{id="puffin", name="Атлантический тупик", latin="Fratercula arctica", role="Поддержка", hard=1, color=Color(1.0,.45,.10),
  size=55, kg=0.45, kmh=88, life=25, hp=600, armor=3, dmg=44, atk=.85, range=22, speed=19, turn=1.2, stam=205, call="puffin",
  fact="Под водой «летает» на крыльях и держит в клюве десяток рыб сразу.",
  q={name="Подводный рывок", icon="pool-dive", cd=11, cost=30, desc="Пролетает сквозь врагов неуязвимым и взрывается фонтаном брызг в конце."},
  e={name="Полный клюв рыбы", icon="double-fish", cd=14, cost=35, desc="Пять рыбок сами находят цели: лечат союзников, бьют врагов."}}

bird{id="lyrebird", name="Лирохвост", latin="Menura novaehollandiae", role="Хитрец", hard=3, color=Color(.72,.52,.38),
  size=75, kg=1.0, kmh=40, life=20, hp=640, armor=3, dmg=50, atk=1.0, range=23, speed=17, turn=1.15, stam=210, call="lyrebird",
  fact="Подражает чему угодно: затвору камеры, сигнализации, бензопиле.",
  q={name="Пересмешник", icon="sing", cd=10, cost=25, desc="Повторяет последнюю способность, которую применил враг. Без образца бьёт звуком."},
  e={name="Чужие голоса", icon="duality-mask", cd=20, cost=45, desc="Обманные звуки сбивают врагов с толку: 3 секунды они летят не туда и бьют друг друга."}}

return {list = L, by = B}
