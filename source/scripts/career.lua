-- Карьера: пять глав по классам машин (D → S), в каждой семь заездов и босс. Сюжет — в репликах перед заездом и после победы.
-- Победа над боссом дарит его машину. Для заездов главы нужна машина её класса (покупается в автосалоне на заработанное).
local C = {}

C.PEOPLE = {
  mentor = {name = "Дед Матвей", role = "механик, твой наставник", portrait = "res://tex/ui/portrait_mentor.png", col = Color(1.0, 0.68, 0.32, 1)},
  shnur  = {name = "Шнур", role = "король дворовых заездов", portrait = "res://tex/ui/portrait_shnur.png", col = Color(0.45, 0.9, 0.45, 1)},
  fox    = {name = "Лиса", role = "королева ночного города", portrait = "res://tex/ui/portrait_fox.png", col = Color(1.0, 0.45, 0.2, 1)},
  prof   = {name = "Профессор", role = "инженер, хозяин перевалов", portrait = "res://tex/ui/portrait_prof.png", col = Color(0.35, 0.7, 1.0, 1)},
  wolf   = {name = "Братья Вольф", role = "чемпионы кольцевых гонок", portrait = "res://tex/ui/portrait_wolf.png", col = Color(0.72, 0.5, 1.0, 1)},
  baron  = {name = "Барон", role = "хозяин Лиги Велокс", portrait = "res://tex/ui/portrait_baron.png", col = Color(1.0, 0.25, 0.22, 1)},
}

