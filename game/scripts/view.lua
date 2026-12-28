-- Всё трёхмерное: этаж со стенами, мебель, люди из деталей, камера, маршруты, кабинет найма.
local D = require("scripts/data")
local G = require("scripts/gen")
local GEOM = require("scripts/geom")
local sim = require("scripts/sim")

local V = {}
local floor, min, max, abs, sin, cos, pi, atan = math.floor, math.min, math.max, math.abs, math.sin, math.cos, math.pi, math.atan
local T = D.TILE
local ROOM = 200                -- где стоит кабинет найма

V.floor = 1
V.turn = 0                      -- поворот камеры 0..3
V.zoom = 1
V.panx, V.panz = 0, 0
V.room = nil                    -- кандидат в кабинете найма
V.shift = 0                     -- сдвиг картинки (пиксели) из-за боковой панели

local world, roomRoot, cam
local roots = {}
local workerNodes, itemNodes, dots, grid = {}, {}, {}, nil
local shownKey, pathKey = "", ""
local ghost, hover, ring
local yawNow, shiftNow = 0.62, 0

-- ====================================================================== кирпичики
local function node(parent, x, y, z)
  local n = Node3D.new()
  if x then n.position = Vector3(x, y, z) end
  parent:add_child(n)
  return n
end

local function box(parent, x, y, z, sx, sy, sz, color)
  local m = MeshInstance3D.new()
  m.mesh = "BoxMesh"
  m.size = Vector3(sx, sy, sz)
  m.albedo_color = Color(color)
  m.roughness = 0.9
  m.position = Vector3(x, y, z)
  parent:add_child(m)
  return m
end

local function textured(parent, x, y, z, sx, sy, sz, finish)
  local m = box(parent, x, y, z, sx, sy, sz, "#ffffff")
  m.albedo_texture = "res://tex/floor_" .. finish .. ".png"
  m.uv1_triplanar = true
  m.uv1_scale = Vector3(0.5, 0.5, 0.5)
  m.uv1_offset = Vector3((x * 0.5) % 1, (z * 0.5) % 1, 0)
  m.roughness = (finish == "tile") and 0.35 or (finish:sub(1, 6) == "carpet" and 1.0 or 0.6)
  return m
end

local function model(parent, path, x, y, z, ry)
  local m = MeshInstance3D.new()
  m.mesh = 9
  m.mesh_file = path
  if x then m.position = Vector3(x, y, z) end
  if ry then m.rotation = Vector3(0, ry, 0) end
  parent:add_child(m)
  return m
end
local function prop(parent, id, x, y, z, ry) return model(parent, "res://models/" .. id .. ".glb", x, y, z, ry) end

-- ====================================================================== звери
local CLIP_PROP = { phone = "prop_phone", drink = "prop_cup", eat = "prop_bun" }

