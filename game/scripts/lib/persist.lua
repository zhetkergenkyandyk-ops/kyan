-- Лучшие результаты за сеанс игры (модули Lua живут между перезапусками сцены).
local M = {best = {}}
function M.record(id, score, rank, time)
  local b = M.best[id]
  if not b or score > b.score then M.best[id] = {score = score, rank = rank, time = time} end
  return M.best[id]
end
function M.get(id) return M.best[id] end
return M