-- заезды: type = race (нужно место не ниже need), duel (один на один), sprint (один круг), boss.
-- В каждой главе восемь заездов: семь и босс. За места 1–3 — нашивка (золото, серебро, бронза), её можно улучшить повторным заездом.
C.CHAPTERS = {
  { id = "yard", name = "Двор", cls = "D", boss = "shnur",
    intro = {{"mentor", "Ну что, внучок, гараж мой — машина твоя. «Комар» старый, но честный. Говорят, в нашем районе гоняет некий Шнур — никого к себе не подпускает."},
             {"mentor", "Покажи себя в семи заездах — и он сам тебя найдёт. За каждое место на подиуме дают нашивку — собирай их."}},
    events = {
      {id = "y1", type = "race", track = "autumn", laps = 2, bots = 4, need = 3, reward = 6000, title = "Первый выезд",
       text = {{"mentor", "Осенний лес — дорога мягкая, без подвохов. Не гонись за первым местом, просто доедь в тройке."}}},
      {id = "y2", type = "duel", track = "lakes", laps = 2, bots = 1, need = 1, reward = 7000, title = "Дуэль у озера",
       text = {{"shnur", "Это ты, что ли, новенький на ведре с болтами? Мой брат тебя у озера сделает, даже не напрягаясь."}}},
      {id = "y3", type = "sprint", track = "jungle", laps = 1, bots = 4, need = 2, reward = 8000, title = "Тропа в джунглях",
       text = {{"mentor", "Джунгли: узко, сыро, на гребнях машина взлетает. Перед вершиной отпусти газ — приземляйся прямо."}}},
      {id = "y4", type = "race", track = "frozen", laps = 2, bots = 5, need = 2, reward = 9000, title = "Лёд и сталь", weather = "snow",
       text = {{"mentor", "Ледяная долина, снег. Тормози заранее, газ — плавно. На льду выигрывает терпеливый."}}},
      {id = "y5", type = "race", track = "miami", laps = 2, bots = 5, need = 3, reward = 10000, title = "Пляжный бульвар",
       text = {{"shnur", "Мои ребята катаются по пляжному бульвару каждый вечер. Покажи им, что умеешь не только в лесу."}}},
      {id = "y6", type = "duel", track = "pines", laps = 2, bots = 1, need = 1, reward = 11000, title = "Гиря в бору",
       text = {{"shnur", "Гиря — мой правый борт. Тяжёлый, но злой. В сосновом бору он тебя к деревьям прижмёт."}}},
      {id = "y7", type = "race", track = "dunes", laps = 2, bots = 5, need = 2, reward = 12000, title = "Песчаная разминка",
       text = {{"mentor", "Длинные дуги в дюнах — здесь видно, кто держит газ до конца. Последняя проверка перед Шнуром."}}},
      {id = "y_boss", type = "boss", track = "autumn", laps = 3, bots = 3, need = 1, reward = 20000, title = "Босс: Шнур",
       boss_car = "scatto", boss_skill = 1.02, crew = {"Хвост", "Гиря", "Малой"}, crew_cars = {"komar", "trophy", "scatto"},
       text = {{"shnur", "Ладно, ты быстрый. Но лес — мой. Три круга, без поблажек. Проиграешь — забудь дорогу во двор."},
               {"mentor", "Он быстрый на прямых, но в поворотах торопится. Дави его там."}},
       win = {{"shnur", "...Ладно. Держи ключи от моей «Скатто» — честно выиграл. Только учти: в городе тебя Лиса так просто не пустит."},
              {"mentor", "Вот это я понимаю! Купи себе машину класса C — в городе на «Комаре» делать нечего."}}},
    } },
  { id = "city", name = "Город", cls = "C", boss = "fox",
    intro = {{"mentor", "Города живут по своим правилам. Лиса собирает лучших водителей от ночного мегаполиса до холмов у залива — и обыгрывает каждого. Нужна машина класса C."}},
    events = {
      {id = "c1", type = "race", track = "neon", laps = 2, bots = 5, need = 3, reward = 14000, title = "Неоновая ночь",
       text = {{"fox", "Новое лицо? Город не прощает ошибок. Посмотрим, как ты держишь траекторию между стенами."}}},
      {id = "c2", type = "sprint", track = "port", laps = 1, bots = 4, need = 2, reward = 15000, title = "Спринт по порту",
       text = {{"mentor", "Порт на закате — один круг, зато какой. Ящики и бочки разлетаются, но машину собьют с траектории."}}},
      {id = "c3", type = "race", track = "sf", laps = 2, bots = 5, need = 3, reward = 16000, title = "Холмы у залива",
       text = {{"fox", "Сан-Франциско — мой второй дом. На перекрёстках машина взлетает: кто боится прыжков, тот проигрывает."}}},
      {id = "c4", type = "duel", track = "coast", laps = 2, bots = 1, need = 1, reward = 18000, title = "Побережье",
       text = {{"fox", "Мой ученик ждёт тебя на побережье. Обгонишь его — поговорим всерьёз."}}},
      {id = "c5", type = "race", track = "miami", laps = 2, bots = 5, need = 2, reward = 20000, title = "Закат в Майами",
       text = {{"mentor", "Широкий бульвар, пальмы и розовое небо. Не засматривайся — здесь обгоняют на каждой прямой."}}},
      {id = "c6", type = "sprint", track = "sf", laps = 1, bots = 4, need = 1, reward = 22000, title = "Мокрые холмы", weather = "rain",
       text = {{"fox", "Дождь на холмах. После прыжка мокрый асфальт не держит. Только победа — иначе домой."}}},
      {id = "c7", type = "race", track = "neon", laps = 2, bots = 5, need = 2, reward = 24000, title = "Ливень над городом", weather = "rain",
       text = {{"mentor", "Лиса смотрит. Финишируй вторым или выше — и она выйдет сама."}}},
      {id = "c_boss", type = "boss", track = "neon", laps = 3, bots = 3, need = 1, reward = 40000, title = "Босс: Лиса",
       boss_car = "kaminari32", boss_skill = 1.03, crew = {"Искра", "Тень", "Рыжий"}, crew_cars = {"ostwind30", "meridian", "ostwind30"},
       text = {{"fox", "Ты всё-таки дошёл. Неоновый город, три круга. Здесь я знаю каждый поворот — а ты?"}},
       win = {{"fox", "Хм. Красиво прошёл. Забирай мой «Каминари» — он заслужил хозяина получше меня."},
              {"fox", "И вот совет: Профессор ждёт тебя в горах. Он считает каждую тысячную. Не дай ему себя пересчитать."}}},
    } },
  { id = "hills", name = "Горы", cls = "B", boss = "prof",
    intro = {{"mentor", "Горы и дикие леса — это уже не дворовые покатушки. Профессор сам строит машины и всё просчитывает. Нужен класс B."}},
    events = {
      {id = "h1", type = "race", track = "pines", laps = 2, bots = 5, need = 3, reward = 26000, title = "Сосновый бор",
       text = {{"prof", "Добро пожаловать. Сосновый бор: перепады высоты, слепые вершины. Слушайте машину, а не адреналин."}}},
      {id = "h2", type = "race", track = "canyon", laps = 2, bots = 5, need = 2, reward = 28000, title = "Красный каньон",
       text = {{"mentor", "Каньон длинный и быстрый. Шины береги — к концу круга они устают."}}},
      {id = "h3", type = "duel", track = "alpine", laps = 2, bots = 1, need = 1, reward = 30000, title = "Дуэль на перевале", weather = "fog",
       text = {{"prof", "Туман на перевале — отличный тест. Мой ассистент проедет идеально по расчёту. А вы?"}}},
      {id = "h4", type = "race", track = "jungle", laps = 2, bots = 5, need = 2, reward = 32000, title = "Сезон дождей", weather = "rain",
       text = {{"prof", "Тропический ливень, грязь на обочинах, руины у дороги. Сцепление падает на треть — пересчитайте тормозные точки."}}},
      {id = "h5", type = "sprint", track = "lakes", laps = 1, bots = 4, need = 1, reward = 34000, title = "Круг у озера",
       text = {{"mentor", "Один круг, только победа. Профессор проверяет, умеешь ли ты атаковать с первого поворота."}}},
      {id = "h6", type = "race", track = "frozen", laps = 2, bots = 5, need = 2, reward = 36000, title = "Белая долина", weather = "snow",
       text = {{"prof", "Снег и лёд. Моя модель говорит, что вы сорвётесь в третьем повороте. Опровергните."}}},
      {id = "h7", type = "duel", track = "sf", laps = 2, bots = 1, need = 1, reward = 40000, title = "Прыжок через холм",
       text = {{"prof", "Аэродинамика в полёте — моя любимая тема. Мой Доцент знает идеальную точку отрыва на каждом перекрёстке."}}},
      {id = "h_boss", type = "boss", track = "alpine", laps = 3, bots = 3, need = 1, reward = 70000, title = "Босс: Профессор",
       boss_car = "kaminari34", boss_skill = 1.04, crew = {"Ассистент", "Лаборант", "Доцент"}, crew_cars = {"rotor7", "ostwind36", "ritter"},
       text = {{"prof", "По моим расчётам, вероятность вашей победы — одиннадцать процентов. Проверим?"}},
       win = {{"prof", "Ошибка в модели... Интересно. «Каминари» ваш — я построю новую."},
              {"prof", "Братья Вольф на кольце не считают — они просто едут на пределе. Готовьте машину класса A."}}},
    } },
  { id = "ring", name = "Трек", cls = "A", boss = "wolf",
    intro = {{"mentor", "Кольцо и скоростные трассы — дом братьев Вольф. Они вдвоём держат весь пелотон. Без машины класса A туда не суйся."}},
    events = {
      {id = "r1", type = "race", track = "gp", laps = 3, bots = 6, need = 3, reward = 50000, title = "Гран-при «Велокс»",
       text = {{"wolf", "Первый раз на кольце? Тормозные точки здесь важнее мощности. Не мешайся под колёсами."}}},
      {id = "r2", type = "race", track = "dunes", laps = 2, bots = 6, need = 2, reward = 54000, title = "Песчаные дюны",
       text = {{"mentor", "В дюнах огромные скорости и длинные дуги. Держи машину ровно — песок на обочине не держит."}}},
      {id = "r3", type = "duel", track = "coast", laps = 3, bots = 1, need = 1, reward = 58000, title = "Вольф-младший", weather = "rain",
       text = {{"wolf", "Младший хочет реванша за брата. Дождь, побережье, три круга. Удачи — она понадобится."}}},
      {id = "r4", type = "race", track = "miami", laps = 3, bots = 6, need = 2, reward = 62000, title = "Океанский бульвар",
       text = {{"wolf", "Майами — наш летний этап. Здесь сто восемьдесят на прямых — норма. Покажи, что держишь темп."}}},
      {id = "r5", type = "sprint", track = "canyon", laps = 1, bots = 5, need = 1, reward = 66000, title = "Спринт каньона",
       text = {{"mentor", "Один круг по каньону — только победа. Братья смотрят записи каждого твоего заезда."}}},
      {id = "r6", type = "race", track = "sf", laps = 3, bots = 6, need = 2, reward = 70000, title = "Большие прыжки",
       text = {{"wolf", "На кольце мы ездим по земле. Здесь — по воздуху. Посмотрим, как ты приземляешься на трёхсот."}}},
      {id = "r7", type = "duel", track = "jungle", laps = 2, bots = 1, need = 1, reward = 75000, title = "Ганс в джунглях", weather = "fog",
       text = {{"wolf", "Ганс — наш запасной пилот. Туман в джунглях, видно на сорок метров. Он знает дорогу наизусть."}}},
      {id = "r_boss", type = "boss", track = "gp", laps = 4, bots = 4, need = 1, reward = 120000, title = "Босс: братья Вольф",
       boss_car = "rosso40", boss_skill = 1.05, crew = {"Вольф-младший", "Механик Курт", "Ганс", "Стефан"}, crew_cars = {"vento", "rosso59", "strada", "kaze"},
       text = {{"wolf", "Четыре круга на Гран-при. Мы едем парой — пробиться сквозь нас ещё никому не удалось."}},
       win = {{"wolf", "...Первый раз кто-то прошёл между нами. Забирай «Россо» — заслужил."},
              {"wolf", "Барон уже знает о тебе. Он не любит проигрывать. Нужна машина класса S — и вся твоя смелость."}}},
    } },
  { id = "final", name = "Лига Велокс", cls = "S", boss = "baron",
    intro = {{"baron", "Так вот кто разогнал мою Лигу. Ты заработал право выйти против меня. Но сначала — докажи, что это не случайность."},
             {"mentor", "Барон держит Лигу десять лет. Нужен класс S. Я в тебя верю, внучок."}},
    events = {
      {id = "f1", type = "race", track = "canyon", laps = 3, bots = 6, need = 2, reward = 90000, title = "Каньон чемпионов",
       text = {{"baron", "Лучшие гонщики Лиги. Финишируй вторым или выше — иначе разговора не будет."}}},
      {id = "f2", type = "race", track = "port", laps = 3, bots = 6, need = 1, reward = 100000, title = "Ночной порт", weather = "storm",
       text = {{"mentor", "Гроза над портом. Видимость плохая, асфальт мокрый — но и соперникам не легче. Только победа."}}},
      {id = "f3", type = "duel", track = "alpine", laps = 3, bots = 1, need = 1, reward = 110000, title = "Правая рука Барона",
       text = {{"baron", "Мой лучший пилот ждёт на перевале. Обгонишь его — продолжим."}}},
      {id = "f4", type = "race", track = "miami", laps = 3, bots = 6, need = 1, reward = 120000, title = "Гран-при Майами",
       text = {{"baron", "Мой пляжный этап: телекамеры, зрители, лучшие машины Лиги. Здесь второе место — это поражение."}}},
      {id = "f5", type = "race", track = "jungle", laps = 3, bots = 6, need = 2, reward = 130000, title = "Гроза в джунглях", weather = "storm",
       text = {{"mentor", "Гроза в джунглях — молнии, ливень, руины у самой дороги. Держись середины и не прыгай вслепую."}}},
      {id = "f6", type = "sprint", track = "sf", laps = 1, bots = 6, need = 1, reward = 140000, title = "Полёт над заливом",
       text = {{"baron", "Один круг по холмам, шесть лучших пилотов Лиги. Тот, кто приземлится первым, — получит вызов."}}},
      {id = "f7", type = "race", track = "neon", laps = 3, bots = 6, need = 1, reward = 150000, title = "Ночь перед финалом", weather = "rain",
       text = {{"fox", "Барон позвал и меня. Без обид — сегодня я еду за него. Покажи всё, чему научился в моём городе."}}},
      {id = "f_boss", type = "boss", track = "gp", laps = 5, bots = 5, need = 1, reward = 300000, title = "Финал: Барон",
       boss_car = "toro", boss_skill = 1.07, crew = {"Шнур", "Лиса", "Профессор", "Вольф-старший", "Вольф-младший"},
       crew_cars = {"goblin", "fulmine", "goblin", "fulmine", "formula"},
       text = {{"baron", "Пять кругов. Здесь все, кого ты обыграл, — я дал им лучшие машины Лиги. Посмотрим, кто сильнее на моей трассе."},
               {"mentor", "Это последний заезд. Дыши ровно. Всё, чему ты научился, — сейчас."}},
       win = {{"baron", "...Невероятно. Лига твоя — и «Торо» тоже. Я подожду реванша."},
              {"mentor", "Я знал. С самого первого дня на ржавом «Комаре» — знал. Ты — чемпион Лиги Велокс!"}}},
    } },
}

