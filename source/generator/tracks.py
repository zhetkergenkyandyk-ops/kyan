# Темы 8 трасс и сборка сцен трасс (track.tscn) для игры
import sys, os, json, math, shutil
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import track, glb, tex
from track import polar_loop, sample_h
from qscene import N, C, save, model
import layouts, props, props2, dress, ground_col, road_edge

GAME = os.environ.get('GAME', '/tmp/claude-0/s/276993531840/scratchpad/game')
glb.SHARED_DIR = os.path.join(GAME, 'tex', 'm')   # дорога, отбойники, бетон — общие файлы без потерь

def env_day(**kw):
    p = dict(background_mode=2, sky_type=1, turbidity=2.0, tonemap_mode=4, tonemap_exposure=1.0, auto_exposure=False,
             ssr_enabled=True, ssao_enabled=True, ssao_radius=1.2, glow_enabled=True, clouds_enabled=True, clouds_coverage=0.35,
             fog_enabled=True, fog_density=0.00022, fog_sun_scatter=0.35, ssil_enabled=True, gi_method=0, vignette=0.2, motion_blur=0.0, chromatic_aberration=0.0,
             wind_strength=1.0)
    p.update(kw); return p

THEMES = {
 'alpine': dict(id='alpine', name='Альпийский перевал', seed=11, relief='mountains', relief_height=380, size=4096.0,
     ctrl=polar_loop(700, [(2,.18),(3,.14),(5,.1),(7,.07),(9,.05)], 4, 72), width=12, smooth=3, profile_smooth=90, max_grade=0.07, bank=20,
     road_tex='road_line', road_tile=12, walls='guardrail', runoff=5.0, layer4='snow_high', snow_q=0.88, carve=60,
     layers=[('t_grass2', 14, (1, 1, 1)), ('t_alprock', 22, (1, 1, 1)), ('t_gravel', 4, (1, 1, 1)), ('t_snow', 8, (1, 1, 1))],
     env=env_day(turbidity=1.6, clouds_coverage=0.45), sun=((-0.6, 2.2, 0), 1.45, (1.0, 0.96, 0.9)),
     trees=dict(type=1, count=2600, height=17, forests=9, rad=(220, 420)), grass=dict(col=((.1, .13, .06), (.3, .34, .15)), dry=.3, flowers=.03),
     rocks=60, rock_col=(0.5, 0.49, 0.47), grip=1.0, music='alpine'),
}

def env_night(**kw):
    p = dict(background_mode=2, sky_type=0, sky_top_color=C(0.004, 0.006, 0.016), sky_horizon_color=C(0.035, 0.03, 0.06), ground_horizon_color=C(0.02, 0.02, 0.03),
             ground_bottom_color=C(0.01, 0.01, 0.012), ambient_light_source=2, ambient_light_color=C(0.12, 0.13, 0.2), ambient_light_energy=0.35,
             tonemap_mode=4, tonemap_exposure=1.25, ssr_enabled=True, ssao_enabled=True, glow_enabled=True, glow_intensity=1.4, fog_enabled=True,
             fog_density=0.0012, fog_light_color=C(0.08, 0.07, 0.12), vignette=0.25, motion_blur=0.0, chromatic_aberration=0.0, ssil_enabled=True, gi_method=0)
    p.update(kw); return p

def _water(level=0.0, **kw): return lambda T, R, root, rng, o, r: props.water(T, R, root, rng, o, r, level=level, **kw)
def _lake(ice=True): return lambda T, R, root, rng, o, r: props.water(T, R, root, rng, o, r, level=T['_lake'] - 0.6, ice=ice, size=T['lake'] * 2.4)

