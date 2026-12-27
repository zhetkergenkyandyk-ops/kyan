-- фургон: карта, арсенал, досье, альбом, шеф
local U = require("scripts/util")
local A = require("scripts/audio")
local S = require("scripts/save")
local B = require("scripts/builder")
local C = require("screens/common")
local Ars = require("scripts/arsenal")
local LOC = require("data/locations")
local DB = require("data/monsters")
local WP = require("data/weapons")
local BOSS = require("data/boss")

local M = {}
local app, panel, cam, t, scene_weapons
local tab, sel_loc, sel_wp, sel_mon, album_page = "map", "basement", "holywater", 1, 1
local tab_buttons = {}

local RED = Color(0.38, 0.06, 0.05, 1)
local DIM = Color(0.55, 0.52, 0.5, 1)
local GOLD = Color(1, 0.76, 0.32, 1)
local RC = { Color(0.8, 0.8, 0.8, 1), Color(0.45, 0.85, 0.45, 1), Color(0.38, 0.68, 1, 1), Color(0.78, 0.46, 1, 1), Color(1, 0.72, 0.2, 1) }

local function owned(id) return S.data.owned[id] == true end
local function in_loadout(id)
  for i, v in ipairs(S.data.loadout) do if v == id then return i end end
end

-- купленное оружие лежит на полках фургона
local function stock_van(root)
  if scene_weapons then scene_weapons:queue_free() end
  scene_weapons = Node.new("Node3D")
  root:add_child(scene_weapons)
  local n = 0
  for _, w in ipairs(WP) do
    if owned(w.id) then
      local side = (n % 2 == 0) and -1 or 1
      local row = math.floor(n / 2)
      local level = math.floor(row / 7)
      local m = B.model(Ars.model_path(w), Vector3(side * 0.68, 1.34 + level * 0.38, 2.05 - (row % 7) * 0.34), side * math.pi / 2, 1.35, scene_weapons)
      if w.kind == "melee" then m.rotation = Vector3(0, 0, side * 1.45) end
      n = n + 1
    end
  end
end

local show

local function money_line()
  return "Деньги: " .. U.money(S.data.money) .. "     Репутация: " .. S.data.rep .. "     Досье: " .. S.species() .. "/50     Ночь " .. S.data.day
end

------------------------------------------------------------------ вкладки
local function tab_map(p)
  for i, l in ipairs(LOC) do
    local col, row = math.floor((i - 1) / 10), (i - 1) % 10
    local lock = S.data.rep < l.rep
    U.button(p, (lock and ("[нужна репутация " .. l.rep .. "]  ") or "") .. l.name, { x = 16 + col * 262, y = 16 + row * 47, w = 254, h = 42, font = lock and 12 or 16,
      color = lock and DIM or nil, bg = l.id == sel_loc and RED or nil }, function() sel_loc = l.id A.play("click") show() end)
  end
  local l = LOC[sel_loc]
  local x = 556
  U.label(p, l.name, { x = x, y = 16, w = 660, h = 34, font = 28 })
  U.label(p, "Опасность: " .. string.rep("•", l.danger) .. string.rep("·", 5 - l.danger), { x = x, y = 56, w = 400, h = 24, font = 17, color = Color(1, 0.42, 0.3, 1) })
  U.label(p, l.desc, { x = x, y = 90, w = 660, h = 90, font = 17, wrap = true })
  U.label(p, "ШЕФ: " .. l.boss, { x = x, y = 186, w = 660, h = 92, font = 16, wrap = true, color = GOLD })
  U.label(p, "Кто здесь водится:", { x = x, y = 286, w = 400, h = 22, font = 16, color = DIM })
  for i, e in ipairs(l.pool) do
    local d = DB[e[1]]
    local known = S.data.seen[d.id] ~= nil
    U.label(p, "• " .. (known and d.name or "???  неизвестная аномалия") .. "   — " .. DB.rarity[d.r].name,
      { x = x, y = 292 + i * 24, w = 500, h = 22, font = 17, color = RC[d.r] })
  end
  if S.data.rep >= l.rep then
    U.button(p, "ПОЕХАЛИ", { anchor = U.BR, x = -20, y = -18, w = 260, h = 58, font = 26, bg = RED }, function()
      A.play("door")
      S.save()
      app.go("drive", { loc = l.id })
    end)
  else
    U.label(p, "Нужна репутация " .. l.rep .. " — приноси кадры!", { anchor = U.BR, x = -20, y = -30, w = 400, h = 24, align = 2, font = 18, color = DIM })
  end
