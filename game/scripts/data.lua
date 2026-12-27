-- Милый Офис: все числа и справочники. Баланс правится здесь.
local D = {}

D.DAY = 90                -- секунд в одном рабочем дне (скорость x1)
D.START_MONEY = 3500
D.BANKRUPT = -6000        -- ниже этого в конце дня фирма закрывается
D.TAX = 0.12              -- налог с дневной прибыли
D.RENT_TILE = 0.16        -- аренда за клетку в день
D.WALK = 1.7              -- скорость ходьбы, м/с
D.TILE = 0.5
D.MAX_PATH = 160

-- ---------------- этажи ----------------
D.sizes = { { 14, 10 }, { 18, 12 }, { 22, 14 }, { 26, 16 } }
D.expandCost = { 1800, 6000, 18000 }              -- переход к размеру 2, 3, 4
D.floorCost = { 0, 9000, 40000, 150000, 500000 }  -- цена этажа номер n
D.finishOrder = { "oak", "walnut", "carpet_grey", "carpet_blue", "carpet_green", "tile", "concrete" }
D.finishes = {
  oak = { name = "Паркет светлый", cost = 8 }, walnut = { name = "Паркет тёмный", cost = 12 },
  carpet_grey = { name = "Ковролин серый", cost = 7 }, carpet_blue = { name = "Ковролин синий", cost = 7 },
  carpet_green = { name = "Ковролин зелёный", cost = 7 }, tile = { name = "Плитка", cost = 9 },
  concrete = { name = "Бетон", cost = 3 },
}

-- ---------------- товары ----------------
-- price: базовая цена; cap: сколько штук в день рынок берёт, прежде чем цена упадёт на 40%
D.goodsOrder = { "lead", "contract", "design", "module", "campaign", "site", "app", "game" }
D.goods = {
  lead     = { name = "Заявки",     one = "заявка",     price = 10,    cap = 30, color = "#7fb0d8" },
  contract = { name = "Договоры",   one = "договор",    price = 68,   cap = 18, color = "#d3b06a" },
  design   = { name = "Макеты",     one = "макет",      price = 175,  cap = 10,  color = "#b497d1" },
  module   = { name = "Модули",     one = "модуль",     price = 180,  cap = 10,  color = "#82b88c" },
  campaign = { name = "Кампании",   one = "кампания",   price = 420,  cap = 6,  color = "#d9937a" },
  site     = { name = "Сайты",      one = "сайт",       price = 560,  cap = 6,  color = "#6fb8b0" },
  app      = { name = "Приложения", one = "приложение", price = 1100,  cap = 4,  color = "#8f9fe0" },
  game     = { name = "Игры",       one = "игра",       price = 4800, cap = 1.5, color = "#c9c46b" },
}

-- ---------------- дела ----------------
-- skill: talk (общение), tidy (аккуратность), brain (ум), art (творчество)
D.actions = {
  call     = { name = "Звонить клиентам",      time = 3.5, skill = "talk",  outs = { lead = 1 } },
  papers   = { name = "Оформлять договор",     time = 3.5, skill = "tidy",  ins = { lead = 1 }, outs = { contract = 1 } },
  sell     = { name = "Продавать",             time = 2.5, skill = "talk",  special = "sell" },
  design   = { name = "Рисовать макет",        time = 7.0, skill = "art",   ins = { contract = 1 }, outs = { design = 1 }, quiet = true },
  module   = { name = "Писать модуль",         time = 7.0, skill = "brain", ins = { contract = 1 }, outs = { module = 1 }, quiet = true },
  site     = { name = "Собирать сайт",         time = 8.0, skill = "brain", ins = { design = 1, module = 1 }, outs = { site = 1 }, quiet = true },
  campaign = { name = "Готовить кампанию",     time = 8.0, skill = "art",   ins = { design = 1, lead = 2 }, outs = { campaign = 1 } },
  promote  = { name = "Раскручивать фирму",    time = 7.0, skill = "talk",  ins = { campaign = 1 }, special = "promote" },
  app      = { name = "Выпускать приложение",  time = 12.0, skill = "tidy", ins = { module = 2, design = 1 }, outs = { app = 1 }, quiet = true },
  game     = { name = "Делать игру",           time = 22.0, skill = "brain", ins = { module = 4, design = 3, campaign = 1 }, outs = { game = 1 }, quiet = true },
  deploy   = { name = "Запускать подписку",    time = 9.0, skill = "brain", ins = { module = 2 }, special = "deploy", quiet = true },
  support  = { name = "Помогать подписчикам",  time = 5.0, skill = "talk",  special = "support" },
  meeting  = { name = "Проводить планёрку",    time = 7.0, skill = "talk",  special = "meeting" },
  recruit  = { name = "Искать людей",          time = 14.0, skill = "talk", special = "recruit" },
  audit    = { name = "Считать налоги",        time = 9.0, skill = "tidy",  special = "audit", quiet = true },
  -- отдых: выполняется только когда сотрудник устал или грустит
  water    = { name = "Попить воды",      time = 2.0, rest = { energy = 28 } },
  coffee   = { name = "Выпить кофе",      time = 3.0, rest = { energy = 50, mood = 3, cost = 3 } },
  lunch    = { name = "Пообедать",        time = 5.0, rest = { energy = 70, mood = 16, cost = 9 } },
  nap      = { name = "Отдохнуть",        time = 6.0, rest = { energy = 90, mood = 8 } },
  pingpong = { name = "Партия в теннис",  time = 5.0, rest = { energy = 25, mood = 30 } },
  arcade   = { name = "Поиграть",         time = 4.0, rest = { energy = 15, mood = 34 } },
}

