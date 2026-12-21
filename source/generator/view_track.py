# Обзорный кадр трассы: камера над дорогой в точке frac (0..1) длины, смотрит вперёд по ходу, сдвиг side (м) вбок
import sys, re, math
sys.path.insert(0, '/tmp/claude-0/s/276993531840/scratchpad/gen')
from qscene import N, save
tid, frac = sys.argv[1], float(sys.argv[2]); side = float(sys.argv[3]) if len(sys.argv) > 3 else 0.0; hgt = float(sys.argv[4]) if len(sys.argv) > 4 else 3.0
look = float(sys.argv[5]) if len(sys.argv) > 5 else 0.0
G = '/tmp/claude-0/s/276993531840/scratchpad/game/'
pts = [tuple(map(float, m)) for m in re.findall(r'\{(-?[\d.]+),(-?[\d.]+),(-?[\d.]+)\}', open(G + 'tracks/%s/data.lua' % tid).read())]
i = int(frac * len(pts)) % len(pts); p = pts[i]; q = pts[(i + 6) % len(pts)]
tx, tz = q[0] - p[0], q[2] - p[2]; l = math.hypot(tx, tz); tx /= l; tz /= l; rx, rz = -tz, tx
yaw = math.atan2(-tx, -tz) + look
root = N('V', 'Node3D'); t = root.add(N('Track', 'Node3D')); t.instance = 'res://tracks/%s/track.tscn' % tid
root('Cam', 'Camera3D', current=True, position=(p[0] + rx * side, p[1] + hgt, p[2] + rz * side), rotation=(-0.06, yaw, 0.0), fov=62.0, far=12000.0)
save(root, G + 'view.tscn')
