# Конструктор построек и скал: сетка в метрах, Y вверх, фасад смотрит в +Z. UV — в метрах, цвет материала задаётся как
# желаемый средний цвет (множитель считается по среднему цвету фототекстуры).
import os, math
import numpy as np
from PIL import Image
import glb
from glb import Mesh, Mat

HERE = os.path.dirname(os.path.abspath(__file__)); GAME = os.environ.get('GAME', os.path.join(os.path.dirname(HERE), 'game'))
glb.SHARED_DIR = os.path.join(GAME, 'tex', 'm')
# фототекстуры: файл, метров на плитку
TEX = {'plank': ('lm_wood_planks_grey', 1.5), 'board': ('lm_wood_trunk_wall', 1.8), 'tile': ('lm_clay_roof_tiles_02', 3.0), 'slate': ('lm_grey_roof_tiles_02', 3.0),
       'sand': ('lm_sandstone_blocks_05', 3.0), 'stone': ('lm_medieval_blocks_02', 3.2), 'plaster': ('lm_painted_plaster_wall', 3.0),
       'iron': ('lm_corrugated_iron_02', 2.4), 'brick': ('lm_red_brick_03', 1.6), 'rust': ('lm_rusty_metal_02', 2.5)}
GROUND = {'redrock': ('t_redrock', 14.0), 'rock': ('t_rock', 9.0), 'alprock': ('t_alprock', 12.0), 'snow': ('t_snow', 6.0), 'gsand': ('t_sand', 6.0), 'dirt': ('t_dirt', 4.0), 'grass': ('t_grass2', 6.0)}
_avg = {}
def avg_of(p):
    if p not in _avg:
        a = np.asarray(Image.open(p).convert('RGB').resize((64, 64), Image.BOX), float) / 255
        _avg[p] = np.where(a <= 0.04045, a / 12.92, ((a + 0.055) / 1.055) ** 2.4).reshape(-1, 3).mean(0)
    return _avg[p]
_n = [0]
def M(kind, col=None, metal=None, rough=1.0, nscale=1.0, tile=None):
    """Материал с фототекстурой; col — желаемый средний линейный цвет (None — как на фото)"""
    if kind in TEX:
        f, tl = TEX[kind]; b = os.path.join(HERE, 'lmtex', f); a, n, o = (b + '_%s.jpg' % x for x in ('albedo', 'normal', 'orm'))
    else: f, tl = GROUND[kind]; b = os.path.join(GAME, 'tex', f); a, n, o = b + '.webp', b + '_n.webp', None
    fac = (1, 1, 1) if col is None else tuple(float(np.clip(c / max(v, 1e-3), 0, 12)) for c, v in zip(col, avg_of(a)))
    m = Mat('%s_%s' % (kind, '_'.join('%.2f' % x for x in fac)) + ('_%g' % tile if tile else ''), color=fac + (1,), metal=1.0 if metal is None and kind in ('iron', 'rust') else (metal or 0.0), rough=rough if o else 0.95 * rough, albedo=a, normal=n, orm=o, normal_scale=nscale)
    m.tile = tile or tl; return m
def P(name, col, rough=0.6, metal=0.0, glow=0.0, blend=False, double=False):
    """Гладкий материал (краска, металл, стекло, свет)"""
    c = tuple(col) + (1.0,) * (4 - len(col)); m = Mat('%s_%s' % (name, '_'.join('%.2f' % x for x in c)), color=c, metal=metal, rough=rough, emissive=tuple(x * glow for x in c[:3]) if glow else None, blend=blend, double=double)
    m.tile = 1.0; return m

GLASS = lambda: P('glass', (0.03, 0.045, 0.055), 0.08, 0.0)
GLOWWIN = lambda g=2.0: P('winlit', (1.0, 0.62, 0.28), 0.3, 0.0, g)

