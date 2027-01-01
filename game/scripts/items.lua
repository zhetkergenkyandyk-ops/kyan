-- Снаряжение. cat: 1 атака, 2 защита, 3 полёт, 4 чары. Прибавки читает units.lua (recalc).
return {
  {id="claws",   cat=1, name="Острые когти",       price=450,  icon="claws",              dmg=12, desc="+12 к урону"},
  {id="hawk",    cat=1, name="Соколиное перо",     price=700,  icon="feather",            aspd=.22, desc="+22 % к скорости атаки"},
  {id="talon",   cat=1, name="Коготь беркута",     price=1800, icon="triple-claws",           dmg=30, crit=.20, desc="+30 к урону, 20 % шанс двойного удара"},
  {id="rowan",   cat=1, name="Кровавая рябина",    price=1300, icon="elderberry",         dmg=10, steal=.18, desc="+10 к урону, 18 % урона возвращается здоровьем"},
  {id="thorn",   cat=1, name="Шип терновника",     price=2400, icon="thorny-vine",        dmg=45, pierce=5, desc="+45 к урону, пробивает 5 брони"},
  {id="down",    cat=2, name="Густой пух",         price=600,  icon="fluffy-wing",        hp=380, desc="+380 здоровья"},
  {id="oak",     cat=2, name="Дубовая кора",       price=750,  icon="oak-leaf",           armor=6, desc="+6 брони"},
  {id="moss",    cat=2, name="Мох-целитель",       price=500,  icon="sprout",             regen=10, desc="+10 здоровья в секунду"},
  {id="amber",   cat=2, name="Янтарный панцирь",   price=2100, icon="amber-mosquito",     hp=700, armor=8, desc="+700 здоровья, +8 брони"},
  {id="wind",    cat=3, name="Попутный ветер",     price=550,  icon="wind-slap",          speed=.10, desc="+10 % к скорости полёта"},
  {id="fat",     cat=3, name="Запас сил",          price=500,  icon="acorn",              stam=50, sreg=5, desc="+50 выносливости, она копится на треть быстрее"},
  {id="current", cat=3, name="Крылья муссона",     price=1600, icon="curly-wing",         speed=.16, stam=40, aspd=.12, desc="+16 % скорости, +40 выносливости, +12 % атаки"},
  {id="dew",     cat=4, name="Роса рассвета",      price=1500, icon="droplets",           cdr=.20, stam=40, desc="−20 % перезарядки, +40 выносливости"},
  {id="pearl",   cat=4, name="Жемчужина прилива",  price=1700, icon="oyster-pearl",       power=.28, desc="+28 % к силе способностей"},
  {id="seeds",   cat=4, name="Горсть семян",       price=90,   icon="apple-seeds",        use=true, desc="Клавиша F: лечит 450 здоровья за 6 секунд (до 5 штук)"},
}
