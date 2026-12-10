-- Мини-игры взлома: отмычка, кодовая панель, сейф с диском, взлом терминала.
-- Все работают поверх игры (UI.mini) и забирают ввод у игрока через P.busy.input.
local G = require("res://scripts/core/G.lua")
local U = require("res://scripts/core/util.lua")
local UI = require("res://scripts/core/ui.lua")

local MG = {}

local function panel(title, w, h)
  for _, c in ipairs(UI.mini:get_children()) do c:queue_free() end
  UI.mini.visible = true
  UI.rect(UI.mini, Vector2(-w / 2, -h / 2), Vector2(w, h), Color(0.02, 0.02, 0.03, 0.88), 4)
  UI.rect(UI.mini, Vector2(-w / 2, -h / 2), Vector2(w, 3), Color(0.86, 0.12, 0.16, 1), 4)
  UI.label(UI.mini, title, 26, Vector2(0, -h / 2 + 14), Vector2(w, 40), Color(1, 1, 1, 1), 1, 4)
end

local function close(P)
  UI.mini.visible = false
  for _, c in ipairs(UI.mini:get_children()) do c:queue_free() end
  P.busy = nil
end

local KEYS = { "0", "1", "2", "3", "4", "5", "6", "7", "8", "9" }
local function digit_of(ev)
  if ev.type ~= "key" or not ev.pressed then return nil end
  local k = ev.keycode
  for _, d in ipairs(KEYS) do
    if k == d or k == ("Kp" .. d) or k == ("Kp " .. d) then return d end
  end
  return nil
end

-- ------------------------------------------------------------- отмычка
-- n штифтов; бегунок ходит туда-сюда, нужно нажать E/ЛКМ в зелёной зоне
function MG.lockpick(P, pins, on_done)
  pins = pins or 4
  panel("ВЗЛОМ ЗАМКА", 640, 260)
  UI.label(UI.mini, "[E] / [ЛКМ] — зафиксировать штифт в зелёной зоне.   [Esc] — отмена", 17,
    Vector2(0, 80), Vector2(640, 30), Color(1, 1, 1, 0.6), 1, 4)
  local bar_w = 520
  UI.rect(UI.mini, Vector2(-bar_w / 2, -10), Vector2(bar_w, 26), Color(0.15, 0.15, 0.17, 1), 4)
  local zone = UI.rect(UI.mini, Vector2(0, -10), Vector2(60, 26), Color(0.15, 0.7, 0.3, 0.9), 4)
  local cursor = UI.rect(UI.mini, Vector2(0, -16), Vector2(6, 38), Color(1, 1, 1, 1), 4)
  local info = UI.label(UI.mini, "", 22, Vector2(0, 30), Vector2(640, 34), Color(1, 1, 1, 1), 1, 4)
  local done, t, speed = 0, 0, 1.2
  local zx, zw
  local function new_zone()
    zw = 70 - done * 10
    zx = math.random() * (bar_w - zw)
    zone.position = Vector2(-bar_w / 2 + zx, -10)
    zone.size = Vector2(zw, 26)
    speed = 1.0 + done * 0.35
    info.text = string.format("Штифт %d / %d", done + 1, pins)
  end
  new_zone()
  local x = 0
  P.busy = { name = "lockpick", anim = "lockpick" }
  P.busy.step = function(dt)
    t = t + dt * speed
    x = (math.sin(t * 2.4) * 0.5 + 0.5) * bar_w
    cursor.position = Vector2(-bar_w / 2 + x - 3, -16)
    P.illegal = 1
  end
  P.busy.input = function(ev)
    if ev.type == "key" and ev.pressed and ev.keycode == "Escape" then close(P) return true end
    local hit = (ev.type == "key" and ev.pressed and ev.keycode == "E") or (ev.type == "mouse_button" and ev.pressed)
    if hit then
      if x >= zx and x <= zx + zw then
        done = done + 1
        if done >= pins then
          close(P)
          UI.notify("Замок открыт")
          on_done(true)
        else
          new_zone()
        end
      else
        done = math.max(0, done - 1)
        new_zone()
        G.noise(P.pos(), 3, "coin")
        info.text = "Сорвалось! Штифт " .. (done + 1) .. " / " .. pins
      end
    end
    return true
  end
