#!/usr/bin/env python3
"""python3 tools/maps/build.py <папка игры> <кэш fetch_assets> [карты…] — пять локаций: рельеф, леса, скалы, вода, свет, данные для игры."""
import re, math
import multiprocessing as mp
import os
import sys
import time

import numpy as np
from PIL import Image, ImageFilter
from scipy.ndimage import gaussian_filter, map_coordinates

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import field  # noqa: E402
from field import CELL, N, SIZE, erode, fbm, grid, noise, normal_y, ridged, st, write_terrain  # noqa: E402
from shells import prune  # noqa: E402

X, Z = grid()
A = np.array
# Рельеф описан в «чертёжных» метрах (поле 1280 м), а мир строится крупнее: вширь в K раз, горы выше в KH, вода глубже в KD — чтобы нырять.
K, KH, KD = 1.4, 1.2, 1.9
BASE_Z = 225.0
# три пути от гнезда «Рассвета» (+Z) к гнезду «Заката» (−Z)
LANES = [
    A([(0, 225), (-62, 214), (-118, 176), (-142, 110), (-150, 40), (-150, -40), (-142, -110), (-118, -176), (-62, -214), (0, -225)], float),
    A([(0, 225), (6, 170), (-10, 110), (-14, 50), (0, 0), (14, -50), (10, -110), (-6, -170), (0, -225)], float),
    A([(0, 225), (62, 214), (118, 176), (142, 110), (150, 40), (150, -40), (142, -110), (118, -176), (62, -214), (0, -225)], float),
]


def resample(p, step):
    s = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(p, axis=0), axis=1))])
    q = np.linspace(0, s[-1], max(2, int(s[-1] / step) + 1))
    # сглаживание Катмулла — Рома через плотную выборку и размытие
    d = np.stack([np.interp(np.linspace(0, s[-1], 800), s, p[:, i]) for i in range(2)], 1)
    e = np.stack([gaussian_filter(d[:, i], 14, mode="nearest") for i in range(2)], 1); e[0], e[-1] = p[0], p[-1]
    s2 = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(e, axis=0), axis=1))]); q = np.linspace(0, s2[-1], len(q))
    return np.stack([np.interp(q, s2, e[:, i]) for i in range(2)], 1)


PATHS = [resample(l, 9) for l in LANES]


def dist_path(x, z, P):
    d = np.full(np.shape(x), 1e9)
    for a, b in zip(P[:-1], P[1:]):
        v = b - a; L = v @ v
        t = np.clip(((x - a[0]) * v[0] + (z - a[1]) * v[1]) / L, 0, 1)
        d = np.minimum(d, np.hypot(x - a[0] - t * v[0], z - a[1] - t * v[1]))
    return d


DL = [dist_path(X, Z, P[::2]) for P in PATHS]
DLANE = np.minimum(np.minimum(*DL[:2]), DL[2])
# вышки: доля пути от своей базы
TOW = [(team, lane, tier, f) for lane in range(3) for team in (1, 2) for tier, f in ((1, .385 if lane != 1 else .36), (2, .19 if lane != 1 else .175))]


def on_path(P, f):
    return P[int(round(f * (len(P) - 1)))]


TOWERS = [(t, l + 1, k, *on_path(PATHS[l], f if t == 1 else 1 - f)) for t, l, k, f in TOW]
BOSS = (-76.0, 8.0)
RUNES = [(-74.0, -66.0), (76.0, 60.0)]
CAMPS = [(-72, 122), (72, 128), (-76, -128), (78, -118), (-196, 60), (196, -60)]
HOMES = [(140 * math.sin(math.radians(18 + 36 * i)), 140 * math.cos(math.radians(18 + 36 * i))) for i in range(10)]      # гнёзда по кругу: режимы «Пары» и «Каждый сам за себя»
THERMALS = [(-80, 176), (80, -176), (-74, 66), (74, -58), (205, 40), (-205, -40), (76, 0)]
OUT = np.maximum(np.maximum(np.abs(X) - 215, (np.abs(Z) - 285) * .9), 0)      # насколько точка вне поля боя
PLAN = {k: globals()[k] for k in ("X", "Z", "CELL", "SIZE", "BASE_Z", "PATHS", "DL", "DLANE", "OUT", "TOWERS", "BOSS", "RUNES", "CAMPS", "HOMES", "THERMALS")}


def space(k):
    """Перейти в метры чертежа (k = 1) или мира (k = K): всё, что измеряется в метрах, умножается."""
    g = globals()
    for n, v in PLAN.items():
        g[n] = [q * k for q in v] if n in ("PATHS", "DL") else [(*q[:3], q[3] * k, q[4] * k) for q in v] if n == "TOWERS" else [(a * k, b * k) for a, b in v] if isinstance(v, list) else tuple(q * k for q in v) if isinstance(v, tuple) else v * k
    field.CELL, field.SIZE = g["CELL"], g["SIZE"]


def pad(h, x, z, r, y=None, soft=1.8):
    d = np.hypot(X - x, Z - z)
    y = float(np.mean(h[d < r])) if y is None else y
    k = 1 - st(r, r * soft, d)
    return h * (1 - k) + y * k


def wander(x, amp, f, s):
    return amp * noise(x * f, x * 0 + s * 3.7, s)


def crag(h, amp, f, s=0, ledge=0., rough=0.):
    """Изломы скал: сдвиг рельефа шумом (выступы и ниши) и полки по высоте; на ровном почти не заметно."""
    ox = amp * fbm(X, Z, f, 5, 300 + s) + ledge * noise(h * .21 + X * .013, Z * .02, 310 + s)
    oz = amp * fbm(X, Z, f, 5, 340 + s) + ledge * noise(h * .21 + Z * .013, X * .02, 350 + s)
    c = (N - 1) / 2
    r = map_coordinates(h, [(Z + oz) / CELL + c, (X + ox) / CELL + c], order=1, mode="nearest")
    steep = st(.86, .62, normal_y(gaussian_filter(r, 1.2)))
    return r + steep * rough * (1.4 * fbm(X, Z, .07, 5, 370 + s) + ridged(X, Z, .035, 5, 380 + s) - .4)


