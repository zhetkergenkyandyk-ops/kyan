"""Настоящая 3D-модель птицы → игровая: выравнивание, раскладка крыльев, скелет, окраска вида, анимации, GLB.

Вход — npz из source.py. Оси: вперёд −Z, вверх +Y, размах 1. Опорные точки заданы в models.py.
Координаты окраски те же, что у species.py: s вдоль тела (−1 конец хвоста, 0 его основание, 1 шея, 2 затылок, 3 основание клюва, 4 кончик),
a вокруг тела (0 спина, 1 брюхо); у крыла u — от плеча к концу, c — от передней кромки к задней.
"""
import io
import json
import struct

import numpy as np
from PIL import Image, ImageFilter
from scipy import ndimage as nd
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
from scipy.spatial import cKDTree

from birdgen import Bird, euler_quat, fill, lin, mix, norm, rgb, st, vnoise

srgb = lambda c: np.where(c <= .0031308, c * 12.92, 1.055 * np.maximum(c, 1e-9) ** (1 / 2.4) - .055)
LUM = np.array([.2126, .7152, .0722])


def rotx(P, piv, ang):
    """Поворот вокруг оси X; ang > 0 поднимает нос, может быть своим у каждой точки."""
    c, s = np.cos(ang), np.sin(ang); y, z = P[..., 1] - piv[1], P[..., 2] - piv[0]
    return np.stack([P[..., 0], piv[1] + y * c - z * s, piv[0] + y * s + z * c], -1)


