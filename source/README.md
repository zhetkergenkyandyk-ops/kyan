# Исходники генератора Quanta Racing

- `generator/` — Python-скрипты, которые строят контент игры:
  - `tracks.py` + `track.py`, `layouts.py`, `props.py`, `terrainfile.py` — 8 трасс: рельеф, дорога, отбойники, леса, трава, город, порт;
  - `phtex.py` — текстуры из Poly Haven (террейн, асфальт с разметкой и лужами, бетон, контейнеры);
  - `tex.py`, `make_tex.py` — процедурные текстуры (фасады, реклама, толпа, поребрики);
  - `make_audio.py` — синтез звуков моторов, шин, интерфейса и музыки;
  - `build_game.py` — сцены машин, каталог, меню-шоурум, сцена гонки, `project.quanta`;
  - `carcfg/` — настройки разделки моделей машин (колёса, окраска, удаление эмблем, PBR-материалы);
  - `livery.py` — очистка текстур от спонсорских надписей (квантование цветов + модальный фильтр).
- `tools/prepcar.mjs` — разделка glTF-моделей машин (Node, gltf-transform): кузов, краска, 4 колеса
  (в т.ч. разрезание слитых колёс по четвертям), вырезание эмблем, замена материалов.
- `engine.patch` — изменения в Quanta Engine: модуль `Net`/`Save`/`Engine` для Lua (`src/game/net.cpp`),
  запуск игры из папки `game` рядом с exe (`src/main.cpp`), ws2_32/iphlpapi для Windows;
  погода в WorldEnvironment — `wetness` (мокрые поверхности) и `puddles` (лужи с рябью от капель):
  `shaders/mesh.frag`, `src/scene/node.cpp`, `src/scene/world.cpp`, `src/render/renderer.*`.

Сборка exe (MinGW): `cmake -S . -B build -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw.cmake -DCMAKE_BUILD_TYPE=Release && ninja -C build quanta`.
