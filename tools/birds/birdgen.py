"""Генератор птиц: тело, перья поштучно, клюв, глаза, лапы, скелет, анимации → GLB.

Оси: вперёд −Z, вверх +Y, правое крыло +X. Размеры видов — в сантиметрах (настоящие пропорции),
при записи модель масштабируется так, чтобы размах был game_span метров.
Координата вдоль тела s: 0 — основание хвоста, 1 — основание шеи, 2 — затылок, 3 — основание клюва.
Координата вокруг тела a: 0 — спина, 1 — брюхо.
"""
import io
import json
import math
import struct

import numpy as np
from PIL import Image, ImageFilter
from scipy.cluster.vq import kmeans2
from scipy.interpolate import PchipInterpolator

TEX = 1024
# тайлы атласа: x, y, ширина, высота (пиксели)
T_BODY = (0, 0, 448, 1024)
T_PRIM = (448, 0, 128, 512)
T_SEC = (576, 0, 128, 512)
T_TAIL = (704, 0, 128, 512)
T_TAILO = (832, 0, 128, 512)
T_COVG = (448, 512, 128, 256)
T_COVM = (576, 512, 128, 256)
T_CONT = (704, 512, 128, 256)
T_CONT2 = (832, 512, 128, 256)
T_BEAK = (448, 768, 256, 128)
T_LEG = (448, 896, 128, 128)
T_EYE = (576, 896, 128, 128)
T_SPEC = (704, 768, 128, 256)
T_SPEC2 = (832, 768, 128, 256)
T_WHITE = (964, 4, 56, 56)


def rgb(h):
    h = h.lstrip("#")
    return np.array([int(h[i:i + 2], 16) / 255 for i in (0, 2, 4)])


def st(a, b, x):
    t = np.clip((x - a) / (b - a + 1e-12), 0, 1)
    return t * t * (3 - 2 * t)


def mix(base, m, col):
    m = np.asarray(m)[..., None]
    return base * (1 - m) + np.asarray(col) * m


def fill(shape, col):
    return np.broadcast_to(rgb(col) if isinstance(col, str) else np.asarray(col, float), tuple(shape) + (3,)).copy()


def lin(c):
    c = np.asarray(c, float)
    return np.where(c <= .04045, c / 12.92, ((c + .055) / 1.055) ** 2.4)


def vnoise(x, y, seed=0):
    """Гладкий шум значений −1…1."""
    xi, yi = np.floor(x).astype(np.int64), np.floor(y).astype(np.int64)
    fx, fy = x - xi, y - yi
    fx, fy = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy)

    def h(i, j):
        v = (i * 374761393 + j * 668265263 + seed * 974711) & 0xFFFFFFFF
        v = ((v ^ (v >> 13)) * 1274126177) & 0xFFFFFFFF
        return ((v ^ (v >> 16)) & 0xFFFF) / 32767.5 - 1

    return (h(xi, yi) * (1 - fx) + h(xi + 1, yi) * fx) * (1 - fy) + (h(xi, yi + 1) * (1 - fx) + h(xi + 1, yi + 1) * fx) * fy


def norm(v):
    v = np.asarray(v, float)
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)


# ---------------------------------------------------------------- сетка
class Mesh:
    def __init__(self):
        self.P, self.N, self.UV, self.C, self.J, self.W, self.I = [], [], [], [], [], [], []
        self.n = 0

    def add(self, P, N, UV, C, J, W, I):
        P = np.asarray(P, np.float32).reshape(-1, 3)
        k = len(P)

        def b(a, d):
            return np.broadcast_to(np.asarray(a, float), (k, d))
        self.P.append(P); self.N.append(b(N, 3)); self.UV.append(b(UV, 2)); self.C.append(b(C, 3))
        self.J.append(np.broadcast_to(np.asarray(J, int), (k, 4))); self.W.append(b(W, 4))
        I = np.asarray(I, np.int64).reshape(-1, 3); N = self.N[-1]      # обход вершин — всегда наружу по нормали
        fn = np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]])
        bad = np.sum(fn * (N[I[:, 0]] + N[I[:, 1]] + N[I[:, 2]]), 1) < 0
        I = np.where(bad[:, None], I[:, ::-1], I)
        self.I.append(I.reshape(-1) + self.n); self.n += k

    def arrays(self):
        return [np.concatenate(x) for x in (self.P, self.N, self.UV, self.C, self.J, self.W, self.I)]


def grid_idx(r, c, wrap=False):
    I = []
    for i in range(r - 1):
        for j in range(c if wrap else c - 1):
            a, b = i * c + j, i * c + (j + 1) % c
            d, e = a + c, b + c
            I += [a, d, b, b, d, e]
    return I


def uv(tile, u, v):
    x, y, w, h = tile
    return np.stack([(x + 1.5 + np.asarray(u, float) * (w - 3)) / TEX, (y + 1.5 + np.asarray(v, float) * (h - 3)) / TEX], -1)


# ---------------------------------------------------------------- перо: рисунок
def feather_tile(w, h, colf, tip="round", rachis=0., pale=.35, seed=0, fray=.5, vein=1., notch=0.):
    """Перо сверху вниз: v=0 — очин, v=1 — вершина. colf(t, x) → цвет (sRGB). Возвращает цвет, альфу, высоту."""
    v, u = np.mgrid[0:h, 0:w]
    t, x = (v + .5) / h, (u + .5) / w * 2 - 1
    if tip == "point":
        wd = np.minimum(st(-.02, .16, t) * .92, 1) * (1 - st(.45, 1.0, t) ** 1.6 * .97)
    elif tip == "square":
        wd = st(-.02, .2, t) * .95 * np.sqrt(np.clip(1 - ((t - .9) / .1).clip(0, 1) ** 4, 0, 1))
    elif tip == "strap":
        wd = st(-.02, .08, t) * .5 * np.sqrt(np.clip(1 - ((t - .92) / .08).clip(0, 1) ** 2, 0, 1))
    else:
        wd = st(-.03, .25, t) * .95 * np.sqrt(np.clip(1 - ((t - .72) / .28).clip(0, 1) ** 2.2, 0, 1))
    xr = rachis * (1 - t * .4)
    left = xr - (1 + xr) * wd
    right = xr + (1 - xr) * wd
    if notch:   # вырезка наружного опахала у «пальцев» широких крыльев
        left = np.where(t > .4, xr - (1 + xr) * wd * (1 - notch * st(.4, .52, t)), left)
        right = np.where(t > .45, xr + (1 - xr) * wd * (1 - notch * .75 * st(.45, .6, t)), right)
    side = np.where(x < xr, (xr - x) / np.maximum(xr - left, 1e-3), (x - xr) / np.maximum(right - xr, 1e-3))
    barb = t * 46 - np.abs(x - xr) * 7 * vein
    jag = vnoise(barb * 1.1, np.sign(x - xr) * 3 + 7, seed) * .06 * fray + vnoise(barb * .23, np.sign(x - xr) * 5, seed + 3) * .09 * fray
    split = (vnoise(barb * .3, np.sign(x - xr) * 9 + 1, seed + 9) > .72) & (side > .55)
    alpha = np.clip((1 - side - np.maximum(jag, -.02)) * w * .25, 0, 1)
    alpha = np.where(split & (vnoise(barb * 3.1, x * 0, seed) > .2), alpha * .0, alpha)
    alpha = np.maximum(alpha, (np.abs(x - xr) < .035) * (t < .93))
    fine = np.sin(barb * 2 * math.pi * .9) * .5 + .5
    h_ = .45 + .22 * fine * (1 - .3 * side) + .16 * (1 - side ** 2) + .55 * np.exp(-((x - xr) / .045) ** 2)
    col = colf(t, x)
    lum = .86 + .2 * fine * .6 + .07 * vnoise(barb * .7, x * 2, seed + 5) + .06 * (1 - side)
    col = col * lum[..., None]
    rc = np.exp(-((x - xr) / .03) ** 2) * (1 - t * .5) * pale
    col = mix(col, rc, np.clip(col * .5 + np.array([.42, .38, .32]), 0, 1))
    return np.clip(col, 0, 1), alpha, h_


