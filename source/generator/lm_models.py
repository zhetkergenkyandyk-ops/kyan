# Модели локаций: дома, башни, храмы, арки над дорогой, корабли, поезда, аттракционы. Каждая функция возвращает K.
# Фасад — в +Z. Сооружения над дорогой: X — поперёк, Z — вдоль дороги, E — полуширина проезда с запасом.
import io, math
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from kit import *
FONT = os.path.join(HERE, 'fonts', 'RussoOne-Regular.ttf')
WHITE = (.78, .76, .72); DARKW = (.09, .055, .035); MIDW = (.2, .12, .07); GREYW = (.24, .22, .2)
frame = lambda c=(.75, .74, .7): P('frame', c, .5)
steel = lambda c=(.35, .36, .38): P('steel', c, .42, .8)

def sign_mat(text, fg, bg, w=512, h=128, glow=0.0, border=None):
    im = Image.new('RGB', (w, h), bg); d = ImageDraw.Draw(im); s = h
    while s > 10:
        try: f = ImageFont.truetype(FONT, s)
        except OSError: f = ImageFont.load_default(s)
        b = d.textbbox((0, 0), text, font=f)
        if b[2] - b[0] < w * .86 and b[3] - b[1] < h * .66: break
        s -= 4
    d.text(((w - b[2] - b[0]) / 2, (h - b[3] - b[1]) / 2), text, fill=fg, font=f)
    if border: d.rectangle([5, 5, w - 6, h - 6], outline=border, width=5)
    o = io.BytesIO(); im.save(o, 'PNG'); m = Mat('sign_' + text + str(fg), albedo=o.getvalue(), rough=.6)
    if glow: m.emissive = (glow,) * 3; m.emissive_tex = o.getvalue()
    m.tile = 1.0; return m
def sign(k, text, c, w, h, fg=(240, 220, 170), bg=(70, 30, 15), yaw=0, glow=0, border=None, back=True):
    m = sign_mat(text, fg, bg, 512, max(64, int(512 * h / w)), glow, border)
    with k.at(c, yaw):
        for s in ((1, -1) if back else (1,)):
            q = [[-w / 2 * s, -h / 2, .06 * s], [w / 2 * s, -h / 2, .06 * s], [w / 2 * s, h / 2, .06 * s], [-w / 2 * s, h / 2, .06 * s]]; k.raw(m, q, [0, 1, 2, 0, 2, 3], [[0, 1], [1, 1], [1, 0], [0, 0]])
        k.box(P('signedge', tuple((x / 255) ** 2.2 * .6 for x in bg)), (0, 0, 0), (w + .12, h + .12, .1))

def house(w=9, d=8, floors=2, fh=2.9, rh=3.0, wall=None, wall2=None, roof=None, fr=None, shut=None, base=None, chim=True, over=.7, lit=None, seed=0, balcony=None, porch=None, ncol=None, door=True, sill=None):
    """Дом: wall — нижний этаж, wall2 — верхние"""
    k = K(); r = np.random.default_rng(seed); fr = fr or frame(); g = GLASS(); wall2 = wall2 or wall; lw = lit if lit is not None else None; y = 0.0
    if base: k.box(base, (0, -.6, 0), (w + .3, 2.0, d + .3)); y = .4
    for s, (ww, yaw, off) in enumerate(((w, 0, (0, d / 2)), (d, math.pi / 2, (w / 2, 0)), (w, math.pi, (0, -d / 2)), (d, -math.pi / 2, (-w / 2, 0)))):
        for f in range(floors):
            n = (ncol if ncol and s % 2 == 0 else max(1, int(ww / 2.9))); holes = []
            for i in range(n):
                x = (i - (n - 1) / 2) * ww / n
                if s == 0 and f == 0 and door and i == n // 2: holes.append((x, .02, 1.15, 2.15, 'door'))
                elif s == 0 and f == 1 and balcony and i == n // 2: holes.append((x, .15, 1.3, 2.1))
                else: holes.append((x, .85, 1.05, 1.35))
            k.wall(wall if f == 0 else wall2, ww, fh, (off[0], y + f * fh, off[1]), yaw, .28, holes, fr, g, sill or fr, shut, lw, r)
    top = y + floors * fh; k.gable(roof, w, d, top, rh, over, .2, wall2, fr if over > .9 else None)
    if chim:
        cx = w * .27; k.box(base or M('brick'), (cx, top + rh * .75, -d * .16), (.8, rh * 1.1 + 1, .8)); k.box(P('cap', (.12, .11, .1), .9), (cx, top + rh * 1.3 + .5, -d * .16), (1, .16, 1))
    if balcony:   # балкон на всю ширину: брусья, балясины, цветы
        by = y + fh - .05; k.box(balcony, (0, by, d / 2 + .65), (w * .92, .16, 1.35))
        for x in np.linspace(-w * .43, w * .43, 5): k.beam(balcony, (x, by - .75, d / 2), (x, by - .05, d / 2 + 1.1), .16)
        n = int(w * 3.2)
        for i in range(n + 1): k.box(balcony, (-w * .45 + w * .9 * i / n, by + .55, d / 2 + 1.25), (.09, .9, .05))
        k.box(balcony, (0, by + 1.03, d / 2 + 1.25), (w * .92, .09, .14))
        for i in range(int(w * 1.6)):
            x = -w * .42 + w * .84 * i / (w * 1.6); k.rock(P('flower', ((.6, .03, .05), (.7, .25, .02), (.6, .1, .3))[i % 3], .8), (x, by + 1.08, d / 2 + 1.36), (.24, .17, .16), i, 6)
    if porch:   # крыльцо с навесом
        k.box(porch, (0, y - .1, d / 2 + 1.1), (w, .2, 2.2)); k.box(roof, (0, y + 2.75, d / 2 + 1.2), (w + .5, .12, 2.7), pitch=.16)
        for x in np.linspace(-w / 2 + .2, w / 2 - .2, 4): k.box(porch, (x, y + 1.3, d / 2 + 2.1), (.17, 2.7, .17))
        k.rail(porch, (-w / 2 + .2, y, d / 2 + 2.1), (-w * .17, y, d / 2 + 2.1), .9, .5); k.rail(porch, (w * .17, y, d / 2 + 2.1), (w / 2 - .2, y, d / 2 + 2.1), .9, .5); k.box(porch, (0, y - .25, d / 2 + 2.6), (2, .2, .8))
    return k

def med_house(v):
    c = ((.80, .74, .62), (.78, .5, .33), (.74, .62, .36), (.80, .79, .76), (.72, .42, .36))[v]; sh = ((.03, .13, .2), (.04, .14, .08), (.25, .1, .04), (.02, .16, .3), (.05, .18, .14))[v]
    return house((9, 8, 11, 8.5, 7.5)[v], (8, 9, 9, 8, 8)[v], (2, 3, 2, 2, 3)[v], 3.0, 1.9, M('plaster', c), None, M('tile'), frame(), P('shut', sh, .6), None, True, .45, seed=v, sill=M('plaster', (.6, .57, .5)))
def chalet(v): return house((11, 13, 9)[v], (10, 11, 9)[v], (2, 3, 2)[v], 2.8, (3.4, 3.8, 3.2)[v], M('plaster', (.78, .76, .7)) if v != 2 else M('stone', (.34, .32, .3)), M('board', (.17, .085, .04)), M('slate'), frame(), P('shut', ((.12, .2, .05), (.3, .03, .03), (.05, .12, .2))[v], .6), M('stone', (.3, .29, .27)), True, 1.5, seed=v + 10, balcony=M('board', (.13, .065, .03)))
def cabin(v): return house((9, 7)[v], (7, 6)[v], 1, 2.9, (2.7, 2.6)[v], M('board', (.2, .1, .045)), None, (M('slate', (.07, .09, .06)), M('iron', (.12, .2, .12)))[v], frame((.45, .4, .3)), None, M('stone', (.26, .25, .23)), True, .9, GLOWWIN(1.6), v + 20, porch=M('board', (.16, .08, .04)))
def farmhouse(): return house(12, 8, 2, 2.9, 3.2, M('plank', (.6, .58, .52)), None, M('slate'), frame(), P('shut', (.05, .1, .07), .6), M('brick'), True, .6, seed=5, porch=M('plank', (.55, .53, .48)))

def church(style='alp'):
    """alp — шатёр из сланца; med — колокольня с арками и куполом"""
    k = K(); st = M('plaster', (.8, .78, .73)) if style != 'autumn' else M('plank', (.72, .7, .65)); rf = {'alp': M('slate'), 'med': M('tile'), 'autumn': M('slate')}[style]; tr = M('stone', (.4, .37, .32)); g = P('stained', (.05, .09, .2), .15, 0, .4)
    L, W, H = 17, 9, 7
    for yaw, c, w in ((math.pi / 2, (W / 2, 0, 0), L), (-math.pi / 2, (-W / 2, 0, 0), L)): k.wall(st, w, H, c, yaw, .5, [(x, 1.7, 1.1, 3.6) for x in (-6, -2, 2, 6)], frame(), g, tr)
    k.wall(st, W, H, (0, 0, -L / 2), math.pi, .5); k.wall(st, W, H, (0, 0, L / 2), 0, .5)
    with k.at((0, 0, 0), math.pi / 2): k.gable(rf, L, W, H, 4.6, .5, .25, st)
    for x in (-1, 1):
        for z in (-8, -4, 0, 4, 8): k.box(tr, (x * (W / 2 + .3), 2.4, z), (.7, 4.8, .8)); k.box(tr, (x * (W / 2 + .2), 5.0, z), (.45, .8, .6))
    z = L / 2 + 2.3; T = 4.8; h = 16
    for yaw, c in ((0, (0, 0, z + T / 2)), (math.pi / 2, (T / 2, 0, z)), (math.pi, (0, 0, z - T / 2)), (-math.pi / 2, (-T / 2, 0, z))):
        k.wall(st, T, h, c, yaw, .5, ([(0, 0, 1.7, 2.9, 'door')] if yaw == 0 else []) + [(0, 7, .8, 1.6), (0, h - 3.6, 1.7, 2.6, 'open')], M('board', DARKW), g, tr)
    for y in (6, h - 4.2, h): k.box(tr, (0, y, z), (T + .5, .35, T + .5))
    k.lathe(P('bell', (.55, .33, .08), .35, 1), [(.85, h - 3.2), (.7, h - 2.9), (.5, h - 2.1), (.1, h - 1.8)], (0, 0, z), 14)
    if style == 'med': k.lathe(M('tile'), [(T / 2 + .1, h + .2), (T / 2, h + 1), (T / 2 * .8, h + 2.2), (T / 2 * .4, h + 3), (.02, h + 3.3)], (0, 0, z), 20, lambda v, n: np.zeros(len(v)))
    else: k.pyr(rf, T, T, h + .15, 8.5, .35, (0, z))
    ct = h + (3.2 if style == 'med' else 8.4); k.box(P('gold', (.7, .45, .1), .3, 1), (0, ct + .8, z), (.12, 1.9, .12)); k.box(P('gold', (.7, .45, .1), .3, 1), (0, ct + 1.15, z), (.9, .12, .12)); return k

def barn(v=0):
    k = K(); w = M('plank', ((.34, .035, .022), (.3, .27, .23))[v]); t = frame((.72, .7, .66)); W, L, H = 12, 18, 5
    for s in (1, -1):   # торцы с ломаной крышей
        prof = [(-W / 2, 0), (W / 2, 0), (W / 2, H), (W / 2 - 2.6, H + 3.4), (0, H + 5.2), (-W / 2 + 2.6, H + 3.4), (-W / 2, H)]
        k.poly(w, prof, s * L / 2 - .15, s * L / 2 + .15); z = s * (L / 2 + .2)
        for x in (-1.35, 1.35):
            k.box(w, (x, 1.9, z), (2.6, 3.8, .1))
            for a, b in (((-1.25, .1), (1.25, 3.7)), ((-1.25, 3.7), (1.25, .1))): k.beam(t, (x + a[0], a[1], z + s * .08), (x + b[0], b[1], z + s * .08), .22, .06)
            for q in ((x - 1.25, 1.9, .2, 3.8), (x + 1.25, 1.9, .2, 3.8), (x, .1, 2.6, .2), (x, 3.75, 2.6, .2)): k.box(t, (q[0], q[1], z + s * .08), (q[2], q[3], .07))
        k.box(P('hole', (.015, .012, .01), 1), (0, H + 2.2, z), (1.7, 1.9, .06)); k.box(t, (0, H + 3.25, z), (2.1, .2, .12)); k.box(t, (0, H + 1.2, z), (2.1, .2, .12))
        for a, b in zip(prof[2:], prof[3:]): k.beam(t, (*a, z), (*b, z), .3, .14)
        k.beam(M('board', DARKW), (0, H + 4.7, s * L / 2), (0, H + 4.7, s * (L / 2 + 1.8)), .25)
    for s in (1, -1):
        k.wall(w, L, H, (s * W / 2, 0, 0), s * math.pi / 2, .2, [(x, 1.8, 1.1, 1.1) for x in (-6, -2, 2, 6)], t, GLASS(), t)
        for a, b in (((W / 2 + .5, H - .7), (W / 2 - 2.6, H + 3.5)), ((W / 2 - 2.6, H + 3.5), (0, H + 5.35))):
            c = [(a[0] + b[0]) / 2 * s, (a[1] + b[1]) / 2, 0]; l = math.hypot(a[0] - b[0], a[1] - b[1]); k.box(M('iron', (.2, .2, .2)), c, (l + .1, .14, L + 1.6), roll=s * math.atan2(b[1] - a[1], b[0] - a[0]))
    for z in (-5, 5): k.box(w, (0, H + 6, z), (1.3, 1.5, 1.3)); k.pyr(M('iron', (.2, .2, .2)), 1.3, 1.3, H + 6.7, 1, .2, (0, z))
    return k
