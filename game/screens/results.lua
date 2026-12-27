-- свежий номер газеты: лучшие кадры выезда, гонорар, слово шефа
local U = require("scripts/util")
local A = require("scripts/audio")
local S = require("scripts/save")
local B = require("scripts/builder")
local C = require("screens/common")
local Office = require("screens/boss")
local DB = require("data/monsters")
local LOC = require("data/locations")
local BOSS = require("data/boss")

local M = {}
local app, t

local INK = Color(0.09, 0.07, 0.06, 1)

-- лучший снимок каждого монстра + мелочь за остальные
local function settle(shots)
  local best, order, extra = {}, {}, 0
  for _, s in ipairs(shots) do
    if s.value > 0 then
      local k = s.mon
      if not best[k] then best[k] = s order[#order + 1] = k
      elseif s.value > best[k].value then extra = extra + best[k].value * 0.08 best[k] = s
      else extra = extra + s.value * 0.08 end
    end
  end
  local list = {}
  for _, k in ipairs(order) do list[#list + 1] = best[k] end
  local seen = {}
  for _, s in ipairs(list) do
    s.pay = s.value
    if s.new and not seen[s.id] then s.pay = math.floor(s.value * 1.5) end
    if seen[s.id] then s.new = false end
    seen[s.id] = true
  end
  table.sort(list, function(a, b) return a.pay > b.pay end)
  local total = math.floor(extra)
  for _, s in ipairs(list) do total = total + s.pay end
  return list, total
end

function M.start(a, o)
  app, t = a, 0
  local list, total = settle(o.shots)
  local d = S.data
  local had = S.species()
  local rep = 0
  local best = list[1]
  local new_species, legend = false, false
  d.runs = d.runs + 1
  d.day = d.day + 1
  if o.died then d.deaths = d.deaths + 1 end
  for _, s in ipairs(list) do
    if s.stars >= 2 then rep = rep + 1 end
    if s.new then rep = rep + 1 new_species = true end
    if s.new and DB[s.id].r == 5 then legend = true rep = rep + 3 end
    d.best[s.id] = math.max(d.best[s.id] or 0, s.stars)
    d.album[#d.album + 1] = { m = s.id, s = s.stars, v = s.pay, f = s.file, n = d.day }
  end
  while #d.album > 64 do table.remove(d.album, 1) end
  -- утешительные, чтобы было на что купить соль
  if total == 0 and not o.died and d.money < 100 then total = 50 end
  d.money = d.money + total
  d.earned = d.earned + total
  d.rep = d.rep + rep
  local final = S.species() >= 50 and not d.final
  if final then d.final = true end
  S.save()

  Office.office(a.root)
  local ui = a.ui
  U.rect(ui, { anchor = U.FULL, w = 0, h = 0, color = Color(0, 0, 0, 0.45) })
  local paper = U.rect(ui, { anchor = U.CL, x = 24, w = 800, h = 690, color = Color(0.87, 0.84, 0.75, 1) })
  local function ink(text, o2)
    o2.color = o2.color or INK
    o2.outline = false
    return U.label(paper, text, o2)
  end
  ink(BOSS.paper, { x = 0, y = 10, w = 800, h = 56, align = 1, font = 50 })
  U.rect(paper, { x = 24, y = 72, w = 752, h = 3, color = INK })
  ink("Выпуск " .. d.runs .. "   ·   " .. LOC[o.loc].name .. "   ·   цена 80 тг", { x = 0, y = 78, w = 800, h = 20, align = 1, font = 14 })
  U.rect(paper, { x = 24, y = 102, w = 752, h = 1, color = INK })
  if best then
    local m = DB[best.id]
    ink(m.headline, { x = 30, y = 110, w = 740, h = 76, align = 1, font = 29, wrap = true })
    U.rect(paper, { x = 96, y = 190, w = 608, h = 348, color = INK })
    U.image(paper, best.file, { x = 100, y = 194, w = 600, h = 340, stretch = 0 })
    ink(m.name .. " — " .. DB.rarity[m.r].name:lower() .. " аномалия" .. (best.label and (", " .. best.label) or ""),
      { x = 30, y = 540, w = 740, h = 22, align = 1, font = 16 })
    U.stars(paper, best.stars, { anchor = U.TC, y = 562, size = 24 })
    for i = 2, math.min(#list, 6) do
      local s = list[i]
      local x = 36 + (i - 2) * 148
      local py = 590
      U.rect(paper, { x = x, y = py, w = 136, h = 66, color = INK })
      U.image(paper, s.file, { x = x + 2, y = py + 2, w = 132, h = 62, stretch = 0 })
      U.stars(paper, s.stars, { x = x + 28, y = py + 68, size = 16 })
      ink(U.money(s.pay), { x = x - 4, y = py + 84, w = 146, h = 16, align = 1, font = 13 })
    end
  else
    ink(o.died and "НАШ ФОТОГРАФ НАЙДЕН БЕЗ СОЗНАНИЯ" or "НОЧЬ ПРОШЛА СПОКОЙНО", { x = 30, y = 160, w = 740, h = 80, align = 1, font = 30, wrap = true })
    ink("Редакция приносит читателям извинения за пустую полосу. Вместо фотографии аномалии публикуем рецепт баурсаков: мука, тёплое молоко, дрожжи, щепотка соли (соль не выбрасывать — пригодится).",
      { x = 80, y = 280, w = 640, h = 200, font = 20, wrap = true, align = 1 })
  end

  local side = U.rect(ui, { anchor = U.CR, x = -24, w = 396, h = 690, color = Color(0.04, 0.03, 0.03, 0.93) })
  U.label(side, "ГОНОРАР", { x = 0, y = 18, w = 396, h = 24, align = 1, font = 18, color = Color(0.6, 0.57, 0.5, 1) })
  U.label(side, "+" .. U.money(total), { x = 0, y = 44, w = 396, h = 48, align = 1, font = 40, color = Color(1, 0.78, 0.3, 1) })
  U.label(side, "репутация +" .. rep .. "  (теперь " .. d.rep .. ")\nвидов в архиве: было " .. had .. ", стало " .. S.species() .. " из 50", { x = 0, y = 100, w = 396, h = 50, align = 1, font = 16 })
  local lines = {}
  if o.died then lines = { U.pick(BOSS.death) }
  elseif not best then lines = { U.pick(BOSS.nothing) }
  else
    lines = { U.pick(BOSS.react[best.stars]) }
    if new_species then lines[#lines + 1] = U.pick(BOSS.new_species) end
    if legend then lines[#lines + 1] = BOSS.legendary end
  end
  if final then lines[#lines + 1] = BOSS.final end
  U.label(side, BOSS.name .. ":", { x = 24, y = 180, w = 348, h = 24, font = 18, color = Color(1, 0.72, 0.3, 1) })
  U.label(side, table.concat(lines, "\n\n"), { x = 24, y = 214, w = 348, h = 390, font = 19, wrap = true })
  U.button(side, "В фургон", { anchor = U.BC, y = -20, w = 340, h = 52, font = 22 }, function() app.go("hub", { tab = "map" }) end)
  A.loop("amb", "amb_indoor", -10)
  if best and best.stars >= 4 then A.play("stars", 2) end
  U.after(0.7, function() if total > 0 then A.play("money", 0) end end)
  Input.set_mouse_mode(0)
end

function M.update(dt)
  t = t + dt
  B.animate_current(dt)
end

return M
