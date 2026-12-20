-- Автозагрузка: живёт всю игру — профиль, настройки, сеть
local S = require("res://scripts/state.lua")
local NET = require("res://scripts/net.lua")
function _ready()
  math.randomseed(math.floor(Time.get_unix_time_from_system() * 1000) % 2147483647)
  S.load()
end
function _process(dt)
  NET.update(dt)
end
