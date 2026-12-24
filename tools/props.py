"""Реквизит и оружие. python3 props.py <папка props>. Начало координат — центр снизу; оружие — точка хвата, лезвие вверх (+Y), остриё/лезвие к +Z."""
import sys, os
import numpy as np
from geo import *


def frame(g, mat, x, y, z0, z1, h, r=.014):
    for sx in (-1, 1):
        for sz in (z0, z1): g.cyl(mat, (sx * x, 0, sz), (sx * x, h, sz), r, 8)
def wheel(g, x, z, r=.05): g.at((x, r, z), rz(90)); g.lathe('rubber', [(0, -.012), (r * .8, -.014), (r, -.008), (r, .008), (r * .8, .014), (0, .012)], 14); g.st.pop(); g.box('steel', (x, r * 2 + .01, z), (.03, .05, .03), .003)
def cushion(g, mat, c, sz, sag=.02, seed=1):
    """мягкий матрас"""
    n, m = 14, 22; u = np.linspace(-1, 1, m); v = np.linspace(-1, 1, n); U, V = np.meshgrid(u, v); f = fbm(np.stack([U * 3, V * 3, U * 0 + seed], -1), 3) - .5; e = 1 - np.maximum(np.abs(U), np.abs(V)) ** 8; top = np.stack([V * sz[0] / 2, sz[1] * (.62 + .38 * e) + f * sag - sag * .5, U * sz[2] / 2], -1) + c; g.grid(mat, top[::-1])
    for k, ax in ((0, 0), (-1, 0), (0, 1), (-1, 1)): ed = top[k, :] if ax == 0 else top[:, k]; lo = ed * [1, 0, 1] + [0, c[1], 0]; P = np.stack([ed, lo]); g.grid(mat, P, two=True)
def sheetover(g, mat, c, sx, sz, h, drop=.35, seed=2, bump=None):
    n, m = 34, 50; X, Z = np.meshgrid(np.linspace(-sx / 2 - drop, sx / 2 + drop, n), np.linspace(-sz / 2 - drop, sz / 2 + drop, m)); ox = np.maximum(np.abs(X) - sx / 2, 0); oz = np.maximum(np.abs(Z) - sz / 2, 0); o = np.maximum(ox, oz); f = fbm(np.stack([X * 6, Z * 6, X * 0 + seed], -1), 4) - .5; y = h - o * .97 + f * .02; px = np.sign(X) * (np.minimum(np.abs(X), sx / 2) + .012 + .05 * np.sin(Z * 26 + seed) * (ox > 0) * ox / drop); pz = np.sign(Z) * (np.minimum(np.abs(Z), sz / 2) + .012 + .05 * np.sin(X * 26 + seed) * (oz > 0) * oz / drop)
    if bump is not None: y = np.where(o == 0, y + bump(X, Z), y)
    g.grid(mat, np.stack([px, y, pz], -1) + c, two=True)
def bodybump(X, Z):
    """силуэт тела под простынёй: голова к −Z"""
    h = .14 * np.exp(-(X / .11) ** 2 - ((Z + .78) / .12) ** 2) + .20 * np.exp(-(X / .22) ** 4) * np.exp(-((Z + .30) / .36) ** 4) + .12 * (np.exp(-((X - .10) / .09) ** 2) + np.exp(-((X + .10) / .09) ** 2)) * np.exp(-((Z - .42) / .46) ** 4) + .20 * np.exp(-((np.abs(X) - .10) / .06) ** 2 - ((Z - .86) / .07) ** 2); return h


def gurney(g, body=False, sheet=True):
    for x in (-.30, .30): g.tube('steel', [(x, .78, -.98), (x, .78, 0), (x, .78, .98)], .016); g.tube('steel', [(x, .28, -.7), (x, .28, .7)] if 0 else [(x, .28, -.7), (x, .28, 0), (x, .28, .7)], .012)
    for z in (-.98, .98): g.tube('steel', [(-.30, .78, z), (0, .78, z), (.30, .78, z)], .016); g.tube('steel', [(-.26, .78, z), (-.26, 1.0, z * 1.03), (0, 1.02, z * 1.03), (.26, 1.0, z * 1.03), (.26, .78, z)], .012)
    for sx in (-1, 1):
        for sz in (-1, 1): g.cyl('steel', (sx * .30, .10, sz * .7), (sx * .30, .78, sz * .7), .014, 8); wheel(g, sx * .30, sz * .7)
    g.box('m_grey', (0, .775, 0), (.58, .02, 1.92), .004); cushion(g, 'fabric', np.array([0, .785, 0]), (.58, .09, 1.90))
    if body: sheetover(g, 'sheet', np.array([0, 0, 0.]), .60, 1.92, .89, .30, 3, bodybump)
    elif sheet: sheetover(g, 'sheet', np.array([.05, 0, .35]), .60, 1.0, .885, .22, 5)
