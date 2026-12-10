-- Озвучка. В движке нет звукового API, поэтому игра печатает в stdout команду
-- «@VOICE <файл> <громкость> <канал>», а лаунчер (Иллюзия тени.bat → voice_player.ps1)
-- проигрывает mp3 из assets/voice. Файлы заранее синтезированы нейроголосами Microsoft
-- (tools/voice_gen.py); имя файла — хеш FNV-1a от «голос|текст».
local G = require("res://scripts/core/G.lua")

local V = {}

-- голоса: код → {голос Microsoft, высота, темп}. Таблица продублирована в tools/voice_gen.py.
V.VOICES = {
  vera     = { "ru-RU-SvetlanaNeural", "+0Hz", "-4%" },
  valet    = { "ru-RU-DmitryNeural", "-3Hz", "-2%" },
  baron    = { "ru-RU-DmitryNeural", "-14Hz", "-10%" },
  countess = { "en-US-AvaMultilingualNeural", "-6Hz", "-6%" },
  m1 = { "en-US-AndrewMultilingualNeural", "+0Hz", "+0%" },
  m2 = { "en-US-BrianMultilingualNeural", "-4Hz", "+0%" },
  m3 = { "en-AU-WilliamMultilingualNeural", "-2Hz", "+0%" },
  m4 = { "it-IT-GiuseppeMultilingualNeural", "+0Hz", "+0%" },
  m5 = { "ko-KR-HyunsuMultilingualNeural", "-6Hz", "-4%" },
  m6 = { "ru-RU-DmitryNeural", "+4Hz", "+4%" },
  f1 = { "ru-RU-SvetlanaNeural", "+6Hz", "+4%" },
  f2 = { "en-US-EmmaMultilingualNeural", "+0Hz", "+0%" },
  f3 = { "pt-BR-ThalitaMultilingualNeural", "+0Hz", "+0%" },
  f4 = { "en-US-AvaMultilingualNeural", "+4Hz", "+2%" },
}
V.MALE = { "m1", "m2", "m3", "m4", "m5", "m6" }
V.FEMALE = { "f1", "f2", "f3", "f4" }

-- особые персонажи (по char)
V.CHAR = { valdenberg = "baron", countess = "countess", handler = "vera" }
-- говорящие по имени (UI.say из сценариев)
V.NAME = { ["Вера"] = "vera", ["Валет"] = "valet", ["Барон фон Вальденберг"] = "baron",
  ["Графиня Изабелла Морау"] = "countess" }

local FEMALE_CHARS = { countess = true, nurse = true, handler = true, waiter_f = true }

function V.is_female(char)
  if not char then return false end
  return FEMALE_CHARS[char] or char:find("_f%d") ~= nil
end

-- FNV-1a, 32 бита (совпадает с tools/voice_gen.py)
function V.hash(s)
  local h = 2166136261
  for i = 1, #s do
    h = h ~ s:byte(i)
    h = (h * 16777619) & 0xFFFFFFFF
  end
  return string.format("%08x", h)
end

function V.code_for_npc(n)
  if n.voice then return n.voice end
  local c = V.CHAR[n.char]
  if not c then
    local pool = V.is_female(n.char) and V.FEMALE or V.MALE
    local key = n.id or n.char or "x"
    c = pool[(tonumber(V.hash(key):sub(1, 6), 16) % #pool) + 1]
  end
  n.voice = c
  return c
end

V.enabled = true
V.last = {}

-- channel: "radio" (наушник «Колоды» — всегда громко), "npc", "menu"
function V.play(code, text, vol, channel)
  if not V.enabled or not code or not text or text == "" then return end
  vol = vol or 1
  if vol < 0.04 then return end
  local file = "voice/" .. V.hash(code .. "|" .. text) .. ".mp3"
  print(string.format("@VOICE %s %.2f %s", file, math.min(1, vol), channel or "npc"))
end

function V.stop(channel)
  print("@VOICE_STOP " .. (channel or "all"))
end

-- реплика НПС: громкость по расстоянию до игрока
function V.npc(n, text)
  local P = G.player
  local vol = 1
  if P and P.body and n.body then
    local d = n:pos():distance_to(P.pos())
    vol = math.max(0, 1 - (d - 2) / 14)
  end
  V.play(V.code_for_npc(n), text, vol, "npc_" .. tostring(n.id))
end

return V
