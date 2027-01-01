-- Улучшения за монеты: семь характеристик, у каждой до десяти ступеней. Покупаются в любой миг, даже в полёте.
-- add — прибавка за одну ступень: доля (hp, dmg, aspd, power, cdr, speed, stam) или число (armor, sreg).
local U = {MAX = 10, SEEDS = 90,
  {id = "hp",    name = "Здоровье",         icon = "heart",  add = {hp = .08},               desc = "+8 % здоровья"},
  {id = "dmg",   name = "Урон",             icon = "claw",   add = {dmg = .10},              desc = "+10 % к каждому удару"},
  {id = "armor", name = "Броня",            icon = "shield", add = {armor = 1.6},            desc = "+1,6 брони"},
  {id = "aspd",  name = "Быстрота ударов",  icon = "sword",  add = {aspd = .07},             desc = "удары чаще на 7 %"},
  {id = "power", name = "Сила способностей", icon = "star",  add = {power = .07, cdr = .025}, desc = "+7 % силы, перезарядка короче"},
  {id = "speed", name = "Скорость",         icon = "speed",  add = {speed = .025},           desc = "+2,5 % скорости полёта"},
  {id = "stam",  name = "Выносливость",     icon = "bolt",   add = {stam = .09, sreg = 1.1}, desc = "+9 % сил, копятся быстрее"}}
U.by = {}; for i, u in ipairs(U) do u.i = i; U.by[u.id] = u end
function U.price(lv) return 130 + 55 * lv end
return U