def gurney_body(g): gurney(g, True)
def autopsy(g):
    g.box('steel', (0, .86, 0), (.80, .05, 2.10), .01)
    for sx in (-1, 1): g.box('steel', (sx * .39, .90, 0), (.025, .06, 2.10), .006)
    for sz in (-1, 1): g.box('steel', (0, .90, sz * 1.04), (.80, .06, .025), .006)
    g.cyl('ceramic', (0, 0, .45), (0, .84, .45), .11, 20); g.cyl('ceramic', (0, 0, -.45), (0, .84, -.45), .11, 20); g.tube('steel', [(.2, .90, -.98), (.2, 1.22, -.98), (.2, 1.30, -.92), (.2, 1.28, -.80)], .012); g.tube('rust', [(0, .80, .8), (0, .5, .9), (0, .0, .9)], .03)
def drawers(g):
    g.box('m_white', (0, 1.05, -.05), (2.40, 2.10, .70), .01)
    for i in range(3):
        for j in range(3): x, y = -.78 + i * .78, .38 + j * .67; g.box('steel', (x, y, .315), (.70, .58, .04), .008); g.box('black', (x, y + .02, .345), (.20, .045, .03), .004); g.box('paperw', (x, y + .17, .338), (.12, .06, .004), 0); g.cyl('steel', (x - .31, y - .2, .34), (x - .31, y - .12, .34), .012, 8); g.cyl('steel', (x - .31, y + .12, .34), (x - .31, y + .2, .34), .012, 8)
def tray(g):
    """выдвинутый ящик морга с телом"""
    g.box('steel', (0, .72, 0), (.62, .03, 2.0), .005); [g.box('steel', (s * .30, .75, 0), (.02, .06, 2.0), .004) for s in (-1, 1)]; sheetover(g, 'sheet', np.array([0, 0, 0.]), .58, 1.9, .755, .16, 7, bodybump); g.box('steel', (0, .72, 1.02), (.70, .58, .04), .008); g.box('black', (0, .74, 1.05), (.2, .045, .03), .004)
def sink(g):
    g.lathe('ceramic', [(.05, .60), (.12, .62), (.24, .72), (.27, .84), (.255, .85), (.21, .76), (.10, .69), (0, .68)], 28); g.box('ceramic', (0, .76, -.24), (.50, .22, .08), .02); g.tube('steel', [(0, .82, -.22), (0, .98, -.20), (0, 1.02, -.13), (0, .97, -.08)], .013); [g.at((s * .10, .92, -.21)) and (g.lathe('steel', [(0, 0), (.02, 0), (.028, .02), (.02, .035), (0, .035)], 10), g.st.pop()) for s in (-1, 1)]; g.tube('rust', [(0, .62, 0), (0, .42, 0), (0, .36, -.08), (0, .40, -.2), (0, .40, -.28)], .025)
def bath(g):
    n = 36; a = np.linspace(0, 2 * np.pi, n + 1); prof = [(.30, .02, .62), (.33, .20, .70), (.37, .50, .78), (.40, .56, .81), (.385, .575, .795), (.355, .555, .765), (.32, .40, .72), (.27, .17, .62), (.20, .15, .5), (.0, .15, .0)]
    P = np.array([[[np.sign(np.sin(t)) * abs(np.sin(t)) ** .75 * x, y + .12, np.sign(np.cos(t)) * abs(np.cos(t)) ** .75 * z] for t in a] for x, y, z in prof]); g.grid('ceramic', P[::-1]); L = P[7] * [1.10, 0, 1.08] + [0, .47, 0]; g.grid('wet', np.stack([L, L * [0, 1, 0]])[::1]); [g.lathe_at('rust', sx * .24, sz * .55) if hasattr(g, 'lathe_at') else g.cyl('rust', (sx * .24, 0, sz * .55), (sx * .24, .16, sz * .55), .025, 8) for sx in (-1, 1) for sz in (-1, 1)]; g.tube('steel', [(0, 0, -.88), (0, .82, -.88), (0, .86, -.82), (0, .82, -.76)], .018)
def bed(g):
    for z in (-1.0, 1.0):
        g.tube('m_white', [(-.45, 0, z), (-.45, .5, z), (-.45, .95 if z < 0 else .75, z), (-.40, 1.0 if z < 0 else .8, z), (.40, 1.0 if z < 0 else .8, z), (.45, .95 if z < 0 else .75, z), (.45, .5, z), (.45, 0, z)], .018)
        for x in np.linspace(-.3, .3, 5): g.cyl('m_white', (x, .45, z), (x, 1.0 if z < 0 else .8, z), .009, 6)
    for x in (-.44, .44): g.box('m_white', (x, .42, 0), (.03, .05, 2.0), .004)
    for z in np.linspace(-.9, .9, 10): g.box('rust', (0, .43, z), (.86, .008, .03), .001)
    cushion(g, 'fabric', np.array([0, .44, 0]), (.86, .13, 1.92), .035, 4); cushion(g, 'fabric', np.array([.02, .56, -.74]), (.62, .11, .34), .04, 9)