# ================================================================ пять локаций
def alps():
    wx, wz = X + 40 * fbm(X, Z, .006, 3, 5), Z + 40 * fbm(X, Z, .006, 3, 9)
    mount = ridged(wx, wz, .0032, 8, 3) ** 1.08 * 290 * st(-10, 330, OUT) + OUT * .22
    hills = 9 + 7 * fbm(X, Z, .011, 5, 21) + 26 * st(.1, .75, fbm(X, Z, .014, 4, 40)) * st(24, 46, DLANE)
    h = hills + mount
    side = 72 * np.tanh(Z / 60) * st(95, 185, np.abs(Z))
    rc = np.abs(X - side - 20 * np.sin(Z / 46) - 8 * np.sin(Z / 19)) - 9 - 4 * noise(Z / 40, X * 0, 3)
    river = st(28, -3, rc + 4 * fbm(X, Z, .03, 3, 6))
    h = h * (1 - river) + (-3.6) * river
    lake = st(74, 38, np.hypot(X * .95, Z * 1.05) + 14 * fbm(X, Z, .02, 4, 8))
    h = h * (1 - lake) + (-7.5) * lake
    h = erode(h, 420000, 56, 1, mask=.25 + .75 * st(0, 90, OUT))
    return crag(h, 7, .03, 1, 1.5, 15)


def amazon():
    h = 7.5 + 4.5 * fbm(X, Z, .013, 6, 2)
    wx, wz = X + 34 * fbm(X, Z, .009, 4, 5), Z + 34 * fbm(X, Z, .009, 4, 9)
    m = fbm(wx, wz, .0052, 3, 77) + .55 * st(60, 300, OUT) - .16
    tepui = st(.10, .155, m) * .62 + st(.17, .215, m) * .38
    h = h + tepui * (72 + 60 * st(60, 280, OUT) + 14 * fbm(X, Z, .02, 5, 12)) * st(0, 50, OUT)
    for x, z, r, H in ((-78, 78, 17, 46), (80, -74, 18, 52), (-84, -92, 13, 34), (88, 98, 14, 38)):      # одинокие останцы внутри джунглей
        d = np.hypot(X - x, Z - z) + 7 * fbm(X, Z, .045, 4, 31)
        h = h + st(r + 5, r - 2, d) * (H + 5 * fbm(X, Z, .06, 4, 3))
    r1 = np.abs(X * .93 + Z * .0 - 70 * np.sin(Z / 74 + .4) - 16 * np.sin(Z / 27)) - 17
    r2 = np.abs(Z - 44 * np.sin(X / 58) - 10 * np.sin(X / 21) - 6) - 9
    r = np.minimum(r1, r2) + 5 * fbm(X, Z, .035, 3, 6)
    k = st(17, -4, r) * (1 - st(40, 120, OUT) * tepui)
    h = h * (1 - k) + (-4.2) * k
    lag = st(1.0, .0, (np.hypot(X - 10, Z + 4) - 30) / 12); h = h * (1 - lag) - 5 * lag
    h = erode(h, 260000, 44, 2, mask=.2 + .8 * st(.02, .5, tepui) * st(0, 30, OUT))
    return crag(h, 6, .05, 2, 2.2, 7)


def coast():
    n1 = fbm(X, Z, .021, 5, 4); n2 = fbm(X, Z, .055, 4, 14)
    sea = -13 + 4 * fbm(X, Z, .012, 4, 1)

    def isle(x, z, r, H, edge=9, warp=.32, sx=1., sz=1.):
        d = np.hypot((X - x) / sx, (Z - z) / sz) + r * warp * n1 * 1.6 + 5 * n2
        top = H + 5 * fbm(X, Z, .024, 4, int(abs(x) + r)) + 2.0 * (r - d) / max(r, 1)
        return np.where(d < r + 40, st(r + edge, r - edge * .45, d) * (top + 13) + 15 * st(r + 30, r, d) ** 1.5 * .55, 0)
    H = np.zeros_like(X)
    isl = [(0, 228, 64, 25), (0, -228, 64, 25)]
    for t, l, k, x, z in TOWERS:
        isl.append((x, z, 25 if k == 1 else 28, 19 + 5 * ((l + k) % 3)))
    isl += [(x, z, 20, 17 + 4 * (i % 3)) for i, (x, z) in enumerate(HOMES)]
    isl += [(-76, 8, 27, 30), (76, 0, 22, 24), (-72, 122, 21, 21), (72, 128, 21, 24), (-76, -128, 20, 26), (78, -118, 23, 20), (-196, 60, 22, 27), (196, -60, 22, 25), (0, 6, 15, 15), (-35, 60, 8, 28), (38, -62, 9, 31), (30, 78, 7, 20), (-40, -88, 8, 24)]
    rng = np.random.default_rng(11)
    for _ in range(46):
        a = rng.uniform(0, 2 * math.pi); d = rng.uniform(290, 600)
        x, z = math.cos(a) * d, math.sin(a) * d * 1.05
        if x < 250:
            isl.append((x, z, rng.uniform(9, 40), rng.uniform(22, 64)))
    for i in isl:
        H = np.maximum(H, isle(*i, edge=5 if i[2] < 12 else 8))
    main = st(255, 300, X + 46 * fbm(X, Z, .009, 5, 50)) * (62 + 34 * fbm(X, Z, .008, 5, 51) + 40 * st(330, 620, X))          # берег материка на востоке
    H = np.maximum(H, main + 13 * (main > .5))
    h = sea + H
    h = h + st(.5, 6, H) * st(26, 8, H) * 2.2 * fbm(X, Z, .11, 4, 60)
    h = erode(h, 160000, 34, 3, mask=.55 * st(2, 14, h))
    return crag(h, 7, .06, 3, 2.6, 5)


def terrace(h, s, sharp=.62, phase=0.):
    q = h / s + phase; f = np.floor(q); r = q - f
    return (f + st(sharp, 1, r) * .86 + r * .14 - phase) * s


