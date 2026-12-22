# сцена проверки трамплина: view.tscn со скриптом view_stunt.lua (камера ставится скриптом)
import sys
sys.path.insert(0, '/tmp/claude-0/s/276993531840/scratchpad/gen')
from qscene import N, save
tid = sys.argv[1]
root = N('V', 'Node3D', script='res://scripts/view_stunt.lua'); t = root.add(N('Track', 'Node3D')); t.instance = 'res://tracks/%s/track.tscn' % tid
root('Cam', 'Camera3D', current=True, position=(0.0, 0.0, 0.0), fov=62.0, far=12000.0)
save(root, '/tmp/claude-0/s/276993531840/scratchpad/game/view.tscn')
