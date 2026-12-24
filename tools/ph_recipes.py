"""Что из фотосканов куда ставить. Оружие: точка хвата в нуле, рукоять по +Y, лезвие к +Z."""
import numpy as np
from ph_props import R, I
from geo import Geo
import props as PR
ALL = {}
def rec(f): ALL[f.__name__.rstrip('_')] = f; return f
def sub(fn, keep=None, **k): g = Geo(); fn(g, **k); return g, keep
RUST = (.20, .10, .055, .75); DIRTY = (.42, .39, .32, .7)

# ---- оружие ----
@rec
def w_axe(o): o.add('wooden_axe_02', off=(0, .12, 0), scale=1.02)
@rec
def w_cleaver(o): o.add('machete', off=(0, .125, 0), scale=.88)
@rec
def w_knife(o): o.add('fish_knife', off=(0, .085, 0), scale=1.45)
@rec
def w_pipe(o): o.add('crowbar_01', off=(0, .24, -.02), scale=1.32)
@rec
def w_club(o): o.add('baseball_bat', off=(0, .13, 0), scale=.98)
@rec
def w_pistol(o): o.add('service_pistol', R('y', -90), only=('_pistol_a', 'slide_a', 'hammer_a', 'trigger_a'), off=(0, .005, .022), scale=1.02)
@rec
def w_bottle(o): o.add('wine_bottles_01', only=('bordeaux',), center='xz', off=(0, -.12, 0), skipmat=(2,), over={0: dict(color=(.035, .085, .040, 1), rough=.06, metal=0.)})

# ---- мебель ----
@rec
def bed(o):
    o.add('old_bed_frame', R('y', 180), scale=(1.02, .92, 1.02)); g = Geo(); PR.cushion(g, 'fabric', np.array([0, .46, 0]), (.84, .13, 1.88), .035, 4); PR.cushion(g, 'fabric', np.array([.02, .58, -.74]), (.60, .11, .34), .04, 9); o.geo(g)
@rec
def wheelchair(o): o.add('wheelchair_01', scale=.92, tint=(.17, .20, .20, .35))
@rec
def chair(o): o.add('painted_wooden_chair_01', R('y', 0), tint=(.30, .26, .19, .85), scale=.98)
@rec
def table(o): o.add('wooden_table_02', fit=(1.4, .762, .70), center='xz', tint=(.26, .20, .14, .55))
@rec
def desk(o): o.add('metal_office_desk', center='xz', scale=(1.0, .96, .92)); o.add('vintage_radio_transceiver', skip=('cables', 'antenna', '_cable'), scale=1.35, off=(-.35, .762, -.05)); o.add('television_02', scale=.8, off=(.50, .762, -.05)); o.add('clipboard', R('y', 20), scale=.9, off=(.02, .765, .18))
@rec
def cabinet(o): o.add('painted_wooden_cabinet_02', fit=(.90, 1.86, .42), center='xz', tint=(.50, .52, .48, .6))
@rec
def rack(o):
    o.add('industrial_storage_cart', fit=(.86, .90, .52), center='xz'); o.add('rusted_hacksaw', R('y', 15) @ R('x', 90), scale=.9, off=(-.05, .868, .10)); o.add('fish_knife', R('y', 60) @ R('x', 90), scale=1.2, off=(.24, .868, -.08)); o.add('pipe_wrench', R('y', -70) @ R('x', 90), scale=.8, off=(-.16, .872, -.10))
@rec
def barrel(o): o.add('barrel_03', scale=(.92, .97, .92), tint=RUST)
@rec
def barrel2(o): o.add('Barrel_01', tint=(.26, .22, .12, .6))
@rec
def carton(o): o.add('cardboard_box_01', fit=(.50, .40, .42), center='xz', off=(0, .005, 0))
@rec
def tv(o): o.add('Television_01', scale=.93)
@rec
def spot(o):
    o.add('flood_lights', only=('standing_double_c',), off=(0, 0, 0), scale=1.28); g = Geo()
    for x in (-.24, .245): g.at((x, 1.875, .115), R('x', 0)); g.box('lamp', (0, 0, 0), (.22, .13, .004), 0); g.st.pop()
    o.geo(g)
