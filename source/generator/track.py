# Генератор трассы: рельеф (.terrain), дорога, поребрики, ограждения, декорации, сцена .tscn и данные для Lua
import numpy as np, os, json, math
from scipy.spatial import cKDTree
from scipy.ndimage import gaussian_filter, gaussian_filter1d
import glb
from glb import Mat, Mesh
from qscene import N, C, save, model
from terrainfile import write_terrain, normalize_splat
import tex

TEXDIR = 'res://tex/'

# ---------------------------------------------------------------- центральная линия
def catmull(P, n_per):
    P = np.asarray(P, float); M = len(P); out = []
    for i in range(M):
        p0, p1, p2, p3 = P[(i - 1) % M], P[i], P[(i + 1) % M], P[(i + 2) % M]
        for t in np.linspace(0, 1, n_per, endpoint=False):
            t2, t3 = t * t, t * t * t
            out.append(0.5 * ((2 * p1) + (-p0 + p2) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t2 + (-p0 + 3 * p1 - 3 * p2 + p3) * t3))
    return np.array(out)

def resample_loop(P, ds):
    P = np.asarray(P, float); Q = np.vstack([P, P[:1]]); seg = np.linalg.norm(np.diff(Q, axis=0), axis=1)
    s = np.concatenate([[0], np.cumsum(seg)]); L = s[-1]; m = int(L / ds); t = np.linspace(0, L, m, endpoint=False)
    out = np.stack([np.interp(t, s, Q[:, k]) for k in range(Q.shape[1])], 1)
    return out, L

def polar_loop(R0, harm, seed, npts=48, squash=(1, 1)):
    r = np.random.default_rng(seed); th = np.linspace(0, 2 * np.pi, npts, endpoint=False); rr = np.ones_like(th)
    for k, a in harm: rr += a * np.sin(k * th + r.random() * 6.28)
    return np.stack([np.cos(th) * R0 * rr * squash[0], np.sin(th) * R0 * rr * squash[1]], 1)

class Line:
    def __init__(self, ctrl, ds=2.0, smooth=1):
        P2 = catmull(ctrl, 24)
        P2, L = resample_loop(P2, ds)
        for _ in range(smooth):   # сглаживание кривизны
            P2 = (np.roll(P2, 1, 0) + 2 * P2 + np.roll(P2, -1, 0)) / 4
        self.xz, self.L = resample_loop(P2, ds); self.n = len(self.xz); self.ds = self.L / self.n
        d = np.roll(self.xz, -1, 0) - np.roll(self.xz, 1, 0); d /= np.linalg.norm(d, axis=1, keepdims=True)
        self.t2 = d; self.r2 = np.stack([-d[:, 1], d[:, 0]], 1)   # вправо по ходу (x, z): t=(tx,tz) → right=(-tz, tx)
        a = np.arctan2(d[:, 1], d[:, 0]); da = np.angle(np.exp(1j * (np.roll(a, -1) - np.roll(a, 1)))) / (2 * self.ds)
        self.curv = gaussian_filter1d(da, 3, mode='wrap')   # 1/м, + поворот направо? (знак относительно right)
        self.tree = cKDTree(self.xz)

# ---------------------------------------------------------------- рельеф
class _TX:
    def __init__(self, fs): self.fs = fs
    def ridged(self, n, f, o, s): return tex.ridged(n, f * self.fs, o, s)
    def fbm(self, n, f, o, s, gain=0.5): return tex.fbm(n, f * self.fs, o, s, gain)