def silo():
    k = K(); k.lathe(M('iron', (.42, .43, .44)), [(2.6, 0), (2.6, 13)], seg=24); k.lathe(P('dome', (.5, .5, .5), .35, .9), [(2.7, 13), (2.3, 14.2), (1.3, 15.2), (.02, 15.7)], seg=24, vary=lambda v, n: np.zeros(len(v)))
    for y in np.arange(1, 13, 1.6): k.lathe(steel(), [(2.62, y), (2.7, y + .05), (2.62, y + .12)], seg=24)
    for x in (-.25, .25): k.box(steel(), (x, 6.6, 2.85), (.06, 13, .06))
    for y in np.arange(.4, 13, .4): k.box(steel(), (0, y, 2.85), (.5, .04, .04))
    return k
def hay():
    k = K(); m = P('hay', (.42, .29, .1), .95); rng = np.random.default_rng(3)
    with k.at((0, .75, 0), 0, 0, math.pi / 2): k.lathe(M('gsand', (.42, .29, .1), tile=.8), [(.05, -.7), (.7, -.7), (.76, -.6), (.76, .6), (.7, .7), (.05, .7)], seg=18, vary=lambda v, n: fbm(v, 6, 2) * .06)
    return k
def fence():
    k = K(); m = M('plank', (.3, .27, .23))
    for x in (-2, 2): k.box(m, (x, .65, 0), (.18, 1.5, .18), roll=.03 * x)
    for y in (.45, .95): k.box(m, (0, y, .11), (4.3, .16, .06), roll=.01, turn=True)
    k.beam(m, (-1.9, .3, .16), (1.9, 1.1, .16), .13, .05); return k
def windmill():
    k = K(); k.lathe(M('brick'), [(5.4, 0), (5.0, 5)], seg=20); k.lathe(M('plank', (.62, .59, .53)), [(4.9, 5), (3.1, 15.5)], seg=8, flat=True)
    k.lathe(M('board', MIDW), [(5, 5), (7.2, 5.1), (7.2, 5.3), (4.8, 5.3)], seg=20)
    for i in range(20): a = i / 20 * 2 * math.pi; k.box(M('board', MIDW), (7 * math.cos(a), 5.9, 7 * math.sin(a)), (.1, 1.2, .1)); k.beam(M('board', MIDW), (7 * math.cos(a), 6.45, 7 * math.sin(a)), (7 * math.cos(a + .314), 6.45, 7 * math.sin(a + .314)), .1); k.beam(M('board', MIDW), (6.6 * math.cos(a), 5.1, 6.6 * math.sin(a)), (5.1 * math.cos(a), 3, 5.1 * math.sin(a)), .16)
    k.lathe(M('slate', (.06, .06, .065)), [(3.5, 15.4), (3.4, 16.6), (2.6, 18.2), (1.2, 19.2), (.02, 19.5)], seg=16, vary=lambda v, n: np.zeros(len(v)))
    with k.at((0, 17, 0), 0, math.pi / 2): k.cyl(M('board', DARKW), (0, 0, 0), .35, 4.6)
    for y, z in ((8, 4.35), (12, 3.6)): k.box(frame(), (0, y, z), (1.3, 1.6, .7)); k.box(GLASS(), (0, y, z + .33), (1.05, 1.35, .08))
    k.box(M('board', DARKW), (0, 1.3, 5.25), (1.7, 2.6, .4)); return k
def mill_rotor():   # крутится вокруг Z, ось в нуле
    k = K(); w = M('board', MIDW); c = P('sail', (.62, .55, .42), .95, double=True)
    k.lathe(w, [(.02, 0), (.5, 0), (.5, .1)], seg=10)
    k.box(w, (0, 0, .1), (1, 1, .6))
    for i in range(4):
        with k.at((0, 0, .2), 0, 0, i * math.pi / 2):
            k.beam(w, (0, 0, 0), (0, 11.5, 0), .28, .22)
            for y in np.arange(2.2, 11.6, .9): k.box(w, (.8, y, .06), (2.1, .08, .06))
            for x in (-.2, .75, 1.8): k.box(w, (x, 6.8, .06), (.07, 9.4, .06))
            k.raw(c, [[.05, 2.2, .12], [1.8, 2.2, .02], [1.8, 11.4, .02], [.05, 11.4, .12]], [0, 1, 2, 0, 2, 3])
    return k

# ---------------- камень: крепость, храмы, пустыня
def tower(h=14, r=3.6, roof=True, st=None, seg=20):
    k = K(); st = st or M('stone', (.33, .31, .28)); k.lathe(st, [(r * 1.18, -2), (r, 2.5), (r, h - 1.6), (r * 1.17, h - .6), (r * 1.17, h + .6)], seg=seg)
    n = 10
    for i in range(n): a = (i + .5) / n * 2 * math.pi; R = r * 1.1; k.box(st, (R * math.sin(a), h + 1.0, R * math.cos(a)), (r * .42, .9, .5), yaw=a)
    k.lathe(st, [(r * 1.1, h + .3), (.02, h + .3)], seg=seg)
    for y in (h * .35, h * .65):
        for a in np.arange(4) * math.pi / 2 + y: k.box(P('hole', (.012, .012, .012), 1), (r * math.sin(a), y, r * math.cos(a)), (.35, 1.6, .25), yaw=a)
    if roof:
        k.lathe(M('slate', (.075, .09, .12)), [(r * 1.38, h + 1.2), (r * .6, h + 5.6), (.02, h + 9.5)], seg=seg, vary=lambda v, n: np.zeros(len(v))); k.lathe(M('slate', (.05, .05, .06)), [(.02, h + 1.15), (r * 1.38, h + 1.2)], seg=seg)
        k.box(P('gold', (.7, .45, .1), .3, 1), (0, h + 10.6, 0), (.12, 2.6, .12)); k.raw(P('flag', (.5, .02, .03), .8, double=True), [[0, h + 11.8, 0], [2.2, h + 11.5, .3], [2.1, h + 10.6, .2], [0, h + 10.7, 0]], [0, 1, 2, 0, 2, 3])
    return k
def merge(k, o, pos, yaw=0, s=1.0):
    A = rot(yaw) * s
    for e in o.m.parts.values():
        for Pp, N, U, I, C in zip(e[1], e[2], e[3], e[4], e[5]): pass
        PP = np.concatenate(e[1]); NN = np.concatenate(e[2]); UU = np.concatenate(e[3]); II = np.concatenate(e[4])
        A0, t0 = k.st[-1]; k.m.add(e[0], (PP @ A.T + np.asarray(pos, float)) @ A0.T + t0, NN @ rot(yaw).T @ A0.T, UU, II)
def castle():
    k = K(); st = M('stone', (.35, .33, .3)); pts = [(-38, 26), (-6, 34), (34, 26), (42, -8), (18, -32), (-30, -28)]
    for i, (x, z) in enumerate(pts): merge(k, tower(18 + (i % 3) * 3, 4.6), (x, 0, z))
    for i in range(6):
        a, b = np.array(pts[i]), np.array(pts[(i + 1) % 6]); c = (a + b) / 2; L = np.linalg.norm(b - a); yaw = math.atan2(-(b - a)[1], (b - a)[0])
        with k.at((c[0], -2, c[1]), yaw):
            k.poly(st, arch_poly(L, 15, 6, 9, top=crenel(L, 15, int(L / 3), 1.1)) if i == 1 else [(-L / 2, 0), (L / 2, 0)] + crenel(L, 15, int(L / 3), 1.1), -1.3, 1.3)
            k.box(st, (0, 13, 1.8), (L, .5, 2.4))
    with k.at((0, 0, -4)):   # донжон и дворец
        for f in range(1):
            for yaw, c, w in ((0, (0, 0, 9), 22), (math.pi / 2, (11, 0, 0), 18), (math.pi, (0, 0, -9), 22), (-math.pi / 2, (-11, 0, 0), 18)):
                k.wall(st, w, 25, c, yaw, .8, [(x, y, 1.4, 3) for y in (6, 12, 18) for x in np.linspace(-w / 2 + 3, w / 2 - 3, 4)], frame((.3, .28, .25)), GLOWWIN(.5), st)
        k.gable(M('slate', (.075, .09, .12)), 22, 18, 25, 11, .8, .3, st)
        for x in (-11, 11): merge(k, tower(32, 3.4), (x, 0, 9)); merge(k, tower(29, 2.8), (x, 0, -9))
    merge(k, tower(44, 5), (0, 0, -16)); return k
def castle_gate(E, h=8.6):
    k = K(); st = M('stone', (.35, .33, .3)); W = 2 * E + 3
    k.poly(st, arch_poly(W + 6, 15, 2 * E, h + 1.2, 20, crenel(W + 6, 15, 11, 1.1)), -3, 3)
    k.box(M('board', DARKW), (0, 12.2, 3.25), (W * .5, .3, .5))
    for s in (-1, 1): merge(k, tower(19, 4.4), (s * (E + 5.2), 0, 0))
    for s in (-1, 1):
        for x in (-E * .55, E * .55): k.raw(P('banner', (.42, .02, .03), .85, double=True), [[x - 1.1, 14.4, s * 3.1], [x + 1.1, 14.4, s * 3.1], [x + 1.1, 10.7, s * 3.2], [x, 9.9, s * 3.2], [x - 1.1, 10.7, s * 3.2]], [0, 2, 1, 0, 3, 2, 0, 4, 3])
    return k
def stone_bridge(E, arches=3, h=11, col=(.42, .38, .31), kind='stone'):
    """Виадук поперёк дороги: большая арка над полотном и меньшие по бокам"""
    k = K(); st = M(kind, col); ow = 2 * E + 1; a = arch_poly(ow + 5, h + 4, ow, h, 22); k.poly(st, a, -2.4, 2.4)
    x = (ow + 5) / 2
    for i in range(arches):
        w = 10
        for s in (-1, 1):
            with k.at((s * (x + w / 2), 0, 0)): k.poly(st, [(p[0], p[1] - (9 if p[1] == 0 else 0)) for p in arch_poly(w, h + 4, 7, h, 14)], -2.4, 2.4)
        x += w
    k.box(st, (0, h + 4.1, 0), (2 * x + .6, .5, 5.8))
    for z in (-2.6, 2.6): k.box(st, (0, h + 4.9, z), (2 * x, 1.2, .5))
    for i in range(int(x / 5) * 2 + 1):
        for z in (-2.65, 2.65): k.box(st, (-x + i * 5, h + 5, z), (.8, 1.7, .75))
    return k
def pyramid(b=130, h=84, n=46, cap=True):
    k = K(); st = M('sand', (.6, .36, .15), tile=6)
    for i in range(n): f = 1 - i / n; k.box(st, (0, h * (i + .5) / n, 0), (b * f, h / n + .02, b * f))
    if cap: k.pyr(P('gold', (.75, .5, .15), .35, .9), b * .1, b * .1, h * .9, h * .13, .1)
    return k
def obelisk():
    k = K(); st = M('sand', (.6, .36, .15)); k.box(st, (0, .7, 0), (4, 1.6, 4)); k.box(st, (0, 1.8, 0), (3, .8, 3)); k.lathe(st, [(1.45, 2.1), (.95, 17)], seg=4, flat=True); k.lathe(P('gold', (.75, .5, .15), .35, .9), [(.97, 17), (.02, 18.8)], seg=4, flat=True); return k
