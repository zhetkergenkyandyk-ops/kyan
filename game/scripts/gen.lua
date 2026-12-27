-- Процедурная генерация: кандидаты (внешность, биография, резюме, ответы на собеседовании),
-- компании-заказчики. Без функций движка — можно проверять обычным Lua.
local D = require("scripts/data")
local G = {}

local rnd, floor, max, min = math.random, math.floor, math.max, math.min
local function pick(t) return t[rnd(#t)] end
local function chance(p) return rnd() < p end
local function clamp(x, a, b) return max(a, min(b, x)) end
local function gauss(mean, dev) return mean + (rnd() + rnd() + rnd() - 1.5) * dev end
local function shuffled(t)
  local r = {}
  for i = 1, #t do r[i] = t[i] end
  for i = #r, 2, -1 do local j = rnd(i); r[i], r[j] = r[j], r[i] end
  return r
end
-- "{ушёл|ушла}" -> форма по полу
function G.g(text, sex) return (text:gsub("{([^{}|]*)|([^{}|]*)}", function(m, f) return sex == "f" and f or m end)) end

-- ====================================================================== внешность
G.skins = { "#f6d3bd", "#efc4a3", "#e6b290", "#d79d77", "#bd825c", "#9a6444", "#74472f" }
G.hairColors = { "#201a19", "#33241d", "#4d3022", "#6b4228", "#8a5a30", "#b98a45", "#d6b06a", "#a34a28" }
G.grayHair = { "#8d8d90", "#aeadac", "#cfccc7" }
G.topColors = { "#f4f5f2", "#dce7f3", "#b9d0e8", "#8fb0cf", "#cfe3d4", "#9dbfa4", "#f1d9d6", "#d99b9b", "#e8dcf2",
                "#b7a0cc", "#f3e4b8", "#d9b56a", "#9c4a3c", "#6f86a8", "#5c7d72", "#8b5f6d", "#d8d8d8", "#7f8892" }
G.outerColors = { "#3d4654", "#56616f", "#2f3a52", "#5a4a42", "#4f6b52", "#7a3f52", "#8a6a4a", "#2c2c30", "#7d7f86" }
G.bottomColors = { "#2f333d", "#3a3f4a", "#2f3a52", "#4a4038", "#6b6a66", "#8a7a62", "#23262c" }
G.shoeColors = { "#2a2422", "#4a3022", "#6b4a32", "#e4e0d8", "#3a3d45", "#7a3038" }
G.tieColors = { "#35507a", "#8a2f34", "#2f6b5a", "#6a3f7a", "#c08a2a", "#33363f", "#b0563a" }

local HAIR_M = { "crop", "crop", "side", "side", "buzz", "quiff", "sweep", "messy", "curly", "afro", "none", "long", "bun" }
local HAIR_F = { "bob", "bob", "long", "long", "wavy", "wavy", "bun", "ponytail", "ponytail", "pigtails", "curly", "afro", "side", "messy" }

function G.look(sex, age)
  local L = { sex = sex, head = rnd(0, 2), skin = pick(G.skins), brows = rnd(0, 2) }
  local faces = sex == "f" and { 0, 1, 2, 3, 3, 3, 4 } or { 0, 0, 1, 1, 2, 4, 5 }
  L.face = pick(faces)
  L.hair = pick(sex == "f" and HAIR_F or HAIR_M)
  if L.hair == "none" and age < 30 then L.hair = "crop" end
  L.hairColor = pick(G.hairColors)
  if age > 48 and chance((age - 45) / 16) then L.hairColor = pick(G.grayHair) end
  if sex == "m" and chance(age > 30 and 0.34 or 0.14) then L.beard = pick({ "full", "goatee", "mustache" }) end
  if chance(0.24 + (age > 45 and 0.18 or 0)) then L.glasses = pick({ "round", "square", "half" }) end
  if age < 32 and chance(0.07) then L.headphones = true end

  L.top = chance(0.78) and "shirt" or "tee"
  L.pattern = chance(0.34) and pick({ "stripes", "check", "dots" }) or nil
  L.topColor = pick(G.topColors)
  L.collarColor = chance(0.75) and "#f7f6f1" or L.topColor
  if L.top == "shirt" and chance(sex == "m" and 0.45 or 0.08) then
    L.tie = chance(0.82) and "tie" or "bowtie"
    L.tieColor = pick(G.tieColors)
  end
  if chance(0.34) then
    L.outer = (L.top == "tee" or chance(0.35)) and "vest" or "jacket"
    L.outerColor = pick(G.outerColors)
  end
  L.skirt = sex == "f" and chance(0.45) or false
  L.bottomColor = pick(G.bottomColors)
  L.shoeColor = pick(G.shoeColors)
  L.build = floor((0.92 + rnd() * 0.16) * 100) / 100
  L.height = floor((0.93 + rnd() * 0.12 + (sex == "m" and 0.02 or -0.01)) * 100) / 100
  return L
end

-- список деталей: { модель, цвет или nil, слой фото или nil, картинка фото }
function G.parts(L)
  local s, out = L.sex, {}
  local function add(model, color, order, photo) out[#out + 1] = { model = model, color = color, order = order, photo = photo } end
  add("head" .. L.head, L.skin, 1, "head" .. L.head)
  local top = (L.top == "tee" and "tee_" or "shirt_") .. s
  add(top, L.topColor, 2, top .. (L.pattern and ("_" .. L.pattern) or ""))
  out[#out].pattern = L.pattern
  if L.top == "tee" then add("arms_" .. s, L.skin)
  else
    add("collar_" .. s, L.collarColor, 3, "collar_" .. s)
    if L.outer ~= "jacket" then add("cuffs_" .. s, L.collarColor) end
  end
  if L.tie then add(L.tie .. "_" .. s, L.tieColor, 4, L.tie .. "_" .. s) end
  if L.outer then add(L.outer .. "_" .. s, L.outerColor, 5, L.outer .. "_" .. s) end
  add("face" .. L.face, nil, 6, "face" .. L.face)
  add("brows" .. L.brows, L.hairColor, 7, "brows" .. L.brows)
  if L.beard then add("beard_" .. L.beard, L.hairColor, 8, "beard_" .. L.beard) end
  if L.glasses then add("glasses_" .. L.glasses, nil, 9, "glasses_" .. L.glasses) end
  if L.hair ~= "none" then add("hair_" .. L.hair, L.hairColor, 10, "hair_" .. L.hair) end
  if L.headphones then add("headphones") end
  if L.skirt then
    add("skirt", L.bottomColor)
    add("legs", L.skin)
  else
    add("pants_" .. s, L.bottomColor)
    add("belt_" .. s)
  end
  add("shoes", L.shoeColor)
  return out
end

-- ====================================================================== имена и биография
local NAMES_M = { "Алихан", "Данияр", "Ерлан", "Нурсултан", "Арман", "Тимур", "Санжар", "Бауыржан", "Асхат", "Руслан",
  "Мирас", "Алибек", "Дамир", "Ильяс", "Максим", "Артём", "Иван", "Кирилл", "Никита", "Олег", "Сергей", "Павел",
  "Егор", "Марат", "Азамат", "Рустам", "Глеб", "Роман", "Вадим", "Жандос", "Ернар", "Михаил", "Антон", "Фарид" }
local NAMES_F = { "Айгерим", "Дана", "Мадина", "Асель", "Жанна", "Динара", "Гульнара", "Камила", "Аружан", "Томирис",
  "Сабина", "Алия", "Нургуль", "Инкар", "Анна", "Мария", "Екатерина", "Ольга", "Полина", "Дарья", "Вероника", "Елена",
  "Юлия", "Алина", "Светлана", "Ксения", "Назерке", "Айдана", "Лаура", "Эльмира", "Виктория", "Зарина", "Милана", "Ирина" }
local SURNAMES = { "Ахметов", "Нурланов", "Сейтказиев", "Оспанов", "Жумабаев", "Калиев", "Мукашев", "Абенов", "Тулегенов",
  "Иванов", "Петров", "Смирнов", "Ким", "Цой", "Шевченко", "Кузнецов", "Попов", "Соколов", "Ибрагимов", "Каримов",
  "Байжанов", "Есенов", "Морозов", "Волков", "Султанов", "Досымов", "Рахимов", "Лебедев", "Новиков", "Орлов" }
local function surname(base, sex)
  if sex == "f" and (base:sub(-4) == "ов" or base:sub(-4) == "ев" or base:sub(-4) == "ин") then return base .. "а" end
  return base
end
local DISTRICTS = { "Алмалинский", "Бостандыкский", "Медеуский", "Ауэзовский", "Алатауский", "Жетысуский", "Турксибский", "Наурызбайский" }
local SCHOOLS = { "КазНУ, факультет всего понемногу", "Колледж связи №7", "Институт прикладной вежливости",
  "Политех, заочно", "Курсы «Офис за две недели»", "Университет КИМЭП", "Художественное училище",
  "Школа жизни и YouTube", "Торгово-экономический колледж", "Институт точных наук" }

local FIRM_A = { "Алатау", "Медео", "Тулпар", "Арман", "Самал", "Нур", "Сункар", "Жетысу", "Апорт", "Кок-Тобе", "Степной",
  "Тянь-Шань", "Барыс", "Алтын", "Южный", "Шёлковый" }
local FIRM_B = { "Софт", "Маркет", "Трейд", "Кофе", "Строй", "Тур", "Фарм", "Сервис", "Лаб", "Медиа", "Логистик", "Молоко", "Мебель", "Банк" }
function G.company() return "«" .. pick(FIRM_A) .. " " .. pick(FIRM_B) .. "»" end

local TITLES = {
  talk  = { "менеджер по продажам", "оператор колл-центра", "администратор кафе", "консультант в салоне связи", "ведущий праздников" },
  tidy  = { "делопроизводитель", "кладовщик", "помощник бухгалтера", "архивариус", "тестировщик" },
  brain = { "младший программист", "системный администратор", "аналитик", "репетитор по математике", "инженер поддержки" },
  art   = { "дизайнер листовок", "фотограф", "оформитель витрин", "монтажёр роликов", "иллюстратор" },
  none  = { "курьер", "бариста", "промоутер", "вахтёр", "стажёр" },
}
local ACHIEVE = {
  talk  = { "поднял{|а} продажи на треть", "уговорил{|а} самого сложного клиента", "отвечал{|а} на 90 звонков в день" },
  tidy  = { "навел{|а} порядок в архиве за три года", "не потерял{|а} ни одного документа", "нашл{ёл|а} ошибку на миллион тенге" },
  brain = { "автоматизировал{|а} отчёты", "починил{|а} сервер в новогоднюю ночь", "написал{|а} бота для заказа обедов" },
  art   = { "нарисовал{|а} логотип, который все узнают", "оформил{|а} витрину, у которой фотографировались", "смонтировал{|а} вирусный ролик" },
  none  = { "ни разу не опоздал{|а} (почти)", "стал{|а} любимцем коллектива", "выучил{|а} меню наизусть" },
}
local HOBBIES = { "катается на велосипеде в горы", "печёт баурсаки по выходным", "собирает конструкторы", "играет в тогызкумалак",
  "смотрит по три сериала сразу", "выращивает кактусы", "играет на домбре", "бегает по утрам", "клеит модели самолётов",
  "участвует в квизах", "ходит на танцы", "рыбачит на Капчагае", "рисует комиксы", "учит японский" }
local DREAMS = { "купить квартиру с видом на горы", "открыть свою пекарню", "стать начальником отдела", "объехать всю Азию",
  "накопить на машину", "сделать игру мечты", "научиться не откладывать дела", "перевезти родителей в город" }
local ABOUT = {
  cheerful  = { "Заряжаю коллектив, проверено!", "Люблю людей, кофе и понедельники.", "Со мной не скучно." },
  shy       = { "Тихо делаю своё дело.", "Не люблю быть в центре внимания.", "Лучше напишу, чем позвоню." },
  confident = { "Привык{|ла} быть лучш{им|ей}.", "Беру сложное и довожу до конца.", "Результат — мой второй язык." },
  nervous   = { "Очень стараюсь, правда.", "Перепроверяю всё по три раза.", "Надеюсь, вам понравится." },
  serious   = { "Ценю порядок и сроки.", "Без лишних слов: работаю.", "Пунктуальность обязательна." },
  funny     = { "Умею чинить принтер силой мысли.", "Мама говорит, что я талант.", "Готов{|а} работать за идею и печеньки." },
}
local TEMPER = { "cheerful", "shy", "confident", "nervous", "serious", "funny" }
G.temperNames = { cheerful = "бодрый настрой", shy = "стесняется", confident = "держится уверенно", nervous = "волнуется",
  serious = "серьёзный вид", funny = "шутит" }

-- ====================================================================== кандидат
-- level: уровень фирмы, hr: уровень улучшения «Имя работодателя»
function G.candidate(id, level, hr)
  local sex = chance(0.5) and "m" or "f"
  local age = floor(clamp(gauss(29, 14), 18, 60))
  local c = { id = id, sex = sex, age = age, name = pick(sex == "f" and NAMES_F or NAMES_M),
              surname = surname(pick(SURNAMES), sex), district = pick(DISTRICTS), temper = pick(TEMPER) }
  c.look = G.look(sex, age)

  local mean = 2.6 + (level - 1) * 0.55 + hr * 0.35
  local skills, main = {}, pick(D.skills)
  for _, k in ipairs(D.skills) do skills[k] = floor(clamp(gauss(mean, 3.2) + 0.5, 1, 10)) end
  skills[main] = floor(clamp(skills[main] + rnd(2, 4), 1, 10))
  c.skills, c.main = skills, main

  local order = shuffled(D.traitOrder)
  c.traits = { order[1] }
  if chance(0.55) then c.traits[2] = order[2] end

  -- в резюме приукрашивают
  local honesty = rnd()
  local claimed = {}
  for _, k in ipairs(D.skills) do
    local boost = 0
    if honesty < 0.65 and chance(0.55) then boost = rnd(1, honesty < 0.25 and 4 or 2) end
    claimed[k] = min(10, skills[k] + boost)
  end
  c.claimed = claimed

  c.school = pick(SCHOOLS)
  c.jobs = {}
  local years = max(0, age - 20)
  local n = years < 2 and 0 or years < 6 and rnd(1, 2) or rnd(2, 3)
  local y = 2026
  for i = 1, n do
    local kind = i == 1 and main or (chance(0.55) and main or "none")
    local len = rnd(1, max(1, floor(years / n)))
    c.jobs[i] = { title = pick(TITLES[kind]), firm = G.company(), from = y - len, to = y, did = G.g(pick(ACHIEVE[kind]), sex) }
    y = y - len
  end
  c.hobby = pick(HOBBIES)
  c.dream = pick(DREAMS)
  c.about = G.g(pick(ABOUT[c.temper]), sex)

  local sum = 0
  for _, k in ipairs(D.skills) do sum = sum + claimed[k] end
  local ask = 16 + sum * 1.7 + claimed[main] * 2.2
  for _, t in ipairs(c.traits) do ask = ask * (D.traits[t].salary or 1) end
  if c.temper == "confident" then ask = ask * 1.1 elseif c.temper == "shy" or c.temper == "nervous" then ask = ask * 0.92 end
  c.ask = floor(ask)
  c.min = floor(ask * (0.74 + rnd() * 0.18))
  c.known = {}      -- что выяснили на собеседовании: known.brain, known.trait1 …
  c.asked = {}      -- какие вопросы уже заданы
  c.patience = 3    -- сколько раз можно торговаться
  return c
end

-- ====================================================================== собеседование
G.QUESTIONS = {
  { id = "about",  text = "Расскажите о себе" },
  { id = "leave",  text = "Почему ушли с прошлой работы?" },
  { id = "logic",  text = "Решите задачку на логику", skill = "brain" },
  { id = "call",   text = "Продайте мне эту ручку", skill = "talk" },
  { id = "docs",   text = "Разберите эту стопку бумаг", skill = "tidy" },
  { id = "art",    text = "Набросайте нам логотип", skill = "art" },
  { id = "stress", text = "Что делаете, когда всё горит?" },
  { id = "money",  text = "Какую зарплату ждёте?" },
}
G.QUESTION_LIMIT = 4

local FILLER = {
  cheerful = { "О, отличный вопрос! ", "С удовольствием! ", "Ой, это я люблю. " },
  shy = { "Э-э… ", "Ну… ", "Можно я подумаю? Так вот… " },
  confident = { "Легко. ", "Смотрите. ", "Это моё. " },
  nervous = { "Ой, только не смейтесь. ", "Секунду, я волнуюсь… ", "Сейчас, сейчас… " },
  serious = { "Отвечаю по порядку. ", "Хорошо. ", "" },
  funny = { "Держитесь крепче. ", "Как говорил мой кот… ", "Так, где камера? " },
}
local SKILL_ANSWER = {
  logic = {
    low  = { "Тут надо… семь? Или вторник. Я выбираю вторник.", "Можно позвонить другу?", "Я решил{|а} не решать, чтобы не ошибиться." },
    mid  = { "Решение есть, но мне нужен листочек. Вот, почти сошлось.", "Ответ 12. Ну или 14, я проверю дома.", "Справил{ся|ась}, хоть и со второй попытки." },
    high = { "Ответ 17. И кстати, в условии ошибка, смотрите сюда.", "Готово за полминуты. Дать второй способ решения?", "Это же обычная индукция. Нарисовать доказательство?" } },
  call = {
    low  = { "Купите ручку… она… ну, ручка. Не хотите? Я так и думал{|а}.", "Вот. Ручка. Всё.", "А вы точно не хотите продать её мне?" },
    mid  = { "Хорошая ручка, пишет мягко. Возьмёте две — сделаю скидку.", "Вам же надо подписывать договоры? Вот этой и подпишете.", "Неплохая модель, синяя. Берите, пока есть." },
    high = { "Когда вы в последний раз теряли клиента, потому что нечем было записать номер? Вот. С вас две тысячи.", "Ручку не продаю. Продаю вашу подпись под контрактом года. Ручка в подарок.", "Пока вы думаете, ваш конкурент уже заказал коробку. Оформляем?" } },
  docs = {
    low  = { "Я сложил{|а} их по цвету. Красивые — наверх.", "Ой, они разлетелись. Зато теперь перемешаны равномерно!", "Это всё одна стопка, так и было задумано." },
    mid  = { "Разложил{|а} по датам. Два листа не поняла куда, положил{|а} сбоку.", "Договоры отдельно, счета отдельно. Почти.", "Порядок есть, скрепок бы ещё." },
    high = { "Готово: по датам, по клиентам, с закладками. Тут, кстати, не хватает подписи.", "Разложено и пронумеровано. Дубликат я отметил{|а} стикером.", "Пятьдесят листов за минуту. Составить опись?" } },
  art = {
    low  = { "Это кружок. В кружке кружок. Лаконично!", "У меня получилась картошка. Фирменная картошка.", "Я лучше словами опишу." },
    mid  = { "Горы и буква вашей фирмы. Просто, но читается.", "Два варианта: строгий и с котиком.", "Неплохо вышло, только цвет надо подобрать." },
    high = { "Держите: знак, цвета, и вот так он смотрится на кружке.", "Три концепции за минуту. Мне нравится вторая.", "Это не логотип, это будущий мерч. Смотрите." } },
}
local TRAIT_HINT = {
  diligent  = "Могу сидеть над задачей до вечера и не замечать времени.",
  quick     = "Я всё делаю бегом. Даже обедаю на ходу.",
  focused   = "Когда работаю, хоть салют запускайте — не услышу.",
  friendly  = "Со мной в команде все как-то веселее работают.",
  lucky     = "Мне вечно везёт: то клиент сам позвонит, то файл найдётся.",
  learner   = "Покажите один раз — дальше сам{|а}.",
  seller    = "Я и на базаре торгуюсь так, что мне доплачивают.",
  cheerful  = "Расстроить меня сложно. Пробовали.",
  modest    = "Мне много не надо, было бы интересно.",
  sleepy    = "После обеда я… зеваю… но стараюсь.",
  slow      = "Спешка нужна только при ловле блох. Я не ловлю.",
  clumsy    = "На прошлой работе я пролил{|а} кофе на сервер. Дважды.",
  moody     = "Мне сделали замечание при всех. Я до сих пор это помню.",
  greedy    = "Ценю себя. И жду, что меня будут ценить ежеквартально.",
  gossip    = "Ой, а вы знаете, что было в соседнем отделе? Расскажу!",
  anxious   = "Когда вокруг шумно, у меня всё валится из рук.",
}
local ABOUT_PLAIN = { "Люблю, когда всё по плану.", "Ищу место, где можно расти.", "Живу рядом, добираться удобно.", "Хочу в нормальный коллектив." }
local LEAVE_PLAIN = { "Фирма закрылась, так вышло.", "Захотелось чего-то нового.", "Далеко было ездить.", "Начальник переехал, и всё посыпалось." }
local NO_JOB = { "Это будет моё первое место. Зато без вредных привычек!", "Пока нигде по-настоящему не работал{|а}, учил{ся|ась}." }

local function band(v) return v <= 3 and "low" or v <= 6 and "mid" or "high" end

function G.money(v) return "$" .. floor(v + 0.5) end

-- задать вопрос; возвращает ответ и то, что удалось узнать
function G.ask(c, qid)
  local q
  for _, x in ipairs(G.QUESTIONS) do if x.id == qid then q = x end end
  c.asked[qid] = true
  local say = pick(FILLER[c.temper])
  local learned = nil
  local function reveal(i)
    local t = c.traits[i]
    if not t or c.known["trait" .. i] then return false end
    c.known["trait" .. i] = true
    say = say .. TRAIT_HINT[t]
    learned = "Черта: " .. D.traits[t].name
    return true
  end
  if q.skill then
    say = say .. pick(SKILL_ANSWER[qid][band(c.skills[q.skill])])
    c.known[q.skill] = true
    learned = D.skillNames[q.skill] .. ": на деле " .. c.skills[q.skill] .. " из 10"
  elseif qid == "about" then
    if not reveal(1) then say = say .. pick(ABOUT_PLAIN) end
    say = say .. " А ещё " .. c.name .. " " .. c.hobby .. "."
  elseif qid == "leave" then
    if #c.jobs == 0 then say = say .. pick(NO_JOB)
    else
      say = say .. pick(LEAVE_PLAIN) .. " "
      if not reveal(2) then say = say .. "Больше, пожалуй, и добавить нечего." end
    end
  elseif qid == "stress" then
    if not reveal(2) and not reveal(1) then say = say .. pick({ "Пью воду и делаю по одному делу за раз.", "Составляю список. Потом список списков.", "Дышу. Иногда громко." }) end
  elseif qid == "money" then
    c.known.money = true
    say = say .. "Хотел{|а} бы " .. G.money(c.ask) .. " в день. Ну, совсем меньше " .. G.money(floor(c.min / 5 + 1) * 5) .. " не пойду."
    learned = "Зарплата: можно сторговаться примерно до " .. G.money(floor(c.min / 5 + 1) * 5)
  end
  return G.g(say, c.sex), learned
end

-- предложить зарплату: true — согласен; false — нет; nil — обиделся и уходит
function G.offer(c, salary)
  if salary >= c.min then
    return true, G.g(pick({ "Договорились! Когда выходить?", "Меня устраивает. Я {готов|готова}!", "По рукам. Где мой стол?" }), c.sex)
  end
  c.patience = c.patience - (salary < c.min * 0.8 and 2 or 1)
  if c.patience <= 0 then return nil, G.g("Знаете, я, пожалуй, пойду. Всего доброго.", c.sex) end
  return false, pick({ "Маловато будет. Подумайте ещё.", "За такие деньги — только полдня.", "Нет, давайте чуть выше." })
end

return G