function V.person(parent, look, clip)
  local root = node(parent)
  local p = { root = root, parts = {}, props = {}, clip = clip or "idle" }
  local function add(name, color, pattern)
    local m = model(root, "res://models/animals/" .. name .. ".glb")
    if color then m.albedo_color = Color(color); m.roughness = 0.82 end
    if pattern then m.albedo_texture = "res://tex/pat_" .. pattern .. ".png" end
    m.animation = p.clip
    p.parts[#p.parts + 1] = m
    return m
  end
  for _, part in ipairs(G.parts(look)) do add(part.model, part.color, part.pattern) end
  for c, name in pairs(CLIP_PROP) do
    local m = add(name)
    m.visible = c == p.clip
    p.props[c] = m
  end
  root.scale = Vector3(look.build, look.height, look.build)
  return p
end

function V.setClip(p, clip)
  if p.clip == clip then return end
  p.clip = clip
  for _, m in ipairs(p.parts) do m.animation = clip end
  for c, m in pairs(p.props) do m.visible = c == clip end
end

-- ====================================================================== координаты
local function dims() return sim.sizeOf(V.floor) end
function V.wx(tx) local W = dims(); return (tx - W / 2) * T end     -- tx: непрерывная координата в клетках
function V.wz(ty) local _, H = dims(); return (ty - H / 2) * T end

-- ====================================================================== этаж
local function wallSide(F, W, H, side, tall)
  local parent = roots.build
  local along = (side == "back" or side == "front") and W or H
  local ry = ({ back = 0, front = pi, left = pi / 2, right = -pi / 2 })[side]
  local function at(t, width)                       -- центр куска стены, начиная с клетки t
    local u = (t + width / 2 - along / 2) * T
    if side == "back" then return u, -H * T / 2 - 0.05
    elseif side == "front" then return u, H * T / 2 + 0.05
    elseif side == "left" then return -W * T / 2 - 0.05, u
    end
    return W * T / 2 + 0.05, u
  end
  local t = 0
  while t < along do
    if side == "left" and t == 4 then
      if tall then local x, z = at(t, 2); prop(parent, "door", x, 0, z, ry) end
      t = t + 2
    elseif tall and t % 5 == 2 and t + 2 <= along - 1 and not (side == "left" and t + 1 >= 4 and t <= 5) then
      local x, z = at(t, 2)
      prop(parent, "window", x, 0, z, ry)
      t = t + 2
    else
      local x, z = at(t, 1)
      prop(parent, tall and "wall" or "curb", x, 0, z, ry)
      t = t + 1
    end
  end
end

local function buildFloor()
  if roots.build then roots.build:queue_free() end
  roots.build = node(world)
  local r = roots.build
  local F = sim.S.floors[V.floor]
  local W, H = dims()
  box(r, 0, -0.17, 0, W * T + 0.3, 0.14, H * T + 0.3, "#5d574f")
  textured(r, 0, -0.06, 0, W * T, 0.12, H * T, F.finish)
  for k, fin in pairs(F.paint) do
    local x, y = k % W, k // W
    textured(r, V.wx(x + 0.5), 0.001, V.wz(y + 0.5), T, 0.004, T, fin)
  end
  -- дальние от камеры стены — высокие, ближние — низкий бортик
  local yaw = 0.62 + V.turn * pi / 2
  local bx, bz = sin(yaw), cos(yaw)
  wallSide(F, W, H, "back", bz > 0)
  wallSide(F, W, H, "front", bz < 0)
  wallSide(F, W, H, "left", bx > 0)
  wallSide(F, W, H, "right", bx < 0)
  -- столбики в углах
  for _, c in ipairs({ { -1, -1 }, { 1, -1 }, { -1, 1 }, { 1, 1 } }) do
    local tallx = (c[1] < 0 and bx > 0) or (c[1] > 0 and bx < 0)
    local tallz = (c[2] < 0 and bz > 0) or (c[2] > 0 and bz < 0)
    local h = (tallx or tallz) and 1.59 or 0.09
    box(r, c[1] * (W * T / 2 + 0.05), h / 2, c[2] * (H * T / 2 + 0.05), 0.12, h, 0.12, "#8d8577")
  end
  -- улица
  box(r, 0, -0.45, 0, 60, 0.3, 60, "#3a4150")
end

local function itemPos(it)
  local fp = sim.foot(it.id, it.rot)
  return V.wx(it.x + fp.W / 2), V.wz(it.y + fp.H / 2)
end

local function buildItems()
  if roots.items then roots.items:queue_free() end
  roots.items = node(world)
  itemNodes = {}
  for _, it in ipairs(sim.S.floors[V.floor].items) do
    local x, z = itemPos(it)
    prop(roots.items, it.id, x, 0, z, it.rot * pi / 2)
    if it.broken then
      box(roots.items, x, GEOM[it.id].h + 0.2, z, 0.07, 0.2, 0.07, "#e26a5e").cast_shadow = false
      box(roots.items, x, GEOM[it.id].h + 0.04, z, 0.07, 0.07, 0.07, "#e26a5e").cast_shadow = false
    end
    -- уровень улучшения: золотые точки перед столом
    for i = 1, it.level - 1 do
      local fp = sim.foot(it.id, it.rot)
      box(roots.items, x - 0.18 + i * 0.09, 0.012, z + fp.H * T / 2 - 0.06, 0.05, 0.016, 0.05, "#e0b65c")
    end
    itemNodes[#itemNodes + 1] = it
  end
end

local function floorKey()
  local F = sim.S.floors[V.floor]
  local W, H = dims()
  local n = 0
  for k, v in pairs(F.paint) do n = n + k * 31 + #v end
  return V.floor .. ":" .. W .. "x" .. H .. ":" .. F.finish .. ":" .. n .. ":" .. V.turn
end
local function itemsKey()
  local t = { floorKey() }
  for _, it in ipairs(sim.S.floors[V.floor].items) do
    t[#t + 1] = it.id .. it.x .. "," .. it.y .. "," .. it.rot .. "," .. it.level .. (it.broken and "!" or "")
  end
  return table.concat(t, ";")
end

-- ====================================================================== камера
local function viewDir()
  local p = 0.86
  return sin(yawNow) * cos(p), sin(p), cos(yawNow) * cos(p)
end

-- размер окна в пикселях: точка взгляда всегда проецируется в центр экрана
local look = { 0, 0.35, 0 }
function V.viewport()
  local off = cam.h_offset
  local q = cam:unproject_position(Vector3(look[1] + cos(yawNow) * off, look[2], look[3] - sin(yawNow) * off))
  if V.room then q = cam:unproject_position(Vector3(look[1], look[2], look[3])) end
  return q.x * 2, q.y * 2
end

function V.update_camera(dt, winW, winH, uiScale)
  if V.room then
    cam.projection = 0
    cam.fov = 34
    cam.h_offset = 0
    cam.position = Vector3(ROOM + 0.05, 1.5, 2.75)
    look = { ROOM, 0.82, -0.2 }
    cam:look_at(Vector3(look[1], look[2], look[3]))
    return
  end
  cam.projection = 1
  local goal = 0.62 + V.turn * pi / 2
  local diff = (goal - yawNow + pi) % (2 * pi) - pi
  yawNow = yawNow + diff * min(1, dt * 10)
  local W, H = dims()
  local c, s = abs(cos(yawNow)), abs(sin(yawNow))
  local wide = (W * c + H * s) * T
  local tall = (W * s + H * c) * T * sin(0.86) + 1.55 * cos(0.86)
  local aspect = winW / max(1, winH)
  local size = max(tall * 1.28, wide * 1.12 / aspect) / V.zoom
  cam.size = size
  shiftNow = shiftNow + (V.shift * uiScale - shiftNow) * min(1, dt * 10)
  local perPx = size / max(1, winH)
  local dx, dy, dz = viewDir()
  local tx, tz = V.panx, V.panz
  cam.h_offset = shiftNow * 0.5 * perPx
  cam.v_offset = 0
  cam.position = Vector3(tx + dx * 30, 0.35 + dy * 30, tz + dz * 30)
  look = { tx, 0.35, tz }
  cam:look_at(Vector3(tx, 0.35, tz))
end

-- сдвиг камеры «по экрану»
function V.pan(right, down)
  local r = 0.62 + V.turn * pi / 2
  V.panx = max(-8, min(8, V.panx + cos(r) * right + sin(r) * down))
  V.panz = max(-8, min(8, V.panz - sin(r) * right + cos(r) * down))
end

function V.rotate(dir)
  V.turn = (V.turn + dir) % 4
  pathKey = ""
end

-- ====================================================================== мышь
local function hitGround(mouse, y)
  local o = cam:project_ray_origin(mouse)
  local d = cam:project_ray_normal(mouse)
  if abs(d.y) < 1e-5 then return nil end
  local t = ((y or 0) - o.y) / d.y
  return o.x + d.x * t, o.z + d.z * t, o, d
end

function V.tile(mouse)                       -- клетка под мышью и непрерывные координаты в клетках
  local x, z = hitGround(mouse)
  if not x then return nil end
  local W, H = dims()
  local fx, fy = x / T + W / 2, z / T + H / 2
  local tx, ty = floor(fx), floor(fy)
  if tx < 0 or ty < 0 or tx >= W or ty >= H then return nil, nil, fx, fy end
  return tx, ty, fx, fy
end

local function hitBox(o, d, x0, y0, z0, x1, y1, z1)
  local near, far = -1e9, 1e9
  for _, a in ipairs({ { o.x, d.x, x0, x1 }, { o.y, d.y, y0, y1 }, { o.z, d.z, z0, z1 } }) do
    if abs(a[2]) < 1e-6 then
      if a[1] < a[3] or a[1] > a[4] then return nil end
    else
      local t1, t2 = (a[3] - a[1]) / a[2], (a[4] - a[1]) / a[2]
      if t1 > t2 then t1, t2 = t2, t1 end
      near, far = max(near, t1), min(far, t2)
      if near > far then return nil end
    end
  end
  return near
end

function V.pickItem(mouse)
  local _, _, o, d = hitGround(mouse)
  if not o then return nil end
  local best, found = 1e9, nil
  for _, it in ipairs(sim.S.floors[V.floor].items) do
    if not D.items[it.id].flat then
      local fp = sim.foot(it.id, it.rot)
      for _, b in ipairs(fp.body) do
        local x0, z0 = V.wx(it.x + b[1]), V.wz(it.y + b[2])
        local t = hitBox(o, d, x0, 0, z0, x0 + T, max(0.1, GEOM[it.id].h * 0.85), z0 + T)
        if t and t < best then best, found = t, it end
      end
    end
  end
  if found then return found end
  local tx, ty = V.tile(mouse)
  if tx then
    local it = sim.itemAt(V.floor, tx, ty) or sim.usersAt(V.floor, tx, ty)[1]
    return it
  end
end

function V.screen(x, y, z) return cam:unproject_position(Vector3(x, y, z)) end

-- где на экране голова сотрудника
function V.headScreen(id, up)
  local n = workerNodes[id]
  if not n then return nil end
  return V.screen(n.x, (up or 1.5) * n.h, n.z)
end

function V.pickWorker(mouse, scale)
  local best, bd = nil, 34 * scale
  for id, n in pairs(workerNodes) do
    for _, up in ipairs({ 1.2, 0.8 }) do
      local q = V.screen(n.x, up * n.h, n.z)
      local d = math.sqrt((q.x - mouse.x) ^ 2 + (q.y - mouse.y) ^ 2)
      if d < bd then best, bd = sim.workerById(id), d end
    end
  end
  return best
end

-- экранные позиции номеров остановок
function V.stopScreen(tx, ty) return V.screen(V.wx(tx + 0.5), 0.05, V.wz(ty + 0.5)) end

-- ====================================================================== призрак мебели, подсветка
function V.setGhost(id, x, y, rot, ok)
  if not id then
    if ghost then ghost.root:queue_free(); ghost = nil end
    return
  end
  local key = id .. ":" .. rot .. ":" .. tostring(ok)
  if not ghost or ghost.key ~= key then
    if ghost then ghost.root:queue_free() end
    local root = node(world)
    ghost = { root = root, key = key }
    local color = ok and "#7fd68f" or "#e8786c"
    local m = prop(root, id)
    m.rotation = Vector3(0, rot * pi / 2, 0)
    m.albedo_color = Color(color)
    m.transparency = 2
    local c = m.albedo_color
    m.albedo_color = Color(c.r, c.g, c.b, 0.65)
    m.cast_shadow = false
    local fp = sim.foot(id, rot)
    local function tile(cx, cy, col)
      local b = box(root, (cx + 0.5 - fp.W / 2) * T, 0.02, (cy + 0.5 - fp.H / 2) * T, T - 0.05, 0.02, T - 0.05, col)
      b.cast_shadow = false
    end
    for _, b in ipairs(fp.body) do tile(b[1], b[2], color) end
    if fp.use then tile(fp.use[1], fp.use[2], "#e6c36a") end
  end
  local fp = sim.foot(id, rot)
  ghost.root.position = Vector3(V.wx(x + fp.W / 2), 0, V.wz(y + fp.H / 2))
end

-- квадрат под курсором или рамка выбранного предмета: список клеток
function V.mark(cells, color)
  local key = color or ""
  for _, c in ipairs(cells or {}) do key = key .. c[1] .. "," .. c[2] .. ";" end
  if hover and hover.key == key then return end
  if hover then hover.root:queue_free(); hover = nil end
  if not cells or #cells == 0 then return end
  local root = node(world)
  hover = { root = root, key = key }
  for _, c in ipairs(cells) do
    local b = box(root, V.wx(c[1] + 0.5), 0.012, V.wz(c[2] + 0.5), T - 0.04, 0.012, T - 0.04, color)
    b.cast_shadow = false
    b.transparency = 2
    local q = b.albedo_color
    b.albedo_color = Color(q.r, q.g, q.b, 0.55)
  end
end

function V.setGrid(on)
  local key = on and floorKey() or nil
  if grid and grid.key == key then return end
  if grid then grid.root:queue_free(); grid = nil end
  if not on then return end
  local root = node(world)
  grid = { root = root, key = key }
  local W, H = dims()
  for i = 1, W - 1 do box(root, V.wx(i), 0.004, 0, 0.008, 0.004, H * T, "#4a4640").cast_shadow = false end
  for i = 1, H - 1 do box(root, 0, 0.004, V.wz(i), W * T, 0.004, 0.008, "#4a4640").cast_shadow = false end
end

-- маршрут: cells = {{x,y}}, stops = { [номер клетки] = true }
function V.setPath(cells, stops, loop, floorNo)
  if floorNo ~= V.floor then cells = nil end
  local key = ""
  if cells then
    local t = { floorKey(), loop and "o" or "-" }
    for i, c in ipairs(cells) do t[#t + 1] = c.x .. "," .. c.y .. (stops[i] and "*" or "") end
    key = table.concat(t, ";")
  end
  if key == pathKey then return end
  pathKey = key
  if roots.path then roots.path:queue_free(); roots.path = nil end
  if not cells or #cells == 0 then return end
  roots.path = node(world)
  local r = roots.path
  local function flat(b) b.cast_shadow = false; return b end
  local function seg(a, b, color, w)
    local x1, z1, x2, z2 = V.wx(a.x + 0.5), V.wz(a.y + 0.5), V.wx(b.x + 0.5), V.wz(b.y + 0.5)
    if abs(x2 - x1) > abs(z2 - z1) then flat(box(r, (x1 + x2) / 2, 0.024, (z1 + z2) / 2, abs(x2 - x1), 0.01, w, color))
    else flat(box(r, (x1 + x2) / 2, 0.024, (z1 + z2) / 2, w, 0.01, abs(z2 - z1), color)) end
  end
  for i = 1, #cells do
    local c = cells[i]
    if i < #cells then seg(c, cells[i + 1], "#7fb4e8", 0.09) end
    local size = stops[i] and 0.34 or (i == 1 and 0.22 or 0.11)
    flat(box(r, V.wx(c.x + 0.5), 0.03 + (stops[i] and 0.004 or 0), V.wz(c.y + 0.5), size, 0.012, size,
      stops[i] and "#e6c36a" or (i == 1 and "#9fe0b0" or "#7fb4e8")))
  end
  if loop and #cells > 2 then seg(cells[#cells], cells[1], "#7fb4e8", 0.09) end
end

-- ====================================================================== кабинет найма
local roomPerson, roomMood, roomTimer = nil, "sit", 0

local function buildRoom()
  local r = node(roomRoot)
  textured(r, ROOM, -0.06, 0.2, 6, 0.12, 4.4, "walnut")
  for i = -5, 5 do
    local x = ROOM + i * T
    if i == -3 then prop(r, "window", x + T / 2, 0, -1.55)
    elseif i ~= -2 then prop(r, "wall", x, 0, -1.55) end
  end
  box(r, ROOM, 2.6, -1.56, 6, 2.0, 0.08, "#cfc8bb")            -- стена выше, чтобы не было пустоты
  prop(r, "interview", ROOM, 0, 0)
  prop(r, "rug", ROOM, 0, 0)
  prop(r, "shelf", ROOM + 1.35, 0, -1.25)
  prop(r, "painting", ROOM + 0.35, 0, -1.38)
  prop(r, "ficus", ROOM - 0.65, 0, -1.2)
  prop(r, "coatrack", ROOM + 2.25, 0, -1.1)
  prop(r, "cabinet", ROOM - 2.3, 0, -1.25)
  prop(r, "cactus", ROOM - 2.5, 0.88, -1.25)
end

-- показать кандидата в кабинете (nil — закрыть кабинет)
function V.showRoom(c)
  if V.room == c then return end
  V.room = c
  if roomPerson then roomPerson.root:queue_free(); roomPerson = nil end
  if not c then return end
  local holder = node(roomRoot, ROOM, 0, -0.28)
  local p = V.person(holder, c.look, "sit")
  roomPerson = { root = holder, p = p }
  roomMood, roomTimer = "sit", 0
end

function V.roomAct(clip, t)
  if not roomPerson then return end
  roomMood, roomTimer = clip, t or 2.4
  V.setClip(roomPerson.p, clip)
end

-- ====================================================================== каждый кадр
local WORK_CLIP = { drink = "drink", eat = "eat", relax = "relax", play = "play", phone = "phone", type = "type",
  write = "write", present = "present" }

function V.reset()
  for _, n in pairs(workerNodes) do n.p.root:queue_free() end
  workerNodes = {}
  shownKey, pathKey = "", ""
  V.floor, V.panx, V.panz, V.zoom = 1, 0, 0, 1
  V.showRoom(nil)
end

function V.init(w, rr, camera)
  world, roomRoot, cam = w, rr, camera
  buildRoom()
  ring = box(world, 0, -5, 0, 0.46, 0.012, 0.46, "#e6c36a")
  ring.cast_shadow = false
end

function V.update(dt, selected)
  if roomPerson then
    if roomTimer > 0 then
      roomTimer = roomTimer - dt
      if roomTimer <= 0 then V.setClip(roomPerson.p, "sit") end
    end
  end
  if V.floor > #sim.S.floors then V.floor = 1 end
  local fk = floorKey()
  local ik = itemsKey()
  if ik ~= shownKey then
    if shownKey:match("^[^;]*") ~= fk then buildFloor() end
    buildItems()
    shownKey = ik
  end

  local alive = {}
  ring.visible = false
  for _, w in ipairs(sim.S.workers) do
    if w.floor == V.floor then
      alive[w.id] = true
      local n = workerNodes[w.id]
      if not n then
        local p = V.person(world, w.look, "idle")
        n = { p = p, angle = w.face or 0, h = w.look.height, x = V.wx(w.px), z = V.wz(w.py) }
        workerNodes[w.id] = n
      end
      local x, z, y = V.wx(w.px), V.wz(w.py), 0
      local clip, face = "idle", nil
      if w.state == "walk" then
        clip, face = "walk", w.face
      elseif w.state == "work" and w.item then
        for _, it in ipairs(sim.S.floors[V.floor].items) do
          if it.uid == w.item then
            local g = GEOM[it.id]
            clip = WORK_CLIP[g.pose] or "idle"
            face = g.face + it.rot * pi / 2
            local a = it.rot * pi / 2
            x = x + g.ox * cos(a) + g.oz * sin(a)
            z = z - g.ox * sin(a) + g.oz * cos(a)
            break
          end
        end
      elseif w.state == "sleep" then
        clip = "sleep"
      end
      if w.state == "idle" then face = 0.62 + V.turn * pi / 2 end
      if face then
        local diff = (face - n.angle + pi) % (2 * pi) - pi
        n.angle = n.angle + diff * min(1, dt * 12)
      end
      local k = min(1, dt * 18)
      if abs(n.x - x) > 1.5 or abs(n.z - z) > 1.5 then k = 1 end
      n.x, n.z = n.x + (x - n.x) * k, n.z + (z - n.z) * k
      n.p.root.position = Vector3(n.x, y, n.z)
      n.p.root.rotation = Vector3(0, n.angle, 0)
      V.setClip(n.p, clip)
      if selected == w then
        ring.visible = true
        ring.position = Vector3(n.x, 0.035, n.z)
        ring.rotation = Vector3(0, pi / 4, 0)
      end
    end
  end
  for id, n in pairs(workerNodes) do
    if not alive[id] then n.p.root:queue_free(); workerNodes[id] = nil end
  end
end

return V