-- ---------------- предметы ----------------
-- cat: work, rest, decor; level: с какого уровня фирмы; power: электричество в день
D.itemOrder = {
  work = { "phone", "papers", "sales", "design", "dev", "support", "marketing", "testlab", "server", "hr", "accountant", "boss", "studio" },
  rest = { "cooler", "coffee", "sofa", "kitchen", "pingpong", "arcade" },
  decor = { "plant", "cactus", "bin", "ficus", "lamp", "painting", "coatrack", "partition", "cabinet", "rug", "printer",
            "palm", "shelf", "whiteboard", "tv", "aquarium" },
}
D.items = {
  phone      = { name = "Стол менеджера",    cat = "work", cost = 320,  power = 4,  level = 1, acts = { "call" },  noise = 2, desc = "Звонки приносят заявки." },
  papers     = { name = "Стол оформления",   cat = "work", cost = 280,  power = 3,  level = 1, acts = { "papers" }, desc = "Заявка превращается в договор." },
  sales      = { name = "Стол продаж",       cat = "work", cost = 380,  power = 4,  level = 1, acts = { "sell" },  noise = 1, desc = "Продаёт то, что сделала фирма." },
  design     = { name = "Стол дизайнера",    cat = "work", cost = 900,  power = 6,  level = 2, acts = { "design" }, desc = "Договор превращается в макет." },
  dev        = { name = "Рабочая станция",   cat = "work", cost = 1100, power = 8,  level = 2, acts = { "module", "site" }, desc = "Модуль из договора, сайт из макета и модуля." },
  support    = { name = "Техподдержка",      cat = "work", cost = 900,  power = 5,  level = 3, acts = { "support" }, noise = 2, desc = "Удерживает подписчиков." },
  marketing  = { name = "Доска маркетинга",  cat = "work", cost = 1500, power = 2,  level = 3, acts = { "campaign", "promote" }, desc = "Кампании продаются или раскручивают фирму." },
  testlab    = { name = "Тест-стенд",        cat = "work", cost = 2600, power = 10, level = 3, acts = { "app" },   desc = "Два модуля и макет дают приложение." },
  server     = { name = "Сервер",            cat = "work", cost = 3200, power = 22, level = 3, acts = { "deploy" }, noise = 1, desc = "Подписка приносит деньги каждый день." },
  hr         = { name = "Стол кадровика",    cat = "work", cost = 1600, power = 4,  level = 4, acts = { "recruit" }, desc = "Приводит новых кандидатов." },
  accountant = { name = "Бухгалтерия",       cat = "work", cost = 2200, power = 5,  level = 4, acts = { "audit" }, desc = "Снижает налог за день." },
  boss       = { name = "Кабинет директора", cat = "work", cost = 4200, power = 6,  level = 4, acts = { "meeting" }, desc = "Планёрка ускоряет всю фирму." },
  studio     = { name = "Игровая студия",    cat = "work", cost = 9500, power = 26, level = 4, acts = { "game" },  desc = "Самый дорогой продукт." },

  cooler     = { name = "Кулер",             cat = "rest", cost = 120,  power = 1, level = 1, acts = { "water" },  desc = "Быстрый глоток бодрости." },
  coffee     = { name = "Кофемашина",        cat = "rest", cost = 340,  power = 3, level = 1, acts = { "coffee" }, desc = "Бодрит. Чашка стоит $3." },
  sofa       = { name = "Диван",             cat = "rest", cost = 480,  power = 0, level = 2, acts = { "nap" },    comfort = 2, desc = "Полный отдых." },
  kitchen    = { name = "Кухня",             cat = "rest", cost = 1400, power = 6, level = 3, acts = { "lunch" },  noise = 1, desc = "Силы и настроение. Обед $9." },
  pingpong   = { name = "Теннисный стол",    cat = "rest", cost = 900,  power = 0, level = 3, acts = { "pingpong" }, noise = 3, desc = "Много настроения, но шумно." },
  arcade     = { name = "Игровой автомат",   cat = "rest", cost = 1800, power = 5, level = 4, acts = { "arcade" }, noise = 3, desc = "Радость в чистом виде." },

  plant      = { name = "Цветок",            cat = "decor", cost = 60,   level = 1, comfort = 2 },
  cactus     = { name = "Кактус",            cat = "decor", cost = 45,   level = 1, comfort = 1 },
  bin        = { name = "Корзина",           cat = "decor", cost = 25,   level = 1, comfort = 0.5 },
  ficus      = { name = "Фикус",             cat = "decor", cost = 140,  level = 1, comfort = 3 },
  palm       = { name = "Пальма",            cat = "decor", cost = 220,  level = 2, comfort = 4 },
  lamp       = { name = "Торшер",            cat = "decor", cost = 110,  level = 1, comfort = 2, power = 1 },
  partition  = { name = "Перегородка",       cat = "decor", cost = 90,   level = 1, comfort = 0, desc = "Заслоняет от шума." },
  printer    = { name = "Принтер",           cat = "decor", cost = 420,  level = 1, comfort = 0, power = 3, noise = 1, desc = "Рядом с ним договоры оформляются на 25% быстрее." },
  cabinet    = { name = "Картотека",         cat = "decor", cost = 180,  level = 1, comfort = 1 },
  shelf      = { name = "Книжный шкаф",      cat = "decor", cost = 320,  level = 2, comfort = 3 },
  painting   = { name = "Картина",           cat = "decor", cost = 160,  level = 1, comfort = 3 },
  coatrack   = { name = "Вешалка",           cat = "decor", cost = 80,   level = 1, comfort = 1 },
  rug        = { name = "Ковёр",             cat = "decor", cost = 200,  level = 1, comfort = 2, flat = true },
  whiteboard = { name = "Белая доска",       cat = "decor", cost = 240,  level = 2, comfort = 1 },
  tv         = { name = "Экран с графиками", cat = "decor", cost = 700,  level = 3, comfort = 3, power = 3 },
  aquarium   = { name = "Аквариум",          cat = "decor", cost = 1200, level = 3, comfort = 7, power = 4 },
}
D.MAX_ITEM_LEVEL = 5   -- каждый уровень рабочего стола: +12% скорости