def heightfield(n, size, theme, seed, fs=1):
    r = np.random.default_rng(seed); tex = _TX(fs)
    T = theme['relief']; H = theme.get('relief_height', 60)
    if T == 'mountains': h = tex.ridged(n, 4, 9, seed) ** 1.35 * H + tex.fbm(n, 2, 4, seed + 7) * H * 0.6 + tex.fbm(n, 12, 6, seed + 5) * H * 0.06
    elif T == 'hills': h = tex.fbm(n, 4, 9, seed) * H + tex.fbm(n, 16, 6, seed + 3) * H * 0.08
    elif T == 'desert':
        mesa = np.clip((tex.fbm(n, 5, 7, seed) - 0.55) * 8, 0, 1); dunes = tex.fbm(n, 10, 6, seed + 1)
        h = np.round(mesa * 3) / 3 * H + dunes * H * 0.15 + tex.ridged(n, 12, 5, seed + 2) * H * 0.05
    elif T == 'flat': h = tex.fbm(n, 4, 6, seed) * H
    elif T == 'island':
        yy, xx = (np.mgrid[0:n, 0:n] / (n - 1) - 0.5) * size / 2048.0; rad = np.sqrt(xx ** 2 + yy ** 2)
        isl = np.clip(1 - rad / 0.62, 0, 1) ** 0.7
        h = (isl * 1.25 - 0.25) * H + tex.fbm(n, 6, 8, seed) * H * 0.6 * isl + tex.ridged(n, 4, 7, seed + 1) * H * 0.7 * isl ** 2
    elif T == 'port':
        yy, xx = (np.mgrid[0:n, 0:n] / (n - 1) - 0.5) * size; e = np.maximum(np.abs(xx) / theme.get('land', (900, 700))[0], np.abs(yy) / theme.get('land', (900, 700))[1])
        f = np.clip((e - 1) * 8, 0, 1); h = 2.6 * (1 - f) - 12 * f + tex.fbm(n, 16, 5, seed) * 0.3
    elif T == 'valley':
        yy, xx = (np.mgrid[0:n, 0:n] / (n - 1) - 0.5) * size / 2048.0; rad = np.sqrt(xx ** 2 + yy ** 2)
        h = (np.clip(rad - 0.3, 0, 1) ** 1.5) * H * 2.2 + tex.ridged(n, 4, 8, seed) * H * 0.5 * np.clip(rad * 1.6, 0, 1) + tex.fbm(n, 8, 6, seed + 2) * H * 0.08
    elif T == 'bayhills':   # суша-прямоугольник с холмами (город), вокруг море; far_shore — дальний берег на севере (за заливом)
        yy, xx = (np.mgrid[0:n, 0:n] / (n - 1) - 0.5) * size; lx, lz = theme['land']; cx, cz = theme.get('land_c', (0, 0))
        e = np.maximum(np.abs(xx - cx) / lx, np.abs(yy - cz) / lz); land = 1 - np.clip((e - 1) * theme.get('shore', 6.0), 0, 1)
        if theme.get('far_shore'): land = np.maximum(land, np.clip((-yy - theme['far_shore']) / 200.0, 0, 1))
        land = land * land * (3 - 2 * land)
        hills = tex.fbm(n, 4, 8, seed) * H + tex.fbm(n, 14, 5, seed + 3) * H * 0.1
        h = land * (2.2 + hills) + (1 - land) * -14.0 + tex.fbm(n, 16, 5, seed + 9) * 0.3
    else: raise ValueError(T)
    return h.astype(np.float64)

def sample_h(h, size, x, z):
    n = h.shape[0]; c = size / (n - 1); fx = (np.asarray(x) + size / 2) / c; fz = (np.asarray(z) + size / 2) / c
    x0 = np.clip(np.floor(fx).astype(int), 0, n - 2); z0 = np.clip(np.floor(fz).astype(int), 0, n - 2); tx = np.clip(fx - x0, 0, 1); tz = np.clip(fz - z0, 0, 1)
    return (h[z0, x0] * (1 - tx) * (1 - tz) + h[z0, x0 + 1] * tx * (1 - tz) + h[z0 + 1, x0] * (1 - tx) * tz + h[z0 + 1, x0 + 1] * tx * tz)

# ---------------------------------------------------------------- геометрия ленты вдоль трассы
def ribbon(mesh, mat, pts_l, pts_r, v_coord, uv_u=(0, 1), closed=True, flip=False, cols=1):
    """Лента между левым и правым краем; cols — столбцов (для изгиба профиля не используется)"""
    M = len(pts_l); P = np.empty((M * 2, 3)); UV = np.empty((M * 2, 2))
    P[0::2] = pts_l; P[1::2] = pts_r; UV[0::2, 0] = uv_u[0]; UV[1::2, 0] = uv_u[1]; UV[0::2, 1] = v_coord; UV[1::2, 1] = v_coord
    I = []
    rng = range(M) if closed else range(M - 1)
    for i in rng:
        j = (i + 1) % M; a, b, c, d = 2 * i, 2 * i + 1, 2 * j, 2 * j + 1
        I += ([a, b, c, b, d, c] if not flip else [a, c, b, b, c, d])
    I = np.array(I)
    if closed:   # шов по v: дублировать первый ряд с v = длина
        P = np.vstack([P, P[:2]]); UV = np.vstack([UV, [[uv_u[0], v_coord[-1] + (v_coord[-1] - v_coord[-2])], [uv_u[1], v_coord[-1] + (v_coord[-1] - v_coord[-2])]]])
        I = np.where(I >= 0, I, I)
        last = M - 1; I = I.reshape(-1, 6)
        I[last] = ([2 * last, 2 * M, 2 * last + 1, 2 * last + 1, 2 * M, 2 * M + 1] if not flip else [2 * last, 2 * last + 1, 2 * M, 2 * last + 1, 2 * M + 1, 2 * M])
        I = I.reshape(-1)
    Nn = glb.calc_normals(P, I)
    mesh.add(mat, P, Nn, UV, I)