# ---------------------------------------------------------------- птица
class Bird:
    def __init__(self, sp, lo=False):
        self.s, self.lo = sp, lo
        self.rng = np.random.default_rng(sum(map(ord, sp["id"])))
        self.body, self.feat, self.hard = Mesh(), Mesh(), Mesh()
        self.bones, self.bidx = [], {}
        self.profile()
        self.skeleton()
        self.paint()
        self.build_body()
        self.build_contour()
        self.build_beak()
        self.build_eyes()
        self.build_wings()
        self.build_tail()
        self.build_legs()
        self.extras()

    # ---- профиль тела ----
    def profile(self):
        s = self.s
        BL, BW, BH = s["body"]
        NL, NW = s["neck"]
        HL, HW, HH = s["head"]
        bl, bd, bw = s["beak"]["l"], s["beak"]["d"], s["beak"]["w"]
        self.BL, self.BW, self.BH, self.HL, self.HW, self.HH = BL, BW, BH, HL, HW, HH
        lift = s.get("neck_lift", .12)
        zt, zn = BL * .5, -BL * .5
        # ключи: s, z, y, полуширина, верхняя и нижняя полувысота
        k = [(0, zt, BH * .10, BW * .16, BH * .13, BH * .13),
             (.22, zt - BL * .22, BH * .04, BW * .36, BH * .30, BH * .32),
             (.5, zt - BL * .5, 0, BW * .5, BH * .44, BH * .52),
             (.75, zt - BL * .75, 0, BW * .49, BH * .45, BH * .52),
             (1, zn, BH * lift * .5, max(BW * .33, NW * .56), max(BH * .33, NW * .52), max(BH * .36, NW * .55))]
        z, y = zn, BH * lift * .5
        rise = s.get("neck_rise", .1)
        for q in (.33, .66):
            k.append((1 + q, z - NL * q, y + NL * rise * q, NW * .5 * (1.05 - .1 * q), NW * .5, NW * .5))
        zh, yh = z - NL, y + NL * rise
        hr = s.get("head_round", 1.)
        k += [(2, zh, yh + HH * .02, max(HW * .40, NW * .46), max(HH * .42, NW * .46), max(HH * .42, NW * .46)),
              (2.35, zh - HL * .35, yh + HH * .05, HW * .5, HH * .5, HH * .47),
              (2.65, zh - HL * .65, yh + HH * .05, HW * .47 * hr ** .5, HH * .47, HH * .44),
              (2.88, zh - HL * .88, yh + HH * .0, max(HW * .32 * hr, bw * .55), max(HH * .33 * hr, bd * .5), max(HH * .33 * hr, bd * .5)),
              (3, zh - HL, yh - HH * .04, max(bw * .5, HW * .2 * hr), max(bd * .5, HH * .2 * hr), max(bd * .5, HH * .2 * hr))]
        k = np.array(k, float)
        self.key = [PchipInterpolator(k[:, 0], k[:, i]) for i in range(1, 6)]
        self.neck0 = np.array([0, y, zn]); self.head0 = np.array([0, yh, zh])
        self.face = np.array([0, float(self.key[1](3)), float(self.key[0](3))])

    def surf(self, s, th):
        """Точка и нормаль поверхности: th — угол от спины (0) к брюху (±π), + вправо."""
        s, th = np.broadcast_arrays(np.asarray(s, float), np.asarray(th, float))
        z, y, w, hu, hd = [f(s) for f in self.key]
        c, si = np.cos(th), np.sin(th)
        h = np.where(c > 0, hu, hd)
        e = self.s.get("squash", 1.0)
        P = np.stack([w * np.sign(si) * np.abs(si) ** e, y + h * c, z], -1)
        d = 1e-3
        s2 = np.clip(s + d, 0, 3); s1 = np.clip(s - d, 0, 3)

        def p(ss, tt):
            z, y, w, hu, hd = [f(ss) for f in self.key]
            c, si = np.cos(tt), np.sin(tt)
            return np.stack([w * si, y + np.where(c > 0, hu, hd) * c, z], -1)
        ds, dt = p(s2, th) - p(s1, th), p(s, th + d) - p(s, th - d)
        n = np.cross(ds, dt)
        n = norm(n)
        ctr = np.stack([0 * z, y, z], -1)
        n = np.where((np.sum(n * (P - ctr), -1) < 0)[..., None], -n, n)
        return P, n, norm(ds)

    def bodycol(self, s, a):
        n = vnoise(s * 9, a * 8, 5) * .6 + vnoise(s * 23, a * 19, 8) * .4
        return np.clip(self.s["col"](np.asarray(s, float), np.asarray(a, float), n), 0, 1)

    # ---- скелет ----
    def bone(self, name, parent, pos):
        self.bidx[name] = len(self.bones)
        self.bones.append((name, self.bidx[parent] if parent else -1, np.asarray(pos, float)))

    def skeleton(self):
        s = self.s
        half = s["span"] / 2
        self.half = half
        BL, BW, BH = self.BL, self.BW, self.BH
        f1, f2, f3 = s.get("arm", (.2, .26, .17))
        S = np.array([BW * .34, BH * .22, -BL * s.get("wing_z", .2)])
        L = half - S[0]
        E = S + np.array([L * f1, L * .015, L * s.get("elbow_back", .07)])
        W = E + np.array([L * f2, L * .01, -L * s.get("wrist_fwd", .11)])
        H = W + np.array([L * f3, 0, L * s.get("hand_back", .05)])
        self.wing = dict(S=S, E=E, W=W, H=H, L=L)
        tip = W + (H - W) * 1.0 + np.array([(half - H[0]) * .35, 0, L * .06])
        self.bone("root", None, (0, 0, 0)); self.bone("body", "root", (0, 0, 0))
        self.bone("neck1", "body", self.neck0)
        self.bone("neck2", "neck1", self.neck0 * .5 + self.head0 * .5)
        self.bone("head", "neck2", self.head0)
        self.bone("jaw", "head", self.face + np.array([0, -s["beak"]["d"] * .2, self.HL * .15]))
        for n, sg in (("R", 1), ("L", -1)):
            m = np.array([sg, 1, 1])
            self.bone("sh" + n, "body", S * m); self.bone("el" + n, "sh" + n, E * m)
            self.bone("wr" + n, "el" + n, W * m); self.bone("tip" + n, "wr" + n, tip * m)
        self.tail0 = np.array([0, BH * .10, BL * .47])
        self.bone("tail", "body", self.tail0)
        self.bone("tail2", "tail", self.tail0 + np.array([0, 0, s["tail"]["l"] * .5]))
        for n, sg in (("R", 1), ("L", -1)):
            hip = np.array([sg * BW * .22, -BH * .3, BL * .08])
            self.bone("leg" + n, "body", hip)
            self.bone("foot" + n, "leg" + n, hip + np.array([0, -BH * .12, s["leg"]["l"] + BL * .12]))

    # ---- текстуры ----
    def paint(self):
        s = self.s
        A = np.zeros((TEX, TEX, 4)); A[..., :3] = .5; A[..., 3] = 1
        Hm = np.full((TEX, TEX), .5)

        def put(tile, c, a, h):
            x, y, w, hh = tile
            A[y:y + hh, x:x + w, :3] = c; A[y:y + hh, x:x + w, 3] = a; Hm[y:y + hh, x:x + w] = h
        # тело: рядами перьев; цвет берётся в центре каждого пера, поэтому узор «перьевой», а не заливка
        x, y, w, h = T_BODY
        v, u = np.mgrid[0:h, 0:w]
        a, sv = (u + .5) / w, (1 - (v + .5) / h) * 3
        dens = np.where(sv > 2, 26, np.where(sv > 1, 22, 13)) * s.get("scale_dens", 1)
        acc = [0]
        ss = np.linspace(0, 3, 3001)
        dd = np.where(ss > 2, 26, np.where(ss > 1, 22, 13)) * s.get("scale_dens", 1)
        cum = np.concatenate([[0], np.cumsum((dd[1:] + dd[:-1]) / 2 * np.diff(ss))])
        r = np.interp(sv, ss, cum)
        na = np.where(sv > 2, 13, np.where(sv > 1, 12, 13)) * s.get("scale_dens", 1)
        best_c = np.zeros((h, w, 3)); best_h = np.full((h, w), -1.)
        del acc, dens
        for k in (0, 1, 2):      # перо ряда ri накрывает ряды, что ближе к хвосту (меньше r)
            ri = np.floor(r) + k
            off = (ri % 2) * .5
            ci = np.floor(a * na + off)
            ax = (a * na + off - ci) * 2 - 1
            tt = (ri + .15 - r) / 1.9 + .5 * 0
            cover = (tt > 0) & (tt < 1) & (np.abs(ax) < np.sqrt(np.clip(1 - (np.clip(tt - .55, 0, 1) / .45) ** 2, 0, 1)) * 1.02)
            sc = np.interp(np.clip(ri - .2, 0, cum[-1]), cum, ss)
            ac = np.clip((ci - off + .5) / na, 0, 1)
            cc = self.bodycol(sc, ac)
            bar = np.sin((tt * 9 - np.abs(ax) * 2.2) * 2 * math.pi)
            j = vnoise(ri * 7.3, ci * 3.1, 11)
            cc = cc * (.9 + .10 * j + .05 * bar + .10 * tt - .22 * np.exp(-((np.abs(ax) - 1) / .22) ** 2) * .6 - .16 * st(.86, 1, tt))[..., None]
            hh = .25 + .55 * tt * (1 - .35 * ax ** 2) + .05 * bar + .1 * np.exp(-(ax / .1) ** 2)
            m = cover & (best_h < 0)
            best_c[m] = cc[m]; best_h[m] = hh[m]
        m = best_h < 0
        best_c[m] = (self.bodycol(sv, a) * .8)[m]; best_h[m] = .2
        if s.get("bare_head"):   # голая кожа (кондор)
            k = st(2.0, 2.1, sv)
            sk = self.bodycol(sv, a) * (.9 + .12 * vnoise(sv * 60, a * 50, 3))[..., None]
            best_c = mix(best_c, k, 0) + sk * k[..., None]; best_h = best_h * (1 - k) + k * (.5 + .2 * vnoise(sv * 45, a * 40, 4))
        put(T_BODY, np.clip(best_c, 0, 1), 1, best_h)
        wg, tl = s["wing"], s["tail"]
        tipk = {"slotted": ("round", .42), "pointed": ("point", 0), "sickle": ("point", 0)}.get(wg["type"], ("round", 0))
        put(T_PRIM, *feather_tile(128, 512, wg["prim"], tipk[0], -.42, seed=1, notch=tipk[1], fray=.35))
        put(T_SEC, *feather_tile(128, 512, wg["sec"], "round", -.25, seed=2, fray=.35))
        put(T_TAIL, *feather_tile(128, 512, tl["c"], tl.get("tip", "round"), 0, seed=3, fray=.35))
        put(T_TAILO, *feather_tile(128, 512, tl.get("co", tl["c"]), tl.get("tip", "round"), -.4, seed=4, fray=.35))
        put(T_COVG, *feather_tile(128, 256, wg.get("covg", lambda t, x: fill(t.shape, "#ffffff")), "round", -.1, seed=5, fray=.5))
        put(T_COVM, *feather_tile(128, 256, wg.get("covm", lambda t, x: fill(t.shape, "#ffffff")), "round", 0, seed=6, fray=.6))
        white = lambda t, x: fill(t.shape, "#ffffff") * (.80 + .2 * st(.2, .9, t))[..., None]
        put(T_CONT, *feather_tile(128, 256, white, "round", 0, pale=.1, seed=7, fray=1.3))
        put(T_CONT2, *feather_tile(128, 256, white, "round", 0, pale=.1, seed=8, fray=1.6))
        for tile, key in ((T_SPEC, "spec"), (T_SPEC2, "spec2")):
            if key in s:
                f, kw = s[key]
                put(tile, *feather_tile(tile[2], tile[3], f, **kw))
        # клюв: по горизонтали вдоль, по вертикали сверху вниз
        x, y, w, h = T_BEAK
        v, u = np.mgrid[0:h, 0:w]
        t, q = (u + .5) / w, (v + .5) / h
        c = np.clip(s["beak"]["c"](t, q), 0, 1) * (.93 + .06 * vnoise(t * 40, q * 7, 2) + .04 * vnoise(t * 9, q * 26, 6))[..., None]
        put(T_BEAK, c, 1, .5 + .05 * vnoise(t * 60, q * 9, 2))
        x, y, w, h = T_LEG
        v, u = np.mgrid[0:h, 0:w]
        t, q = (u + .5) / w, (v + .5) / h
        ring = np.abs(np.sin(q * 14 * math.pi)); hexa = np.abs(np.sin(t * 8 * math.pi))
        put(T_LEG, fill((h, w), s["leg"]["c"]) * (.72 + .24 * ring + .08 * hexa)[..., None], 1, .3 + .5 * ring * (.6 + .4 * hexa))
        # глаз: радужка и зрачок
        x, y, w, h = T_EYE
        v, u = np.mgrid[0:h, 0:w]
        d = np.hypot((u + .5) / w * 2 - 1, (v + .5) / h * 2 - 1); an = np.arctan2(v - h / 2, u - w / 2)
        iris = rgb(s["eye"]["c"])
        c = iris * (.75 + .35 * vnoise(an * 9, d * 3, 3) * .5 + .25 * st(.2, .6, d))[..., None]
        c = mix(c, 1 - st(.40, .46, d), [.012, .012, .014]); c = mix(c, st(.74, .84, d), [.02, .018, .016])
        put(T_EYE, np.clip(c, 0, 1), 1, .5)
        x, y, w, h = T_WHITE
        A[0:64, 960:1024, :3] = 1
        self.albedo = np.clip(A, 0, 1)
        gy, gx = np.gradient(Hm)
        k = 3.2
        n = norm(np.stack([-gx * k, gy * k, np.ones_like(gx)], -1))
        self.normal = n * .5 + .5

    # ---- тело ----
    def bodyweights(self, s):
        s = np.asarray(s, float)
        J = np.zeros(s.shape + (4,), int); W = np.zeros(s.shape + (4,))
        b = self.bidx
        k1, k2, k3 = st(.85, 1.35, s), st(1.35, 1.75, s), st(1.85, 2.2, s)
        J[..., 0], J[..., 1], J[..., 2], J[..., 3] = b["body"], b["neck1"], b["neck2"], b["head"]
        W[..., 0] = 1 - k1; W[..., 1] = k1 * (1 - k2); W[..., 2] = k1 * k2 * (1 - k3); W[..., 3] = k1 * k2 * k3
        tb = 1 - st(0, .18, s)
        J[..., 1] = np.where(tb > 0, b["tail"], J[..., 1]); W[..., 1] = np.where(tb > 0, tb * .7, W[..., 1]); W[..., 0] -= np.where(tb > 0, tb * .7, 0)
        return J, W

    def build_body(self):
        rs, cs = (34, 20) if self.lo else (84, 40)
        s = np.concatenate([np.linspace(0, 1, rs // 3, endpoint=False), np.linspace(1, 2, rs // 4, endpoint=False), np.linspace(2, 3, rs - rs // 3 - rs // 4)])
        th = np.linspace(-math.pi, math.pi, cs)
        S, Th = np.meshgrid(s, th, indexing="ij")
        P, N, _ = self.surf(S, Th)
        J, W = self.bodyweights(S)
        a = np.abs(Th) / math.pi
        U = uv(T_BODY, a, 1 - S / 3)
        I = np.array(grid_idx(len(s), cs)).reshape(-1, 3)[:, ::-1]
        self.body.add(P.reshape(-1, 3), N.reshape(-1, 3), U.reshape(-1, 2), 1., J.reshape(-1, 4), W.reshape(-1, 4), self.orient(P.reshape(-1, 3), N.reshape(-1, 3), I))
        for e, nz in ((0, 1.), (-1, -1.)):       # заглушки
            c = P[e].mean(0); ring = P[e]
            PP = np.vstack([c, ring]); n = len(ring)
            I = np.array([[0, i + 1, (i + 1) % n + 1] for i in range(n)])
            NN = np.tile([0, 0, nz], (n + 1, 1)).astype(float)
            UU = np.vstack([uv(T_BODY, .3, 1 - s[e] / 3)[None], U[e]])
            self.body.add(PP, NN, UU, 1., J[e][0], W[e][0], self.orient(PP, NN, I))

    @staticmethod
    def orient(P, N, I):
        I = np.asarray(I).reshape(-1, 3)
        fn = np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]])
        bad = np.sum(fn * (N[I[:, 0]] + N[I[:, 1]] + N[I[:, 2]]), 1) < 0
        I = I.copy(); I[bad] = I[bad][:, ::-1]
        return I

    # ---- перо-карточка ----
    def card(self, root, d, side, nrm, L, w, tile, col, J, W, bend=.0, seg=3, cup=.12, jt=None, wt=None, x0=0., nmix=1., m=None):
        """root — очин, d — направление, side — вправо по перу, nrm — лицевая нормаль."""
        t = np.linspace(0, 1, seg + 1)
        xs = np.array([-1., 0, 1.]) if not self.lo or seg > 3 else np.array([-1., 1.])
        T, X = np.meshgrid(t, xs, indexing="ij")
        ctr = np.asarray(root) + d * (T[..., None] * L) + nrm * ((bend * L * T ** 2)[..., None])
        P = ctr + side * ((X * w * .5)[..., None]) - nrm * ((cup * w * X ** 2 * .5)[..., None])
        N = norm(nrm - d * (2 * bend * T)[..., None] + side * (cup * X * 1.2)[..., None])
        J2 = np.broadcast_to(np.asarray(J, int), T.shape + (4,)).copy(); W2 = np.broadcast_to(np.asarray(W, float), T.shape + (4,)).copy()
        if jt is not None:   # к вершине — другая кость (гнётся)
            k = st(.35, 1, T)[..., None] * wt
            W2 = W2 * (1 - k); J2[..., 3] = jt; W2[..., 3] += k[..., 0]
        C = np.asarray(col, float)
        C = np.broadcast_to(C, T.shape + (3,))
        (m or self.feat).add(P.reshape(-1, 3), N.reshape(-1, 3), uv(tile, X * .5 + .5, T).reshape(-1, 2), C.reshape(-1, 3), J2.reshape(-1, 4), W2.reshape(-1, 4), grid_idx(seg + 1, len(xs)))

    def build_contour(self):
        if self.lo or self.s.get("contour") is False:   # у мелкой стаи хватает перьев на текстуре
            return
        rows = [(0.03, 1.0, 5 if self.lo else 15, 9 if self.lo else 21), (1.03, 1.98, self.s.get("neck_rows", 9) // (3 if self.lo else 1), 7 if self.lo else 15),
                (2.02, 2.9 if self.s.get("face") != "owl" else 2.72, 3 if self.lo else 13, 7 if self.lo else 17)]
        for s0, s1, nr, na in rows:
            if s0 > 2 and self.s.get("bare_head"):
                continue
            for i in range(nr):
                s = s0 + (s1 - s0) * (i + .5) / nr
                z, y, w, hu, hd = [float(f(s)) for f in self.key]
                circ = math.pi * (w + (hu + hd) / 2)
                ds = (s1 - s0) / nr
                step = abs(float(self.key[0](min(s + ds / 2, 3))) - float(self.key[0](max(s - ds / 2, 0))))
                L = max(step * 2.3, circ / na * 1.5) * self.s.get("fluff", 1.)
                for j in range(na):
                    th = -math.pi + 2 * math.pi * (j + .5 * (i % 2) + self.rng.uniform(-.15, .15)) / na
                    P, N, D = self.surf(s, th)
                    a = abs((th + math.pi) % (2 * math.pi) - math.pi) / math.pi
                    c = lin(self.bodycol(np.array(s), np.array(a))) * self.rng.uniform(.88, 1.1)
                    d = norm(-D * 1.0 + N * self.s.get("ruffle", .13) + np.array([0, 0, 0]))
                    side = norm(np.cross(N, d)); nn = norm(np.cross(d, side)); nn = nn if nn @ N > 0 else -nn
                    J, W = self.bodyweights(s)
                    self.card(P - N * L * .02, d, side, nn, L * self.rng.uniform(.9, 1.15), circ / na * 1.95, T_CONT if (i + j) % 2 else T_CONT2,
                              np.stack([c * .93, c, c * 1.04])[..., None, :] if False else c, J, W, bend=-.10, seg=2, cup=.25)

    # ---- трубка по точкам ----
    def tube(self, m, pts, rad, tile, col, J, W, n=8, flat=1.):
        pts = np.asarray(pts, float); rad = np.asarray(rad, float)
        d = norm(np.gradient(pts, axis=0))
        ref = np.array([0, 1., 0]) if abs(d[0][1]) < .9 else np.array([1., 0, 0])
        th = np.linspace(0, 2 * math.pi, n)
        P, N = [], []
        for p, r, q in zip(pts, rad, d):
            a = norm(np.cross(ref, q)); b = np.cross(q, a)
            nn = np.cos(th)[:, None] * a + np.sin(th)[:, None] * b
            N.append(nn); P.append(p + np.cos(th)[:, None] * a * r + np.sin(th)[:, None] * b * r * flat)
        P, N = np.array(P), np.array(N)
        T, U = np.meshgrid(np.linspace(0, 1, len(pts)), th / (2 * math.pi), indexing="ij")
        J = np.asarray(J); W = np.asarray(W)
        if J.ndim == 2:
            J, W = np.repeat(J[:, None], n, 1).reshape(-1, 4), np.repeat(W[:, None], n, 1).reshape(-1, 4)
        P, N = P.reshape(-1, 3), N.reshape(-1, 3)
        m.add(P, N, uv(tile, U, T).reshape(-1, 2), col, J, W, self.orient(P, N, grid_idx(len(pts), n)))

    # ---- клюв ----
    def build_beak(self):
        b = self.s["beak"]
        l, d, w, hook = b["l"], b["d"], b["w"], b.get("hook", 0)
        n, m = (8, 9) if self.lo else (22, 17)
        t = np.linspace(0, 1, n) ** .85
        p = b.get("pow", 1.6); arch = b.get("arch", 0.); bent = b.get("bent", 0.)
        cy = -hook * d * t ** 3 - bent * l * st(.35, 1, t) + arch * d * np.sin(t * math.pi) * .5
        cz = -l * t * (1 - .12 * min(hook, 1) * t ** 4) + bent * l * .25 * st(.5, 1, t)
        r = (1 - t ** p * (1 - b.get("tip", .06)))
        o = self.face + np.array([0, 0, self.HL * .05])
        jh, jj = [self.bidx["head"], 0, 0, 0], [self.bidx["jaw"], self.bidx["head"], 0, 0]
        th = np.linspace(-math.pi / 2, math.pi / 2, m)
        T, Th = np.meshgrid(t, th, indexing="ij")
        up = b.get("up", .58)
        ridge = b.get("ridge", 1.25)
        X = w * .5 * r[:, None] * np.sin(Th); Y = cy[:, None] + d * up * r[:, None] * np.cos(Th) ** (1 / ridge)
        P = np.stack([X, Y, np.repeat(cz[:, None], m, 1)], -1) + o
        N = norm(np.stack([np.sin(Th) / w, np.cos(Th) / (d * up * 2), -.15 * np.ones_like(Th)], -1))
        I = self.orient(P.reshape(-1, 3), N.reshape(-1, 3), grid_idx(n, m))
        U = uv(T_BEAK, T, np.abs(Th) / math.pi * 1.1)
        self.hard.add(P.reshape(-1, 3), N.reshape(-1, 3), U.reshape(-1, 2), 1., jh, [1, 0, 0, 0], I)
        # нижняя челюсть короче и прямее
        k = b.get("low", .9 if hook > .3 else .97)
        dn = 1 - up; pouch = b.get("pouch", 0.)
        cy2 = -bent * l * st(.35, 1, t) * 1.0 + arch * d * np.sin(t * math.pi) * .5 - .04 * d
        cz2 = -l * k * t + bent * l * .25 * st(.5, 1, t)
        sag = pouch * d * np.sin(np.clip(t * 1.05, 0, 1) * math.pi) ** .7
        X = w * .47 * r[:, None] * np.sin(Th); Y = cy2[:, None] - (d * dn * r + sag)[:, None] * np.cos(Th)
        P = np.stack([X, Y, np.repeat(cz2[:, None], m, 1)], -1) + o
        N = norm(np.stack([np.sin(Th) / w, -np.cos(Th) / (d * dn * 2 + 1e-6), -.1 * np.ones_like(Th)], -1))
        I = self.orient(P.reshape(-1, 3), N.reshape(-1, 3), grid_idx(n, m))
        U = uv(T_BEAK, T, 1 - np.abs(np.abs(Th) / math.pi * .8))
        self.hard.add(P.reshape(-1, 3), N.reshape(-1, 3), U.reshape(-1, 2), 1., jj, [1, 0, 0, 0], I)

    # ---- глаза ----
    def owl_eye(self, sg):
        """Глаза совы смотрят вперёд: центр лицевого диска на плоской передней части головы."""
        return self.face + np.array([sg * self.HW * .235, self.HH * .13, -self.HL * .01]), norm(np.array([sg * .24, .03, -1.]))

    def build_eyes(self):
        e = self.s["eye"]
        r = e["r"]
        owl = self.s.get("face") == "owl"
        J, W = [self.bidx["head"], 0, 0, 0], [1, 0, 0, 0]
        n = 7 if self.lo else 14
        for sg in (1, -1):
            if owl:
                P, N = self.owl_eye(sg)
                c = P + N * r * .1
            else:
                P, N, _ = self.surf(e.get("s", 2.62), sg * e.get("th", 1.22))
                N = norm(N + np.array([0, 0, -.25]))
                c = P - N * r * .45
            a = norm(np.cross([0, 1, 0], N)); b = np.cross(N, a)
            ph, th = np.meshgrid(np.linspace(0, math.pi * .62, n), np.linspace(0, 2 * math.pi, n * 2), indexing="ij")
            nn = np.cos(ph)[..., None] * N + np.sin(ph)[..., None] * (np.cos(th)[..., None] * a + np.sin(th)[..., None] * b)
            PP = c + nn * r
            q = np.sin(np.minimum(ph, math.pi / 2)) * .5
            U = uv(T_EYE, .5 + q * np.cos(th), .5 + q * np.sin(th))
            PP, nn = PP.reshape(-1, 3), nn.reshape(-1, 3)
            self.hard.add(PP, nn, U.reshape(-1, 2), 1., J, W, self.orient(PP, nn, grid_idx(n, n * 2)))
            if self.lo:
                continue
            # веко — кольцо вокруг глаза
            col = lin(rgb(e.get("ring", "#1a1614")))
            k = np.linspace(0, 2 * math.pi, 22)
            pts = c + N * r * .32 + (np.cos(k)[:, None] * a + np.sin(k)[:, None] * b) * r * 1.0
            self.tube(self.hard, pts, np.full(len(k), r * e.get("lid", .2)), T_WHITE, col, J, W, 7)

    # ---- крылья ----
    def build_wings(self):
        s, w = self.s, self.wing
        wg = s["wing"]
        S, E, Wr, H, L = w["S"], w["E"], w["W"], w["H"], w["L"]
        typ = wg["type"]
        chord = wg["chord"]
        ns = (wg.get("ns", 12) + 1) // (2 if self.lo else 1); npr = 6 if self.lo else 10
        seg = 3 if self.lo else 8
        up = np.array([0, 1., 0])
        for n, sg in (("R", 1), ("L", -1)):
            m = np.array([sg, 1, 1.]); b = self.bidx
            jb, js, je, jw, jt = b["body"], b["sh" + n], b["el" + n], b["wr" + n], b["tip" + n]
            fe = []   # маховые: корень, направление, длина, ширина, тайл, кости
            for i in range(ns):         # второстепенные — от тела к кисти
                q = (i + .3) / ns
                arm = np.linalg.norm(E - S); fore = np.linalg.norm(Wr - E); tot = arm * .75 + fore
                dd = q * tot
                if dd < arm * .75:
                    k = .25 + dd / arm; root = S + (E - S) * k; J, W = [js, je, jb, 0], [.75 - .25 * k, .25 * k, .25 * (1 - k), 0]
                    W = [W[0], W[1], 1 - W[0] - W[1], 0]
                else:
                    k = (dd - arm * .75) / fore; root = E + (Wr - E) * k; J, W = [je, js, jw, 0], [1 - max(0, .5 - k * 2) - max(0, k - .8), max(0, .5 - k * 2), max(0, k - .8), 0]
                ang = -.20 + .30 * q            # наклон наружу
                d = norm(np.array([math.sin(ang), 0, math.cos(ang)]))
                Ln = chord * (wg.get("sec_in", .92) + (1 - wg.get("sec_in", .92)) * q) * (.97 + .03 * math.sin(i * 2.4))
                fe.append((root, d, Ln, max(tot / ns * 2.5, Ln * .2), T_SEC, J, W, 0, i))
            pl = {"pointed": lambda q: .50 + .50 * q ** 1.15, "sickle": lambda q: .34 + .66 * q ** 1.25, "slotted": lambda q: .74 + .34 * math.sin(min(q * 1.32, 1.36) * math.pi / 2 * 1.02) - .22 * st(.72, 1, np.array(q)),
                  "round": lambda q: .78 + .28 * math.sin(q * math.pi * .72) - .10 * q, "long": lambda q: .36 + .64 * q ** 1.4}[typ]
            a0, a1 = {"pointed": (.16, 1.34), "sickle": (.2, 1.30), "slotted": (.10, 1.42), "round": (.1, 1.40), "long": (.14, 1.40)}[typ]
            tipx = self.half
            qs = [(i + .5) / npr for i in range(npr)]
            reach = max((pl(q) * math.sin(a0 + (a1 - a0) * q ** 1.05), q) for q in qs)
            root_r = Wr + (H - Wr) * reach[1]
            Lm = (tipx - root_r[0]) / reach[0]
            for i, q in enumerate(qs):       # первостепенные — веером от кисти
                root = Wr + (H - Wr) * q
                ang = a0 + (a1 - a0) * q ** 1.05
                d = norm(np.array([math.sin(ang), 0, math.cos(ang)]))
                Ln = float(Lm * pl(q))
                bw = max(0, .45 - q * 1.6)
                fe.append((root, d, Ln, Ln * wg.get("pw", .17) * (1.25 if typ in ("slotted", "round") else 1), T_PRIM, [jw, je, 0, 0], [1 - bw, bw, 0, 0], 1, ns + i))
            N = len(fe)
            colp = lambda key, dflt: lin(rgb(wg.get(key, dflt)))
            tc, uc = wg.get("lesser", "#808080"), wg.get("under", None)
            for root, d, Ln, wd, tile, J, W, pr, i in fe:
                y = (N - i) * L * .0011
                bend = .05 if typ == "slotted" and pr else -.04
                self.card((root + [0, y, 0]) * m, d * m, np.array([d[2] * 1., 0, -d[0]]) * m * 1., up, Ln, wd, tile, 1., J, W, bend=bend, seg=seg, cup=.10, jt=jt if pr else None, wt=.8 if pr else 0)
            # кроющие: сверху 3 ряда, снизу 2
            rows = [(.52, 1.12, T_COVG, "covg_c", 1), (.34, 1.05, T_COVM, "covm_c", 1), (.21, 1.0, T_COVM, "covm_c", 1), (.46, 1.1, T_CONT, "under", -1), (.28, 1.05, T_CONT, "under", -1)]
            for ri, (lk, wk, tile, ck, top) in enumerate(rows):
                if self.lo and ri in (2, 4):
                    continue
                for root, d, Ln, wd, _, J, W, pr, i in fe:
                    k = lk * (.72 if pr else 1) * (1 - .35 * pr * (i - ns) / npr)
                    LL = max(Ln, chord * .6) * k if not pr else min(Ln, chord * 1.1) * k
                    y = top * L * (.006 + .004 * (2 - ri if top > 0 else 4 - ri) + .0008 * (N - i) * 1) + top * L * .003 * ri * 1
                    c = colp(ck, wg.get("under", "#ffffff") if top < 0 else "#ffffff") * self.rng.uniform(.92, 1.06)
                    dd = norm(d + np.array([0, 0, .25 if pr else 0]))
                    self.card((root + [0, y, -L * .012]) * m, dd * m, np.array([dd[2], 0, -dd[0]]) * m, up * top, LL, max(wd * wk, LL * .33), tile, c, J, W, bend=-.10, seg=2, cup=.22)
            # мясистая передняя часть: плоский профиль по костям
            ns_ = 10 if self.lo else 26
            path = np.array([S * [0.35, 1, 1], S, S * .5 + E * .5, E * .75 + Wr * .25, E * .35 + Wr * .65, Wr, Wr * .5 + H * .5, H, H + (H - Wr) * .25])
            lead = np.array([S[2] - chord * .10, S[2] - chord * .16, min(S[2], E[2]) - chord * .13, (E * .7 + Wr * .3)[2] - chord * .20, (E * .35 + Wr * .65)[2] - chord * .14, Wr[2] - chord * .08, (Wr * .5 + H * .5)[2] - chord * .055, H[2] - chord * .03, H[2] + chord * .02])
            thick = np.array([.13, .15, .13, .11, .09, .075, .05, .03, .006]) * chord * wg.get("thick", 1.)
            deep = np.array([.40, .42, .40, .36, .30, .24, .17, .10, .02]) * chord
            q = np.linspace(0, 1, ns_); kq = np.linspace(0, 1, len(path))
            px, py = PchipInterpolator(kq, path[:, 0])(q), PchipInterpolator(kq, path[:, 1])(q)
            lz, tk, dp = PchipInterpolator(kq, lead)(q), PchipInterpolator(kq, thick)(q), PchipInterpolator(kq, deep)(q)
            cc = 9 if self.lo else 15
            th = np.linspace(0, 2 * math.pi, cc)
            fx = (1 - np.cos(th)) / 2          # 0 — передняя кромка, 1 — задняя
            prof = np.sin(th) * (1 - fx) ** .6 * 1.3 * (fx + .02) ** .15
            P = np.stack([np.repeat(px[:, None], cc, 1), py[:, None] + tk[:, None] * .5 * prof * np.where(prof > 0, 1.15, .7), lz[:, None] + dp[:, None] * fx], -1)
            dq, dt = np.gradient(P, axis=0), np.gradient(P, axis=1)
            NN = norm(np.cross(dt, dq)); NN[:, 0] = NN[:, -1] = [0, 0, -1]
            ce = P.mean(1, keepdims=True); NN = np.where((np.sum(NN * (P - ce), -1) < 0)[..., None], -NN, NN)
            bx = np.array([S[0] * .35, S[0], E[0], Wr[0], H[0]])
            J = np.tile([js, je, jw, jb], (ns_, 1)); W = np.zeros((ns_, 4))
            for i, x in enumerate(px):
                ws = [1 - st(bx[0], bx[1], x), 0, 0, 0]
                k1 = float(st(bx[2] - L * .05, bx[2] + L * .05, x)); k2 = float(st(bx[3] - L * .04, bx[3] + L * .04, x))
                W[i] = [(1 - ws[0]) * (1 - k1), (1 - ws[0]) * k1 * (1 - k2), (1 - ws[0]) * k1 * k2, ws[0]]
            PP, NP = (P * m).reshape(-1, 3), (NN * m).reshape(-1, 3)
            tcol, ucol = lin(rgb(tc)), lin(rgb(uc or tc))
            cv = np.where((np.sin(th) >= 0)[None, :, None], tcol, ucol); cv = np.broadcast_to(cv, P.shape).reshape(-1, 3)
            self.body.add(PP, NP, uv(T_WHITE, .5, .5), cv, np.repeat(J[:, None], cc, 1).reshape(-1, 4), np.repeat(W[:, None], cc, 1).reshape(-1, 4), self.orient(PP, NP, grid_idx(ns_, cc)))
            # мелкие кроющие по передней части — чешуя перьев
            rr, cn = (2, 8) if self.lo else (6, 24)
            for tb, colr in ((1, tc), (-1, uc or tc)):
                base = lin(rgb(colr))
                for r in range(rr):
                    f = .06 + .78 * r / max(rr - 1, 1)
                    for c in range(cn):
                        q0 = (c + .5 * (r % 2) + .3) / cn * .94
                        x0, y0 = float(np.interp(q0, q, px)), float(np.interp(q0, q, py)); z0 = float(np.interp(q0, q, lz) + np.interp(q0, q, dp) * f)
                        t0 = float(np.interp(q0, q, tk)); h0 = math.sin(math.acos(1 - 2 * f)) * (1 - f) ** .6 * 1.3 * (f + .02) ** .15
                        i = int(np.clip(round(q0 * (ns_ - 1)), 0, ns_ - 1))
                        LL = float(np.interp(q0, q, dp)) * .52 + chord * .03
                        p = np.array([x0, y0 + tb * t0 * .5 * h0 * (1.15 if tb > 0 else .7), z0])
                        an = .1 + q0 * .55; d = norm(np.array([math.sin(an), -tb * .16, math.cos(an)]))
                        cl = base * self.rng.uniform(.86, 1.12)
                        self.card(p * m, d * m, norm(np.array([d[2], 0, -d[0]])) * m, norm(np.array([0, tb, .12])), LL, L / cn * 2.1 * .75, T_CONT if c % 2 else T_CONT2, cl, J[i], W[i], bend=-.04, seg=2, cup=.2)

    # ---- хвост ----
    def build_tail(self):
        t = self.s["tail"]
        n = t.get("n", 12) // (2 if self.lo else 1)
        l, w, fan = t["l"], t["w"], t.get("fan", .32)
        o = self.tail0
        J, W, jt = [self.bidx["tail"], 0, 0, 0], [1, 0, 0, 0], self.bidx["tail2"]
        shape = t.get("shape", "round")
        for i in range(n):
            q = (i + .5) / n * 2 - 1
            k = {"round": 1 - .10 * q * q, "square": 1, "fork": .55 + .45 * abs(q) ** 1.3, "wedge": 1 - .38 * abs(q) ** 1.1, "long": 1 - .72 * abs(q) ** .8, "short": 1 - .05 * q * q}[shape]
            an = q * fan
            d = norm(np.array([math.sin(an), t.get("droop", -.04), math.cos(an)]))
            side = norm(np.array([math.cos(an), 0, -math.sin(an)])) * (1 if q > 0 else -1)
            y = (1 - abs(q)) * l * .012
            self.card(o + np.array([q * self.BW * .10, y, 0]), d, side, np.array([0, 1., 0]), l * k, w, T_TAIL if abs(q) < .6 else T_TAILO, 1., J, W, bend=t.get("bend", -.03), seg=4 if self.lo else 8, cup=.08, jt=jt, wt=.8)
        if self.lo:
            return
        for top, key in ((1, "cov"), (-1, "ucov")):
            c0 = lin(rgb(t.get(key, t.get("cov", "#808080"))))
            for r, (kl, nn) in enumerate(((.42, 9), (.27, 8))):
                for i in range(nn):
                    q = (i + .5) / nn * 2 - 1; an = q * fan * .9
                    d = norm(np.array([math.sin(an), 0, math.cos(an)]))
                    Lc = min(l, self.BL * .9) * kl + self.BL * .08
                    self.card(o + np.array([q * self.BW * .12, top * (self.BH * .07 + r * self.BH * .015), -self.BL * .06]), d, np.array([math.cos(an), 0, -math.sin(an)]), np.array([0, float(top), 0]),
                              Lc, max(w * 1.1, self.BW * .16), T_CONT, c0 * self.rng.uniform(.9, 1.08), J, W, bend=-.08, seg=2, cup=.2)

    # ---- лапы ----
    def build_legs(self):
        g = self.s["leg"]
        l, r = g["l"], g["r"]
        BL, BH, BW = self.BL, self.BH, self.BW
        n = 5 if self.lo else 9
        for nm, sg in (("R", 1), ("L", -1)):
            jl, jf, jb = self.bidx["leg" + nm], self.bidx["foot" + nm], self.bidx["body"]
            hip = self.bones[jl][2]; ank = hip + np.array([0, -BH * .12, BL * .12]); ft = self.bones[jf][2]
            th = np.linspace(0, 1, 6)
            pts = hip + (ank - hip) * th[:, None] + np.array([0, BH * .06, 0]) * (1 - th[:, None])
            thick = g.get("thigh", .16) * BW
            c = lin(self.bodycol(np.array(.35), np.array(.9)))
            self.tube(self.body, pts, thick * (1.0 - .75 * th ** 1.5), T_WHITE, c, [jl, jb, 0, 0], [.8, .2, 0, 0], 9)
            self.tube(self.hard, ank + (ft - ank) * th[:, None], r * (1.1 - .25 * np.sin(th * math.pi)), T_LEG, 1., [jl, 0, 0, 0], [1, 0, 0, 0], n)
            tl = g["toe"]
            spread = (-.34, 0., .34, 3.05) if not g.get("zygo") else (-.25, .25, 2.7, 3.5)
            tips = []
            for a in spread:
                back = abs(a) > 1.5
                q = np.linspace(0, 1, 6)
                d = np.array([math.sin(a) * sg, 0, math.cos(a)])
                k = tl * (.62 if back else 1)
                curl = g.get("curl", .5)
                pts = ft + d * (k * q)[:, None] * (1 - .25 * curl * q[:, None]) + np.array([0, -1, 0]) * (curl * k * .55 * q ** 2)[:, None]
                tips.append(pts)
                self.tube(self.hard, pts, r * .72 * (1.0 - .35 * q), T_LEG, 1., [jf, 0, 0, 0], [1, 0, 0, 0], n)
                cl = g.get("claw", .25) * tl
                e = norm(pts[-1] - pts[-2]); down = np.array([0, -1., 0]) - e * .3
                cp = pts[-1] + e * (cl * .8 * q)[:, None] + down * (cl * .65 * q ** 2)[:, None]
                self.tube(self.hard, cp, r * .55 * (1 - q) ** .8 + r * .02, T_WHITE, lin(rgb(g.get("claw_c", "#1c1815"))), [jf, 0, 0, 0], [1, 0, 0, 0], n)
            if g.get("web"):           # плавательная перепонка
                c = lin(rgb(g["c"])) * .9
                for a, b in ((0, 1), (1, 2)):
                    A, B = tips[a], tips[b]
                    P = np.concatenate([A, B]); k = len(A)
                    I = [x for i in range(k - 1) for x in (i, i + 1, i + k, i + k, i + 1, i + k + 1)]
                    self.feat.add(P, [0, 1, 0], uv(T_WHITE, .5, .5), c, [jf, 0, 0, 0], [1, 0, 0, 0], I)

    # ---- особые приметы ----
    def extras(self):
        s = self.s
        hj, w1 = [self.bidx["head"], 0, 0, 0], [1, 0, 0, 0]
        if s.get("face") == "owl":      # лицевой диск: лучи перьев вокруг глаз
            disc, rim = lin(rgb(s["disc"][0])), lin(rgb(s["disc"][1]))
            for sg in (1, -1):
                c, N = self.owl_eye(sg)
                a = norm(np.cross([0, 1, 0], N)); b = np.cross(N, a)
                R = self.HW * s.get("disc_r", .30)
                rings = ((.42, 1.0, 14, disc * .92), (.62, 1.05, 18, disc), (.86, .95, 24, rim)) if not self.lo else ((.5, 1.1, 9, disc),)
                for ri, (r0, ll, nn, col) in enumerate(rings):
                    for i in range(nn):
                        th = 2 * math.pi * (i + .5 * (ri % 2)) / nn
                        d = np.cos(th) * a + np.sin(th) * b
                        if (d[0] * sg) < -.86 and ri == 2:
                            continue
                        dd = norm(d + N * (.10 - .30 * ri))
                        side = norm(np.cross(N, dd))
                        root = c + d * R * r0 * .8 + N * R * (.16 - .13 * ri)
                        self.card(root, dd, side, norm(N * 1. + d * .15), R * ll * (.75 if ri < 2 else .5), R * 5.6 / nn, T_CONT, col * self.rng.uniform(.9, 1.06), hj, w1, bend=-.18, seg=2, cup=.12)
        cr = s.get("crest")
        if cr:
            o = np.array([0, float(self.key[1](cr.get("s", 2.3))) + float(self.key[3](cr.get("s", 2.3))) * .92, float(self.key[0](cr.get("s", 2.3)))])
            nn = cr["n"] // (2 if self.lo else 1)
            for i in range(nn):
                q = (i + .5) / nn * 2 - 1
                el = cr.get("el", .9) + self.rng.uniform(-.1, .1) - cr.get("drop", .25) * q * q
                yaw = q * cr.get("fan", .8)
                d = norm(np.array([math.sin(yaw), math.sin(el), math.cos(yaw) * math.cos(el)]))
                x = q * cr.get("w", .3) * self.HW
                if cr.get("pair"):
                    x = np.sign(q) * self.HW * (.24 + .1 * abs(q)); d = norm(np.array([np.sign(q) * .35, math.sin(el), math.cos(el) * .5]))
                side = norm(np.cross(d, [0, .35, 1])); n = norm(np.cross(side, d))
                self.card(o + np.array([x, -abs(x) * .25, 0]), d, side, n if n[2] < 0 else -n, cr["l"] * (1 - .25 * abs(q)) * self.rng.uniform(.9, 1.1), cr["wd"], T_SPEC if cr.get("spec") else T_CONT, 1. if cr.get("spec") else lin(rgb(cr["c"])), hj, w1, bend=cr.get("bend", -.12), seg=4, cup=.1)
        tr = s.get("train")
        if tr:                    # шлейф павлина, хвост лирохвоста
            J, W, jt = [self.bidx["tail"], 0, 0, 0], [1, 0, 0, 0], self.bidx["tail2"]
            nn = tr["n"] // (3 if self.lo else 1)
            for r in range(tr.get("rows", 1)):
                for i in range(nn):
                    q = (i + .5 * (r % 2) + .25) / nn * 2 - 1
                    an = q * tr["fan"]
                    ln = tr["l"] * (1 - .16 * r) * (1 - .12 * q * q)
                    el = tr.get("up", .03) + .02 * r
                    d = norm(np.array([math.sin(an), el, math.cos(an)]))
                    side = norm(np.array([math.cos(an), 0, -math.sin(an)]))
                    self.card(self.tail0 + np.array([q * self.BW * .2, self.BH * (.06 + .03 * r), -self.BL * .04]), d, side, np.array([0, 1., 0]), ln, tr["w"], T_SPEC, 1., J, W, bend=tr.get("bend", -.05), seg=10, cup=.08, jt=jt, wt=.9)
        ly = s.get("lyre")
        if ly:
            J, W, jt = [self.bidx["tail"], 0, 0, 0], [1, 0, 0, 0], self.bidx["tail2"]
            for sg in (1, -1):
                q = np.linspace(0, 1, 15)
                x = sg * ly["l"] * (.10 + .34 * np.sin(q * math.pi * .78) + .30 * st(.72, 1, q))
                pts = self.tail0 + np.stack([x, .10 * ly["l"] * q, ly["l"] * q], -1)
                dd = norm(np.gradient(pts, axis=0)); side = norm(np.cross([0, 1, 0], dd)) * ly["w"] * .5
                P = np.stack([pts - side, pts, pts + side], 1).reshape(-1, 3)
                T, X = np.meshgrid(q, [0, .5, 1], indexing="ij")
                k = st(.3, 1, T).reshape(-1)
                JJ = np.tile([J[0], jt, 0, 0], (len(P), 1)); WW = np.stack([1 - k * .9, k * .9, 0 * k, 0 * k], -1)
                self.feat.add(P, [0, 1, 0], uv(T_SPEC2, X if sg > 0 else 1 - X, T).reshape(-1, 2), 1., JJ, WW, grid_idx(len(q), 3))
        if s.get("knob"):        # шишка у лебедя
            th, ph = np.meshgrid(np.linspace(0, math.pi, 8), np.linspace(0, 2 * math.pi, 12), indexing="ij")
            nn = np.stack([np.sin(th) * np.cos(ph), np.cos(th), np.sin(th) * np.sin(ph)], -1)
            r = s["knob"]
            P = self.face + np.array([0, s["beak"]["d"] * .45, -r * .2]) + nn * r
            P, nn = P.reshape(-1, 3), nn.reshape(-1, 3)
            self.hard.add(P, nn, uv(T_WHITE, .5, .5), lin(rgb("#141210")), hj, w1, self.orient(P, nn, grid_idx(8, 12)))
        if s.get("ruff"):        # пуховый воротник кондора
            c = lin(rgb(s["ruff"]))
            for r in range(1 if self.lo else 4):
                nn = 10 if self.lo else 26
                for i in range(nn):
                    th = 2 * math.pi * (i + .5 * (r % 2)) / nn
                    sv = 1.02 + .13 * r
                    P, N, D = self.surf(sv, th)
                    d = norm(-D * .55 + N * .75); side = norm(np.cross(N, d))
                    J, W = self.bodyweights(sv)
                    self.card(P, d, side, norm(np.cross(d, side)), self.BW * .24, self.BW * .17, T_CONT2, c * self.rng.uniform(.9, 1.05), J, W, bend=-.3, seg=3, cup=.3)

    # ---------------------------------------------------------------- анимации
    def anims(self):
        f = self.s.get("flap", {})
        A, up = f.get("amp", .75), f.get("bias", .12)
        n = 16
        t = np.arange(n + 1) / n
        ph = t * 2 * math.pi
        out = {}

        def wing(sh_z, sh_y=0., sh_x=0., el_y=0., el_z=0., wr_y=0., wr_z=0., tip_z=0., wr_x=0.):
            """Углы правого крыла: _z — вверх, _y — назад, _x — наклон передней кромки вниз."""
            r = {}
            o = np.ones_like(np.asarray(sh_z, float) + 0 * t if np.ndim(sh_z) else t)
            for nm, sg in (("R", 1), ("L", -1)):
                r["sh" + nm] = np.stack([-sh_x * o, -sg * sh_y * o, sg * sh_z * o], -1)
                r["el" + nm] = np.stack([0 * o, -sg * el_y * o, sg * el_z * o], -1)
                r["wr" + nm] = np.stack([-wr_x * o, -sg * wr_y * o, sg * wr_z * o], -1)
                r["tip" + nm] = np.stack([0 * o, 0 * o, sg * tip_z * o], -1)
            return r
        s, c = np.sin(ph), np.cos(ph)
        rise = np.clip(-np.sin(ph - .0), 0, 1)     # подъём крыла: складывается
        fold = f.get("fold", .55)
        z = np.zeros(n + 1)
        # полёт: крыло вниз на первой половине, вверх — на второй
        if self.s.get("hover"):      # колибри: горизонтальная «восьмёрка»
            fl = wing(.18 + .35 * np.cos(2 * ph), sh_y=.95 * c, sh_x=-.75 * s, wr_y=.12 * c, wr_z=.12 * s, tip_z=.18 * s)
            body = z
        else:
            fl = wing(up + A * c, sh_y=.10 * s + .12 * rise, sh_x=.16 * s, el_y=fold * .55 * rise, el_z=-.18 * A * rise - .10 * A * s, wr_y=fold * 1.0 * rise, wr_z=-.42 * A * rise + .22 * A * np.maximum(s, 0), tip_z=.42 * A * s)
            body = -.10 * self.BH * c * f.get("bob", 1.) * 1.6
        base = {"body": np.stack([.02 * c, z, z], -1), "neck1": np.stack([-.03 * c, z, z], -1), "head": np.stack([.03 * c, z, z], -1), "tail": np.stack([.05 * s, z, z], -1), "tail2": np.stack([.06 * np.sin(ph - .8), z, z], -1)}
        tuck = {k + n_: np.stack([z + a, z, z], -1) for n_ in "RL" for k, a in (("leg", -.10), ("foot", -.55 if not self.s["leg"].get("web") else -.15))}   # лапы поджаты
        out["fly"] = (1., {**fl, **base, **tuck}, {"body": np.stack([z, body, z], -1)})
        # парение
        g = wing(f.get("glide", .10) + .035 * s, sh_y=.02 * c, wr_z=.03 * np.sin(ph - .5), tip_z=.08 + .03 * np.sin(ph * 2))
        out["glide"] = (3., {**g, **tuck, "head": np.stack([.02 * s, .10 * np.sin(ph), z], -1), "tail": np.stack([.03 * s, z, .10 * np.sin(ph - .5)], -1), "body": np.stack([z, z, .02 * s], -1)}, {})
        # пике: крылья поджаты
        d = wing(-.02 + .02 * s, sh_y=.55, el_y=.18, wr_y=.95, sh_x=.05, wr_z=-.05, tip_z=.03 * np.sin(ph * 3))
        out["dive"] = (.6, {**d, **tuck, "neck1": np.stack([z - .05, z, z], -1), "tail": np.stack([z + .02 * s, z, z], -1)}, {})
        # удар: взмах назад, лапы вперёд, клюв раскрыт
        m = 13
        tt = np.linspace(0, 1, m); hit = np.exp(-((tt - .45) / .2) ** 2); pre = np.exp(-((tt - .16) / .12) ** 2)
        zz = np.zeros(m)

        def w2(**k):
            r = {}
            for nm, sg in (("R", 1), ("L", -1)):
                r["sh" + nm] = np.stack([-k.get("x", zz), -sg * k.get("y", zz), sg * k.get("z", zz)], -1); r["wr" + nm] = np.stack([zz, -sg * k.get("wy", zz), sg * k.get("wz", zz)], -1); r["tip" + nm] = np.stack([zz, zz, sg * k.get("t", zz)], -1)
            return r
        leg = self.s["leg"].get("strike", 1.6)
        out["attack"] = (.5, {**w2(z=.15 + .75 * hit + .3 * pre, y=-.15 * hit, x=-.45 * hit, wy=.25 * pre, wz=.15 * hit, t=-.25 * hit),
                              "body": np.stack([.35 * hit - .1 * pre, zz, zz], -1), "neck1": np.stack([-.25 * hit + .25 * pre, zz, zz], -1), "head": np.stack([-.25 * hit + .1 * pre, zz, zz], -1), "jaw": np.stack([-.5 * hit, zz, zz], -1),
                              "legR": np.stack([-leg * hit, zz, zz], -1), "legL": np.stack([-leg * hit, zz, zz], -1), "footR": np.stack([-.9 * hit, zz, zz], -1), "footL": np.stack([-.9 * hit, zz, zz], -1), "tail": np.stack([.45 * hit, zz, zz], -1)}, {})
        # способность: крылья раскинуты, крик
        out["cast"] = (.7, {**w2(z=.1 + .95 * hit, y=-.22 * hit, x=-.2 * hit, wz=.2 * hit, t=.25 * hit), "body": np.stack([.28 * hit, zz, zz], -1), "head": np.stack([.18 * hit, zz, zz], -1), "neck1": np.stack([.15 * hit, zz, zz], -1),
                            "jaw": np.stack([-.65 * hit, zz, zz], -1), "tail": np.stack([-.25 * hit, zz, zz], -1)}, {})
        # падение: обмяк
        q = np.linspace(0, 1, m)
        out["death"] = (1.2, {**w2(z=.9 * st(0, .4, q) + .1 * np.sin(q * 9), y=.35 * q, wy=.5 * q, t=.4 * q), "body": np.stack([.3 * q, zz, 2.4 * q], -1), "neck1": np.stack([-.5 * st(0, .5, q), zz, zz], -1), "head": np.stack([-.4 * st(0, .5, q), .3 * q, zz], -1),
                              "legR": np.stack([-.6 * q, zz, zz], -1), "legL": np.stack([-.4 * q, zz, zz], -1)}, {})
        return out

    # ---- цвет вершин → атлас ----
    def bake_colors(self):
        """Движок не читает COLOR_0 у glTF, поэтому оттенки перьев запекаются во вторую половину атласа:
        120 окрашенных копий перьев (палитра подобрана по птице) и плашки с плавным переходом для гладких деталей."""
        SW, SH, COLS = 64, 128, 16
        A = np.concatenate([self.albedo, np.ones((TEX, TEX, 4)) * [.5, .5, .5, 1]], 1)
        N_ = np.concatenate([self.normal, np.ones((TEX, TEX, 3)) * [.5, .5, 1]], 1)
        src = {t: i for i, t in enumerate((T_CONT, T_CONT2, T_COVG, T_COVM))}
        tint, flat = [], []
        for m in (self.body, self.feat, self.hard):
            for i in range(len(m.UV)):
                c, u = np.asarray(m.C[i]), np.asarray(m.UV[i])
                x, y = u.mean(0) * TEX
                hit = next((t for t in (*src, T_WHITE) if t[0] <= x < t[0] + t[2] and t[1] <= y < t[1] + t[3]), None)
                if hit is None or np.all(c > .999):
                    m.UV[i] = u * [.5, 1]
                elif hit is T_WHITE:
                    flat.append((m, i, c))
                else:
                    tint.append((m, i, u, src[hit], c.mean(0)))
        srgb = lambda c: np.where(c <= .0031308, c * 12.92, 1.055 * np.maximum(c, 1e-9) ** (1 / 2.4) - .055)

        def small(a, t):
            x, y, w, h = t
            b = a[y:y + h, x:x + w]
            return b.reshape(SH, h // SH, SW, w // SW, -1).mean((1, 3))
        keys = sorted({(k, *np.round(srgb(np.clip(c, 0, 1)) * 200).astype(int)) for *_, k, c in tint})
        slot = {}
        if keys:
            K = np.array(keys, float); K[:, 1:] /= 200; K[:, 0] *= 5      # форма пера не смешивается
            if len(K) > 120:
                ctr, lab = kmeans2(K, 120, minit="++", seed=3, iter=25)
            else:
                ctr, lab = K, np.arange(len(K))
            for j, c in enumerate(ctr):
                members = lab == j
                if not members.any():
                    continue
                t = list(src)[int(round(c[0] / 5))]
                x, y = TEX + j % COLS * SW, j // COLS * SH
                a = small(self.albedo, t)
                A[y:y + SH, x:x + SW, :3] = np.clip(srgb(lin(a[..., :3]) * lin(np.clip(c[1:], 0, 1))), 0, 1); A[y:y + SH, x:x + SW, 3] = a[..., 3]
                N_[y:y + SH, x:x + SW] = small(self.normal, t)
            slot = {k: int(l) for k, l in zip(keys, lab)}
        for m, i, u, k, c in tint:
            j = slot[(k, *np.round(srgb(np.clip(c, 0, 1)) * 200).astype(int))]
            t = list(src)[k]
            q = (u * TEX - [t[0], t[1]]) / [t[2], t[3]]
            m.UV[i] = (np.array([TEX + j % COLS * SW, j // COLS * SH]) + np.clip(q, .02, .98) * [SW, SH]) / [2 * TEX, TEX]
        x0, y0, cells = TEX, TEX - SH, {}                                  # нижний ряд: 8 перьев и 128 плашек
        for m, i, c in flat:                                               # плашка 16×32: сверху один цвет, снизу другой
            lum = c.sum(1); a, b = c[lum.argmin()], c[lum.argmax()]
            key = (*np.round(srgb(a) * 60).astype(int), *np.round(srgb(b) * 60).astype(int))
            n = cells.setdefault(key, len(cells)) % 128
            x, y = x0 + 512 + n % 32 * 16, y0 + n // 32 * 32
            f = np.clip((np.arange(32) - 6) / 19, 0, 1)[:, None, None]
            A[y:y + 32, x:x + 16, :3] = srgb(a * (1 - f) + b * f); A[y:y + 32, x:x + 16, 3] = 1; N_[y:y + 32, x:x + 16] = [.5, .5, 1]
            v = np.clip(np.sum((c - a) * (b - a), 1) / max(np.sum((b - a) ** 2), 1e-9), 0, 1)
            m.UV[i] = np.stack([np.full(len(c), x + 8.), y + 5 + v * 21], 1) / [2 * TEX, TEX]
        self.albedo, self.normal = A, N_

    # ---------------------------------------------------------------- запись
    def save(self, path, game_span):
        k = game_span / self.s["span"]
        off = np.array([0, float(self.s.get("lift", 0)), 0])
        blob = bytearray(); views, accs = [], []

        def buf(a, target=None):
            while len(blob) % 4:
                blob.append(0)
            b = a.tobytes(); v = {"buffer": 0, "byteOffset": len(blob), "byteLength": len(b)}
            if target:
                v["target"] = target
            blob.extend(b); views.append(v)
            return len(views) - 1

        def acc(a, ct, ty, target=None, mm=False, nrm=False):
            r = {"bufferView": buf(a, target), "componentType": ct, "count": len(a), "type": ty}
            if mm:
                r["min"], r["max"] = np.atleast_1d(a.min(0)).tolist(), np.atleast_1d(a.max(0)).tolist()
            if nrm:
                r["normalized"] = True
            accs.append(r)
            return len(accs) - 1
        self.bake_colors()
        prims, tris = [], 0
        for mi, m in enumerate((self.body, self.feat, self.hard)):
            if not m.n:
                continue
            P, N, U, _, J, W, I = m.arrays()
            W = W / np.maximum(W.sum(1, keepdims=True), 1e-6)
            at = {"POSITION": acc(((P + off) * k).astype("<f4"), 5126, "VEC3", 34962, True), "NORMAL": acc(norm(N).astype("<f4"), 5126, "VEC3", 34962), "TEXCOORD_0": acc(U.astype("<f4"), 5126, "VEC2", 34962),
                  "JOINTS_0": acc(J.astype("u1"), 5121, "VEC4", 34962), "WEIGHTS_0": acc(W.astype("<f4"), 5126, "VEC4", 34962)}
            prims.append({"attributes": at, "indices": acc(I.astype("<u4"), 5125, "SCALAR", 34963), "material": mi}); tris += len(I) // 3
        nb = len(self.bones)
        pos = np.array([b[2] for b in self.bones]) + off
        nodes = []
        for i, (nm, pa, _) in enumerate(self.bones):
            nd = {"name": nm, "translation": ((pos[i] - (pos[pa] if pa >= 0 else 0)) * k).tolist()}
            ch = [j for j in range(nb) if self.bones[j][1] == i]
            if ch:
                nd["children"] = ch
            nodes.append(nd)
        nodes.append({"name": "bird", "mesh": 0, "skin": 0})
        ibm = np.tile(np.eye(4, dtype="<f4"), (nb, 1, 1)); ibm[:, 3, :3] = -pos * k
        skin = {"joints": list(range(nb)), "skeleton": 0, "inverseBindMatrices": acc(ibm.reshape(nb, 16).astype("<f4"), 5126, "MAT4")}
        anims = []
        for name, (ln, rot, tr) in self.anims().items():
            chs, sm = [], []
            cnt = len(next(iter(rot.values())))
            ti = acc((np.linspace(0, ln, cnt)).astype("<f4"), 5126, "SCALAR", mm=True)
            for bn, e in rot.items():
                e = np.asarray(e, float); q = euler_quat(e)
                sm.append({"input": ti, "output": acc(q.astype("<f4"), 5126, "VEC4"), "interpolation": "LINEAR"}); chs.append({"sampler": len(sm) - 1, "target": {"node": self.bidx[bn], "path": "rotation"}})
            for bn, e in tr.items():
                i = self.bidx[bn]; p = (np.asarray(e) + pos[i] - pos[self.bones[i][1]]) * k
                sm.append({"input": ti, "output": acc(p.astype("<f4"), 5126, "VEC3"), "interpolation": "LINEAR"}); chs.append({"sampler": len(sm) - 1, "target": {"node": i, "path": "translation"}})
            anims.append({"name": name, "channels": chs, "samplers": sm})
        size = (TEX, TEX // 2) if self.lo else (TEX * 2, TEX)
        im = Image.fromarray((self.albedo * 255 + .5).astype("u1"), "RGBA")
        nm = Image.fromarray((self.normal * 255 + .5).astype("u1"), "RGB")
        if size != im.size:
            im, nm = im.resize(size, Image.LANCZOS), nm.resize(size, Image.LANCZOS)
        b1, b2 = io.BytesIO(), io.BytesIO()
        im.save(b1, "WEBP", quality=90, alpha_quality=90, method=5); nm.filter(ImageFilter.GaussianBlur(.6)).save(b2, "JPEG", quality=88)
        imgs = [{"bufferView": buf(np.frombuffer(b1.getvalue(), "u1")), "mimeType": "image/webp"}, {"bufferView": buf(np.frombuffer(b2.getvalue(), "u1")), "mimeType": "image/jpeg"}]
        gl = self.s.get("gloss", 0.)
        pbr = lambda r, m=0.: {"baseColorTexture": {"index": 0}, "metallicFactor": m, "roughnessFactor": r}
        nt = lambda sc: {"index": 1, "scale": sc}
        mats = [{"name": "body", "pbrMetallicRoughness": pbr(.82 - .34 * gl, .35 * gl), "normalTexture": nt(.9)},
                {"name": "plumage", "pbrMetallicRoughness": pbr(.78 - .32 * gl, .3 * gl), "normalTexture": nt(.7), "alphaMode": "MASK", "alphaCutoff": .42, "doubleSided": True},
                {"name": "horn", "pbrMetallicRoughness": pbr(.28), "normalTexture": nt(.35)}]
        g = {"asset": {"version": "2.0", "generator": "birdgen"}, "scene": 0, "scenes": [{"nodes": [0, nb]}], "nodes": nodes, "meshes": [{"primitives": prims}], "skins": [skin], "animations": anims, "materials": mats,
             "textures": [{"source": 0, "sampler": 0}, {"source": 1, "sampler": 0}], "samplers": [{"magFilter": 9729, "minFilter": 9987, "wrapS": 33071, "wrapT": 33071}], "images": imgs, "accessors": accs, "bufferViews": views, "buffers": [{"byteLength": len(blob)}]}
        while len(blob) % 4:
            blob.append(0)
        g["buffers"][0]["byteLength"] = len(blob)
        js = json.dumps(g, separators=(",", ":")).encode(); js += b" " * (-len(js) % 4)
        with open(path, "wb") as fh:
            fh.write(struct.pack("<4sII", b"glTF", 2, 28 + len(js) + len(blob))); fh.write(struct.pack("<I4s", len(js), b"JSON")); fh.write(js)
            fh.write(struct.pack("<I4s", len(blob), b"BIN\0")); fh.write(blob)
        return tris


def euler_quat(e):
    """Повороты вокруг Y (рыскание), затем X, затем Z: q = qy·qx·qz."""
    h = e * .5
    cx, cy, cz = np.cos(h).T; sx, sy, sz = np.sin(h).T

    def mul(a, b):
        ax, ay, az, aw = a; bx, by, bz, bw = b
        return (aw * bx + ax * bw + ay * bz - az * by, aw * by - ax * bz + ay * bw + az * bx, aw * bz + ax * by - ay * bx + az * bw, aw * bw - ax * bx - ay * by - az * bz)
    o = np.zeros_like(cx)
    return np.stack(mul(mul((o, sy, o, cy), (sx, o, o, cx)), (o, o, sz, cz)), -1)