C.TYPE_NAME = {race = "ГОНКА", duel = "ДУЭЛЬ", sprint = "СПРИНТ", boss = "БОСС"}
C.CLS_ORDER = {D = 1, C = 2, B = 3, A = 4, S = 5}

-- игра легче: в гонках и спринтах с пятью и больше соперниками зачёт — до 3-го места, с меньшим числом — до 2-го
for _, ch in ipairs(C.CHAPTERS) do for _, e in ipairs(ch.events) do
  if e.type == "race" or e.type == "sprint" then e.need = math.max(e.need, e.bots >= 5 and 3 or 2) end
end end

C.MEDAL = {"ЗОЛОТАЯ", "СЕРЕБРЯНАЯ", "БРОНЗОВАЯ"}
C.MEDAL_COL = {Color(1.0, 0.8, 0.22, 1), Color(0.82, 0.86, 0.92, 1), Color(0.86, 0.52, 0.28, 1)}
function C.patch_tex(id) return "res://tex/patches/" .. id .. ".png" end
-- нашивка заезда: лучшее место 1–3 (nil — нет)
function C.patch(S, id) return C.state(S).patches[id] end
-- выдать нашивку за место; true — новая или лучше прежней
function C.award(S, id, place)
  if place > 3 then return false end
  local st = C.state(S); local old = st.patches[id]
  if old and old <= place then return false end
  st.patches[id] = place; return true