end

-- ------------------------------------------------------------- кодовая панель
function MG.keypad(P, code, title, on_done)
  panel(title or "КОДОВЫЙ ЗАМОК", 520, 300)
  UI.label(UI.mini, "Цифры 0–9 — ввод,  Backspace — стереть,  Enter — подтвердить,  Esc — отмена", 16,
    Vector2(0, 100), Vector2(520, 30), Color(1, 1, 1, 0.6), 1, 4)
  local disp = UI.label(UI.mini, "", 54, Vector2(0, -40), Vector2(520, 70), Color(0.3, 1, 0.5, 1), 1, 4)
  local msg = UI.label(UI.mini, "", 20, Vector2(0, 40), Vector2(520, 30), Color(1, 1, 1, 0.8), 1, 4)
  local hint = P.known_codes and P.known_codes[code]
  if hint then msg.text = "Известный код: " .. hint end
  local cur = ""
  local function show()
    local s = cur .. string.rep("_", math.max(0, #code - #cur))
    disp.text = s:gsub(".", "%0 ")
  end
  show()
  P.busy = { name = "keypad", anim = "work" }
  P.busy.input = function(ev)
    if ev.type ~= "key" or not ev.pressed then return true end
    if ev.keycode == "Escape" then close(P) return true end
    local d = digit_of(ev)
    if d and #cur < #code then cur = cur .. d end
    if ev.keycode == "Backspace" then cur = cur:sub(1, -2) end
    if ev.keycode == "Enter" or ev.keycode == "KpEnter" or #cur == #code then
      if cur == code then
        disp.font_color = Color(0.3, 1, 0.5, 1)
        close(P)
        UI.notify("Код принят")
        on_done(true)
        return true
      elseif #cur == #code then
        msg.text = "НЕВЕРНЫЙ КОД"
        disp.font_color = Color(1, 0.2, 0.2, 1)
        cur = ""
      end
    else
      disp.font_color = Color(0.3, 1, 0.5, 1)
    end
    show()
    return true
  end
end

-- ------------------------------------------------------------- сейф
-- комбинация из 3 чисел 0..99. A/D — вращать диск (Shift — быстрее), E — зафиксировать.
-- Подсказка «на слух»: чем ближе к нужному числу, тем сильнее щелчок.
function MG.safe(P, combo, on_done)
  panel("СЕЙФ — НАБОРНЫЙ ДИСК", 640, 340)
  UI.label(UI.mini, "A / D — вращать диск (Shift — быстро),  E — зафиксировать,  Esc — отмена", 16,
    Vector2(0, 130), Vector2(640, 30), Color(1, 1, 1, 0.6), 1, 4)
  local disp = UI.label(UI.mini, "", 64, Vector2(0, -70), Vector2(640, 80), Color(1, 0.85, 0.4, 1), 1, 4)
  local fixed = UI.label(UI.mini, "", 26, Vector2(0, 10), Vector2(640, 40), Color(1, 1, 1, 0.9), 1, 4)
  local feel = UI.label(UI.mini, "", 22, Vector2(0, 55), Vector2(640, 34), Color(0.7, 0.9, 1, 1), 1, 4)
  local val, stage, got = 0, 1, {}
  local acc = 0
  local function show()
    disp.text = string.format("%02d", val)
    local parts = {}
    for i = 1, 3 do parts[i] = got[i] and string.format("%02d", got[i]) or "--" end
    fixed.text = "Комбинация:  " .. table.concat(parts, "  —  ")
    local target = combo[stage]
    if target then
      local d = math.abs(val - target)
      d = math.min(d, 100 - d)
      if d == 0 then feel.text = "*КЛАЦ* — штифт встал на место!"
      elseif d <= 2 then feel.text = "Отчётливый щелчок…"
      elseif d <= 6 then feel.text = "Слабый щелчок"
      elseif d <= 15 then feel.text = "Еле слышный шорох"
      else feel.text = "Тишина" end
      if P.known_combo then feel.text = feel.text .. "   (записка: " .. P.known_combo .. ")" end
    end
  end
  show()
  P.busy = { name = "safe", anim = "lockpick" }
  P.busy.step = function(dt)
    local dir = 0
    if Input.is_key_pressed("A") then dir = -1 end
    if Input.is_key_pressed("D") then dir = 1 end
    if dir ~= 0 then
      acc = acc + dt * (Input.is_key_pressed("Shift") and 40 or 9) * dir
      while acc >= 1 do val = (val + 1) % 100; acc = acc - 1 end
      while acc <= -1 do val = (val - 1) % 100; acc = acc + 1 end
      show()
    end
    P.illegal = 1
  end
  P.busy.input = function(ev)
    if ev.type ~= "key" or not ev.pressed then return true end
    if ev.keycode == "Escape" then close(P) return true end
    if ev.keycode == "E" then
      if val == combo[stage] then
        got[stage] = val
        stage = stage + 1
        if stage > 3 then
          close(P)
          UI.notify("Сейф открыт")
          on_done(true)
          return true
        end
      else
        got = {}
        stage = 1
        feel.text = "Механизм сбросился."
      end
      show()
    end
    return true
  end
end

-- ------------------------------------------------------------- взлом терминала
-- Подбор 4-значного кода из неповторяющихся цифр: «быки» (на месте) и «коровы» (есть, но не там).
function MG.hack(P, title, tries, on_done)
  panel(title or "ВЗЛОМ ТЕРМИНАЛА", 760, 440)
  UI.label(UI.mini, "Подберите 4-значный ключ (цифры не повторяются).  ● — цифра на месте,  ○ — цифра есть, но не там.", 16,
    Vector2(0, -170), Vector2(760, 30), Color(1, 1, 1, 0.65), 1, 4)
  UI.label(UI.mini, "Цифры — ввод,  Backspace — стереть,  Enter — проверить,  Esc — выход", 16,
    Vector2(0, 190), Vector2(760, 30), Color(1, 1, 1, 0.6), 1, 4)
  local digits = { "0", "1", "2", "3", "4", "5", "6", "7", "8", "9" }
  U.shuffle(digits)
  local code = digits[1] .. digits[2] .. digits[3] .. digits[4]
  local log = UI.label(UI.mini, "", 24, Vector2(0, -130), Vector2(760, 260), Color(0.4, 1, 0.6, 1), 1, 4)
  local inp = UI.label(UI.mini, "", 40, Vector2(0, 130), Vector2(760, 50), Color(1, 1, 1, 1), 1, 4)
  local lines, cur, left = {}, "", tries or 8
  local function show()
    inp.text = "> " .. cur .. string.rep("_", 4 - #cur) .. "      попыток: " .. left
    log.text = table.concat(lines, "\n")
  end
  show()
  P.busy = { name = "hack", anim = "work" }
  P.busy.step = function(dt) P.illegal = 0.5 end
  P.busy.input = function(ev)
    if ev.type ~= "key" or not ev.pressed then return true end
    if ev.keycode == "Escape" then close(P) return true end
    local d = digit_of(ev)
    if d and #cur < 4 and not cur:find(d, 1, true) then cur = cur .. d end
    if ev.keycode == "Backspace" then cur = cur:sub(1, -2) end
    if (ev.keycode == "Enter" or ev.keycode == "KpEnter") and #cur == 4 then
      local b, c = 0, 0
      for i = 1, 4 do
        local ch = cur:sub(i, i)
        if code:sub(i, i) == ch then b = b + 1 elseif code:find(ch, 1, true) then c = c + 1 end
      end
      left = left - 1
      table.insert(lines, string.format("%s   %s%s", cur, string.rep("●", b), string.rep("○", c)))
      while #lines > 7 do table.remove(lines, 1) end
      cur = ""
      if b == 4 then
        close(P)
        UI.notify("Доступ получен")
        on_done(true)
        return true
      elseif left <= 0 then
        close(P)
        UI.notify("Терминал заблокирован. Сработала тревога!")
        G.noise(P.pos(), 25, "alarm")
        on_done(false)
        return true
      end
    end
    show()
    return true
  end
end

return MG
