-- Интерфейс нагрудной камеры: метка REC и время записи, субтитры, задачи, подсказки,
-- красная кромка при ранении, затемнения, титры главы, пауза и экран «сигнал потерян».
local S = require("res://scripts/state.lua")
local L = require("res://scripts/lib.lua")

local subs = {}            -- очередь реплик {who, text, dur}
local cur = nil; local cur_t = 0
local hurt_a = 0; local low_hp = 0
local fade_a = 1; local fade_to = 1; local fade_rate = 1
local title_t = -1; local title_dur = 0
local hint_t = 0; local ammo_t = 0; local obj_flash = 0
local clock = 5 * 3600 + 12 * 60  -- время на камере, с
local blink = 0
local paused = false
local dead = false

local function N(p) return get_node(p) end

function _ready()
  add_to_group("hud")
  N("Pause").visible = false
  N("Dead").visible = false
  N("Title").modulate = Color(1, 1, 1, 0); N("TitleSub").modulate = Color(1, 1, 1, 0)
  N("Dot").visible = S.crosshair
  N("Pause/Resume"):connect("pressed", function() set_pause(false) end)
  N("Pause/Restart"):connect("pressed", function()
    set_pause(false); S.checkpoint = nil; get_tree():reload_current_scene() end)
  N("Pause/Checkpoint"):connect("pressed", function()
    set_pause(false); get_tree():reload_current_scene() end)
  N("Pause/Menu"):connect("pressed", function()
    set_pause(false); S.checkpoint = nil; get_tree():change_scene_to_file("res://scenes/menu.tscn") end)
  local sl = N("Pause/Sens"); sl.value = S.sens
  sl:connect("value_changed", function(v) S.sens = v; N("Pause/SensLabel").text = string.format("Чувствительность мыши: %.2f", v) end)
  N("Pause/SensLabel").text = string.format("Чувствительность мыши: %.2f", S.sens)
  local cb = N("Pause/Cross"); cb.button_pressed = S.crosshair
  cb:connect("toggled", function(on) S.crosshair = on; N("Dot").visible = on end)
end

function set_clock(h, m) clock = h * 3600 + m * 60 end

-- реплика: кто, текст, длительность (по умолчанию — по длине текста)
function say(who, text, dur)
  subs[#subs + 1] = {who = who, text = text, dur = dur or math.max(2.4, utf8.len(text) * 0.065)}
end
function busy() return cur ~= nil or #subs > 0 end
function clear_subs() subs = {}; cur = nil; N("Subs").text = "" end

function objective(t)
  N("Objective").text = t
  obj_flash = 3
  L.snd(self, "res://snd/radio_on.wav", {vol = -14})
end

function hint(t) N("Hint").text = t; hint_t = 0.15 end
function hint_long(t, d) N("Hint").text = t; hint_t = d or 4 end

function title(a, b, dur)
  N("Title").text = a; N("TitleSub").text = b or ""; title_t = 0; title_dur = dur or 6
end

function fade(to, dur) fade_to = to; fade_rate = 1 / math.max(dur or 1, 0.01) end
function fade_value() return fade_a end

function hurt(k) hurt_a = math.min(hurt_a + k, 0.85) end
function set_low(v) low_hp = v end

function show_ammo(mag, reserve, mode)
  N("Ammo").text = string.format("%d / %d   %s", mag, reserve, mode == 1 and "АВТ" or "ОД")
  ammo_t = 3
end

function death()
  dead = true
  N("Dead").visible = true; N("Dead").modulate = Color(1, 1, 1, 0)
end
function revive() dead = false; N("Dead").visible = false end

function set_pause(on)
  paused = on; S.paused = on
  N("Pause").visible = on
  Engine.time_scale = on and 0 or 1
  Input.mouse_mode = on and Input.MOUSE_MODE_VISIBLE or Input.MOUSE_MODE_CAPTURED
end
function is_paused() return paused end

local function two(n) return string.format("%02d", n) end

function _process(dt)
  local real = 1 / 60
  if Input.is_action_just_pressed("pause") and not S.no_pause then set_pause(not paused) end
  if paused then return end

  -- время на камере и мигающая точка REC
  clock = clock + dt
  blink = blink + dt
  local c = math.floor(clock)
  N("RecDot").visible = (blink % 1.0) < 0.6
  N("RecTime").text = "ТК-7  S/N 0417        14.03.2026  " .. two(c // 3600 % 24) .. ":" .. two(c // 60 % 60) .. ":" .. two(c % 60)

  -- субтитры
  if not cur and #subs > 0 then cur = table.remove(subs, 1); cur_t = 0
    if cur.who == "Гранит" or cur.who == "Рация" or cur.who:find("Шмель") then L.snd(self, "res://snd/radio_on.wav", {vol = -10}) end
  end
  if cur then
    cur_t = cur_t + dt
    local txt = cur.text
    if S.subtitles then N("Subs").text = (cur.who ~= "" and (cur.who .. ":  ") or "") .. txt else N("Subs").text = "" end
    if cur_t > cur.dur then cur = nil; N("Subs").text = "" end
  end

  -- задача: мигает после обновления
  if obj_flash > 0 then obj_flash = obj_flash - dt
    local a = 0.6 + 0.4 * math.abs(math.sin(obj_flash * 6))
    N("Objective").modulate = Color(1, 0.9, 0.6, a)
  else N("Objective").modulate = Color(1, 1, 1, 0.75) end

  hint_t = hint_t - dt; if hint_t <= 0 then N("Hint").text = "" end
  ammo_t = ammo_t - dt; N("Ammo").modulate = Color(1, 1, 1, clamp(ammo_t, 0, 1) * 0.85)

  -- ранение
  hurt_a = math.max(hurt_a - dt * 0.6, 0)
  local pulse = low_hp > 0 and (0.25 + 0.15 * math.sin(blink * 7)) * low_hp or 0
  N("Hurt").color = Color(0.45, 0, 0, math.max(hurt_a, pulse))

  -- затемнение
  fade_a = move_toward(fade_a, fade_to, fade_rate * dt)
  N("Fade").color = Color(0, 0, 0, fade_a)

  -- титры главы
  if title_t >= 0 then
    title_t = title_t + dt
    local a = clamp(math.min(title_t / 1.2, (title_dur - title_t) / 1.2), 0, 1)
    N("Title").modulate = Color(1, 1, 1, a); N("TitleSub").modulate = Color(1, 1, 1, a * 0.8)
    if title_t > title_dur then title_t = -1 end
  end

  if dead then local m = N("Dead").modulate; N("Dead").modulate = Color(1, 1, 1, math.min(m.a + dt * 0.7, 1)) end
end