# -------------------------------------------------------------------- форма
class Base:
    """Модель в покое: крылья плоско в стороны, тело вдоль Z, лапы назад."""

    def __init__(self, path, d, res=2048):
        z = np.load(path); self.res = res; self.d = d
        V, F, K = z["V"], z["F"], z["K"]
        lo, hi = z["box"] if "box" in z.files else (V.min(0), V.max(0)); sym = abs(lo[0] + hi[0]) < .3 * (hi[0] - lo[0])
        cx = 0 if sym else (lo[0] + hi[0]) / 2; sp = 2 * max(abs(lo[0]), abs(hi[0])) if sym else hi[0] - lo[0]
        V = (V - [cx, (lo[1] + hi[1]) / 2, (lo[2] + hi[2]) / 2]) / sp
        n = len(V); e = np.concatenate([F[:, :2], F[:, 1:]]); lab = connected_components(coo_matrix((np.ones(len(e)), (e[:, 0], e[:, 1])), (n, n)), False)[1]
        L = {k: np.array([0., d[k][1], d[k][0]]) for k in ("tip", "face", "nape", "neck", "body", "tail", "end")}
        L["sh"] = np.array([d["xs"], d["ys"], d.get("zs", d["body"][0])]); hip = d.get("hip"); L["hip"] = np.array([d.get("hx", .02), hip[1], hip[0]]) if hip else L["tail"] * .6 + L["body"] * .4 + [d["xs"] * .4, -.02, 0]
        L["eye"] = np.array([d["eye"][0] or 0, *d["eye"][1:3]], float); er = d["eye"][3]
        ctr = np.stack([nd.mean(V[:, i], lab, np.arange(lab.max() + 1)) for i in range(3)], 1)
        dead = np.zeros(n, bool)
        if d.get("kill"):
            dead = d["kill"](*ctr.T, )[lab]
        if d.get("cut"):
            dead |= d["cut"](*V.T)
        leg = d["legs"](*V.T) & (np.abs(V[:, 0]) < d["xs"] * 2.6) if d.get("legs") else np.zeros(n, bool)
        self.rear = rear = (V[:, 2] > d["tail"][0] + .012) & (np.abs(V[:, 0]) < d.get("tw", (.2, 0))[0] + np.maximum(V[:, 2] - d["tail"][0], 0) * d.get("tw", (.2, 0))[1]) & ~leg          # углы хвоста шире плеч, но это не крыло
        # выравнивание тела, головы, хвоста, лап
        def go(piv, ang, w):          # w(точки, лапа?) — доля поворота
            nonlocal V
            q = np.radians(ang); V = rotx(V, piv, q * w(V, leg))
            for k in L:
                L[k] = rotx(L[k], piv, q * w(L[k][None], np.array([k == "foot"]))[0])
        for z0, y0, ang, wd in d.get("head", []):
            go((z0, y0), ang, lambda P, g: st(z0 + wd, z0 - wd, P[:, 2]) * (np.abs(P[:, 0]) < d["xs"] * 1.3 + .02 if not d.get("nowing") else 1))
        for z0, y0, ang, wd in d.get("bend_tail", []):
            go((z0, y0), ang, lambda P, g: st(z0 - wd, z0 + wd, P[:, 2]) * ~g)
        if d.get("legback"):
            h = L["hip"]; go((h[2], h[1]), -d["legback"], lambda P, g: g * st(h[1] + .02, h[1] - .03, P[:, 1]))
        if d.get("pitch"):
            go((0, 0), d["pitch"], lambda P, g: np.ones(len(P)))
        if d.get("jaw"):              # закрыть раскрытый клюв
            m = d["jaw"][0](*((np.load(path)["V"] - [cx, (lo[1] + hi[1]) / 2, (lo[2] + hi[2]) / 2]) / sp).T); V[m] = rotx(V[m], d["jaw"][2], np.radians(d["jaw"][1]))
        # крылья: раскрутить кривую вида спереди в прямую
        xs, ys = L["sh"][0], L["sh"][1]; ok = ~dead & ~leg & ~rear; ax = np.abs(V[:, 0]); m = ok & (ax > xs)
        if not d.get("nowing"):
            t = ax[m] - xs; A = np.stack([t ** i for i in range(1, d.get("poly", 4) + 1)], 1); co = np.linalg.lstsq(A, V[m, 1] - ys, rcond=None)[0]
            if d.get("curve"):
                p = np.array(d["curve"], float); s_ = np.concatenate([[0], np.cumsum(np.hypot(*np.diff(p, axis=0).T))]); g = np.linspace(0, s_[-1] * 1.03, 500); cv = np.stack([np.interp(g, s_, p[:, i]) for i in (0, 1)], 1); e = g > s_[-1]; cv[e] = p[-1] + (p[-1] - p[-2]) / np.hypot(*(p[-1] - p[-2])) * (g[e] - s_[-1])[:, None]
                cv = nd.gaussian_filter1d(cv, 9, axis=0, mode="nearest")
            q = np.linspace(0, t.max() * 1.02, 500); cv = cv if d.get("curve") else np.stack([xs + q, ys + sum(c * q ** (i + 1) for i, c in enumerate(co))], 1)
            back = np.stack([np.linspace(0, xs, 80, endpoint=False), np.full(80, ys)], 1); C = np.concatenate([back, cv])
            T = np.gradient(C, axis=0); T /= np.linalg.norm(T, axis=1, keepdims=True); S = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(C, axis=0), axis=1))])
            Q = np.stack([ax, V[:, 1]], 1); j = cKDTree(C).query(Q)[1]; dl = Q - C[j]; al = (dl * T[j]).sum(1); nn = dl[:, 1] * T[j, 0] - dl[:, 0] * T[j, 1]
            w = st(xs * .72, xs * 1.12, ax) * ok; sg = np.sign(V[:, 0])
            V[:, 0] = sg * (ax * (1 - w) + (S[j] + al) * w); V[:, 1] = V[:, 1] * (1 - w) + (ys + nn) * w
        k = .5 / np.percentile(np.abs(V[~dead, 0]), 99.95) if not d.get("nowing") else 1.
        o = L["body"].copy(); o[0] = 0; V = (V - o) * k; L = {a: (b - o) * k for a, b in L.items()}
        keep = ~dead[F].any(1); self.F, self.K, self.uv0, self.uv1 = F[keep], K[keep], z["uv0"][keep], z["uv1"][keep]
        self.V, self.L, self.leg, self.eye_r = V, L, leg, er * k
        self.xs = L["sh"][0]
        self.wing = np.zeros(n) if d.get("nowing") else st(self.xs * .8, self.xs * 1.15, np.abs(V[:, 0])) * ~leg * ~rear * (np.abs(V[:, 1] - L["sh"][1]) < max(.035, self.xs))
        self.beakbox = np.array([d["beakbox"][0] * k, (d["beakbox"][1] - o[1]) * k]) if d.get("beakbox") else None; lv = V[leg]
        self.L["foot"] = np.array([L["hip"][0], np.percentile(lv[:, 1], 25), np.percentile(lv[:, 2], 72)]) if leg.sum() > 20 else L["hip"] + [0, -.01, .05]
        self.bake(z); self.profile(); e = self.L["eye"]
        if d["eye"][0] is None:       # глаз — на поверхности головы
            p = self.pos[(np.hypot(self.pos[:, 1] - e[1], self.pos[:, 2] - e[2]) < self.eye_r * .8) & (np.abs(self.pos[:, 0]) < self.xs * 1.1)]; e[0] = np.percentile(np.abs(p[:, 0]), 90) if len(p) else .01

    def bake(self, z):
        """Растеризация новой развёртки: для каждого текселя — цвет источника, точка и нормаль модели."""
        R = self.res; T = self.uv1 * R; F = self.F; idx = np.full((R, R), -1, "i4"); B = np.zeros((R, R, 2), "f4")
        for f in range(len(F)):
            a, b, c = T[f]; x0, y0 = np.floor(np.minimum(np.minimum(a, b), c) - .5).astype(int); x1, y1 = np.ceil(np.maximum(np.maximum(a, b), c) + .5).astype(int)
            x0, y0, x1, y1 = max(x0, 0), max(y0, 0), min(x1, R), min(y1, R)
            dt = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
            if abs(dt) < 1e-9 or x1 <= x0 or y1 <= y0:
                continue
            X = np.arange(x0, x1) + .5 - c[0]; Y = (np.arange(y0, y1) + .5 - c[1])[:, None]
            u = ((b[1] - c[1]) * X + (c[0] - b[0]) * Y) / dt; v = ((c[1] - a[1]) * X + (a[0] - c[0]) * Y) / dt; m = (u > -.02) & (v > -.02) & (u + v < 1.02)
            idx[y0:y1, x0:x1][m] = f; B[y0:y1, x0:x1][m] = np.stack([u, v], -1)[m]
        self.idx = idx; self.on = on = idx >= 0; f = idx[on]; b = B[on]; self.b = b = np.stack([b[:, 0], b[:, 1], 1 - b[:, 0] - b[:, 1]], 1).astype("f4")[..., None]
        N = np.cross(self.V[F[:, 1]] - self.V[F[:, 0]], self.V[F[:, 2]] - self.V[F[:, 0]]); self.fn = N / (np.linalg.norm(N, axis=1, keepdims=True) + 1e-12)
        self.pos = (self.V[F[f]] * b).sum(1); self.nrm = self.fn[f]; self.fid = f
        C = np.ones((len(f), 4)); UV = (self.uv0[f] * b).sum(1); K = self.K[f]
        for i in np.unique(K):
            s = K == i
            if f"img{i}" in z.files:
                C[s] = self.sample(z[f"img{i}"], UV[s])
            else:
                C[s, :3] = srgb(z[f"col{i}"]) if f"col{i}" in z.files else .8
            if f"alp{i}" in z.files:
                C[s, 3] = self.sample(z[f"alp{i}"], UV[s])[:, 0]
        self.src = C

    @staticmethod
    def sample(I, uv):
        H, W = I.shape[:2]; x, y = uv[:, 0] % 1 * W - .5, uv[:, 1] % 1 * H - .5; i, j = np.floor(x).astype(int), np.floor(y).astype(int); fx, fy = (x - i)[:, None], (y - j)[:, None]
        g = lambda a, b: I[b % H, a % W] / 255.
        return (g(i, j) * (1 - fx) + g(i + 1, j) * fx) * (1 - fy) + (g(i, j + 1) * (1 - fx) + g(i + 1, j + 1) * fx) * fy

    def profile(self):
        """Сечения тела вдоль Z и контур крыла — по ним считаются координаты окраски."""
        V, L = self.V, self.L; used = np.unique(self.F); b = np.zeros(len(V), bool); b[used] = True
        m = b & (self.wing < .3) & ~self.leg; q = V[m]; e = np.linspace(q[:, 2].min(), q[:, 2].max(), 41); i = np.clip(np.digitize(q[:, 2], e) - 1, 0, 39); r = []
        for k in range(40):
            p = q[i == k]
            r.append((np.nan,) * 4 if len(p) < 3 else ((p[:, 1].min() + p[:, 1].max()) / 2, max(np.ptp(p[:, 1]) / 2, 1e-3), max(np.abs(p[:, 0]).max(), 1e-3), 0))
        r = np.array(r); c = (e[1:] + e[:-1]) / 2; g = ~np.isnan(r[:, 0]); self.prof = c, nd.gaussian_filter1d(np.stack([np.interp(c, c[g], r[g, j]) for j in range(3)], 1), 1, axis=0)
        m = b & (np.abs(V[:, 0]) > self.xs) & (self.wing > .5); q = V[m]
        if len(q):
            e = np.linspace(self.xs, .5, 25); i = np.clip(np.digitize(np.abs(q[:, 0]), e) - 1, 0, 23); r = np.array([(np.nan, np.nan) if (i == k).sum() < 4 else (np.percentile(q[i == k, 2], 1), np.percentile(q[i == k, 2], 99)) for k in range(24)])
            g = ~np.isnan(r[:, 0]); x = (e[1:] + e[:-1]) / 2; r = np.stack([np.interp(x, x[g], r[g, j]) for j in (0, 1)], 1); self.edge = x, nd.gaussian_filter1d(r, .7, axis=0)
        else:
            self.edge = np.array([0, 1.]), np.array([[-.1, .1], [-.1, .1]])

    # ------------------------------------------------------------ координаты окраски
    def coords(self):
        P, L = self.pos, self.L; f = self.fid; iv = lambda a: (a[self.F[f]] * self.b[..., 0]).sum(1)
        z = P[:, 2]; ks = [L[k][2] for k in ("tip", "face", "nape", "neck", "tail", "end")]; s = np.interp(z, ks, [4, 3, 2, 1, 0, -1])
        if self.beakbox is not None:
            s = np.where((np.abs(P[:, 0]) > self.beakbox[0] * (1 - .5 * np.clip(s - 3, 0, 1))) | (P[:, 1] > self.beakbox[1]), np.minimum(s, 2.96), s)
        c, r = self.prof; yc, hh, hw = (np.interp(z, c, r[:, i]) for i in range(3)); dy, dx = (P[:, 1] - yc) / hh, P[:, 0] / hw; a = np.arctan2(np.abs(dx), dy) / np.pi
        w, lg = iv(self.wing), iv(self.leg.astype(float)); x, e = self.edge; ax = np.abs(P[:, 0]); z0, z1 = np.interp(ax, x, e[:, 0]), np.interp(ax, x, e[:, 1])
        u = np.clip((ax - self.xs) / (.5 - self.xs), 0, 1); return dict(s=s, a=a, w=w, leg=lg, u=u, c=np.clip((z - z0) / (z1 - z0 + 1e-6), 0, 1), x=P[:, 0], y=P[:, 1], z=z, hw=hw, hh=hh, down=st(.05, -.25, self.nrm[:, 1]))


