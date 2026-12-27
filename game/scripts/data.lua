-- Милый Офис: все данные игры (товары, станции, действия, сотрудники, улучшения, цели).
-- Чтобы добавить новую станцию или профессию, достаточно дописать строчки здесь.
local D = {}

D.COLS, D.ROWS = 10, 7                 -- размер одного этажа в клетках
D.DOOR = { x = 0, y = 6 }              -- лифт: сюда приходят новые сотрудники
D.DAY = 60                             -- длина игрового дня, секунд
D.START_MONEY = 600

-- ---------------- товары ----------------
D.goodsOrder = { "lead", "contract", "program", "app", "sketch", "design", "video", "toy", "gift", "invention", "game", "rocket" }
D.goods = {
  lead      = { name = "Заявки",      one = "заявка",      price = 8,     color = "#7ec8ff" },
  contract  = { name = "Договоры",    one = "договор",     price = 30,    color = "#ffd978" },
  program   = { name = "Программы",   one = "программа",   price = 130,   color = "#9be48a" },
  app       = { name = "Приложения",  one = "приложение",  price = 340,   color = "#62d6c4" },
  sketch    = { name = "Эскизы",      one = "эскиз",       price = 18,    color = "#ffb3d1" },
  design    = { name = "Дизайны",     one = "дизайн",      price = 150,   color = "#d6a4ff" },
  video     = { name = "Ролики",      one = "ролик",       price = 70,    color = "#ff9d8a" },
  toy       = { name = "Игрушки",     one = "игрушка",     price = 90,    color = "#ffc48c" },
  gift      = { name = "Подарки",     one = "подарок",     price = 320,   color = "#ff8fab" },
  invention = { name = "Изобретения", one = "изобретение", price = 1900,  color = "#8fa8ff" },
  game      = { name = "Игры",        one = "игра",        price = 2300,  color = "#c9e86b" },
  rocket    = { name = "Ракеты",      one = "ракета",      price = 11000, color = "#ffffff" },
}

-- ---------------- действия ----------------
-- skill: talk (болтливость), tidy (аккуратность), brain (ум), art (творчество)
D.actions = {
  call      = { name = "Звонить клиентам",        short = "звонит",       time = 3.0, skill = "talk",  outs = { lead = 1 } },
  callAd    = { name = "Обзвон по рекламе",       short = "обзванивает",  time = 3.5, skill = "talk",  ins = { video = 1 }, outs = { lead = 7 } },
  flyers    = { name = "Расклеить объявления",    short = "клеит",        time = 4.5, skill = "tidy",  outs = { lead = 2 } },
  sort      = { name = "Сортировать бумаги",      short = "сортирует",    time = 3.0, skill = "tidy",  ins = { lead = 1 }, outs = { contract = 1 } },
  code      = { name = "Писать программу",        short = "кодит",        time = 5.0, skill = "brain", ins = { contract = 1 }, outs = { program = 1 } },
  test      = { name = "Тестировать",             short = "тестирует",    time = 5.0, skill = "tidy",  ins = { program = 1 }, outs = { app = 1 } },
  subscribe = { name = "Запустить подписку",      short = "настраивает",  time = 6.0, skill = "brain", ins = { program = 1 }, special = "subscribe" },
  draw      = { name = "Рисовать эскиз",          short = "рисует",       time = 3.0, skill = "art",   ins = { lead = 1 }, outs = { sketch = 1 } },
  design    = { name = "Делать дизайн",           short = "дизайнит",     time = 4.5, skill = "art",   ins = { sketch = 1, contract = 1 }, outs = { design = 1 } },
  film      = { name = "Снимать ролик",           short = "снимает",      time = 4.0, skill = "art",   ins = { sketch = 1 }, outs = { video = 1 } },
  sew       = { name = "Шить игрушку",            short = "шьёт",         time = 4.0, skill = "art",   ins = { sketch = 1 }, outs = { toy = 1 } },
  pack      = { name = "Упаковать подарок",       short = "пакует",       time = 3.0, skill = "tidy",  ins = { toy = 1, contract = 1 }, outs = { gift = 1 } },
  ship      = { name = "Развезти подарки (x1.5)", short = "везёт",        time = 5.0, skill = "talk",  special = "ship" },
  invent    = { name = "Изобретать",              short = "изобретает",   time = 8.0, skill = "brain", ins = { app = 1, design = 1 }, outs = { invention = 1 } },
  makegame  = { name = "Делать игру",             short = "делает игру",  time = 8.0, skill = "brain", ins = { program = 2, design = 2 }, outs = { game = 1 } },
  rocket    = { name = "Собрать ракету",          short = "собирает",     time = 12.0, skill = "brain", ins = { invention = 1, toy = 3 }, outs = { rocket = 1 } },
  launch    = { name = "Запустить ракету (x2)",   short = "запускает",    time = 6.0, skill = "talk",  special = "launch" },
  meeting   = { name = "Провести планёрку",       short = "вдохновляет",  time = 5.0, skill = "talk",  special = "meeting" },

  coffee    = { name = "Выпить кофе",        short = "пьёт кофе",   time = 2.0, rest = { energy = 40, mood = 3, cost = 2 } },
  nap       = { name = "Вздремнуть",         short = "спит",        time = 5.0, rest = { energy = 85, mood = 6 } },
  snack     = { name = "Перекусить",         short = "кушает",      time = 3.5, rest = { energy = 60, mood = 15, cost = 8 } },
  play      = { name = "Поиграть",           short = "играет",      time = 4.0, rest = { energy = 40, mood = 35 } },
  pet       = { name = "Погладить котика",   short = "гладит кота", time = 2.5, rest = { energy = 25, mood = 30 } },
  stretch   = { name = "Потянуться",         short = "тянется",     time = 3.0, rest = { energy = 16 } },
  dance     = { name = "Потанцевать",        short = "танцует",     time = 3.0, rest = { mood = 14 }, always = true },
  sweep     = { name = "Подмести пол",       short = "подметает",   time = 3.0, skill = "tidy", special = "sweep" },
  wait      = { name = "Постоять 2 секунды", short = "ждёт",        time = 2.0, special = "wait" },
}
-- действия на пустой клетке
D.floorActions = { "stretch", "dance", "sweep", "wait" }