def fbm(p, f=1.0, octv=4, seed=0):
    """Шум значений 0…1 по точкам (n,3)"""
    out = np.zeros(len(p)); amp = 0.5; tot = 0
    for o in range(octv):
        q = p * f + seed * 17.31 + o * 9.7; i = np.floor(q).astype(np.int64); t = q - i; t = t * t * (3 - 2 * t); v = 0
        for k in range(8):
            c = np.array([k & 1, k >> 1 & 1, k >> 2 & 1]); j = i + c
            hs = (j[:, 0] * 73856093 ^ j[:, 1] * 19349663 ^ j[:, 2] * 83492791) & 0x7fffffff; hs = (hs * 1103515245 + 12345) & 0x7fffffff; hs = (hs ^ hs >> 13) * 1274126177 & 0x7fffffff
            v = v + (hs % 65536) / 65535.0 * np.prod(np.where(c, t, 1 - t), 1)
        out += v * amp; tot += amp; amp *= 0.5; f *= 2.03
    return out / tot

def rot(yaw=0, pitch=0, roll=0):
    cy, sy, cx, sx, cz, sz = math.cos(yaw), math.sin(yaw), math.cos(pitch), math.sin(pitch), math.cos(roll), math.sin(roll)
    return np.array([[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]]) @ np.array([[1, 0, 0], [0, cx, -sx], [0, sx, cx]]) @ np.array([[cz, -sz, 0], [sz, cz, 0], [0, 0, 1]])

