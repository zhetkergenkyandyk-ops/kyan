#!/bin/bash
# движения всех персонажей + anim_data.lua, без перерисовки текстур
cd $(dirname $0); T=$(mktemp -d); export NUMBA_NUM_THREADS=1
for g in "hero orderly" "orderly2 hunter" "hunter2 runner" "runner2 director"; do python3 reanim.py ../game/models $T $g > $T/log_${g// /_} & done; wait; cat $T/log_*; cp $T/*.glb ../game/models/ && python3 -c "import anims; anims.data_lua('../game/scripts/anim_data.lua')"; rm -r $T
