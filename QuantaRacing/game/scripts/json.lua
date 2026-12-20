-- Мини-JSON: сохранения и сетевые сообщения
local J = {}
local function esc(s) return (s:gsub('[%c"\\]', function(c)
  local m = {['"'] = '\\"', ['\\'] = '\\\\', ['\n'] = '\\n', ['\r'] = '\\r', ['\t'] = '\\t'}
  return m[c] or string.format('\\u%04x', c:byte()) end)) end
local function isarray(t) local n = 0; for k in pairs(t) do if type(k) ~= 'number' then return false end n = n + 1 end return n == #t end
function J.encode(v)
  local t = type(v)
  if t == 'nil' then return 'null' elseif t == 'boolean' then return v and 'true' or 'false'
  elseif t == 'number' then if v ~= v or v == math.huge or v == -math.huge then return '0' end
    if math.type(v) == 'integer' then return tostring(v) end return string.format('%.6g', v)
  elseif t == 'string' then return '"' .. esc(v) .. '"'
  elseif t == 'table' then
    local out = {}
    if isarray(v) and next(v) ~= nil then for i = 1, #v do out[i] = J.encode(v[i]) end return '[' .. table.concat(out, ',') .. ']' end
    if next(v) == nil then return '{}' end
    for k, x in pairs(v) do out[#out + 1] = '"' .. esc(tostring(k)) .. '":' .. J.encode(x) end
    return '{' .. table.concat(out, ',') .. '}'
  end
  return 'null'
end
function J.decode(s)
  local i = 1
  local function ws() i = s:find('[^ \t\r\n]', i) or #s + 1 end
  local val
  local function str()
    local out = {}; i = i + 1
    while true do
      local c = s:sub(i, i)
      if c == '' then error('json: строка не закрыта') end
      if c == '"' then i = i + 1; break end
      if c == '\\' then
        local n = s:sub(i + 1, i + 1)
        local m = {n = '\n', r = '\r', t = '\t', b = '\b', f = '\f', ['/'] = '/', ['"'] = '"', ['\\'] = '\\'}
        if n == 'u' then out[#out + 1] = utf8.char(tonumber(s:sub(i + 2, i + 5), 16)); i = i + 6
        else out[#out + 1] = m[n] or n; i = i + 2 end
      else local j = s:find('["\\]', i) or #s + 1; out[#out + 1] = s:sub(i, j - 1); i = j end
    end
    return table.concat(out)
  end
  function val()
    ws(); local c = s:sub(i, i)
    if c == '{' then
      local t = {}; i = i + 1; ws()
      if s:sub(i, i) == '}' then i = i + 1; return t end
      while true do ws(); local k = str(); ws(); i = i + 1; t[k] = val(); ws(); local d = s:sub(i, i); i = i + 1; if d == '}' then break end end
      return t
    elseif c == '[' then
      local t = {}; i = i + 1; ws()
      if s:sub(i, i) == ']' then i = i + 1; return t end
      while true do t[#t + 1] = val(); ws(); local d = s:sub(i, i); i = i + 1; if d == ']' then break end end
      return t
    elseif c == '"' then return str()
    elseif s:sub(i, i + 3) == 'true' then i = i + 4; return true
    elseif s:sub(i, i + 4) == 'false' then i = i + 5; return false
    elseif s:sub(i, i + 3) == 'null' then i = i + 4; return nil
    else local j = s:find('[^%d%.eE%+%-]', i) or #s + 1; local n = tonumber(s:sub(i, j - 1)); i = j; return n end
  end
  local ok, r = pcall(val); if ok then return r end
  return nil
end
return J
