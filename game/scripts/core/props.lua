-- Интерактивные объекты: двери, предметы, записки, укрытия для тел, переключатели.
local G = require("res://scripts/core/G.lua")
local U = require("res://scripts/core/util.lua")
local UI = require("res://scripts/core/ui.lua")
local B = require("res://scripts/core/build.lua")
local MG = require("res://scripts/core/minigames.lua")

local PR = {}

function PR.add(it)
  G.props[#G.props + 1] = it
  return it
end

-- дверь в проёме: pos — центр проёма у пола, axis "x" (стена вдоль X) или "z"
-- o = {w, h, mat, locked ("pick" | item id | "keypad:1234" | "card:omega"), label, inside = Vector3 (для подсказки)}
function PR.door(pos, axis, o)
  o = o or {}
  local w, h = o.w or 1.2, o.h or 2.3
  local size = axis == "x" and Vector3(w, h, 0.08) or Vector3(0.08, h, w)
  local body = B.box { pos = pos + Vector3(0, h / 2, 0), size = size, mat = o.mat or "cherry", name = "Дверь", map = false }
  -- ручка
  local hp = axis == "x" and Vector3(w * 0.38, 0, 0.07) or Vector3(0.07, 0, w * 0.38)
  B.box { pos = pos + Vector3(0, 1.0, 0) + hp, size = Vector3(0.05, 0.05, 0.05), mat = "gold", col = false, parent = body }
  body.position = pos + Vector3(0, h / 2, 0)
  local d = { open = false, locked = o.locked, body = body, label = o.label or "дверь" }
  local shape = body:get_child(1)
  local closed_pos = body.position
  local function set_open(v)
    d.open = v
    shape.disabled = v
    -- дверь «уходит» в стену (раздвижная) — надёжно для физики
    local off = axis == "x" and Vector3(w * 0.95, 0, 0) or Vector3(0, 0, w * 0.95)
    body.position = v and (closed_pos + off) or closed_pos
  end
  d.set_open = set_open
  local it
  it = PR.add {
    pos = pos + Vector3(0, 1.1, 0), r = 1.7,
    text = "Открыть: " .. d.label,
    instinct = o.locked and ("заперто: " .. d.label) or nil,
    act = function()
      if d.open then set_open(false) return end
      local lk = d.locked
      if not lk then set_open(true) return end
      if lk == "pick" then
        MG.lockpick(G.player, o.pins or 4, function(ok) if ok then d.locked = nil; set_open(true); it.instinct = nil end end)
      elseif lk:sub(1, 7) == "keypad:" then
        MG.keypad(G.player, lk:sub(8), "КОДОВЫЙ ЗАМОК: " .. d.label, function(ok)
          if ok then d.locked = nil; set_open(true); it.instinct = nil; if o.on_open then o.on_open() end end
        end)
      elseif lk:sub(1, 5) == "hack:" then
        MG.hack(G.player, "ЭЛЕКТРОННЫЙ ЗАМОК: " .. d.label, 8, function(ok)
          if ok then d.locked = nil; set_open(true); it.instinct = nil end
        end)
      else
        if G.player.has(lk) then
          d.locked = nil
          set_open(true)
          it.instinct = nil
          UI.notify("Открыто: " .. (G.player.items[lk] or lk))
        else
          UI.notify("Заперто. Нужно: " .. (o.need_label or lk) .. (o.pickable and "  (или отмычка — [E] ещё раз)" or ""))
          if o.pickable then d.locked = "pick" end
        end
      end
      if o.on_open and d.open then o.on_open() end
    end,
    illegal = o.locked and true or false,
  }
  it.cond = function()
    it.text = (d.open and "Закрыть: " or (d.locked and "Вскрыть: " or "Открыть: ")) .. d.label
    return true
  end
  d.it = it
  return d
end

-- предмет: подобрать
function PR.pickup(pos, id, label, o)
  o = o or {}
  local node
  if o.model then node = B.prop(o.model, pos, { scale = o.scale, rot = o.rot }) end
  local it
  it = PR.add {
    pos = pos + Vector3(0, 0.2, 0), r = o.r or 1.5, text = "Взять: " .. label, instinct = label,
    illegal = o.illegal,
    act = function()
      if o.inv then G.player.add_inv(o.inv, o.count) else G.player.give(id, label) end
      it.enabled = false
      if node then node:queue_free() end
      if o.on_take then o.on_take() end
      G.emit("item", id)
    end,
  }
  return it, node
end

-- записка: показывает текст, может открыть код
function PR.note(pos, title, text, o)
  o = o or {}
  local it = PR.add {
    pos = pos, r = o.r or 1.5, text = "Прочитать: " .. title, instinct = o.instinct or title,
    act = function()
      UI.mini.visible = true
      for _, c in ipairs(UI.mini:get_children()) do c:queue_free() end
      UI.rect(UI.mini, Vector2(-430, -230), Vector2(860, 460), Color(0.93, 0.9, 0.82, 0.97), 4)
      UI.label(UI.mini, title, 28, Vector2(0, -205), Vector2(820, 40), Color(0.1, 0.08, 0.06, 1), 1, 4)
      local l = UI.label(UI.mini, text, 21, Vector2(0, 10), Vector2(780, 360), Color(0.12, 0.1, 0.08, 1), 1, 4)
      l.outline = false
      UI.label(UI.mini, "[E] / [Esc] — закрыть", 17, Vector2(0, 200), Vector2(820, 30), Color(0.2, 0.2, 0.2, 1), 1, 4)
      local P = G.player
      P.busy = { name = "read", anim = "idle" }
      P.busy.input = function(ev)
        if ev.type == "key" and ev.pressed and (ev.keycode == "E" or ev.keycode == "Escape") then
          UI.mini.visible = false
          P.busy = nil
        end
        return true
      end
      if o.on_read then o.on_read() end
    end,
  }
  return it
end

-- укрытие для тела (шкаф, ящик, морозильник)
function PR.container(pos, name, r)
  return PR.add { pos = pos, r = r or 1.8, container = name, enabled = true, text = "", instinct = "укрытие",
    cond = function() return false end }
end

-- обыск тела НПС (ключи, коды)
function PR.loot(npc, id, label, on_take)
  local it
  it = PR.add {
    pos = npc:pos(), r = 1.6, text = "Обыскать: " .. npc.name,
    cond = function()
      it.pos = npc:pos() + Vector3(0, 0.3, 0)
      return npc.down and not npc.hidden
    end,
    act = function()
      G.player.give(id, label)
      it.enabled = false
      if on_take then on_take() end
    end,
  }
  return it
end

-- фокус «Ловкость рук»: вытащить предмет из кармана, подойдя сзади
function PR.pickpocket(npc, id, label, on_take)
  local it
  it = PR.add {
    pos = npc:pos(), r = 1.3, text = "Ловкость рук: вытащить " .. label, time = 1.1, anim = "idle",
    instinct = "в кармане: " .. label,
    cond = function()
      if npc.down or not G.player.body then return false end
      it.pos = npc:pos() + Vector3(0, 1.0, 0)
      if npc.state ~= "routine" then return false end
      local to_p = U.flat(G.player.pos() - npc:pos())
      if to_p:length() < 0.05 then return false end
      -- только со спины или сбоку, пока цель отвлечена
      return U.forward(npc.yaw):dot(to_p:normalized()) < 0.1
    end,
    act = function()
      if npc.down or npc.state ~= "routine" then return end
      G.player.give(id, label)
      it.enabled = false
      UI.notify("Ловкость рук: " .. label)
      if on_take then on_take() end
      G.emit("pickpocket", npc, id)
    end,
  }
  return it
end

-- универсальное действие с удержанием
function PR.action(pos, text, act, o)
  o = o or {}
  local it = PR.add { pos = pos, r = o.r or 1.6, text = text, act = act, time = o.time, illegal = o.illegal,
    need = o.need, need_label = o.need_label, need_item = o.need_item, instinct = o.instinct, cond = o.cond,
    anim = o.anim }
  return it
end

return PR