def column(broken=0.0, h=11):
    k = K(); st = M('sand', (.6, .36, .15)); hh = h * (1 - broken); k.box(st, (0, .3, 0), (2.8, .9, 2.8))
    k.lathe(st, [(1.15, .7), (1.2, 1.2), (.95, 1.5), (1.02, hh * .5), (.9, hh)], seg=18, vary=lambda v, n: np.cos(np.arctan2(v[:, 2], v[:, 0]) * 14) * .035 - (fbm(v, 1.2, 3) > .72) * .08)
    if not broken: k.lathe(st, [(.9, h), (1.6, h + 1.3), (1.65, h + 1.6), (.02, h + 1.6)], seg=18); k.box(st, (0, h + 1.9, 0), (2.6, .7, 2.6))
    else: k.rock(st, (0, hh, 0), (.92, .5, .92), 4, 12); k.rock(st, (2.4, .3, 1.2), (1, .7, .9), 9, 12)
    return k
def pylon_gate(E):
    k = K(); st = M('sand', (.6, .36, .15)); c = P('paint', (.05, .16, .3), .8); r = P('paint', (.4, .06, .03), .8)
    for s in (-1, 1):
        x0 = s * (E + .4); pts = [(x0, 0), (x0 + s * 12, 0), (x0 + s * 10.4, 19), (x0 + s * .0, 19)]; k.poly(st, pts if s > 0 else pts[::-1], -3.4, 3.4); xc = x0 + s * 5.6
        k.box(st, (xc, 19.5, 0), (12.2, 1.1, 8)); k.box(c, (xc, 18.4, 0), (10.6, .5, 7.1))
        for z in (-1, 1):
            for j in (-1, 1): k.box(M('board', MIDW), (xc + j * 3, 14, z * 4), (.35, 20, .35)); k.raw(P('flag2', (.55, .08, .04), .8, double=True), [[xc + j * 3, 23.6, z * 4], [xc + j * 3 + 2.6, 23.2, z * 4.2], [xc + j * 3, 21.8, z * 4]], [0, 1, 2])
            for y in (4, 8, 12):   # рельефы
                for j in (-2.6, 0, 2.6): k.box(r if (y / 4 + j) % 2 > 1 else c, (xc + j, y + .5, z * 3.42), (1.5, 2.4, .12))
    k.box(st, (0, 12.4, 0), (2 * E + 2, 3.6, 5.4)); k.box(st, (0, 14.7, 0), (2 * E + 3, 1.0, 6.8))
    g = P('gold', (.75, .5, .15), .35, .9)
    for z in (-1, 1):
        with k.at((0, 12.5, z * 2.8), 0, math.pi / 2 * z): k.lathe(g, [(1.25, 0), (1.1, .3), (.02, .4)], seg=20)
        for s in (-1, 1): k.raw(g, [[s * 1.1, 13.2, z * 2.85], [s * 7, 13.4, z * 2.85], [s * 5.4, 12.2, z * 2.85], [s * 1.1, 12, z * 2.85]], [0, 1, 2, 0, 2, 3, 2, 1, 0, 3, 2, 0])
    return k
def tent(v):
    k = K(); c = P('cloth', ((.5, .07, .04), (.62, .5, .3), (.06, .16, .28))[v], .95, double=True); c2 = P('cloth', (.7, .62, .48), .95, double=True); w = M('board', MIDW); n = 8
    for i in range(n):
        a, b = i / n * 2 * math.pi, (i + 1) / n * 2 * math.pi; f = lambda r, y, q: [r * math.cos(q), y, r * math.sin(q)]; m = c if i % 2 else c2
        k.raw(m, [f(4, 2.2, a), f(4, 2.2, b), f(1.6, 3.6, b), f(1.6, 3.6, a)], [0, 2, 1, 0, 3, 2]); k.raw(m, [f(1.6, 3.6, a), f(1.6, 3.6, b), [0, 5.2, 0]], [0, 2, 1])
        if i not in (1, 2): k.raw(m, [f(4, 0, a), f(4, 0, b), f(4, 2.2, b), f(4, 2.2, a)], [0, 2, 1, 0, 3, 2])
        k.box(w, (4 * math.cos(a), 1.1, 4 * math.sin(a)), (.1, 2.3, .1)); k.beam(P('rope', (.3, .25, .16), .9), f(4, 2.2, a), f(6, 0, a), .03)
    k.box(w, (0, 2.8, 0), (.14, 5.6, .14)); k.box(P('rug', (.3, .04, .03), .95), (0, .03, 5.2), (3, .05, 4)); return k
def maya():
    k = K(); st = M('stone', (.27, .27, .2), tile=5); ms = M('stone', (.13, .17, .07), tile=5); b, n, th = 62, 9, 4.0
    for i in range(n): w = b * (1 - i / n * .74); k.box(st, (0, i * th + th / 2 - .3, 0), (w, th, w)); k.box(ms, (0, (i + 1) * th - .28, 0), (w + .7, .5, w + .7))
    H = n * th
    for yaw in range(4):
        with k.at((0, 0, 0), yaw * math.pi / 2):
            m = 44
            for i in range(m): y = H * (i + .5) / m; z = b / 2 + 5.5 - (b * .37 + 5.5) * i / m; k.box(st, (0, y / 2, z), (9, y, (b * .37 + 5.5) / m + .02))
            for s in (-1, 1): k.beam(ms, (s * 5.2, .5, b / 2 + 6), (s * 5.2, H + .5, b / 2 * .27 + .2), 1.4)
    with k.at((0, H - .3, 0)):
        for s in range(4):
            with k.at((0, 0, 0), s * math.pi / 2): k.wall(st, 13, 6, (0, 0, 6.5), 0, 1.4, [(-3.4, 0, 1.8, 3.6, 'open'), (0, 0, 1.8, 3.6, 'open'), (3.4, 0, 1.8, 3.6, 'open')])
        k.box(ms, (0, 6.4, 0), (14.6, 1, 14.6)); k.box(st, (0, 8.5, 0), (9, 3.6, 5)); k.box(ms, (0, 10.6, 0), (9.8, .7, 5.6))
        k.box(P('fire', (1, .35, .06), .8, 0, 7), (0, 1.2, 0), (2, 1.6, 2))
    return k
def jungle_gate(E):
    k = K(); st = M('stone', (.27, .28, .2)); ms = M('stone', (.12, .17, .06)); rng = np.random.default_rng(5)
    for s in (-1, 1):
        for i in range(6): w = 6.4 - i * .35; k.box(st if i % 2 else ms, (s * (E + 3.5) + rng.normal(0, .07), i * 1.9 + .95, rng.normal(0, .07)), (w, 1.88, w - .4), yaw=rng.normal(0, .02))
    # змей-перемычка
    x = np.linspace(-E - 7, E + 7, 26); pts = np.c_[x, 12.2 + 1.2 * np.cos(x / (E + 7) * math.pi / 2) + .35 * np.sin(x * .9), .5 * np.sin(x * .55)]
    k.box(st, (0, 11.6, 0), (2 * E + 13, 1.6, 4.6)); k.tube(ms, pts, 1.25, 14, vary=lambda v, n: .1 * np.sin(v[:, 0] * 5) * np.cos(v[:, 2] * 5) + (fbm(v, 1.5, 3) - .5) * .3)
    for s in (-1, 1):   # головы
        with k.at((s * (E + 7.6), 12.4, .4), s * .5):
            k.rock(st, (0, 0, .6), (1.9, 1.7, 2.4), 3, 18, .12)
            for q in (-.8, .8): k.lathe(P('fire', (1, .35, .06), .8, 0, 5), [(.02, -.3), (.34, 0), (.02, .3)], (q, .6, 2.4), 10)
            for q in (-.7, -.2, .3, .8): k.lathe(P('tooth', (.6, .57, .45), .6), [(.18, 0), (.02, -.8)], (q, -.9, 2.5), 6)
    for i in range(34):   # лианы
        a = rng.uniform(-E, E); l = rng.uniform(1, 3.4); z = rng.choice([-1, 1]) * 2.35; k.tube(P('vine', (.05, .13, .025), .9), [(a, 11, z), (a + .1, 11 - l / 2, z), (a, 11 - l, z)], .06, 5)
        for j in range(int(l * 3)): k.box(P('leafv', (.06, .2, .03), .8, double=True), (a + rng.normal(0, .15), 10.8 - j / 3, z), (.45, .05, .3), rng.uniform(0, 6), .6, .3)
    return k
def ruin_wall(v, sand=False):
    k = K(); rng = np.random.default_rng(v + 40); st = M('stone', (.27, .27, .2)) if not sand else M('sand', (.6, .36, .15)); ms = M('stone', (.13, .17, .07)) if not sand else M('sand', (.42, .29, .16)); n = 7
    for i in range(n):
        for j in range(int(rng.integers(1, 5 if v else 4))): k.box(ms if rng.random() < .35 else st, ((i - n / 2) * 1.62 + (j % 2) * .5 + rng.normal(0, .05), j * 1.02 + .4, rng.normal(0, .08)), (1.6, 1.0, 1.3), rng.normal(0, .05), rng.normal(0, .02), rng.normal(0, .02))
    for i in range(6): k.rock(ms if i % 2 else st, (rng.uniform(-6, 6), .2, rng.uniform(1, 4)), rng.uniform(.4, 1, 3), i, 10, .3)
    return k
def torch():
    k = K(); st = M('stone', (.25, .25, .19)); k.box(st, (0, 1, 0), (1.2, 2.2, 1.2)); k.box(st, (0, 2.2, 0), (1.6, .3, 1.6)); k.lathe(steel((.1, .08, .06)), [(.3, 2.3), (.75, 2.9), (.7, 2.95), (.02, 2.7)], seg=12)
    for i, (r, h, c) in enumerate(((.5, 1.0, (1, .22, .03)), (.32, 1.4, (1, .5, .1)))): k.lathe(P('fire', c, .9, 0, 9), [(r, 2.8), (r * .75, 2.8 + h * .5), (.02, 2.8 + h)], seg=7, vary=lambda v, n: fbm(v, 3, 2) * .2)
    return k

# ---------------- скалы и лёд
def rock_arch(E, kind='redrock', col=None, seed=1, thick=5.0, h=13, ice=False):
    k = K(); m = P('ice', (.42, .68, .82), .14, 0, .06) if ice else M(kind, col); R = E + thick * 1.05; a = np.linspace(math.pi + .12, -.12, 40); m.tile = m.tile if not ice else 1
    asym = .25; Pt = np.c_[R * np.cos(a) * (1 + .1 * np.sin(a)), np.maximum(np.sin(a), -.2) ** 1 * (h + thick * .4) - 1.5, np.sin(a * 2 + seed) * 2.2]
    rr = thick * (1.0 + .75 * np.abs(np.cos(a)) ** 3) * (.92 + .2 * np.sin(a * 5 + seed))
    k.tube(m, Pt, rr, 30, False, lambda v, n: (fbm(v, .16, 5, seed) - .5) * thick * (1.0 if not ice else .7) + (np.abs(np.sin(v[:, 1] * 1.1 + fbm(v, .1, 2) * 5)) * .5 if not ice else 0))
    if ice:   # сосульки и снежная шапка
        rng = np.random.default_rng(seed); sn = M('snow')
        for i in range(60): t = rng.uniform(.3, math.pi - .3); x = R * math.cos(t); y = math.sin(t) * (h + thick * .4) - 1.5 - thick * .75; l = rng.uniform(.6, 2.6); k.lathe(m, [(.02, y - l), (.2, y), (.28, y + 1.6)], (x, 0, rng.uniform(-2.5, 2.5)), 6)
        t = np.linspace(2.45, .69, 26); w = np.clip(np.sin((t - .69) / 1.76 * math.pi), 0, 1) ** .4   # сплошной снежный вал по гребню
        k.tube(sn, np.c_[R * np.cos(t) * (1 + .1 * np.sin(t)), np.sin(t) * (h + thick * .4) - 1.5 + thick * .62, np.sin(t * 2 + seed) * 2.2], np.maximum(thick * .52 * w, .05), 18, False, lambda v, n: (fbm(v, .3, 4, seed + 3) - .5) * 1.3)
    return k
def hoodoo(v):
    k = K(); m = M('redrock', ((.4, .14, .06), (.46, .19, .09), (.36, .12, .06))[v]); h = (16, 24, 11)[v]; r = (2.6, 3.6, 2.2)[v]; y = np.linspace(-2, h, 34)
    prof = np.c_[r * (1.7 - 1.0 * np.clip(y / h, 0, 1) ** .4 + .28 * np.sin(y * 1.5 + v) * np.clip(y / h, .2, 1)), y]; k.lathe(m, prof, seg=26, vary=lambda q, n: (fbm(q, .35, 4, v) - .5) * r * .9)
    k.rock(m, (.4, h + 1.0, .2), (r * 1.35, r * .75, r * 1.2), v, 20, .22); return k