# -------------------------------------------------------------------- перья
def feather(t, x, seed, barb=1.):
    """Рельеф и светотень одного пера: t вдоль, x поперёк (−1…1)."""
    ax = np.abs(x); rach = np.exp(-(x / .07) ** 2); bs = np.sin((t * 34 + ax * 9 + seed * 3.7) * 6.283) * .5 + .5
    h = .55 * t - .28 * ax ** 2 + .22 * rach + .05 * bs * barb; l = 1 + .10 * (t - .6) - .16 * st(.72, 1, ax) + .05 * rach - .05 * bs * barb + .10 * (vnoise(seed * 7.3, seed * 1.9, 3) - .5)
    return h, l


def plumage(B, q, size=.72, soft=.55):
    """Слои перьев на крыле, хвосте и теле → (рельеф, свет, номер слоя, t, x). Слои крыла: 0 мелкие, 1 средние, 2 большие кроющие, 3 второстепенные, 4 первостепенные."""
    n = len(q["s"]); H, Lt, T, X, I_ = np.zeros(n), np.ones(n), np.zeros(n), np.zeros(n), np.zeros(n); row = np.full(n, -1)
    u, c = q["u"], q["c"]; N0 = 26; wing = q["w"] > .5; uw = .52; prev = np.full(n, -.1)
    for r, (c1, dp, lay, na) in enumerate(((.13, .05, 0, 1.7), (.26, .06, 0, 1.5), (.40, .08, 1, 1.15), (.58, .10, 2, 1.), (1.2, 0, 3, .85))):
        fr = u * N0 * na + .5 * (r % 2); i = np.floor(fr); x = (fr - i) * 2 - 1; end = c1 - dp * x * x; m = wing & (row < 0) & (c < end); lo = max(c1 - .30, -.05) if r < 4 else .34; hi = end[m] if r < 4 else 1.
        t = np.clip((c[m] - lo) / (hi - lo + 1e-6), 0, 1); h, l = feather(t, x[m], i[m] + r * 31); H[m], T[m], row[m], X[m], I_[m] = h, t, lay, x[m], i[m] + r * 31
        Lt[m] = l * (1 - .26 * st(.05, 0, c[m] - prev[m])); prev = end          # тень от верхнего ряда
    # кисть: первостепенные веером из запястья
    xw = B.xs + (.5 - B.xs) * uw; x, e = B.edge; zw = np.interp(xw, x, e[:, 0]) + .012; dx, dz = np.abs(q["x"]) - xw, q["z"] - zw; ph = np.arctan2(dx, dz); rr = np.hypot(dx, dz)
    m = wing & (dx > 0) & (ph < 1.75); bins = np.clip((ph / 1.75 * 60).astype(int), 0, 59); R = np.ones(60) * .1
    for k in range(60):
        s = m & (bins == k)
        R[k] = np.percentile(rr[s], 99.5) if s.sum() > 20 else R[k - 1]
    t = np.clip(rr / nd.gaussian_filter1d(R, 1.)[bins], 0, 1); m2 = m & (t > .30) & ~((row < 3) & (row >= 0) & (c < .30)); fr = ph / 1.62 * 11; i = np.floor(fr); xx = (fr - i) * 2 - 1
    h, l = feather(t[m2], xx[m2], i[m2] + 200); cov = m2 & (t < .52 - .06 * xx ** 2); H[m2], Lt[m2], row[m2], X[m2], T[m2] = h, l, 4, xx[m2], t[m2]; Lt[cov] *= .93; row[cov] = 2
    # хвост
    m = (q["s"] < -.12) & ~wing & (q["leg"] < .5); t = np.clip(-q["s"], 0, 1); hw = np.maximum(q["hw"], 1e-3); fr = (q["x"] / hw * .5 + .5) * 11; i = np.floor(fr); xx = (fr - i) * 2 - 1
    h, l = feather(t[m], xx[m], i[m] + 300); H[m], Lt[m], row[m], X[m], T[m] = h, l, 5, xx[m], t[m]
    # тело: черепица мелких перьев
    m = row < 0; th = q["a"] * np.pi * np.sign(q["x"]); s = q["s"]; Ln = .021 * size * np.interp(s, [0, 1, 2, 3], [1.15, 1., .55, .33]); zz = np.interp(q["z"], *LINE(B, size, q)); th2 = th * np.maximum(q["hw"], .004) / np.maximum(Ln, 1e-3) / 1.15
    best = np.zeros(n, bool)
    for back in (1, 0):
        r = np.floor(zz) - back; f = zz - r; fr = th2 + .5 * (r % 2); i = np.floor(fr); xx = (fr - i) * 2 - 1; end = (1 + .62 * (1 - xx ** 2)); g = m & ~best & (f < end); tt = np.clip(f / end, 0, 1)
        h, l = feather(tt[g], xx[g], r[g] * 13 + i[g], .5); H[g], Lt[g], T[g], X[g], I_[g] = h * .8 * soft, 1 + ((.88 + .16 * tt[g] ** 2) * l - 1) * soft, tt[g], xx[g], r[g] * 13 + i[g]; best |= g
    return H, Lt, row, T, X, I_


