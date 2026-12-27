-- Сохранение прогресса (таблица Lua в текстовом виде).
local Sv = {}

local FILE = "miko_save.txt"

function Sv.fresh()
  return {
    version = 1, started = false, sparks = 0, hat = "none", hats = { none = true },
    done = {}, fireflies = {}, pages = {}, best = {}, bosses = {}, seen = {},
    music = true, sound = true, sens = 1.0, invert = false,
  }
end

-- формат: по строке на значение, «путь/к/ключу=Тзначение» (# — числовой ключ, Т: n, b, s).
-- (стандартного load() в песочнице движка нет, поэтому разбираем сами)
local function encodeInto(v, path, out)
  local t = type(v)
  if t == "table" then
    local keys = {}
    for k in pairs(v) do keys[#keys + 1] = k end
    table.sort(keys, function(a, b) return tostring(a) < tostring(b) end)
    for _, k in ipairs(keys) do
      local part = type(k) == "number" and ("#" .. math.floor(k)) or tostring(k)
      encodeInto(v[k], path == "" and part or (path .. "/" .. part), out)
    end
  elseif t == "number" then
    out[#out + 1] = path .. "=n" .. (math.type(v) == "integer" and tostring(v) or string.format("%.3f", v))
  elseif t == "boolean" then out[#out + 1] = path .. "=b" .. (v and "1" or "0")
  elseif t == "string" then out[#out + 1] = path .. "=s" .. v
  end
end

function Sv.encode(data)
  local out = {}
  encodeInto(data, "", out)
  return table.concat(out, "\n")
end

function Sv.decode(text)
  local data = Sv.fresh()
  local any = false
  for line in string.gmatch(text, "[^\r\n]+") do
    local path, t, val = string.match(line, "^([^=]+)=(%a)(.*)$")
    if path then
      local v
      if t == "n" then v = tonumber(val) elseif t == "b" then v = val == "1" else v = val end
      local node, last = data, nil
      for part in string.gmatch(path, "[^/]+") do
        local key = string.sub(part, 1, 1) == "#" and tonumber(string.sub(part, 2)) or part
        if last ~= nil then
          if type(node[last]) ~= "table" then node[last] = {} end
          node = node[last]
        end
        last = key
      end
      if last ~= nil and v ~= nil then node[last] = v any = true end
    end
  end
  return any and data or nil
end

function Sv.load()
  if load_text then
    local text = load_text(FILE)
    if text and text ~= "" then return Sv.decode(text) or Sv.fresh() end
  end
  return Sv.fresh()
end

function Sv.write(data)
  if save_text then save_text(FILE, Sv.encode(data)) end
end

-- сколько всего светлячков найдено
function Sv.fireflyCount(data)
  local n = 0
  for _, set in pairs(data.fireflies) do
    for _, v in pairs(set) do if v then n = n + 1 end end
  end
  return n
end

return Sv