THEMES.update({
 'canyon': dict(id='canyon', name='Красный каньон', seed=23, relief='desert', relief_height=170, size=4096.0,
     ctrl=polar_loop(760, [(2,.22),(3,.1),(4,.08),(6,.06),(8,.04)], 21, 72, (1.2, .85)), width=13, smooth=2, profile_smooth=110, max_grade=0.06, bank=18,
     road_tex='road_desert', road_tile=12, walls='guardrail', runoff=6.0, layer4='patches', carve=80,
     layers=[('t_sand', 8, (1, .9, .8)), ('t_redrock', 26, (1, 1, 1)), ('t_gravel2', 4, (1, .9, .8)), ('t_dirt', 7, (1, .8, .65))],
     env=env_day(turbidity=4.5, clouds_coverage=0.15, fog_density=0.00028, fog_light_color=C(0.85, 0.6, 0.45), fog_sun_scatter=0.6),
     sun=((-0.14, 1.1, 0), 1.6, (1.0, 0.72, 0.48)), grass=dict(col=((.36, .3, .18), (.6, .52, .32)), dry=.9, flowers=0, density=7, h=.5),
     rocks=140, rock_col=(0.62, 0.33, 0.2), grip=0.97),
 'neon': dict(id='neon', name='Неоновый город', seed=37, relief='flat', relief_height=3, size=4096.0,
     ctrl=layouts.CITY, width=14, smooth=1, profile_smooth=60, flat_road=0.8, bank=0, road_tex='road_city', road_tile=14, walls='concrete', runoff=3.0, carve=30,
     shoulder_color=(0.35, 0.35, 0.37, 1), curb_curv=1 / 80,
     layers=[('t_concrete', 6, (0.6, 0.6, 0.62)), ('t_rock', 12, (0.6, 0.6, 0.6)), ('t_concrete', 4, (0.55, 0.55, 0.55)), ('t_gravel2', 4, (0.5, 0.5, 0.5))],
     env=env_night(), sun=((-0.9, 0.7, 0), 0.06, (0.6, 0.7, 1.0)), shadow_dist=150.0, grip=0.95,
     extra=[lambda T, R, root, rng, o, r: props.city_blocks(T, R, root, rng, o, r, night=True),
            lambda T, R, root, rng, o, r: props.street_lights(T, R, root, rng, o, r, every=30.0, light_every=1, energy=9.0, both=True)]),
 'gp': dict(id='gp', name='Гран-при «Велокс»', seed=41, relief='hills', relief_height=36, size=4096.0,
     ctrl=layouts.GP, width=15, smooth=2, profile_smooth=120, max_grade=0.04, bank=10, road_tex='road_circuit', road_tile=12,
     walls='concrete', runoff=14.0, carve=90, curb_tex='curb', curb_curv=1 / 160, 
     layers=[('t_grass', 6, (0.82, 0.88, 0.7)), ('t_rock', 12, (1, 1, 1)), ('t_grass2', 10, (1, 1, 1)), ('t_gravel2', 4, (1, 1, 1))], layer4='patches',
     env=env_day(turbidity=1.3, clouds_coverage=0.3), sun=((-0.85, -0.6, 0), 1.5, (1.0, 0.97, 0.92)),
     trees=dict(type=0, count=1400, height=13, forests=10, rad=(150, 300), roadside=8), grass=dict(col=((.09, .13, .05), (.27, .33, .13)), dry=.18, flowers=.0, density=60, h=.18),
     rocks=0, grip=1.03, extra=[lambda T, R, root, rng, o, r: props.grandstands(T, R, root, rng, o, r, 5)]),
 'coast': dict(id='coast', name='Лазурное побережье', seed=53, relief='island', relief_height=150, size=4096.0,
     ctrl=polar_loop(640, [(2,.12),(3,.16),(5,.08),(7,.06)], 31, 72), width=12, smooth=3, profile_smooth=100, max_grade=0.07, bank=18, road_min_h=4.0, sea_floor=-30,
     road_tex='road_line', road_tile=12, walls='guardrail', runoff=4.5, layer4='beach', beach_h=1.2, carve=60,
     layers=[('t_grass2', 12, (1, 1, 1)), ('t_rock', 14, (1, 1, 1)), ('t_gravel', 4, (1, 1, 1)), ('t_beach', 8, (1, 1, 1))],
     env=env_day(turbidity=2.2, clouds_coverage=0.25, fog_density=0.00018), sun=((-0.28, -2.4, 0), 1.5, (1.0, 0.88, 0.72)),
     trees=dict(type=0, count=1200, height=11, forests=10, rad=(150, 320), tint=(0.95, 1.0, 0.9)), grass=dict(col=((.12, .14, .06), (.36, .38, .18)), dry=.35, flowers=.04),
     rocks=50, rock_col=(0.6, 0.57, 0.52), grip=1.0, extra=[_water(0.0)]),
 'autumn': dict(id='autumn', name='Осенний лес', seed=67, relief='hills', relief_height=110, size=4096.0,
     ctrl=polar_loop(620, [(2,.2),(3,.12),(4,.1),(6,.08),(9,.05)], 41, 80), width=11, smooth=3, profile_smooth=80, max_grade=0.08, bank=22,
     road_tex='road_line', road_tile=12, walls='guardrail', runoff=4.5, layer4='patches', carve=55,
     layers=[('t_grass_autumn', 5, (1, 1, 1)), ('t_rock', 12, (1, 1, 1)), ('t_dirt', 5, (1, 1, 1)), ('t_forestfloor', 5, (1, 1, 1))],
     env=env_day(turbidity=3.0, clouds_coverage=0.6, fog_density=0.0007, fog_light_color=C(0.75, 0.68, 0.6), fog_sun_scatter=0.5, volumetric_fog_enabled=True, volumetric_fog_density=0.008),
     sun=((-0.35, 0.4, 0), 1.3, (1.0, 0.83, 0.62)),
     trees=dict(type=0, season=1, count=2400, height=15, forests=12, rad=(180, 360), roadside=20), grass=dict(col=((.24, .18, .07), (.52, .38, .16)), dry=.55, flowers=0),
     rocks=40, rock_col=(0.45, 0.43, 0.4), grip=0.98),
 'frozen': dict(id='frozen', name='Ледяная долина', seed=79, relief='valley', relief_height=170, size=4096.0, lake=430,
     ctrl=polar_loop(600, [(2,.15),(3,.15),(5,.1),(8,.05)], 51, 72), width=12, smooth=3, profile_smooth=90, max_grade=0.07, bank=16,
     road_tex='road_snow', road_tile=12, walls='guardrail', runoff=5.0, layer4='patches', carve=55, shoulder_color=(0.75, 0.77, 0.8, 1),
     layers=[('t_snow', 8, (1, 1, 1)), ('t_alprock', 20, (0.9, 0.93, 1.0)), ('t_snow', 5, (0.95, 0.96, 1.0)), ('t_gravel', 4, (0.85, 0.87, 0.9))],
     env=env_day(turbidity=1.4, clouds_coverage=0.25, fog_density=0.0003, fog_light_color=C(0.75, 0.82, 0.95)), sun=((-0.3, 2.8, 0), 1.35, (1.0, 0.93, 0.85)),
     trees=dict(type=1, count=2000, height=15, forests=10, rad=(200, 380), tint=(0.78, 0.86, 0.9)),
     rocks=50, rock_col=(0.55, 0.57, 0.62), grip=0.82, extra=[_lake(True)]),
 'port': dict(id='port', name='Порт на закате', seed=97, relief='port', land=(980, 760), relief_height=3, size=4096.0,
     ctrl=layouts.PORT, width=14, smooth=1, profile_smooth=60, flat_road=3.0, bank=0, road_tex='road_city', road_tile=14, walls='concrete', runoff=3.5, carve=30,
     shoulder_color=(0.45, 0.45, 0.46, 1), curb_curv=1 / 80,
     layers=[('t_concrete', 6, (0.7, 0.7, 0.7)), ('t_rock', 12, (0.8, 0.8, 0.8)), ('t_concrete', 4, (0.65, 0.65, 0.65)), ('t_beach', 6, (1, 1, 1))],
     env=env_day(turbidity=5.0, clouds_coverage=0.4, fog_density=0.0004, fog_light_color=C(0.9, 0.55, 0.4), fog_sun_scatter=0.7, tonemap_exposure=1.15),
     sun=((-0.07, -1.9, 0), 1.4, (1.0, 0.55, 0.3)), grip=0.98,
     extra=[_water(0.0), lambda T, R, root, rng, o, r: props.port(T, R, root, rng, o, r),
            lambda T, R, root, rng, o, r: props.street_lights(T, R, root, rng, o, r, every=40.0, light_every=2, energy=8.0, both=False)]),
})