def canyon():
    wx, wz = X + 38 * fbm(X, Z, .008, 4, 5), Z + 38 * fbm(X, Z, .008, 4, 9)
    n = fbm(wx, wz, .0085, 5, 23)
    free = st(20, 52, DLANE + 16 * fbm(X, Z, .025, 3, 8))
    for x, z, r in [(0, BASE_Z, 66), (0, -BASE_Z, 66), (*BOSS, 40), (0, 0, 46)] + [(*c, 24) for c in CAMPS] + [(*c, 18) for c in RUNES]:
        free = np.minimum(free, st(r, r + 26, np.hypot(X - x, Z - z)))
    m = st(-.18, .42, n + .5 * st(20, 240, OUT)) * free
    big = m * (64 + 78 * st(10, 300, OUT)) + 5 + 3 * fbm(X, Z, .02, 5, 33)
    big = big + 4.5 * fbm(X, Z, .045, 4, 70) * m
    h = terrace(big, 13.5, .55, .17 * noise(X * .004, Z * .004, 3))
    for x, z, r, H in ((-44, 66, 7, 48), (46, -58, 8, 56), (-40, -36, 5, 38), (44, 30, 6, 42), (-104, 0, 7, 50), (110, -8, 8, 46), (30, 128, 6, 36), (-34, -132, 6, 40)):   # каменные столбы
        d = np.hypot(X - x, Z - z) + 3.5 * fbm(X, Z, .08, 4, 31)
        h = np.maximum(h, 5 + terrace(st(r + 6, r - 2, d) * H, 9, .5))
    wash = st(16, -2, np.abs(X - 15 * np.sin(Z / 33) - 64 * np.tanh(Z / 70) * st(80, 170, np.abs(Z))) - 6 + 5 * fbm(X, Z, .04, 3, 6))
    h = h - wash * np.clip(h - 1.2, 0, 4.5)
    pool = st(40, 20, np.hypot(X, Z) + 10 * fbm(X, Z, .03, 4, 8)); h = h * (1 - pool) - 3.2 * pool
    h = erode(h, 240000, 30, 4, mask=.12 + .4 * m)
    return crag(h, 6, .055, 4, 1.6, 4)


def taiga():
    h = 7.5 + 15 * fbm(X, Z, .0062, 6, 4) + 3.2 * fbm(X, Z, .03, 4, 14)
    h = h + 95 * st(0, 380, OUT) * (.45 + .75 * st(-.4, .5, fbm(X, Z, .0048, 4, 44))) + 10 * ridged(X, Z, .01, 5, 7) * st(10, 120, OUT)
    for x, z, r in ((0, 0, 50), (-96, 60, 26), (100, -52, 28), (70, 96, 20), (-66, -104, 20), (190, 130, 34), (-196, -130, 36)):
        k = st(r * 1.45, r * .55, np.hypot(X - x, (Z - z) * 1.15) + r * .55 * fbm(X, Z, .024, 4, 8)); h = h * (1 - k) - (4 + r * .07) * k
    s = np.abs(Z - .55 * X - 26 * np.sin(X / 43)) - 4 + 3 * fbm(X, Z, .05, 3, 3)
    k = st(12, -2, s) * (1 - st(30, 160, OUT)); h = h * (1 - k) - 2.2 * k
    h = erode(h, 200000, 40, 5, mask=.5)
    return crag(h, 4, .05, 5, .8, 4)


