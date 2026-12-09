#!/bin/bash
# Загрузка всех CC0-ассетов Poly Haven в game/assets (параллельно)
ROOT=$(dirname "$0")/..
cd "$ROOT"
grep -v '^#' tools/assets_list.txt | grep . | xargs -P 6 -L 1 sh -c 'python3 -I tools/polyhaven_fetch.py model "$0" "$1" game/assets/models || echo "FAIL model $0"'
grep -v '^#' tools/textures_list.txt | grep . | xargs -P 6 -L 1 sh -c 'python3 -I tools/polyhaven_fetch.py texture "$0" "$1" game/assets/textures || echo "FAIL tex $0"'
echo DONE
