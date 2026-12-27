-- 20 локаций. kind: building (комнаты), outdoor (под открытым небом), tunnel (ходы).
-- rep — сколько репутации нужно; pool — {монстр, вес}; boss — напутствие шефа.
local L = {}
local function l(t) L[#L + 1] = t; L[t.id] = t end

l{ id="basement", name="Подвал девятиэтажки", rep=0, danger=1, kind="building", cols=4, rows=4, cell=5.0, height=2.7,
   floor="concrete_floor_worn_001", wall="red_brick_03", ceil="cracked_concrete_wall", light={1.0,0.72,0.42}, lamps=0.55,
   fog={0.03,0.028,0.025}, fogd=0.012, amb=0.07, sound="amb_tunnel", set="pipes",
   props={"Barrel_01","wooden_crate_01","cardboard_box_01","trashbag","old_tyre","steel_frame_shelves_01","metal_trash_can","old_military_crate","barrel_stove"},
   pool={{"polzun",3},{"kopirshik",3},{"sheptun",2},{"razduty",2},{"krysolov",2}},
   desc="Жильцы жалуются: по ночам в подвале кто-то ходит на четвереньках, а стулья у мусоропровода меняются местами. Управдом спускаться отказался.",
   boss="Начнём с простого. Подвал на Садовой. Жильцы пишут, что там ползает дед. Дед умер в прошлом году. Ну ты понял!" }

l{ id="village", tint={0.8,0.72,0.62}, name="Брошенный аул", rep=0, danger=1, kind="outdoor", radius=30,
   floor="brown_mud_03", wall="painted_plaster_wall", light={0.55,0.65,0.95}, moon=0.55, fog={0.05,0.06,0.09}, fogd=0.014, amb=0.16, sound="amb_outdoor", set="village",
   props={"Barrel_01","wooden_crate_01","wooden_bucket_01","tree_stump_01","stone_fire_pit","painted_wooden_bench","dead_tree_trunk","old_tyre"},
   pool={{"babka",3},{"pugalo",3},{"utoplennik",2},{"zheztyrnak",1}},
   desc="Последний житель уехал в девяностых. Но у крайнего дома дымит очаг и пахнет свежими пирожками.",
   boss="Аул пустой тридцать лет, а там пирожки пекут! Узнай кто. Пирожки не ешь. Это приказ." }

l{ id="school", dado={0.16,0.3,0.22}, name="Тринадцатая школа", rep=0, danger=1, kind="building", cols=5, rows=3, cell=6.0, height=3.4,
   floor="wood_floor", wall="painted_plaster_wall", ceil="rough_plaster_broken", light={0.75,0.88,1.0}, lamps=0.45,
   fog={0.02,0.025,0.035}, fogd=0.008, amb=0.09, sound="amb_indoor", set="school",
   props={"SchoolDesk_01","SchoolChair_01","standing_chalkboard_01","painted_wooden_cabinet","wooden_bookshelf_worn","cardboard_box_01","SchoolDesk_01","SchoolChair_01"},
   pool={{"malchik",3},{"kopirshik",3},{"krikunya",2},{"ten",1},{"telegolovy",1}},
   desc="Сторож уволился после того, как в пустом классе кто-то ответил ему на перекличке.",
   boss="Школа! Дети, мел, ужас — читатель это обожает. Сторож говорит, мальчик там прячется. С пятьдесят седьмого года!" }

l{ id="forest", name="Лесная чаща", rep=2, danger=2, kind="outdoor", radius=34,
   floor="forrest_ground_01", light={0.5,0.62,0.9}, moon=0.45, fog={0.035,0.05,0.06}, fogd=0.02, amb=0.14, sound="amb_outdoor", set="forest",
   props={"tree_stump_01","dead_tree_trunk","rock_moss_set_01","boulder_01"},
   pool={{"poveshenny",3},{"pugalo",2},{"motyl",3},{"vendigo",0.4},{"zheztyrnak",2}},
   desc="Грибники возвращаются не все. Те, кто вернулся, говорят о голосе, который зовёт по имени.",
   boss="Лес за переездом. Если услышишь по рации, что я тебя зову в овраг — это НЕ я. Я в овраги не хожу." }

l{ id="hospital", dado={0.2,0.36,0.42}, name="Городская больница", rep=3, danger=2, kind="building", cols=5, rows=4, cell=5.5, height=3.2,
   floor="floor_tiles_06", wall="painted_plaster_wall", ceil="rough_plaster_broken", light={0.78,0.95,0.85}, lamps=0.4,
   fog={0.02,0.032,0.028}, fogd=0.01, amb=0.08, sound="amb_indoor", set="hospital",
   props={"old_bed_frame","wheelchair_01","medical_box","metal_office_desk","metal_trash_can","steel_frame_shelves_01","old_bed_frame","Television_01"},
   pool={{"medsestra",4},{"osvezhevanny",2},{"dantist",2},{"sheptun",2},{"chumnoy",1}},
   desc="Корпус закрыли на ремонт восемь лет назад. Ночные обходы с тех пор не прекращались.",
   boss="Больница! Белые халаты, красные пятна — это же готовая обложка. Не бегай по коридорам, там строгая медсестра." }

l{ id="cemetery", name="Старое кладбище", rep=3, danger=2, kind="outdoor", radius=30,
   floor="brown_mud_leaves_01", light={0.55,0.65,1.0}, moon=0.5, fog={0.05,0.06,0.085}, fogd=0.022, amb=0.13, sound="amb_outdoor", set="cemetery",
   props={"dead_tree_trunk","tree_stump_01","rock_moss_set_01","gothic_statue","marble_bust_01","painted_wooden_bench"},
   pool={{"poveshenny",2},{"nevesta",3},{"zemleroy",2},{"pochtalyon",2},{"svyashennik",1},{"ubyr",0.15}},
   desc="Здесь давно не хоронят. Но свежие холмики появляются каждую неделю — изнутри.",
   boss="Кладбище — классика жанра. Невеста там бродит. Сними так, чтобы у подписчиц слёзы на глазах!" }

l{ id="kindergarten", dado={0.55,0.36,0.14}, name="Детский сад «Солнышко»", rep=5, danger=2, kind="building", cols=4, rows=4, cell=5.5, height=3.0,
   floor="brown_planks_03", wall="decrepit_wallpaper", ceil="painted_plaster_wall", light={1.0,0.82,0.6}, lamps=0.45,
   fog={0.035,0.025,0.03}, fogd=0.009, amb=0.09, sound="amb_indoor", set="kindergarten",
   props={"rubber_duck_toy","dirty_football","SchoolChair_01","WoodenTable_01","painted_wooden_cabinet","cardboard_box_01","rubber_duck_toy"},
   pool={{"malchik",2},{"kukla",3},{"klown",2},{"marionetka",3}},
   desc="Игрушки расставлены по кругу. Кто-то каждую ночь укладывает кукол спать.",
   boss="Детский сад, куклы сами ходят. Я такое в детстве видел. Шучу. Наверное. Снимай!" }

l{ id="gasstation", name="Заправка на трассе", rep=5, danger=2, kind="outdoor", radius=28,
   floor="asphalt_02", light={1.0,0.75,0.45}, moon=0.3, fog={0.045,0.04,0.035}, fogd=0.012, amb=0.11, sound="amb_outdoor", set="gas",
   props={"Barrel_01","old_tyre","trashbag","cardboard_box_01","metal_trash_can","korean_public_payphone_01","covered_car","metal_jerrycan"},
   pool={{"gvozdar",3},{"pochtalyon",2},{"protivogaz",2},{"motyl",2},{"dvoynik",2}},
   desc="Дальнобойщики клянутся, что их там обслуживал кто-то с их собственным лицом.",
   boss="Трасса, заправка, неон. Там двойники! Если увидишь себя — вежливо поздоровайся и щёлкни." }

l{ id="metro", name="Заброшенная станция метро", rep=8, danger=3, kind="tunnel", cols=6, rows=4, cell=5.5, height=3.6,
   floor="worn_tile_floor", wall="white_bricks", ceil="cracked_concrete_wall", light={0.9,0.85,0.7}, lamps=0.35,
   fog={0.028,0.028,0.026}, fogd=0.014, amb=0.06, sound="amb_tunnel", set="metro",
   props={"painted_wooden_bench","metal_trash_can","trashbag","cardboard_box_01","korean_public_payphone_01"},
   pool={{"polzun",2},{"slepoy",3},{"protivogaz",2},{"telegolovy",2},{"pauchiha",1}},
   desc="Станцию «Заречная» так и не открыли. По расписанию там всё равно что-то приходит в 3:10.",
   boss="Метро, которого нет! Там охотник без глаз. Ходи тихо, дыши через раз, снимай без вспышки... нет, снимай со вспышкой, нам нужна картинка!" }

l{ id="factory", name="Мясокомбинат", rep=8, danger=3, kind="building", cols=4, rows=4, cell=7.0, height=4.5,
   floor="concrete_floor_worn_001", wall="corrugated_iron", ceil="rusty_metal_02", light={1.0,0.6,0.35}, lamps=0.45,
   fog={0.04,0.025,0.02}, fogd=0.012, amb=0.07, sound="amb_tunnel", set="factory",
   props={"Barrel_01","old_military_crate","steel_frame_shelves_01","wooden_crate_01","barrel_stove","metal_trash_can","old_tyre","hanging_industrial_lamp"},
   pool={{"gvozdar",2},{"myasnik",3},{"sshity",2},{"byk",0.6},{"protivogaz",2}},
   desc="Цех закрыт, холодильники отключены. Крюки под потолком всё ещё качаются.",
   boss="Мясокомбинат. Там такой мужик в фартуке — кадр будет сочный. Только он разгоняется. Не стой на прямой!" }

l{ id="swamp", name="Гнилое болото", rep=10, danger=3, kind="outdoor", radius=32,
   floor="brown_mud_03", light={0.5,0.75,0.65}, moon=0.4, fog={0.04,0.065,0.05}, fogd=0.028, amb=0.14, sound="amb_outdoor", set="swamp",
   props={"dead_tree_trunk","tree_stump_01","rock_moss_set_01","wooden_bucket_01"},
   pool={{"utoplennik",2},{"piyavochnik",3},{"sirena",0.8},{"albasty",1.5},{"mystan",1.5}},
   desc="Рыбаки слышат пение. Кто пошёл на голос, тот и не рыбачит больше.",
   boss="Болото поёт! Затычки для ушей в бюджет не входят, возьми колокольчик." }

l{ id="hotel", name="Отель «Империал»", rep=12, danger=3, kind="building", cols=5, rows=4, cell=5.5, height=3.5,
   floor="dirty_carpet", wall="decrepit_wallpaper", ceil="painted_plaster_wall", light={1.0,0.7,0.45}, lamps=0.4,
   fog={0.035,0.022,0.02}, fogd=0.01, amb=0.07, sound="amb_indoor", set="hotel",
   props={"GothicBed_01","GothicCabinet_01","sofa_02","ArmChair_01","ornate_mirror_01","vintage_grandfather_clock_01","vintage_suitcase","Rockingchair_01","brass_candleholders"},
   pool={{"dvoynik",2},{"tonky",2},{"graf",0.8},{"nevesta",2},{"kopirshik",2}},
   desc="Ночной портье выдаёт ключи от номера, которого нет в плане здания. Из постояльцев никто не выписывался.",
   boss="Пять звёзд! Было. Теперь там граф, который не проявляется на плёнке. Придумай что-нибудь, ты же профи!" }

l{ id="library", name="Городская библиотека", rep=12, danger=3, kind="building", cols=5, rows=4, cell=5.0, height=3.8,
   floor="wood_floor", wall="brown_planks_03", ceil="rough_plaster_broken", light={1.0,0.78,0.5}, lamps=0.35,
   fog={0.03,0.024,0.018}, fogd=0.012, amb=0.06, sound="amb_indoor", set="library",
   props={"wooden_bookshelf_worn","wooden_bookshelf_worn","WoodenTable_01","WoodenChair_01","vintage_oil_lamp","Chandelier_01","vintage_grandfather_clock_01"},
   pool={{"sheptun",2},{"ten",3},{"tonky",2},{"marionetka",2},{"pochtalyon",2}},
   desc="Тишина обязательна. Нарушителей находят в читальном зале — совсем тихими.",
   boss="Библиотека. Тихо там, как в нашей бухгалтерии в день зарплаты. Тени между стеллажами — бери фонарь помощнее." }

l{ id="asylum", name="Психиатрическая лечебница", rep=16, danger=4, kind="building", cols=5, rows=5, cell=5.0, height=3.2,
   floor="worn_tile_floor", wall="rough_plaster_broken", ceil="painted_plaster_wall", light={0.85,0.92,0.8}, lamps=0.35,
   fog={0.025,0.03,0.022}, fogd=0.012, amb=0.065, sound="amb_indoor", set="asylum",
   props={"old_bed_frame","wheelchair_01","metal_office_desk","steel_frame_shelves_01","Rockingchair_01","metal_trash_can","old_bed_frame"},
   pool={{"krikunya",2},{"medsestra",2},{"glaz",2},{"dantist",2},{"kukla",2}},
   desc="Шестое отделение. Главврач пропал, записи в журнале обрываются словами «оно смотрит».",
   boss="Психушка! Там ГЛАЗ. Человек с глазом вместо головы! Не моргай, слышишь? Не. Мор. Гай." }

l{ id="morgue", dado={0.3,0.36,0.34}, name="Окружной морг", rep=18, danger=4, kind="building", cols=4, rows=3, cell=6.0, height=3.0,
   floor="floor_tiles_06", wall="white_bricks", ceil="cracked_concrete_wall", light={0.7,0.85,1.0}, lamps=0.45,
   fog={0.02,0.028,0.035}, fogd=0.014, amb=0.07, sound="amb_tunnel", set="morgue",
   props={"metal_office_desk","steel_frame_shelves_01","metal_trash_can","medical_box","old_bed_frame","wheelchair_01"},
   pool={{"razduty",2},{"osvezhevanny",3},{"sshity",2},{"chumnoy",2},{"zhnica",0.5}},
   desc="Холодильные камеры закрываются снаружи. Стучат изнутри.",
   boss="Морг. Патологоанатом уволился по собственному и по очень громкому желанию. Нам нужны его пациенты!" }

l{ id="circus", tint={0.55,0.46,0.36}, name="Цирк-шапито", rep=20, danger=4, kind="outdoor", radius=28,
   floor="sand_01", light={1.0,0.45,0.4}, moon=0.35, fog={0.06,0.03,0.045}, fogd=0.014, amb=0.12, sound="amb_outdoor", set="circus",
   props={"wooden_crate_01","wine_barrel_01","Barrel_01","horse_statue_01","painted_wooden_bench","vintage_suitcase","rubber_duck_toy"},
   pool={{"klown",4},{"marionetka",2},{"byk",0.7},{"kukla",2}},
   desc="Шапито приехал без афиш и не уезжает третий год. Билеты бесплатные. Выход — нет.",
   boss="Цирк! Клоуны! Я их ненавижу, а читатели ещё больше — значит, купят. Настоящий клоун капает кровью, запомни." }

l{ id="lighthouse", name="Маяк на мысу", rep=24, danger=4, kind="outdoor", radius=30,
   floor="rock_wall_10", light={0.55,0.75,1.0}, moon=0.55, fog={0.055,0.075,0.1}, fogd=0.02, amb=0.15, sound="amb_outdoor", set="lighthouse", snow=true,
   props={"lifebuoy","old_military_crate","Barrel_01","boulder_01","wooden_crate_01","rock_moss_set_01"},
   pool={{"utoplennik",2},{"snezhnaya",2},{"fotograf",0.6},{"sirena",1}},
   desc="Маяк светит, хотя лампу вывезли в прошлом веке. Смотритель оставил фотоальбом: на последнем снимке — он сам, со спины.",
   boss="Слушай... на маяке видели человека с камерой вместо головы. Это был мой лучший репортёр. До тебя. Будь осторожен. И сними его!" }

l{ id="mine", name="Шахта «Глубокая»", rep=28, danger=5, kind="tunnel", cols=6, rows=5, cell=5.0, height=3.0,
   floor="rock_face_03", wall="rock_wall_10", ceil="rock_face_03", light={1.0,0.65,0.35}, lamps=0.3,
   fog={0.02,0.017,0.015}, fogd=0.02, amb=0.05, sound="amb_tunnel", set="mine",
   props={"wooden_crate_01","Barrel_01","old_military_crate","wooden_bucket_01","vintage_oil_lamp"},
   pool={{"zemleroy",2},{"slepoy",2},{"mater",0.35},{"istukan",2},{"pauchiha",2}},
   desc="Бригада поднялась не вся и не в том порядке, в каком спускалась. Внизу темно даже с фонарём.",
   boss="Шахта. Там что-то такое, что гасит свет. Если принесёшь кадр — я тебе памятник поставлю. При жизни, надеюсь." }

l{ id="church", name="Сгоревший собор", rep=32, danger=5, kind="building", cols=4, rows=5, cell=6.0, height=7.0, open_hall=true,
   floor="cobblestone_floor_04", wall="church_bricks_02", ceil="medieval_blocks_06", light={1.0,0.55,0.28}, lamps=0.25,
   fog={0.045,0.028,0.02}, fogd=0.014, amb=0.08, sound="amb_indoor", set="church",
   props={"brass_candleholders","wooden_candlestick","painted_wooden_bench","large_castle_door","gothic_statue","marble_bust_01"},
   pool={{"svyashennik",2},{"angel",0.5},{"zhnica",1},{"gvozdar",2}},
   desc="После пожара уцелел только алтарь. Ночью над провалившимся куполом слышен звук крыльев и стали.",
   boss="Всё. Это он. Тёмный ангел, легенда редакции. Набери побольше всего святого и ЧЕРЕДУЙ. И снимай, снимай, СНИМАЙ!" }

l{ id="steppe", tint={0.5,0.42,0.3}, name="Курганы в степи", rep=40, danger=5, kind="outdoor", radius=36,
   floor="sand_01", light={0.65,0.62,0.95}, moon=0.65, fog={0.07,0.06,0.085}, fogd=0.01, amb=0.17, sound="amb_outdoor", set="steppe",
   props={"boulder_01","rock_moss_set_01","stone_fire_pit","tree_stump_01","dead_tree_trunk"},
   pool={{"istukan",3},{"zheztyrnak",2},{"mystan",2},{"albasty",1.5},{"zhalmauyz",1},{"ubyr",0.5}},
   desc="Каменные балбалы поворачиваются лицом к гостям. Старики велят объезжать это место даже днём.",
   boss="Степь. Курганы. Моя бабушка туда не ходила и мне не велела. Поэтому идёшь ты. Возьми адыраспан!" }

return L