# новые трассы (на тех же текстурах — файл игры не растёт)
THEMES.update({
 'pines': dict(id='pines', name='Сосновый бор', seed=61, relief='mountains', relief_height=210, size=4096.0,
     ctrl=polar_loop(660, [(2,.16),(3,.13),(4,.1),(7,.06),(10,.03)], 61, 76), width=11, smooth=3, profile_smooth=85, max_grade=0.075, bank=20,
     road_tex='road_line', road_tile=12, walls='guardrail', runoff=4.5, layer4='patches', carve=55,
     layers=[('t_forestfloor', 6, (1, 1, 1)), ('t_rock', 14, (1, 1, 1)), ('t_gravel', 4, (1, 1, 1)), ('t_grass2', 10, (0.9, 0.95, 0.85))],
     env=env_day(turbidity=2.4, clouds_coverage=0.4, fog_density=0.0006, fog_light_color=C(0.72, 0.76, 0.74), fog_sun_scatter=0.55),
     sun=((-0.3, 1.4, 0), 1.4, (1.0, 0.9, 0.76)),
     trees=dict(type=1, count=3200, height=19, forests=13, rad=(170, 360), roadside=16), grass=dict(col=((.07, .1, .04), (.22, .27, .11)), dry=.25, flowers=.01),
     rocks=50, rock_col=(0.47, 0.46, 0.44), grip=0.99, music='alpine'),
 'dunes': dict(id='dunes', name='Песчаные дюны', seed=71, relief='desert', relief_height=80, size=4096.0,
     ctrl=polar_loop(820, [(2,.2),(3,.12),(5,.07),(7,.04)], 71, 72, (1.25, .82)), width=14, smooth=2, profile_smooth=120, max_grade=0.05, bank=14,
     road_tex='road_desert', road_tile=12, walls='guardrail', runoff=6.0, layer4='patches', carve=70,
     layers=[('t_beach', 8, (1.0, 0.93, 0.8)), ('t_sand', 10, (1, 0.95, 0.85)), ('t_gravel2', 4, (1, .92, .8)), ('t_sand', 6, (0.95, 0.86, 0.72))],
     env=env_day(turbidity=4.0, clouds_coverage=0.08, fog_density=0.00026, fog_light_color=C(0.9, 0.78, 0.6), fog_sun_scatter=0.5),
     sun=((-0.9, 0.5, 0), 1.7, (1.0, 0.92, 0.8)), grass=dict(col=((.4, .36, .22), (.62, .56, .36)), dry=1.0, flowers=0, density=4, h=.45),
     rocks=40, rock_col=(0.7, 0.55, 0.4), grip=0.96),
 'lakes': dict(id='lakes', name='Озёрный край', seed=83, relief='valley', relief_height=120, size=4096.0, lake=380,
     ctrl=polar_loop(580, [(2,.14),(3,.14),(5,.09),(8,.05)], 83, 72), width=12, smooth=3, profile_smooth=90, max_grade=0.07, bank=16,
     road_tex='road_line', road_tile=12, walls='guardrail', runoff=5.0, layer4='patches', carve=55,
     layers=[('t_grass', 6, (0.9, 0.95, 0.8)), ('t_rock', 14, (1, 1, 1)), ('t_grass2', 10, (1, 1, 1)), ('t_gravel', 4, (1, 1, 1))],
     env=env_day(turbidity=2.0, clouds_coverage=0.3, fog_density=0.00025), sun=((-0.25, -1.2, 0), 1.45, (1.0, 0.84, 0.64)),
     trees=dict(type=0, count=1800, height=14, forests=11, rad=(170, 340), roadside=10), grass=dict(col=((.1, .14, .05), (.3, .36, .14)), dry=.2, flowers=.05),
     rocks=40, rock_col=(0.52, 0.5, 0.47), grip=1.0, extra=[_lake(False)]),
})

