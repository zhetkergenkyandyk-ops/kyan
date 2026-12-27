-- Музыка с плавной сменой и пул звуковых эффектов.
local Au = {}
Au.__index = Au

local VOL = { talk = -12, spark = -8, hover = -12, ui_move = -8, jump = -5, land = -6, spin = -6, drum = -1, thud = -2, roar = -1, win = 0 }
local MUSIC_DB = -9

function Au.new(root)
  local a = setmetatable({ pool = {}, i = 0, musicOn = true, soundOn = true, last = {} }, Au)
  for i = 1, 12 do
    local p = AudioStreamPlayer.new("sfx" .. i)
    root:add_child(p)
    a.pool[i] = p
  end
  a.player = AudioStreamPlayer.new("music")
  a.player.loop = true
  root:add_child(a.player)
  return a
end

function Au:play(name, pitch)
  if not self.soundOn then return end
  local now = os.clock()
  if self.last[name] and now - self.last[name] < 0.03 then return end
  self.last[name] = now
  self.i = self.i % #self.pool + 1
  local p = self.pool[self.i]
  p.stream = "res://assets/audio/" .. name .. ".wav"
  p.pitch_scale = pitch or 1
  p.volume_db = VOL[name] or -4
  p:play()
end

function Au:music(track)
  if track == self.track then return end
  self.track = track
  self.player:stop()
  if not track or not self.musicOn then return end
  self.player.stream = "res://assets/audio/music_" .. track .. ".flac"
  self.player.volume_db = MUSIC_DB
  self.player:play()
end

function Au:setEnabled(music, sound)
  self.soundOn = sound
  if music ~= self.musicOn then
    self.musicOn = music
    local t = self.track
    self.track = nil
    self:music(t)
  end
end

return Au
