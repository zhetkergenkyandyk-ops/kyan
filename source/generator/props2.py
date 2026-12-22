# Постройки и детали новых локаций: викторианские дома на холмах и красный подвесной мост (Сан-Франциско),
# ар-деко и пальмы (Майами), руины в джунглях, рельсы канатного трамвая. Всё — сетки .glb, текстуры без потерь.
import os, math
import numpy as np
import glb
from glb import Mesh, Mat
from track import tmat, sample_h
from qscene import C, model
from props import wallbox, Occ, line_frame, clear_of_road, rot_y

def rows(T, R, root, rng, outdir, res, name, kinds, uvw, h_rng, w_choices, d_rng, rows=2, gap=0.6, row_step=26.0, skyline=None, emit=False, setback=7.0):
    """Сплошные ряды домов вдоль дороги: узкие фасады вплотную, на склоне каждый дом стоит ступенькой (по нижнему углу)"""
    line = R['line']; h = R['h']; size = R['size']; hw = T['width'] / 2
    occ = T.get('_occ') or Occ(size); T['_occ'] = occ
    mats = [tmat('%s%d' % (name, k), '%s%d' % (name, k), emit=emit) for k in range(kinds)]
    roof = tmat(name + '_roof', 'wall_dark', color=(0.35, 0.33, 0.32, 1)); mesh = Mesh(); cnt = 0
    for i in range(0, line.n, 3):
        occ.mark(occ._rc([line.xz[i] + line.r2[i] * o for o in np.linspace(-hw - 9, hw + 9, 9)]))
    for row in range(rows):
        for side in (-1, 1):
            s = 0.0
            while s < line.L:
                i = int(s / line.ds) % line.n; t, r = line_frame(line, i)
                w = float(rng.choice(w_choices)); dpt = float(rng.uniform(*d_rng)); ht = float(rng.uniform(*h_rng)) * (1 + row * 0.15)
                d = hw + T.get('runoff', 4) + setback + dpt / 2 + row * row_step
                c2 = line.xz[i] + r * side * d + t * w / 2
                s += w + gap
                ij = occ.rect(c2, t, r, w / 2 + 0.3, dpt / 2 + 0.3)
                if not occ.free(ij): continue
                corners = [c2 + t * w / 2 * a + r * dpt / 2 * b for a in (-1, 1) for b in (-1, 1)]
                if not clear_of_road(line, np.array(corners + [c2]), hw + T.get('runoff', 4) + 4): continue
                gh = [float(sample_h(h, size, p[0], p[1])) for p in corners]
                if min(gh) < 1.0: continue   # не в воду
                occ.mark(ij); y0 = min(gh) - 0.6
                k = int(rng.integers(kinds)); htot = ht + (max(gh) - min(gh))
                wallbox(mesh, mats[k], roof, (c2[0], y0 + htot / 2, c2[1]), (w, htot, dpt), rot_y(t), uv=(uvw, htot))
                cnt += 1
    if skyline:   # дальние высотки (деловой центр)
        cnt += towers(T, R, mesh, rng, occ, **skyline)
    glb.write(os.path.join(outdir, name + '_city.glb'), [(name, mesh, None)])
    root.add(model(name.capitalize() + 'City', res + name + '_city.glb'))
    print('  домов', name, cnt)

def towers(T, R, mesh, rng, occ, center, radius, n, h_rng):
    line = R['line']; h = R['h']; size = R['size']
    mats = [tmat('fac%d' % k, 'facade%d' % k) for k in (1, 3)]; roof = tmat('roof', 'concrete', color=(0.4, 0.4, 0.42, 1)); cnt = 0
    for _ in range(n * 8):
        if cnt >= n: break
        a = rng.uniform(0, 2 * math.pi); rr = rng.uniform(0, radius); c2 = np.array(center) + np.array([math.cos(a), math.sin(a)]) * rr
        w = rng.uniform(26, 44); dpt = rng.uniform(26, 44); ht = rng.uniform(*h_rng)
        t = np.array([1.0, 0.0]); r = np.array([0.0, 1.0])
        ij = occ.rect(c2, t, r, w / 2 + 3, dpt / 2 + 3)
        if not occ.free(ij): continue
        corners = [c2 + t * w / 2 * a2 + r * dpt / 2 * b for a2 in (-1, 1) for b in (-1, 1)]
        if not clear_of_road(line, np.array(corners + [c2]), T['width'] / 2 + 20): continue
        gh = [float(sample_h(h, size, p[0], p[1])) for p in corners]
        if min(gh) < 1.0: continue
        occ.mark(ij); y0 = min(gh) - 1
        wallbox(mesh, mats[int(rng.integers(2))], roof, (c2[0], y0 + ht / 2, c2[1]), (w, ht, dpt), rot_y(t))
        cnt += 1
    return cnt