def cabinet(g):
    g.box('m_white', (0, .95, -.19), (.90, 1.80, .02), .003); [g.box('m_white', (s * .44, .95, 0), (.02, 1.80, .38), .003) for s in (-1, 1)]; [g.box('m_white', (0, y, 0), (.90, .02, .38), .003) for y in (.06, .72, 1.05, 1.38, 1.84)]; [g.box('m_white', (s * .222, .39, .185), (.43, .62, .02), .004) for s in (-1, 1)]; [g.box('steel', (s * .05, .42, .20), (.015, .10, .02), .002) for s in (-1, 1)]
    for s in (-1, 1): [g.box('m_white', (s * .222 + d, 1.28, .185), (.03, 1.10, .02), .003) for d in (-.2, .2)]; [g.box('m_white', (s * .222, y, .185), (.43, .03, .02), .003) for y in (.745, 1.82)]
    [g.cyl('m_white', (a, 0, b), (a, .06, b), .02, 8) for a in (-.4, .4) for b in (-.15, .15)]; rng = np.random.default_rng(2)
    for y in (.73, 1.06, 1.39):
        x = -.38
        while x < .38: h = rng.uniform(.08, .18); r = rng.uniform(.02, .035); g.at((x, y, rng.uniform(-.1, .08))); g.lathe(('orange', 'bottle', 'pill', 'ceramic')[rng.integers(0, 4)], [(0, 0), (r, 0), (r, h * .7), (r * .5, h * .82), (r * .5, h), (0, h)], 12); g.st.pop(); x += r * 2 + rng.uniform(.01, .09)
def shelf(g):
    """архивный стеллаж 2×0.5×2.2, папки с обеих сторон"""
    for x in (-1, 1):
        for z in (-.23, .23): g.box('m_grey', (x * .98, 1.1, z), (.04, 2.2, .04), .003)
    for k, y in enumerate((.12, .64, 1.16, 1.68, 2.18)):
        g.box('m_grey', (0, y, 0), (1.96, .025, .50), .003)
        if k < 4:
            r0 = (k * 3 % 4) / 4; 
            for sg in (-1, 1): z = sg * .21; a, b = (-.95, .95) if sg > 0 else (.95, -.95); g.quad('paper', (a, y + .012, z), (b, y + .012, z), (b, y + .40, z), (a, y + .40, z), [[k * .31, r0 + .25], [k * .31 + 1.45, r0 + .25], [k * .31 + 1.45, r0], [k * .31, r0]])
            g.box('card', (0, y + .19, 0), (1.90, .34, .40), .004)
def table(g): g.box('wood', (0, .74, 0), (1.40, .04, .70), .006); [g.box('wood', (sx * .64, .36, sz * .29), (.06, .72, .06), .006) for sx in (-1, 1) for sz in (-1, 1)]; [g.box('wood', (0, .67, sz * .29), (1.24, .09, .025), .003) for sz in (-1, 1)]
def chair(g):
    g.box('wood', (0, .45, 0), (.42, .035, .42), .01); [g.box('wood', (sx * .18, .22, .18), (.035, .44, .035), .005) for sx in (-1, 1)]; [g.box('wood', (sx * .18, .46, -.19), (.035, .92, .035), .005) for sx in (-1, 1)]; [g.box('wood', (0, y, -.19), (.34, .07, .02), .004) for y in (.86, .70)]
def wheelchair(g):
    for s in (-1, 1):
        a = np.linspace(0, 2 * np.pi, 28, endpoint=False); g.tube('rubber', np.stack([np.full(28, s * .29), .30 + .29 * np.cos(a), -.08 + .29 * np.sin(a)], 1), .014, 8, closed=True); g.tube('steel', np.stack([np.full(28, s * .325), .30 + .25 * np.cos(a), -.08 + .25 * np.sin(a)], 1), .007, 6, closed=True)
        for q in np.linspace(0, np.pi, 9)[:-1]: g.cyl('steel', (s * .29, .30 + .28 * np.cos(q), -.08 + .28 * np.sin(q)), (s * .29, .30 - .28 * np.cos(q), -.08 - .28 * np.sin(q)), .0025, 4)
        g.tube('steel', [(s * .24, .46, .26), (s * .24, .46, 0), (s * .24, .46, -.22), (s * .24, .95, -.30), (s * .24, .96, -.42)], .013); g.tube('steel', [(s * .24, .46, .24), (s * .24, .30, .34), (s * .24, .12, .46)], .012); g.box('steel', (s * .15, .11, .48), (.15, .012, .15), .003); g.tube('steel', [(s * .25, .46, .2), (s * .25, .68, .2), (s * .25, .69, -.25)], .011); g.box('rubber', (s * .25, .70, -.03), (.05, .03, .30), .008); g.at((s * .24, .07, .24), rz(90)); g.lathe('rubber', [(0, -.012), (.07, -.012), (.07, .012), (0, .012)], 14); g.st.pop(); g.cyl('steel', (s * .24, .07, .24), (s * .24, .40, .26), .01, 6)
    cushion(g, 'rubber', np.array([0, .45, .02]), (.46, .06, .46), .03); g.at((0, .72, -.27), rx(80)); cushion(g, 'rubber', np.array([0, 0, 0.]), (.46, .04, .44), .03, 3); g.st.pop()