def mesa(v):
    k = K(); m = M('redrock', ((.42, .15, .065), (.45, .18, .08))[v], tile=48); R, H = ((55, 88), (34, 120))[v]; pr = [(R * 1.75, -12), (R * 1.35, H * .16), (R * 1.08, H * .3)] + [(R * (1.0 - .03 * i + (0, .05, .02, .07, 0, .03, .06, .01, .05, .02, .04)[i]), H * (.32 + .066 * i)) for i in range(11)] + [(R * .6, H * 1.0), (.5, H * 1.01)]
    q = np.array(pr); y = np.interp(np.linspace(0, len(q) - 1, 60), np.arange(len(q)), q[:, 0]); z = np.interp(np.linspace(0, len(q) - 1, 60), np.arange(len(q)), q[:, 1])
    k.lathe(m, np.c_[y, z], seg=72, vary=lambda p, n: (fbm(p * [1, .25, 1], .06, 5, v) - .5) * R * .62 * np.clip(1 - (p[:, 1] - H * .97) / 3, 0, 1)); return k
def ice_spikes(v):
    k = K(); rng = np.random.default_rng(v + 7); m = P('ice', (.38, .66, .84), .1, 0, .08); n = (7, 11, 5)[v]
    for i in range(n):
        h = rng.uniform(3, 9) * (1.6 if v == 1 else 1); r = h * rng.uniform(.13, .2); a = rng.uniform(0, 6.28); d = rng.uniform(0, 1) * n * .35
        with k.at((d * math.cos(a), -.5, d * math.sin(a)), rng.uniform(0, 6), rng.uniform(-.45, .45), rng.uniform(-.45, .45)): k.lathe(m, [(r, 0), (r * .92, h * .72), (.02, h)], seg=6, flat=True)
    for i in range(5): k.rock(M('snow'), (rng.normal(0, 2), -.1, rng.normal(0, 2)), (2.2, .8, 2), i, 12, .2)
    return k

# ---------------- дикий запад, рельсы
def west(v):
    k = K(); name = ('SALOON', 'BANK', 'HOTEL', 'GENERAL STORE', 'SHERIFF', 'BLACKSMITH')[v]; w = (11, 8, 12, 9, 7, 9)[v]; d = 11; h = (6.4, 5.2, 7, 5, 4.4, 4.8)[v]
    c = ((.32, .12, .06), (.38, .33, .25), (.2, .26, .24), (.42, .28, .12), (.25, .2, .15), (.18, .14, .11))[v]; wl = M('plank', c); t = M('plank', tuple(min(.8, x * 2.1) for x in c)); fr = frame((.5, .44, .34)); two = h > 6; r = np.random.default_rng(v)
    n = int(w / 2.6); fl = [(x, .9, 1.3, 1.6) for x in np.linspace(-w / 2 + 1.5, w / 2 - 1.5, n) if abs(x) > 1.2] + [(0, .3, 1.8, 2.3, 'door')]; up = [(x, 4.1, 1.0, 1.5) for x in np.linspace(-w / 2 + 1.5, w / 2 - 1.5, n)] if two else []
    k.wall(wl, w, h, (0, 0, d / 2), 0, .2, fl + up, fr, GLASS(), t, None, GLOWWIN(1.2), r)
    for s in (-1, 1): k.wall(wl, d, h, (s * w / 2, 0, 0), s * math.pi / 2, .2, [(x, 1, .9, 1.3) for x in (-3, 0, 3)], fr, GLASS(), t)
    k.wall(wl, w, h, (0, 0, -d / 2), math.pi, .2); k.gable(M('iron', (.25, .15, .1)), w, d, h, 1.6, .3, .1, wl)
    f = h + (2.2 if v % 2 else 2.8); shape = [(-w / 2 - .2, h - .4), (w / 2 + .2, h - .4), (w / 2 + .2, f - .8), (w * .32, f - .8), (w * .24, f + .5), (-w * .24, f + .5), (-w * .32, f - .8), (-w / 2 - .2, f - .8)]; k.poly(wl, shape, d / 2 - .1, d / 2 + .12)
    for a, b in zip(shape[2:], shape[3:]): k.beam(t, (*a, d / 2 + .1), (*b, d / 2 + .1), .4, .25)
    sign(k, name, (0, h + .9, d / 2 + .25), w * .74, 1.3, (235, 205, 140), (52, 24, 12), back=False, border=(150, 110, 60))
    b = M('plank', (.27, .22, .17)); k.box(b, (0, .12, d / 2 + 1.5), (w + .4, .3, 3), turn=True)
    y = 3.1; k.box(M('iron', (.22, .13, .09)), (0, y + .25, d / 2 + 1.5), (w + .6, .1, 3.2), pitch=.14)
    for x in np.linspace(-w / 2 + .1, w / 2 - .1, 4): k.box(b, (x, 1.6, d / 2 + 2.8), (.17, 3, .17)); k.beam(b, (x, 2.4, d / 2 + 2.8), (x + (.7 if x < 0 else -.7), 3, d / 2 + 2.8), .1)
    if two: k.rail(b, (-w / 2, y + .3, d / 2 + 2.8), (w / 2, y + .3, d / 2 + 2.8), .9, .8)
    k.rail(b, (-w / 2, 0, d / 2 + 4), (-w / 2 + 2.6, 0, d / 2 + 4), 1, 2.6, .12, 0); return k
def water_tower():
    k = K(); w = M('plank', (.3, .21, .13)); st = M('board', MIDW)
    for x in (-1, 1):
        for z in (-1, 1): k.beam(st, (x * 2.8, 0, z * 2.8), (x * 2, 9, z * 2), .35)
    for y in (3, 6):
        q = 2.8 - y / 9 * .8
        for s in (-1, 1): k.beam(st, (-q, y, s * q), (q, y, s * q), .2); k.beam(st, (s * q, y, -q), (s * q, y, q), .2); k.beam(st, (-q, y - 3 + .2, s * (q + .2)), (q, y, s * q), .12); k.beam(st, (s * (q + .2), y - 2.8, -q), (s * q, y, q), .12)
    k.lathe(st, [(.02, 9), (3.5, 9), (3.5, 9.3), (.02, 9.3)], seg=16); k.lathe(w, [(3, 9.3), (2.85, 14)], seg=22)
    for y in (9.8, 11, 12.2, 13.4): k.lathe(steel((.2, .13, .09)), [(3.02 - (y - 9.3) * .03, y), (3.07 - (y - 9.3) * .03, y + .06), (3.02 - (y - 9.3) * .03, y + .12)], seg=22)
    k.lathe(M('iron', (.24, .13, .08)), [(3.4, 14), (.02, 16)], seg=16); k.tube(steel((.2, .13, .09)), [(0, 9, 2.8), (0, 8, 4.4), (0, 6, 5)], .25, 8); return k
def windpump():
    k = K(); s = steel((.3, .27, .24))
    for x in (-1, 1):
        for z in (-1, 1): k.beam(s, (x * 1.5, 0, z * 1.5), (x * .2, 11, z * .2), .1)
    for y in (2, 4.5, 7): q = 1.5 - y / 11 * 1.3; [(k.beam(s, (-q, y, e * q), (q, y, e * q), .07), k.beam(s, (e * q, y, -q), (e * q, y, q), .07), k.beam(s, (-q, y, e * q), (q * .75, y + 2.3, e * q * .75), .05)) for e in (-1, 1)]
    k.box(s, (0, 11.2, -.3), (.4, .4, 1.6)); k.raw(P('vane', (.45, .06, .04), .5, .3, double=True), [[0, 11.7, -1.2], [0, 11.9, -3.4], [0, 10.5, -3.4], [0, 10.8, -1.2]], [0, 1, 2, 0, 2, 3]); return k
def pump_rotor():
    k = K(); s = P('blade', (.5, .5, .48), .4, .8, double=True)
    for i in range(18):
        with k.at((0, 0, 0), 0, 0, i / 18 * 2 * math.pi): k.raw(s, [[-.06, .4, 0], [.1, .4, .06], [.3, 1.9, .16], [-.2, 1.9, -.05]], [0, 1, 2, 0, 2, 3])
    k.lathe(s, [(.3, -.1), (.3, .1)], seg=10); return k
def loco():
    k = K(); b = P('black', (.02, .02, .022), .4, .6); r = P('locored', (.4, .03, .02), .4, .2); br = P('brass', (.7, .45, .12), .25, 1)
    with k.at((0, 2.1, 0), 0, math.pi / 2): k.lathe(b, [(.02, -.8), (.95, -.8), (.95, 5), (.8, 5.2), (.02, 5.25)], seg=20); [k.lathe(br, [(.96, y), (1.0, y + .05), (.96, y + .1)], seg=20) for y in (.3, 1.8, 3.3, 4.7)]
    k.box(r, (0, 1.05, .6), (2.1, .35, 9.6)); k.box(r, (0, 2.6, -2.6), (2.5, 2.8, 2.6)); k.box(b, (0, 4.15, -2.6), (3, .18, 3.4)); k.box(GLASS(), (0, 3.0, -2.6), (2.54, .9, 1.4))
    k.lathe(b, [(.25, 3), (.28, 4.1), (.62, 4.8), (.5, 5.0), (.3, 4.9)], (0, 0, 4.2), 14); [k.lathe(br, [(.4, 3), (.42, 3.4), (.02, 3.75)], (0, 0, z), 12) for z in (.8, 2.4)]
    k.box(P('lampl', (1, .8, .5), .4, 0, 6), (0, 3.4, 5.0), (.5, .5, .4)); k.poly(r, [(-1.2, .1), (1.2, .1), (.7, 1.1), (-.7, 1.1)], 5.2, 6.2)
    for z, R in ((-1.6, .85), (.4, .85), (2.6, .5), (4, .5)):
        for s in (-1, 1):
            with k.at((s * 1.0, R, z), 0, 0, math.pi / 2): k.lathe(r, [(.02, -.08), (R, -.08), (R, .08), (.02, .08)], seg=18)
    for s in (-1, 1): k.beam(br, (s * 1.15, .8, -1.6), (s * 1.15, .8, 3.4), .12)
    return k
def wagon(v=0):
    k = K(); w = M('plank', ((.28, .06, .04), (.1, .16, .1))[v]); b = P('black', (.02, .02, .022), .4, .6); k.box(b, (0, 1, 0), (2.3, .35, 9.4)); k.box(w, (0, 2.6, 0), (2.7, 2.8, 9.2))
    k.box(b, (0, 4.1, 0), (3, .2, 9.6)); [k.box(GLOWWIN(1.4), (0, 2.95, z), (2.74, .8, .9)) for z in (-3.4, -1.7, 0, 1.7, 3.4)]
    for z in (-3.3, -2.2, 2.2, 3.3):
        for s in (-1, 1):
            with k.at((s * 1.0, .5, z), 0, 0, math.pi / 2): k.lathe(b, [(.02, -.08), (.5, -.08), (.5, .08), (.02, .08)], seg=14)
    return k

# ---------------- лес
def watchtower():
    k = K(); w = M('board', (.17, .09, .045)); H = 16
    for x in (-1, 1):
        for z in (-1, 1): k.beam(w, (x * 3.2, 0, z * 3.2), (x * 2.2, H, z * 2.2), .4)
    for i in range(4):
        y0, y1 = i * 4, i * 4 + 4; q0, q1 = 3.2 - y0 / H, 3.2 - y1 / H
        for s in (-1, 1): k.beam(w, (-q0, y0 + .2, s * q0), (q1, y1, s * q1), .18); k.beam(w, (s * q0, y0 + .2, q0), (s * q1, y1, -q1), .18); k.beam(w, (-q1, y1, s * q1), (q1, y1, s * q1), .24); k.beam(w, (s * q1, y1, -q1), (s * q1, y1, q1), .24)
        k.beam(w, (-1.6, y0, 1.2 - 2.4 * (i % 2)), (1.6, y1, 1.2 - 2.4 * (i % 2)), .9, .12)
    k.box(w, (0, H + .1, 0), (7.6, .25, 7.6)); [k.rail(w, a, b, 1, 1) for a, b in (((-3.7, H, 3.7), (3.7, H, 3.7)), ((3.7, H, 3.7), (3.7, H, -3.7)), ((3.7, H, -3.7), (-3.7, H, -3.7)), ((-3.7, H, -3.7), (-3.7, H, 3.7)))]
    for s in range(4):
        with k.at((0, H + .2, 0), s * math.pi / 2): k.wall(w, 5, 2.7, (0, 0, 2.5), 0, .15, [(-1.2, .9, 2, 1.4), (1.2, .9, 2, 1.4)], frame((.4, .35, .26)), GLASS(), w, None, GLOWWIN(1.6), np.random.default_rng(s))
    k.pyr(M('iron', (.1, .2, .12)), 5, 5, H + 2.9, 2.2, 1.3); k.box(steel(), (0, H + 6.5, 0), (.08, 3.4, .08)); return k