def extrude(mesh, mat, path, up, right, profile, v_scale=1.0, closed=False, u_from_profile=True, flip=False):
    """Выдавливание профиля [(r, y)] (в метрах, вправо/вверх) вдоль path (M,3) с локальными right/up."""
    path = np.asarray(path); M = len(path); K = len(profile); prof = np.asarray(profile, float)
    seg = np.linalg.norm(np.diff(path, axis=0), axis=1); s = np.concatenate([[0], np.cumsum(seg)])
    plen = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(prof, axis=0), axis=1))])
    P, UV, I = [], [], []
    for i in range(M):
        for k in range(K):
            P.append(path[i] + right[i] * prof[k, 0] + up[i] * prof[k, 1]); UV.append((plen[k] if u_from_profile else k / (K - 1), s[i] * v_scale))
    for i in range(M - 1):
        for k in range(K - 1):
            a = i * K + k; b = a + 1; c = a + K; d = c + 1
            I += ([a, c, b, b, c, d] if not flip else [a, b, c, b, d, c])
    P = np.array(P); I = np.array(I)
    mesh.add(mat, P, glb.calc_normals(P, I), np.array(UV), I)

def offset_polyline(line, prof_y, off, side, min_clear):
    """Точки ограждения на расстоянии off от оси (side=+1 справа, −1 слева); выбрасываются точки ближе min_clear к оси (внутри шпилек)."""
    p2 = line.xz + line.r2 * off * side
    d, _ = line.tree.query(p2)
    keep = d > min_clear
    return p2, keep

def segments(keep, closed=True):
    """Непрерывные участки из маски (индексы)"""
    n = len(keep); segs = []; cur = []
    for i in range(n):
        if keep[i]: cur.append(i)
        elif cur: segs.append(cur); cur = []
    if cur:
        if closed and segs and segs[0][0] == 0 and keep[-1]: segs[0] = cur + segs[0]
        else: segs.append(cur)
    if len(segs) == 1 and len(segs[0]) == n and closed: segs[0] = segs[0] + [segs[0][0]]
    return [s for s in segs if len(s) > 2]

# ---------------------------------------------------------------- материалы
def tmat(name, base, color=(1, 1, 1, 1), metal=0.0, rough=1.0, emissive=None, emit=False, blend=False, double=False, nscale=1.0, out='out/tex/'):
    pk = lambda b: next((b + e for e in ('.webp', '.png') if os.path.exists(b + e)), b + '.jpg')   # без потерь (WebP/PNG), если есть
    albedo = pk(out + base + '_albedo')
    nrm = pk(out + base + '_normal'); ormf = pk(out + base + '_orm'); em = pk(out + base + '_emit')
    return Mat(name, color=color, metal=metal, rough=rough, albedo=albedo if os.path.exists(albedo) else None,
               normal=nrm if os.path.exists(nrm) else None, orm=ormf if os.path.exists(ormf) else None,
               emissive=emissive, emissive_tex=em if emit and os.path.exists(em) else None, blend=blend, double=double, normal_scale=nscale)

