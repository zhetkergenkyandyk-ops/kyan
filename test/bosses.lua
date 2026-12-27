-- Бот сражается с каждым хранителем: проверка, что босса можно победить
-- его же механикой. Урон выключен, но каждое попадание считается.
--   lua5.4 test/bosses.lua [-v]
package.path = (arg[0]:match("^(.*)/[^/]*$") or ".") .. "/?.lua;" .. package.path
local H = require("harness")
H.game()
local A, g = H.api, H.api.g
local DT = 1 / 60
local verbose = arg[1] == "-v"

local function dist(ax, az, bx, bz) return math.sqrt((ax - bx) ^ 2 + (az - bz) ^ 2) end

local function move(x, z, stop)
  local p = g.player
  local dx, dz = x - p.x, z - p.z
  local d = math.sqrt(dx * dx + dz * dz)
  H.keys.move_right, H.keys.move_left, H.keys.move_forward, H.keys.move_back = nil, nil, nil, nil
  if d < (stop or 0.3) then return d end
  dx, dz = dx / d, dz / d
  local h = A.camS.h + A.camS.yawOff
  local ix, iy = dx * math.cos(h) + dz * math.sin(h), dx * math.sin(h) - dz * math.cos(h)
  H.keys.move_right, H.keys.move_left = math.max(0, ix), math.max(0, -ix)
  H.keys.move_forward, H.keys.move_back = math.max(0, iy), math.max(0, -iy)
  return d
end

local function tap(a) H.just[a] = true H.keys[a] = true end

local function step()
  H.frame(DT)
  H.keys.jump = H.hold or nil
  H.keys.fire, H.keys.pound, H.keys.light, H.keys.dash = nil, nil, nil, nil
end

local function jump() local p = g.player if p.ground then tap("jump") H.hold = true end end

local function jumpWaves(boss)
  local p = g.player
  for _, v in ipairs(boss.kit.waves) do
    local d = dist(p.x, p.z, v.x, v.z) - v.r
    if d > 0 and d < v.speed * 0.22 and p.ground then jump() end
  end
end

local policies = {}

function policies.drummer(boss, mem)
  local p = g.player
  local st = boss.state()
  local gold = boss.golden()
  if st == "stun" then
    local d = move(0, -6.4, 0.3)
    if d < 1.6 then tap("fire") end
  elseif gold and not gold.dead and gold.state == "lie" then
    if move(gold.x, gold.z, 0.8) < 1.8 then tap("fire") end
  else
    local t = g.time
    move(math.sin(t * 0.7) * 5, 4 + math.cos(t * 0.9) * 2)
    jumpWaves(boss)
  end
end

function policies.frog(boss, mem)
  local st = boss.state()
  if st == "tired" then
    local d = move(boss.wx, boss.wz, 2.6)
    if d < 3.6 then tap("fire") end
  else
    local t = g.time
    move(math.sin(t * 1.3) * 9, math.cos(t * 1.3) * 9)
    jumpWaves(boss)
  end
end

function policies.beetle(boss, mem)
  if not boss.wx then return end
  local p = g.player
  local st = boss.state()
  if st == "stun" then
    local bx, bz = boss.wx, boss.wz
    -- цель — коллайдер на спине жука
    local back
    for _, c in ipairs(g.world.dynamic) do if c.onPound and c.on then back = c end end
    if back then
      local d = move(back.x, back.z, 0.3)
      if p.ground and d < 4.2 and d > 1.6 then jump() end
      if not p.ground and d < 1.9 and p.y > back.y + back.hy + 0.2 and p.vy < 3 then tap("pound") H.hold = false end
      if p.ground and d <= 1.6 then move(back.x * 2 - p.x + 2, back.z + 4) end
    end
    return
  end
  if st == "charge" then
    -- отскочить с пути в последний момент
    local d = dist(p.x, p.z, boss.wx, boss.wz)
    if mem.side then move(mem.side[1], mem.side[2]) end
    if d < 5.5 then jump() end
    return
  end
  mem.side = nil
  -- встать за ближайшим к жуку столбом, чтобы он в него врезался
  local best, bd
  for _, pl in ipairs(boss.pillars) do
    if pl.up then
      local d = dist(pl.x, pl.z, boss.wx, boss.wz)
      if d > 4 and (not bd or d < bd) then best, bd = pl, d end
    end
  end
  if best then
    local dx, dz = best.x - boss.wx, best.z - boss.wz
    local d = math.sqrt(dx * dx + dz * dz)
    local tx, tz = best.x + dx / d * 3, best.z + dz / d * 3
    move(tx, tz)
    mem.side = { best.x + dx / d * 2 + dz / d * 3, best.z + dz / d * 2 - dx / d * 3 }
  end
  jumpWaves(boss)