def bridge(T, R, root, rng, outdir, res, x, z0, z1, deck=62.0, towers=(0.3, 0.7), th=150.0, width=27.0):
    """Красный подвесной мост через залив (вдоль Z): пилоны с порталами, настил, главные тросы по цепной линии, подвески"""
    red = Mat('bridge_red', color=(0.62, 0.13, 0.05, 1), metal=0.35, rough=0.55)
    conc = tmat('bridge_conc', 'concrete', color=(0.6, 0.6, 0.6, 1)); asph = tmat('bridge_deck', 'wall_dark', color=(0.25, 0.25, 0.26, 1))
    m = Mesh(); L = z1 - z0; zc = [z0 + L * f for f in towers]
    glb.box(m, red, (x, deck, (z0 + z1) / 2), (width, 3.2, L), uvscale=0.1)                # балка жёсткости
    glb.box(m, asph, (x, deck + 1.65, (z0 + z1) / 2), (width - 2, 0.1, L), uvscale=0.1)
    for sx in (-1, 1):   # перила
        glb.box(m, red, (x + sx * (width / 2 - 0.3), deck + 2.4, (z0 + z1) / 2), (0.3, 1.4, L))
    for z in zc:
        for sx in (-1, 1):
            glb.box(m, red, (x + sx * (width / 2 + 1.5), th / 2, z), (4.5, th, 6.5))           # стойки пилона
            glb.box(m, conc, (x + sx * (width / 2 + 1.5), -5, z), (9, 14, 12))                 # опора в воде
        for yb in (deck - 6, deck + 40, deck + 70, th - 6):                                      # порталы
            glb.box(m, red, (x, yb, z), (width + 6, 5, 4.5))
    # тросы: пролёт между пилонами — цепная линия, крайние — прямые к анкерам
    def cable_y(zz):
        a, b = zc; mid = (a + b) / 2; half = (b - a) / 2
        if a <= zz <= b: return deck + 6 + (th - deck - 10) * ((zz - mid) / half) ** 2
        if zz < a: return deck + 4 + (th - 4 - deck - 4) * (zz - z0) / (a - z0)
        return deck + 4 + (th - 4 - deck - 4) * (z1 - zz) / (z1 - b)
    zs = np.linspace(z0, z1, 160)
    for sx in (-1, 1):
        cx = x + sx * (width / 2 + 1.5)
        for k in range(len(zs) - 1):
            p0 = np.array([cx, cable_y(zs[k]), zs[k]]); p1 = np.array([cx, cable_y(zs[k + 1]), zs[k + 1]]); d = p1 - p0; l = np.linalg.norm(d)
            y = d / l; xx = np.array([1.0, 0, 0]); zz = np.cross(xx, y)
            glb.box(m, red, (p0 + p1) / 2, (1.1, l + 0.2, 1.1), rot=np.stack([xx, y, zz], 1))
        for zz in np.arange(z0 + 6, z1 - 6, 15.0):
            yc = cable_y(zz)
            if yc - deck > 4: glb.box(m, red, (cx, (deck + yc) / 2, zz), (0.25, yc - deck, 0.25))
    glb.write(os.path.join(outdir, 'bridge.glb'), [('bridge', m, None)])
    root.add(model('Bridge', res + 'bridge.glb'))
    # огни на пилонах
    for k, z in enumerate(zc):
        root('BridgeLamp%d' % k, 'OmniLight3D', position=(float(x), float(th + 2), float(z)), light_energy=6.0, light_color=C(1.0, 0.3, 0.2), omni_range=40.0)