# ---------------------------------------------------------------- сборка трассы
def build(T, outdir, resdir):
    """T — словарь темы трассы; outdir — папка проекта/tracks/<id>; resdir — 'res://tracks/<id>/'"""
    os.makedirs(outdir, exist_ok=True)
    rng = np.random.default_rng(T['seed'])
    n, size = T.get('n', 2049), T.get('size', 4096.0)
    W = T['width']; hw = W / 2
    line = Line(T['ctrl'], ds=2.0, smooth=T.get('smooth', 2))
    print(T['id'], 'длина %.0f м' % line.L, 'точек', line.n)
    # --- рельеф и высота дороги
    h0 = heightfield(n, size, T, T['seed'])
    if T.get('relief_offset'): h0 += T['relief_offset']
    if T.get('lake'):
        cell0 = size / (n - 1); xs0 = np.arange(n) * cell0 - size / 2; X0, Z0 = np.meshgrid(xs0, xs0); rad0 = np.sqrt(X0 ** 2 + Z0 ** 2)
        lr = T['lake']; inner = rad0 < lr; lvl = float(np.percentile(h0[inner], 25)); T['_lake'] = lvl
        fl = np.clip((rad0 - lr * 0.75) / (lr * 0.35), 0, 1); fl = fl * fl * (3 - 2 * fl)
        h0 = h0 * fl + np.minimum(h0, lvl - 3.0) * (1 - fl)
        T['road_min_h'] = lvl + 1.5
    hr = sample_h(h0, size, line.xz[:, 0], line.xz[:, 1])
    hr = np.maximum(hr, T.get('road_min_h', -1e9))
    win = T.get('profile_smooth', 60.0) / line.ds
    hr = gaussian_filter1d(hr, win, mode='wrap')
    if T.get('flat_road') is not None: hr = np.full_like(hr, T['flat_road'])
    # ограничение уклона
    g = T.get('max_grade', 0.08)
    # прежнее сглаживание не сходилось на крутых склонах (до 50–60% уклона — машина не могла заехать).
    # Теперь точно: нижняя и верхняя огибающие с наклоном g по длине кольца, их середина тоже не круче g
    nn = len(hr); ii = np.arange(nn); dd = np.abs(ii[:, None] - ii[None, :]); dd = np.minimum(dd, nn - dd) * line.ds
    lo_env = np.max(hr[None, :] - g * dd, axis=1); hi_env = np.min(hr[None, :] + g * dd, axis=1)
    hr = 0.5 * (lo_env + hi_env); del dd
    hr = gaussian_filter1d(hr, 3, mode='wrap')   # скруглить переломы профиля (на гребне и во впадине не подбрасывает)
    # гребни-трамплины на прямых (как улицы Сан-Франциско): машина на скорости отрывается от дороги
    cr = T.get('crests'); T['_crests'] = []
    if cr:
        s_al = np.arange(line.n) * line.ds; W2 = int((cr['L'] + 30) / line.ds)
        straight = np.array([np.abs(line.curv[np.arange(i - W2, i + W2) % line.n]).max() for i in range(line.n)])
        cand = [i for i in np.argsort(straight) if straight[i] < 1 / 350 and 160 < s_al[i] < line.L - 160]
        for i in cand:
            if len(T['_crests']) >= cr['n']: break
            if any(min(abs(s_al[i] - s_al[j]), line.L - abs(s_al[i] - s_al[j])) < cr.get('gap', 260) for j in T['_crests']): continue
            T['_crests'].append(int(i))
        for i in T['_crests']:
            d = (s_al - s_al[i] + line.L / 2) % line.L - line.L / 2
            hr = hr + cr['A'] * np.where(np.abs(d) < cr['L'], np.cos(np.pi * d / (2 * cr['L'])) ** 2, 0.0)
        print('  гребней', len(T['_crests']))
    # крен в поворотах
    bank = np.clip(-line.curv * T.get('bank', 25.0), -0.09, 0.09)
    bank = gaussian_filter1d(bank, 6, mode='wrap')
    # --- вырезание полотна в рельефе
    cell = size / (n - 1); xs = np.arange(n) * cell - size / 2
    X, Z = np.meshgrid(xs, xs)
    q = np.stack([X.ravel(), Z.ravel()], 1)
    dist, idx = line.tree.query(q, distance_upper_bound=T.get('carve', 70) + hw + 20)
    far = ~np.isfinite(dist); dist[far] = 1e9; idx[far] = 0
    dist = dist.reshape(n, n); idx = idx.reshape(n, n)
    road_y = hr[idx] - 0.35 - np.abs(bank[idx]) * hw
    flat = hw + 4.0; blend_w = T.get('carve', 70)
    f = np.clip((dist - flat) / blend_w, 0, 1); f = f * f * (3 - 2 * f)
    h = h0 * f + road_y * (1 - f)
    # насыпи не выше дороги рядом с полотном (видимость) — только в узкой полосе
    h = np.where(dist < flat, road_y, h)
    if T.get('sea_floor') is not None: h = np.maximum(h, T['sea_floor'])
    # --- дальний фон: рельеф 4× больше, края основного плавно переходят в него
    BD = 4; nb = 1025; sb = size * BD
    hb = heightfield(nb, sb, T, T['seed'] + 1, fs=BD) + T.get('relief_offset', 0)
    if T.get('backdrop_scale'): hb = (hb - hb.mean()) * T['backdrop_scale'] + hb.mean()
    if T.get('sea_floor') is not None: hb = np.maximum(hb, T['sea_floor'])
    bx = np.abs(X); bz = np.abs(Z); edge_d = size / 2 - np.maximum(bx, bz)
    fe = np.clip(edge_d / T.get('edge_blend', 350.0), 0, 1); fe = fe * fe * (3 - 2 * fe)
    hbs = sample_h(hb, sb, X, Z)
    h = h * fe + hbs * (1 - fe)
    cb = sb / (nb - 1); xb = np.arange(nb) * cb - sb / 2; XB, ZB = np.meshgrid(xb, xb)
    inside = (np.abs(XB) < size / 2 - 1) & (np.abs(ZB) < size / 2 - 1)
    hb = np.where(inside, hb - 40.0, hb)
    # --- слои: 1 растительность, 2 скалы (склоны), 3 обочина, 4 тема
    nx, nz = np.gradient(h, cell); slope = np.sqrt(nx * nx + nz * nz)
    w = np.zeros((n, n, 4))
    w[..., 0] = 1.0
    w[..., 1] = np.clip((slope - 0.55) * 4, 0, 1) * 1.5
    verge = np.clip(1 - (dist - (hw + 5)) / 8, 0, 1)
    w[..., 2] = verge * 3
    lay4 = T.get('layer4')
    if lay4 == 'snow_high':
        sl = max(np.quantile(h, T.get('snow_q', 0.8)), hr.max() + T.get('snow_above_road', 60)); T['_snow_line'] = sl
        top = np.clip((h - sl) / 40, 0, 1); w[..., 3] = top * 2.5
    elif lay4 == 'patches':
        w[..., 3] = np.clip((tex.fbm(n, 12, 6, T['seed'] + 9) - 0.55) * 5, 0, 1) * 1.2
    elif lay4 == 'beach':
        w[..., 3] = np.clip(1 - np.abs(h - T.get('beach_h', 1.0)) / 3.0, 0, 1) * 3
    if T.get('no_veg_far'):   # растительность только у трассы
        pass
    w[..., 0] *= (1 - verge)
    splat = normalize_splat(w)
    write_terrain(os.path.join(outdir, 'terrain.terrain'), h.astype(np.float32), splat, size, rev=1)
    # слои фона
    nxb, nzb = np.gradient(hb, cb); slb = np.sqrt(nxb ** 2 + nzb ** 2); wb = np.zeros((nb, nb, 4)); wb[..., 0] = 1; wb[..., 1] = np.clip((slb - 0.55) * 4, 0, 1) * 1.5
    if lay4 == 'snow_high': wb[..., 3] = np.clip((hb - T['_snow_line']) / 40, 0, 1) * 2.5
    elif lay4 == 'beach': wb[..., 3] = np.clip(1 - np.abs(hb - T.get('beach_h', 1.0)) / 3.0, 0, 1) * 3
    elif lay4 == 'patches': wb[..., 3] = np.clip((tex.fbm(nb, 12 * BD, 6, T['seed'] + 9) - 0.55) * 5, 0, 1) * 1.2
    write_terrain(os.path.join(outdir, 'backdrop.terrain'), hb.astype(np.float32), normalize_splat(wb), sb, rev=1)
    hmap_ds = h[::8, ::8].astype(np.float32)
    # --- дорога (полотно, юбка), куски для отсечения
    up3 = np.zeros((line.n, 3)); up3[:, 1] = 1
    R3 = np.stack([line.r2[:, 0], np.zeros(line.n), line.r2[:, 1]], 1)
    C3 = np.stack([line.xz[:, 0], hr, line.xz[:, 1]], 1)
    # крен: правый край ниже при повороте направо
    def edge(off):   # точка на расстоянии off вправо (с креном)
        return C3 + R3 * off[:, None] + up3 * (bank * off)[:, None] if np.ndim(off) else C3 + R3 * off + up3 * (bank * off)[:, None]
    s_along = np.arange(line.n) * line.ds
    road_mat = tmat('road_macro', T['road_tex'], rough=1, metal=0, nscale=1.5)
    shoulder_mat = tmat('shoulder_macro', T.get('shoulder_tex', 'shoulder'), color=T.get('shoulder_color', (0.55, 0.55, 0.55, 1)), nscale=1.4)
    curb_mat = tmat('curb', T.get('curb_tex', 'curb'))
    road_meshes = []; col_meshes = []
    CH = 100
    for c0 in range(0, line.n, CH):
        ids = list(range(c0, min(c0 + CH + 1, line.n + 1)))
        ids = [i % line.n for i in ids]
        m = Mesh()
        vv = np.array([s_along[i] if k < len(ids) - 1 or ids[-1] != 0 else line.L for k, i in enumerate(ids)])
        v = vv / T.get('road_tile', 12.0)
        L = edge(-hw)[ids]; Rr = edge(hw)[ids]
        # полотно — 4 полосы по ширине для плавного профиля
        cols = 4
        for k in range(cols):
            a = -hw + W * k / cols; b = -hw + W * (k + 1) / cols
            ribbon(m, road_mat, edge(a)[ids], edge(b)[ids], v, uv_u=(k / cols, (k + 1) / cols), closed=False)
        # обочины 1.5 м
        sh = T.get('shoulder', 1.5)
        ribbon(m, shoulder_mat, edge(-hw - sh)[ids] + np.array([0, -0.04, 0]), L, vv / 4, uv_u=(0, sh / 4), closed=False)
        ribbon(m, shoulder_mat, Rr, edge(hw + sh)[ids] + np.array([0, -0.04, 0]), vv / 4, uv_u=(0, sh / 4), closed=False)
        # юбка вниз (прячет щели с рельефом)
        Lo = edge(-hw - sh)[ids] + np.array([0, -0.04, 0]); Ro = edge(hw + sh)[ids] + np.array([0, -0.04, 0])
        ribbon(m, shoulder_mat, Lo - np.array([0, 1.5, 0]), Lo, vv / 4, uv_u=(0, 0.4), closed=False)
        ribbon(m, shoulder_mat, Ro, Ro - np.array([0, 1.5, 0]), vv / 4, uv_u=(0, 0.4), closed=False)
        road_meshes.append(('road%d' % (c0 // CH), m, None))
    glb.write(os.path.join(outdir, 'road.glb'), road_meshes)
    # --- поребрики в поворотах
    cm = Mesh(); k = np.abs(line.curv) > T.get('curb_curv', 1 / 120)
    k = gaussian_filter1d(k.astype(float), 4, mode='wrap') > 0.2
    for seg in segments(k):
        for side in (-1, 1):
            o0, o1 = hw - 0.05, hw + 1.1
            if side < 0: o0, o1 = -hw - 1.1, -hw + 0.05
            A = edge(np.full(line.n, o0))[seg]; B = edge(np.full(line.n, o1))[seg]
            mid = (A + B) / 2 + np.array([0, 0.07, 0])
            ss = s_along[seg] / 2.0
            ribbon(cm, curb_mat, A + [0, 0.015, 0], mid, ss, uv_u=(0, 0.5), closed=False)
            ribbon(cm, curb_mat, mid, B + [0, 0.015, 0], ss, uv_u=(0.5, 1), closed=False)
    if not cm.empty(): glb.write(os.path.join(outdir, 'curbs.glb'), [('curbs', cm, None)])
    # --- ограждения
    walls = Mesh(); wcol = Mesh(); posts = Mesh()
    wall_kind = T.get('walls', 'concrete'); off = hw + T.get('runoff', 6.0)
    wall_mat = tmat('wall_macro' if wall_kind == 'concrete' else 'wall', 'barrier' if wall_kind == 'concrete' else 'galv', metal=0 if wall_kind == 'concrete' else 1, rough=1, nscale=1.4)
    ad_mats = [tmat('ad%d' % i, 'ad%d' % i, rough=0.5) for i in range(6)]
    ads = Mesh()
    for side in (-1, 1):
        p2, keep = offset_polyline(line, None, off, side, off - 0.8)
        for seg in segments(keep):
            path = np.stack([p2[seg, 0], hr[seg] + bank[seg] * off * side - 0.1, p2[seg, 1]], 1)
            rr = R3[seg] * side; uu = up3[seg]
            if wall_kind == 'concrete':
                prof = [(-0.35, 0), (-0.32, 0.25), (-0.12, 0.95), (0.12, 0.95), (0.32, 0.25), (0.35, 0)]
                extrude(walls, wall_mat, path, uu, rr, prof, v_scale=1 / 4.0, flip=side > 0)
            else:   # отбойник: стойки и балка
                prof = [(-0.02, 0.5), (-0.12, 0.6), (-0.02, 0.7), (-0.12, 0.8), (-0.02, 0.9)]
                extrude(walls, wall_mat, path, uu, rr, prof, v_scale=1 / 4.0, flip=side > 0)
                for i in range(0, len(seg), 2):
                    glb.box(posts, wall_mat, path[i] + rr[i] * 0.08 + [0, 0.42, 0], (0.12, 0.84, 0.12))
            # стена столкновений (невидимая)
            # замкнутый брус 0,6 × 3,1 м наружу от трассы: тонкая низкая лента подбрасывала машину через стену
            extrude(wcol, wall_mat, path, uu, rr, [(0, -0.5), (0, 2.6), (0.6, 2.6), (0.6, -0.5), (0, -0.5)], v_scale=1, flip=side > 0)
            # рекламные щиты над ограждением местами
            if T.get('ads', True):
                for i in range(int(rng.integers(5, 40)), len(seg) - 6, int(rng.integers(55, 90))):
                    a, b = path[i], path[i + 5]; d = b - a; L2 = np.linalg.norm(d)
                    if L2 < 6: continue
                    pm = ad_mats[int(rng.integers(6))]
                    pa = a + rr[i] * 0.6; pb = b + rr[i + 5] * 0.6
                    P = np.array([pa + [0, 1.1, 0], pb + [0, 1.1, 0], pb + [0, 3.0, 0], pa + [0, 3.0, 0]])
                    for Pq in (P, P[[1, 0, 3, 2]]):
                        ads.add(pm, Pq, glb.calc_normals(Pq, [0, 1, 2, 0, 2, 3]), [(0, 1), (1, 1), (1, 0), (0, 0)], [0, 1, 2, 0, 2, 3])
                    for pp, ri in ((pa, rr[i]), (pb, rr[i + 5])): glb.box(ads, wall_mat, pp + [0, 1.5, 0], (0.1, 3.0, 0.1))
    glb.write(os.path.join(outdir, 'walls.glb'), [('walls', walls, None), ('posts', posts, None), ('ads', ads, None)])
    glb.write(os.path.join(outdir, 'walls_col.glb'), [('col', wcol, None)])
    # --- старт: арка, клетчатая линия, сетка мест
    start = Mesh(); sm_checker = Mat('checker', albedo='out/tex/checker_albedo.jpg', rough=0.6)
    i0 = 0; c = C3[i0]; r = R3[i0]; t3 = np.array([line.t2[i0, 0], 0, line.t2[i0, 1]])
    P = np.array([c - r * hw + t3 * -1.0 + [0, 0.02, 0], c + r * hw + t3 * -1.0 + [0, 0.02, 0], c + r * hw + t3 * 1.0 + [0, 0.02, 0], c - r * hw + t3 * 1.0 + [0, 0.02, 0]])
    start.add(sm_checker, P, [(0, 1, 0)] * 4, [(0, 0), (W / 2, 0), (W / 2, 0.5), (0, 0.5)], [0, 1, 2, 0, 2, 3])
    truss = tmat('truss', 'wall_dark', color=(0.78, 0.8, 0.83, 1), rough=0.32, metal=0.9)
    housing = tmat('led_housing', 'wall_dark', color=(0.12, 0.12, 0.13, 1), rough=0.45, metal=0.6)
    banner = Mat('banner', albedo='out/tex/ad0_albedo.jpg', rough=0.35, emissive=(1.8, 1.8, 1.8), emissive_tex='out/tex/ad0_albedo.jpg')
    lamp = Mat('gantry_lamp', color=(1, 0.95, 0.85, 1), rough=0.3, emissive=(9.0, 7.6, 5.4))
    up = np.array([0.0, 1.0, 0.0]); fw = np.cross(r, up); fw /= np.linalg.norm(fw)

    def tube(m, p0, p1, th=0.1):
        d = np.asarray(p1, float) - np.asarray(p0, float); L = np.linalg.norm(d)
        if L < 1e-4: return
        y = d / L; x = np.cross(y, fw if abs(np.dot(y, fw)) < 0.9 else r); x /= np.linalg.norm(x); z = np.cross(x, y)
        glb.box(start, m, (np.asarray(p0) + np.asarray(p1)) / 2, (th, L, th), rot=np.stack([x, y, z], 1))

    def truss_seg(p0, p1, a1, a2, h=0.5, step=1.0):
        """решётчатая ферма от p0 до p1, сечение квадратное h×h в осях a1, a2"""
        cs = [a1 * sa * h + a2 * sb * h for sa, sb in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
        for cc in cs: tube(truss, p0 + cc, p1 + cc, 0.13)
        n = max(2, int(np.linalg.norm(p1 - p0) / step))
        for k in range(n + 1):
            q = p0 + (p1 - p0) * k / n
            for j in range(4): tube(truss, q + cs[j], q + cs[(j + 1) % 4], 0.06)
            if k < n:
                q2 = p0 + (p1 - p0) * (k + 1) / n
                for j in range(4):
                    if (k + j) % 2: tube(truss, q + cs[j], q2 + cs[(j + 1) % 4], 0.05)
                    else: tube(truss, q + cs[(j + 1) % 4], q2 + cs[j], 0.05)

    top = 8.4
    for sd in (-1, 1):
        base = c + r * (hw + 2.0) * sd
        truss_seg(base + up * 0.0, base + up * (top + 0.5), r, fw, 0.45)
        glb.box(start, housing, base + up * 0.15, (1.6, 0.3, 1.6), rot=np.stack([r, up, fw], 1))
    truss_seg(c - r * (hw + 2.45) + up * top, c + r * (hw + 2.45) + up * top, up, fw, 0.45)
    # светодиодное табло под фермой, светится с двух сторон
    BW = hw * 2 + 1.0; rotm = np.stack([r, up, fw], 1)
    glb.box(start, housing, c + up * 6.85, (BW + 0.3, 1.5, 0.35), rot=rotm)
    for sd in (-1, 1):
        o = fw * 0.18 * sd
        Pq = np.array([c - r * BW / 2 + up * 6.2 + o, c + r * BW / 2 + up * 6.2 + o, c + r * BW / 2 + up * 7.5 + o, c - r * BW / 2 + up * 7.5 + o])
        if sd < 0: Pq = Pq[[1, 0, 3, 2]]
        start.add(banner, Pq, glb.calc_normals(Pq, [0, 1, 2, 0, 2, 3]), [(0, 1), (1, 1), (1, 0), (0, 0)], [0, 1, 2, 0, 2, 3])
    # ряд прожекторов под фермой
    for k in range(-3, 4):
        p = c + r * (k / 3.0) * (hw - 0.5) + up * (top - 0.62)
        glb.box(start, housing, p + up * 0.05, (0.55, 0.22, 0.4), rot=rotm)
        glb.box(start, lamp, p - up * 0.07, (0.46, 0.04, 0.32), rot=rotm)
    glb.write(os.path.join(outdir, 'start.glb'), [('start', start, None)])
    # места старта (позиции машин): ряды по 2, через 8 м назад
    grid = []
    for k in range(12):
        row, colm = k // 2, k % 2; i = (-(6 + row * 8) / line.ds) % line.n; i = int(i)
        pos = C3[i] + R3[i] * (-W * 0.22 if colm == 0 else W * 0.22) + [0, 0.6, 0]
        yaw = math.atan2(-line.t2[i, 0], -line.t2[i, 1])   # −Z вперёд
        grid.append((pos.tolist(), yaw))
    # --- данные для Lua: точки оси (каждые ~4 м), ширина, высоты
    step = 2
    pts = C3[::step]; tg = line.t2[::step]
    lua = ['-- создано генератором трасс', 'return {', '  length = %.1f,' % line.L, '  width = %.2f,' % W, '  step = %.3f,' % (line.ds * step),
           '  name = %s,' % json.dumps(T['name'], ensure_ascii=False), '  grip = %.2f,' % T.get('grip', 1.0), '  pts = {']
    for p in pts: lua.append('    {%.2f,%.2f,%.2f},' % (p[0], p[1], p[2]))
    lua.append('  },'); lua.append('  curv = {')
    cv = gaussian_filter1d(line.curv, 4, mode='wrap')[::step]
    lua.append('    ' + ','.join('%.4f' % x for x in cv)); lua.append('  },')
    lua.append('  grid = {')
    for p, y in grid: lua.append('    {%.2f,%.2f,%.2f,%.4f},' % (p[0], p[1], p[2], y))
    lua.append('  },')
    lua.append('}')
    open(os.path.join(outdir, 'data.lua'), 'w', encoding='utf-8').write('\n'.join(lua))
    # мини-карта: PNG силуэт трассы
    minimap(line, os.path.join(outdir, 'map.png'))
    return dict(line=line, h=h, hr=hr, C3=C3, R3=R3, size=size, n=n, dist=dist, grid=grid, bank=bank)

def minimap(line, path, S=512):
    from PIL import Image, ImageDraw
    xz = line.xz; lo = xz.min(0); hi = xz.max(0); sc = (S - 40) / max(hi - lo); off = (S - (hi - lo) * sc) / 2
    P = [(float((p[0] - lo[0]) * sc + off[0]), float((p[1] - lo[1]) * sc + off[1])) for p in xz]
    im = Image.new('RGBA', (S, S), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    d.line(P + [P[0]], fill=(0, 0, 0, 160), width=14, joint='curve'); d.line(P + [P[0]], fill=(235, 240, 255, 255), width=7, joint='curve')
    im.save(path)
    json.dump({'lo': lo.tolist(), 'scale': sc, 'off': off.tolist(), 'size': S}, open(path.replace('.png', '.json'), 'w'))
