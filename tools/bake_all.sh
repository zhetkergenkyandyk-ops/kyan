#!/bin/sh
# печёт свет всех трёх кафе на четыре времени суток (на 4 ядрах CPU — около 80 минут)
# нужно: pip install bpy==5.3.* pillow numpy ; паки KayKit в tools/kaykit
cd "$(dirname "$0")"
for L in 1 2 3; do python3 bake.py $L morning,day,sunset,evening 1536 24 ../game/assets/room || exit 1; done
for L in 4 5 6 7 8 9; do python3 bake.py $L morning,day,sunset,evening 1280 16 ../game/assets/room || exit 1; done   # залы: терраса, крыша, зимний сад, лунный джаз, пляж, космос
