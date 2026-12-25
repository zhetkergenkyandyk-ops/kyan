-- обучение: несколько подсказок по ходу первой смены. Каждая ждёт своего экрана,
-- обводит рамкой то, что нужно, и уходит сама, когда игрок это сделал (или нажал «Понятно»)
local U = require("scripts/ui")
local SV = require("scripts/save")
local S = SV.data
local T = {}

-- at — на каком экране; on — по какому событию шаг выполнен; ok — можно ли пройти кнопкой «Понятно»
local STEPS = {
  {at = "menu",   on = "open",    text = "Мяу! Это твоё кафе. Нажми «Открыть кафе».", node = function() return U.m_play.root end},
  {at = "news",   on = "start",   text = "Это газета: что сегодня скупают — за то платят больше. Теперь «За стойку!»", node = function() return U.n_go.root end},
  {at = "serve",  on = "ok",      text = "Гость сделал заказ. Цветные метки — какой вкус он хочет.", node = function() return U.order end, ok = true},
  {at = "serve",  on = "ing",     text = "Подсвеченные товары подходят к заказу. Нажми на один из них.", node = function() return U.tray end},
  {at = "serve",  on = "mix",     text = "Можно добавить ещё (до трёх). Готово? Жми «Подать!»", node = function() return U.t_mix.root end},
  {at = "result", on = "next",    text = "За напиток платят монетами и звёздами. За звёзды открываются новые товары и залы.", node = function() return U.r_next.root end},
  {at = "serve",  on = "restock", text = "Эта кнопка пополняет все полки разом. Курьер приедет через минуту.", node = function() return U.restock.root end, ok = true},
  {at = "serve",  on = "paper",   text = "Свежая газета всегда лежит на стойке. Нажми на неё, когда захочешь.", world = "paper", ok = true},
  {at = "serve",  on = "ok",      text = "Залы с новыми столиками покупают в меню → «Залы». Удачной смены, бариста!", node = function() return U.s_pause.root end, ok = true},
}
local shown, clock = 0, 0

function T.active() return (S.tut or 0) < #STEPS end
function T.reset() S.tut = 0; shown = 0; SV.store() end
function T.skip() S.tut = #STEPS; U.tut.visible = false; SV.store() end
local function advance(n) S.tut = n; shown = 0; SV.store() end
-- что-то произошло в игре: если этого ждали сейчас или чуть позже — идём дальше
function T.event(name)
  local i = (S.tut or 0) + 1
  for k = i, math.min(i + 2, #STEPS) do
    if STEPS[k].on == name then advance(k); return end
  end
end
function T.ok() if T.active() then advance(S.tut + 1) end end

-- st — текущий экран игры; world — где на экране предмет из комнаты
function T.update(dt, st, ready, world)
  local x = STEPS[(S.tut or 0) + 1]
  local show = x ~= nil and x.at == st and ready
  U.tut.visible = show
  if not show then shown = 0; return end
  clock = clock + dt
  local W, H = U.w / U.k, U.h / U.k
  local rx, ry, rw, rh
  if x.world then local p = world(x.world); rx, ry, rw, rh = p.x / U.k - 70, p.y / U.k - 45, 140, 90
  else rx, ry, rw, rh = U.rect(x.node()) end
  local g = 8 + math.sin(clock * 5) * 4
  U.tut_ring.position = Vector2(rx - g, ry - g); U.tut_ring.size = Vector2(rw + g * 2, rh + g * 2)
  if shown ~= S.tut + 1 then
    shown = S.tut + 1
    U.tut_n.text = "Урок " .. floor(shown) .. " из " .. #STEPS; U.tut_text.text = x.text
    U.tut_ok.root.visible = x.ok == true
    U.tut_card.modulate = Color(1, 1, 1, 0); tween(U.tut_card, "modulate", Color(1, 1, 1, 1), .25)
  end
  -- карточка встаёт так, чтобы не закрывать то, что обведено
  local cw, ch = 380, 164
  local cx, cy
  if st == "serve" and ry + rh / 2 > H * .35 then cx, cy = (W - cw) / 2, 82  -- полки и стойка снизу — карточка наверху
  elseif x.node and x.node() == U.order then cx, cy = rx + rw + 30, ry
  elseif st == "news" then cx, cy = 16, H - ch - 24                       -- сбоку от газеты
  elseif ry > H / 2 then cx, cy = (W - cw) / 2, ry - ch - 24               -- над кнопкой внизу
  else cx, cy = rx + rw - cw, ry + rh + 24 end                              -- под кнопкой наверху
  U.tut_card.position = Vector2(clamp(cx, 12, W - cw - 12), clamp(cy, 12, H - ch - 12))
end
return T
