-- звуки: по нескольку голосов на эффект, музыка с плавной сменой
local A = {on = true, mus = true}
local host, sfx, cur, players = nil, {}, nil, {}
local VOICES = {coin = 4, drop = 3, button = 3}
function A.init(node)
  host = node
  for _, n in ipairs{"meow", "meow2", "meow3", "purr", "pour", "drop", "shake", "bell", "magic", "paper", "coin", "button", "buy", "good", "meh", "yuck"} do
    local list = {i = 1}
    for v = 1, VOICES[n] or 1 do
      local p = AudioStreamPlayer.new("sfx_" .. n .. v); p.stream = "res://assets/snd/" .. n .. ".wav"; host:add_child(p); list[v] = p
    end
    sfx[n] = list
  end
end
function A.play(n, db, pitch)
  if not A.on then return end
  local l = sfx[n]; if not l then return end
  local p = l[l.i]; l.i = l.i % #l + 1
  p.volume_db = db or -6; p.pitch_scale = pitch or 1; p:play()
end
function A.music(n)
  if cur == n then return end
  cur = n
  if not players[n] then
    local p = AudioStreamPlayer.new("mus_" .. n); p.stream = "res://assets/snd/" .. n .. ".flac"; p.loop = true; p.volume_db = -60; host:add_child(p)
    players[n] = {p = p, v = 0, on = false}
  end
end
function A.update(dt, duck)
  for n, m in pairs(players) do
    local want = (n == cur and A.mus) and (duck and .35 or 1) or 0
    m.v = move_toward(m.v, want, dt * 1.6)
    if m.v > 0 and not m.on then m.p:play(); m.on = true elseif m.v <= 0 and m.on then m.p:stop(); m.on = false end
    if m.on then m.p.volume_db = -11 + 20 * math.log(math.max(m.v, .001), 10) end
  end
end
return A
