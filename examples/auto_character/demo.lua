-- Демо «Авто-персонаж»: нейросеть сама поставила кости каждому и сама выбирает анимацию.
-- Команды пишутся словами в поле внизу (или клавишами 1–3); здесь же — свои анимации из кода.
local keys = { ["1"] = "помаши", ["2"] = "потанцуй", ["3"] = "перепрыгни" }
local was = {}
-- чтобы скомандовать другому, начните с имени: «лиса, перепрыгни»
local who = { ["друг"] = "Друг/Тело", ["Друг"] = "Друг/Тело", ["лиса"] = "Лиса", ["Лиса"] = "Лиса", ["слизень"] = "Слизень", ["Слизень"] = "Слизень",
  ["паук"] = "Паук", ["Паук"] = "Паук", ["робот"] = "Робот", ["Робот"] = "Робот" }
local answer = ""

function _ready()
  -- своя анимация ключевыми кадрами: {время, часть тела = угол в градусах}
  define_animation("приветствие", {
    {0},
    {0.4, arm_r = {side = 150, elbow = 20}, head = {turn = -15}},
    {0.7, arm_r = {side = 115, elbow = 60}},
    {1.0, arm_r = {side = 150, elbow = 20}},
    {1.3, arm_r = {side = 115, elbow = 60}, head = {turn = -15}},
    {1.8},
  })
  -- своя анимация формулой: функция от времени, здесь 2 секунды
  define_animation("волна", 2.0, function(t)
    local s = math.sin(t * 7)
    return { arm_l = {side = 90, elbow = s * 45}, arm_r = {side = 90, elbow = -s * 45}, torso = {side = s * 8} }
  end)
  -- новое слово из готовых команд
  local me = get_node("Игрок/Тело")
  me:teach("покажи класс", "сальто, потом приветствие, потом поклонись")
  me:connect("unknown_command", function(text) answer = "Не понял: «" .. text .. "»" end)
  me:connect("command_finished", function(text) answer = "Готово: «" .. text .. "»" end)

  local line = get_node("Интерфейс/Команда")
  line:connect("text_submitted", function(text)
    local target, rest = me, text
    for name, path in pairs(who) do   -- «лиса, перепрыгни» — команда не себе, а лисе
      if text:sub(1, #name + 1) == name .. "," or text:sub(1, #name + 1) == name .. " " then target = get_node(path); rest = text:sub(#name + 2) end
    end
    answer = "Команда: «" .. text .. "»"
    target:say(rest)
    line.text = ""
  end)
end

function _process(dt)
  local me = get_node("Игрок/Тело")
  for key, text in pairs(keys) do
    local down = Input.is_key_pressed(key)
    if down and not was[key] then me:say(text) end
    was[key] = down
  end
  local function line(name, path)
    local n = get_node(path)
    return name .. " (" .. n:kind_name() .. "): " .. n:doing()
  end
  get_node("Интерфейс/Мысли").text = table.concat({
    line("Вы", "Игрок/Тело"), line("Друг", "Друг/Тело"), line("Лиса", "Лиса"),
    line("Слизень", "Слизень"), line("Паук", "Паук"), line("Робот", "Робот"), answer }, "\n")
end
