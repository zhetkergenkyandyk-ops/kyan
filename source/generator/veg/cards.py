"""cards.py — карточки листвы и травы из 3D-сканов Poly Haven (CC0): атласы веток 2×2 и пучков травы, цвет+альфа и нормали, PNG без потерь.
Каждая ветка — кусок настоящего дерева: листья выбираются целиком (связные куски сетки), края естественные, а не обрезанные."""
import sys; sys.path.insert(0, __file__.rsplit('/', 1)[0]); from bakelib import *
from scipy.sparse import coo_matrix; from scipy.sparse.csgraph import connected_components; from scipy import ndimage
OUT = os.path.join(S, 'game', 'tex', 'veg'); os.makedirs(OUT, exist_ok=True)

def alpha(m, names):   # прозрачность — отдельный файл источника
    for k, n in enumerate(m.names):
        for key, f in names.items():
            if key == n: a = Image.open(glob.glob(m.dir + '/textures/' + f)[0]); a = np.asarray(a.convert('L') if a.mode not in ('I;16', 'I') else Image.fromarray((np.asarray(a) / 257).astype(np.uint8))); m.tex[k][0][..., 3] = a
def comps(m, f):   # связные куски (лист, веточка): номер куска и центр
    F = m.F[f]; n = len(m.P); g = coo_matrix((np.ones(len(F) * 2), (np.r_[F[:, 0], F[:, 1]], np.r_[F[:, 1], F[:, 2]])), shape=(n, n)); _, lab = connected_components(g, directed=False)
    l = lab[F[:, 0]]; _, l = np.unique(l, return_inverse=True); c = m.P[F].mean(1); cnt = np.bincount(l); C = np.stack([np.bincount(l, c[:, k]) / cnt for k in range(3)], 1); return l, C
def finish(o, grow=24):   # цвет непрозрачных пикселей растекается под прозрачные: у края листа нет тёмной каймы
    a = o[..., 3]; ok = a > 0.35; idx = ndimage.distance_transform_edt(~ok, return_distances=False, return_indices=True)
    c = o[..., :3] / np.maximum(a, 1e-4)[..., None]; c = c[idx[0], idx[1]]; n = o[..., 4:7][idx[0], idx[1]]; n = n / np.maximum(np.linalg.norm(n, axis=-1, keepdims=True), 1e-5)
    return c, a, n
def save(name, c, a, n, tone=None):
    if tone: c = tone(c)
    Image.fromarray((np.dstack([srgb(c), a]) * 255 + 0.5).clip(0, 255).astype(np.uint8), 'RGBA').save(OUT + '/%s.png' % name, optimize=True)
    if n is not None: Image.fromarray(((n * 0.5 + 0.5) * 255 + 0.5).clip(0, 255).astype(np.uint8), 'RGB').save(OUT + '/%s_n.png' % name, optimize=True)
def grid(cells, cols):
    rows = [np.concatenate(cells[i:i + cols], 1) for i in range(0, len(cells), cols)]; return np.concatenate(rows, 0)

def big(m, lim):   # крупные треугольники — ствол и толстые сучья (в карточку не идут)
    a = m.P[m.F]; return np.maximum(np.linalg.norm(a[:, 1] - a[:, 0], axis=1), np.linalg.norm(a[:, 2] - a[:, 1], axis=1)) > lim

