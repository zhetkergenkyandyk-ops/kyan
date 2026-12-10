-- Общее состояние игры (один экземпляр на весь запуск).
local G = {
  game = nil,      -- корневой узел (scripts/game.lua)
  world = nil,     -- узел текущего уровня
  ui = nil,        -- модуль интерфейса
  player = nil,    -- модуль игрока
  npcs = {},       -- все НПС уровня
  props = {},      -- интерактивные объекты
  zones = {},      -- зоны доступа
  nav = nil,       -- граф навигации
  level = nil,     -- описание уровня
  time = 0,
  paused = false,
  debug = false,
  autopilot = nil, -- сценарий самопроверки (скриншоты/тесты)
  progress = { unlocked = 7, best = {} },
  stats = nil,
}
return G
