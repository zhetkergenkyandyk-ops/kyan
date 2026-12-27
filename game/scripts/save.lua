-- прогресс игрока: деньги, репутация, арсенал, досье, альбом
local S = {}
local FILE = "save.txt"

local function defaults()
  return {
    money = 300, rep = 0, day = 1, runs = 0, deaths = 0, shots = 0, earned = 0, intro = false, final = false,
    owned = { holywater = true, cross = true, salt = true },
    loadout = { "holywater", "cross", "salt" },
    seen = {},      -- id -> сколько раз встречен
    best = {},      -- id -> лучшие звёзды
    album = {},     -- { m=id, s=звёзды, v=цена, f=файл, n=день }
    photo_no = 0,
  }
end

S.data = defaults()

local function esc(s) return (s:gsub("\\", "\\\\"):gsub("\n", "\\n"):gsub("\t", "\\t")) end
local function unesc(s) return (s:gsub("\\(.)", function(c) if c == "n" then return "\n" elseif c == "t" then return "\t" end return c end)) end

local function write(out, path, v)
  local t = type(v)
  if t == "table" then
    out[#out + 1] = path .. "\tt\t"
    for k, x in pairs(v) do
      local key = type(k) == "number" and ("#" .. math.floor(k)) or k
      write(out, path == "" and key or (path .. "." .. key), x)
    end
  elseif t == "number" then
    out[#out + 1] = path .. "\tn\t" .. tostring(v)
  elseif t == "boolean" then
    out[#out + 1] = path .. "\tb\t" .. tostring(v)
  else
    out[#out + 1] = path .. "\ts\t" .. esc(tostring(v))
  end
end

function S.save()
  if not save_data then return end   -- обычная сборка движка: прогресс живёт до выхода
  local out = {}
  for k, v in pairs(S.data) do write(out, k, v) end
  table.sort(out)
  save_data(FILE, table.concat(out, "\n"))
end

function S.load()
  S.data = defaults()
  if not load_data then return false end
  local text = load_data(FILE)
  if not text then return false end
  local data = {}
  for line in text:gmatch("[^\n]+") do
    local path, kind, val = line:match("^([^\t]*)\t(%a)\t(.*)$")
    if path then
      local keys = {}
      for k in path:gmatch("[^%.]+") do
        keys[#keys + 1] = k:sub(1, 1) == "#" and tonumber(k:sub(2)) or k
      end
      local node = data
      for i = 1, #keys - 1 do
        node[keys[i]] = node[keys[i]] or {}
        node = node[keys[i]]
      end
      local last = keys[#keys]
      if kind == "t" then node[last] = node[last] or {}
      elseif kind == "n" then node[last] = tonumber(val)
      elseif kind == "b" then node[last] = val == "true"
      else node[last] = unesc(val) end
    end
  end
  for k, v in pairs(data) do S.data[k] = v end
  return true
end

function S.exists() return load_data ~= nil and load_data(FILE) ~= nil end
function S.reset() S.data = defaults() S.save() end

function S.species()
  local n = 0
  for _ in pairs(S.data.best) do n = n + 1 end
  return n
end

return S