def lamp(g, off=False):
    """люминесцентный светильник: верх на потолке (y=0), висит вниз"""
    g.box('m_white', (0, -.03, 0), (.18, .06, 1.24), .006); [g.box('m_white', (0, -.075, s * .60), (.14, .04, .03), .003) for s in (-1, 1)]; [g.cyl('lampoff' if off else 'lamp', (s * .045, -.08, -.585), (s * .045, -.08, .585), .016, 10) for s in (-1, 1)]
def lamp_off(g): lamp(g, True)
def bulb(g): g.cyl('cable', (0, 0, 0), (0, -.55, 0), .005, 6); g.at((0, -.55, 0)); g.lathe('black', [(0, 0), (.02, 0), (.02, -.06), (0, -.06)][::-1], 10); g.lathe('m_green', [(.17, -.12), (.10, -.05), (.03, -.02), (.02, 0)], 20); g.lathe('m_white', [(.02, -.004), (.03, -.024), (.10, -.054), (.168, -.122)], 20); g.lathe('lamp', [(0, -.15), (.025, -.135), (.032, -.11), (.02, -.075), (0, -.06)], 12); g.st.pop()
def oplamp(g):
    g.cyl('m_white', (0, 0, 0), (0, -.55, 0), .035, 14); g.tube('m_white', [(0, -.5, 0), (.25, -.55, 0), (.45, -.62, 0), (.45, -.80, 0)], .028); g.at((.10, -1.02, 0)); g.lathe('m_white', [(.42, -.10), (.44, -.05), (.36, .06), (.10, .14), (0, .15)], 32); g.lathe('steel', [(0, -.02), (.40, -.04), (.42, -.10)], 32)
    for i in range(7): a = i * np.pi / 3; q = (0, 0) if i == 6 else (np.cos(a) * .27, np.sin(a) * .27); g.at((q[0], -.07, q[1])); g.lathe('lamp', [(0, -.015), (.09, -.01), (.095, .02)], 18); g.st.pop()
    g.st.pop(); g.tube('m_white', [(.45, -.80, 0), (.45, -.9, 0), (.35, -.94, 0)], .025)
def radiator(g):
    for i in range(10): x = -.45 + i * .10; g.box('m_white', (x, .42, 0), (.075, .56, .11), .03); g.box('m_white', (x, .42, 0), (.03, .50, .15), .012)
    g.tube('rust', [(-.6, .17, 0), (0, .17, 0), (.6, .17, 0)], .018); g.tube('rust', [(-.6, .67, 0), (0, .67, 0), (.6, .67, 0)], .018)
def barrel(g):
    g.lathe('rust', [(0, .02), (.27, .02), (.285, 0), (.29, .02), (.28, .04), (.28, .28), (.293, .295), (.28, .31), (.28, .57), (.293, .585), (.28, .60), (.28, .85), (.29, .87), (.285, .89), (.27, .87), (0, .87)], 30)
def carton(g): g.box('card', (0, .20, 0), (.55, .40, .42), .004); g.box('paperw', (0, .401, 0), (.05, .004, .42), 0)
def bucket(g): g.lathe('steel', [(0, .01), (.11, .01), (.15, .30), (.158, .305), (.15, .31), (.142, .30), (.105, .04), (0, .04)], 24); g.lathe('wet', [(.139, .27), (0, .272)], 24); a = np.linspace(0, np.pi, 10); g.tube('steel', np.stack([.15 * np.cos(a), .30 + .02 + .02 * np.sin(a), .15 * np.sin(a)], 1), .003, 5)
def screen(g):
    """больничная ширма"""
    for k, (x, a) in enumerate(((-.62, 25), (0, 0), (.62, -25))):
        g.at((x, 0, .10 if k != 1 else 0), ry(a)); [g.cyl('steel', (s * .32, 0, 0), (s * .32, 1.75, 0), .011, 8) for s in (-1, 1)]; [g.cyl('steel', (-.32, y, 0), (.32, y, 0), .009, 8) for y in (.22, 1.72)]; X, Y = np.meshgrid(np.linspace(-.31, .31, 26), np.linspace(1.71, .24, 12)); g.grid('sheet', np.stack([X, Y, .02 * np.sin(X * 70 + k)], -1), two=True); g.st.pop()