def logpile():
    k = K(); m = M('board', (.2, .115, .06)); e = P('logend', (.5, .33, .17), .9); rng = np.random.default_rng(2)
    for j in range(5):
        for i in range(9 - j):
            r = .36 + rng.normal(0, .03); x = (i - (8 - j) / 2) * .76; y = .36 + j * .64; L = 6 + rng.normal(0, .15)
            with k.at((x, y, rng.normal(0, .12)), 0, math.pi / 2): k.tube(m, [(0, -L / 2, 0), (0, L / 2, 0)], r, 10, False); k.lathe(e, [(.02, L / 2), (r, L / 2)][::-1], seg=10); k.lathe(e, [(.02, -L / 2), (r, -L / 2)], seg=10)
    for x in (-3.4, 3.4): k.box(m, (x, 1.3, 2), (.2, 2.8, .2)); k.box(m, (x, 1.3, -2), (.2, 2.8, .2))
    return k
def totem(v):
    k = K(); cs = ((.4, .05, .03), (.04, .16, .2), (.5, .4, .12), (.05, .05, .05), (.55, .5, .42)); w = M('board', (.22, .12, .06)); y = 0; rng = np.random.default_rng(v); k.cyl(w, (0, -1, 0), .95, 11.5, 14)
    for i in range(4):
        c = P('totem', cs[(i + v) % 5], .75); d = P('totem', cs[(i + v + 2) % 5], .75); y = i * 2.5 + .2; k.lathe(w, [(1.02, y), (1.12, y + 1.2), (1.02, y + 2.3)], seg=14); k.lathe(c, [(1.05, y + 2.25), (1.15, y + 2.4), (1.05, y + 2.55)], seg=14)
        for s in (-1, 1): k.box(P('totem', (.3, .26, .18), .8), (s * .45, y + 1.65, 1.0), (.55, .3, .16), roll=s * .2); k.box(P('totem', cs[3], .7), (s * .45, y + 1.65, 1.06), (.26, .2, .12)); k.box(d, (s * .45, y + 2.03, 1.05), (.66, .13, .2), roll=-s * .25)
        if i % 2: k.lathe(P('totem', cs[2], .7), [(.02, 0), (.25, .1), (.02, 1)], (0, 0, 0), 6) if 0 else k.beam(P('totem', cs[2], .7), (0, y + 1.25, .9), (0, y + .95, 2.0), .42, .36)
        else: k.box(d, (0, y + .75, 1.02), (1.1, .42, .3)); [k.box(P('totem', cs[4], .7), (q, y + .8, 1.19), (.12, .24, .05)) for q in (-.4, -.15, .15, .4)]
    for s in (-1, 1): k.poly(P('totem', cs[(v + 1) % 5], .75), [(s * .8, 8.6), (s * 4, 9.4), (s * 3.6, 8.3), (s * .8, 7.6)][:: 1 if s < 0 else 1][::-1 if s > 0 else 1], -.12, .12)
    return k
def timber_gate(E, text='ЗАПОВЕДНИК', col=MIDW):
    k = K(); w = M('board', col); st = M('stone', (.3, .28, .25))
    for s in (-1, 1):
        for z in (-1.4, 1.4): k.cyl(w, (s * (E + 1.2), 0, z), .5, 11.5, 12); k.beam(w, (s * (E + 1.2), 6.5, z), (s * (E - 2.4), 10.2, z), .4)
        k.lathe(st, [(2.6, -1), (2.3, 1.4), (1.9, 1.8), (.02, 1.8)], (s * (E + 1.2), 0, 0), 12)
    for z in (-1.4, 1.4): k.beam(w, (-E - 3, 10.4, z), (E + 3, 10.4, z), .7)
    k.gable(M('slate', (.07, .085, .055)), 2 * E + 6, 3.6, 11.2, 1.7, .7, .2, w); sign(k, text, (0, 9.35, 0), min(2 * E * .7, 14), 1.7, (240, 214, 150), (46, 28, 14), border=(150, 110, 60))
    for x in np.linspace(-E, E, 9): k.beam(w, (x, 10.4, -1.4), (x, 11.6, 1.4), .2)
    return k
# модули галерей над дорогой: длина 10 м, ставятся подряд по изгибу дороги
def covered_mod(E):
    k = K(); w = M('plank', (.33, .04, .025)); b = M('board', DARKW); H = 7.6; X = E + .5
    for s in (-1, 1):
        for z in (-5, 0): k.box(b, (s * X, H / 2 - .5, z), (.5, H + 1, .5))
        k.beam(b, (s * X, .5, -5), (s * X, H - .4, 0), .32); k.beam(b, (s * X, H - .4, 0), (s * X, .5, 5), .32); k.beam(b, (s * X, H, -5), (s * X, H, 5.05), .5)
        k.box(w, (s * (X + .35), .9, 0), (.14, 3.6, 10.04)); k.box(w, (s * (X + .35), H - .4, 0), (.14, 1.9, 10.04))
    for z in (-5, -1.66, 1.66): k.beam(b, (-X, H, z), (X, H, z), .36); k.beam(b, (-X, H, z), (0, H + 4.1, z), .3); k.beam(b, (X, H, z), (0, H + 4.1, z), .3); k.beam(b, (-X + 2.6, H + .1, z), (0, H + 4, z), .2); k.beam(b, (X - 2.6, H + .1, z), (0, H + 4, z), .2)
    with k.at((0, 0, 0), math.pi / 2): k.gable(M('iron', (.17, .15, .14)), 10.06, 2 * X + .6, H + .1, 4.2, 0.02, .15)
    k.box(P('lamp', (1, .72, .4), .5, 0, 9), (0, H - .3, 0), (.5, .35, .5)); return k
def covered_end(E):
    k = K(); X = E + .9; H = 7.6; w = M('plank', (.33, .04, .025)); t = frame(); pts = [(-X, 0), (-E + .2, 0), (-E + .2, 5.4), (-E + 2.4, 7.4), (E - 2.4, 7.4), (E - .2, 5.4), (E - .2, 0), (X, 0), (X + .5, H), (0, H + 5), (-X - .5, H)]
    k.poly(w, pts, -.15, .15); [k.beam(t, (*a, .2), (*b, .2), .35, .12) for a, b in zip(pts[1:6], pts[2:7])]; [k.beam(t, (*a, .2), (*b, .2), .4, .12) for a, b in zip(pts[8:10], pts[9:11])]; sign(k, '1897', (0, 10.0, .25), 4.4, 1.3, (230, 225, 210), (70, 12, 8), back=False); return k
def snowshed_mod(E, col=(.36, .36, .35), snow=True):
    k = K(); c = M('plaster', col); X = E + .8; H = 7.8
    k.box(c, (-X - .4, H / 2 - 1, 0), (.9, H + 2, 10.04)); k.box(c, (0, H + .5, 0), (2 * X + 3.4, .9, 10.04), roll=-.05)
    for z in (-2.5, 2.5): k.box(c, (X + .2, H / 2 - 1, z), (1, H + 2, 1.1)); k.box(c, (0, H - .15, z), (2 * X + 1, .6, .8), roll=-.05)
    k.box(c, (X + .2, .3, 0), (.7, 1.8, 10.04)); k.box(P('strip', (1, .85, .62), .5, 0, 7), (-X + 1.6, H - .3, 0), (.3, .14, 3.6))
    if snow: k.box(M('snow'), (0, H + 1.15, 0), (2 * X + 3, .5, 10.04), roll=-.05)
    k.box(P('stripe', (.6, .42, .04), .7), (-X + .08, 1.1, 0), (.05, .35, 10.04)); return k

# ---------------- горы, лёд, море
def pylon():
    k = K(); s = steel((.32, .34, .36)); H = 26; k.box(M('plaster', (.4, .4, .4)), (0, -.5, 0), (5, 3, 5))
    for x in (-1, 1):
        for z in (-1, 1): k.beam(s, (x * 1.7, 0, z * 1.7), (x * .5, H, z * .5), .22)
    for i in range(9):
        a, b = i * H / 9, (i + 1) * H / 9; p, q = 1.7 - a / H * 1.2, 1.7 - b / H * 1.2
        for e in (-1, 1): k.beam(s, (-p, a, e * p), (q, b, e * q), .1); k.beam(s, (e * p, a, p), (e * q, b, -q), .1); k.beam(s, (-q, b, e * q), (q, b, e * q), .1); k.beam(s, (e * q, b, -q), (e * q, b, q), .1)
    k.box(s, (0, H + .3, 0), (8.6, .5, .6)); [k.box(P('pylonr', (.5, .04, .03), .5, .3), (e * 4, H + .5, 0), (.5, .5, 3.4)) for e in (-1, 1)]; return k
def gondola(v=0):
    k = K(); c = P('gond', ((.5, .03, .03), (.65, .4, .03), (.03, .15, .4))[v], .25, .2); k.box(c, (0, -4.6, 0), (2.5, 1.1, 3.4)); k.box(GLASS(), (0, -3.5, 0), (2.4, 1.2, 3.3)); k.box(c, (0, -2.75, 0), (2.6, .35, 3.5)); [k.box(c, (x * 1.2, -3.5, z * 1.6), (.12, 1.4, .12)) for x in (-1, 1) for z in (-1, 1)]; k.box(steel(), (0, -1.3, 0), (.14, 2.7, .14)); k.box(steel(), (0, 0, 0), (.4, .3, 1.4)); return k
def lighthouse():
    k = K(); w = P('lhw', (.78, .77, .74), .55); r = P('lhr', (.5, .03, .03), .5); H = 30
    k.lathe(M('stone', (.35, .33, .3)), [(7, -3), (6.4, 2), (5.2, 2.2), (.02, 2.2)], seg=24)
    for i in range(6): y0, y1 = 2 + i * H / 6, 2 + (i + 1) * H / 6; k.lathe(r if i % 2 else w, [(3.9 - 1.6 * i / 6, y0), (3.9 - 1.6 * (i + 1) / 6, y1)], seg=28)
    y = H + 2; k.lathe(steel((.1, .1, .1)), [(2.2, y - .6), (3.7, y), (3.7, y + .2), (.02, y + .2)], seg=24)
    for i in range(18): a = i / 18 * 6.283; b = (i + 1) / 18 * 6.283; f = lambda q, h: (3.55 * math.cos(q), h, 3.55 * math.sin(q)); k.beam(steel((.1, .1, .1)), f(a, y + .2), f(a, y + 1.3), .07); k.beam(steel((.1, .1, .1)), f(a, y + 1.3), f(b, y + 1.3), .07)
    k.lathe(P('lampbig', (1, .85, .55), .3, 0, 10), [(.9, y + .2), (.9, y + 3)], seg=14); [k.box(steel((.1, .1, .1)), (1.9 * math.cos(a), y + 1.7, 1.9 * math.sin(a)), (.1, 3, .1)) for a in np.arange(8) * math.pi / 4]
    k.lathe(r, [(2.5, y + 3.2), (1.7, y + 4.6), (.3, y + 5.5), (.02, y + 6.6)], seg=20); k.lathe(r, [(.02, y + 3.15), (2.5, y + 3.2)], seg=20)
    for j, a in enumerate((0, 1.8, 3.4, 5)): k.box(GLASS(), ((3.35 - j * .3) * math.sin(a), 6 + j * 6, (3.35 - j * .3) * math.cos(a)), (.9, 1.5, .5), yaw=a)
    k.box(M('board', DARKW), (0, 3.5, 3.8), (1.3, 2.4, .4)); return k