# новые локации: джунгли, Сан-Франциско, Майами
THEMES.update({
 'jungle': dict(id='jungle', name='Затерянные джунгли', seed=101, relief='hills', relief_height=140, size=4096.0, lake=330,
     ctrl=polar_loop(640, [(2,.18),(3,.14),(4,.1),(6,.08),(9,.05)], 101, 80), width=11, smooth=3, profile_smooth=70, max_grade=0.09, bank=22,
     road_tex='road_line', road_tile=12, walls='guardrail', runoff=4.0, layer4='patches', carve=50, shoulder_color=(0.3, 0.3, 0.2, 1),
     crests=dict(n=4, A=2.2, L=38),
     layers=[('t_forestfloor', 5, (0.8, 0.95, 0.7)), ('t_rock', 12, (0.75, 0.85, 0.7)), ('t_dirt', 5, (0.85, 0.7, 0.55)), ('t_grass2', 8, (0.75, 1.0, 0.7))],
     env=env_day(turbidity=3.0, clouds_coverage=0.45, fog_density=0.0006, fog_light_color=C(0.6, 0.74, 0.55), fog_sun_scatter=0.6,
                 volumetric_fog_enabled=True, volumetric_fog_density=0.005, tonemap_exposure=1.1),
     sun=((-0.5, 0.9, 0), 1.5, (1.0, 0.92, 0.75)),
     trees=dict(type=0, count=3600, height=26, forests=16, rad=(170, 360), roadside=12, tint=(0.42, 0.9, 0.3), crown=1.35, bush_n=90, bush_tint=(0.5, 0.82, 0.4)),
     grass=dict(col=((.05, .14, .02), (.16, .38, .05)), dry=.0, flowers=.03, density=90, h=.7),
     rocks=30, rock_col=(0.4, 0.45, 0.36), grip=0.96, extra=[_lake(False), lambda T, R, root, rng, o, r: props2.ruins(T, R, root, rng, o, r)]),
 'sf': dict(id='sf', name='Холмы Сан-Франциско', seed=113, relief='bayhills', land=(860, 700), far_shore=1950, relief_height=70, size=4096.0,
     ctrl=layouts.SF, width=14, smooth=1, profile_smooth=45, max_grade=0.12, bank=0, road_tex='road_city', road_tile=14, walls='concrete', runoff=2.5, carve=30,
     shoulder_color=(0.62, 0.62, 0.6, 1), curb_curv=1 / 80, crests=dict(n=7, A=2.6, L=40, gap=230), road_min_h=4.0, sea_floor=-30,
     layers=[('t_concrete', 6, (0.75, 0.75, 0.74)), ('t_rock', 12, (0.8, 0.8, 0.78)), ('t_concrete', 4, (0.7, 0.7, 0.7)), ('t_beach', 6, (1, 1, 1))], layer4='beach', beach_h=1.0,
     env=env_day(turbidity=2.6, clouds_coverage=0.3, fog_density=0.0007, fog_light_color=C(0.78, 0.8, 0.84), fog_sun_scatter=0.4),
     sun=((-0.55, -2.2, 0), 1.45, (1.0, 0.9, 0.78)), grip=0.98,
     trees=dict(type=0, count=300, height=11, forests=4, rad=(60, 120), roadside=6, bushes=0),
     extra=[_water(0.0), lambda T, R, root, rng, o, r: props2.rows(T, R, root, rng, o, r, 'vict', 6, 8.0, (10.5, 13.5), (8.0, 8.0, 16.0), (12, 18), rows=2,
                       skyline=dict(center=(-450, 380), radius=260, n=26, h_rng=(60, 150))),
            lambda T, R, root, rng, o, r: props2.tram_rails(T, R, root, rng, o, r),
            lambda T, R, root, rng, o, r: props2.bridge(T, R, root, rng, o, r, x=120.0, z0=-660.0, z1=-2080.0),
            lambda T, R, root, rng, o, r: props.street_lights(T, R, root, rng, o, r, every=36.0, light_every=4, energy=5.0, both=True)]),
 'miami': dict(id='miami', name='Майами-Бич', seed=127, relief='bayhills', land=(1060, 360), shore=2.2, relief_height=3, size=4096.0,
     ctrl=layouts.MIAMI, width=15, smooth=1, profile_smooth=60, max_grade=0.05, bank=0, road_tex='road_city', road_tile=14, walls='concrete', runoff=3.0, carve=30,
     shoulder_color=(0.8, 0.78, 0.72, 1), curb_curv=1 / 80, crests=dict(n=3, A=1.8, L=36), road_min_h=2.5, sea_floor=-30,
     layers=[('t_beach', 8, (1.0, 0.97, 0.9)), ('t_concrete', 10, (0.85, 0.85, 0.82)), ('t_concrete', 4, (0.82, 0.82, 0.8)), ('t_beach', 7, (1.05, 1.0, 0.92))], layer4='beach', beach_h=1.2,
     env=env_day(turbidity=3.6, clouds_coverage=0.35, fog_density=0.0004, fog_light_color=C(1.0, 0.7, 0.62), fog_sun_scatter=0.75, tonemap_exposure=1.1),
     sun=((-0.12, -2.6, 0), 1.45, (1.0, 0.62, 0.42)), grip=1.0,
     grass=dict(col=((.08, .16, .04), (.26, .4, .1)), dry=.2, flowers=.0, density=40, h=.2),
     extra=[_water(0.0, color=(0.02, 0.22, 0.25, 0.7)), lambda T, R, root, rng, o, r: props2.rows(T, R, root, rng, o, r, 'deco', 5, 16.0, (12, 26), (16.0, 22.0, 30.0), (16, 26), rows=2, emit=True, setback=10.0,
                       skyline=dict(center=(300, 120), radius=330, n=14, h_rng=(70, 140))),
            lambda T, R, root, rng, o, r: props.street_lights(T, R, root, rng, o, r, every=40.0, light_every=4, energy=6.0, color=(1.0, 0.6, 0.8), both=False)]),
})