-- действия кассы: продажа товаров (создаются из списка товаров)
D.cashActions = { "sell_best" }
D.actions.sell_best = { name = "Продать самое дорогое", short = "продаёт", time = 2.0, skill = "talk", sell = "best" }
for _, g in ipairs(D.goodsOrder) do
  if g ~= "lead" then
    local key = "sell_" .. g
    D.actions[key] = { name = "Продать: " .. D.goods[g].name, short = "продаёт", time = 2.0, skill = "talk", sell = g }
    D.cashActions[#D.cashActions + 1] = key
  end
end

-- ---------------- станции (предметы на клетках) ----------------
-- floor: сколько этажей нужно купить, чтобы станция открылась
D.stationOrder = {
  "phone", "papers", "cash", "coffee", "plant", "board", "couch",
  "computer", "tester", "server", "aquarium",
  "easel", "tablet", "camera", "kitchen",
  "sewing", "packing", "truck", "cattree",
  "lab", "meeting", "arcade",
  "gamedesk",
  "rocketbench", "launchpad",
}
D.stations = {
  phone     = { name = "Телефон",          floor = 1, cost = 120,    actions = { "call", "callAd" },          desc = "Звонки приносят заявки." },
  papers    = { name = "Стол с бумагами",  floor = 1, cost = 150,    actions = { "sort" },                    desc = "Заявка -> договор." },
  cash      = { name = "Касса",            floor = 1, cost = 200,    actions = D.cashActions,                 desc = "Превращает товары в деньги." },
  coffee    = { name = "Кофемашина",       floor = 1, cost = 180,    actions = { "coffee" },                  desc = "Бодрит. Чашка стоит $2." },
  plant     = { name = "Цветочек",         floor = 1, cost = 80,     actions = {}, cozy = 3,                  desc = "Уют: все на этаже устают медленнее." },
  board     = { name = "Доска объявлений", floor = 1, cost = 260,    actions = { "flyers" },                  desc = "Две заявки за раз, но долго." },
  couch     = { name = "Диванчик",         floor = 1, cost = 400,    actions = { "nap" },                     desc = "Полный отдых для сонь." },
  computer  = { name = "Компьютер",        floor = 2, cost = 900,    actions = { "code" },                    desc = "Договор -> программа." },
  tester    = { name = "Тест-стенд",       floor = 2, cost = 2200,   actions = { "test" },                    desc = "Программа -> приложение." },
  server    = { name = "Сервер",           floor = 2, cost = 3500,   actions = { "subscribe" },               desc = "Программа -> вечный доход каждую секунду." },
  aquarium  = { name = "Аквариум",         floor = 2, cost = 1200,   actions = {}, cozy = 8,                  desc = "Много уюта. Буль-буль." },
  easel     = { name = "Мольберт",         floor = 3, cost = 2500,   actions = { "draw" },                    desc = "Заявка -> эскиз." },
  tablet    = { name = "Планшет дизайнера", floor = 3, cost = 5000,  actions = { "design" },                  desc = "Эскиз + договор -> дизайн." },
  camera    = { name = "Видеокамера",      floor = 3, cost = 4200,   actions = { "film" },                    desc = "Эскиз -> ролик (реклама для телефона)." },
  kitchen   = { name = "Кухня",            floor = 3, cost = 3000,   actions = { "snack" },                   desc = "Энергия и настроение. Обед $8." },
  sewing    = { name = "Швейный стол",     floor = 4, cost = 9000,   actions = { "sew" },                     desc = "Эскиз -> игрушка." },
  packing   = { name = "Упаковка",         floor = 4, cost = 12000,  actions = { "pack" },                    desc = "Игрушка + договор -> подарок." },
  truck     = { name = "Фургончик",        floor = 4, cost = 16000,  actions = { "ship" },                    desc = "Продаёт подарки в полтора раза дороже." },
  cattree   = { name = "Офисный котик",    floor = 4, cost = 8000,   actions = { "pet" }, cozy = 10,          desc = "Мур. Настроение и уют." },
  lab       = { name = "Лаборатория",      floor = 5, cost = 45000,  actions = { "invent" },                  desc = "Приложение + дизайн -> изобретение." },
  meeting   = { name = "Стол директора",   floor = 5, cost = 30000,  actions = { "meeting" },                 desc = "Планёрка ускоряет всю фирму на 25 секунд." },
  arcade    = { name = "Игровой автомат",  floor = 5, cost = 22000,  actions = { "play" }, cozy = 4,          desc = "Очень много настроения." },
  gamedesk  = { name = "Игровая студия",   floor = 6, cost = 90000,  actions = { "makegame" },                desc = "2 программы + 2 дизайна -> игра." },
  rocketbench = { name = "Сборочный цех",  floor = 7, cost = 350000, actions = { "rocket" },                  desc = "Изобретение + 3 игрушки -> ракета." },
  launchpad = { name = "Космодром",        floor = 7, cost = 500000, actions = { "launch" },                  desc = "Запуск ракеты: двойная цена." },
}
D.MAX_STATION_LEVEL = 15

-- ---------------- этажи ----------------
D.floorNames = { "Приёмная", "IT-отдел", "Дизайн-студия", "Фабрика игрушек", "Лаборатория", "Игровая студия", "Космодром" }
D.floorColors = {
  { "#f6dcc0", "#efd0af", "#c9a3a3" }, { "#cfe6f5", "#bddcef", "#8fa9c9" }, { "#f4d3e6", "#eec3dc", "#b892c4" },
  { "#d9efc9", "#cbe7b6", "#93b98a" }, { "#ded9f7", "#d0c9f2", "#9a93c9" }, { "#fbe9a9", "#f6df8e", "#d1ad6b" },
  { "#3f4a73", "#384268", "#252c4c" },
}
local floorCosts = { 0, 1500, 8000, 30000, 100000, 350000, 1200000 }
function D.floorCost(n)                       -- цена этажа номер n
  if floorCosts[n] then return floorCosts[n] end
  return math.floor(1200000 * 3.2 ^ (n - 7))
end
function D.floorName(n) return D.floorNames[n] or ("Башня " .. n) end

-- ---------------- сотрудники ----------------
-- ears: pointy, long, round, floppy, none, frog
D.species = {
  { name = "Котик",       body = "#f2a65a", belly = "#ffe9cf", ears = "pointy" },
  { name = "Зайка",       body = "#eee7e4", belly = "#ffd6df", ears = "long" },
  { name = "Мишка",       body = "#a9744f", belly = "#e8c9a8", ears = "round" },
  { name = "Лягушонок",   body = "#7ccf6b", belly = "#e3f7b6", ears = "frog" },
  { name = "Панда",       body = "#f5f5f5", belly = "#ffffff", ears = "round", earColor = "#333340" },
  { name = "Лисёнок",     body = "#ee7b3d", belly = "#fff3e6", ears = "pointy", earColor = "#7a3b25" },
  { name = "Пингвин",     body = "#44506e", belly = "#ffffff", ears = "none" },
  { name = "Хомячок",     body = "#f3c583", belly = "#fff4de", ears = "round" },
  { name = "Щенок",       body = "#d9a86c", belly = "#f8e4c5", ears = "floppy", earColor = "#8a5a36" },
  { name = "Цыплёнок",    body = "#ffdc4f", belly = "#fff1a8", ears = "none" },
  { name = "Коала",       body = "#a8b0bd", belly = "#e4e8ee", ears = "round" },
  { name = "Поросёнок",   body = "#ffb1bd", belly = "#ffd5db", ears = "pointy" },
}
D.names = {
  "Барсик", "Муся", "Пушок", "Бублик", "Кнопка", "Зефир", "Плюша", "Шарик", "Ириска", "Персик", "Тимоша", "Лапка",
  "Пельмень", "Айка", "Тошик", "Булочка", "Кекс", "Сонечка", "Мотя", "Фунтик", "Жужа", "Баурсак", "Нурик", "Айсулу",
  "Дамир", "Карамелька", "Пончик", "Изюм", "Финик", "Мармелад", "Чупа", "Снежок", "Рыжик", "Тучка", "Василёк", "Ёжик",
  "Крендель", "Варежка", "Томми", "Лимон", "Кефирчик", "Алма", "Боня", "Гоша", "Зузу", "Манго", "Пиксель", "Бусинка",
}
D.shirts = { "#ff7a8a", "#5fb0ff", "#8ad06b", "#ffc34d", "#b18cff", "#4fd0c0", "#ff9e5e", "#f2f2f2", "#6d7bd6", "#e56fc0" }

D.skills = { "talk", "tidy", "brain", "art" }
D.skillNames = { talk = "Болтливость", tidy = "Аккуратность", brain = "Ум", art = "Творчество" }

D.traits = {
  chatter  = { name = "Болтун",        desc = "Звонит и продаёт на 50% быстрее.", mult = { talk = 1.5 } },
  neat     = { name = "Аккуратист",    desc = "Бумаги и тесты на 40% быстрее.",   mult = { tidy = 1.4 } },
  silly    = { name = "Дурашка",       desc = "Не дружит с умом, зато бумаги сортирует как чемпион.", mult = { brain = 0.5, tidy = 1.7 } },
  genius   = { name = "Гений",         desc = "Ум +60%, но просит большую зарплату.", mult = { brain = 1.6 }, salary = 1.5 },
  artist   = { name = "Художник",      desc = "Творческие дела на 50% быстрее.",  mult = { art = 1.5 } },
  hasty    = { name = "Торопыга",      desc = "Бегает на 40% быстрее, иногда роняет работу.", walk = 1.4, fail = 0.08 },
  sleepy   = { name = "Соня",          desc = "Быстро устаёт, но отдыхает вдвое лучше.", drain = 1.3, restMult = 2 },
  coffee   = { name = "Кофеман",       desc = "Кофе действует вдвое сильнее.",    coffeeMult = 2 },
  worker   = { name = "Трудяга",       desc = "Устаёт на 35% медленнее.",         drain = 0.65 },
  lucky    = { name = "Везунчик",      desc = "15% шанс сделать вдвое больше.",   double = 0.15 },
  soul     = { name = "Душа компании", desc = "Коллеги на этаже работают на 8% быстрее.", aura = 0.08 },
  dreamer  = { name = "Мечтатель",     desc = "Опыт x2, но немного медленнее.",   xp = 2, all = 0.9 },
  modest   = { name = "Скромняга",     desc = "Зарплата на 40% меньше.",          salary = 0.6 },
  greedy   = { name = "Деловой",       desc = "Всё делает на 25% быстрее, зарплата +60%.", all = 1.25, salary = 1.6 },
  owl      = { name = "Сова",          desc = "Вечером работает на 50% быстрее.", night = 1.5 },
  cleaner  = { name = "Чистюля",       desc = "Добавляет этажу уюта.",            cozy = 3 },
  seller   = { name = "Торгаш",        desc = "Продаёт на 15% дороже.",           sellBonus = 1.15 },
  purr     = { name = "Позитивчик",    desc = "Почти никогда не грустит.",        moodKeep = true },
}
D.traitOrder = { "chatter", "neat", "silly", "genius", "artist", "hasty", "sleepy", "coffee", "worker", "lucky", "soul", "dreamer", "modest", "greedy", "owl", "cleaner", "seller", "purr" }

D.rarities = {
  { name = "Обычный",     color = "#c9ced8", min = 1, max = 5,  traits = 1, fee = 40 },
  { name = "Хороший",     color = "#86e08a", min = 3, max = 7,  traits = 1, fee = 180 },
  { name = "Отличный",    color = "#7fb8ff", min = 5, max = 9,  traits = 2, fee = 900 },
  { name = "Легендарный", color = "#ffcf4d", min = 8, max = 10, traits = 3, fee = 6000 },
}

D.resumeExp = {
  "3 года спал на клавиатуре в крупной фирме", "был старшим по печенькам", "работал автоответчиком", "охранял степлер",
  "полгода считал скрепки", "стажировался у кота соседа", "руководил отделом обнимашек", "носил важные бумажки туда-сюда",
  "дегустировал кофе", "играл в офисе на укулеле", "чинил принтер взглядом", "был талисманом бухгалтерии",
  "опыта нет, зато есть желание", "продавал снег пингвинам", "разводил фикусы", "отвечал за пятницу",
}
D.resumeAbout = {
  "Люблю обед.", "Умею делать вид, что занят.", "Пунктуален по четвергам.", "Не кусаюсь (почти).",
  "Приношу с собой плед.", "Знаю все клавиши, кроме одной.", "Считаю до ста без бумажки.", "Обожаю звук степлера.",
  "Стрессоустойчив, если есть печенька.", "Могу работать в команде и в коробке.", "Мама говорит, я талант.", "Честно читаю инструкции.",
}
D.resumeDream = {
  "стать директором", "накопить на домик", "увидеть море", "получить свой кактус", "сесть в кресло на колёсиках",
  "полететь на ракете", "открыть пекарню", "выспаться", "придумать игру", "быть работником месяца",
}

-- ---------------- улучшения фирмы ----------------
D.upgradeOrder = { "ads", "speed", "shoes", "desks", "training", "hr", "coffeeUp", "accountant", "storage", "autosell" }
D.upgrades = {
  ads        = { name = "Реклама",            desc = "Все товары дороже на 10%.",                cost = 600,   grow = 2.0, max = 25 },
  speed      = { name = "Крутые инструменты", desc = "Вся работа быстрее на 8%.",                cost = 900,   grow = 2.0, max = 25 },
  shoes      = { name = "Мягкие тапочки",     desc = "Сотрудники ходят быстрее на 12%.",         cost = 250,   grow = 1.9, max = 10 },
  desks      = { name = "Рабочие места",      desc = "+1 сотрудник на каждый этаж.",             cost = 1200,  grow = 3.0, max = 6 },
  training   = { name = "Курсы",              desc = "Опыт копится на 30% быстрее.",             cost = 700,   grow = 2.0, max = 10 },
  hr         = { name = "Отдел кадров",       desc = "Чаще приходят редкие кандидаты.",          cost = 800,   grow = 2.6, max = 8 },
  coffeeUp   = { name = "Вкусные зёрна",      desc = "Отдых восстанавливает на 15% больше.",     cost = 400,   grow = 2.0, max = 8 },
  accountant = { name = "Бухгалтер",          desc = "Зарплаты меньше на 6%.",                   cost = 1500,  grow = 2.4, max = 8 },
  storage    = { name = "Гибкий график",      desc = "Энергия тратится на 8% медленнее.",        cost = 1100,  grow = 2.3, max = 8 },
  autosell   = { name = "Интернет-магазин",   desc = "Раз в день сам продаёт часть излишков.",   cost = 5000,  grow = 3.0, max = 5 },
}

-- ---------------- цели ----------------
-- stat: имя показателя из sim.stat(); need: сколько нужно
D.goals = {
  { text = "Прими на работу первого сотрудника (вкладка «Резюме»)", stat = "hired",     need = 1,   reward = 50 },
  { text = "Составь маршрут: выбери сотрудника и нажми «Маршрут»",  stat = "routes",    need = 1,   reward = 50 },
  { text = "Получи 5 заявок по телефону",                           stat = "made_lead", need = 5,   reward = 50 },
  { text = "Рассортируй бумаги: сделай 5 договоров",                stat = "made_contract", need = 5, reward = 80 },
  { text = "Заработай $300",                                        stat = "earned",    need = 300, reward = 150 },
  { text = "В команде 3 сотрудника",                                stat = "workers",   need = 3,   reward = 200 },
  { text = "Улучши любую станцию (кликни по ней)",                  stat = "stUp",      need = 1,   reward = 200 },
  { text = "Купи 2-й этаж (кнопка слева)",                          stat = "floors",    need = 2,   reward = 500 },
  { text = "Напиши 10 программ",                                    stat = "made_program", need = 10, reward = 800 },
  { text = "Выполни заказ клиента",                                 stat = "orders",    need = 1,   reward = 600 },
  { text = "В команде 8 сотрудников",                               stat = "workers",   need = 8,   reward = 1500 },
  { text = "Подписки приносят $5 в секунду",                        stat = "subs",      need = 5,   reward = 2500 },
  { text = "Открой Дизайн-студию (3 этажа)",                        stat = "floors",    need = 3,   reward = 3000 },
  { text = "Сделай 20 дизайнов",                                    stat = "made_design", need = 20, reward = 5000 },
  { text = "Заработай $50 000 всего",                               stat = "earned",    need = 50000, reward = 7000 },
  { text = "Открой Фабрику игрушек (4 этажа)",                      stat = "floors",    need = 4,   reward = 8000 },
  { text = "Упакуй 30 подарков",                                    stat = "made_gift", need = 30,  reward = 15000 },
  { text = "В команде 20 сотрудников",                              stat = "workers",   need = 20,  reward = 25000 },
  { text = "Открой Лабораторию (5 этажей)",                         stat = "floors",    need = 5,   reward = 30000 },
  { text = "Сделай первое изобретение",                             stat = "made_invention", need = 1, reward = 20000 },
  { text = "Заработай $1 000 000 всего",                            stat = "earned",    need = 1000000, reward = 100000 },
  { text = "Выпусти 10 игр",                                        stat = "made_game", need = 10,  reward = 150000 },
  { text = "Открой Космодром (7 этажей)",                           stat = "floors",    need = 7,   reward = 300000 },
  { text = "Запусти ракету!",                                       stat = "launches",  need = 1,   reward = 500000 },
  { text = "Открой филиал в новом городе (вкладка «Фирма»)",        stat = "stars",     need = 1,   reward = 1000 },
  { text = "Башня из 10 этажей",                                    stat = "floors",    need = 10,  reward = 5000000 },
  { text = "Империя: заработай $1 000 000 000",                     stat = "earned",    need = 1000000000, reward = 100000000 },
}

D.ranks = {
  { 0, "Каморка" }, { 2000, "Уютный офис" }, { 15000, "Маленькая фирма" }, { 80000, "Компания" },
  { 500000, "Большая компания" }, { 3000000, "Корпорация" }, { 25000000, "Мега-корпорация" }, { 1000000000, "Империя милоты" },
}
D.PRESTIGE_AT = 500000
D.cities = { "Алматы", "Астана", "Шымкент", "Токио", "Париж", "Нью-Йорк", "Луна", "Марс" }

return D
