"""Детали птиц: перья поштучно, клюв, хохолок, шлейф, опорный скелет и анимации. Сами тела — настоящие модели (realbird.py).

Оси: вперёд −Z, вверх +Y, правое крыло +X. Размеры видов — в сантиметрах (настоящие пропорции).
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
    elif tip == "plume":        # рассечённое нитевидное перо
        wd = st(-.02, .10, t) * .92 * np.sqrt(np.clip(1 - ((t - .85) / .15).clip(0, 1) ** 2, 0, 1))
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
    if tip == "plume":
        thin = np.sin((t * 26 - np.abs(x - xr) * 9) * 2 * math.pi) * .5 + .5; alpha = np.maximum(np.where(side < 1, (thin > .52 + .30 * side) * 1., 0), (np.abs(x - xr) < .05) * (t < .97))
    h_ = .45 + .22 * fine * (1 - .3 * side) + .16 * (1 - side ** 2) + .55 * np.exp(-((x - xr) / .045) ** 2)
    col = colf(t, x)
    lum = .86 + .2 * fine * .6 + .07 * vnoise(barb * .7, x * 2, seed + 5) + .06 * (1 - side)
    col = col * lum[..., None]
    rc = np.exp(-((x - xr) / .03) ** 2) * (1 - t * .5) * pale
    col = mix(col, rc, np.clip(col * .5 + np.array([.42, .38, .32]), 0, 1))
    return np.clip(col, 0, 1), alpha, h_


# ---------------------------------------------------------------- птица
class Bird:
    """Детали для прививки к настоящим моделям (клюв, хохолок, шлейф) и анимации; наследник — realbird.Part."""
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

def euler_quat(e):
    """Повороты вокруг Y (рыскание), затем X, затем Z: q = qy·qx·qz."""
    h = e * .5
    cx, cy, cz = np.cos(h).T; sx, sy, sz = np.sin(h).T

    def mul(a, b):
        ax, ay, az, aw = a; bx, by, bz, bw = b
        return (aw * bx + ax * bw + ay * bz - az * by, aw * by - ax * bz + ay * bw + az * bx, aw * bz + ax * by - ay * bx + az * bw, aw * bw - ax * bx - ay * by - az * bz)
    o = np.zeros_like(cx)
    return np.stack(mul(mul((o, sy, o, cy), (sx, o, o, cx)), (o, o, sz, cz)), -1)
