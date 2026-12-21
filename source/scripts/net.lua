-- Сетевая игра P2P поверх UDP (Net.* из движка).
-- Хост собирает лобби и раздаёт адреса; игроки шлют состояние машин напрямую друг другу (сетка P2P),
-- а хост дополнительно пересылает пакеты — если прямая связь между двумя игроками не проходит, гонка всё равно идёт.
local J = require("res://scripts/json.lua")
local S = require("res://scripts/state.lua")
local NET = {active = false, host = false, peers = {}, me = nil, lobby = nil, listener = nil, found = {}, t = 0, log = {}}
NET.PORT = 47800
NET.TIMEOUT = 8.0

local function now() return NET.t end
local function addlog(s) table.insert(NET.log, 1, s); if #NET.log > 6 then table.remove(NET.log) end end
NET.addlog = addlog

local function my_desc()
  local d = S.data
  return {id = NET.me, name = d.name, car = d.car, color = S.color(d.car), up = S.upgrades(d.car)}
end

local function open_port(p)
  for k = 0, 9 do if Net.open(p + k) then return p + k end end
  return nil
end

function NET.host_game()
  NET.leave()
  local p = open_port(S.data.settings.port or NET.PORT); if not p then return false, "Не удалось открыть порт" end
  NET.active = true; NET.host = true; NET.me = math.random(1, 2000000000); NET.peers = {}
  local d = my_desc(); d.ip = "127.0.0.1"; d.port = p; d.last = now(); d.me = true; NET.peers[NET.me] = d
  NET.lobby = {track = S.data.settings.track or "gp", laps = S.data.settings.laps or 3, weather = S.data.settings.weather or "clear", host_id = NET.me, started = false}
  addlog("Игра создана на порту " .. p)
  return true
end

function NET.join(ip, port)
  NET.leave()
  local p = open_port((S.data.settings.port or NET.PORT) + 1); if not p then return false, "Не удалось открыть порт" end
  NET.active = true; NET.host = false; NET.me = math.random(1, 2000000000); NET.peers = {}
  local d = my_desc(); d.last = now(); d.me = true; NET.peers[NET.me] = d
  NET.host_addr = {ip = ip, port = port or NET.PORT}; NET.lobby = nil; NET.join_t = 0
  NET.send_to(ip, port or NET.PORT, {t = "hello", p = my_desc()})
  addlog("Подключение к " .. ip .. ":" .. (port or NET.PORT) .. "…")
  return true
end

function NET.leave()
  if NET.active then NET.broadcast_peers({t = "bye", id = NET.me}) end
  Net.close(); NET.active = false; NET.host = false; NET.peers = {}; NET.lobby = nil; NET.host_addr = nil; NET.racing = false
end

function NET.send_to(ip, port, msg) Net.send(ip, port, type(msg) == "string" and msg or J.encode(msg)) end

function NET.broadcast_peers(msg, except)
  local s = type(msg) == "string" and msg or J.encode(msg)
  for id, p in pairs(NET.peers) do if not p.me and id ~= except and p.ip then Net.send(p.ip, p.port, s) end end
  if not NET.host and NET.host_addr then
    local h = NET.lobby and NET.peers[NET.lobby.host_id]
    if not h then Net.send(NET.host_addr.ip, NET.host_addr.port, s) end
  end
end

-- поиск игр в локальной сети
function NET.discover()
  if not Net.is_open() then open_port((S.data.settings.port or NET.PORT) + 1) end
  NET.found = {}
  for k = 0, 3 do Net.broadcast((S.data.settings.port or NET.PORT) + k, J.encode({t = "disc"})) end
end

