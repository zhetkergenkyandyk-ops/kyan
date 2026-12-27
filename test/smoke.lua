-- Строит все уровни и арены и прогоняет по несколько кадров: ловит ошибки скриптов.
package.path = (arg[0]:match("^(.*)/[^/]*$") or ".") .. "/?.lua;" .. package.path
local H = require("harness")
H.game()
local A, g = H.api, H.api.g
for _ = 1, 30 do H.frame() end
local L = H.env.require("res://scripts/levels.lua")
local totals = { sparks = 0, fireflies = 0, pages = 0 }
for _, lv in ipairs(L.list) do
  A.closeMenu() A.startLevel(lv)
  for _ = 1, 40 do
    if A.ui:talking() then H.press("jump") H.frame() H.release("jump") else H.frame() end
  end
  local w = g.world
  totals.sparks = totals.sparks + w.sparkTotal
  totals.fireflies = totals.fireflies + w.fireflyTotal
  totals.pages = totals.pages + w.pageTotal
  local last = w.path[#w.path]
  local len = 0
  for i = 2, #w.path do len = len + math.sqrt((w.path[i].x - w.path[i - 1].x) ^ 2 + (w.path[i].z - w.path[i - 1].z) ^ 2) end
  print(string.format("%-4s искр %3d  светл %d  стр %d  путь %4.0f м  ents %4d  colliders %4d", lv.id, w.sparkTotal, w.fireflyTotal, w.pageTotal, len, #w.ents, #w.all))
  if not lv.trial then assert(w.fireflyTotal == 3, lv.id .. ": светлячков " .. w.fireflyTotal) assert(w.pageTotal == 1, lv.id .. ": страниц " .. w.pageTotal) end
end
for ch = 1, 4 do
  A.closeMenu() A.startBoss(ch)
  for _ = 1, 900 do
    if A.ui:talking() then H.press("jump") H.frame() H.release("jump") else H.frame() end
  end
  print("босс", ch, g.world.boss.name, g.world.boss.state(), "hp игрока", g.player.hp)
end
A.closeMenu() A.startHub()
for _ = 1, 120 do
  if A.ui:talking() then H.press("jump") H.frame() H.release("jump") else H.frame() end
end
A.pauseMenu() for _ = 1, 5 do H.frame() end
H.press("move_back") H.frame() H.release("move_back")
A.openOptions(A.closeMenu) H.frame()
A.openShop(A.closeMenu) H.frame()
A.openMap(1, A.closeMenu) H.frame()
A.closeMenu() H.frame()
A.openTitle() for _ = 1, 10 do H.frame() end
print(string.format("всего: искр %d, светлячков %d, страниц %d", totals.sparks, totals.fireflies, totals.pages))
print("SMOKE OK")