def tex_setup():
    d = os.path.join(GAME, 'tex'); os.makedirs(d, exist_ok=True)
    for f in os.listdir(d):   # старые слои (JPEG/PNG) — убрать: в игре только WebP без потерь
        if f.startswith('t_') and not f.endswith('.webp'): os.remove(os.path.join(d, f))
    used = {l[0] for T in THEMES.values() for l in T['layers']}
    for f in os.listdir(os.path.join(os.path.dirname(__file__), 'out/tex')):
        nm = f[:-5]; base = nm[:-2] if nm.endswith('_n') else nm; dst = os.path.join(d, f)
        if f.startswith('t_') and f.endswith('.webp') and base in used and (not os.path.exists(dst) or os.path.getsize(dst) != os.path.getsize(os.path.join(os.path.dirname(__file__), 'out/tex', f))):
            shutil.copy(os.path.join(os.path.dirname(__file__), 'out/tex', f), d)

def scene(T, R, outdir, res):
    rng = np.random.default_rng(T['seed'] + 100)
    line = R['line']; h = R['h']; size = R['size']; hr = R['hr']
    root = N('Track', 'Node3D', groups=['track'])
    root('Env', 'WorldEnvironment', **T['env'])
    rot, en, col = T['sun']
    root('Sun', 'DirectionalLight3D', rotation=rot, light_energy=en, light_color=C(*col), directional_shadow_max_distance=T.get('shadow_dist', 400.0), shadow_virtual=True)
    tp = dict(size=size, resolution=4, data_file=res + 'terrain.terrain', data_id='trk_' + T['id'], data_rev=1, slope_layer=0, lod_distance=160.0, normal_strength=1.6)
    for k, (tname, tile, tint) in enumerate(T['layers']):
        tp['layer%d_texture' % (k + 1)] = 'res://tex/%s.webp' % tname; tp['layer%d_normal' % (k + 1)] = 'res://tex/%s_n.webp' % tname   # 4K без потерь
        tp['layer%d_tile' % (k + 1)] = float(tile); tp['layer%d_tint' % (k + 1)] = C(*tint)
    root('Terrain', 'Terrain3D', **tp)
    bp = dict(tp); bp.update(size=size * 4, resolution=3, data_file=res + 'backdrop.terrain', data_id='bd_' + T['id'], collision=False, lod_distance=400.0)
    for k in range(4): bp['layer%d_tile' % (k + 1)] = tp['layer%d_tile' % (k + 1)] * 3
    root('Backdrop', 'Terrain3D', **bp)
    root.add(model('RoadVis', res + 'road.glb'))   # картинка (с «юбкой» вниз); столкновения — road_col.glb без вертикальных граней
    road = root('Road', 'StaticBody3D', groups=['road'])
    road.add(model('Col', res + 'road_col.glb', visible=False, cast_shadow=False))
    road('S', 'CollisionShape3D', shape=4)
    if os.path.exists(os.path.join(outdir, 'curbs.glb')):
        cb = root('Curbs', 'StaticBody3D'); cb.add(model('M', res + 'curbs.glb')); cb('S', 'CollisionShape3D', shape=4)
    # земля: невидимая сетка столкновений по рельефу вокруг дороги (Terrain3D физике не виден) — ground_col.py
    gr = root('Ground', 'StaticBody3D', groups=['ground'])
    gr.add(model('Col', res + 'ground_col.glb', visible=False, cast_shadow=False)); gr('S', 'CollisionShape3D', shape=4)
    wl = root('Walls', 'StaticBody3D', groups=['walls'])
    wl.add(model('M', res + 'walls.glb'))
    wc = root('WallsCol', 'StaticBody3D', groups=['walls'])   # форма — прямой ребёнок тела, иначе физика её не видит
    wc.add(model('Col', res + 'walls_col.glb', visible=False)); wc('S', 'CollisionShape3D', shape=4)
    root.add(model('Start', res + 'start.glb'))
    # прожекторы стартовой арки: светят на стартовую решётку (ночью — видимые конусы в дымке)
    c0 = R['C3'][0]; r0 = R['R3'][0]; t0 = line.t2[0]
    for k, sd in enumerate((-0.3, 0.3)):
        p = c0 + r0 * sd * T['width']
        ang = math.atan2(t0[0], t0[1])   # конус наклонён назад, на машины на старте
        root('StartSpot%d' % k, 'SpotLight3D', position=(float(p[0]), float(p[1]) + 7.6, float(p[2])), rotation=(-1.2, float(ang), 0.0),
             light_energy=40.0, light_color=C(1.0, 0.93, 0.82), spot_range=45.0, spot_angle=38.0, spot_angle_attenuation=0.8, light_size=0.2, shadow_enabled=True)
    # растительность
    tr = T.get('trees')
    if tr:
        far = R['dist']; n = h.shape[0]; cell = size / (n - 1)
        for k in range(tr['forests']):
            i = int(rng.integers(line.n)); side = rng.choice([-1, 1]); rad = float(rng.uniform(*tr['rad']))
            p = line.xz[i] + line.r2[i] * side * (rad * 0.75 + 30)
            if abs(p[0]) > size / 2 - rad or abs(p[1]) > size / 2 - rad: continue
            root('Forest%d' % k, 'Tree3D', tree_type=tr['type'], season=tr.get('season', 0), count=int(tr['count'] * rng.uniform(.7, 1.1)), area_radius=rad,
                 height=float(tr['height']), size_random=0.35, seed=int(rng.integers(1, 9999)), position=(float(p[0]), 0.0, float(p[1])),
                 leaf_tint=C(*tr.get('tint', (1, 1, 1))), crown_size=tr.get('crown', 1.0))
        # отдельные деревья у дороги
        for k in range(int(tr.get('roadside', 14) * 2.5)):
            i = int(rng.integers(line.n)); side = rng.choice([-1, 1])
            p = line.xz[i] + line.r2[i] * side * (T['width'] / 2 + rng.uniform(16, 40))
            root('RT%d' % k, 'Tree3D', tree_type=tr['type'], season=tr.get('season', 0), count=int(rng.integers(20, 60)), area_radius=float(rng.uniform(20, 45)),
                 height=float(tr['height']) * 0.9, size_random=0.35, seed=int(rng.integers(1, 9999)), position=(float(p[0]), 0.0, float(p[1])),
                 leaf_tint=C(*tr.get('tint', (1, 1, 1))))
        # кусты вдоль обочин — заполняют пустоту между дорогой и лесом
        if tr.get('bushes', 1):
            for k in range(int(tr.get('bush_n', 40))):
                i = int(rng.integers(line.n)); side = rng.choice([-1, 1])
                p = line.xz[i] + line.r2[i] * side * (T['width'] / 2 + T.get('runoff', 6) + rng.uniform(7, 26))
                root('Bush%d' % k, 'Tree3D', tree_type=0, season=tr.get('season', 0), count=int(rng.integers(6, 18)), area_radius=float(rng.uniform(5, 12)),
                     height=float(rng.uniform(1.6, 3.2)), trunk_radius=0.05, crown_size=2.2, leaf_density=1.6, leaf_size=0.8, size_random=0.5,
                     seed=int(rng.integers(1, 9999)), position=(float(p[0]), 0.0, float(p[1])), leaf_tint=C(*tr.get('bush_tint', tr.get('tint', (0.95, 1.0, 0.95)))))
    gr = T.get('grass')
    if gr:
        step = int(110 / line.ds)
        for k, i in enumerate(range(0, line.n, step)):
            for side in (-1, 1):
                p = line.xz[i] + line.r2[i] * side * (T['width'] / 2 + 40)
                root('G%d_%d' % (k, side > 0), 'Grass3D', size=(110.0, 110.0), density=float(gr.get('density', 60)), lod_distance=float(gr.get('lod', 110)),
                     blade_height=float(gr.get('h', .45)), color_base=C(*gr['col'][0]), color_tip=C(*gr['col'][1]), dry_amount=float(gr.get('dry', .15)),
                     flowers=float(gr.get('flowers', 0.02)), seed=k * 2 + (side > 0), position=(float(p[0]), 0.0, float(p[1])))
    # камни вдоль трассы
    for k in range(T.get('rocks', 0)):
        i = int(rng.integers(line.n)); side = rng.choice([-1, 1])
        d = T['width'] / 2 + T.get('runoff', 6) + rng.uniform(4, 60)
        p = line.xz[i] + line.r2[i] * side * d
        y = float(sample_h(h, size, p[0], p[1]))
        s = rng.uniform(2, 9) * np.array([1, rng.uniform(.5, .9), rng.uniform(.8, 1.3)])
        rk = root('Rock%d' % k, 'StaticBody3D', position=(float(p[0]), y - s[1] * 0.2, float(p[1])), rotation=(0.0, float(rng.uniform(0, 6.28)), 0.0))
        rk('M', 'MeshInstance3D', mesh=10, size=tuple(float(x) for x in s), rock_detail=6, rock_seed=int(rng.integers(1, 9999)), albedo_color=C(*T.get('rock_col', (0.5, 0.48, 0.45))), roughness=0.9)
        rk('S', 'CollisionShape3D', shape=1, radius=float(s.min() * 0.45))
    for fn in T.get('extra', []): fn(T, R, root, rng, outdir, res)
    dress.dress(T, R, root, rng, GAME)   # сканированные модели Poly Haven (ЛОКАЦИИ.md)
    save(root, os.path.join(outdir, 'track.tscn'))
    return root

def build_one(tid, test_car=None):
    T = THEMES[tid]; outdir = os.path.join(GAME, 'tracks', tid); res = 'res://tracks/%s/' % tid
    cwd = os.getcwd(); os.chdir(os.path.dirname(os.path.abspath(__file__)))
    try:
        R = track.build(T, outdir, res)
        road_edge.run(outdir)    # пандус от обочины в рельефе, road_col.glb
        ground_col.build(outdir)
        scene(T, R, outdir, res)
    finally: os.chdir(cwd)
    info = dict(id=tid, name=T['name'], length=round(R['line'].L), grid=R['grid'])
    json.dump(info, open(os.path.join(outdir, 'info.json'), 'w'), ensure_ascii=False)
    return R

if __name__ == '__main__':
    tex_setup()
    for tid in (sys.argv[1:] or THEMES.keys()): build_one(tid)