def curtainwall(g): X, Y = np.meshgrid(np.linspace(-2, 2, 120), np.linspace(4.6, .02, 10)); g.grid('curtain', np.stack([X, Y, .07 * np.sin(X * 14) * (1.1 - Y / 9)], -1), two=True); g.cyl('steel', (-2, 4.65, 0), (2, 4.65, 0), .03)
def camera(g):
    for i in range(3): a = i * 2 * np.pi / 3; g.cyl('black', (0, 1.15, 0), (np.sin(a) * .5, .02, np.cos(a) * .5), .018, 8); g.cyl('steel', (0, .5, 0), (np.sin(a) * .28, .55, np.cos(a) * .28), .008, 6)
    g.box('m_grey', (0, 1.38, -.05), (.24, .30, .55), .015); g.box('black', (0, 1.60, -.08), (.12, .12, .30), .02); g.at((0, 1.38, .22), rx(90)); g.lathe('black', [(0, 0), (.075, 0), (.08, .16), (.095, .17), (.095, .24), (.08, .24), (.075, .20)], 24); g.lathe('lens', [(.078, .20), (.05, .215), (0, .22)], 24); g.st.pop(); g.box('lampred', (.06, 1.68, .08), (.03, .03, .02), .003); g.box('black', (-.16, 1.40, -.15), (.08, .16, .20), .01); [g.tube('steel', [(s * .06, 1.28, -.32), (s * .10, 1.15, -.55), (s * .10, 1.13, -.65)], .009, 6) for s in (-1, 1)]
def spot(g):
    g.cyl('black', (0, .0, 0), (0, 1.9, 0), .018, 8); [g.cyl('black', (0, .45, 0), (np.sin(a) * .45, .02, np.cos(a) * .45), .014, 6) for a in (0, 2.1, 4.2)]; g.at((0, 2.0, 0), rx(20)); g.at((0, 0, .02), rx(90)); g.lathe('black', [(0, -.16), (.10, -.16), (.13, -.05), (.14, .12), (.13, .12), (.10, -.02)], 20); g.lathe('lamp', [(.12, .05), (0, .07)], 20); g.st.pop(); [g.box('black', (s * .17, .0, .22), (.008, .24, .18), .002) for s in (-1, 1)]; g.st.pop()
def desk(g):
    g.box('m_grey', (0, .40, -.10), (2.6, .80, .70), .01); g.at((0, .86, 0), rx(18)); g.box('black', (0, 0, 0), (2.5, .04, .80), .008); rng = np.random.default_rng(1)
    for i in range(34): x = -1.15 + (i % 17) * .144; z = -.20 if i < 17 else .20; g.box('m_grey', (x, .024, z), (.02, .006, .20), .001); g.box('ceramic', (x, .036, z + rng.uniform(-.08, .08)), (.028, .022, .04), .004)
    for i in range(24): g.box('lampred' if rng.random() < .3 else 'lampoff', (-1.15 + i * .10, .026, 0), (.03, .012, .03), .003)
    g.st.pop()
def tv(g, on=True):
    g.box('wood', (0, .21, 0), (.50, .42, .38), .02); g.box('black', (-.04, .22, .192), (.38, .33, .012), .006); X, Y = np.meshgrid(np.linspace(-1, 1, 14), np.linspace(1, -1, 12)); g.grid('lens', np.stack([-.04 + X * .165, .22 + Y * .14, .20 + .022 * (1 - (X * X + Y * Y) / 2)], -1)); g.at((.20, .30, .19), rx(90)); g.lathe('black', [(0, 0), (.022, 0), (.02, .03), (0, .03)][::-1], 12); g.st.pop(); [g.tube('steel', [(0, .42, 0), (s * .1, .60, 0), (s * .2, .78, 0)], .003, 5) for s in (-1, 1)]
def doorleaf(g):
    """створка 0.75×2.16; ось — левый край (x=0), лицо ±Z, круглое окно"""
    g.box('m_green', (.372, 1.08, 0), (.735, 2.14, .045), .005); [g.box('steel', (.372, .16, s * .026), (.68, .26, .005), .001) for s in (-1, 1)]; [g.box('steel', (.64, 1.05, s * .035), (.045, .26, .022), .005) for s in (-1, 1)]
    for s in (-1, 1): g.at((.372, 1.60, s * .024), rx(90 * s)); g.lathe('steel', [(.125, 0), (.16, 0), (.16, .012), (.13, .016), (.125, 0)][::-1], 24); g.lathe('lens', [(.127, .004), (0, .005)], 24); g.st.pop()
