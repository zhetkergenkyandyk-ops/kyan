-- Заглушки движка для запуска игровых скриптов в обычном lua5.4 (без графики).
-- Окружение строгое, как в движке: нет load/io/dofile; обращение к неизвестному имени — ошибка.
local H = {}

local ROOT = (debug.getinfo(1, "S").source:sub(2):match("^(.*)/[^/]*$") or ".") .. "/../game/"

local function vec3(x, y, z) return { x = x or 0, y = y or 0, z = z or 0 } end

local Node = {}
Node.__index = Node
function Node:add_child(c) c.parent = self self.children[#self.children + 1] = c end
function Node:queue_free()
  self.freed = true
  local p = self.parent
  if p then
    for i, c in ipairs(p.children) do if c == self then table.remove(p.children, i) break end end
    self.parent = nil
  end
end
function Node:connect(sig, fn) self.signals[sig] = fn end
function Node:look_at() end
function Node:make_current() end
function Node:play() end
function Node:stop() end
function Node:restart() end

local nodeCount = 0
local function newNode(class, name)
  nodeCount = nodeCount + 1
  return setmetatable({ class = class, name = name, children = {}, signals = {}, visible = true }, Node)
end
local function cls(name) return { new = function(n) return newNode(name, n) end } end

H.files = {}

function H.boot()
  local keys, just, saves = {}, {}, {}
  H.keys, H.just, H.saves = keys, just, saves
  local env
  local modules = {}
  -- в движке Lua 5.4 без совместимости со старыми версиями: этих функций нет
  local math54 = {}
  for k, v in pairs(math) do math54[k] = v end
  for _, k in ipairs({ "atan2", "pow", "cosh", "sinh", "tanh", "frexp", "ldexp", "log10" }) do math54[k] = nil end
  env = {
    assert = assert, error = error, ipairs = ipairs, next = next, pairs = pairs, pcall = pcall, xpcall = xpcall,
    rawequal = rawequal, rawget = rawget, rawlen = rawlen, rawset = rawset, select = select, setmetatable = setmetatable,
    getmetatable = getmetatable, tonumber = tonumber, tostring = tostring, type = type, math = math54, string = string,
    table = table, utf8 = utf8, coroutine = coroutine, os = { clock = os.clock, time = os.time, date = os.date }, print = print,
    Vector3 = setmetatable({ new = vec3 }, { __call = function(_, ...) return vec3(...) end }),
    Vector2 = setmetatable({ new = function(x, y) return { x = x or 0, y = y or 0 } end }, { __call = function(_, x, y) return { x = x or 0, y = y or 0 } end }),
    Color = setmetatable({}, { __call = function(_, r, g, b, a) return { r = r, g = g, b = b, a = a or 1 } end }),
    Node = { new = function(class, name) return newNode(class, name) end },
    Node3D = cls("Node3D"), MeshInstance3D = cls("MeshInstance3D"), Grass3D = cls("Grass3D"), OmniLight3D = cls("OmniLight3D"),
    Label3D = cls("Label3D"), GPUParticles3D = cls("GPUParticles3D"), AudioStreamPlayer = cls("AudioStreamPlayer"),
    WorldEnvironment = cls("WorldEnvironment"), DirectionalLight3D = cls("DirectionalLight3D"), Camera3D = cls("Camera3D"),
    Input = {
      MOUSE_MODE_VISIBLE = 0, MOUSE_MODE_CAPTURED = 2, mouse_mode = 0,
      is_action_pressed = function(a) return keys[a] == true or (type(keys[a]) == "number" and keys[a] > 0) end,
      is_action_just_pressed = function(a) return just[a] == true end,
      get_action_strength = function(a) local v = keys[a] if v == true then return 1 end return v or 0 end,
      get_mouse_motion = function() return { x = 0, y = 0 } end,
    },
    save_text = function(n, t) saves[n] = t return true end,
    load_text = function(n) return saves[n] end,
    get_tree = function() return { quit = function() H.quit = true end } end,
  }
  local function loadModule(path, extra)
    local f = assert(io.open(ROOT .. path:gsub("res://", ""), "r"), "нет файла " .. path)
    local code = f:read("a")
    f:close()
    local menv = setmetatable({}, { __index = function(_, k)
      local v = env[k]
      if v == nil and k ~= "self" then error("неизвестное имя «" .. tostring(k) .. "» в " .. path, 2) end
      return v
    end })
    local chunk = assert(load(code .. (extra or ""), "@" .. path, "t", menv))
    return chunk(), menv
  end
  env.require = function(path)
    if not modules[path] then modules[path] = loadModule(path) or true end
    return modules[path]
  end
  H.env = env
  H.load = loadModule
  return H
end

-- запускает main.lua; внутренние функции вытаскиваются через добавленный в конец файла код
function H.game()
  H.boot()
  local hook = [[

function __hook()
  return { g = g, camS = camS, ui = ui, startLevel = startLevel, startBoss = startBoss, startHub = startHub,
    closeMenu = closeMenu, openTitle = openTitle, mode = function() return mode end, save = function() return save end,
    run = function() return run end, openMap = openMap, openShop = openShop, openOptions = openOptions, pauseMenu = pauseMenu }
end
]]
  local _, menv = H.load("res://scripts/main.lua", hook)
  local rootNode = newNode("Node3D", "Game")
  rawset(menv, "self", rootNode)
  menv._ready()
  H.main = menv
  H.api = menv.__hook()
  H.root = rootNode
  return H
end

function H.frame(dt)
  H.main._process(dt or 1 / 60)
  for k in pairs(H.just) do H.just[k] = nil end
end

function H.press(a) H.just[a] = true H.keys[a] = true end
function H.release(a) H.keys[a] = nil end

return H