T = "res://assets/ground/"
MAPS = {
    "alps": dict(
        fn=alps, name="Альпийская долина", water=dict(c=(.05, .19, .22), a=.86, r=.03, n=.45), snow=(74, 112), shore=(2.8, .7), grass_ny=.74,
        layers=[("aerial_grass_rock", 14, (.74, .98, .62)), ("rock_face_03", 17, (.80, .86, .95)), ("sandy_gravel_02", 7, (.80, .84, .86)), ("snow_02", 6, (1, 1, 1))],
        env=dict(turbidity=1.0, clouds_enabled=True, clouds_coverage=.40, fog_enabled=True, fog_light_color=(.46, .60, .88), fog_density=.00016, fog_sun_scatter=.2, volumetric_fog_enabled=True, volumetric_fog_density=.0006, volumetric_fog_length=220,
                 tonemap_exposure=.90, adjustment_saturation=1.14, wind_strength=1.1), sun=((-29, 54), (1., .84, .62), 5.4),
        grass=dict(density=46, blade_height=.42, color_base=(.17, .30, .09), color_tip=(.50, .68, .24), flowers=.03, flower_color=(.95, .92, .55), dry_amount=.08),
        groves=[dict(type=1, h=(11, 17), n=.017, tint=(.95, 1.02, .95), w=1.), dict(type=1, h=(7, 11), n=.022, tint=(1.1, 1.12, .9), w=.5), dict(type=0, h=(8, 11), n=.012, tint=(1.1, 1.08, .8), w=.25)],
        big=[("rock_face_01", 10, (1.8, 4.)), ("rock_face_02", 12, (2., 4.5)), ("mountainside", 8, (1.6, 3.)), ("boulder_01", 26, (1.4, 5.)), ("rock_moss_set_01", 22, (1.2, 2.6)), ("rock_moss_set_02", 24, (1.2, 2.8)), ("dead_tree_trunk_02", 12, (1., 2.)), ("tree_stump_01", 9, (1., 1.6)), ("root_cluster_01", 5, (1.2, 2.))],
        small=[("fern_02", 130, (1., 1.9)), ("shrub_02", 70, (.8, 1.4)), ("dandelion_01", 60, (1.6, 2.4)), ("weed_plant_02", 60, (1.6, 2.6)), ("grass_medium_01", 120, (1.6, 2.4)), ("periwinkle_plant", 60, (1.4, 2.))]),
    "amazon": dict(
        fn=amazon, name="Амазония", water=dict(c=(.10, .13, .06), a=.93, r=.05, n=.35), snow=None, shore=(2.2, .6), grass_ny=.72,
        layers=[("leafy_grass", 7, (.60, .72, .46)), ("rock_pitted_mossy", 14, (.42, .54, .36)), ("brown_mud_leaves_01", 7, (.80, .76, .68)), ("forrest_ground_01", 9, (.78, .92, .66))],
        env=dict(turbidity=1.3, clouds_enabled=True, clouds_coverage=.42, fog_enabled=True, fog_light_color=(.52, .68, .72), fog_density=.0002, fog_sun_scatter=.25, fog_height=4., fog_height_density=.02, volumetric_fog_enabled=True, volumetric_fog_density=.0012, volumetric_fog_length=180,
                 tonemap_exposure=.82, adjustment_saturation=1.14, wind_strength=.7), sun=((-33, 50), (1., .86, .62), 5.4),
        grass=dict(density=40, blade_height=.6, color_base=(.10, .19, .06), color_tip=(.34, .47, .17), flowers=.012, flower_color=(.95, .45, .6), dry_amount=.03, blade_width=.06),
        groves=[dict(type=0, h=(15, 22), n=.0085, tint=(.80, .86, .62), w=1., crown=1.35), dict(type=0, h=(9, 13), n=.013, tint=(.95, .95, .62), w=.8, crown=1.3)],
        big=[("jacaranda_tree", 34, (.9, 1.35)), ("island_tree_01", 34, (2.4, 4.)), ("island_tree_02", 24, (2.4, 4.)), ("tree_small_02", 40, (2.2, 3.6)), ("root_cluster_01", 16, (1.5, 3.)), ("rock_moss_set_01", 18, (1.5, 3.4)), ("rock_moss_set_02", 18, (1.5, 3.)), ("rock_face_01", 8, (2., 4.)), ("rock_face_02", 8, (2., 4.)), ("tree_stump_01", 8, (1.4, 2.4)), ("dead_tree_trunk_02", 14, (1.4, 2.8))],
        small=[("fern_02", 330, (1.8, 3.8)), ("pachira_aquatica_01", 110, (1.4, 3.)), ("calathea_orbifolia_01", 170, (2., 4.)), ("anthurium_botany_01", 120, (1.6, 3.)), ("shrub_03", 60, (3., 6.)), ("nettle_plant", 50, (3., 5.))]),
    "coast": dict(
        fn=coast, name="Скалы Атлантики", water=dict(c=(.02, .15, .20), a=.90, r=.045, n=1.0), snow=None, shore=(3.4, 1.2), grass_ny=.78,
        layers=[("aerial_grass_rock", 13, (.74, .97, .58)), ("aerial_rocks_02", 19, (.80, .82, .84)), ("coast_sand_rocks_02", 8, (.9, .9, .9)), ("aerial_beach_01", 9, (1, 1, 1))],
        env=dict(turbidity=1.4, clouds_enabled=True, clouds_coverage=.46, fog_enabled=True, fog_light_color=(.54, .66, .84), fog_density=.0002, fog_sun_scatter=.2, volumetric_fog_enabled=True, volumetric_fog_density=.0006, volumetric_fog_length=200,
                 tonemap_exposure=.86, adjustment_saturation=1.14, wind_strength=1.8, wind_speed=1.6), sun=((-25, 50), (1., .80, .55), 5.6),
        grass=dict(density=52, blade_height=.34, color_base=(.16, .27, .10), color_tip=(.55, .66, .30), flowers=.05, flower_color=(.95, .62, .86), dry_amount=.2),
        groves=[dict(type=0, h=(4, 6), n=.012, tint=(.95, 1., .8), w=.25)],
        big=[("coastal_cliff_01", 5, (.45, .7)), ("coastal_cliff_02", 9, (.6, 1.0)), ("coastal_cliff_04", 4, (.45, .7)), ("coast_rocks_01", 9, (.45, .8)), ("coast_rocks_02", 9, (.45, .8)), ("coast_rocks_03", 14, (.6, 1.1)), ("coast_rocks_05", 26, (1.2, 2.8)), ("coast_land_rocks_02", 12, (.8, 1.5)), ("coast_land_rocks_03", 12, (.8, 1.5)), ("coast_land_rocks_04", 12, (.8, 1.4)), ("boulder_01", 18, (1.5, 4.))],
        small=[("crystalline_iceplant", 90, (3., 6.)), ("flower_ursinia", 60, (1.6, 2.6)), ("grass_medium_01", 130, (1.6, 2.6)), ("dandelion_01", 50, (1.6, 2.4)), ("weed_plant_02", 50, (1.6, 2.6))]),
    "canyon": dict(
        fn=canyon, name="Каньон Намакваленд", water=dict(c=(.10, .20, .17), a=.88, r=.03, n=.3), snow=None, shore=(2.0, .6), grass_ny=.80,
        layers=[("withered_grass", 9, (1., .84, .62)), ("cliff_side", 19, (1., .86, .78)), ("red_sand", 9, (1., .86, .74)), ("red_laterite_soil_stones", 9, (1., .88, .78))],
        env=dict(turbidity=2.4, clouds_enabled=True, clouds_coverage=.40, fog_enabled=True, fog_light_color=(.80, .62, .60), fog_density=.00025, fog_sun_scatter=.35, volumetric_fog_enabled=True, volumetric_fog_density=.0008, volumetric_fog_length=200,
                 tonemap_exposure=.82, adjustment_saturation=1.12, wind_strength=.8), sun=((-15, 52), (1., .66, .38), 6.2),
        grass=dict(density=16, blade_height=.38, color_base=(.42, .33, .16), color_tip=(.82, .68, .36), flowers=.05, flower_color=(1., .55, .12), dry_amount=.55),
        groves=[],
        big=[("quiver_tree_01", 110, (2.3, 3.8)), ("quiver_tree_02", 80, (2.4, 4.4)), ("dead_quiver_trunk", 14, (1.5, 2.6)), ("namaqualand_cliff_01", 16, (1.2, 2.6)), ("namaqualand_cliff_02", 12, (.8, 1.6)), ("namaqualand_boulder_02", 24, (1.6, 3.6)), ("namaqualand_boulder_03", 24, (1.4, 3.6)), ("namaqualand_boulder_05", 26, (1.6, 4.)), ("namaqualand_boulder_06", 22, (1.6, 4.)), ("searsia_lucida", 24, (1.4, 2.4))],
        small=[("cheiridopsis_succulent", 80, (1.6, 3.)), ("flower_gazania", 130, (1.8, 3.2)), ("flower_ursinia", 130, (1.8, 3.)), ("wild_rooibos_bush", 130, (1.4, 2.8)), ("othonna_cerarioides", 60, (1., 1.6)), ("flower_empodium", 60, (2., 3.))]),
    "taiga": dict(
        fn=taiga, name="Осенняя тайга", water=dict(c=(.05, .10, .11), a=.92, r=.025, n=.25), snow=None, shore=(1.9, .5), grass_ny=.72,
        layers=[("forest_leaves_02", 7, (.58, .68, .42)), ("mossy_rock", 12, (.86, .86, .78)), ("brown_mud_leaves_01", 7, (.72, .72, .58)), ("rocky_trail", 9, (.95, .88, .8))],
        env=dict(turbidity=1.8, clouds_enabled=True, clouds_coverage=.38, fog_enabled=True, fog_light_color=(.66, .68, .76), fog_density=.00022, fog_sun_scatter=.3, fog_height=5., fog_height_density=.03, volumetric_fog_enabled=True, volumetric_fog_density=.0012, volumetric_fog_length=200,
                 tonemap_exposure=.86, adjustment_saturation=1.06, wind_strength=.9), sun=((-19, 50), (1., .80, .56), 5.8),
        grass=dict(density=30, blade_height=.36, color_base=(.20, .24, .09), color_tip=(.58, .55, .25), flowers=.004, flower_color=(.9, .3, .2), dry_amount=.45),
        groves=[dict(type=2, h=(10, 14), n=.020, season=1, tint=(1.05, 1., .9), w=1.), dict(type=1, h=(11, 17), n=.015, tint=(.95, 1., .92), w=.8), dict(type=0, h=(8, 12), n=.013, season=1, tint=(1.1, .95, .8), w=.6)],
        big=[("rock_moss_set_01", 30, (1.4, 3.2)), ("rock_moss_set_02", 30, (1.4, 3.2)), ("boulder_01", 20, (1.4, 4.)), ("dead_tree_trunk_02", 26, (1.2, 2.4)), ("dead_tree_trunk", 16, (1.6, 2.6)), ("tree_stump_01", 16, (1., 1.8)), ("tree_stump_02", 16, (1., 1.8)), ("root_cluster_01", 9, (1.2, 2.2)), ("rock_face_01", 6, (1.6, 3.))],
        small=[("fern_02", 170, (1.4, 2.6)), ("shrub_02", 70, (.8, 1.5)), ("shrub_04", 90, (2., 4.)), ("nettle_plant", 60, (2.4, 4.)), ("grass_medium_02", 130, (1.6, 2.6)), ("weed_plant_02", 50, (1.8, 3.))]),
}
SOLID = {"boulder_01": (.62, .42), "rock_face_01": (1.9, 1.5), "rock_face_02": (1.15, .9), "mountainside": (4.3, 4.6), "rock_moss_set_01": (1.25, .3), "rock_moss_set_02": (1.1, .3), "jacaranda_tree": (.9, 5), "island_tree_01": (.4, 1.6), "island_tree_02": (.4, 1.2), "tree_small_02": (.14, 1.4),
         "quiver_tree_01": (.2, 1.6), "quiver_tree_02": (.2, .8), "namaqualand_cliff_01": (2.6, 1.8), "namaqualand_cliff_02": (4.4, 2.6), "namaqualand_boulder_02": (.8, .3), "namaqualand_boulder_03": (1.1, .6), "namaqualand_boulder_05": (.5, .2), "namaqualand_boulder_06": (.4, .3),
         "coastal_cliff_02": (6, 4.5), "coast_rocks_05": (1.3, .4), "root_cluster_01": (1.2, .5)}      # радиус и высота центра шара-преграды в метрах модели


