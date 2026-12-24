# Кот-бариста

Уютная аркада «убить время»: кот держит кафе, варит странные напитки и придумывает свои.
Для ПК и телефонов, горизонтально и вертикально. Движок — Quanta Engine.

## Как играть

- **Утренние новости «МурТаймс»** подсказывают, что сегодня скупают (эти вкусы дороже), а что брать не хотят.
  Иногда там проскакивает слух о секретном рецепте.
- **Гость** называет, чего ему хочется. Кидайте в стакан до трёх ингредиентов, выбирайте горячий или со льдом и подавайте.
- **Свои рецепты:** 25 секретных сочетаний открываются экспериментами. Всё, что придумали сами,
  получает смешное имя, и его можно записать в книгу. «Опыты» — лаборатория без гостей.
- **Ремонт:** два новых зала, техника с новыми ингредиентами, мелочи для уюта и шляпы коту.
- **День** идёт от утра к дню, закату и вечеру, свет в кафе меняется вместе с ним.
- Кота можно гладить, гостя можно потыкать.

Управление: мышь или касания. С клавиатуры: `1`–`9` — ингредиенты, `T` — горячий/лёд, `Enter` — подать, `Esc` — пауза.

## Сборка

Нужен Quanta Engine с правками из `engine_patch/quanta.patch` (сохранения из Lua, размер экрана,
свой шрифт интерфейса, плавные переходы анимаций):

```bash
cd QuantaEngine_source
git apply путь/к/engine_patch/quanta.patch
```

Игра одним файлом (движок + дописанный в конец пак):

```bash
python3 tools/pack.py путь/к/Quanta.exe KotBarista.exe
```

Android (Android NDK r27c): движок собирается под arm64, затем редактор сам собирает и подписывает APK.

```bash
cmake -S QuantaEngine_source -B build-android -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=$NDK/build/cmake/android.toolchain.cmake -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-29
```

```bash
ninja -C build-android quanta
```

`libquanta.so` (и `libvulkan_lvp.so` из `tools/build_lavapipe_android.sh` движка — программный Vulkan для телефонов
без Vulkan 1.3) кладутся в `android/arm64-v8a/` рядом с редактором. Дальше «Проект → Экспорт игры → Android (APK)»;
настройки лежат в `game/.quanta/android_export.txt`. Нужен Android 10+ и arm64.

## Модели и свет

Всё сгенерировано скриптами (Blender как модуль Python: `pip install bpy pillow numpy scikit-image`):

| Скрипт | Что делает |
|---|---|
| `tools/heroes.py` | кот, гости и шляпы: цельные «вылепленные» поверхности с запечённым светом |
| `tools/bake.py`, `tools/bake_all.sh` | три кафе и запекание света: утро, день, закат, вечер |
| `tools/ui_cat.py`, `tools/render_cat.mjs` | логотип и значки |
| `tools/audio_cat.py` | музыка и звуки |

## Чужие материалы

- Мебель и город за окном — [KayKit](https://github.com/KayKit-Game-Assets), Kay Lousberg, CC0 (`licenses/KayKit_CC0.txt`).
- Шрифт Nunito — SIL OFL 1.1 (`licenses/Nunito_OFL.txt`).