def clusters(mid, al, leaf, r, seed, px=1024, twig=0.75, trunk=(), lim=0.05):
    """четыре куска кроны: взгляд снаружи, вверх — вверх; листья в эллипсе и слое глубины целиком"""
    m = Model(mid); alpha(m, al); f = np.arange(len(m.F)); isleaf = m.M == m.names.index(leaf); lab, C = comps(m, f); lf = isleaf
    L = C[np.unique(lab[lf])]; ctr = np.median(L, 0); rng = np.random.default_rng(seed); cells = []; best = []
    thickf = big(m, lim * r) & ~lf; 
    for t_ in trunk: thickf |= m.M == m.names.index(t_)
    tree_r = np.percentile(np.linalg.norm(L - ctr, axis=1), 85)
    for t in range(60):   # самые плотные и равномерные куски
        p = L[rng.integers(len(L))]; d = p - ctr
        if np.linalg.norm(d) < tree_r * 0.75: continue
        z = d / np.linalg.norm(d); z[1] *= 0.6; z /= np.linalg.norm(z); x = np.cross([0, 1, 0], z); x /= np.linalg.norm(x); y = np.cross(z, x); R = np.stack([x, y, z]); q = (L - p) @ R.T
        w = (q[:, 0] ** 2 + q[:, 1] ** 2 < r * r) & (q[:, 2] > -r * 1.1) & (q[:, 2] < r * 0.8); h = np.histogram2d(q[w, 0], q[w, 1], 5, [[-r, r]] * 2)[0]; best.append((-(h > h.max() * 0.12).sum() - 0.0001 * w.sum(), t, p, R))
    best.sort(key=lambda b: b[:2]); used = []
    for b in best:
        if any(np.linalg.norm(b[2] - u) < r * 1.2 for u in used): continue
        used.append(b[2]); p, R = b[2], b[3]; q = (C - p) @ R.T; ang = np.arctan2(q[:, 1], q[:, 0]); rr = r * (0.86 + 0.1 * np.sin(ang * 3 + b[1]) + 0.06 * np.sin(ang * 7 + 2 * b[1]))
        ok = (np.hypot(q[:, 0], q[:, 1]) < rr) & (q[:, 2] > -r * 1.1) & (q[:, 2] < r * 0.8); sel = ok[lab] & lf
        tc = (m.P[m.F].mean(1) - p) @ R.T; thick = np.zeros(len(f), bool); sel |= ~lf & ~thickf & (np.hypot(tc[:, 0], tc[:, 1]) < r * twig) & (tc[:, 2] > -r * 1.0) & (tc[:, 2] < r * 0.7)
        cells.append(bake(m, f[sel], R, (-r * 1.03, -r * 1.03, r * 1.03, r * 1.03), px, px, pos=m.P - p)); print(mid, 'кусок', len(cells), int(sel.sum()), 'покрытие %.2f' % (cells[-1][..., 3] > .5).mean())
        if len(cells) == 4: break
    return finish(grid(cells, 2))

def fir(px=1024):   # лапы ели целиком: вид сверху, основание у ствола — внизу карточки; из многих направлений берутся самые густые
    m = Model('fir_sapling_medium'); alpha(m, {'fir_sapling_medium_twigs': '*twigs_alpha*'}); best = []; thick = big(m, 0.12) & (m.M != 1) | (m.M == 2)
    for nm in m.nodes:
        f = np.arange(*m.nodes[nm]); f = f[~thick[f]]; c = m.P[m.F[f]].mean(1); rad = np.hypot(c[:, 0], c[:, 2]); a = np.arctan2(c[:, 2], c[:, 0]); H = c[:, 1].max()
        for h in np.linspace(0.18, 0.62, 7) * H:
            for az in np.linspace(0, 2 * np.pi, 16)[:-1]:
                da = np.abs((a - az + np.pi) % (2 * np.pi) - np.pi); lat = rad * np.sin(np.minimum(da, 1.5)); sl = (np.abs(c[:, 1] - h) < 0.36) & (rad > 0.12) & (da < 1.4); Lb = np.percentile(rad[sl & (da < 0.3)], 99.5) if (sl & (da < 0.3)).sum() > 500 else 0
                if Lb < 1.0: continue
                w = Lb * 0.34; sel = sl & (lat < w * (0.35 + 0.65 * np.sin(np.clip(rad / Lb, 0, 1) * np.pi) ** 0.6)) & (rad < Lb)
                g = np.histogram2d(lat[sel] * np.sign(np.sin(a[sel] - az)), rad[sel], [10, 14], [[-w, w], [0, Lb]])[0]; best.append(((g > 25).mean(), nm, h, az, Lb, f[sel]))
    best.sort(key=lambda b: -b[0]); cells = []; used = []
    for q, nm, h, az, Lb, f in best:
        if any(u[0] == nm and abs(u[1] - h) < 0.5 and abs((u[2] - az + np.pi) % (2 * np.pi) - np.pi) < 0.7 for u in used): continue
        used.append((nm, h, az)); y = np.array([np.cos(az), 0, np.sin(az)]); z = np.array([0, 1.0, 0]); x = np.cross(y, z); L1 = Lb * 1.02
        cells.append(bake(m, f, np.stack([x, y, z]), (-L1 * 0.36, 0, L1 * 0.36, L1), px, px)); print('ель', nm, '%.2f' % h, len(f), 'длина %.2f' % Lb, 'покрытие %.2f' % (cells[-1][..., 3] > .5).mean())
        if len(cells) == 4: break
    return finish(grid(cells, 2))