end

function policies.morok(boss, mem)
  local p = g.player
  local st, phase = boss.state(), boss.phase()
  if phase == 3 then
    local cx, cz = boss.center()
    move(cx, cz + 4.5, 0.4)
    if p.lightT <= 0 and dist(p.x, p.z, cx, cz) < 6.8 then tap("light") end
    for i = 0, 0 do
      -- лучи: прыгать, когда приближается
      if p.ground then
        local e = mem.ang
        local a = math.atan(p.x - cx, p.z - cz)
        if mem.beamT == nil or g.time - mem.beamT > 0.5 then
          jump() mem.beamT = g.time
        end
      end
    end
  elseif st == "stuck" then
    if move(boss.wx, boss.wz, 1.4) < 2.4 then tap("fire") end
  elseif st == "slamAim" or st == "slam" then
    local t = g.time
    move(math.sin(t * 2) * 7, 1 + math.cos(t * 2) * 5)
    jumpWaves(boss)
  else
    move(0, 2)
    jumpWaves(boss)
    for _, o in ipairs(boss.orbs()) do
      if not o.dead and o.light and not o.back and dist(o.x, o.z, p.x, p.z) < 1.9 then tap("fire") end
    end
  end
end

local ORDER = { "drummer", "frog", "beetle", "morok" }
local failed = 0
for ch = 1, 4 do
  A.closeMenu()
  local sv = A.save()
  sv.bosses = { drummer = ch > 1 or nil, frog = ch > 2 or nil, beetle = ch > 3 or nil }
  sv.seen = {}
  A.startBoss(ch)
  local n = 0
  while A.ui:talking() and n < 100 do H.press("jump") H.frame(DT) H.release("jump") n = n + 1 end
  g.god = true
  local hits = 0
  local p = g.player
  local boss = g.world.boss
  local realHurt = p.hurt
  p.hurt = function(self, gg, ...)
    if self.inv <= 0 then hits = hits + 1 self.inv = 1.5 end
  end
  local t, mem, lastHp, deaths = 0, {}, boss.hp, 0
  local won = false
  while t < 420 do
    if boss.done then won = true break end
    if p.dead then deaths = deaths + 1 while p.dead do step() end end
    if A.ui:talking() then H.press("jump") H.frame(DT) H.release("jump")
    else
      H.hold = H.hold and not p.ground
      policies[ORDER[ch]](boss, mem)
      step()
    end
    t = t + DT
    if boss.hp ~= lastHp then
      if verbose then print(string.format("   %6.1f c  hp %d  (попаданий по игроку %d)", t, boss.hp, hits)) end
      lastHp = boss.hp
    end
  end
  if won then
    print(string.format("босс %d OK    %5.1f c  попаданий %d  падений %d", ch, t, hits, deaths))
    -- после победы: реплики, открытие способности и возвращение в деревню
    for _ = 1, 4000 do
      if A.ui:talking() then H.press("jump") H.frame(DT) H.release("jump") else step() end
      if (ch < 4 and A.mode() == "hub" and not A.ui:talking()) or (ch == 4 and A.mode() == "credits") then break end
    end
    local ok = (ch < 4 and A.mode() == "hub" or A.mode() == "credits") and A.save().bosses[ORDER[ch]]
    if not ok then failed = failed + 1 print("   но переход после победы не случился: " .. A.mode()) end
  else
    failed = failed + 1
    print(string.format("босс %d FAIL  hp %d  состояние %s  игрок %.1f %.1f %.1f  попаданий %d  падений %d",
      ch, boss.hp, boss.state(), p.x, p.y, p.z, hits, deaths))
  end
  io.stdout:flush()
end
print(failed == 0 and "BOSSES OK" or ("не пройдено: " .. failed))
os.exit(failed == 0 and 0 or 1)
