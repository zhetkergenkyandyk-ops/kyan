-- Пример мода. Переименуй папку «_пример» (убери «_»), чтобы включить.
return {
  money = 100000,                      -- выдать деньги (один раз)

  cars = {                             -- изменить машины из игры (id — см. ниже)
    komar = { hp = 180, vmax = 220, color = {0.8, 0.1, 0.05} },
  },

  new_cars = {                         -- добавить свои машины в автосалон
    { id = "raketa", base = "rotor7",  -- base — чья модель и звук
      name = "Ракета", price = 5000, hp = 520, vmax = 320, grip = 2.3, mass = 1100,
      paint = true, color = {0.05, 0.45, 0.2}, desc = "Моя первая машина из мода." },
  },
}
-- id машин: komar scatto trophy ostwind30 kaminari32 meridian rotor7 ostwind36 kaminari34 ritter
--          rosso40 goblin strada toro vento kaze fulmine aurora rosso59 formula
-- Поля: name, price, hp, mass, drive ("FWD"/"RWD"/"AWD"), grip, down, vmax, color = {r, g, b}, desc
