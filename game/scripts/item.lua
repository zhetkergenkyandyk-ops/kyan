-- Предмет, с которым можно взаимодействовать (F): планшет, ящик с патронами, аптечка, дверь.
-- kind: "ammo" — +90 патронов, "bandage" — +2 бинта, "story" — сообщает сцене (root:on_item(id))
export { prompt = "Осмотреть", kind = "story", id = "", once = true }

local used = false

function interact(player)
  if used and once then return end
  used = true
  local L = require("res://scripts/lib.lua")
  local hud = get_tree():get_first_node_in_group("hud")
  if kind == "ammo" then
    player:add_ammo(90)
    L.snd(self, "res://snd/reload.wav", {vol = -10, pitch = 1.2})
    if hud then hud:hint_long("Набил магазины: +90 патронов", 2.5) end
  elseif kind == "bandage" then
    player:add_bandage(); player:add_bandage()
    if hud then hud:hint_long("Взял бинты: +2", 2.5) end
  end
  local root = get_tree().root
  if root:has_method("on_item") then root:on_item(id, self) end
  if once then prompt = "" end
end