-- ---------------- уровень фирмы ----------------
D.levels = { 0, 60, 220, 650, 1600 }   -- очки репутации
D.levelNames = { "Комнатка", "Уютный офис", "Студия", "Компания", "Корпорация" }

-- ---------------- навыки и характеры ----------------
D.skills = { "talk", "tidy", "brain", "art" }
D.skillNames = { talk = "Общение", tidy = "Аккуратность", brain = "Ум", art = "Творчество" }
D.traits = {
  diligent  = { name = "Трудолюбие",       desc = "Устаёт на 30% медленнее.", drain = 0.7, good = true },
  quick     = { name = "Шустрость",        desc = "Ходит на 30% быстрее.", walk = 1.3, good = true },
  focused   = { name = "Сосредоточенность", desc = "Шум почти не мешает.", noise = 0.2, good = true },
  friendly  = { name = "Душа компании",    desc = "Коллеги на этаже работают на 5% быстрее.", aura = 0.05, good = true },
  lucky     = { name = "Везучесть",        desc = "Иногда делает вдвое больше.", double = 0.12, good = true },
  learner   = { name = "Всё на лету",      desc = "Растёт вдвое быстрее.", xp = 2, good = true },
  seller    = { name = "Торговая жилка",   desc = "Продаёт на 12% дороже.", sell = 1.12, good = true },
  cheerful  = { name = "Неунывание",       desc = "Настроение почти не падает.", mood = 0.3, good = true },
  modest    = { name = "Скромность",       desc = "Просит меньше денег.", salary = 0.82, good = true },
  sleepy    = { name = "Сонливость",       desc = "Устаёт на 35% быстрее.", drain = 1.35 },
  slow      = { name = "Неторопливость",   desc = "Ходит на 20% медленнее.", walk = 0.8 },
  clumsy    = { name = "Неуклюжесть",      desc = "Иногда портит работу.", fail = 0.08 },
  moody     = { name = "Обидчивость",      desc = "Настроение падает вдвое быстрее.", mood = 2.0 },
  greedy    = { name = "Меркантильность",  desc = "Чаще просит прибавку.", raise = 2, salary = 1.12 },
  gossip    = { name = "Болтливость",      desc = "Отвлекает соседей: этажу минус 4% скорости.", aura = -0.04 },
  anxious   = { name = "Тревожность",      desc = "Шум мешает вдвое сильнее.", noise = 2 },
}
D.traitOrder = { "diligent", "quick", "focused", "friendly", "lucky", "learner", "seller", "cheerful", "modest",
                 "sleepy", "slow", "clumsy", "moody", "greedy", "gossip", "anxious" }

