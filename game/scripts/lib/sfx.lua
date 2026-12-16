-- Звук: музыка вечеринки / напряжения с плавным переходом, гул толпы в 3D и короткие эффекты.
local SFX = {}
local parent
local players = {}
local music = {}
local mix = 0  -- 0 — вечеринка, 1 — тревога

local function db(v) if v <= 0.001 then return -80 end return 20 * math.log(v, 10) end

function SFX.init(p, opts)
  parent = p players = {} music = {} mix = 0
  opts = opts or {}
  local function loop(name, file, vol)
    local a = AudioStreamPlayer.new(name)
    a.stream = "res://audio/" .. file a.loop = true a.volume_db = db(vol)
    parent:add_child(a) a:play()
    return a
  end
  if opts.menu then
    music.menu = loop("МузыкаМеню", "menu.wav", 0.8)
    return
  end
  music.party = loop("МузыкаВечеринки", "party.wav", 0.55)
  music.tension = loop("МузыкаТревоги", "tension.wav", 0.0)
  if opts.crowd_at then
    for i, pos in ipairs(opts.crowd_at) do
      local c = AudioStreamPlayer3D.new("Толпа" .. i)
      c.stream = "res://audio/crowd.wav" c.loop = true c.volume_db = -4 c.unit_size = 8 c.max_distance = 45
      c.position = pos c.pitch_scale = 0.94 + i * 0.03
      parent:add_child(c) c:play()
    end
  end
end

function SFX.play(name, vol, pitch)
  local a = players[name]
  if not a then
    a = AudioStreamPlayer.new("Звук_" .. name)
    a.stream = "res://audio/" .. name .. ".wav"
    parent:add_child(a)
    players[name] = a
  end
  a.volume_db = db(vol or 0.8)
  a.pitch_scale = pitch or 1
  a:play()
end

-- tension: 0..1 (подозрение/тревога), dt — шаг кадра
function SFX.update(dt, tension, muted)
  if not music.party then return end
  mix = mix + (tension - mix) * math.min(1, dt * 1.5)
  local k = muted and 0.25 or 1
  music.party.volume_db = db((1 - mix * 0.85) * 0.55 * k)
  music.tension.volume_db = db(mix * 0.75 * k)
end

return SFX