def boat(v):
    """0 — рыбацкая, 1 — парусник, 2 — яхта"""
    k = K(); c = ((.1, .25, .4), (.75, .74, .7), (.8, .8, .8))[v]; L, W, H = ((6.5, 2.2, 1.3), (11, 3.2, 1.7), (19, 5, 2.6))[v]; m = P('hull', c, .3); n = 15; z = np.linspace(-1, 1, n); w = W / 2 * np.where(z > 0, 1 - z ** 2.4 * .98, 1 - (-z) ** 5 * .3); V = []; F = []
    for i in range(n): y = H * (.75 + .3 * max(z[i], 0) ** 2); V += [[-w[i], y, z[i] * L / 2 * 1.06 if z[i] > 0 else z[i] * L / 2], [-w[i] * .72, 0, z[i] * L / 2 * .94], [0, -H * .45, z[i] * L / 2 * .86], [w[i] * .72, 0, z[i] * L / 2 * .94], [w[i], y, z[i] * L / 2 * 1.06 if z[i] > 0 else z[i] * L / 2]]
    for i in range(n - 1):
        for j in range(4): a = i * 5 + j; F += [(a, a + 1, a + 6), (a, a + 6, a + 5)]
    V = np.array(V); F = np.array(F); k.raw(m, V, F, V[:, [2, 1]], K.smooth(V, F)); k.raw(m, V[:5], [0, 4, 3, 0, 3, 1, 1, 3, 2]); dk = M('board', (.4, .24, .12)); D = [[(-1 if j == 0 else 1) * w[i] * .96, V[i * 5][1] - (.35 if v == 0 else .05), V[i * 5][2] * .98] for i in range(n) for j in (0, 1)]
    k.raw(dk, D, [t for i in range(n - 1) for t in ((2 * i, 2 * i + 3, 2 * i + 1), (2 * i, 2 * i + 2, 2 * i + 3))])
    if v == 0: k.box(P('cab', (.75, .73, .68), .5), (0, 1.7, -1.2), (1.4, 1.5, 1.6)); k.box(GLASS(), (0, 1.95, -1.2), (1.44, .6, 1.2)); k.box(P('hull', (.45, .05, .03), .4), (0, 2.5, -1.2), (1.7, .12, 2)); [k.box(dk, (0, .8, zz), (1.8, .08, .35)) for zz in (.6, 1.6)]
    if v == 1:
        a = P('mast', (.7, .7, .7), .3, .8); s = P('sailc', (.8, .78, .72), .9, double=True); k.box(a, (0, 8, .8), (.14, 14, .14)); k.beam(a, (0, 2.8, .8), (0, 2.8, -4.4), .12); q = lambda p, u: [math.sin(u * 3.1) * p, 0, 0]
        for (p0, p1, p2) in (((0, 3, .7), (0, 3, -4.3), (0, 14.6, .7)), ((0, 2.2, 5.4), (0, 2.6, 1), (0, 13, 1))):
            N_ = 8; G = []
            for i in range(N_ + 1):
                for j in range(N_ + 1 - i): u, t = i / N_, j / N_; pt = np.array(p0) * (1 - u - t) + np.array(p1) * u + np.array(p2) * t; G.append(pt + [math.sin((u + t * .4) * math.pi) * (1 - t) * .8, 0, 0])
            ix = {}; c_ = 0
            for i in range(N_ + 1):
                for j in range(N_ + 1 - i): ix[i, j] = c_; c_ += 1
            k.raw(s, G, [t for i in range(N_) for j in range(N_ - i) for t in ([(ix[i, j], ix[i + 1, j], ix[i, j + 1])] + ([(ix[i + 1, j], ix[i + 1, j + 1], ix[i, j + 1])] if j < N_ - i - 1 else []))])
        k.box(m, (0, 1.6, -1), (1.9, .7, 3.6)); k.box(GLASS(), (0, 1.65, -1), (1.94, .3, 3))
    if v == 2:
        wm = P('hull', (.8, .8, .8), .25); g = P('tint', (.01, .012, .016), .08); [(k.box(wm, (0, y, zz), (w_, .9, l)), k.box(g, (0, y + .75, zz - .1), (w_ - .1, .75, l - .6)), k.box(wm, (0, y + 1.2, zz - .5), (w_ + .2, .16, l + .8))) for y, zz, w_, l in ((2.6, -1.4, 4, 9.4), (4.8, -2.2, 3.2, 5.6))]; k.beam(wm, (-1.4, 6, -4), (-.6, 7.6, -4.6), .3); k.beam(wm, (1.4, 6, -4), (.6, 7.6, -4.6), .3); k.box(wm, (0, 7.6, -4.6), (1.5, .3, .6))
    return k
def pier(L=30):
    k = K(); b = M('plank', (.26, .22, .17)); k.box(b, (0, 1.2, L / 2), (3, .2, L), turn=True)
    for z in np.arange(1, L + 1, 4):
        for x in (-1.4, 1.4): k.cyl(M('board', DARKW), (x, -5, z), .17, 7.3, 8)
    k.box(b, (0, 1.2, L), (9, .2, 3)); return k
def cypress():
    k = K(); k.cyl(M('board', DARKW), (0, -.5, 0), .16, 1.6, 6); k.lathe(P('cyp', (.022, .05, .02), .95), [(.25, .7), (1.0, 2), (1.15, 4.5), (.9, 7.5), (.45, 10), (.02, 11.6)], seg=18, vary=lambda v, n: (fbm(v, 3.2, 3) - .5) * .8 + np.sin(v[:, 1] * 9 + v[:, 0] * 5) * .05); return k
def umbrella(v):
    k = K(); a, b = (((.6, .03, .03), WHITE), ((.02, .25, .45), WHITE), ((.75, .45, .03), WHITE), ((.75, .15, .3), WHITE))[v]; k.box(frame(), (0, 1.2, 0), (.06, 2.6, .06))
    for i in range(10): p, q = i / 10 * 6.283, (i + 1) / 10 * 6.283; m = P('umb', a if i % 2 else b, .9, double=True); f = lambda r, y, t: [r * math.cos(t), y, r * math.sin(t)]; k.raw(m, [f(1.6, 2.1, p), f(1.6, 2.1, q), [0, 2.65, 0]], [0, 2, 1]); k.raw(m, [f(1.6, 2.1, p), f(1.6, 2.1, q), f(1.6, 1.88, q), f(1.6, 1.88, p)], [0, 1, 2, 0, 2, 3])
    for s in (-1, 1):
        with k.at((s * 1.1, 0, .6)): k.box(frame(), (0, .32, 0), (.65, .08, 1.3)); k.box(P('umb', a, .9), (0, .62, -.85), (.65, .08, .8), pitch=.9); [k.box(frame(), (x, .16, z), (.06, .32, .06)) for x in (-.27, .27) for z in (-.55, .55)]
    return k
def lifeguard(v):
    c, d = (((.75, .2, .38), (.1, .5, .55)), ((.08, .45, .6), (.8, .6, .1)), ((.8, .5, .08), (.75, .15, .2)))[v]; k = K(); m = M('plank', c); t = P('lgt', d, .6)
    for x in (-1, 1):
        for z in (-1, 1): k.beam(t, (x * 2.1, 0, z * 2.1), (x * 1.8, 2.4, z * 1.8), .22)
    k.box(m, (0, 2.45, .5), (5.2, .2, 6), turn=True); k.rail(t, (-2.6, 2.5, 3.4), (2.6, 2.5, 3.4), 1, 1); [k.rail(t, (s * 2.6, 2.5, 3.4), (s * 2.6, 2.5, -2.4), 1, 1) for s in (-1, 1)]
    for s in range(4):
        with k.at((0, 2.5, -.6), s * math.pi / 2): k.wall(m, 3.4, 2.5, (0, 0, 1.7), 0, .12, [(0, .8, 1.7, 1.2)], t, GLASS(), t)
    k.pyr(t, 3.4, 3.4, 5, 1.5, .7, (0, -.6)); k.beam(m, (-3.4, 0, 6.6), (-1.6, 2.5, 3.2), 1, .1); k.box(t, (0, 7.4, -.6), (.07, 2, .07)); k.raw(P('flag', (.7, .03, .03), .8, double=True), [[0, 8.4, -.6], [1.3, 8.1, -.5], [0, 7.7, -.6]], [0, 1, 2]); return k
def radar():
    k = K(); w = P('rad', (.75, .77, .8), .4); o = P('orange', (.7, .2, .03), .5)
    for (x, z, r) in ((0, 0, 6.5), (15, 3, 4.4)): k.lathe(o, [(r * .8, -1), (r * .8, 3)], (x, 0, z), 24); b = np.linspace(-.35, math.pi / 2, 9); k.lathe(w, [(max(r * math.cos(q), .02), 3 + r * .3 + r * math.sin(q)) for q in b], (x, 0, z), 14, flat=True)
    for i, (x, z) in enumerate(((-14, 2), (-14, 10))):
        k.box(o, (x, 3, z), (12, 3.2, 4.6)); k.box(w, (x, 4.7, z), (12.3, .3, 5)); [k.box(GLOWWIN(2), (x + q, 3.3, z), (1.2, .9, 4.66)) for q in (-4, -1.4, 1.4, 4)]; [k.box(steel(), (x + q, .5, z + e), (.3, 2.6, .3)) for q in (-5, 0, 5) for e in (-1.8, 1.8)]
    [k.box(steel(), (-3 - i * 1.0, 9, -7), (.12, 20, .12)) for i in range(2)]; [k.beam(steel(), (-3, y, -7), (-4, y + 1, -7), .08) for y in range(0, 19)]; k.box(P('red', (1, .05, .03), .5, 0, 9), (-3.5, 19.3, -7), (.4, .5, .4)); return k
def turbine():
    k = K(); w = P('turb', (.76, .77, .78), .4); k.lathe(w, [(2.0, -2), (1.1, 52)], seg=20); k.box(w, (0, 53, -1.4), (2.4, 2.4, 6.5)); k.box(P('red', (1, .05, .03), .5, 0, 9), (0, 54.5, -3), (.3, .4, .3)); return k
def turbine_rotor():
    k = K(); w = P('turb', (.76, .77, .78), .4); k.rock(w, (0, 0, .2), (1.3, 1.3, 1.7), 0, 14, 0)
    for i in range(3):
        with k.at((0, 0, 0), 0, 0, i * 2 * math.pi / 3): k.raw(w, [[-.8, 1, .3], [.8, 1, -.2], [1.0, 6, -.2], [-.9, 6, .25], [.25, 27, 0], [-.15, 27, .06], [0, 1, .7], [0, 6, .5], [0, 27, .15]], [0, 1, 6, 6, 1, 2, 6, 2, 7, 0, 6, 7, 0, 7, 3, 7, 2, 4, 7, 4, 8, 3, 7, 8, 3, 8, 5, 1, 0, 3, 1, 3, 2, 2, 3, 5, 2, 5, 4])
    return k

# ---------------- трек, город, порт
def gp_bridge(E, text, c=(.02, .05, .16)):
    k = K(); s = steel((.55, .56, .58)); X = E + 1.4; bg = tuple(int(255 * x ** (1 / 2.2)) for x in c)
    for e in (-1, 1): k.box(P('gpc', c, .35, .2), (e * X, 4.4, 0), (2, 9.6, 3.6)); k.box(GLASS(), (e * X, 5, 1.82), (1.2, 7, .06)); k.box(GLASS(), (e * X, 5, -1.82), (1.2, 7, .06))
    k.box(P('gpc', c, .35, .2), (0, 10.8, 0), (2 * X + 2, 3.4, 3.6)); k.box(s, (0, 12.7, 0), (2 * X + 2.4, .4, 4)); k.box(P('strip', (1, .95, .85), .5, 0, 6), (0, 9.05, 0), (2 * E, .08, 2.6))
    for e in (0, math.pi): sign(k, text, (0, 10.8, 1.92 if e == 0 else -1.92), min(2 * E, 24), 2.7, (255, 255, 255), bg, e, 0, back=False)
    return k
def ferris():
    k = K(); s = P('fw', (.72, .73, .75), .4, .6); H = 34
    for z in (-3.6, 3.6):
        for x in (-15, 15): k.beam(s, (x, -1, z * 1.7), (0, H, z), 1.0)
        k.beam(s, (-7.7, H * .5, z * 1.33), (7.7, H * .5, z * 1.33), .5)
    with k.at((0, H, -4.4), 0, math.pi / 2): k.cyl(s, (0, 0, 0), .8, 8.8)
    k.box(M('plaster', (.5, .5, .5)), (0, .4, 0), (34, 1.2, 14)); return k
def ferris_wheel(night=False):
    k = K(); s = P('fw', (.72, .73, .75), .4, .6); R = 30; n = 20; cols = [(.6, .03, .04), (.75, .45, .03), (.03, .3, .55), (.05, .4, .15), (.5, .08, .45)]; a = np.linspace(0, 2 * math.pi, 61)
    for z in (-2, 2):
        for q in (R, R * .9): k.tube(P('fwg', (.9, .25, .5) if z > 0 else (.2, .5, .9), .4, 0, 3) if q == R else s, np.c_[q * np.cos(a), q * np.sin(a), np.full(61, z)], .2, 6, False)
        for i in range(n): t = i / n * 2 * math.pi; k.beam(s, (0, 0, z * .6), (R * math.cos(t), R * math.sin(t), z), .14)
    for i in range(n): t = i / n * 2 * math.pi; x, y = R * math.cos(t), R * math.sin(t); k.beam(s, (x, y, -2), (x, y, 2), .2); c = P('gond', cols[i % 5], .35, .1); k.rock(c, (x * 1.05, y * 1.05, 0), (1.6, 1.6, 1.4), 0, 12, 0); k.lathe(GLASS(), [(1.62, -.35), (1.62, .45)], (x * 1.05, y * 1.05, 0), 12)
    return k