def tram_rails(T, R, root, rng, outdir, res):
    """Рельсы канатного трамвая посередине дороги (только картинка, на уровне асфальта)"""
    line = R['line']; C3 = R['C3']; R3 = R['R3']; m = Mesh(); steel = Mat('rail', color=(0.55, 0.55, 0.57, 1), metal=1.0, rough=0.35)
    slot = Mat('rail_slot', color=(0.04, 0.04, 0.04, 1), rough=0.9)
    from track import ribbon
    s = np.arange(line.n) * line.ds
    for off, mat, wdt in ((-0.75, steel, 0.08), (0.75, steel, 0.08), (0.0, slot, 0.05)):
        A = C3 + R3 * (off - wdt) + [0, 0.025, 0]; B = C3 + R3 * (off + wdt) + [0, 0.025, 0]
        ribbon(m, mat, A, B, s / 4, uv_u=(0, 1), closed=True)
    glb.write(os.path.join(outdir, 'rails.glb'), [('rails', m, None)])
    root.add(model('Rails', res + 'rails.glb', cast_shadow=False))

def ruins(T, R, root, rng, outdir, res, n=26):
    """Руины древнего храма в джунглях: обвалившиеся колонны, ступени, порталы из каменных блоков, поросшие мхом"""
    line = R['line']; h = R['h']; size = R['size']; hw = T['width'] / 2
    stone = tmat('ruin_stone', 'concrete', color=(0.56, 0.58, 0.5, 1), nscale=2.0)
    moss = tmat('ruin_moss', 'concrete', color=(0.25, 0.34, 0.16, 1), nscale=2.0)
    m = Mesh(); body = root('Ruins', 'StaticBody3D'); cnt = 0
    for _ in range(n * 10):
        if cnt >= n: break
        i = int(rng.integers(line.n)); side = rng.choice([-1, 1]); t, r = line_frame(line, i)
        d = hw + T.get('runoff', 4) + rng.uniform(8, 60); c2 = line.xz[i] + r * side * d
        if not clear_of_road(line, np.array([c2]), hw + T.get('runoff', 4) + 6): continue
        y = float(sample_h(h, size, c2[0], c2[1])) - 0.3; rot = rot_y(t); kind = rng.integers(3)
        if kind == 0:   # портал: две колонны и перемычка
            for a in (-1, 1):
                p = c2 + t * a * 2.6
                for k in range(int(rng.integers(3, 6))):
                    glb.box(m, stone if k < 3 else moss, (p[0] + rng.normal(0, .05), y + 0.6 + k * 1.2, p[1] + rng.normal(0, .05)), (1.3, 1.15, 1.3), rot=rot, uvscale=0.5)
            glb.box(m, moss, (c2[0], y + 0.6 + 4 * 1.2, c2[1]), (7.0, 1.0, 1.5), rot=rot, uvscale=0.5)
        elif kind == 1:   # ступенчатое основание
            for k in range(4):
                s2 = 9 - k * 2
                glb.box(m, stone if k < 2 else moss, (c2[0], y + 0.4 + k * 0.8, c2[1]), (s2, 0.8, s2), rot=rot, uvscale=0.5)
        else:   # упавшие блоки
            for k in range(int(rng.integers(4, 9))):
                p = c2 + rng.normal(0, 2.0, 2); a = rng.uniform(0, 6.28)
                glb.box(m, moss if rng.random() < 0.5 else stone, (p[0], y + 0.4, p[1]), (1.4, 0.9, 1.1), rot=rot_y(np.array([math.cos(a), math.sin(a)])), uvscale=0.5)
        if d - hw < 20:   # близкие к дороге — твёрдые
            body('S%d' % cnt, 'CollisionShape3D', shape=0, size=(7.0, 6.0, 7.0), position=(float(c2[0]), y + 3.0, float(c2[1])))
        cnt += 1
    glb.write(os.path.join(outdir, 'ruins.glb'), [('ruins', m, None)])
    root.add(model('RuinsM', res + 'ruins.glb'))
    print('  руин', cnt)
