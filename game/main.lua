-- «Последний кадр» — переключение экранов
local U = require("scripts/util")
local A = require("scripts/audio")
local S = require("scripts/save")

local app = {}
local screens = {
  menu = require("screens/menu"),
  boss = require("screens/boss"),
  hub = require("screens/hub"),
  drive = require("screens/drive"),
  game = require("screens/game"),
  results = require("screens/results"),
}
local current, pending, auto

function app.go(name, args) pending = { name = name, args = args or {} } end
function app.quit() get_tree():quit() end

local function switch()
  local nxt = pending
  pending = nil
  if current and current.stop then current.stop() end
  U.reset_timers()
  if app.root then app.root:queue_free() end
  if app.ui then app.ui:queue_free() end
  app.root = Node.new("Node3D")
  add_child(app.root)
  app.ui = U.group(self)
  app.name = nxt.name
  current = screens[nxt.name]
  app.current = current
  current.start(app, nxt.args)
end

function _ready()
  math.randomseed(os and os.time() or Time.get_ticks_msec())
  A.init(self)
  S.load()
  app.go("menu")
  local ok, t = pcall(require, "test/auto")
  if ok and type(t) == "table" then auto = t auto.start(app) end
  switch()
end

function _process(dt)
  if pending then switch() end
  U.tick(dt)
  if current.update then current.update(dt) end
  if auto then auto.update(dt, app) end
end

function _input(ev)
  if current and current.input and not pending then current.input(ev) end
end