@rec
def camera(o):
    g = Geo()
    for i in range(3): a = i * 2 * np.pi / 3; g.cyl('black', (0, 1.22, 0), (np.sin(a) * .22, .60, np.cos(a) * .22), .020, 12); g.cyl('steel', (np.sin(a) * .20, .66, np.cos(a) * .20), (np.sin(a) * .46, .02, np.cos(a) * .46), .012, 10); g.cyl('steel', (0, .72, 0), (np.sin(a) * .20, .62, np.cos(a) * .20), .007, 8); g.cyl('rubber', (np.sin(a) * .46, 0, np.cos(a) * .46), (np.sin(a) * .455, .035, np.cos(a) * .455), .022, 12)
    g.cyl('black', (0, .68, 0), (0, 1.27, 0), .022, 14); g.box('steel', (0, 1.28, 0), (.16, .03, .18), .006); g.box('lampred', (.09, 1.66, .13), (.025, .025, .015), .004); o.geo(g); o.add('vintage_video_camera', scale=3.1, off=(.02, 1.29, 0))
@rec
def lamp(o): o.add('mounted_fluorescent_lights', R('y', 90), only=('lights_a', 'lights_a'), scale=1.35, center='xz'); o.glow(1, (1., .97, .88))
@rec
def lamp_off(o): o.add('mounted_fluorescent_lights', R('y', 90), only=('lights_a',), scale=1.35, center='xz')
@rec
def bulb(o):
    o.add('caged_hanging_light', scale=(.86, .94, .9)); g = Geo(); [g.cyl('lamp', (-.40, -.665, s * .045), (.40, -.665, s * .045), .013, 10) for s in (-1, 1)]; o.geo(g)
@rec
def screen(o): g = Geo(); PR.screen(g); o.geo(g)

# ---- предметы ----
@rec
def i_ammo(o): o.add('ammo_box', scale=.72, center='xz')
@rec
def i_pills(o): o.add('medical_box', scale=.42, center='xz')
@rec
def i_note(o): o.add('clipboard', scale=.9); g = Geo(); g.box('paperw', (0, .012, .02), (.165, .002, .24), 0); o.geo(g)
@rec
def i_radio(o): o.add('vintage_radio_transceiver', only=('transceiver', 'dial', 'speaker'), skip=('antenna', 'cable', 'microphone', 'morse', 'plug'), scale=.80, center='xz', off=(0, 0, 0))

# ---- новое оформление ----
@rec
def trashbag(o): o.add('trashbag', scale=1.05)
@rec
def trashcan(o): o.add('metal_trash_can', only=('_rust',), center='xz', scale=.92)
@rec
def exting(o): o.add('korean_fire_extinguisher_01', R('y', 150), scale=.95, cut=lambda p: p[:, 1] > .155, off=(0, -.155, 0))
@rec
def seccam(o): o.add('security_camera_01', scale=.95)
@rec
def pipe_v(o): o.add('modular_industrial_pipes_01', only=('pipe02',), center='x', scale=(.85, 1.56, .85), off=(0, 1.56, .11), tint=(.20, .19, .15, .4))
@rec
def pipe_s(o): o.add('modular_industrial_pipes_01', only=('pipe03',), center='x', scale=(.85, 1., .85), off=(0, 1.02, .11), tint=(.20, .19, .15, .4))
@rec
def pipe_h(o):   # труба под потолком вдоль Z, 3 м
    o.add('modular_industrial_pipes_01', R('x', 90), only=('pipe02',), center='x', scale=(.75, .75, 1.54), off=(0, 0, 0), tint=(.22, .19, .14, .45))
@rec
def duct(o): o.add('modular_airduct_rectangular_01', only=('double_01',), center='xyz', scale=1.)
@rec
def ubox(o): o.add('utility_box_01', fit=(.52, 1.12, .40), center='xz')
@rec
def pbox(o): o.add('power_box_01', center='x')
@rec
def gasmask(o): o.add('old_gas_mask')
@rec
def sledge(o): o.add('sledgehammer_01', R('z', 80), off=(0, .05, 0))
@rec
def rat(o): o.add('street_rat', scale=1.9, size=1024)
