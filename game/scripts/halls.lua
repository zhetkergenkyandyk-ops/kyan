-- залы на этажах: гости за столиками и коты-бариста, которые их обслуживают
local D = require("scripts/data")
local S = require("scripts/save").data
local K = require("scripts/stock")
local E = require("scripts/econ")
local H = {floor = {}, work = {}}
local rnd = math.random

local function own(id) return S["own_" .. id] == 1 end
function H.open(f) return f == 1 or (S.floors or 1) >= f end
function H.tables(f) return H.open(f) and (S["tables_" .. f] or 0) or 0 end
function H.hired(b) return S["barista_" .. b] == 1 end
-- бариста расходятся по этажам поровну
function H.staff()
  local at, n = {}, {}
  for f = 2, D.TOP do n[f] = 0 end
  for _, b in ipairs(D.BARISTAS) do
    if H.hired(b.id) and H.open(2) then
      local f = 2
      for k = 3, D.TOP do if H.open(k) and n[k] < n[f] then f = k end end
      n[f] = n[f] + 1; at[#at + 1] = {b = b, f = f, n = n[f]}
    end
  end
  return at
end
function H.wages() local w = 0; for _, a in ipairs(H.staff()) do w = w + a.b.wage end; return w end

function H.reset()
  H.floor = {}; H.work = {}
  for f = 2, D.TOP do
    H.floor[f] = {seats = {}, came = 0}
    for i = 1, 4 do H.floor[f].seats[i] = {next = 1 + i * 1.5 + rnd() * 3} end
  end
end
H.reset()

-- все гости на сегодня уже были
function H.done(f) return H.floor[f].came >= H.tables(f) * D.ECON.quota end
function H.waiting(f) local n = 0; for i = 1, H.tables(f) do local g = H.floor[f].seats[i].g; if g and g.state == "wait" then n = n + 1 end end; return n end

-- чем напоить: из того, что есть на складе, берём самое обильное с нужным вкусом
function H.pick(want)
  local best
  for _, x in ipairs(D.ING) do
    if K.have(x.id) > 0 then
      for _, k in ipairs(x.tags) do if k == want and (not best or K.have(x.id) > K.have(best.id)) then best = x end end
    end
  end
  return best
end

-- вещи в зале: каждая добавляет 5% к ценам и чаевым на этом этаже
function H.cozy(f)
  local k = 1
  for _, d in ipairs(D.HDECOR) do if d.f == f and own("h_" .. d.id) then k = k + .05 end end
  return k
end

-- подать напиток; возвращает выручку или nil, если на складе пусто
function H.serve(f, i, news, byhand)
  local g = H.floor[f].seats[i].g
  if not g or g.state ~= "wait" then return nil end
  local x = H.pick(g.want)
  if not x then return nil end
  K.take(x.id)
  local tags = {}; for _, k in ipairs(x.tags) do tags[k] = true end
  local price = floor((x.cost + D.ECON.hall) * D.FLOORS[f].bonus * math.min(E.news(tags, news), D.ECON.cap) * (own("machine") and D.ECON.machine or 1) * E.cozy() * H.cozy(f) + .5)
  local tip = floor(g.pat * 2 * (own("radio") and D.ECON.radio or 1) * (byhand and 2 or 1) * E.cozy() * H.cozy(f) + .5)
  S.stars = S.stars + 1
  g.state = "happy"; g.t = 0
  S.coins = S.coins + price + tip; S.made = S.made + 1
  return price + tip
end

-- tastes: какие вкусы вообще можно приготовить; guests: кто заходит
function H.update(dt, news, tastes)
  local ev = {}
  for f = 2, D.TOP do
    for i = 1, H.tables(f) do
      local s = H.floor[f].seats[i]
      local g = s.g
      if not g then
        s.next = s.next - dt
        if s.next <= 0 and H.floor[f].came < H.tables(f) * D.ECON.quota then
          H.floor[f].came = H.floor[f].came + 1
          local who = D.GUESTS[rnd(#D.GUESTS)]
          local want = tastes[rnd(#tastes)]
          for _, n in ipairs(news or {}) do if n.up and rnd() < .25 then for _, k in ipairs(tastes) do if k == n.tag then want = k end end end end
          s.g = {id = who.id, base = who.base, wear = D.dress(who), name = who.name, want = want, pat = 1, state = "wait", t = 0}
        end
      else
        g.t = g.t + dt
        if g.state == "wait" then
          g.pat = g.pat - dt / (own("cushion") and 55 or 36)
          if g.pat <= 0 then g.state = "sad"; g.t = 0 end
        elseif g.t > (g.state == "out" and .8 or 2.2) then
          if g.state == "out" then s.g = nil; s.next = 4 + rnd() * 8 else g.state = "out"; g.t = 0 end
        end
      end
    end
  end
  -- бариста: свободный идёт к самому нетерпеливому
  for n, a in ipairs(H.staff()) do
    local w = H.work[a.b.id] or {t = 0}; H.work[a.b.id] = w
    w.f = a.f
    local seats = H.floor[a.f].seats
    if w.seat then
      local g = seats[w.seat].g
      if not g or g.state ~= "wait" or g ~= w.g then w.seat = nil; w.g = nil
      else
        w.t = w.t + dt
        if w.t >= a.b.speed then
          local earn = H.serve(a.f, w.seat, news, false)
          if earn then ev[#ev + 1] = {f = a.f, i = w.seat, earn = earn} end
          w.seat = nil; w.g = nil
        end
      end
    end
    if not w.seat then
      local best, bp
      for i = 1, H.tables(a.f) do
        local g = seats[i].g
        if g and g.state == "wait" and H.pick(g.want) then
          local taken = false
          for _, o in pairs(H.work) do if o.g == g then taken = true end end
          if not taken and (not bp or g.pat < bp) then best, bp = i, g.pat end
        end
      end
      if best then w.seat = best; w.g = seats[best].g; w.t = 0; w.need = a.b.speed end
    end
  end
  return ev
end
return H
