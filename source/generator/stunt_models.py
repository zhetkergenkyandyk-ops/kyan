# Модели для трюков: стальной трамплин (клин 10×4 м, высота 1.1 м) и дорожный конус. Текстуры — PNG без потерь.
# Плюс копии сканов Poly Haven (ящики, бочка) для разлетающихся предметов. Выход: game/models/*.glb
import os, shutil, math
import numpy as np
from PIL import Image
import glb
from glb import Mesh, Mat

HERE = os.path.dirname(os.path.abspath(__file__))
GAME = os.environ.get('GAME', os.path.join(HERE, '..', 'game'))
TEX = os.path.join(HERE, 'out', 'tex_stunt'); os.makedirs(TEX, exist_ok=True)
glb.SHARED_DIR = os.path.join(GAME, 'tex', 'm')
RL, RW, RH = 10.0, 4.0, 1.1

def save(a, name): Image.fromarray((np.clip(a, 0, 1) * 255 + 0.5).astype(np.uint8)).save(os.path.join(TEX, name), optimize=True); return os.path.join(TEX, name)

def normal_from(h, k):
    gy, gx = np.gradient(h * k); n = np.dstack([-gx, -gy, np.ones_like(h)]); n /= np.linalg.norm(n, axis=2, keepdims=True); return n * 0.5 + 0.5

def deck_tex():
    W, H = 512, 1280   # 4 × 10 м
    yy, xx = np.mgrid[0:H, 0:W].astype(float)
    rng = np.random.default_rng(5)
    # рифлёный лист: ромбики под 45°
    u = (xx + yy) / 22.0; v = (xx - yy) / 22.0
    fu, fv = u - np.floor(u), v - np.floor(v)
    bump = np.exp(-((fu - 0.5) ** 2 / 0.006 + (fv - 0.5) ** 2 / 0.06)) * ((np.floor(u) + np.floor(v)) % 2) + \
           np.exp(-((fu - 0.5) ** 2 / 0.06 + (fv - 0.5) ** 2 / 0.006)) * (1 - (np.floor(u) + np.floor(v)) % 2)
    seams = ((yy % 256) < 3).astype(float)
    grime = np.asarray(Image.fromarray((rng.random((40, 16)) * 255).astype(np.uint8)).resize((W, H), Image.BICUBIC), float) / 255
    base = 0.30 + 0.07 * bump - 0.12 * seams - 0.08 * grime
    col = np.dstack([base * 0.98, base, base * 1.02])
    # крупные шевроны, острием к вершине клина (к v = 0): видно издалека, куда целиться
    chev = np.zeros_like(xx, bool)
    for yc in (380, 700, 1020):
        dd = (yy - yc) - np.abs(xx - W / 2) * 0.75
        chev |= (dd > 0) & (dd < 90) & (np.abs(xx - W / 2) < W / 2 - 60)
    col = np.where(chev[..., None], np.array((0.95, 0.78, 0.1)) * (0.85 + 0.15 * (1 - grime))[..., None], col)
    # жёлто-чёрные полосы по краям и у вершины (v=0 — край у вершины клина)
    stripe = ((xx + yy) % 64) < 32
    edge = (xx < 40) | (xx > W - 40) | (yy < 70)
    yel = np.array((0.95, 0.72, 0.05)); blk = np.array((0.05, 0.05, 0.05))
    hz = np.where(stripe[..., None], yel, blk) * (0.85 + 0.15 * (1 - grime))[..., None]
    col = np.where(edge[..., None], hz, col)
    # потёртости колёсами по двум колеям
    for cx in (W * 0.3, W * 0.7):
        wear = np.exp(-((xx - cx) ** 2) / (2 * 45 ** 2)) * 0.25 * (0.6 + 0.4 * grime)
        col = col * (1 - wear[..., None]) + 0.12 * wear[..., None]
    rough = np.where(edge | chev, 0.55, 0.45 - 0.15 * bump + 0.25 * grime)
    metal = np.where(edge | chev, 0.0, 0.85)
    orm = np.dstack([np.ones_like(rough), rough, metal])
    return save(col, 'deck_albedo.png'), save(normal_from(bump - seams, 1.2), 'deck_normal.png'), save(orm, 'deck_orm.png')