def sample(F, x, z):
    c = lambda v: (np.atleast_1d(np.asarray(v, float)) + SIZE / 2) / CELL
    return map_coordinates(F, [c(z), c(x)], order=1, mode="nearest")


# ---- расстановка деревьев ровно как в движке (vegetation: forestLayout) — чтобы стволы были преградами
def hash3(a, b, c):
    m = 0xFFFFFFFF
    h = (a * 0x9E3779B1 & m) ^ ((b + 0x7F4A7C15 & m) * 0x85EBCA77 & m) ^ ((c + 0x165667B1 & m) * 0xC2B2AE3D & m)
    h ^= h >> 15; h = h * 0x2C1B3C6D & m; h ^= h >> 12; h = h * 0x297A2D39 & m
    return h ^ (h >> 15)


def forest(cnt, R, seed):
    f = np.float32; seed = (seed * 2654435761 + 99) & 0xFFFFFFFF
    c = float(f(R) * f(math.sqrt(math.pi / cnt)) * f(.97)); g = math.ceil(R / c); pts = []
    for z in range(-g, g + 1):
        for x in range(-g, g + 1):
            h = hash3(x + 50000, z + 50000, seed)
            px, pz = (x + ((h & 1023) / 1023 - .5) * .8) * c, (z + ((h >> 10 & 1023) / 1023 - .5) * .8) * c
            if px * px + pz * pz <= R * R:
                pts.append((hash3(h, 7, seed), px, pz))
    pts.sort()
    return [(p[1], p[2]) for p in pts[:cnt]]


def v3(a):
    return "Vector3(%s)" % ", ".join(f"{float(q):.4g}" if abs(q) < 1 else f"{float(q):.3f}" for q in a)


def color(c, a=1.):
    return "Color(%.3f, %.3f, %.3f, %.3f)" % (*[min(max(q, 0), 1) for q in c], a)


def val(v):
    if isinstance(v, bool):
        return "true" if v else "false"
    if isinstance(v, tuple):
        return color(v)
    return f"{v:.5g}" if isinstance(v, float) else str(v)


ALPH = "".join(chr(c) for c in range(35, 127) if chr(c) not in "\\]")


# ---- свет: окружение и солнце. Солнце сбоку-сзади от игрока: рельеф и птицы освещены, а сторона врага не тонет в дымке
def light(m):
    e = dict(sky_type=1, tonemap_mode=3, local_exposure_highlights=.45, local_exposure_shadows=.22, ssao_enabled=True, ssao_intensity=1.6, ssil_enabled=True, gi_method=1, gi_distance=90., ssr_enabled=True, glow_enabled=True, glow_intensity=.45, contact_shadows=True, vignette=.2,
             adjustment_enabled=True, adjustment_contrast=1.03, ambient_light_energy=1.0, chromatic_aberration=0., motion_blur=.12, wind_direction=35., wind_speed=1.) | m["env"]
    (el, yaw), c, en = m["sun"]
    return '[node name="Окружение" type="WorldEnvironment" parent="."]\n' + "\n".join(f"{k} = {val(v)}" for k, v in e.items()) + "\n", \
        f'[node name="Солнце" type="DirectionalLight3D" parent="."]\nrotation = {v3((math.radians(el), math.radians(yaw), 0))}\nlight_color = {color(c)}\nlight_energy = {en}\ndirectional_shadow_max_distance = 320.0\n'


def relight(game):
    """Только свет: переписать окружение и солнце в готовых картах, остальное не трогать."""
    for mid, m in MAPS.items():
        p = os.path.join(game, "maps", mid + ".tscn"); b = re.split(r"(?=^\[node )", open(p, encoding="utf-8").read(), flags=re.M); env, sun = light(m)
        b = [env + "\n" if 'name="Окружение"' in q[:60] else sun + "\n" if 'name="Солнце"' in q[:60] else q for q in b]; open(p, "w", encoding="utf-8").write("".join(b)); print(mid, "свет обновлён")

