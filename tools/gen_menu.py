#!/usr/bin/env python3
"""Сцена главного меню «Ловкость рук»: ночная крыша небоскрёба, Ян «Туз» Корвин, голограмма туза, огни города."""
import math, random, os

random.seed(7)
OUT = os.path.join(os.path.dirname(__file__), '..', 'game', 'scenes', 'menu.tscn')
L = ['[quanta_scene format=1]', '']


def v3(x, y, z): return f'Vector3({x:.4f}, {y:.4f}, {z:.4f})'
def col(r, g, b, a=1.0): return f'Color({r:.4f}, {g:.4f}, {b:.4f}, {a:.4f})'


def node(name, typ, parent=None, **props):
    s = f'[node name="{name}" type="{typ}"' + (f' parent="{parent}"' if parent else '') + ']'
    L.append(s)
    for k, v in props.items():
        if isinstance(v, bool): v = 'true' if v else 'false'
        elif isinstance(v, str) and not v.startswith(('Vector', 'Color', '[', '"')): v = f'"{v}"'
        L.append(f'{k} = {v}')
    L.append('')


def tex(name, scale=1.0):
    return dict(albedo_texture=f'"res://textures/{name}_albedo.png"', normal_texture=f'"res://textures/{name}_normal.png"',
                orm_texture=f'"res://textures/{name}_orm.png"', roughness=1.0, metallic=1.0, uv1_triplanar=True,
                uv1_scale=v3(scale, scale, 1))


node('Меню', 'Node3D', script='"res://scripts/menu.lua"')
node('Окружение', 'WorldEnvironment', '.', background_mode=1, background_color=col(0.01, 0.015, 0.035),
     ambient_light_source=2, ambient_light_color=col(0.25, 0.27, 0.38), ambient_light_energy=0.3, tonemap_mode=5, tonemap_exposure=1.0,
     auto_exposure=False, ssr_enabled=True, ssao_enabled=True, glow_enabled=True, glow_intensity=1.1, glow_hdr_threshold=1.1,
     volumetric_fog_enabled=False, volumetric_fog_density=0.003, volumetric_fog_anisotropy=0.6, volumetric_fog_length=80,
     ssil_enabled=True, gi_method=0, ray_tracing=2, rt_distance=60, contact_shadows=True, vignette=0.45, chromatic_aberration=0.15,
     film_grain=0.05, sharpen=0.3, adjustment_enabled=True, adjustment_contrast=1.08, adjustment_saturation=1.1)
node('Луна', 'DirectionalLight3D', '.', rotation=v3(-0.5, 2.4, 0), light_color=col(0.55, 0.65, 1.0), light_energy=0.35, shadow_enabled=True)

# крыша
node('Крыша', 'StaticBody3D', '.')
node('Форма', 'CollisionShape3D', 'Крыша', shape=0, size=v3(40, 1, 40), position=v3(0, -0.5, 0))
node('Пол', 'MeshInstance3D', 'Крыша', mesh=1, size=v3(40, 1, 40), position=v3(0, -0.5, 0), **tex('concrete', 0.25))
node('Подиум', 'MeshInstance3D', 'Крыша', mesh=4, top_radius=3.2, bottom_radius=3.2, height=0.2, radial_segments=64, position=v3(0, 0.1, 0), **tex('marble', 0.5))
node('Кольцо', 'MeshInstance3D', 'Крыша', mesh=7, inner_radius=3.15, outer_radius=3.3, position=v3(0, 0.2, 0),
     albedo_color=col(1, 0.75, 0.35), emission=col(1, 0.7, 0.3), emission_energy=6)
# парапет
for i, (x, z, sx, sz) in enumerate([(0, -20, 40, 0.4), (0, 20, 40, 0.4), (-20, 0, 0.4, 40), (20, 0, 0.4, 40)]):
    node(f'Парапет{i}', 'MeshInstance3D', 'Крыша', mesh=1, size=v3(sx, 1.1, sz), position=v3(x, 0.55, z), **tex('concrete', 0.5))
    node(f'Стекло{i}', 'MeshInstance3D', 'Крыша', mesh=1, size=v3(sx if sx > 1 else 0.05, 1.0, sz if sz > 1 else 0.05),
         position=v3(x, 1.6, z), albedo_color=col(0.7, 0.85, 1, 0.18), transparency=2, roughness=0.05, metallic=0.0)
# столик с картами
node('Столик', 'MeshInstance3D', 'Крыша', mesh=4, top_radius=0.45, bottom_radius=0.45, height=0.05, radial_segments=48, position=v3(1.4, 0.92, 0.6), **tex('metal', 1))
node('Ножка', 'MeshInstance3D', 'Крыша', mesh=4, top_radius=0.04, bottom_radius=0.06, height=0.9, position=v3(1.4, 0.55, 0.6), **tex('metal', 1))
for i in range(7):
    a = -0.6 + i * 0.2
    node(f'Карта{i}', 'MeshInstance3D', 'Крыша', mesh=1, size=v3(0.063, 0.003, 0.088),
         position=v3(1.4 + math.sin(a) * 0.14, 0.98 + i * 0.002, 0.6 + math.cos(a) * 0.14 - 0.1), rotation=v3(0, a, 0),
         albedo_color=col(0.95, 0.93, 0.88), roughness=0.4)