end

local function tab_arsenal(p)
  for i, w in ipairs(WP) do
    local col, row = math.floor((i - 1) / 13), (i - 1) % 13
    local mark = in_loadout(w.id) and ("[" .. in_loadout(w.id) .. "]  ") or ""
    U.button(p, mark .. w.name .. (owned(w.id) and "" or ("  · " .. U.money(w.price))), { x = 16 + col * 292, y = 14 + row * 37, w = 284, h = 33, font = 14,
      color = owned(w.id) and nil or DIM, bg = w.id == sel_wp and RED or nil }, function() sel_wp = w.id A.play("click") show() end)
  end
  local w = WP[sel_wp]
  local x = 616
  U.label(p, w.name, { x = x, y = 16, w = 600, h = 34, font = 26 })
  local kind = { throw = "бросок", place = "ставится на пол", aura = "вокруг себя", beam = "луч (держать ЛКМ)", gun = "стрельба", melee = "ближний бой", use = "применить на цель", passive = "оберег" }
  local info = "Тип: " .. kind[w.kind]
  if w.ammo > 0 then info = info .. "     Запас на выезд: " .. w.ammo end
  if w.dmg > 0 then info = info .. "     Урон: " .. w.dmg end
  U.label(p, info, { x = x, y = 56, w = 600, h = 24, font = 15, color = DIM })
  U.label(p, w.desc, { x = x, y = 90, w = 600, h = 80, font = 18, wrap = true })
  local names = {}
  for _, d in ipairs(DB) do
    if d.weak[w.id] and S.data.seen[d.id] then names[#names + 1] = d.name end
  end
  U.label(p, "Действует на (из твоего досье): " .. (#names > 0 and table.concat(names, ", ") or "пока неизвестно"),
    { x = x, y = 180, w = 600, h = 130, font = 16, wrap = true, color = Color(0.65, 1, 0.65, 1) })
  U.label(p, "В РАЗГРУЗКЕ (до пяти):", { x = x, y = 320, w = 400, h = 22, font = 15, color = DIM })
  for i = 1, 5 do
    local id = S.data.loadout[i]
    U.label(p, i .. ".  " .. (id and WP[id].name or "—"), { x = x, y = 322 + i * 25, w = 500, h = 22, font = 17 })
  end
  if not owned(w.id) then
    U.button(p, "Купить за " .. U.money(w.price), { anchor = U.BR, x = -20, y = -18, w = 280, h = 52, font = 22, bg = S.data.money >= w.price and RED or nil }, function()
      if S.data.money < w.price then A.play("empty") return end
      S.data.money = S.data.money - w.price
      S.data.owned[w.id] = true
      if #S.data.loadout < 5 then S.data.loadout[#S.data.loadout + 1] = w.id end
      A.play("money")
      S.save()
      stock_van(app.root)
      show()
    end)
  else
    local at = in_loadout(w.id)
    U.button(p, at and "Убрать из разгрузки" or "Взять с собой", { anchor = U.BR, x = -20, y = -18, w = 280, h = 52, font = 20 }, function()
      if at then
        if #S.data.loadout > 1 then table.remove(S.data.loadout, at) end
      elseif #S.data.loadout < 5 then S.data.loadout[#S.data.loadout + 1] = w.id
      else S.data.loadout[5] = w.id end
      A.play("click")
      S.save()
      show()
    end)
  end
end

local function tab_dossier(p)
  for i, d in ipairs(DB) do
    local col, row = (i - 1) % 4, math.floor((i - 1) / 4)
    local known = S.data.seen[d.id] ~= nil
    U.button(p, i .. ". " .. (known and d.name or "???"), { x = 12 + col * 172, y = 10 + row * 39, w = 168, h = 35, font = 12,
      color = known and RC[d.r] or DIM, bg = i == sel_mon and RED or nil }, function() sel_mon = i A.play("click") show() end)
  end
  local d = DB[sel_mon]
  local known = S.data.seen[d.id] ~= nil
  local x = 712
  local img = U.image(p, "res://assets/portraits/" .. d.id .. ".jpg", { x = x, y = 12, w = 200, h = 250 })
  if not known then img.modulate = Color(0.02, 0.02, 0.02, 1) end
  U.label(p, known and d.name or "Неизвестно", { x = x + 212, y = 12, w = 300, h = 60, font = 21, wrap = true })
  U.label(p, DB.rarity[d.r].name, { x = x + 212, y = 78, w = 280, h = 22, font = 17, color = RC[d.r] })
  U.label(p, known and d.class or "?", { x = x + 212, y = 102, w = 300, h = 22, font = 15, color = DIM })
  local best = S.data.best[d.id]
  U.label(p, best and "Лучший кадр:" or "Ещё не снят", { x = x + 212, y = 132, w = 300, h = 24, font = 17, color = GOLD })
  if best then U.stars(p, best, { x = x + 340, y = 133, size = 22 }) end
  U.label(p, "Встреч: " .. (S.data.seen[d.id] or 0), { x = x + 212, y = 158, w = 300, h = 22, font = 15, color = DIM })
  if known then
    U.label(p, d.dossier, { x = x, y = 272, w = 510, h = 120, font = 15, wrap = true })
    U.label(p, "КАК НАПАДАЕТ: " .. d.attack, { x = x, y = 396, w = 510, h = 44, font = 15, wrap = true, color = Color(1, 0.6, 0.55, 1) })
    U.label(p, "ЧЕМ БРАТЬ: " .. d.hint, { x = x, y = 446, w = 510, h = 70, font = 15, wrap = true, color = Color(0.65, 1, 0.65, 1) })
  else
    local where = {}
    for _, l in ipairs(LOC) do
      for _, e in ipairs(l.pool) do if e[1] == d.id then where[#where + 1] = l.name end end
    end
    U.label(p, "Досье пустое. Ходят слухи, что встречается здесь:\n" .. table.concat(where, ", "), { x = x, y = 272, w = 510, h = 140, font = 16, wrap = true })
  end
end

local function tab_album(p)
  local list = S.data.album
  if #list == 0 then
    U.label(p, "Альбом пуст. Ни одного кадра!", { anchor = U.C, w = 700, h = 30, align = 1, font = 22, color = DIM })
    return
  end
  local per = 8
  local pages = math.ceil(#list / per)
  album_page = U.clamp(album_page, 1, pages)
  for k = 1, per do
    local e = list[#list - (album_page - 1) * per - k + 1]
    if e then
      local col, row = (k - 1) % 4, math.floor((k - 1) / 4)
      local card = U.rect(p, { x = 24 + col * 302, y = 16 + row * 246, w = 288, h = 234, color = Color(0.9, 0.88, 0.82, 1) })
      U.image(card, e.f, { x = 8, y = 8, w = 272, h = 162, stretch = 0 })
      local d = DB[e.m]
      U.label(card, d.name, { x = 8, y = 174, w = 272, h = 20, align = 1, font = 14, color = Color(0.1, 0.05, 0.05, 1), outline = false })
      U.stars(card, e.s, { x = 30, y = 201, size = 22 })
      U.label(card, U.money(e.v), { x = 150, y = 200, w = 130, h = 24, align = 2, font = 17, color = Color(0.6, 0.35, 0, 1), outline = false })
    end
  end
  if pages > 1 then
    U.button(p, "< раньше", { anchor = U.BC, x = -140, y = -10, w = 160, h = 38, font = 16 }, function() album_page = album_page % pages + 1 show() end)
    U.label(p, album_page .. " / " .. pages, { anchor = U.BC, y = -16, w = 100, h = 22, align = 1, font = 16 })
    U.button(p, "новее >", { anchor = U.BC, x = 140, y = -10, w = 160, h = 38, font = 16 }, function() album_page = (album_page - 2) % pages + 1 show() end)
  end
end

local boss_line
local function tab_boss(p)
  boss_line = boss_line or (S.species() >= 50 and BOSS.final or U.pick(BOSS.idle))
  U.label(p, BOSS.name, { x = 40, y = 30, w = 700, h = 34, font = 28, color = GOLD })
  U.label(p, "«" .. boss_line .. "»", { x = 40, y = 80, w = 700, h = 160, font = 24, wrap = true })
  U.button(p, "Ещё что-нибудь, шеф?", { x = 40, y = 250, w = 300, h = 46, font = 18 }, function() boss_line = U.pick(BOSS.idle) show() end)
  local d = S.data
  local lines = { "Выездов: " .. d.runs, "Сделано кадров: " .. d.shots, "Заработано: " .. U.money(d.earned), "Видов в архиве: " .. S.species() .. " из 50",
    "Терял сознание: " .. d.deaths }
  for i, v in ipairs(lines) do U.label(p, v, { x = 40, y = 290 + i * 34, w = 500, h = 26, font = 19 }) end
  local by = { 0, 0, 0, 0, 0 }
  local all = { 0, 0, 0, 0, 0 }
  for _, m in ipairs(DB) do
    all[m.r] = all[m.r] + 1
    if d.best[m.id] then by[m.r] = by[m.r] + 1 end
  end
  U.label(p, "АРХИВ РЕДАКЦИИ", { x = 700, y = 300, w = 400, h = 24, font = 18, color = DIM })
  for i = 1, 5 do
    U.label(p, DB.rarity[i].name .. ":  " .. by[i] .. " / " .. all[i], { x = 700, y = 306 + i * 30, w = 400, h = 26, font = 19, color = RC[i] })
  end
end

local TABS = { { "map", "КАРТА", tab_map }, { "arsenal", "АРСЕНАЛ", tab_arsenal }, { "dossier", "ДОСЬЕ", tab_dossier }, { "album", "АЛЬБОМ", tab_album }, { "boss", "ШЕФ", tab_boss } }
local money_label

show = function()
  U.clear(panel)
  for _, tb in ipairs(TABS) do
    tab_buttons[tb[1]].color_normal = tb[1] == tab and RED or Color(0.09, 0.08, 0.09, 0.92)
    if tb[1] == tab then tb[3](panel) end
  end
  money_label.text = money_line()
end

function M.start(a, o)
  app, t = a, 0
  if o and o.tab then tab = o.tab end
  boss_line = nil
  local root = a.root
  B.attach(root)
  C.night(root, { fogd = 0.02, amb = 0.22 })
  C.moon(root, 0.45)
  B.block(Vector3(0, -0.5, 0), Vector3(80, 1, 80), { tex = "asphalt_02", scale = 0.3 })
  B.model("res://assets/models/van.glb", Vector3(0, 0, 0), 0)
  B.light(Vector3(0, 2.2, 1.2), Color(1.0, 0.8, 0.55), 2.4, 5, false, true)
  B.light(Vector3(-4, 3.5, 4), Color(1.0, 0.7, 0.36), 4, 10, true)
  for i = 1, 24 do
    local x = -20 + i * 1.7
    B.prop(U.pick({ "dead_tree_trunk", "tree_stump_01", "trashbag", "Barrel_01", "boulder_01" }), x, -9 - math.random() * 6, math.random() * 6, 0, false)
  end
  scene_weapons = nil
  stock_van(root)
  cam = C.camera(root, Vector3(0.4, 1.85, 5.2), Vector3(0, 1.35, 0), 52)

  local ui = a.ui
  tab_buttons = {}
  for i, tb in ipairs(TABS) do
    tab_buttons[tb[1]] = U.button(ui, tb[2], { x = 16 + (i - 1) * 166, y = 12, w = 158, h = 44, font = 19 }, function()
      tab = tb[1]
      A.play("click")
      show()
    end)
  end
  U.button(ui, "В меню", { anchor = U.TR, x = -16, y = 12, w = 140, h = 44, font = 17 }, function() S.save() app.go("menu") end)
  money_label = U.label(ui, "", { x = 20, y = 64, w = 1100, h = 24, font = 17, color = GOLD })
  panel = U.rect(ui, { anchor = U.BC, y = -12, w = 1248, h = 610, color = Color(0.035, 0.03, 0.035, 0.88) })
  A.loop("amb", "amb_menu", -6)
  Input.set_mouse_mode(0)
  show()
end

function M.update(dt)
  t = t + dt
  B.animate_current(dt)
  cam.position = Vector3(0.4 + math.sin(t * 0.17) * 0.35, 1.85, 5.2)
  cam:look_at(Vector3(0, 1.35, 0))
end

M.debug = { tab = function(n) tab = n show() end, select = function(loc, wp, mon) sel_loc = loc or sel_loc sel_wp = wp or sel_wp sel_mon = mon or sel_mon show() end }

return M