def doorone(g): g.box('m_grey', (.49, 1.08, 0), (.975, 2.14, .045), .005); [g.box('m_grey', (.49, y, s * .025), (.76, h, .008), .004) for s in (-1, 1) for y, h in ((.58, .80), (1.58, .80))]; [g.box('steel', (.90, 1.02, s * .045), (.10, .025, .05), .006) for s in (-1, 1)]
def liftdoor(g): g.box('steel', (.0, 1.08, 0), (.55, 2.14, .04), .004); [g.box('steel', (x, 1.08, .022), (.02, 2.0, .01), .002) for x in (-.18, 0, .18)]
def liftcab(g):
    g.box('steel', (0, .02, 0), (1.7, .04, 1.7), 0); g.box('steel', (0, 2.36, 0), (1.7, .04, 1.7), 0); g.box('m_grey', (0, 1.2, -.85), (1.7, 2.4, .04), 0); [g.box('m_grey', (s * .85, 1.2, 0), (.04, 2.4, 1.7), 0) for s in (-1, 1)]; g.cyl('steel', (-.7, .95, -.80), (.7, .95, -.80), .02, 10); g.box('steel', (.80, 1.25, .3), (.03, .40, .16), .004); [g.at((.782, 1.12 + i * .07, .3), rz(90)) and (g.lathe('lampred' if i == 3 else 'ceramic', [(0, 0), (.018, 0), (.016, .012), (0, .012)], 12), g.st.pop()) for i in range(5)]; g.box('lamp', (0, 2.33, 0), (.5, .03, .5), .004)
def breaker(g): g.box('m_grey', (0, .30, 0), (.45, .60, .16), .008); g.box('red', (.12, .32, .10), (.05, .16, .05), .008); g.box('lampred', (-.12, .48, .085), (.03, .03, .01), .002); g.tube('rust', [(0, .6, 0), (0, 1.1, 0), (0, 1.9, 0)], .02)
def hook(g):
    n = 26
    for i in range(n): a = np.linspace(0, 2 * np.pi, 10, endpoint=False); y = 1.35 - i * .05; e = np.stack([np.cos(a) * .013 * (i % 2 == 0), np.sin(a) * .033 + y, np.cos(a) * .013 * (i % 2)], 1); g.tube('rust', e, .0045, 5, closed=True)
    a = np.linspace(-.3, 1.35 * np.pi, 16); g.tube('steel', np.concatenate([[(0, .06, 0)], np.stack([np.sin(a) * .06 * -1, -.06 + np.cos(a) * .06, a * 0], 1)]), np.linspace(.011, .004, 17), 8)
def rebar(g): g.box('wall_tile', (0, .9, 0), (.16, 1.8, 2.0), .01, off=(0, .56))
def pillar(g): g.box('wall_tile', (0, 1.6, 0), (.50, 3.2, .50), .02, off=(0, .5))
def rack(g):
    """стойка с инструментом"""
    g.box('steel', (0, .85, 0), (.70, .015, .42), .004); g.box('steel', (0, .30, 0), (.70, .015, .42), .004); frame(g, 'steel', .33, 0, -.19, .19, .85, .01); [wheel(g, sx * .33, sz * .19, .03) for sx in (-1, 1) for sz in (-1, 1)]; g.box('sheet', (0, .862, 0), (.62, .006, .36), .002); rng = np.random.default_rng(4)
    for i in range(9): x = -.26 + i * .062; l = rng.uniform(.12, .22); g.box('blade', (x, .870, rng.uniform(-.03, .03)), (.010, .004, l), .001); g.box('steel', (x, .871, -.10), (.014, .008, .07), .002)
    g.at((.2, .30, 0)); bucket(g); g.st.pop()


# ---------------- оружие и предметы ----------------
def w_knife(g):
    """заточка: осколок зеркала в тряпке"""
    pts = [(-.018, .05), (-.026, .12), (-.014, .20), (.004, .285), (.020, .20), (.026, .11), (.020, .05)]; P = np.array([[0, y, z] for z, y in pts]); c = P.mean(0)
    for s in (-1, 1):
        for i in range(len(P)): a, b = P[i], P[(i + 1) % len(P)]; q = [c + [s * .0045, 0, 0], a, b]; q = q if s > 0 else [q[0], q[2], q[1]]; n = np.cross(np.subtract(q[1], q[0]), np.subtract(q[2], q[0])); n = n / np.linalg.norm(n) * (1 if n[0] * s > 0 else -1); f = [[0, 1, 2]] if np.cross(np.subtract(q[1], q[0]), np.subtract(q[2], q[0]))[0] * s > 0 else [[0, 2, 1]]; g.add('blade', q, [n] * 3, [[0, 0]] * 3, f)
    y = np.linspace(-.075, .062, 22); g.tube('sheet', np.stack([y * 0, y, y * 0], 1), .016 + .0025 * np.sin(np.arange(22) * 1.9), 12)