function NET.peer_list()
  local list = {}
  for id, p in pairs(NET.peers) do list[#list + 1] = p end
  table.sort(list, function(a, b) return a.id < b.id end)
  return list
end

local function lobby_msg()
  local ps = {}
  for id, p in pairs(NET.peers) do ps[#ps + 1] = {id = p.id, name = p.name, car = p.car, color = p.color, up = p.up, ip = p.ip, port = p.port, ready = p.ready} end
  return {t = "lobby", lobby = NET.lobby, peers = ps}
end
function NET.push_lobby() if NET.host then NET.broadcast_peers(lobby_msg()) end end

function NET.set_lobby(track, laps)
  if not NET.host then return end
  NET.lobby.track = track; NET.lobby.laps = laps; NET.push_lobby()
end

function NET.update_me()
  local p = NET.peers[NET.me]; if not p then return end
  local d = my_desc(); p.name = d.name; p.car = d.car; p.color = d.color; p.up = d.up
  if NET.host then NET.push_lobby() else NET.broadcast_peers({t = "upd", p = d}) end
end

function NET.start_race()
  if not NET.host then return end
  NET.lobby.started = true
  local order = {}; for _, p in ipairs(NET.peer_list()) do order[#order + 1] = p.id end
  local WX = require("res://scripts/weather.lua")
  local msg = {t = "start", track = NET.lobby.track, laps = NET.lobby.laps, weather = WX.resolve(NET.lobby.weather or "clear", NET.lobby.track), order = order, peers = lobby_msg().peers}
  NET.broadcast_peers(msg); NET.handle(msg, "127.0.0.1", 0)
end

-- пакет состояния машины: "S|id|seq|..." — строкой, без JSON
NET.seq = 0
function NET.send_state(fields)
  NET.seq = NET.seq + 1
  local s = "S|" .. NET.me .. "|" .. NET.seq .. "|" .. table.concat(fields, "|")
  NET.broadcast_peers(s)
  if not NET.host and NET.lobby then local h = NET.peers[NET.lobby.host_id]; if h and h.ip then end end
end

local last_seq = {}
function NET.handle_state(s, ip, port)
  local parts = {}; for f in s:gmatch("[^|]+") do parts[#parts + 1] = f end
  local id = tonumber(parts[2]); local seq = tonumber(parts[3]); if not id or id == NET.me then return end
  if NET.host then for pid, p in pairs(NET.peers) do if pid ~= id and not p.me and p.ip then Net.send(p.ip, p.port, s) end end end   -- пересылка
  if last_seq[id] and seq <= last_seq[id] then return end
  last_seq[id] = seq
  local p = NET.peers[id]; if p then p.last = now() end
  local vals = {}; for i = 4, #parts do vals[#vals + 1] = tonumber(parts[i]) or parts[i] end
  if NET.listener and NET.listener.state then NET.listener.state(id, vals) end
end

function NET.handle(m, ip, port)
  local t = m.t
  if t == "disc" then
    if NET.host and NET.lobby and not NET.lobby.started then
      local n = 0; for _ in pairs(NET.peers) do n = n + 1 end
      NET.send_to(ip, port, {t = "ann", name = S.data.name, track = NET.lobby.track, n = n, port = Net.port()})
    end
  elseif t == "ann" then
    NET.found[ip .. ":" .. m.port] = {ip = ip, port = m.port, name = m.name, track = m.track, n = m.n}
  elseif t == "hello" and NET.host then
    local p = m.p; if not p or not p.id then return end
    if NET.lobby.started then NET.send_to(ip, port, {t = "deny", why = "Гонка уже идёт"}); return end
    local n = 0; for _ in pairs(NET.peers) do n = n + 1 end
    if n >= 8 and not NET.peers[p.id] then NET.send_to(ip, port, {t = "deny", why = "Лобби заполнено (8 игроков)"}); return end
    p.ip = ip; p.port = port; p.last = now(); NET.peers[p.id] = p
    addlog(p.name .. " подключился"); NET.push_lobby()
  elseif t == "deny" then
    addlog("Отказ: " .. tostring(m.why)); NET.denied = m.why
  elseif t == "lobby" and not NET.host then
    NET.lobby = m.lobby
    local keep = {}
    for _, p in ipairs(m.peers) do
      if p.id == NET.me then keep[p.id] = NET.peers[NET.me]
      else
        if p.id == m.lobby.host_id then p.ip = ip; p.port = port end   -- адрес хоста — как его видим мы
        local old = NET.peers[p.id]; p.last = old and old.last or now(); keep[p.id] = p
      end
    end
    NET.peers = keep
  elseif t == "upd" then
    local p = NET.peers[m.p.id]; if p then p.name = m.p.name; p.car = m.p.car; p.color = m.p.color; p.up = m.p.up; p.last = now() end
    if NET.host then NET.push_lobby() end
  elseif t == "ping" then
    local p = NET.peers[m.id]; if p then p.last = now() end
  elseif t == "bye" then
    local p = NET.peers[m.id]
    if p then addlog(p.name .. " вышел"); NET.peers[m.id] = nil end
    if NET.lobby and m.id == NET.lobby.host_id and not NET.host then addlog("Хост закрыл игру"); NET.host_gone = true end
    if NET.host then NET.push_lobby() end
    if NET.listener and NET.listener.left then NET.listener.left(m.id) end
  elseif t == "start" then
    if not NET.host then
      for _, p in ipairs(m.peers) do if not NET.peers[p.id] and p.id ~= NET.me then p.last = now(); NET.peers[p.id] = p end end
    end
    NET.racing = true
    S.race = {mode = "net", track = m.track, laps = m.laps, weather = m.weather or "clear", bots = 0, difficulty = 2, order = m.order}
    if NET.listener and NET.listener.start then NET.listener.start(m) end
  elseif t == "fin" then
    if NET.listener and NET.listener.fin then NET.listener.fin(m) end
    if NET.host then NET.broadcast_peers(m, m.id) end
  elseif t == "go" then
    if NET.listener and NET.listener.go then NET.listener.go() end
  elseif t == "end" then
    NET.racing = false
    if NET.lobby then NET.lobby.started = false end
  end
end

local ping_t = 0
function NET.update(dt)
  NET.t = NET.t + dt
  if not Net.is_open() then return end
  for _, pk in ipairs(Net.recv()) do
    local d = pk.data
    if d:sub(1, 2) == "S|" then NET.handle_state(d, pk.ip, pk.port)
    else local m = J.decode(d); if type(m) == "table" and m.t then NET.handle(m, pk.ip, pk.port) end end
  end
  if not NET.active then return end
  ping_t = ping_t + dt
  if ping_t > 1.0 then
    ping_t = 0
    NET.broadcast_peers({t = "ping", id = NET.me})
    if not NET.host and not NET.lobby and NET.host_addr then NET.send_to(NET.host_addr.ip, NET.host_addr.port, {t = "hello", p = my_desc()}) end
    for id, p in pairs(NET.peers) do
      if not p.me and now() - (p.last or 0) > NET.TIMEOUT then
        addlog(p.name .. ": нет связи"); NET.peers[id] = nil
        if NET.listener and NET.listener.left then NET.listener.left(id) end
        if NET.lobby and id == NET.lobby.host_id then NET.host_gone = true end
        if NET.host then NET.push_lobby() end
      end
    end
  end
end

return NET