# прожекторы на крыше
for i, (x, z) in enumerate([(-6, -6), (6, -6), (-6, 6), (6, 6)]):
    node(f'Прожектор{i}', 'SpotLight3D', '.', position=v3(x, 7, z), rotation=v3(-1.35, math.atan2(x, z), 0), light_color=col(1, 0.8, 0.5) if i % 2 == 0 else col(0.5, 0.75, 1),
         light_energy=90, spot_range=18, spot_angle=22, shadow_enabled=True)
# свет на героя
node('СветГероя', 'OmniLight3D', '.', position=v3(2.0, 2.4, 2.6), light_color=col(1, 0.82, 0.6), light_energy=40, omni_range=8, shadow_enabled=True)
node('Контровой', 'OmniLight3D', '.', position=v3(-1.5, 2.8, -2.5), light_color=col(0.4, 0.7, 1), light_energy=50, omni_range=8)

# герой
node('Ян', 'Humanoid3D', '.', position=v3(0, 0.2, 0), rotation=v3(0, 3.14159 + 0.5, 0), face_motion=False, height=1.78, animation=1,
     shirt_color=col(0.09, 0.1, 0.22), pants_color=col(0.04, 0.04, 0.05), shoes_color=col(0.02, 0.02, 0.02),
     skin_color=col(0.86, 0.68, 0.56), hair_color=col(0.1, 0.07, 0.05))

# голограмма туза
node('Голограмма', 'Node3D', '.', position=v3(-1.2, 3.6, -3.4))
node('Туз', 'Sprite3D', 'Голограмма', texture='"res://textures/card_ace.png"', pixel_size=1.6, billboard=2, modulate=col(0.6, 0.9, 1.0, 0.85))
node('Кольцо', 'MeshInstance3D', 'Голограмма', mesh=7, inner_radius=1.9, outer_radius=2.0, albedo_color=col(0.3, 0.8, 1),
     emission=col(0.3, 0.8, 1), emission_energy=10)
node('Вращение', 'Rotator3D', 'Голограмма/Кольцо', speed=v3(30, 55, 0))
node('Кольцо2', 'MeshInstance3D', 'Голограмма', mesh=7, inner_radius=2.3, outer_radius=2.36, albedo_color=col(1, 0.75, 0.35),
     emission=col(1, 0.7, 0.3), emission_energy=8)
node('Вращение', 'Rotator3D', 'Голограмма/Кольцо2', speed=v3(-45, 20, 15))
node('Свет', 'OmniLight3D', 'Голограмма', light_color=col(0.4, 0.8, 1), light_energy=60, omni_range=14)
node('Искры', 'GPUParticles3D', 'Голограмма', amount=1800, lifetime=3.0, emission_shape=3, emission_radius=2.0,
     color_start=col(0.5, 0.9, 1), color_end=col(0.9, 0.5, 1, 0), emission_energy=4, initial_velocity_min=0.1, initial_velocity_max=0.8)

# город
node('Город', 'Node3D', '.')
i = 0
for ring, (r0, r1, n) in enumerate([(45, 90, 26), (95, 170, 34), (175, 320, 40)]):
    for k in range(n):
        a = k / n * math.tau + random.uniform(-0.08, 0.08)
        r = random.uniform(r0, r1)
        x, z = math.cos(a) * r, math.sin(a) * r
        w, d = random.uniform(16, 34), random.uniform(16, 30)
        top = random.uniform(-30, 70) if ring == 0 else random.uniform(-10, 140)
        h = top + 220
        i += 1
        node(f'Башня{i}', 'MeshInstance3D', 'Город', position=v3(x, top - h / 2, z), mesh=1, size=v3(w, h, d),
             albedo_texture='"res://textures/city_windows.png"', shading_mode=0, uv1_scale=v3(0.125, 1 / 11, 1), cast_shadow=False,
             uv1_triplanar=True, albedo_color=col(*([random.uniform(0.6, 1.0)] * 3)), rotation=v3(0, random.uniform(0, 3.14), 0))
        if random.random() < 0.5:
            node(f'Огонь{i}', 'MeshInstance3D', 'Город', position=v3(x, top + 1.5, z), mesh=1, size=v3(1, 2.5, 1),
                 albedo_color=col(1, 0.1, 0.08), emission=col(1, 0.1, 0.08), emission_energy=12)
# огни улиц далеко внизу
node('Улицы', 'MeshInstance3D', 'Город', position=v3(0, -220, 0), mesh=5, plane_size='Vector2(2400, 2400)',
     albedo_color=col(0.02, 0.02, 0.03), emission=col(1, 0.6, 0.25), emission_energy=0.6, roughness=1.0)

node('Камера', 'Camera3D', '.', position=v3(3.5, 1.7, 4.5), fov=55, near=0.05, far=3000, current=True)

with open(OUT, 'w', encoding='utf-8') as f:
    f.write('\n'.join(L))
print('menu.tscn:', len(L), 'строк')
