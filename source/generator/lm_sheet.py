# Просмотр моделей: сетка 4×3 на кадр. python3 lm_sheet.py имена… → game_lm/sheet.tscn
import sys, os, json, re
H = os.path.dirname(os.path.abspath(__file__)); S = os.path.dirname(H); info = json.load(open(H + '/lm_info.json')); ns = sys.argv[1:]
o = ['[quanta_scene format=1]\n\n[node name="V" type="Node3D"]\nscript = "res://sheet.lua"\n\n[node name="Env" type="WorldEnvironment" parent="."]\nbackground_mode = 2\nsky_type = 1\nturbidity = 2.0\ntonemap_mode = 4\nssao_enabled = true\n\n[node name="Sun" type="DirectionalLight3D" parent="."]\nrotation = Vector3(-0.7, 0.6, 0.0)\nlight_energy = 1.6\nshadow_enabled = true\n\n[node name="Cam" type="Camera3D" parent="."]\ncurrent = true\nfov = 30.0\n']
for i, n in enumerate(ns):
    r = info['lm_' + n]; s = 2.0 / max(r['size'][0], r['size'][1], r['size'][2] * .8); p = i // 12; c = i % 12; x = (c % 4 - 1.5) * 2.7 + p * 60; y = (1 - c // 3 // 1) if 0 else (1 - c // 4) * 2.35
    cen = [r['min'][k] + r['size'][k] / 2 for k in range(3)]; import math; a = -.5; cx = cen[0] * math.cos(a) + cen[2] * math.sin(a); cz = -cen[0] * math.sin(a) + cen[2] * math.cos(a)
    o.append('[node name="M%d" type="MeshInstance3D" parent="."]\nmesh = 9\nmesh_file = "res://models/lm_%s.glb"\nposition = Vector3(%.4f, %.4f, %.4f)\nrotation = Vector3(0.0, %.3f, 0.0)\nscale = Vector3(%.5f, %.5f, %.5f)\n' % (i, n, x - cx * s, y - cen[1] * s, -cz * s, a, s, s, s))
g = S + '/game_lm'; os.makedirs(g, exist_ok=True)
for d in ('models', 'tex'):
    if not os.path.islink(g + '/' + d): os.symlink('../game/' + d, g + '/' + d)
open(g + '/sheet.tscn', 'w').write('\n'.join(o)); open(g + '/sheet.lua', 'w').write('local f = 0\nfunction _process(dt)\n  local p = math.floor(f / 4); local c = get_node("Cam"); c.position = Vector3(p * 60, 3.2, 13.6); c:look_at(Vector3(p * 60, 0, 0)); f = f + 1\nend\n')
q = open(S + '/game/project.quanta').read(); open(g + '/project.quanta', 'w').write(re.sub(r'(?m)^run/main_scene.*', 'run/main_scene = "res://sheet.tscn"', q))
