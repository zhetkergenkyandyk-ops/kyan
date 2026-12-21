# Исходники генератора Quanta Racing

- `generator/` — Python-скрипты, которые строят контент игры:
  - `tracks.py` + `track.py`, `layouts.py`, `props.py`, `terrainfile.py` — 8 трасс: рельеф, дорога, отбойники, леса, трава, город, порт;
  - `phtex.py` — текстуры из Poly Haven (террейн, асфальт с разметкой и лужами, бетон, контейнеры);
  - `tex.py`, `make_tex.py` — процедурные текстуры (фасады, реклама, толпа, поребрики);
  - `make_audio.py` — синтез звуков моторов, шин, интерфейса и музыки;
  - `build_game.py` — сцены машин, каталог, меню-шоурум, сцена гонки, `project.quanta`;
  - `carcfg/` — настройки разделки моделей машин (колёса, окраска, удаление эмблем, PBR-материалы);
  - `dress.py` — расстановка 3D-сканов Poly Haven по трассам (валуны, скалы, кусты, блоки, шины, судно в порту)
    с проверкой рельефа и занятых мест; `phm_info.jsonl` — размеры моделей;
  - `ground_col.py` — невидимая сетка столкновений земли по рельефу вокруг дороги (Terrain3D физике не виден);
  - `road_edge.py` — плавный съезд с обочины на землю (рельеф у края дороги подтягивается), сетка столкновений дороги без «юбки»;
  - `thick_walls.py` — сплошные толстые отбойники для столкновений (0,6 м, высота 2,6 м);
  - `view_track.py` — свободная камера для просмотра трасс при отладке;
  - `livery.py` — очистка текстур от спонсорских надписей (квантование цветов + модальный фильтр).
- `tools/prepcar.mjs` — разделка glTF-моделей машин (Node, gltf-transform): кузов, краска, 4 колеса
  (в т.ч. разрезание слитых колёс по четвертям), вырезание эмблем, замена материалов.
- `tools/*.py` — `mkpack.py` (склейка exe и ресурсов в один файл), `ph4k.py`/`phmodel.py` (загрузка
  текстур 4K и моделей Poly Haven), `towebp.py` (перевод PNG в WebP без потерь с попиксельной проверкой),
  `cleantex.py` (удаление надписей с текстур); `tools/*.mjs` — разбор и правка glb.
- `engine.patch` — изменения в Quanta Engine: модуль `Net`/`Save`/`Engine` для Lua (`src/game/net.cpp`),
  запуск игры из папки `game` рядом с exe (`src/main.cpp`), ws2_32/iphlpapi для Windows;
  погода в WorldEnvironment — `wetness` (мокрые поверхности) и `puddles` (лужи с рябью от капель):
  `shaders/mesh.frag`, `src/scene/node.cpp`, `src/scene/world.cpp`, `src/render/renderer.*`;
  ресурсы, встроенные в exe (пак с 64-битными смещениями, ленивое чтение — `src/core/util.cpp`);
  WebP и внешние текстуры glb, параллельная загрузка текстур террейна (`world.cpp`, `terrain.cpp`, `model.cpp`);
  ограничение размера текстур `Engine.texture_limit` (`gfx/res.cpp`);
  шины с углом увода `tire_peak_slip` (`game/physics.cpp`); скошенные панели, градиенты, курсив и шрифт Russo One
  в интерфейсе игры (`game/runtime.cpp`, `editor/ui.cpp`); отсечение мелких объектов по размеру на экране и
  мелочи в дальних каскадах теней (`render/renderer.cpp`); RT — без ряби листвы и «светлячков» (`shaders/rt*.glsl`,
  `light.frag`, `rt_gi.frag`, `rt_refl.frag`); TAA меньше мажет в движении (`taa.frag`).
- `scripts/` — Lua-скрипты игры (меню, гараж, гонка, HUD, машина, сеть, освещение).

Один exe: `python3 tools/mkpack.py build/Quanta.exe game QuantaRacing.exe`.

Сборка exe (MinGW): `cmake -S . -B build -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw.cmake -DCMAKE_BUILD_TYPE=Release && ninja -C build quanta`.