-- ---------------- развитие фирмы ----------------
D.upgradeOrder = { "brand", "tools", "shoes", "chairs", "training", "ads", "hr" }
D.upgrades = {
  brand    = { name = "Узнаваемый бренд",  desc = "Все товары дороже на 6%.",          cost = 1500, grow = 2.0, max = 10 },
  tools    = { name = "Хорошие программы", desc = "Вся работа быстрее на 6%.",         cost = 1800, grow = 2.1, max = 10 },
  shoes    = { name = "Удобная обувь",     desc = "Все ходят быстрее на 8%.",          cost = 700,  grow = 2.0, max = 6 },
  chairs   = { name = "Дорогие кресла",    desc = "Энергия тратится на 8% медленнее.", cost = 900,  grow = 2.0, max = 8 },
  training = { name = "Курсы",             desc = "Сотрудники растут на 30% быстрее.", cost = 1200, grow = 2.1, max = 6 },
  ads      = { name = "Реклама",           desc = "Рынок берёт на 20% больше товара.", cost = 1600, grow = 1.9, max = 10 },
  hr       = { name = "Имя работодателя",  desc = "Приходят кандидаты посильнее.",     cost = 1300, grow = 2.4, max = 5 },
}

-- ---------------- цели ----------------
D.goals = {
  { text = "Открой «Стройку» и поставь стол менеджера", stat = "item_phone", need = 1, reward = 100 },
  { text = "Нажми «Найм» и проведи собеседование", stat = "hired", need = 1, reward = 100 },
  { text = "Выбери сотрудника и нарисуй ему путь", stat = "paths", need = 1, reward = 100 },
  { text = "Продай первый договор: телефон, оформление, продажи", stat = "sold_contract", need = 1, reward = 150 },
  { text = "Заработай $1 500", stat = "earned", need = 1500, reward = 300 },
  { text = "Возьми в команду 3 человек", stat = "workers", need = 3, reward = 400 },
  { text = "Дорасти до 2-го уровня фирмы", stat = "level", need = 2, reward = 600 },
  { text = "Выполни заказ клиента", stat = "orders", need = 1, reward = 700 },
  { text = "Расширь офис", stat = "size", need = 2, reward = 900 },
  { text = "Сделай 5 сайтов", stat = "made_site", need = 5, reward = 1500 },
  { text = "Дорасти до 3-го уровня фирмы", stat = "level", need = 3, reward = 2000 },
  { text = "Набери 10 подписчиков", stat = "subs", need = 10, reward = 3000 },
  { text = "Открой второй этаж", stat = "floors", need = 2, reward = 4000 },
  { text = "Выпусти 5 приложений", stat = "made_app", need = 5, reward = 6000 },
  { text = "Дорасти до 4-го уровня фирмы", stat = "level", need = 4, reward = 8000 },
  { text = "Выпусти игру", stat = "made_game", need = 1, reward = 15000 },
  { text = "Стань корпорацией: 5-й уровень", stat = "level", need = 5, reward = 30000 },
  { text = "Заработай $1 000 000", stat = "earned", need = 1000000, reward = 100000 },
}

return D