def w_pipe(g): g.tube('rust', [(0, -.16, 0), (0, .1, 0), (0, .40, 0), (0, .62, 0)], .019, 14); g.at((0, .60, 0)); g.lathe('rust', [(.019, -.02), (.034, -.015), (.034, .05), (.026, .055), (.02, .02)], 14); g.st.pop(); y = np.linspace(-.13, .06, 20); g.tube('fabric', np.stack([y * 0, y, y * 0], 1), .0225 + .002 * np.sin(np.arange(20) * 2.1), 10)
def w_axe(g):
    y = np.linspace(-.20, .56, 14); g.tube('wood', np.stack([y * 0, y, -.012 * np.sin((y + .2) * 5)], 1), np.interp(y, [-.2, -.15, 0, .56], [.022, .017, .0155, .017]), 10); h = .50; pr = [(-.055, -.03, .016), (.0, -.032, .018), (.05, -.036, .011), (.10, -.062, .0045), (.125, -.080, .0004)]; top = [(-.055, .03), (0, .032), (.05, .034), (.10, .050), (.125, .062)]
    A = np.array([[[s * t, h + (yb if k == 0 else tb), z] for k in (0, 1)] for s in (1, -1) for (z, yb, t), (_, tb) in zip(pr, top)]).reshape(2, 5, 2, 3)
    for s in (0, 1): m = lambda i: 'm_red' if i < 2 else 'blade'; [g.quad(m(i), *( (A[0, i, 0], A[0, i, 1], A[0, i + 1, 1], A[0, i + 1, 0])[::1] if s == 0 else (A[1, i + 1, 0], A[1, i + 1, 1], A[1, i, 1], A[1, i, 0]))) for i in range(4)]
    for k in (0, 1): [g.quad('m_red', *((A[0, i, k], A[0, i + 1, k], A[1, i + 1, k], A[1, i, k])[::1 if k == 1 else -1])) for i in range(4)]
    g.quad('m_red', A[0, 0, 0], A[1, 0, 0], A[1, 0, 1], A[0, 0, 1])
def w_cleaver(g): g.box('blade', (0, .19, .035), (.004, .22, .11), .001); g.box('blade', (0, .19, -.022), (.007, .22, .012), .002); g.tube('wood', [(0, -.07, -.01), (0, 0, -.008), (0, .08, -.01)], [.017, .014, .016], 10); [g.cyl('brass', (-.0165, y, -.01), (.0165, y, -.01), .004, 8) for y in (-.04, 0, .04)]
def w_club(g): y = np.linspace(-.14, .62, 14); g.tube('wood', np.stack([y * 0, y, y * 0], 1), np.interp(y, [-.14, -.12, 0, .3, .62], [.022, .015, .015, .024, .034]), 12); rng = np.random.default_rng(3); [g.cyl('rust', (np.cos(a) * .02, yy, np.sin(a) * .02), (np.cos(a) * .075, yy + .01, np.sin(a) * .075), .0028, 5) for a, yy in zip(rng.uniform(0, 6.28, 13), rng.uniform(.34, .58, 13))]
def w_pistol(g):
    """хват: рукоять вдоль Y, ствол к +Z"""
    g.at((0, 0, 0), rx(-12)); g.box('wood', (0, -.01, -.004), (.030, .115, .042), .008); g.st.pop(); g.box('steel', (0, .070, .045), (.026, .032, .180), .005); g.box('black', (0, .048, .035), (.022, .022, .150), .004); g.cyl('black', (0, .070, .13), (0, .070, .150), .0085, 12); g.tube('black', [(0, .038, .030), (0, .012, .036), (0, .012, .066), (0, .038, .072)], .0035, 6); g.box('black', (0, .030, .046), (.006, .022, .006), .001); g.box('black', (0, .090, .120), (.004, .008, .010), .001); g.box('black', (0, .090, -.030), (.014, .008, .010), .001)
