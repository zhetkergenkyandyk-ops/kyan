-- Арсенал фургона. kind: throw (бросок, взрыв по площади), place (круг на полу), aura (вокруг себя),
-- beam (держать ЛКМ, конус), gun (выстрел), melee (удар), use (применить на цель впереди), passive.
local W = {}
local function w(t) W[#W + 1] = t; W[t.id] = t end

w{ id="holywater", name="Святая вода", price=0,   ammo=6,  kind="throw", dmg=25, radius=2.2, hold=4,  model="holywater", sound="splash",
   desc="Склянки из храма. Разбиваются и обжигают всё нечистое в двух метрах." }
w{ id="cross",     name="Серебряный крест", price=0, ammo=0, kind="beam", dmg=10, range=7,  hold=5, angle=22, battery=0, charge=5, model="cross", sound="choir",
   desc="Держи ЛКМ и направь на тварь. Заряд веры восстанавливается сам." }
w{ id="salt",      name="Соль",       price=0,    ammo=8,  kind="place", dmg=20, radius=1.6, hold=6, dur=25, model="salt", sound="salt", color={0.92,0.92,0.95},
   desc="Мешочек крупной соли. Сыплешь кольцо — и нечисть за него не пройдёт." }
w{ id="chalk",     name="Освящённый мел", price=150, ammo=5, kind="place", dmg=0, radius=1.8, hold=9, dur=40, model="chalk", sound="chalk", color={0.75,0.8,1.0},
   desc="Круг мелом держит намертво всё, что в него ступит." }
w{ id="chains",    name="Освящённые цепи", price=300, ammo=3, kind="throw", dmg=8, radius=1.4, hold=10, model="chains", sound="chains",
   desc="Бросок — и цепи сами обматывают цель. Держат крепче всего." }
w{ id="crowbar",   name="Лом из холодного железа", price=120, ammo=0, kind="melee", dmg=28, range=2.3, model="crowbar", sound="swing",
   desc="Простое железо, которого боится очень многое." }
w{ id="hatchet",   name="Освящённый топорик", price=180, ammo=0, kind="melee", dmg=36, range=2.2, model="hatchet", sound="swing",
   desc="Для соломы, дерева и того, что роется в земле." }
w{ id="katana",    name="Серебряная катана", price=900, ammo=0, kind="melee", dmg=55, range=2.6, model="katana", sound="swing",
   desc="Тридцать слоёв стали и один — серебра." }
w{ id="stake",     name="Осиновый кол", price=200, ammo=0, kind="melee", dmg=30, range=1.9, held_bonus=3, model="stake", sound="swing",
   desc="Удерживаемую цель бьёт втрое сильнее." }
w{ id="scissors",  name="Освящённые ножницы", price=250, ammo=0, kind="melee", dmg=12, range=2.0, model="scissors", sound="snip",
   desc="Режут то, что держит нечисть: нити, петли, швы." }
w{ id="revolver",  name="Револьвер с серебром", price=500, ammo=18, kind="gun", dmg=30, range=40, spread=0.01, pellets=1, rate=0.55, model="revolver", sound="shot",
   desc="Шесть серебряных пуль в барабане и ещё двенадцать в кармане." }
w{ id="shotgun",   name="Дробовик с солью", price=700, ammo=10, kind="gun", dmg=9, range=16, spread=0.09, pellets=8, rate=1.0, model="shotgun", sound="shotgun",
   desc="Каменная соль вместо дроби. Широкий злой веер." }
w{ id="crossbow",  name="Арбалет с осиной", price=600, ammo=10, kind="gun", dmg=55, range=50, spread=0.003, pellets=1, rate=1.6, quiet=true, model="crossbow", sound="bolt",
   desc="Бесшумный. Осиновые болты с серебряным наконечником." }
w{ id="uvlamp",    name="УФ-фонарь", price=350, ammo=0, kind="beam", dmg=14, range=12, hold=0, angle=18, battery=60, model="uvlamp", sound="buzz",
   desc="Выжигает тени и делает видимым невидимое. Жрёт свой аккумулятор." }
w{ id="mirror",    name="Зеркало в серебре", price=300, ammo=0, kind="beam", dmg=0, range=8, hold=6, angle=28, charge=4, model="mirror", sound="choir",
   desc="Покажи твари её саму." }
w{ id="bell",      name="Церковный колокольчик", price=220, ammo=0, kind="aura", dmg=4, radius=7, hold=4, cooldown=9, model="bell", sound="bell",
   desc="Звон расходится кругом: глушит крики, лопает мороки." }
w{ id="censer",    name="Кадило", price=400, ammo=3, kind="aura", dmg=12, radius=4.5, hold=5, dur=10, model="censer", sound="chains",
   desc="Ладанный дым вокруг тебя. Нечисть задыхается." }
w{ id="adyraspan", name="Адыраспан", price=260, ammo=4, kind="throw", dmg=10, radius=3.0, hold=6, dur=8, model="adyraspan", sound="fire", smoke=true,
   desc="Пучок степной гармалы. Бабушки окуривали ею дом от всякой нечисти." }
w{ id="flamer",    name="Баллончик и зажигалка", price=450, ammo=100, kind="beam", dmg=30, range=4.5, hold=0, angle=20, fuel=true, model="lighter", sound="fire",
   desc="Самодельный огнемёт. Жжёт всё, что горит, — и многое из того, что не должно." }
w{ id="flare",     name="Сигнальная шашка", price=100, ammo=5, kind="throw", dmg=8, radius=4.0, hold=5, dur=15, model="flare", sound="fire", light={1,0.25,0.15},
   desc="Красный свет на пятнадцать секунд. Тени и морозы его ненавидят." }
w{ id="flashbang", name="Магниевая граната", price=200, ammo=4, kind="throw", dmg=5, radius=6.0, hold=5, model="flashbang", sound="bang", blind=true,
   desc="Огромная вспышка, как у фотографов позапрошлого века, только злее." }
w{ id="recorder",  name="Диктофон с колыбельной", price=240, ammo=3, kind="place", dmg=0, radius=6.0, hold=8, dur=20, lure=true, model="recorder", sound="lullaby",
   desc="Поставь и отойди. Некоторые пойдут слушать." }
w{ id="doll",      name="Кукла-приманка", price=180, ammo=3, kind="place", dmg=0, radius=7.0, hold=8, dur=20, lure=true, model="doll", sound="laugh_child",
   desc="Выглядит как живой ребёнок. Почти." }
w{ id="scroll",    name="Свиток изгнания", price=800, ammo=2, kind="use", dmg=160, range=10, hold=4, model="scroll", sound="choir",
   desc="Один раз прочитал — и твари очень плохо. Всего два на вылазку." }
w{ id="net",       name="Серебряная сеть", price=650, ammo=2, kind="throw", dmg=0, radius=2.0, hold=12, model="net", sound="chains",
   desc="Накрывает даже самых крупных." }
w{ id="garlic",    name="Связка чеснока", price=80, ammo=6, kind="throw", dmg=6, radius=2.0, hold=0, repel=6, model="garlic", sound="thud",
   desc="Дёшево и по старинке." }
w{ id="tumar",     name="Тұмар", price=550, ammo=0, kind="passive", dmg=10, radius=3, model="tumar", sound="choir",
   desc="Треугольный оберег на шее: урон по тебе на треть меньше, проклятия слабее. ЛКМ — вспышка веры вокруг." }

return W