def balloon(v):
    k = K(); C_ = (((.6, .03, .03), (.8, .55, .04)), ((.03, .2, .5), (.8, .8, .78)), ((.5, .08, .4), (.85, .4, .05)), ((.05, .4, .25), (.8, .75, .2)))[v]; pr = [(1.4, 0), (3.2, 2.6), (6.2, 6.5), (7.6, 10.5), (7.0, 14), (4.6, 16.8), (.02, 18.2)]; n = 16; t = np.linspace(0, 6, 19); R = np.interp(t, range(7), [p[0] for p in pr]); Y = np.interp(t, range(7), [p[1] for p in pr])
    for i in range(n):
        A = np.linspace(i / n, (i + 1) / n, 3) * 2 * math.pi; V = np.array([[r * math.cos(a), y, r * math.sin(a)] for r, y in zip(R, Y) for a in A]); N_ = V - [0, 9.5, 0]; N_ /= np.linalg.norm(N_, axis=1, keepdims=True); F = [q for r in range(18) for c in range(2) for q in ((r * 3 + c, r * 3 + c + 4, r * 3 + c + 1), (r * 3 + c, r * 3 + c + 3, r * 3 + c + 4))]; k.raw(P('ball', C_[i % 2], .7, double=True), V, F, V[:, :2], N_)
    k.box(M('plank', (.35, .2, .08)), (0, -4, 0), (1.8, 1.3, 1.8)); [k.beam(P('rope', (.1, .08, .05), .9), (x * .85, -3.4, z * .85), (x * 1.0, .1, z * 1.0), .05) for x in (-1, 1) for z in (-1, 1)]; k.box(P('fire', (1, .5, .1), .9, 0, 8), (0, -1.6, 0), (.3, 1.1, .3)); return k
def flagpole(v):
    k = K(); k.cyl(steel((.7, .7, .7)), (0, 0, 0), .07, 9, 8, .04); c = ((.6, .03, .03), (.8, .5, .03), (.03, .15, .5), (.75, .75, .75), (.04, .35, .15))[v]; V = []; n = 8
    for i in range(n + 1): x = i / n * 3; V += [[x, 8.9 - i * .02, .25 * math.sin(i * 1.1)], [x, 7.1 - i * .02, .25 * math.sin(i * 1.1 + .3)]]
    k.raw(P('flagc', c, .8, double=True), V, [q for i in range(n) for q in ((2 * i, 2 * i + 1, 2 * i + 3), (2 * i, 2 * i + 3, 2 * i + 2))]); return k
def marquee(v=0):
    k = K(); c = P('cloth', ((.75, .74, .7), (.55, .03, .04), (.03, .2, .45))[v], .85, double=True)
    k.pyr(c, 6, 6, 2.8, 2.8, .3); [k.box(steel((.7, .7, .7)), (x * 2.9, 1.4, z * 2.9), (.1, 2.9, .1)) for x in (-1, 1) for z in (-1, 1)]; k.box(P('counter', (.5, .48, .45), .6), (0, .55, 2.6), (5, 1.1, .6)); k.box(c, (0, 1.4, -2.95), (6, 2.8, .05)); return k
def neon_gate(E, v=0):
    k = K(); c = ((1, .05, .5), (.05, .55, 1), (.6, .1, 1), (0, 1, .6))[v]; g = P('neon', c, .4, 0, 11); d = P('dk', (.02, .022, .03), .35, .7); X = E + 1.2; n = (6, 48, 4, 3)[v]
    if v == 1: a = np.linspace(-.35, math.pi + .35, 40); p = np.c_[(X + .6) * np.cos(a), 1 + (X * .62 + 3) * np.sin(a), 0 * a]; k.tube(d, p, 1.0, 10); [k.tube(g, p * [.94, .95, 1] + [0, 0, z], .16, 6) for z in (-.7, 0, .7)]; return k
    H = 11; pts = {0: [(-X, 0), (-X, H - 3), (-X + 3.4, H), (X - 3.4, H), (X, H - 3), (X, 0)], 2: [(-X, 0), (-X, H), (X, H), (X, 0)], 3: [(-X, 0), (-X, 8), (0, H + 5), (X, 8), (X, 0)]}[v]
    for a, b in zip(pts, pts[1:]): k.beam(d, (*a, 0), (*b, 0), 1.5); [k.beam(g, (*a, z), (*b, z), .22) for z in (-.85, .85)]
    for e in (-1, 1): k.box(d, (e * X, .8, 0), (2.4, 2.4, 3))
    return k
def neon_sign(v):
    T_ = (('НЕОН', (255, 40, 140), (12, 4, 14)), ('24/7', (60, 220, 255), (4, 10, 18)), ('ОТЕЛЬ', (255, 190, 60), (24, 8, 4)), ('РАМЕН', (255, 70, 50), (20, 4, 4)), ('ТУРБО', (90, 255, 170), (3, 16, 10)), ('КИНО', (200, 90, 255), (12, 4, 20)))[v]; k = K(); d = P('dk', (.02, .022, .03), .35, .7); w, h = 3.2, 11
    im = Image.new('RGB', (160, 512), T_[2]); dr = ImageDraw.Draw(im); f = ImageFont.truetype(FONT, 100 if len(T_[0]) < 5 else 84); s = 480 / len(T_[0])
    for i, ch in enumerate(T_[0]): b = dr.textbbox((0, 0), ch, font=f); dr.text((80 - (b[0] + b[2]) / 2, 16 + s * (i + .5) - (b[1] + b[3]) / 2), ch, fill=T_[1], font=f)
    dr.rectangle([4, 4, 155, 507], outline=T_[1], width=5); o = io.BytesIO(); im.save(o, 'PNG'); m = Mat('ns%d' % v, albedo=o.getvalue(), rough=.5, emissive=(5, 5, 5), emissive_tex=o.getvalue()); m.tile = 1
    k.cyl(d, (0, 0, 0), .22, 13, 10); k.box(d, (1.9, 8.5, 0), (w + .2, h + .2, .5))
    for e in (1, -1): k.raw(m, [[1.9 - w / 2 * e, 8.5 - h / 2, .27 * e], [1.9 + w / 2 * e, 8.5 - h / 2, .27 * e], [1.9 + w / 2 * e, 8.5 + h / 2, .27 * e], [1.9 - w / 2 * e, 8.5 + h / 2, .27 * e]], [0, 1, 2, 0, 2, 3], [[0, 1], [1, 1], [1, 0], [0, 0]])
    return k
def mono_car(end=0):
    k = K(); w = P('mono', (.7, .72, .76), .2, .4); g = P('mwin', (.35, .75, 1), .2, 0, 2.2); s = P('neon', (.05, .55, 1), .4, 0, 11)
    k.box(w, (0, 2.0, 0), (2.9, 2.5, 12)); k.box(g, (0, 2.45, 0), (2.95, .95, 10.6)); k.box(w, (0, 3.4, 0), (2.3, .4, 11.6)); k.box(s, (0, 1.2, 0), (2.97, .14, 12)); k.box(P('dk', (.02, .022, .03), .35, .7), (0, .3, 0), (2.6, 1.6, 10))
    if end: k.rock(w, (0, 1.95, end * 6.2), (1.45, 1.3, 3.4), 0, 16, 0); k.box(P('lampl', (1, .95, .85) if end > 0 else (1, .05, .03), .4, 0, 8), (0, 1.5, end * 8.9), (1.6, .18, 1.0))
    return k
def mono_beam():
    k = K(); c = P('mbeam', (.3, .31, .33), .6); k.box(c, (0, -.8, 0), (1.0, 1.5, 12.3)); [k.box(P('neon', (.05, .55, 1), .4, 0, 5), (x, -.8, 0), (.05, .1, 12.3)) for x in (-.52, .52)]; return k
def mono_portal(E):
    k = K(); c = P('mbeam', (.3, .31, .33), .6); X = E + .9; [k.box(c, (s * X, 4, 0), (1.3, 11.5, 1.6)) for s in (-1, 1)]; k.box(c, (0, 9.2, 0), (2 * X + 1.3, 1.3, 1.8)); [k.box(P('neon', (1, .05, .5), .4, 0, 8), (s * (X - .68), 4.5, 0), (.06, 7, .2)) for s in (-1, 1)]; return k
def trestle(legs=True):
    """Звено эстакады 10 м: рельсы на y=0, опора вниз на 34 м"""
    k = K(); w = M('board', (.2, .115, .06)); b = M('plank', (.2, .16, .12)); r = steel((.25, .2, .17))
    for x in (-1.5, 1.5): k.box(w, (x, -.75, 0), (.45, .8, 10.05), turn=True)
    for z in np.arange(-4.7, 5, .7): k.box(b, (0, -.25, z), (4.2, .2, .28))
    for x in (-.75, .75): k.box(r, (x, -.07, 0), (.09, .16, 10.05))
    if not legs: return k
    for x, f in ((-2.1, -.17), (-.8, -.05), (.8, .05), (2.1, .17)): k.beam(w, (x, -1.1, 0), (x + f * 34, -35, 0), .42)
    for i in range(5): y = -1.3 - i * 6.6; q = 2.1 - y * .17; q2 = 2.1 - (y - 6.6) * .17; k.box(w, (0, y, 0), (2 * q + .5, .4, .5)); k.beam(w, (-q, y, .25), (q2, y - 6.6, .25), .24); k.beam(w, (q, y, -.25), (-q2, y - 6.6, -.25), .24)
    return k
def truss():
    """Пролёт 40 м над дорогой: фермы, рельсы на y=0"""
    k = K(); r = M('rust', (.3, .13, .07)); b = M('plank', (.2, .16, .12)); s = steel((.25, .2, .17))
    for z in np.arange(-19.8, 20, .7): k.box(b, (0, -.25, z), (4.2, .2, .28))
    for x in (-.75, .75): k.box(s, (x, -.07, 0), (.09, .16, 40))
    for x in (-2.6, 2.6):
        k.box(r, (x, -.7, 0), (.4, .7, 40)); k.box(r, (x, 5.4, 0), (.4, .5, 32))
        for i in range(8): a = -20 + i * 5; e = i % 2; k.beam(r, (x, -.6 if e == 0 else 5.4, a + (0 if e == 0 else 0)), (x, 5.4 if e == 0 else -.6, a + 5), .3); k.box(r, (x, 2.4, a + 5), (.22, 6, .22)) if i < 7 else None
    for z in range(-15, 16, 5): k.box(r, (0, 5.4, z), (5.2, .25, .25)); k.box(r, (0, -.8, z), (5.2, .4, .3))
    return k
def cable():
    k = K(); k.box(P('rope', (.03, .03, .035), .5, .6), (0, 0, .5), (.09, .09, 1)); return k
def mono_train():
    k = K(); w = P('mono', (.7, .72, .76), .2, .4); g = P('mwin', (.35, .75, 1), .2, 0, 2.2); s = P('neon', (.05, .55, 1), .4, 0, 11)
    for i in range(4):
        z = (i - 1.5) * 12.4; k.box(w, (0, 2.0, z), (2.9, 2.5, 12)); k.box(g, (0, 2.45, z), (2.95, .95, 10.6)); k.box(w, (0, 3.4, z), (2.3, .4, 11.6)); k.box(s, (0, 1.2, z), (2.97, .14, 12)); k.box(P('dk', (.02, .022, .03), .35, .7), (0, .3, z), (2.6, 1.6, 10))
    for e in (-1, 1): k.rock(w, (0, 1.95, e * 25), (1.45, 1.3, 3.4), 0, 16, 0); k.box(P('lampl', (1, .95, .85) if e > 0 else (1, .05, .03), .4, 0, 8), (0, 1.5, e * 27.7), (1.6, .18, 1.0))
    return k
def gantry(E):
    """Портальный кран над дорогой"""
    k = K(); y = P('crane', (.72, .3, .03), .45, .3); b = P('crane2', (.03, .1, .28), .45, .3); X = E + 2.2; H = 17
    for z in (-6, 6):
        for s in (-1, 1): k.beam(y, (s * X, 0, z), (s * X, H, z * .82), 1.2); k.beam(y, (s * X, H * .55, z * .9), (s * (X - 3.5), H, z * .82), .5)
        k.box(y, (0, H + 1, z * .82), (2 * X + 16, 2.2, 1.4))
    for s in (-1, 1): k.box(b, (s * X, 1.0, 0), (1.8, 1.6, 15)); k.beam(y, (s * X, H * .5, -5.5), (s * X, H * .5, 5.5), .8); [k.box(P('black', (.02, .02, .02), .6), (s * X, .3, z), (1.2, 1, 1.6)) for z in (-6.6, -4.4, 4.4, 6.6)]
    k.box(b, (3, H + 2.6, 0), (5, 2, 12)); k.box(GLASS(), (-X + 4, H - 1.6, 0), (2.4, 2.2, 2.6)); [k.beam(P('rope', (.05, .05, .05), .6), (3 + x, H + 1.6, z), (3 + x * 1.3, H - 3.2, z * .8), .08) for x in (-1.2, 1.2) for z in (-4, 4)]
    k.box(M('iron', (.35, .05, .03)), (3, H - 4.5, 0), (2.5, 2.6, 12.2)); k.box(P('strip', (1, .85, .6), .5, 0, 8), (0, H - .25, 4.9), (2 * E, .1, .4)); sign(k, 'VELOXA PORT', (0, H + 1, 5.72), 16, 1.8, (255, 255, 255), (185, 78, 8), 0, 0, back=False); sign(k, 'VELOXA PORT', (0, H + 1, -5.72), 16, 1.8, (255, 255, 255), (185, 78, 8), math.pi, 0, back=False); return k
