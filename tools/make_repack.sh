#!/bin/bash
# Сборка «репака»: движок + игра + лаунчер с озвучкой, разбитые на тома 7z по 95 МБ.
#   tools/make_repack.sh <путь к Quanta.exe> <папка вывода>
set -euo pipefail
ENGINE=${1:?путь к Quanta.exe}
OUT=${2:?папка вывода}
REPO=$(cd "$(dirname "$0")/.." && pwd)
NAME="Иллюзия тени"
STAGE="$OUT/stage/$NAME"
rm -rf "$OUT/stage" && mkdir -p "$STAGE"
cp "$ENGINE" "$STAGE/Quanta.exe"
cp "$REPO/launcher/"* "$STAGE/"
rsync -a --exclude autopilot.lua --exclude manifest.tsv --exclude '*.part' "$REPO/game/" "$STAGE/game/"
cat > "$STAGE/ПРОЧТИ.txt" <<'EOF'
ИЛЛЮЗИЯ ТЕНИ — стелс-экшен об иллюзионистах-аферистах.

Запуск: «Играть.bat» (с озвучкой). Если озвучки нет — «Играть без звука.bat».
Требования: Windows 10/11 x64, видеокарта с Vulkan 1.3, 8 ГБ ОЗУ.

Модели и текстуры: Poly Haven (CC0). Персонажи: MakeHuman (CC0).
Озвучка: нейроголоса Microsoft (Edge Read Aloud). Движок: Quanta Engine.
EOF
mkdir -p "$OUT/parts" && rm -f "$OUT/parts/"*
(cd "$OUT/stage" && 7z a -t7z -mx=1 -v95m "$OUT/parts/IllusionTeni.7z" "$NAME" >/dev/null)
ls -la "$OUT/parts"
du -sh "$OUT/parts"
