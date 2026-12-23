-- Награды за гонку: идеальный поворот и старт, прыжок, дрифт, обгон, толчок, чистый круг, идеальный заезд.
-- Всплывают сверху по центру и складываются в деньги на экране итогов.
local S = require("res://scripts/state.lua")
local U = require("res://scripts/ui.lua")
local M = {}

local ui, toasts, st
M.total, M.counts = 0, {}

function M.start(root)
  M.total, M.counts = 0, {}
  toasts = {}
  ui = root
  st = {air = 0, drift = 0, drift_off = 0, passed = {}, watch = {}, pushed_at = {}, lap = 0, lap_bad = false, lap_off = 0, off_total = 0,
        hits = 0, resp = 0, lap_hits = 0, lap_resp = 0, corner = nil, started = false, finished = false}
end

function M.add(name, money, col)
  M.total = M.total + money
  local c = M.counts[name]; if not c then c = {n = 0, sum = 0, order = 0}; M.counts[name] = c; for _ in pairs(M.counts) do c.order = c.order + 1 end end
  c.n = c.n + 1; c.sum = c.sum + money
  if not ui then return end
  if #toasts >= 3 then local o = table.remove(toasts, 1); o.node:queue_free() end
  local node = U.add(ui, "Control", {anchor = 4, position = Vector2(0, 0), size = Vector2(1, 1)})
  U.title(node, name, -700, 0, 38, {w = 1400, h = 48, horizontal_alignment = 1, outline = true, font_color = col or U.ACCENT, italic = 0.12})
  U.title(node, "+" .. S.fmt_money(money), -700, 46, 24, {w = 1400, h = 32, horizontal_alignment = 1, outline = true})
  toasts[#toasts + 1] = {node = node, t = 0}
end

-- строка для экрана итогов: «Идеальный поворот ×4 · Прыжок ×2»
function M.summary()
  local list = {}
  for name, c in pairs(M.counts) do list[#list + 1] = {name = name, c = c} end
  table.sort(list, function(a, b) return a.c.sum > b.c.sum end)
  local parts = {}
  for i = 1, math.min(5, #list) do local e = list[i]; parts[#parts + 1] = e.name:lower() .. (e.c.n > 1 and (" ×" .. e.c.n) or "") end
  return table.concat(parts, "  ·  ")
end

local function animate(dt)
  for i = #toasts, 1, -1 do
    local t = toasts[i]; t.t = t.t + dt
    local slot = #toasts - i                    -- новые сверху
    local k = math.min(t.t / 0.18, 1)
    t.node.position = Vector2(0, -300 + slot * 92 - (1 - k) * 40)   -- якорь 4 — центр экрана
    local a = t.t > 1.8 and math.max(0, 1 - (t.t - 1.8) / 0.5) or k
    t.node.modulate = Color(1, 1, 1, a)
    if t.t > 2.3 then t.node:queue_free(); table.remove(toasts, i) end
  end
end

-- ctx: me, racers, T, NP, pt(i), right_of(i), tangent(i), curv(i), clock, racing, accel (газ игрока)
function M.update(dt, ctx)
  if not st then return end
  animate(dt)
  local me = ctx.me
  if not ctx.racing or not me or me.finished then return end
  local c = me.car; local kmh = c.kmh; local v = kmh / 3.6
  -- удары и возвраты на трассу
  local hits, resp = c.hit_count or 0, me.resp or 0
  local hit_now = hits > st.hits or resp > st.resp
  st.hits, st.resp = hits, resp
  if (c.off_road or 0) >= 0.5 and not c.airborne then st.off_total = st.off_total + dt; st.lap_off = st.lap_off + dt end
  -- идеальный старт: газ нажат сразу после «СТАРТ», а не держался заранее
  if not st.started then
    if ctx.clock < 0.1 and ctx.accel > 0.5 then st.started = true
    elseif ctx.accel > 0.5 then st.started = true; if ctx.clock < 0.45 then M.add("ИДЕАЛЬНЫЙ СТАРТ", 200) end end
  end
  -- прыжок
  if c.airborne then st.air = st.air + dt; st.air_v = kmh
  else
    if st.air > 0.35 and (st.air_v or 0) > 40 and c.global_basis.y.y > 0.8 then
      M.add(st.air > 1.0 and "ДАЛЬНИЙ ПРЫЖОК" or "ПРЫЖОК", math.floor((100 + st.air * 220) / 10) * 10)
    end
    st.air = 0
  end
  -- дрифт
  if math.abs(c.slip_angle or 0) > 0.26 and kmh > 45 and not c.airborne and (c.off_road or 0) < 0.5 then st.drift = st.drift + dt; st.drift_off = 0
  elseif st.drift > 0 then
    st.drift_off = st.drift_off + dt
    if hit_now then st.drift = 0
    elseif st.drift_off > 0.35 then
      if st.drift > 0.9 then M.add("ДРИФТ", math.floor(st.drift * 8) * 10, U.ACCENT2) end
      st.drift = 0
    end
  end
  -- поворот: вход по кривизне трассы, на выходе — оценка: без ошибок, по внутренней стороне и быстро
  local i = me.idx; local cur = math.abs(ctx.curv(i))
  local k = st.corner
  if not k and cur > 1 / 150 then
    local a, b = ctx.tangent(i - 2), ctx.tangent(i + 8)
    k = {cmax = 0, clean = true, apex = false, sum = 0, t = 0, inner = (a.x * b.z - a.z * b.x) > 0 and 1 or -1}
    st.corner = k
  end
  if k then
    k.cmax = math.max(k.cmax, cur); k.sum = k.sum + v * dt; k.t = k.t + dt
    if (c.off_road or 0) > 0.25 or hit_now or c.airborne then k.clean = false end
    local off = (c.global_position - ctx.pt(i)):dot(ctx.right_of(i)) * k.inner
    if off > ctx.T.width / 2 - 3.4 and cur > k.cmax * 0.7 then k.apex = true end
    if cur < 1 / 220 then
      if k.clean and k.t > 0.8 then
        local frac = (k.sum / k.t) / math.sqrt(9.8 * (c.grip_k or 1.7) * 0.75 / k.cmax)
        if k.apex and frac > 0.62 then M.add("ИДЕАЛЬНЫЙ ПОВОРОТ", 150)
        elseif frac > 0.85 then M.add("БЫСТРЫЙ ПОВОРОТ", 70, U.TEXT) end
      end
      st.corner = nil
    end
  end
  -- обгон (каждого соперника — раз за круг)
  for _, r in ipairs(ctx.racers) do
    if r ~= me then
      local d = me.total - r.total
      if d < -1 then st.passed[r] = st.passed[r] or {} ; st.passed[r].behind = true
      elseif d > 2 and st.passed[r] and st.passed[r].behind then
        st.passed[r].behind = false
        if st.passed[r].lap ~= me.lap and ctx.clock > 6 and v > 10 then st.passed[r].lap = me.lap; M.add("ОБГОН", 100, U.TEXT) end
      end
    end
  end
  -- толчок и «выбил с трассы»
  local p = c.pushed
  if p then
    c.pushed = nil
    for _, r in ipairs(ctx.racers) do
      if r.car == p.victim and ctx.clock - (st.pushed_at[r] or -9) > 3 and p.speed > 1.5 and ctx.clock > 3 then
        st.pushed_at[r] = ctx.clock
        M.add("ТОЛЧОК", math.floor(math.min(40 + p.speed * 20, 200) / 10) * 10)
        st.watch[r] = {t = 2.5, resp = r.resp or 0}
      end
    end
  end
  for r, w in pairs(st.watch) do
    w.t = w.t - dt
    local o = r.car
    if not is_instance_valid(o) or w.t <= 0 then st.watch[r] = nil
    elseif (o.off_road or 0) >= 0.5 or math.abs(o.slip_angle or 0) > 0.85 or (r.resp or 0) > w.resp or o.global_basis.y.y < 0.6 then
      st.watch[r] = nil; M.add("ВЫБИЛ С ТРАССЫ", 350, U.RED)
    end
  end
  -- чистый круг
  if me.lap ~= st.lap then
    if st.lap >= 1 and hits == st.lap_hits and resp == st.lap_resp and st.lap_off < 0.6 then M.add("ЧИСТЫЙ КРУГ", 500, U.GREEN) end
    st.lap, st.lap_hits, st.lap_resp, st.lap_off = me.lap, hits, resp, 0
  end
end

-- в момент финиша: последний круг и весь заезд без ошибок
function M.finish(me, laps)
  if not st or st.finished then return end
  st.finished = true
  local c = me.car
  local hits, resp = c.hit_count or 0, me.resp or 0
  if hits == st.lap_hits and resp == st.lap_resp and st.lap_off < 0.6 then M.add("ЧИСТЫЙ КРУГ", 500, U.GREEN) end
  if hits == 0 and resp == 0 and st.off_total < 1.5 then M.add("ИДЕАЛЬНЫЙ ЗАЕЗД", 1500 + 500 * laps, U.GOLD) end
end

return M