def side_tex():
    W, H = 256, 128
    yy, xx = np.mgrid[0:H, 0:W].astype(float)
    stripe = ((xx + yy) % 48) < 24
    col = np.where(stripe[..., None], np.array((0.95, 0.72, 0.05)), np.array((0.06, 0.06, 0.06)))
    rivet = (((xx % 32) - 16) ** 2 + ((yy % 64) - 8) ** 2) < 10
    col = np.where(rivet[..., None], 0.6, col)
    return save(col, 'side_albedo.png')

def ramp():
    da, dn, do = deck_tex(); sa = side_tex()
    deck = Mat('ramp_deck', albedo=da, normal=dn, orm=do, rough=1.0, metal=1.0)
    side = Mat('ramp_side', albedo=sa, rough=0.6)
    frame = Mat('ramp_frame', color=(0.18, 0.19, 0.2, 1), metal=0.9, rough=0.45)
    m = Mesh()
    z0, z1 = -RL / 2, RL / 2; w = RW / 2; t = 0.12
    # настил: от земли (z0) до вершины (z1, высота RH)
    P = np.array([(-w, 0.02, z0), (w, 0.02, z0), (w, RH, z1), (-w, RH, z1)])
    nrm = np.array([0, RL, -RH]); nrm = nrm / np.linalg.norm(nrm)
    glb_add = lambda mat, P, N, UV, I: m.add(mat, np.array(P, float), np.array(N, float), UV, I)
    glb_add(deck, P, [nrm] * 4, [(0, 1), (1, 1), (1, 0), (0, 0)], [0, 2, 1, 0, 3, 2])
    # боковины (треугольники) и задняя стенка
    for sx in (-1, 1):
        x = sx * w
        Pt = [(x, 0, z0), (x, 0, z1), (x, RH, z1)]
        I = [0, 1, 2] if sx > 0 else [0, 2, 1]
        glb_add(side, Pt, [(sx, 0, 0)] * 3, [(0, 1), (RL / 2, 1), (RL / 2, 1 - RH / 2)], I)
    glb_add(side, [(-w, 0, z1), (w, 0, z1), (w, RH, z1), (-w, RH, z1)], [(0, 0, 1)] * 4, [(0, 1), (RW / 2, 1), (RW / 2, 1 - RH / 2), (0, 1 - RH / 2)], [0, 1, 2, 0, 2, 3])
    # кромка у вершины и опоры сзади
    glb.box(m, frame, (0, RH - 0.03, z1 - 0.05), (RW + 0.1, 0.1, 0.14))
    for x in (-w + 0.2, 0, w - 0.2): glb.box(m, frame, (x, RH / 2, z1 + 0.12), (0.14, RH, 0.14))
    glb.write(os.path.join(GAME, 'models', 'ramp.glb'), [('ramp', m, None)])

def cone():
    orange = Mat('cone_orange', color=(0.95, 0.28, 0.03, 1), rough=0.45)
    white = Mat('cone_white', color=(0.92, 0.92, 0.9, 1), rough=0.3, metal=0.1)
    black = Mat('cone_base', color=(0.04, 0.04, 0.04, 1), rough=0.7)
    m = Mesh(); seg = 24; H = 0.72; r0, r1 = 0.17, 0.025
    bands = [(0.04, 0.3, orange), (0.3, 0.4, white), (0.4, 0.52, orange), (0.52, 0.6, white), (0.6, H, orange)]
    for ya, yb, mat in bands:
        P, N, UV, I = [], [], [], []
        for i in range(seg + 1):
            a = i / seg * 2 * math.pi; ca, sa = math.cos(a), math.sin(a)
            for y in (ya, yb):
                r = r0 + (r1 - r0) * (y - 0.04) / (H - 0.04)
                P.append((ca * r, y, sa * r)); N.append((ca * 0.97, 0.22, sa * 0.97)); UV.append((i / seg, y))
        for i in range(seg):
            k = i * 2; I += [k, k + 1, k + 2, k + 1, k + 3, k + 2]
        m.add(mat, np.array(P, float), np.array(N, float), UV, I)
    glb.box(m, black, (0, 0.02, 0), (0.42, 0.04, 0.42))
    glb.write(os.path.join(GAME, 'models', 'cone.glb'), [('cone', m, None)])

if __name__ == '__main__':
    ramp(); cone()
    for mid in ('wooden_crate_01', 'cardboard_box_01', 'Barrel_01'):
        src = os.path.join(HERE, 'phm', mid + '.glb'); dst = os.path.join(GAME, 'models', mid + '.glb')
        if os.path.exists(src) and not os.path.exists(dst): shutil.copyfile(src, dst)
    print('трамплин и конус готовы')