def tank():
    k = K(); w = P('tankw', (.7, .7, .68), .5); k.lathe(w, [(9, -1), (9, 12), (4.5, 13.6), (.02, 14)], seg=36); k.lathe(P('tankb', (.5, .1, .03), .5), [(9.03, 7), (9.03, 8.6)], seg=36)
    for y in (3, 6, 9, 11.9): k.lathe(steel((.4, .4, .4)), [(9.02, y), (9.14, y + .06), (9.02, y + .12)], seg=36)
    n = 26; f = lambda i, d=0: (9.6 * math.cos(i / n * 3.6), .4 + i * 11.6 / n + d, 9.6 * math.sin(i / n * 3.6))
    for i in range(n): k.box(steel(), f(i), (1.1, .07, .8), yaw=-i / n * 3.6); k.beam(steel(), f(i, 1), f(i + 1, 1), .05); k.beam(steel(), f(i), f(i, 1), .05)
    return k
def cargo_ship():
    k = K(); L, W = 150, 24; hull = P('shiph', (.03, .06, .12), .5); red = P('shipr', (.35, .04, .03), .6); wh = P('shipw', (.72, .72, .7), .5); z = np.linspace(-1, 1, 25); w = W / 2 * np.where(z > .45, 1 - ((z - .45) / .55) ** 2 * .97, np.where(z < -.8, .85 + .15 * (1 + z) / .2, 1))
    for m, y0, y1, a, b in ((red, -3, 1.2, .8, .96), (hull, 1.2, 12, .96, 1)):
        for s in (-1, 1): V = np.array([[s * w[i] * (a if j == 0 else b), y0 if j == 0 else y1 + (2.5 * max(z[i] - .7, 0) / .3 if m is hull else 0), z[i] * L / 2 * (1.0 if j == 0 else 1.02)] for i in range(25) for j in (0, 1)]); F = [q for i in range(24) for q in ((2 * i, 2 * i + 1, 2 * i + 3), (2 * i, 2 * i + 3, 2 * i + 2))]; F = np.array(F); F = F if s < 0 else F[:, ::-1]; k.raw(m, V, F, V[:, [2, 1]], K.smooth(V, F))
        k.raw(m, [[-w[0] * a, y0, -L / 2], [w[0] * a, y0, -L / 2], [w[0] * b, y1, -L / 2 * 1.02], [-w[0] * b, y1, -L / 2 * 1.02]], [0, 2, 1, 0, 3, 2])
    D = np.array([[s * w[i] * .99, 11.4, z[i] * L / 2] for i in range(25) for s in (-1, 1)]); k.raw(red, D, [q for i in range(24) for q in ((2 * i, 2 * i + 3, 2 * i + 1), (2 * i, 2 * i + 2, 2 * i + 3))])
    rng = np.random.default_rng(3); cc = [M('iron', c) for c in ((.35, .04, .03), (.03, .12, .3), (.05, .25, .12), (.5, .25, .03), (.45, .45, .43))]
    for iz in range(8):
        for ix in range(8):
            for iy in range(int(rng.integers(2, 6))): k.box(cc[int(rng.integers(5))], ((ix - 3.5) * 2.6, 12.8 + iy * 2.62, -30 + iz * 12.6), (2.45, 2.58, 12.1))
    k.box(wh, (0, 20, -56), (22, 17, 12)); [k.box(GLASS(), (0, y, -56), (22.1, 1.2, 12.1)) for y in (15, 18.4, 21.8, 26)]; k.box(wh, (0, 29.4, -56), (27, 2.8, 9)); k.box(GLASS(), (0, 29.7, -56), (27.1, 1.3, 9.1)); k.box(P('shipr', (.35, .04, .03), .6), (0, 32, -62), (6, 9, 5)); k.box(steel(), (0, 35, -55), (.5, 10, .5)); return k
def paifang(E):
    """Ворота Чайна-тауна"""
    k = K(); r = P('lac', (.42, .02, .015), .35); g = P('gold', (.75, .48, .1), .3, .9); t = M('tile', (.03, .2, .13)); st = M('plaster', (.55, .54, .5)); X = E + 1
    for s in (-1, 1): [(k.cyl(r, (s * x, 0, 0), .62, 13, 18), k.box(st, (s * x, .7, 0), (2.4, 2, 2.4))) for x in (X, X + 5.5)]
    k.box(r, (0, 9.4, 0), (2 * X + 12, 1.1, .9)); k.box(P('blue', (.02, .1, .3), .5), (0, 10.6, 0), (2 * X, 1.3, .6)); k.box(r, (0, 11.8, 0), (2 * X + 12, 1.1, .9)); sign(k, 'ЧАЙНА-ТАУН', (0, 10.6, .45), 11, 1.5, (250, 200, 80), (110, 10, 8), 0, .4, back=False); sign(k, 'ЧАЙНА-ТАУН', (0, 10.6, -.45), 11, 1.5, (250, 200, 80), (110, 10, 8), math.pi, .4, back=False)
    def roof(x0, x1, y, d, h):
        n = 14; xs = np.linspace(x0, x1, n + 1); c = (x0 + x1) / 2; L = (x1 - x0) / 2; up = lambda x: 1.5 * abs((x - c) / L) ** 4
        for s in (-1, 1):
            V = [[x, y + up(x) + (h if j == 2 else h * .3 if j == 1 else 0), s * d * (1 - j / 2)] for x in xs for j in range(3)]; F = [q for i in range(n) for j in (0, 1) for q in ((i * 3 + j, i * 3 + j + 3, i * 3 + j + 4), (i * 3 + j, i * 3 + j + 4, i * 3 + j + 1))]; F = [f if s > 0 else f[::-1] for f in F]; k.raw(t, V, F); k.raw(r, np.array(V) - [0, .18, 0], [f[::-1] for f in F])
        k.tube(g, [(x, y + h + up(x) + .1, 0) for x in xs], .2, 8)
        for x in np.arange(x0 + 1, x1 - .5, 1.3): k.box(g, (x, y - .3, 0), (.35, .5, d * 1.3))
    roof(-X - .8, X + .8, 13.4, 2.6, 2.3); [roof(min(s * (X - .6), s * (X + 7)), max(s * (X - .6), s * (X + 7)), 11.6, 2, 1.7) for s in (-1, 1)]
    for x in np.linspace(-E * .8, E * .8, 6): k.box(P('rope', (.05, .04, .03), .9), (x, 8.55, 0), (.04, .7, .04)); k.lathe(P('lant', (1, .1, .03), .6, 0, 3), [(.2, 7.35), (.52, 7.75), (.2, 8.15)], (x, 0, 0), 12, lambda v, n: np.zeros(len(v))); k.lathe(g, [(.22, 8.1), (.22, 8.25)], (x, 0, 0), 10)
    return k
def pagoda():
    k = K(); r = P('lac', (.42, .02, .015), .35); t = M('tile', (.03, .2, .13)); w = M('plaster', (.75, .7, .58)); y = 0; k.box(M('stone', (.4, .38, .35)), (0, .2, 0), (15, 2, 15)); y = 1.2
    for f in range(5):
        s = 10 - f * 1.4; h = 3.6 - f * .2
        for a in range(4):
            with k.at((0, y, 0), a * math.pi / 2): k.wall(w, s, h, (0, 0, s / 2), 0, .2, [(x, .7, 1.2, 1.7) for x in np.linspace(-s / 3, s / 3, 3)], r, GLASS(), r, None, GLOWWIN(2), np.random.default_rng(f * 4 + a)); [k.box(r, (x, h / 2, s / 2 + .1), (.3, h, .3)) for x in (-s / 2, s / 2)]
        y += h; n = 4; e = s / 2 + 1.7
        for a in range(4):
            with k.at((0, y, 0), a * math.pi / 2):
                xs = np.linspace(-1, 1, 11); V = [[x * (e if j == 0 else s / 2 - .6), (.9 * abs(x) ** 4 - .3) if j == 0 else 1.4, e if j == 0 else s / 2 - .6] for x in xs for j in (0, 1)]; F = [q for i in range(10) for q in ((2 * i, 2 * i + 2, 2 * i + 3), (2 * i, 2 * i + 3, 2 * i + 1))]; k.raw(t, V, F); k.raw(r, np.array(V) - [0, .15, 0], [q[::-1] for q in F])
        y += .5
    k.lathe(P('gold', (.75, .48, .1), .3, .9), [(.8, y), (.3, y + 1), (.5, y + 1.6), (.15, y + 2.6), (.02, y + 5)], seg=12); return k
def cable_tram():
    k = K(); r = P('tramr', (.35, .02, .02), .35, .1); w = M('board', (.3, .15, .06)); c = P('cream', (.75, .66, .45), .45); k.box(P('black', (.02, .02, .022), .4, .6), (0, .5, 0), (2, .6, 7.4)); k.box(r, (0, 1.35, 0), (2.5, 1.1, 8.4)); k.box(c, (0, 3.5, 0), (2.7, .3, 9)); k.box(r, (0, 3.85, 0), (1.5, .4, 7)); k.box(GLOWWIN(1), (0, 2.6, -1.8), (2.3, 1.2, 4)); [k.box(w, (s * 1.18, 2.65, z), (.12, 1.6, .12)) for s in (-1, 1) for z in (-4, -2.8, -1.4, 0, 1.4, 2.8, 4)]; k.box(w, (0, 1.95, 2.2), (2, .12, 3.4)); k.box(P('lampl', (1, .8, .5), .4, 0, 7), (0, 1.5, 4.3), (.35, .35, .2)); sign(k, 'VELOXA HILL', (0, 3.85, 3.55), 1.5, .38, (240, 210, 130), (90, 10, 8), 0, 0, back=False); return k
def deco_gate(E):
    k = K(); a = P('deco', (.75, .3, .38), .5); b = P('deco', (.15, .5, .52), .5); g = P('neon', (1, .1, .5), .4, 0, 9); g2 = P('neon', (.05, .7, .9), .4, 0, 8); X = E + 1.6
    for s in (-1, 1):
        for i, (w, h) in enumerate(((3.4, 11), (2.4, 15), (1.3, 19))): k.box((a, b, a)[i], (s * X, h / 2, 0), (w, h, w)); k.box(P('deco', WHITE, .5), (s * X, h, 0), (w + .3, .35, w + .3)); [k.box((g, g2, g)[i], (s * X, h * .5, e * (w / 2 + .05)), (.16, h * .8, .1)) for e in (-1, 1)]
    k.box(b, (0, 11.4, 0), (2 * X, 2.6, 1.4)); [k.box(P('deco', WHITE, .5), (0, y, 0), (2 * X, .3, 1.8)) for y in (10, 12.8)]; [k.box(g, (0, y, e * .92), (2 * E, .12, .1)) for y in (9.75, 13.1) for e in (-1, 1)]
    for e in (0, math.pi): sign(k, 'VELOXA BEACH', (0, 11.4, .8 if e == 0 else -.8), 14, 2.1, (255, 120, 190), (20, 60, 70), e, 3, back=False)
    return k
def flamingo():
    k = K(); p = P('flam', (.8, .16, .25), .45); b = P('black', (.02, .02, .022), .4); k.rock(p, (0, 7, 0), (2, 1.8, 3), 2, 20, .06); t = np.linspace(0, 1, 16); k.tube(p, np.c_[0 * t, 7.6 + 5.4 * t - 1.2 * np.maximum(t - .8, 0) * 5, 2.4 + 1.9 * np.sin(t * 5.2)], .5 - .15 * t, 12); k.rock(p, (0, 11.9, 1.0), (.6, .6, .85), 0, 12, 0); k.beam(b, (0, 11.8, 1.7), (0, 11.0, 2.5), .35); k.tube(p, [(.5, 6, 0), (.5, 3, -.2), (.5, 0, .1)], .2, 8); k.tube(p, [(-.5, 6, 0), (-.7, 4, 1), (-.6, 5, .2)], .2, 8); k.raw(p, [[-1.4, 7.6, -1.5], [1.4, 7.6, -1.5], [0, 8.4, -4.6]], [0, 1, 2, 2, 1, 0]); k.lathe(M('plaster', (.6, .6, .58)), [(3, -1), (3, .4), (.02, .4)], seg=20); return k