def w_bottle(g): g.lathe('bottle', [(0, -.10), (.036, -.10), (.037, -.09), (.037, .05), (.030, .085), (.014, .115), (.014, .17), (.017, .172), (.017, .185), (0, .185)], 20)
def w_cable(g): g.cyl('wood', (0, -.055, 0), (0, .055, 0), .012, 10)
def i_pills(g): g.lathe('orange', [(0, 0), (.026, 0), (.027, .06), (0, .06)], 18); g.lathe('pill', [(.0285, .06), (.0285, .08), (0, .08)], 18); g.lathe('paperw', [(.0275, .012), (.0275, .046)], 18)
def i_key(g): a = np.linspace(0, 2 * np.pi, 16, endpoint=False); g.tube('brass', np.stack([np.cos(a) * .02, np.sin(a) * .02 + .07, a * 0], 1), .004, 6, closed=True); g.cyl('brass', (0, .05, 0), (0, -.03, 0), .0045, 8); g.box('brass', (.012, -.02, 0), (.022, .010, .004), .001); g.box('brass', (.010, -.004, 0), (.016, .008, .004), .001); g.box('red', (.0, .12, 0), (.03, .06, .004), .002)
def i_ammo(g): g.box('card', (0, .02, 0), (.09, .04, .06), .002); [g.cyl('brass', (-.03 + i * .02, .04, .0), (-.03 + i * .02, .055, .0), .006, 8) for i in range(4)]
def i_note(g): g.box('paperw', (0, .003, 0), (.15, .002, .21), 0)
def i_radio(g): g.box('black', (0, .0, 0), (.058, .13, .032), .008); g.cyl('black', (.018, .06, 0), (.018, .19, 0), .005, 8); g.box('m_grey', (0, .015, .017), (.040, .055, .003), .001); g.box('lampred', (-.018, .055, .017), (.006, .006, .003), .001)
def i_reel(g): g.at((0, .13, 0), rx(90)); [g.lathe('steel', [(.02, y), (.13, y), (.13, y + .003), (.02, y + .003)], 28) for y in (0, .022)]; g.lathe('black', [(.095, .003), (.095, .022)], 28); g.st.pop()


def _chunks(g, seed, n, spread, big):
    from scipy.spatial import ConvexHull
    rng = np.random.default_rng(seed)
    for i in range(n):
        s = big * rng.uniform(.15, 1) ** 2 + .012; P = rng.normal(size=(12, 3)); P /= np.linalg.norm(P, axis=1, keepdims=True); P *= rng.uniform(.6, 1, (12, 1)) * s * [1, .55, .8]; H = ConvexHull(P); a, r = rng.uniform(0, 6.28), spread * rng.uniform(0, 1) ** .7; c = np.array([np.cos(a) * r, -P[:, 1].min() - .006, np.sin(a) * r * .6]); m = 'ceil' if rng.random() < .55 else 'wall_conc'
        for f, e in zip(H.simplices, H.equations):
            q = P[f]; f_ = [[0, 1, 2]] if np.cross(q[1] - q[0], q[2] - q[0]) @ e[:3] > 0 else [[0, 2, 1]]; ax = np.argsort(np.abs(e[:3]))[:2]; g.add(m, q + c, [e[:3]] * 3, q[:, ax] + rng.random(2), f_)
def rubble1(g): _chunks(g, 1, 38, .55, .085)
def rubble2(g): _chunks(g, 2, 26, .38, .055)
def rubble3(g): _chunks(g, 5, 60, .85, .14)
def _sheets(g, seed, n, r):
    rng = np.random.default_rng(seed)
    for i in range(n):
        c = np.array([rng.normal() * r, .004 + i * .0015, rng.normal() * r * .6]); a = rng.uniform(0, 6.28); u, v = np.linspace(-.105, .105, 5), np.linspace(-.148, .148, 6); X, Z = np.meshgrid(u, v); Y = rng.uniform(.0, .03) * ((X * np.cos(a * 3) + Z * np.sin(a * 3)) / .15) ** 2; Q = np.stack([X * np.cos(a) + Z * np.sin(a), Y, -X * np.sin(a) + Z * np.cos(a)], -1) + c; g.grid('paperw' if rng.random() < .8 else 'card', Q[::-1], two=True)
def papers1(g): _sheets(g, 1, 9, .32)
def papers2(g): _sheets(g, 4, 16, .55)
def _wires(g, seed, n, drop):
    rng = np.random.default_rng(seed)
    for i in range(n):
        a, b = rng.uniform(-.5, .5), rng.uniform(-.5, .5); t = np.linspace(0, 1, 14); d = rng.uniform(.4, 1) * drop
        if rng.random() < .6: P = np.stack([a + (b - a) * t, -d * (1 - (2 * t - 1) ** 2), rng.uniform(-.1, .1) + .1 * np.sin(t * 5 + i)], 1)
        else: P = np.stack([a + .05 * np.sin(t * 6 + i), -d * 1.3 * t, .06 * np.sin(t * 4 + i * 2)], 1)
        g.tube('black' if rng.random() < .8 else 'm_red', P, rng.uniform(.004, .009), 6)
def wires1(g): _wires(g, 1, 7, .5)
def wires2(g): _wires(g, 7, 5, .8)


NAMES = [k for k, v in list(globals().items()) if callable(v) and getattr(v, '__module__', '') == '__main__' and k not in ('frame', 'wheel', 'cushion', '_chunks', '_sheets', '_wires', 'sheetover', 'bodybump')]
if __name__ == '__main__':
    out = sys.argv[1]; os.makedirs(out, exist_ok=True); tot = 0
    for n in NAMES:
        if len(sys.argv) > 2 and n not in sys.argv[2:]: continue
        g = Geo(); globals()[n](g); tot += 1; t = g.save(f'{out}/{n}.glb'); print(n, t, end='; ')
    print()