end
function C.patch_count(S)
  local n, g, total = 0, 0, 0
  for _, ch in ipairs(C.CHAPTERS) do for _, e in ipairs(ch.events) do total = total + 1; local p = C.patch(S, e.id); if p then n = n + 1; if p == 1 then g = g + 1 end end end end
  return n, g, total
end

-- поиск заезда по id
function C.find(id)
  for ci, ch in ipairs(C.CHAPTERS) do for ei, e in ipairs(ch.events) do if e.id == id then return e, ch, ci, ei end end end
end
function C.state(S) S.data.career = S.data.career or {done = {}, seen = {}}; local st = S.data.career; st.patches = st.patches or {}
  -- старое сохранение (по 4 заезда в главе): пройденный босс главы засчитывает и новые заезды до него
  if not st.v8 then st.v8 = true
    for _, ch in ipairs(C.CHAPTERS) do if st.done[ch.events[#ch.events].id] then for _, e in ipairs(ch.events) do st.done[e.id] = true end end end
  end
  return st end
function C.done(S, id) return C.state(S).done[id] == true end
-- глава открыта, если пройден босс предыдущей
function C.chapter_open(S, ci) if ci == 1 then return true end local prev = C.CHAPTERS[ci - 1]; return C.done(S, prev.events[#prev.events].id) end
-- заезд открыт: глава открыта и пройдены предыдущие (босс — после всех семи)
function C.event_open(S, ci, ei)
  if not C.chapter_open(S, ci) then return false end
  if ei == 1 then return true end
  return C.done(S, C.CHAPTERS[ci].events[ei - 1].id)
end
function C.progress(S)
  local n, total = 0, 0
  for _, ch in ipairs(C.CHAPTERS) do for _, e in ipairs(ch.events) do total = total + 1; if C.done(S, e.id) then n = n + 1 end end end
  return n, total
end
-- текущая глава (первая с непройденным боссом) и следующий заезд
function C.current(S)
  for ci, ch in ipairs(C.CHAPTERS) do
    for ei, e in ipairs(ch.events) do if not C.done(S, e.id) then return ci, ei end end
  end
  return #C.CHAPTERS, #C.CHAPTERS[#C.CHAPTERS].events
end
-- годится ли машина для главы: класс главы
function C.car_ok(S, ch, car_id) local c = S.cat.car_by_id[car_id]; return c and c.cls == ch.cls end

-- соперники заезда для race.lua: имена, машины, мастерство
function C.opponents(S, e, ch)
  local CAT = S.cat; local list = {}
  -- в обычных заездах соперники на машинах класса не дороже вашей (честно); у босса — своя машина
  local mine = CAT.car_by_id[S.data.car]; local cap = (mine and mine.cls == ch.cls) and mine.price or 0
  local same = {}; local cheapest
  for _, c in ipairs(CAT.cars) do if c.cls == ch.cls then
    if not cheapest or c.price < cheapest.price then cheapest = c end
    if c.price <= cap then same[#same + 1] = c.id end
  end end
  if #same == 0 then same[1] = cheapest.id end
  -- соперники — просто «Гонщик 1», «Гонщик 2»…; босс — под своим именем. Боты мягче, чем раньше (игра легче)
  if e.type == "boss" then
    local B = C.PEOPLE[ch.boss]
    list[1] = {name = B.name, car = e.boss_car, skill = e.boss_skill * 0.93, boss = true}
    for i = 1, e.bots - 1 do list[#list + 1] = {name = "Гонщик " .. i, car = (e.crew_cars and e.crew_cars[i]) or same[(i % #same) + 1], skill = 0.87 + 0.01 * i} end
  else
    local base = ({race = 0.88, duel = 0.9, sprint = 0.89})[e.type] or 0.88
    base = base + 0.006 * (C.CLS_ORDER[ch.cls] - 1)
    for i = 1, e.bots do list[i] = {name = "Гонщик " .. i, car = same[((i + #e.id) % #same) + 1], skill = base + (math.random() - 0.5) * 0.03} end
  end
  return list
end

return C
