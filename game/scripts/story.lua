-- Помощники сценария глав: ожидание точек, реплики с ожиданием, контрольные точки,
-- артобстрел, конец главы. Все функции получают корень сцены (root) — у него скрипт главы.
local S = require("res://scripts/state.lua")
local L = require("res://scripts/lib.lua")
local M = {}

function M.init(root)
  M.root = root
  M.hud = root:get_tree():get_first_node_in_group("hud")
  M.player = root:get_tree():get_first_node_in_group("player")
end

function M.node(name) return M.root:find_child(name, true) end
function M.pos(name) local n = M.node(name); return n and n.global_position or Vector3(0, 0, 0) end
function M.ally(name) return M.node(name) end

-- ждать, пока игрок не подойдёт к метке на r метров
function M.wait_near(name, r)
  local p = M.pos(name)
  while true do
    local pl = M.player
    if pl and pl.alive then
      local d = pl.global_position - p; d.y = 0
      if d:length() < r then return end
    end
    wait(0.2)
  end
end

-- ждать гибели всех противников в группе (или всех вообще)
function M.wait_clear(group, leave)
  leave = leave or 0
  while true do
    local n = 0
    for _, e in ipairs(M.root:get_tree():get_nodes_in_group(group or "enemy")) do
      if e:is_in_group("enemy") and e.visible then n = n + 1 end
    end
    if n <= leave then return end
    wait(0.5)
  end
end

function M.count_alive(group)
  local n = 0
  for _, e in ipairs(M.root:get_tree():get_nodes_in_group(group)) do
    if e:is_in_group("enemy") and e.visible then n = n + 1 end
  end
  return n
end

-- реплика и ожидание, пока её не договорят
function M.say(who, text, dur)
  M.hud:say(who, text, dur)
  wait(0.05)
  while M.hud:busy() do wait(0.1) end
end
function M.say_nowait(who, text, dur) M.hud:say(who, text, dur) end

function M.objective(t) M.hud:objective(t) end

-- контрольная точка: где возрождаться после гибели
function M.checkpoint(idx, marker)
  S.checkpoint = idx
  M.cp_marker = marker
  M.hud:hint_long("Контрольная точка", 2)
end

-- стандартная обработка гибели: затемнение и возврат к контрольной точке без перезагрузки
function M.player_died()
  local mk = M.cp_marker and M.node(M.cp_marker) or M.node("Start")
  local p = mk.global_position
  M.player:respawn(p + Vector3(0, 0.1, 0), mk.rotation.y)
  -- союзники рядом
  local i = 0
  for _, a in ipairs(M.root:get_tree():get_nodes_in_group("ally")) do
    if not a:is_dead() then i = i + 1; a:teleport(p + Vector3(i * 1.5 - 2.5, 0.1, 2.5)); a:follow() end
  end
end

-- далёкие и близкие разрывы
function M.shell(at, near)
  L.snd(M.root, near and "res://snd/explosion.wav" or L.pick({"res://snd/boom_far0.wav", "res://snd/boom_far1.wav", "res://snd/boom_far2.wav"}),
    {pos = at, vol = near and 4 or 0, unit = near and 15 or 60, maxd = 2000, life = 9})
  if near then
    L.puff(M.root, at, Vector3(0, 1, 0), "smoke"); L.puff(M.root, at, Vector3(0, 1, 0), "dust")
    local fl = OmniLight3D.new(); fl.light_color = Color(1, 0.6, 0.3, 1); fl.light_energy = 40; fl.omni_range = 20
    M.root:add_child(fl); fl.global_position = at + Vector3(0, 1.5, 0)
    local lt = Lifetime.new(); lt.time = 0.15; fl:add_child(lt)
    local pl = M.player
    if pl and pl.alive then
      local d = (pl.global_position - at):length()
      if d < 7 then pl:take_damage((7 - d) * 14, at) end
    end
  end
end

-- титр главы на чёрном экране, затем проявление
function M.intro(idx)
  local ch = S.chapters[idx]
  S.chapter = idx
  M.player:set_frozen(true)
  M.hud:fade(1, 0.01)
  wait(0.6)
  L.snd(M.root, "res://snd/stinger.wav", {vol = -4, life = 10})
  M.hud:title(ch.title, ch.sub, 5.5)
  wait(5.0)
  M.hud:fade(0, 2.5)
  M.player:set_frozen(false)
end

-- конец главы: затемнение, итог, следующая сцена
function M.finish(idx, text)
  M.player:set_frozen(true)
  M.hud:fade(1, 2.5)
  wait(3)
  M.hud:title("КОНЕЦ ФАЙЛА " .. string.format("%02d", idx), text or "", 5)
  wait(5.5)
  S.checkpoint = nil
  local nxt = S.chapters[idx + 1]
  if nxt then M.root:get_tree():change_scene_to_file(nxt.file)
  else M.root:get_tree():change_scene_to_file("res://scenes/credits.tscn") end
end

return M