def build(a):
    mid, out, cache = a
    t0 = time.time(); space(1); m = MAPS[mid]; rng = np.random.default_rng(sum(map(ord, mid)))
    import hashlib, inspect
    key = hashlib.md5((inspect.getsource(m["fn"]) + inspect.getsource(crag) + inspect.getsource(erode)).encode()).hexdigest()[:10]
    cf = os.path.join(cache, f"height_{mid}_{key}.npy")          # рельеф считается дольше всего — хранится между запусками
    h = np.load(cf) if os.path.exists(cf) else m["fn"]()
    if not os.path.exists(cf):
        np.save(cf, h)
    space(K); h = np.where(h > 0, h * KH, h * KD)
    # площадки: гнёзда, вышки, лагеря
    by = {"alps": 15., "amazon": 13., "coast": 32., "canyon": 11., "taiga": 14.}[mid]
    for sg in (1, -1):
        h = pad(h, 0, sg * BASE_Z, 34, by, 1.6)
    tw = []
    for t, l, k, x, z in TOWERS:
        y = max(float(np.median(h[np.hypot(X - x, Z - z) < 9])), 3.2); y = min(y, 41.)
        h = pad(h, x, z, 6.5, y, 2.3); tw.append((t, l, k, x, z))
    homes = []
    for x, z in HOMES:
        y = min(max(float(np.median(h[np.hypot(X - x, Z - z) < 9])), 3.2), 60.); h = pad(h, x, z, 6.5, y, 2.4); homes.append((x, z))
    camps = []
    for x, z in CAMPS:
        y = max(float(np.median(h[np.hypot(X - x, Z - z) < 8])), 2.6); h = pad(h, x, z, 7, y, 2.); camps.append((x, z))
    x, z = BOSS; h = pad(h, x, z, 17, max(float(np.median(h[np.hypot(X - x, Z - z) < 14])), 4.), 1.7)
    ny = normal_y(gaussian_filter(h, .8)); shore0, shore1 = m["shore"]
    nz = fbm(X, Z, .05, 4, 91); nz2 = fbm(X, Z, .016, 4, 92)
    # веса слоёв
    rock = st(m["grass_ny"] + .06, m["grass_ny"] - .07, ny + .05 * nz)
    sand = st(shore0, shore1, h + 1.1 * nz) * (1 - rock * .85)
    w4 = np.zeros_like(h)
    if m["snow"]:
        w4 = st(m["snow"][0] * KH, m["snow"][1] * KH, h + 20 * nz2 + 10 * nz) * st(.34, .56, ny)
    elif mid == "coast":
        w4 = st(1.6, .4, h + .8 * nz) * .9
    elif mid == "canyon":
        w4 = st(.05, .4, nz2 + .35 * nz) * .95; sand = np.maximum(sand, st(.0, .5, -nz2 + .3 * nz) * .9 * st(8, 3, h + 4 * nz))
    else:
        w4 = st(.18, .5, nz2 + .4 * nz) * .7
    pads = np.zeros_like(h)
    for x, z, r in [(0, BASE_Z, 24), (0, -BASE_Z, 24)] + [(q[3], q[4], 6.5) for q in tw] + [(x, z, 6) for x, z in camps] + [(x, z, 5) for x, z in homes] + [(*BOSS, 14)]:
        pads = np.maximum(pads, st(r * 1.25, r * .7, np.hypot(X - x, Z - z) + 2.5 * nz))
    trail = st(3.4, 1.2, np.minimum(DL[0], np.minimum(DL[1], DL[2])) + 2 * nz) * .75 * (1 - rock)      # тропа под каждым путём
    sand = np.maximum(sand, np.maximum(pads * .92, trail * (h > 1)))
    if m["snow"]:
        rock = rock * (1 - w4 * .75)
    W = np.stack([np.zeros_like(h), rock, sand * (1 - rock * .5), w4 * (1 - sand) * (1 - rock * (0 if m["snow"] else 1))]); s = W[1:].sum(0); W[1:] /= np.maximum(s, 1); W[0] = np.clip(1 - s, 0, 1)
    d = os.path.join(out, "maps"); os.makedirs(d, exist_ok=True)
    write_terrain(os.path.join(d, mid + ".terrain"), h, W)
    H = lambda x, z: float(sample(h, x, z)[0])

    # ---- сцена
    L = ["[quanta_scene format=1]\n", f'[node name="{m["name"]}" type="Node3D"]\n']
    L += light(m)
    s = [f'[node name="Земля" type="Terrain3D" parent="."]\nsize = {SIZE}\nresolution = 3\ndata_file = "res://maps/{mid}.terrain"\ndata_rev = 1\ndata_id = "map_{mid}"\nslope_layer = 2\nslope_angle = {math.acos(m["grass_ny"] - .12):.4f}\nlod_distance = 150.0\nnormal_strength = 1.15']
    for i, (t, tile, tint) in enumerate(m["layers"]):
        k = max(max(tint), 1.)
        s.append(f'layer{i + 1}_texture = "{T}{t}.png"\nlayer{i + 1}_normal = "{T}{t}_n.jpg"\nlayer{i + 1}_tile = {tile}\nlayer{i + 1}_tint = {color([q / k for q in tint])}\nlayer{i + 1}_roughness = {.55 if t.startswith("snow") else .9}')
    L.append("\n".join(s) + "\n")
    w = m["water"]
    L.append(f'[node name="Вода" type="MeshInstance3D" parent="."]\nmesh = 5\nplane_size = Vector2({12000 if mid == "coast" else SIZE:.0f}, {12000 if mid == "coast" else SIZE:.0f})\nalbedo_color = {color(w["c"], w["a"])}\nroughness = {w["r"]}\ntransparency = 2\nwater = true\ncull_mode = 1\nwave_detail = 96\nrefraction = 0.5\nnormal_scale = {w["n"]}\ncast_shadow = false\n')
    g = m["grass"]
    L.append(f'[node name="Трава" type="Grass3D" parent="."]\nsize = Vector2(860, 980)\nlod_distance = 85.0\nseed = 7\n' + "\n".join(f"{k} = {val(v)}" for k, v in g.items()) + "\n")
    # леса
    obs = []; trees = []; ntree = 0
    base_d = np.minimum(np.hypot(X, Z - BASE_Z), np.hypot(X, Z + BASE_Z))
    dens = st(.32, .72, W[0]) * st(m["grass_ny"], m["grass_ny"] + .06, ny) * st(11, 24, DLANE) * st(34, 50, base_d) * (h > 1.5)
    for x, z in camps + homes + [BOSS] + RUNES:
        dens = dens * st(12, 20, np.hypot(X - x, Z - z))
    dens = dens * st(-.35, .1, fbm(X, Z, .012, 3, 55) + (.25 if mid in ("amazon", "taiga") else .05) + .3 * st(0, 60, OUT))
    placed = []
    if m["groves"]:
        wts = A([g["w"] for g in m["groves"]]); wts = wts / wts.sum(); tries = 0
        while len(placed) < (560 if mid == "amazon" else 400 if mid == "taiga" else 260 if mid == "alps" else 56) and tries < 20000:
            tries += 1
            far = rng.random() < .52
            x, z = (rng.uniform(-560 * K, 560 * K), rng.uniform(-560 * K, 560 * K)) if far else (rng.uniform(-235 * K, 235 * K), rng.uniform(-300 * K, 300 * K))
            o = float(sample(OUT, x, z)[0]); R = rng.uniform(9, 17) if o < 12 else rng.uniform(26, 52)
            if float(sample(dens, x, z)[0]) < .35 or any((x - q[0]) ** 2 + (z - q[1]) ** 2 < ((R + q[2]) * .72) ** 2 for q in placed):
                continue
            placed.append((x, z, R)); g = m["groves"][rng.choice(len(wts), p=wts)]
            n = max(3, int(math.pi * R * R * g["n"] * (.62 if o > 60 else 1))); sd = len(placed) + 10; H0 = rng.uniform(*g["h"])
            # стволы — кривизна склона учитывается движком; деревья на тропе и вышках он не видит, поэтому круги держатся в стороне от путей
            L.append(f'[node name="Роща{len(placed)}" type="Tree3D" parent="."]\ntree_type = {g["type"]}\nseason = {g.get("season", 0)}\nseed = {sd}\nheight = {H0:.2f}\ntrunk_radius = {H0 * .021:.3f}\ncrown_size = {g.get("crown", 1.):.2f}\nleaf_tint = {color([q / max(g["tint"] + (1,)) for q in g["tint"]])}\ncount = {n}\narea_radius = {R:.2f}\nsize_random = 0.28\nposition = {v3((x, H(x, z), z))}\n')
            pts = forest(n, float(f"{R:.2f}"), sd); ntree += len(pts)
            for px, pz in pts:
                qx, qz = x + px, z + pz
                if sample(W[0], qx, qz)[0] > .3 and sample(ny, qx, qz)[0] > .62:
                    trees.append((qx, qz))
                if abs(qx) < 260 * K and abs(qz) < 330 * K and sample(W[0], qx, qz)[0] > .3 and sample(ny, qx, qz)[0] > .62:
                    y = H(qx, qz); obs.append((qx, qz, .42 + H0 * .012, y - 1, y + H0 * .72))
    # модели
    nn = 0
    slope = 1 - ny; gz, gx = np.gradient(gaussian_filter(h, 2.5), CELL)

    def put(name, x, y, z, yaw, sc, tilt=(0, 0), shadow=True):
        nonlocal nn
        nn += 1
        L.append(f'[node name="{name}_{nn}" type="MeshInstance3D" parent="Природа"]\nmesh = 9\nmesh_file = "res://assets/nature/{name}.glb"\nposition = {v3((x, y, z))}\nrotation = {v3((tilt[0], yaw, tilt[1]))}\nscale = {v3((sc, sc, sc))}' + ("" if shadow else "\ncast_shadow = false") + "\n")
    L.append('[node name="Природа" type="Node3D" parent="."]\n')
    free = lambda x, z, r: float(sample(DLANE, x, z)[0]) > r and float(sample(base_d, x, z)[0]) > 34 and all(math.hypot(x - q[0], z - q[1]) > 13 for q in camps + homes + [BOSS] + RUNES)
    used = []
    for name, cnt, (s0, s1) in m["big"]:
        k = tries = 0; cnt = round(cnt * 1.7)
        cliff = name in ("rock_face_01", "rock_face_02", "mountainside", "namaqualand_cliff_01", "namaqualand_cliff_02", "coastal_cliff_01", "coastal_cliff_02", "coastal_cliff_04")
        tree = "tree" in name and "stump" not in name and "dead" not in name; wet = name.startswith("coast_rocks")
        size = SOLID.get(name, (2, 1))[0]
        while k < cnt and tries < cnt * 220:
            tries += 1; rngx = (330 if rng.random() < .3 else 235) * K
            x, z = rng.uniform(-rngx, rngx), rng.uniform(-rngx * 1.25, rngx * 1.25); sc = s0 + (s1 - s0) * rng.random() ** 1.6; r = size * sc
            y = H(x, z); sl = float(sample(ny, x, z)[0])
            if not free(x, z, r + (9 if not tree else 8)) or any((x - q[0]) ** 2 + (z - q[1]) ** 2 < ((r + q[2]) * .85 + 1.5) ** 2 for q in used):
                continue
            if cliff and not (.45 < sl < .86) or tree and (sl < .84 or y < 1.4 or float(sample(W[0], x, z)[0]) + float(sample(W[2], x, z)[0]) * .6 + float(sample(W[3], x, z)[0]) * .6 < .4) or wet and not (-4.5 < y < 1.5) or not (cliff or tree or wet) and (sl < .74 or y < (-.8 if "rock" in name or "boulder" in name else 1.2)):
                continue
            yaw = rng.uniform(0, 2 * math.pi); sink = .12 * sc
            if cliff:      # лицом по склону
                a_, b_ = float(sample(gx, x, z)[0]), float(sample(gz, x, z)[0]); yaw = math.atan2(-a_, -b_) + rng.uniform(-.25, .25); sink = 1.1 * sc + (2. if name.startswith("coastal") else 0)
                if name.startswith("coastal"):
                    y = max(y - 2, -1.2)
            tilt = (0, 0) if tree or cliff else (rng.uniform(-.12, .12), rng.uniform(-.12, .12))
            put(name, x, (-.4 if wet else y) - sink, z, yaw, sc, tilt); used.append((x, z, r)); k += 1
            if name in SOLID:
                R_, cy = SOLID[name]
                if tree:
                    trees.append((x, z))
                    obs.append((x, z, max(R_ * sc, .35), y - 1, y + cy * sc * 2))
                else:
                    obs.append((x, z, R_ * sc * .95, y - 3, y + cy * sc + R_ * sc * .8))
    for name, cnt, (s0, s1) in m["small"]:
        k = tries = 0; cnt = round(cnt * 1.5)
        while k < cnt and tries < cnt * 60:
            # кучками: центр и несколько растений вокруг
            tries += 1; cx, cz = rng.uniform(-215 * K, 215 * K), rng.uniform(-285 * K, 285 * K)
            for _ in range(rng.integers(3, 8)):
                x, z = cx + rng.normal(0, 4), cz + rng.normal(0, 4)
                if k >= cnt or float(sample(W[0], x, z)[0]) + .7 * float(sample(W[3], x, z)[0]) < .55 or float(sample(ny, x, z)[0]) < .82 or H(x, z) < 1.2 or float(sample(base_d, x, z)[0]) < 24:
                    continue
                sc = rng.uniform(s0, s1); put(name, x, H(x, z) - .04 * sc, z, rng.uniform(0, 6.283), sc, shadow=False); k += 1
    open(os.path.join(d, mid + ".tscn"), "w").write("\n".join(L))

    # ---- данные для игры
    G = h[::2, ::2]; lo, hi = float(G.min()), float(G.max()); B = len(ALPH)
    q = np.round((G - lo) / (hi - lo) * (B * B - 1)).astype(int).ravel(); lut = np.frombuffer(ALPH.encode(), "u1")
    enc = np.stack([lut[q // B], lut[q % B]], 1).tobytes().decode()
    top = np.maximum(h, 0)
    lanes = []
    for P in PATHS:      # высота пути: над самым высоким местом вокруг, плавно
        y = A([max(float(sample(top, x + dx, z + dz)[0]) for dx in (-7, 0, 7) for dz in (-7, 0, 7)) for x, z in P]) + 11
        y = gaussian_filter(np.maximum(y, gaussian_filter(y, 2.)), 1.6, mode="nearest"); lanes.append([(x, float(v), z) for (x, z), v in zip(P, y)])
    f3 = lambda p: "{%.2f,%.2f,%.2f}" % tuple(p)
    D = [f'return {{id="{mid}", name="{m["name"]}", size={SIZE:.1f}, limit={292 * K:.1f}, view={290 * K:.1f}, hn={G.shape[0]}, h0={lo:.4f}, hk={(hi - lo) / (B * B - 1):.8f}, alph=[==[{ALPH}]==],',
         "lanes={" + ",".join("{" + ",".join(map(f3, l)) + "}" for l in lanes) + "},",
         "towers={" + ",".join("{team=%d,lane=%d,tier=%d,x=%.2f,y=%.2f,z=%.2f}" % (*q[:3], q[3], H(q[3], q[4]), q[4]) for q in tw) + "},",
         "bases={{x=0,y=%.2f,z=%.2f},{x=0,y=%.2f,z=%.2f}}," % (by, BASE_Z, by, -BASE_Z), "boss=" + f3((BOSS[0], H(*BOSS), BOSS[1])) + ",",
         "camps={" + ",".join(f3((x, H(x, z), z)) for x, z in camps) + "},", "homes={" + ",".join(f3((x, H(x, z), z)) for x, z in homes) + "},", "runes={" + ",".join(f3((x, max(H(x, z), 0) + 9, z)) for x, z in RUNES) + "},", "thermals={" + ",".join(f3((x, max(H(x, z), 0), z)) for x, z in THERMALS) + "},",
         "obs={" + ",".join("{%.1f,%.1f,%.2f,%.1f,%.1f}" % o for o in obs) + "},", f"h=[=====[{enc}]=====]}}"]
    assert "]=====]" not in enc
    open(os.path.join(d, mid + "_data.lua"), "w").write("\n".join(D))
    minimap(m, mid, h, W, trees, out); prune(out, mid)
    return f"{mid:8s} высоты {h.min():.0f}…{h.max():.0f} м, рощ {len(placed)} ({ntree} деревьев), моделей {nn}, преград {len(obs)}, {time.time() - t0:.0f} с"


PAL = {"alps": ("#6f9347", "#8d8a84", "#c3b489", "#f2f6fa"), "amazon": ("#4f7a35", "#6d6f5a", "#8a6f4c", "#6b9440"), "coast": ("#7da04f", "#7c7770", "#cdbb94", "#e2d3ab"),
       "canyon": ("#c49a58", "#a9603c", "#d98a54", "#b9643f"), "taiga": ("#b08a3f", "#7d7a6c", "#94744c", "#a5793f")}
WOOD = {"alps": "#2f5a35", "amazon": "#22511f", "coast": "#4d7a36", "canyon": "#7d8a4c", "taiga": "#c9772b"}


def minimap(m, mid, h, W, trees, out):
    """Карта сверху «акварелью»: слои, тени, вода, лес."""
    hx = lambda s: A([int(s[i:i + 2], 16) / 255 for i in (1, 3, 5)])
    C = sum(W[i][..., None] * hx(PAL[mid][i]) for i in range(4))
    F = np.zeros_like(h); q = np.round((A(trees) + SIZE / 2) / CELL).astype(int).clip(0, N - 1); np.add.at(F, (q[:, 1], q[:, 0]), 1.)
    f = np.clip(gaussian_filter(F, 1.9) * 26, 0, 1); sh = np.roll(f, (3, 3), (0, 1))
    C = C * (1 - .38 * (sh * (1 - f))[..., None]); C = C * (1 - f[..., None]) + f[..., None] * hx(WOOD[mid]) * (.82 + .35 * noise(X * .5, Z * .5, 3))[..., None]
    gz, gx = np.gradient(gaussian_filter(h, 1.2), CELL); n = np.stack([-gx, np.ones_like(h), -gz], -1); n /= np.linalg.norm(n, axis=-1, keepdims=True)
    C = C * (.48 + .74 * np.clip(n @ (A([-.5, .72, -.48])), 0, 1))[..., None]
    w = st(.15, -.25, h)[..., None]; dp = np.clip(-h / 9, 0, 1)[..., None]
    C = C * (1 - w) + w * (A([.42, .68, .70]) * (1 - dp) + A([.14, .36, .46]) * dp)
    C = C + .10 * st(.5, .1, np.abs(h - .1))[..., None]
    k = int(290 * K / CELL); c = (N - 1) // 2; C = C[c - k:c + k, c - k:c + k]
    im = Image.fromarray((np.clip(C, 0, 1) * 255).astype("u1")).resize((768, 768), Image.LANCZOS).filter(ImageFilter.UnsharpMask(2, 60))
    os.makedirs(os.path.join(out, "ui"), exist_ok=True); im.save(os.path.join(out, "ui", f"map_{mid}.png"))


if __name__ == "__main__":
    if sys.argv[1] == "--light":      # python3 tools/maps/build.py --light game
        relight(sys.argv[2]); sys.exit()
    out, cache = sys.argv[1:3]
    ids = sys.argv[3:] or list(MAPS)
    with mp.Pool(min(4, len(ids))) as p:
        for r in p.imap_unordered(build, [(i, out, cache) for i in ids]):
            print(r, flush=True)