class K:
    def __init__(self): self.m = Mesh(); self.st = [(np.eye(3), np.zeros(3))]
    # вложенные системы координат: with k.at((x, y, z), yaw): …
    def at(self, pos=(0, 0, 0), yaw=0, pitch=0, roll=0, s=1.0):
        k = self
        class C:
            def __enter__(c): A, t = k.st[-1]; k.st.append((A @ (rot(yaw, pitch, roll) * np.asarray(s, float)), A @ np.asarray(pos, float) + t)); return k
            def __exit__(c, *a): k.st.pop()
        return C()
    def raw(self, mat, V, F, UV=None, N=None):
        V = np.asarray(V, float).reshape(-1, 3); F = np.asarray(F).reshape(-1, 3); A, t = self.st[-1]
        if N is None:   # грани — плоские
            T = V[F]; n = np.cross(T[:, 1] - T[:, 0], T[:, 2] - T[:, 0]); n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)
            if UV is None: UV = self.planar(T.reshape(-1, 3), np.repeat(n, 3, 0))
            else: UV = np.asarray(UV, float)[F].reshape(-1, 2)
            V = T.reshape(-1, 3); N = np.repeat(n, 3, 0); F = np.arange(len(V))
        N = np.asarray(N, float) @ np.linalg.inv(A); N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-12)
        self.m.add(mat, V @ A.T + t, N, np.asarray(UV, float) / mat.tile, F)
    @staticmethod
    def planar(p, n):
        """UV по граням: вдоль стены — метры, вверх — метры"""
        a = np.abs(n); u = np.where((a[:, 1] > 0.8), p[:, 0], np.where(a[:, 0] > a[:, 2], p[:, 2], p[:, 0]))
        # на скатах v идёт вдоль уклона
        hor = np.sqrt(np.maximum(1 - n[:, 1] ** 2, 1e-6)); v = np.where(a[:, 1] > 0.8, p[:, 2], -p[:, 1] / np.maximum(hor, 0.3))
        return np.stack([u, v], 1)
    def box(self, mat, c, s, yaw=0, pitch=0, roll=0, turn=False):
        h = np.asarray(s, float) / 2; V = np.array([[x, y, z] for x in (-1, 1) for y in (-1, 1) for z in (-1, 1)]) * h
        F = [0, 1, 3, 0, 3, 2, 4, 6, 7, 4, 7, 5, 0, 4, 5, 0, 5, 1, 2, 3, 7, 2, 7, 6, 0, 2, 6, 0, 6, 4, 1, 5, 7, 1, 7, 3]
        T = V[np.array(F).reshape(-1, 3)]; n = np.repeat(np.cross(T[:, 1] - T[:, 0], T[:, 2] - T[:, 0]), 3, 0); n /= np.linalg.norm(n, axis=1, keepdims=True)
        W = T.reshape(-1, 3) + (np.asarray(c, float) if not (yaw or pitch or roll) else np.asarray(c, float).sum()); uv = self.planar(W, n)
        if turn: uv = uv[:, ::-1]
        with self.at(c, yaw, pitch, roll): self.raw(mat, T.reshape(-1, 3), np.arange(36), uv, n)
    def beam(self, mat, a, b, w=0.2, h=None):
        """Брус от точки a до точки b сечением w×h"""
        a, b = np.asarray(a, float), np.asarray(b, float); d = b - a; L = np.linalg.norm(d)
        if L < 1e-6: return
        yaw = math.atan2(d[0], d[2]); pitch = -math.asin(np.clip(d[1] / L, -1, 1))
        with self.at((a + b) / 2, yaw, pitch):
            uvm = self.st[-1]; self.box(mat, (0, 0, 0), (w, h or w, L), turn=True)
    def tube(self, mat, pts, r, seg=10, caps=True, vary=None, closed=False):
        """Труба по точкам; r — число или список; vary(P, N) -> смещение вдоль нормали"""
        Q = np.asarray(pts, float); n = len(Q); r = np.broadcast_to(np.asarray(r, float), (n,))
        t = np.gradient(Q, axis=0) if not closed else np.roll(Q, -1, 0) - np.roll(Q, 1, 0); t /= np.maximum(np.linalg.norm(t, axis=1, keepdims=True), 1e-9)
        up = np.array([0, 1, 0.]) if abs(t[0][1]) < 0.9 else np.array([1., 0, 0]); u = np.cross(up, t[0]); u /= np.linalg.norm(u); U = []
        for i in range(n): u = u - t[i] * np.dot(u, t[i]); u /= np.linalg.norm(u); U.append(u)
        U = np.array(U); W = np.cross(t, U); a = np.linspace(0, 2 * math.pi, seg + 1)
        N = U[:, None] * np.cos(a)[None, :, None] + W[:, None] * np.sin(a)[None, :, None]; V = Q[:, None] + N * r[:, None, None]
        s = np.r_[0, np.cumsum(np.linalg.norm(np.diff(Q, axis=0), axis=1))]
        rep = max(1, round(2 * math.pi * float(r.mean()) / mat.tile)) * mat.tile   # целое число плиток по кругу — без шва
        UV = np.stack(np.broadcast_arrays((a / (2 * math.pi) * rep)[None, :], s[:, None]), -1)
        idx = np.arange(n * (seg + 1)).reshape(n, seg + 1); m = n - 1
        F = np.concatenate([np.stack([idx[:m, :-1], idx[:m, 1:], idx[1:, 1:]], -1).reshape(-1, 3), np.stack([idx[:m, :-1], idx[1:, 1:], idx[1:, :-1]], -1).reshape(-1, 3)])
        V = V.reshape(-1, 3); N = N.reshape(-1, 3)
        if vary is not None: V = V + N * np.asarray(vary(V, N))[:, None]; N = self.smooth(V, F, idx)
        self.raw(mat, V, F, UV.reshape(-1, 2), N)
        if caps and vary is None:
            for e, sg in ((0, -1), (n - 1, 1)):
                if r[e] < 1e-3: continue
                c = Q[e]; ring = V.reshape(n, seg + 1, 3)[e]; f = [[seg + 1, i, i + 1] if sg > 0 else [seg + 1, i + 1, i] for i in range(seg)]
                X = np.stack([np.cos(a), np.sin(a)], 1) * r[e]; self.raw(mat, np.r_[ring, [c]], f, np.r_[X, [[0, 0]]], np.repeat([t[e] * sg], seg + 2, 0))
    @staticmethod
    def smooth(V, F, idx=None):
        N = np.zeros_like(V); T = V[F]; fn = np.cross(T[:, 1] - T[:, 0], T[:, 2] - T[:, 0])
        for k in range(3): np.add.at(N, F[:, k], fn)
        if idx is not None: e = N[idx[:, 0]] + N[idx[:, -1]]; N[idx[:, 0]] = e; N[idx[:, -1]] = e
        return N / np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-12)
    def cyl(self, mat, c, r, h, seg=16, r2=None):
        """Столб: c — центр низа"""
        c = np.asarray(c, float); self.tube(mat, [c, c + [0, h, 0]], [r, r if r2 is None else r2], seg)
    def lathe(self, mat, prof, c=(0, 0, 0), seg=24, vary=None, flat=False):
        """Тело вращения: prof — [(радиус, высота)…] снизу вверх"""
        pr = np.asarray(prof, float); a = np.linspace(0, 2 * math.pi, seg + 1); n = len(pr)
        V = np.stack([pr[:, 0:1] * np.cos(a), np.repeat(pr[:, 1:2], seg + 1, 1), pr[:, 0:1] * np.sin(a)], -1).reshape(-1, 3) + np.asarray(c, float)
        s = np.r_[0, np.cumsum(np.linalg.norm(np.diff(pr, axis=0), axis=1))]; rep = max(1, round(2 * math.pi * pr[:, 0].max() / mat.tile)) * mat.tile
        UV = np.stack(np.broadcast_arrays((a / (2 * math.pi) * rep)[None, :], -s[:, None]), -1).reshape(-1, 2)
        idx = np.arange(n * (seg + 1)).reshape(n, seg + 1)
        F = np.concatenate([np.stack([idx[:-1, :-1], idx[1:, 1:], idx[:-1, 1:]], -1).reshape(-1, 3), np.stack([idx[:-1, :-1], idx[1:, :-1], idx[1:, 1:]], -1).reshape(-1, 3)])
        if vary is not None: d = V - np.asarray(c, float); d[:, 1] = 0; d /= np.maximum(np.linalg.norm(d, axis=1, keepdims=True), 1e-9); V = V + d * np.asarray(vary(V, d))[:, None]
        T = V[F]; ok = np.linalg.norm(np.cross(T[:, 1] - T[:, 0], T[:, 2] - T[:, 0]), axis=1) > 1e-9; F = F[ok]
        if flat: self.raw(mat, V, F, UV)
        else:   # резкие изломы профиля остаются резкими
            if vary is None and n > 2:
                for i in range(n - 1): self.lathe(mat, pr[i:i + 2], c, seg)
                return
            self.raw(mat, V, F, UV, self.smooth(V, F, idx))
    def poly(self, mat, pts, z0, z1, side=None):
        """Выдавить многоугольник (x, y) против часовой стрелки от z0 до z1"""
        p = np.asarray(pts, float); n = len(p); tr = earclip(p); V = np.r_[np.c_[p, np.full(n, z1)], np.c_[p, np.full(n, z0)]]
        F = [t for t in tr] + [(n + a, n + c, n + b) for a, b, c in tr]; self.raw(mat, V, F)
        S = []
        for i in range(n): j = (i + 1) % n; S += [(i, n + i, n + j), (i, n + j, j)]
        self.raw(side or mat, V, S)
    def gable(self, mat, w, d, y, h, over=0.6, th=0.18, wall=None, ridge=None):
        """Двускатная крыша: конёк вдоль X, скаты к ±Z; wall — материал фронтонов"""
        hw, hd = w / 2 + over, d / 2; sl = h / hd; e = hd + over
        for s in (1, -1):
            a = np.array([[-hw, y - over * sl, s * e], [hw, y - over * sl, s * e], [hw, y + h, 0], [-hw, y + h, 0]]); L = math.hypot(e, h + over * sl)
            uv = np.array([[0, L], [2 * hw, L], [2 * hw, 0], [0, 0]]); f = [0, 1, 2, 0, 2, 3] if s > 0 else [0, 2, 1, 0, 3, 2]
            n = np.array([0, hd, s * h]); n = n / np.linalg.norm(n); self.raw(mat, a + n * th, f, uv, np.repeat([n], 4, 0)); self.raw(mat, a, f[::-1], uv, np.repeat([-n], 4, 0))
            t = a + n * th
            for i, j in ((0, 1), (1, 2), (3, 0)): q = [a[i], a[j], t[j], t[i]]; self.raw(mat, q, [0, 1, 2, 0, 2, 3] if s > 0 else [0, 2, 1, 0, 3, 2])
        if ridge: self.beam(ridge, (-hw, y + h + th, 0), (hw, y + h + th, 0), 0.25, 0.18)
        if wall:
            for s in (1, -1):
                q = [[s * w / 2, y, hd], [s * w / 2, y, -hd], [s * w / 2, y + h, 0]]; self.raw(wall, q, [0, 1, 2] if s > 0 else [0, 2, 1])
    def pyr(self, mat, w, d, y, h, over=0.5, c=(0, 0)):
        """Шатровая крыша"""
        a, b = w / 2 + over, d / 2 + over; x, z = c; V = [[x - a, y, z + b], [x + a, y, z + b], [x + a, y, z - b], [x - a, y, z - b], [x, y + h, z]]; L = math.hypot(h, b)
        for i in range(4): j = (i + 1) % 4; wd = 2 * (a if i % 2 == 0 else b); self.raw(mat, [V[i], V[j], V[4]], [0, 1, 2], [[0, L], [wd, L], [wd / 2, 0]])
        self.raw(mat, V[:4], [0, 2, 1, 0, 3, 2])
    def wall(self, mat, w, h, c=(0, 0, 0), yaw=0, th=0.3, holes=(), frame=None, glass=None, sill=None, shut=None, lit=None, rng=None):
        """Стена с проёмами: c — середина низа, фасад в +Z. holes — (x, y, w, h[, 'door'|'arch'|'open']); рамы, стёкла, ставни"""
        xs = sorted({-w / 2, w / 2, *[a for o in holes for a in (o[0] - o[2] / 2, o[0] + o[2] / 2)]}); ys = sorted({0.0, h, *[a for o in holes for a in (o[1], o[1] + o[3])]})
        with self.at(c, yaw):
            for i in range(len(xs) - 1):
                j = 0
                while j < len(ys) - 1:
                    mx = (xs[i] + xs[i + 1]) / 2; hole = lambda q: any(abs(mx - o[0]) < o[2] / 2 and o[1] < (ys[q] + ys[q + 1]) / 2 < o[1] + o[3] for o in holes)
                    if hole(j): j += 1; continue
                    e = j
                    while e + 1 < len(ys) - 1 and not hole(e + 1): e += 1
                    y0, y1 = ys[j], ys[e + 1]; x0, x1 = xs[i], xs[i + 1]
                    for z, f in ((0, [0, 1, 2, 0, 2, 3]), (-th, [0, 2, 1, 0, 3, 2])): self.raw(mat, [[x0, y0, z], [x1, y0, z], [x1, y1, z], [x0, y1, z]], f)
                    j = e + 1
            for o in holes:
                x, y, ow, oh = o[:4]; kind = o[4] if len(o) > 4 else 'win'; a, b = x - ow / 2, x + ow / 2
                self.raw(mat, [[a, y, 0], [a, y, -th], [a, y + oh, -th], [a, y + oh, 0]], [0, 1, 2, 0, 2, 3]); self.raw(mat, [[b, y, 0], [b, y, -th], [b, y + oh, -th], [b, y + oh, 0]], [0, 2, 1, 0, 3, 2])
                self.raw(mat, [[a, y + oh, 0], [b, y + oh, 0], [b, y + oh, -th], [a, y + oh, -th]], [0, 2, 1, 0, 3, 2]); self.raw(mat, [[a, y, 0], [b, y, 0], [b, y, -th], [a, y, -th]], [0, 1, 2, 0, 2, 3])
                if kind == 'open' or not frame: continue
                f = 0.09; z = -th * 0.5
                if kind == 'door':
                    self.box(frame, (x, y + oh / 2, z), (ow, oh, 0.08)); self.box(sill or frame, (x, y + oh + 0.08, 0.04), (ow + 0.4, 0.16, 0.12)); self.box(P('knob', (.5, .4, .2), .3, 1), (b - .16, y + oh * .45, z + .07), (.05, .16, .06)); continue
                g = lit if lit is not None and rng is not None and rng.random() < 0.45 else glass
                self.raw(g, [[a, y, z], [b, y, z], [b, y + oh, z], [a, y + oh, z]], [0, 1, 2, 0, 2, 3])
                for cx, cw in ((a + f / 2, f), (b - f / 2, f), (x, f * .7)): self.box(frame, (cx, y + oh / 2, z + .03), (cw, oh, .07))
                for cy in (y + f / 2, y + oh - f / 2, y + oh * .55): self.box(frame, (x, cy, z + .03), (ow, f * .8, .07))
                if sill: self.box(sill, (x, y - .05, .05), (ow + .3, .1, .25))
                if shut:
                    for sg in (-1, 1): self.box(shut, (x + sg * (ow * .75 + .04), y + oh / 2, .04), (ow * .48, oh, .06))
    def rail(self, mat, a, b, h=1.0, step=1.2, w=0.08, bars=1):
        a, b = np.asarray(a, float), np.asarray(b, float); n = max(1, int(round(np.linalg.norm(b - a) / step)))
        for i in range(n + 1): p = a + (b - a) * i / n; self.box(mat, p + [0, h / 2, 0], (w, h, w))
        for j in range(bars + 1): y = h * (1 - j * 0.45); self.beam(mat, a + [0, y, 0], b + [0, y, 0], w)
    def rock(self, mat, c, r, seed=0, seg=28, amp=0.35, f=1.3, flat=0.0):
        """Валун/глыба: сфера, смятая шумом"""
        a = np.linspace(0, 2 * math.pi, seg + 1); b = np.linspace(-math.pi / 2, math.pi / 2, seg // 2 + 1); B, A = np.meshgrid(b, a, indexing='ij')
        V = np.stack([np.cos(B) * np.cos(A), np.sin(B), np.cos(B) * np.sin(A)], -1).reshape(-1, 3); V[(np.arange(len(V)) % (seg + 1)) == seg] = V[(np.arange(len(V)) % (seg + 1)) == 0]
        k = 1 + (fbm(V, f, 4, seed) - 0.5) * 2 * amp; V = V * k[:, None] * np.asarray(r, float); n = len(b); idx = np.arange(n * (seg + 1)).reshape(n, seg + 1)
        F = np.concatenate([np.stack([idx[:-1, :-1], idx[1:, 1:], idx[:-1, 1:]], -1).reshape(-1, 3), np.stack([idx[:-1, :-1], idx[1:, :-1], idx[1:, 1:]], -1).reshape(-1, 3)])
        R = float(np.mean(r)); rep = max(1, round(2 * math.pi * R / mat.tile)) * mat.tile; UV = np.stack([A.ravel() / (2 * math.pi) * rep, -B.ravel() * R], 1)
        self.raw(mat, V + np.asarray(c, float), F, UV, self.smooth(V, F, idx))
    def save(self, name):
        p = os.path.join(GAME, 'models', 'lm_%s.glb' % name); glb.write(p, [(name, self.m, None)]); lo, hi = self.m.bounds()
        return dict(id='lm_' + name, size=[float(x) for x in hi - lo], min=[float(x) for x in lo], tris=sum(len(np.concatenate(e[4])) // 3 for e in self.m.parts.values()))

def earclip(p):
    """Триангуляция простого многоугольника (против часовой)"""
    import mapbox_earcut as me
    q = np.asarray(p, np.float64); t = me.triangulate_float64(q, np.array([len(q)], np.uint32)).reshape(-1, 3); a = q[t]; f = ((a[:, 1] - a[:, 0])[:, 0] * (a[:, 2] - a[:, 0])[:, 1] - (a[:, 1] - a[:, 0])[:, 1] * (a[:, 2] - a[:, 0])[:, 0])
    return [tuple(int(v) for v in (x if s > 0 else x[::-1])) for x, s in zip(t, f) if abs(s) > 1e-9]
    idx = list(range(len(p))); out = []; cr = lambda a, b, c: (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]); g = 0
    while len(idx) > 3 and g < 5000:
        g += 1
        for k in range(len(idx)):
            i, j, l = idx[k - 1], idx[k], idx[(k + 1) % len(idx)]
            if cr(p[i], p[j], p[l]) <= 1e-12: continue
            if any(q not in (i, j, l) and cr(p[i], p[j], p[q]) >= -1e-12 and cr(p[j], p[l], p[q]) >= -1e-12 and cr(p[l], p[i], p[q]) >= -1e-12 for q in idx): continue
            out.append((i, j, l)); idx.pop(k); break
        else: idx.pop(0)
    out.append(tuple(idx)); return out

def arch_poly(w, h, ow, oh, seg=14, top=None):
    """Стена w×h с арочным проёмом ow×oh снизу (многоугольник для poly). top — точки верхнего края вместо прямого"""
    r = ow / 2; ys = max(oh - r, 0); a = np.linspace(math.pi, 0, seg + 1)
    pts = [(-w / 2, 0), (-r, 0)] + [(r * math.cos(t), ys + (oh - ys) * math.sin(t)) for t in a] + [(r, 0), (w / 2, 0)]
    return pts + (top or [(w / 2, h), (-w / 2, h)])
def crenel(w, h, n, d=0.8):
    """Зубцы: верхний край справа налево"""
    s = w / (2 * n + 1); out = []
    for i in range(2 * n + 1): x = w / 2 - i * s; y = h + (d if i % 2 == 0 else 0); out += [(x, y), (x - s, y)]
    return out
