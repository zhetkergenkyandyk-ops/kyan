import sys, time; sys.path.insert(0, '.')
from tex import *
O = 'out/tex/'
t0 = time.time()
if 0: road_texture(O + 'road_line', 2048, 'line', 1)
if 0: road_texture(O + 'road_circuit', 2048, 'circuit', 2, base=(0.095, 0.095, 0.1))
if 0: road_texture(O + 'road_city', 2048, 'city', 3, wet=True)
if 0: road_texture(O + 'road_desert', 2048, 'line', 4, base=(0.16, 0.13, 0.11))
if 0: road_texture(O + 'road_snow', 2048, 'line', 5, base=(0.15, 0.15, 0.16))
print('roads', time.time() - t0)
curb(O + 'curb'); curb(O + 'curb_blue', c1=(0.05, 0.2, 0.7))
concrete(O + 'concrete', seed=5)
concrete(O + 'barrier', seed=6, stripes=[(0.0, 0.12, (0.75, 0.08, 0.06)), (0.88, 1.0, (0.9, 0.9, 0.88))], rough=0.8)
concrete(O + 'wall_dark', seed=8, tint=(0.33, 0.33, 0.35))
metal_galv(O + 'galv')
for i, c in enumerate([(0.65, 0.15, 0.08), (0.08, 0.3, 0.55), (0.12, 0.42, 0.2), (0.75, 0.55, 0.1), (0.45, 0.45, 0.47), (0.55, 0.08, 0.3)]):
    corrugated(O + 'container%d' % i, color=c, seed=20 + i)
for k, kind in enumerate(['grass', 'rock', 'sand', 'gravel', 'dirt', 'snow', 'redrock', 'forestfloor']):
    terrain_layer(O + 't_' + kind, 1024, kind, 40 + k)
terrain_layer(O + 't_grass_autumn', 1024, 'grass', 60, tint=(1.35, 1.0, 0.55))
terrain_layer(O + 't_grass_dry', 1024, 'grass', 61, tint=(1.4, 1.15, 0.6))
print('terrain', time.time() - t0)
facade(O + 'facade0', seed=11, wall=(0.55, 0.5, 0.45))
facade(O + 'facade1', seed=12, wall=(0.2, 0.22, 0.25), glass=(0.1, 0.18, 0.25), style=1, floors=16, cols=8, lit=0.45)
facade(O + 'facade2', seed=13, wall=(0.6, 0.35, 0.25), floors=10, cols=5)
facade(O + 'facade3', seed=14, wall=(0.75, 0.74, 0.7), glass=(0.15, 0.2, 0.22), floors=14, cols=7, lit=0.5)
crowd(O + 'crowd')
checker(O + 'checker')
for i, (t, bg, fg) in enumerate([('VELOXA', (0.05, 0.08, 0.15), (0.3, 0.75, 1.0)), ('NITRO X', (0.9, 0.1, 0.1), (1, 1, 1)), ('APEX TYRES', (0.05, 0.05, 0.05), (1.0, 0.85, 0.1)),
                                  ('TURBO OIL', (0.0, 0.35, 0.2), (1, 1, 1)), ('VORTEX', (1, 1, 1), (0.1, 0.1, 0.12)), ('STEPPE RACING', (0.95, 0.55, 0.05), (0.05, 0.05, 0.05))]):
    save_img(O + 'ad%d_albedo.jpg' % i, text_image(1024, 256, t, bg, fg, stripe=(0.9, 0.9, 0.9) if i % 2 else None))
print('done', time.time() - t0)