def LINE(B, size, q):
    """Номер ряда мелких перьев как функция Z: длина пера меняется вдоль тела."""
    z = np.linspace(q["z"].min(), q["z"].max(), 400); L = B.L; s = np.interp(z, [L[k][2] for k in ("tip", "face", "nape", "neck", "tail", "end")], [4, 3, 2, 1, 0, -1]); d = 1 / (.021 * size * np.interp(s, [0, 1, 2, 3], [1.15, 1., .55, .33]))
    return z, np.cumsum(d) * (z[1] - z[0])


def blur(B, v, sig):
    """Размытие по развёртке без протекания пустых мест."""
    I = np.zeros(B.on.shape + ((v.shape[1],) if v.ndim > 1 else ()), "f4"); I[B.on] = v; M = B.on.astype("f4"); k = 4
    d = lambda a: a.reshape(B.res // k, k, B.res // k, k, *a.shape[2:]).mean((1, 3)); g = lambda a: nd.gaussian_filter(a, (sig / k, sig / k) + (0,) * (a.ndim - 2)); a, b = g(d(I)), g(d(M)); a = a / (b[..., None] if a.ndim > 2 else b).clip(1e-3)
    y, x = np.nonzero(B.on); return a[y // k, x // k]


def paint(B, sp, o):
    """Окраска вида: цвета из species.py × рисунок перьев × детали исходной текстуры."""
    q = B.coords(); H, Lt, row, T, X, I = plumage(B, q, o.get("scale", .72), o.get("scalek", .55)); src = lin(B.src[:, :3]); keep = o.get("keep", 0.); syn = o.get("feathers", 1.)
    lum = src @ LUM + .02; det = np.clip(lum / (blur(B, lum, B.res / 45) + 1e-4), .35, 2.2) ** o.get("detail", 1.)
    nz = vnoise(q["z"] * 60, q["a"] * 8 + q["x"] * 40, 5) * .6 + vnoise(q["z"] * 150, q["x"] * 160, 8) * .4
    s, a = q["s"], q["a"]; col = np.clip(sp["col"](np.clip(s, 0, 3), a, nz), 0, 1); w, t = sp["wing"], sp["tail"]; dn = q["down"]
    und = rgb(w.get("under", "#888888")); small = row <= 1; rnd = vnoise(I * 5.17, I * 2.71 + 3, 9)
    def marks(c, m):
        """Рисунок пера: наствольная полоса, светлая кайма, пятнышко."""
        t_, x_, r_ = T[m], X[m], rnd[m]; f = 1 - dn[m] * .75 * (row[m] >= 0)
        for key, g in (("streak", lambda w_: np.exp(-(x_ / w_) ** 2) * st(.30, .55, t_) * st(1.02, .93, t_)), ("edge", lambda w_: st(1 - w_, 1 - w_ * .5, t_ + .10 * x_ * x_)), ("dot", lambda w_: st(1.2, .8, np.hypot(x_ / w_, (t_ - .78) / (w_ * .5)))), ("bars", lambda w_: st(.35, .65, np.sin((t_ * w_ + x_ * x_ * .3) * 6.283) * .5 + .5))):
            if key in o:
                cc, k_, w_ = o[key][:3]; zone = o[key][3](q["s"][m], q["a"][m], row[m]) if len(o[key]) > 3 else 1.; c = mix(c, np.clip(g(w_) * k_ * (.35 + 1.1 * r_) * zone * f, 0, 1), rgb(cc))
        return c
    for r, key in ((0, "lesser"), (1, "covm_c"), (2, "covg_c")):
        m = row == r; c = w.get(key, "#808080"); col[m] = mix(fill(T[m].shape, c), dn[m], und)
    for r, key in ((3, "sec"), (4, "prim")):
        m = row == r; c = np.clip(w[key](T[m], X[m]), 0, 1); col[m] = mix(c, dn[m] * .35, und)
    m = row == 5; c = np.clip(t["c"](T[m], X[m]), 0, 1)
    if t.get("co"):
        c = mix(c, st(.35, .5, np.abs(q["x"][m] / q["hw"][m])), np.clip(t["co"](T[m], X[m]), 0, 1))
    cv = fill(c.shape[:1], t.get("cov", "#808080")); uc = rgb(t.get("ucov", t.get("cov", "#808080"))); cv = mix(cv, dn[m], uc); k = st(o.get("tailcov", .36) + .08, o.get("tailcov", .36) - .08, T[m] + .06 * X[m] ** 2); col[m] = c * (1 - k[:, None]) + cv * k[:, None]
    col[small] = marks(col[small], small)
    out = lin(np.clip(col, 0, 1)); light = 1 + (Lt - 1) * syn
    k = np.full(len(s), float(keep)) if np.isscalar(keep) else keep(q)
    out = out * (det * light)[:, None]; tint = np.asarray(o.get("tint", (1, 1, 1))); out = out * (1 - k[:, None]) + src * tint * light[:, None] * k[:, None]
    if "beak" in sp and not o.get("nobeak"):      # рог клюва
        m = st(2.97, 3.03, s) * (1 - q["w"]) * (1 - (k if o.get("keepbeak") else 0)); bt = np.clip(s - 3, 0, 1); cb = lin(np.clip(sp["beak"]["c"](bt, a * .5), 0, 1)) if sp["beak"].get("c") else lin(rgb("#333333")); out = out * (1 - m[:, None]) + cb * (det ** .5)[:, None] * m[:, None]; H = H * (1 - m)
    if B.leg.any() and not o.get("keeplegs"):
        v = o.get("legfeather", 0.); L = B.L; k = q["leg"] * (st(v, v + .1, (q["z"] - L["hip"][2]) / max(L["foot"][2] - L["hip"][2], .01)) if v else 1.); out = out * (1 - k[:, None]) + lin(rgb(sp["leg"]["c"])) * (det ** .6)[:, None] * k[:, None]; H = H * (1 - q["leg"])
    if o.get("post"):
        out = o["post"](q, out, det, B)
    H = H * syn * .9 + np.clip(np.log(det), -1, 1) * o.get("relief", .5); al = B.src[:, 3]
    return np.clip(srgb(np.clip(out, 0, 1)), 0, 1), al, H


def textures(B, col, al, H, power=1.):
    """Заливка полей вокруг островков и карта нормалей из рельефа. Строки — снизу вверх, как у Blender."""
    R = B.res; on = B.on; A = np.zeros((R, R, 4), "f4"); A[on, :3] = col; A[on, 3] = al; h = np.zeros((R, R), "f4"); h[on] = H
    j = nd.distance_transform_edt(~on, return_distances=False, return_indices=True); A[..., :] = A[j[0], j[1]]; h = h[j[0], j[1]]; same = lambda ax: (np.roll(B.idx, 1, ax) >= 0) & (np.roll(B.idx, -1, ax) >= 0) & on
    # перепад рельефа между островками — не рельеф
    dx = np.where(same(1), np.roll(h, -1, 1) - np.roll(h, 1, 1), 0); dy = np.where(same(0), np.roll(h, -1, 0) - np.roll(h, 1, 0), 0); g = 2.4 * power
    n = np.stack([-np.clip(dx, -.35, .35) * g, -np.clip(dy, -.35, .35) * g, np.ones((R, R))], -1); n /= np.linalg.norm(n, axis=-1, keepdims=True); return A[::-1], (n * .5 + .5)[::-1]


# -------------------------------------------------------------------- сборка
BONES = ["root", "body", "neck1", "neck2", "head", "jaw", "shR", "elR", "wrR", "tipR", "shL", "elL", "wrL", "tipL", "tail", "tail2", "legR", "footR", "legL", "footL"]
PAR = dict(body="root", neck1="body", neck2="neck1", head="neck2", jaw="head", tail="body", tail2="tail", **{a + n: b + (n if b != "body" else "") for n in "RL" for a, b in (("sh", "body"), ("el", "sh"), ("wr", "el"), ("tip", "wr"), ("leg", "body"), ("foot", "leg"))})
JOINT = dict(el=.30, wr=.55, tip=.80)


def shape(B, o):
    """Пропорции вида. Возвращает деформацию точек (точки, доля крыла) → точки."""
    L, xs = B.L, B.xs; kb, kc = o.get("body", 1.), o.get("chord", 1.); S = L["sh"]; kt, ktw, kn, kh, kk, fat = o.get("tail", 1.), o.get("tailw", 1.), o.get("neck", 1.), o.get("head", 1.), o.get("beak", 1.), o.get("fat", 1.); nw = o.get("neckw", 1.); kl, uf, bb, bw, bd = o.get("leglen", 1.), o.get("unfork", 0.), np.radians(o.get("beakbend", 0.)), o.get("beakw", 1.), o.get("beakd", 1.); xt = max(np.abs(B.V[(B.V[:, 2] > L["tail"][2]) & ~B.leg & (B.wing < .1), 0]).max(), .01); lb = L["face"][2] - L["tip"][2]; sweep = o.get("sweep", 0.)
    zt, zk, zn, zf = L["tail"][2], L["neck"][2], L["nape"][2], L["face"][2]; hy = L["nape"][1] * .5 + L["face"][1] * .5

    def f(P, w, leg=None):
        P = np.array(P, float); t = (zf - P[:, 2]) / lb; m = st(0, .1, t); ym = np.interp(t, [0, 1], [L["face"][1], L["tip"][1]]); P[:, 0] *= 1 + (bw - 1) * m; P[:, 1] += (P[:, 1] - ym) * (bd - 1) * m
        if bb:
            P = rotx(P, (zf - lb * .42, np.interp(.42, [0, 1], [L["face"][1], L["tip"][1]])), -bb * st(.34, .60, t))
        if leg is not None and kl != 1:
            P[leg] = L["hip"] * np.stack([np.sign(P[leg, 0]), np.ones(leg.sum()), np.ones(leg.sum())], 1) + (P[leg] - L["hip"] * np.stack([np.sign(P[leg, 0]), np.ones(leg.sum()), np.ones(leg.sum())], 1)) * kl
        w = np.asarray(w, float); x, y, z = P.T.copy(); b = (1 - w)
        lg = np.zeros(len(P)) if leg is None else leg.astype(float)
        # тело
        X, Y, Z = x * (1 + (fat - 1) * st(zt + .05, zt - .05, z) * st(zk - .03, zk + .03, z)), y.copy(), z.copy()
        X *= 1 + (ktw - 1) * st(zt, zt + .06, z) * (1 - lg); k = np.maximum(z - zt, 0) * (1 - lg); q = kt * (1 - uf * np.clip(np.abs(x) / xt, 0, 1)); Z += k * (q - 1); q = 1 - (1 - np.minimum(q, 1)) * (k > 0) * st(0, .05, k); Y = L["tail"][1] + (y - L["tail"][1]) * q; X *= q ** .5
        m = st(zk + .01, zk - .01, z) * st(zn - .02, zn + .02, z); cy = np.interp(z, [zn, zk], [L["nape"][1], L["neck"][1]]); X *= 1 + (nw - 1) * m; Y += (y - cy) * (nw - 1) * m
        hd = st(zn + .015, zn - .015, z); X *= 1 + (kh - 1) * hd; Y += (y - hy) * (kh - 1) * hd
        Z = np.where(z < zk, zk + (np.maximum(z, zn) - zk) * kn + np.minimum(z - zn, 0) * kh, Z); bk = np.maximum(zf - z, 0) * kh; Z -= bk * (kk - 1)
        A = np.stack([X, Y, Z], 1) * kb
        # крыло
        ax = np.abs(x); u = np.clip((ax - xs) / (.5 - xs), 0, 1); q = kb + (kc - kb) * st(0, .22, u); Wx = np.sign(x) * np.where(ax > xs, xs * kb + (ax - xs) * (.5 - xs * kb) / (.5 - xs), ax * kb); W_ = np.stack([Wx, S[1] * kb + (y - S[1]) * q, S[2] * kb + (z - S[2]) * q + sweep * u ** 1.4], 1)
        return A * b[:, None] + W_ * w[:, None]
    return f


def skeleton(B, f):
    L, xs = B.L, B.xs; P, W = {}, {}; mid = lambda a, b, t=.5: L[a] * (1 - t) + L[b] * t; x, e = B.edge
    P.update(root=np.zeros(3), body=np.zeros(3), neck1=L["neck"], neck2=mid("neck", "nape"), head=L["nape"], jaw=L["face"] + [0, -.002, .004], tail=L["tail"], tail2=mid("tail", "end", .45))
    for n, sg in (("R", 1), ("L", -1)):
        for k, u in (("sh", 0.), *JOINT.items()):
            X = xs + (.5 - xs) * u; P[k + n] = np.array([sg * X, L["sh"][1], np.interp(X, x, e[:, 0]) * .72 + np.interp(X, x, e[:, 1]) * .28]); W[k + n] = 1.
        for k in ("hip", "foot"):
            P[{"hip": "leg", "foot": "foot"}[k] + n] = L[k] * [sg, 1, 1]
    A = np.array([P[k] for k in BONES]); return f(A, np.array([W.get(k, 0.) for k in BONES]), np.array([k[:3] in ("leg", "foo") for k in BONES]))


def weights(B):
    V, L, xs = B.V, B.L, B.xs; G = {k: i for i, k in enumerate(BONES)}; W = np.zeros((len(V), len(BONES))); z = V[:, 2]; lg = B.leg; d = lambda a, b: abs(L[a][2] - L[b][2])
    zt, z2 = L["tail"][2], L["tail"][2] * .55 + L["end"][2] * .45; kt, k2 = st(zt - .02, zt + .03, z), st(z2 - d("tail", "end") * .3, z2 + d("tail", "end") * .3, z)
    zk, zn = L["neck"][2], L["nape"][2]; zm = (zk + zn) / 2; h = max(zk - zn, .02) * .5; k1, k3, k4 = st(zk + .02, zk - h * .7, z), st(zm + h * .7, zm - h * .7, z), st(zn + h * .5, zn - .012, z)
    b = 1 - kt - k1 * (1 - kt); W[:, G["body"]] = np.maximum(b, 0); W[:, G["tail"]], W[:, G["tail2"]] = kt * (1 - k2), kt * k2; W[:, G["neck1"]], W[:, G["neck2"]], W[:, G["head"]] = k1 * (1 - k3), k1 * k3 * (1 - k4), k1 * k3 * k4
    if lg.any():
        q = st(0, .02, np.linalg.norm(V[lg] - [0, L["hip"][1], L["hip"][2]], axis=1) - np.abs(V[lg, 0]) * .5); ft = st(L["foot"][2] - .012, L["foot"][2] + .006, V[lg, 2]); W[lg] *= (1 - q)[:, None]
        for n, sg in (("R", 1), ("L", -1)):
            s = (V[lg, 0] * sg > 0); i = np.nonzero(lg)[0][s]; W[i, G["leg" + n]] += (q * (1 - ft))[s]; W[i, G["foot" + n]] += (q * ft)[s]
    w = B.wing; ax = np.abs(V[:, 0]); u = (ax - xs) / (.5 - xs); W *= (1 - w)[:, None]; e, r, t = (st(JOINT[k] - .09, JOINT[k] + .09, u) for k in ("el", "wr", "tip"))
    for n, sg in (("R", 1), ("L", -1)):
        s = w * (V[:, 0] * sg > 0)
        for k, v in (("sh", 1 - e), ("el", e * (1 - r)), ("wr", r * (1 - t)), ("tip", t)):
            W[:, G[k + n]] += s * v
    return W


def top4(W):
    J = np.argsort(-W, 1)[:, :4]; w = np.take_along_axis(W, J, 1); return np.where(w > 0, J, 0), w / w.sum(1, keepdims=True).clip(1e-6)


def corner_normals(V, F, hard=.25):
    """Сглаженные нормали; грани под острым углом (кромка пера) не усредняются."""
    n = np.cross(V[F[:, 1]] - V[F[:, 0]], V[F[:, 2]] - V[F[:, 0]]); un = n / (np.linalg.norm(n, axis=1, keepdims=True) + 1e-14); c = F.reshape(-1); f = np.repeat(np.arange(len(F)), 3); o = np.argsort(c, kind="stable"); cs, fs = c[o], f[o]
    st_, cnt = np.unique(cs, return_index=True, return_counts=True)[1:]; out = np.zeros((len(c), 3)); k = np.repeat(cnt, cnt); s = np.repeat(st_, cnt)
    for j in range(cnt.max()):
        m = j < k; g = fs[s[m] + j]; me = fs[m]; w = (un[g] * un[me]).sum(1) > hard; out[o[m][w]] += n[g[w]]
    return norm(out + un[f] * 1e-9)


class Part(Bird):
    """Только нужные детали прежнего генератора: клюв пеликана, хохолок, шлейф, лировидный хвост."""

    def __init__(self, sp, steps=()):
        from birdgen import Mesh
        self.s, self.lo = sp, False; self.rng = np.random.default_rng(sum(map(ord, sp["id"]))); self.body, self.feat, self.hard = Mesh(), Mesh(), Mesh(); self.bones, self.bidx = [], {}
        self.profile(); self.skeleton(); self.paint()
        for k in steps:
            getattr(self, k)()


class Box(dict):
    files = property(lambda s: list(s))


class Merged(Base):
    """Тело одной модели с раскрытыми крыльями другой (для птиц, снятых сидя)."""

    def __init__(self, A, B, za, zb, length, res, root=.8, up=0., chord=1.):
        self.res, self.d = res, B.d; kb = length / (B.L["end"][2] - B.L["tip"][2]); xb = B.L["sh"][0] * kb * root; kw = (.5 - xb) / (.5 - A.xs); mv = lambda P: (P - A.L["sh"] * [0, 1, 1]) * kw * [1, 1, chord] + B.L["sh"] * [0, kb, kb] + [0, up, 0]
        Va = mv(A.V); sg = np.sign(A.V[:, 0]); Va[:, 0] = sg * ((np.abs(A.V[:, 0]) - A.xs) * kw + xb); fa = (np.abs(A.V[A.F][..., 0]) > A.xs * .8).all(1) & (A.wing[A.F] > .15).all(1); self.L = {k: v * kb for k, v in B.L.items()}; self.L["sh"] = np.array([xb, B.L["sh"][1] * kb + up, B.L["sh"][2] * kb]); self.xs = xb; self.eye_r = B.eye_r * kb
        n = len(Va); bw = B.wing > .4; VB = B.V.copy(); VB[bw] = np.stack([np.sign(VB[bw, 0]) * B.xs * .9, B.L["sh"][1] + (VB[bw, 1] - B.L["sh"][1]) * .25, VB[bw, 2]], 1); fb = ~(bw[B.F].all(1) & (np.abs(B.V[B.F][..., 0]).min(1) > B.xs * 1.9)); self.F = np.concatenate([A.F[fa], B.F[fb] + n]); ka = A.K.max() + 1; self.K = np.concatenate([A.K[fa], B.K[fb] + ka]); self.uv0 = np.concatenate([A.uv0[fa], B.uv0[fb]]); self.uv1 = np.concatenate([A.uv1[fa] * [.5, 1], B.uv1[fb] * [.5, 1] + [.5, 0]])
        self.V = np.concatenate([Va, VB * kb]); self.leg = np.concatenate([np.zeros(n, bool), B.leg]); self.wing = np.concatenate([np.ones(n), np.zeros(len(B.V))]); self.beakbox = None; z = Box({k: za[k] for k in za.files if k[:3] in ("img", "alp", "col")})
        for k in zb.files:
            if k[:3] in ("img", "alp", "col"):
                z[k[:3] + str(int(k[3:]) + ka)] = zb[k]
        self.bake(z); self.profile(); self.donor = self.K[self.fid] < ka


def eye_mesh(c, N, r, n=12):
    a = norm(np.cross([0, 1, 0], N)); b = np.cross(N, a); ph, th = np.meshgrid(np.linspace(0, np.pi * .55, n), np.linspace(0, 2 * np.pi, n * 2 + 1), indexing="ij"); nn = np.cos(ph)[..., None] * N + np.sin(ph)[..., None] * (np.cos(th)[..., None] * a + np.sin(th)[..., None] * b)
    q = ph / (np.pi * .55) * .49; i = np.arange((n - 1) * (n * 2)).reshape(n - 1, -1); v = (np.arange(n - 1)[:, None] * (n * 2 + 1) + np.arange(n * 2)).ravel(); w = n * 2 + 1
    return (c + nn * r).reshape(-1, 3), nn.reshape(-1, 3), np.stack([.5 + q * np.cos(th), .5 + q * np.sin(th)], -1).reshape(-1, 2), np.stack([v, v + w, v + 1, v + 1, v + w, v + w + 1], 1).ravel()


def eye_tex(sp):
    e = sp["eye"]; R = 96; y, x = (np.mgrid[:R, :R] + .5) / R * 2 - 1; r = np.hypot(x, y); an = np.arctan2(y, x); c = fill(r.shape, e["c"]); c *= (.72 + .5 * st(.3, .62, r) - .35 * st(.6, .74, r) + .16 * np.sin(an * 37 + 5 * np.sin(an * 11)))[..., None]
    c = mix(c, st(.40, .34, r), np.array([.012, .012, .015])); c = mix(c, st(.70, .78, r), rgb(e.get("ring", "#15110e")) * .75); return Image.fromarray((np.clip(c, 0, 1) * 255).astype("u1"))


def build(B, sp, o, path):
    f = shape(B, o); W = weights(B); V = f(B.V, B.wing, B.leg); F = B.F; bones = skeleton(B, f); span = sp["span"]
    col, al, H = paint(B, sp, o); size = o.get("size", 2048); A, N_ = textures(B, col, al, H, o.get("bump", 1.))
    im = Image.fromarray((A * 255 + .5).astype("u1"), "RGBA").resize((size, size), Image.LANCZOS); nm = Image.fromarray((N_ * 255 + .5).astype("u1"), "RGB").resize((size // 2, size // 2), Image.LANCZOS)
    s = np.interp(B.V[:, 2], [B.L[k][2] for k in ("tip", "face", "nape")], [4, 3, 2]); face_s = s[F].mean(1); wf = B.wing[F].mean(1); nb = o.get("cutbeak"); keep = ~(nb & (face_s > 3.02) & (wf < .5)) if nb else np.ones(len(F), bool); F = F[keep]; face_s, wf = face_s[keep], wf[keep]
    lg = B.leg[F].all(1); CN = corner_normals(V, F).reshape(-1, 3, 3); uv = B.uv1[keep].copy(); uv[..., 1] = 1 - uv[..., 1]; horn = ((face_s > 3.02) & (wf < .5)) | (lg if not o.get("legfeather") else np.zeros(len(F), bool)); J, w4 = top4(W); prims = []
    alpha = (al < .5).mean() > .004; gl = sp.get("gloss", 0.)
    tx = dict(images=[(im, "WEBP", dict(quality=88, alpha_quality=85, method=4)), (nm, "JPEG", dict(quality=88))]); mats = [dict(name="plumage", tex=0, n=1, rough=.80 - .34 * gl, metal=.32 * gl, mask=alpha, two=True, ns=.9), dict(name="horn", tex=0, n=1, rough=.34, metal=0., mask=alpha, two=True, ns=.4)]
    for mi, m in ((0, ~horn), (1, horn)):
        if not m.any():
            continue
        v = F[m].reshape(-1); key = np.concatenate([v[:, None], np.round(uv[m].reshape(-1, 2) * 8192), np.round(CN[m].reshape(-1, 3) * 40)], 1).astype("i8"); _, i, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
        prims.append((V[v[i]], CN[m].reshape(-1, 3)[i], uv[m].reshape(-1, 2)[i], J[v[i]], w4[v[i]], inv.reshape(-1), mi))
    G = {k: i for i, k in enumerate(BONES)}; hd = np.array([G["head"], 0, 0, 0])
    if o.get("eyes", True):
        e = f(B.L["eye"][None] * [1, 1, 1], [0.])[0]; r = o.get("eye_r", B.eye_r * o.get("body", 1.) * o.get("head", 1.)); d = np.array(B.d["eye"][4] if len(B.d["eye"]) > 4 else (1, .08, -.35), float)
        for sg in (1, -1):
            N = norm(d * [sg, 1, 1]); c = e * [sg, 1, 1] + np.array(o.get("eye_off", (0, 0, 0))) * [sg, 1, 1] - N * r * o.get("eye_in", .62); p, n, t, i = eye_mesh(c, N, r); prims.append((p, n, t, np.tile(hd, (len(p), 1)), np.tile([1., 0, 0, 0], (len(p), 1)), i, len(mats)))
        mats.append(dict(name="eye", tex=len(tx["images"]), n=None, rough=.06, metal=0., mask=False, two=False)); tx["images"].append((eye_tex(sp), "PNG", {}))
    part = Part(sp, o.get("graft", ())); g = o.get("graft_k", 1.) / span
    if o.get("graft"):
        part.bake_colors(); t0 = len(tx["images"]); nm_ = [x[0] for x in part.bones]; pt = lambda k: f(B.L[k][None], [0.])[0]; kh = g if "build_beak" in o["graft"] else np.linalg.norm(pt("face") - pt("nape")) / np.linalg.norm(part.face - part.head0) * o.get("graft_head", 1.)
        zone = {"head": (part.face, pt("face"), kh), "jaw": (part.face, pt("face"), kh), "tail": (part.tail0, pt("tail"), g), "tail2": (part.tail0, pt("tail"), g)}; other = (part.neck0, pt("neck"), g * o.get("graft_neck", 1.)); off_ = np.array(o.get("graft_off", (0, 0, 0)))
        for mi, m in enumerate((part.body, part.feat, part.hard)):
            if m.n:
                P, n, U, _, j, w_, I = m.arrays(); remap = np.array([G[x] for x in nm_]); mj = j[np.arange(len(j)), w_.argmax(1)]; z_ = [zone.get(x, other) for x in nm_]; b, at, gg = (np.array([z[i] for z in z_])[mj] for i in range(3)); prims.append(((P - b) * gg[:, None] + at + off_ * (gg[:, None] > 0), norm(n), U, remap[j], w_ / w_.sum(1, keepdims=True), I, len(mats))); mats.append(dict(name="graft%d" % mi, tex=t0, n=t0 + 1, rough=(.8, .74 - .3 * gl, .30)[mi], metal=(0, .28 * gl, 0)[mi], mask=mi == 1, two=mi == 1, ns=.6))
        ga = Image.fromarray((part.albedo * 255 + .5).astype("u1"), "RGBA"); gn = Image.fromarray((part.normal * 255 + .5).astype("u1"), "RGB"); gs = (1024, 512) if not o.get("graft_big") else (2048, 1024); tx["images"] += [(ga.resize(gs, Image.LANCZOS), "WEBP", dict(quality=88, alpha_quality=88, method=4)), (gn.resize(gs, Image.LANCZOS), "JPEG", dict(quality=86))]
    an = part.anims(); return write(path, prims, mats, tx["images"], bones, {k: (a, b, {n: np.asarray(v) / span for n, v in c.items()}) for k, (a, b, c) in an.items()}, np.array([0, o.get("lift", 0.), 0]))


def write(path, prims, mats, images, bones, anims, off):
    blob, views, accs = bytearray(), [], []

    def buf(b, target=None):
        while len(blob) % 4:
            blob.append(0)
        v = {"buffer": 0, "byteOffset": len(blob), "byteLength": len(b)}; blob.extend(b); views.append({**v, "target": target} if target else v); return len(views) - 1

    def acc(a, ct, ty, target=None, mm=False):
        r = {"bufferView": buf(a.tobytes(), target), "componentType": ct, "count": len(a), "type": ty}
        if mm:
            r["min"], r["max"] = np.atleast_1d(a.min(0)).tolist(), np.atleast_1d(a.max(0)).tolist()
        accs.append(r); return len(accs) - 1
    P_, tris = [], 0
    for P, N, U, J, W, I, mi in prims:
        at = {"POSITION": acc((P + off).astype("<f4"), 5126, "VEC3", 34962, True), "NORMAL": acc(N.astype("<f4"), 5126, "VEC3", 34962), "TEXCOORD_0": acc(U.astype("<f4"), 5126, "VEC2", 34962), "JOINTS_0": acc(J.astype("u1"), 5121, "VEC4", 34962), "WEIGHTS_0": acc(W.astype("<f4"), 5126, "VEC4", 34962)}
        P_.append({"attributes": at, "indices": acc(np.asarray(I).astype("<u4"), 5125, "SCALAR", 34963), "material": mi}); tris += len(I) // 3
    G = {k: i for i, k in enumerate(BONES)}; nb = len(BONES); pos = bones + off; par = [G[PAR[k]] if k in PAR else -1 for k in BONES]; nodes = []
    for i, k in enumerate(BONES):
        nd_ = {"name": k, "translation": (pos[i] - (pos[par[i]] if par[i] >= 0 else 0)).tolist()}; ch = [j for j in range(nb) if par[j] == i]; nodes.append({**nd_, "children": ch} if ch else nd_)
    nodes.append({"name": "bird", "mesh": 0, "skin": 0}); ibm = np.tile(np.eye(4, dtype="<f4"), (nb, 1, 1)); ibm[:, 3, :3] = -pos; skin = {"joints": list(range(nb)), "skeleton": 0, "inverseBindMatrices": acc(ibm.reshape(nb, 16).astype("<f4"), 5126, "MAT4")}; A_ = []
    for name, (ln, rot, tr) in anims.items():
        ti = acc(np.linspace(0, ln, len(next(iter(rot.values())))).astype("<f4"), 5126, "SCALAR", mm=True); ch, sm = [], []
        for path_, d in (("rotation", rot), ("translation", tr)):
            for bn, e in d.items():
                i = G[bn]; v = euler_quat(np.asarray(e, float)) if path_ == "rotation" else np.asarray(e) + pos[i] - pos[par[i]]
                sm.append({"input": ti, "output": acc(v.astype("<f4"), 5126, "VEC4" if path_ == "rotation" else "VEC3"), "interpolation": "LINEAR"}); ch.append({"sampler": len(sm) - 1, "target": {"node": i, "path": path_}})
        A_.append({"name": name, "channels": ch, "samplers": sm})
    ims = []
    for im, fmt, kw in images:
        b = io.BytesIO(); im.save(b, fmt, **kw); ims.append({"bufferView": buf(b.getvalue()), "mimeType": "image/" + fmt.lower()})
    M_ = []
    for m in mats:
        d = {"name": m["name"], "pbrMetallicRoughness": {"baseColorTexture": {"index": m["tex"]}, "metallicFactor": m["metal"], "roughnessFactor": m["rough"]}}
        if m["n"] is not None:
            d["normalTexture"] = {"index": m["n"], "scale": m.get("ns", 1.)}
        if m["mask"]:
            d.update(alphaMode="MASK", alphaCutoff=.42)
        if m["two"]:
            d["doubleSided"] = True
        M_.append(d)
    g = {"asset": {"version": "2.0", "generator": "realbird"}, "scene": 0, "scenes": [{"nodes": [0, nb]}], "nodes": nodes, "meshes": [{"primitives": P_}], "skins": [skin], "animations": A_, "materials": M_, "textures": [{"source": i, "sampler": 0} for i in range(len(ims))], "samplers": [{"magFilter": 9729, "minFilter": 9987, "wrapS": 33071, "wrapT": 33071}], "images": ims, "accessors": accs, "bufferViews": views}
    while len(blob) % 4:
        blob.append(0)
    g["buffers"] = [{"byteLength": len(blob)}]; js = json.dumps(g, separators=(",", ":")).encode(); js += b" " * (-len(js) % 4)
    with open(path, "wb") as fh:
        fh.write(struct.pack("<4sII", b"glTF", 2, 28 + len(js) + len(blob))); fh.write(struct.pack("<I4s", len(js), b"JSON")); fh.write(js); fh.write(struct.pack("<I4s", len(blob), b"BIN\0")); fh.write(blob)
    return tris