def grass(w=0.62, px=1024):
    """ряды по 2: четыре пучка зелёной травы, ниже — те же пучки сухой; карточка w × w/2 м"""
    out = []
    A = Model('grass_medium_01'); B = Model('grass_medium_02')
    for m in (A, B): alpha(m, {m.names[0]: '*alpha*'})
    dry = [np.asarray(Image.open(glob.glob(m.dir + '/textures/*dry_diff*')[0]).convert('RGB')) for m in (A, B)]; gr = [m.tex[0][0][..., :3].copy() for m in (A, B)]
    sets = [(A, ['tall_a', 'mid_a', 'large_a', 'tall_b', 'mid_b', 'large_b', 'tall_c'], 11), (B, ['_b', '_c', '_d', '_e', '_c', '_d', '_a'], 5), (A, ['mid_a', 'mid_b', 'mid_c', 'large_c', 'tall_c', 'small_a', 'mid_a'], 3), (B, ['_e', '_d', '_e', '_c', '_b', '_d', '_a'], 8)]
    for pal in (0, 1):
        for m, names, seed in sets:
            i = 0 if m is A else 1; m.tex[0][0][..., :3] = dry[i] if pal else gr[i]; rng = np.random.default_rng(seed); o = None; pos = m.P.copy(); F = []; Fi = []
            base = m.P.copy(); parts = []
            for k in range(12):
                key = names[k % len(names)]; nm = [n for n in m.nodes if (key in n if i == 0 else n.endswith(key))][0]; f = np.arange(*m.nodes[nm]); vi = np.unique(m.F[f]); p = base[vi]; b = [(p[:, 0].min() + p[:, 0].max()) / 2, 0, (p[:, 2].min() + p[:, 2].max()) / 2]
                an = rng.uniform(0, 6.28); ca, sa = np.cos(an), np.sin(an); Ry = np.array([[ca, 0, sa], [0, 1, 0], [-sa, 0, ca]]); sc = rng.uniform(0.75, 1.0)
                q = base.copy(); q[vi] = (p - b) @ Ry.T * sc + [(-0.25 + 0.5 * (k % 2) + (k // 2 / 5 - 0.5) * 0.24) * w, -0.006, rng.uniform(-0.1, 0.1)]
                R = np.eye(3); e = bake(m, f, R, (-w / 2, 0, w / 2, w / 2), px, px // 2, pos=q, cut=0.4); zz = e[..., 7]
                if o is None: o = e
                else:   # ближний пучок поверх дальнего
                    a = e[..., 3:4]; o = np.concatenate([e[..., :4] + o[..., :4] * (1 - a), e[..., 4:7] + o[..., 4:7] * (1 - a), o[..., 7:]], -1)
            out.append(o); print('трава', pal, seed, 'покрытие %.2f' % (o[..., 3] > .5).mean())
    return finish(grid(out, 2))

def autumn(c):   # осень: зелень → охра и медь, светотень скана сохраняется
    l = c @ np.array([0.2126, 0.7152, 0.0722]); g = np.clip((c[..., 1] - np.maximum(c[..., 0], c[..., 2]) * 0.8) / np.maximum(c[..., 1], 1e-4) * 3, 0, 1)[..., None]
    n = ndimage.gaussian_filter(np.random.default_rng(4).normal(size=(c.shape[0] // 16, c.shape[1] // 16)), 2.2); n = (n - n.min()) / np.ptp(n); n = np.kron(n, np.ones((16, 16)))[..., None]
    leaf = l[..., None] * (np.array([2.7, 0.75, 0.10]) * (1 - n) + np.array([2.35, 1.35, 0.14]) * n); return c * (1 - g) + leaf * g
if __name__ == '__main__':
    what = sys.argv[1:] or ['fir', 'oak', 'island', 'jaca', 'grass']
    if 'fir' in what: save('leaf_fir', *fir())
    if 'oak' in what: r = clusters('tree_small_02', {'tree_small_02_leaves': '*leaves_alpha*'}, 'tree_small_02_leaves', 0.62, 3, trunk=['tree_small_02_trunk']); save('leaf_oak', *r); save('leaf_autumn', r[0], r[1], None, autumn)
    if 'island' in what: save('leaf_island', *clusters('island_tree_01', {'island_tree_01_leaves': '*leaves_alpha*'}, 'island_tree_01_leaves', 0.6, 5, trunk=['island_tree_01']))
    if 'jaca' in what: save('leaf_jungle', *clusters('jacaranda_tree', {'jacaranda_tree_leaves': '*leaves_alpha*'}, 'jacaranda_tree_leaves', 1.6, 7, trunk=['jacaranda_tree_trunk']))
    if 'grass' in what: c, a, _ = grass(); save('grass', c, a, None)
    fs = sorted(f for f in glob.glob(OUT + '/*.png') if not f.endswith('_n.png')); s = Image.new('RGB', (700 * 3, 700 * 2), (120, 140, 165))
    for k, f in enumerate(fs[:6]): im = Image.open(f).resize((690, 690), Image.LANCZOS); s.paste(im, (k % 3 * 700, k // 3 * 700), im)
    s.save(S + '/shots/veg_cards.png'); print([(os.path.basename(f), os.path.getsize(f) >> 20) for f in glob.glob(OUT + '/*')])
