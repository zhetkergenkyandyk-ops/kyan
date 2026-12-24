"""Уровень: план комнат → стены/пол/потолок, коллизии, свет, реквизит, сетка проходимости.
python3 level.py <папка игры>. Сцена main.tscn открывается и правится в редакторе Quanta."""
import sys, os, math, json
import numpy as np
from geo import *
C = .5; X0, Z0 = -42., -94.; NX, NZ = int(58 / C), int(98 / C)
# id: (x0, z0, x1, z1, высота, стены, пол)
ROOMS = {
 'morg': (-5, -8, 4, 0, 3.2, 'wall_tile', 'floor_white'), 'd1': (-.5, -8.5, 1, -8, 2.2, 'door', 'floor_tile'),
 'c1': (-1.5, -28.5, 1.5, -8.5, 3.0, 'wall_hosp', 'floor_tile'), 'n1': (-2.5, -21.5, -1.5, -19, 2.4, 'wall_hosp', 'floor_tile'), 'ds': (1.5, -15.5, 2, -14.5, 2.2, 'door', 'floor_tile'), 'store': (2, -18, 6, -12.5, 3.0, 'wall_conc', 'floor_conc'),
 'd2': (-.5, -29, 1, -28.5, 2.2, 'door', 'floor_white'), 'wash': (-8, -40, 4, -29, 3.4, 'wall_tile', 'floor_white'), 'd3': (-8.5, -38.5, -8, -37, 2.2, 'door', 'floor_tile'),
 'c2': (-24.5, -39.5, -8.5, -36.5, 3.0, 'wall_hosp', 'floor_tile'), 'n2': (-17, -36.5, -14.5, -35.5, 2.4, 'wall_hosp', 'floor_tile'), 'd4': (-25, -38.5, -24.5, -37, 2.2, 'door', 'floor_white'),
 'oper': (-36, -43, -25, -33, 3.6, 'wall_tile', 'floor_white'), 'd5': (-31.5, -43.5, -30, -43, 2.2, 'door', 'floor_tile'),
 'c3': (-32.5, -69.5, -29.5, -43.5, 3.0, 'wall_hosp', 'floor_tile'), 'n3': (-33.5, -53, -32.5, -50.5, 2.4, 'wall_hosp', 'floor_tile'), 'n4': (-29.5, -59, -28.5, -56.5, 2.4, 'wall_hosp', 'floor_tile'), 'dw': (-29.5, -64.5, -29, -63.5, 2.2, 'door', 'floor_tile'), 'ward': (-29, -67, -23, -61, 3.0, 'wall_hosp', 'wood'),
 'd6': (-31.5, -70, -30, -69.5, 2.2, 'door', 'wood'), 'arch': (-38, -82, -24, -70, 3.4, 'wall_conc', 'wood'), 'd7': (-24, -80.5, -23.5, -79, 2.2, 'door', 'floor_conc'),
 'c4': (-23.5, -81, -11.5, -78, 3.0, 'wall_conc', 'floor_conc'), 'd8': (-11.5, -80.5, -11, -79, 2.2, 'door', 'floor_conc'), 'stud': (-11, -90, 7, -72, 5., 'wall_conc', 'wood'),
 'd9': (7, -82, 7.5, -80.5, 2.2, 'door', 'floor_conc'), 'ctrl': (7.5, -84, 13.5, -78, 2.8, 'wall_conc', 'floor_conc'), 'dl': (9.5, -84.5, 10.5, -84, 2.2, 'door', 'floor_conc'), 'lift': (9, -86, 11, -84.5, 2.4, 'none', 'floor_conc')}
IDS = list(ROOMS)
grid = np.full((NZ, NX), -1); 
for i, (k, r) in enumerate(ROOMS.items()): a, b, c, d = (round((r[0] - X0) / C), round((r[1] - Z0) / C), round((r[2] - X0) / C), round((r[3] - Z0) / C)); grid[b:d, a:c] = i
walk = grid >= 0


# ---------------- оболочка ----------------
def shell(path):
    out = {}
    def G_(k): return out.setdefault(k, Geo())
    grp = lambda i: {'d1': 'c1', 'n1': 'c1', 'ds': 'store', 'd2': 'wash', 'd3': 'c2', 'n2': 'c2', 'd4': 'oper', 'd5': 'c3', 'n3': 'c3', 'n4': 'c3', 'dw': 'ward', 'd6': 'arch', 'd7': 'c4', 'd8': 'stud', 'd9': 'ctrl', 'dl': 'ctrl', 'lift': 'ctrl'}.get(IDS[i], IDS[i])
    for i, k in enumerate(IDS):
        x0, z0, x1, z1, h, wt, fl = ROOMS[k]; g = G_(grp(i)); door = wt == 'door'; T = TILE[fl]
        # пол и потолок кусками по 3 м, UV мировые
        for a in np.arange(x0, x1, 3):
            for b in np.arange(z0, z1, 3):
                c, d = min(a + 3, x1), min(b + 3, z1); g.quad(fl, (a, 0, d), (c, 0, d), (c, 0, b), (a, 0, b), [[a, d], [c, d], [c, b], [a, b]]); ct = 'wall_conc' if wt == 'wall_conc' else 'm_grey' if door else 'ceil'; g.quad(ct, (a, h, b), (c, h, b), (c, h, d), (a, h, d), [[a, b], [c, b], [c, d], [a, d]])
        if wt == 'none': continue
        # стены: рёбра клеток
        for ax, sg in ((0, 1), (0, -1), (1, 1), (1, -1)):
            n = (x1 - x0) if ax else (z1 - z0); m = round(n / C); run = None
            def edge(j):
                if ax: x = x0 + (j + .5) * C; z = z1 if sg > 0 else z0; q = (x, z + sg * .25)
                else: z = z0 + (j + .5) * C; x = x1 if sg > 0 else x0; q = (x + sg * .25, z)
                o = grid[int((q[1] - Z0) / C), int((q[0] - X0) / C)]; return 0. if o < 0 else (ROOMS[IDS[o]][4] if ROOMS[IDS[o]][4] < h - .01 else None)
            def emit(j0, j1, y0):
                s0, s1 = j0 * C, j1 * C
                if ax: A, B = ((x0 + s1, z1), (x0 + s0, z1)) if sg > 0 else ((x0 + s0, z0), (x0 + s1, z0))
                else: A, B = ((x1, z0 + s0), (x1, z0 + s1)) if sg > 0 else ((x0, z0 + s1), (x0, z0 + s0))
                mat = 'm_grey' if door else wt; L = abs(A[0] - B[0]) + abs(A[1] - B[1]); u0 = (A[0] + A[1]) if True else 0; u0 = (A[0] if ax else A[1]) * (1 if (B[0] - A[0] + B[1] - A[1]) > 0 else -1); yy = [y0] + [v for v in (3.2, 6.4) if y0 < v < h] + [h]
                for a_, b_ in zip(yy, yy[1:]): v0, v1 = (3.2 - a_, 3.2 - b_); g.quad(mat, (A[0], a_, A[1]), (B[0], a_, B[1]), (B[0], b_, B[1]), (A[0], b_, A[1]), [[u0, v0], [u0 + L, v0], [u0 + L, v1], [u0, v1]])
                nrm_ = np.array([-(sg if ax == 0 else 0), 0, -(sg if ax else 0)], float); mx = (np.array([A[0], 0, A[1]]) + [B[0], 0, B[1]]) / 2; sz = lambda hh, t: (L, hh, t) if ax else (t, hh, L)
                if y0 == 0 and not door:
                    g.box('m_green' if wt == 'wall_hosp' else 'wood' if wt == 'wall_conc' and fl == 'wood' else 'ceramic' if wt == 'wall_tile' else 'm_grey', mx + nrm_ * .012 + [0, .06, 0], sz(.12, .024), .004)
                    if wt == 'wall_hosp' and L > 2: g.box('ceil', mx + nrm_ * .03 + [0, h - .04, 0], sz(.08, .06), .01)
                if y0 > 0 and L <= 2.1:   # наличник двери
                    t = np.array([A[0] - B[0], 0, A[1] - B[1]]) / L; g.box('m_grey', mx + nrm_ * .02 + [0, y0 + .05, 0], sz(.10, .05) if ax else (.05, .10, L + .2), .006); [g.box('m_grey', mx + t * s * (L / 2 + .05) + nrm_ * .02 + [0, y0 / 2 + .05, 0], (.10, y0 + .1, .05) if ax else (.05, y0 + .1, .10), .006) for s in (-1, 1)]
            cur = None; st = 0
            for j in range(m + 1):
                e = edge(j) if j < m else 'end'
                if e != cur or j == m:
                    if cur is not None and cur != 'end': emit(st, j, cur)
                    cur, st = e, j
    # трубы и кабели под потолком
    def pipes(k, pts, mats=(('rust', .055, 0), ('m_green', .035, .14), ('cable', .012, .22), ('cable', .010, .25))):
        for mat, r, off in mats: P = np.array(pts, float); P[:, 1] -= off * .55; g = G_(k); g.tube(mat, P, r, 12); [g.box('steel', p + [0, .0, 0], (.03, r * 2 + .03, r * 2 + .03) if abs(P[0, 0] - P[-1, 0]) > 1 else (r * 2 + .03, r * 2 + .03, .03), .003) for p in P[1:-1]]
    ln = lambda a, b, n: [np.array(a) + (np.array(b) - a) * t for t in np.linspace(0, 1, n)]
    pipes('c1', ln((-1.32, 2.78, -8.5), (-1.32, 2.78, -28.5), 9)); pipes('c2', ln((-24.5, 2.78, -39.32), (-8.5, 2.78, -39.32), 8)); pipes('c3', ln((-29.68, 2.78, -43.5), (-29.68, 2.78, -69.5), 11)); pipes('c4', ln((-23.5, 2.8, -80.8), (-11.5, 2.8, -80.8), 6)); pipes('wash', ln((-8, 3.1, -34.5), (4, 3.1, -34.5), 7), (('rust', .06, 0), ('steel', .03, .2)))
    os.makedirs(path, exist_ok=True); t = 0
    for k, g in out.items(): t += g.save(f'{path}/{k}.glb', name=k)
    print('оболочка', len(out), 'частей', t, 'треугольников'); return list(out)


# ---------------- сцена ----------------
N = []; NAMES_ = {}
def fv(v): return '(' + ', '.join(f'{x:.4g}' for x in v) + ')'
def node(typ, name, parent='.', **k):
    c = NAMES_[(parent, name)] = NAMES_.get((parent, name), 0) + 1; name = name if c == 1 else f'{name}_{c}'; s = f'[node name="{name}" type="{typ}" parent="{parent}"]\n'
    for a, v in k.items():
        if isinstance(v, bool): v = 'true' if v else 'false'
        elif isinstance(v, str) and not v.startswith(('Vector', 'Color')): v = json.dumps(v, ensure_ascii=False)
        elif isinstance(v, (tuple, list)): v = f'Vector{len(v)}' + fv(v)
        s += f'{a} = {v}\n'
    N.append(s + '\n'); return (parent + '/' if parent != '.' else '') + name
def col(r, g, b, a=1): return f'Color({r:.4g}, {g:.4g}, {b:.4g}, {a:.4g})'
LAMPS = []; BLOCK = []; GAME = dict(enemies=[], items=[], doors=[], notes=[], triggers=[], hang=[], decor=[], hide=[])
FOOT = {'gurney': (.66, 2.1, .95), 'gurney_body': (.66, 2.1, 1.0), 'autopsy': (.84, 2.12, 1.), 'drawers': (2.4, .75, 2.1), 'sink': (.5, .5, 1.), 'bath': (.8, 1.65, .75), 'bed': (.95, 2.05, .8), 'cabinet': (.92, .42, 1.9), 'shelf': (2.0, .52, 2.2), 'table': (1.4, .7, .78), 'chair': (.4, .4, .5), 'wheelchair': (.62, .9, .9), 'barrel': (.56, .56, .9), 'carton': (.55, .42, .4), 'screen': (1.9, .3, 1.75), 'camera': (.7, .7, 1.7), 'spot': (.6, .6, 2.), 'desk': (2.0, .88, .78), 'rebar': (.18, 2.0, 1.8), 'pillar': (.5, .5, 3.2), 'rack': (.86, .52, .9), 'trashbag': (.5, .46, .5), 'trashcan': (.70, .54, .84), 'barrel2': (.56, .56, .9), 'ubox': (.52, .4, 1.12), 'tray': (.7, 2.0, .8), 'liftcab': None, 'radiator': None, 'tv': None}
def prop(name, x, z, yaw=0, y=0., room='', s=1., solid=True, base='props'):
    node('MeshInstance3D', name, 'Props', position=(x, y, z), rotation=(0, math.radians(yaw), 0), **({'scale': (s, s, s)} if s != 1 else {}), mesh=9, mesh_file=f'res://{base}/{name}.glb')
    f = FOOT.get(name)
    if f and solid and y < .5:
        b = node('StaticBody3D', 'B_' + name, 'Solid', position=(x, f[2] * s / 2 + y, z), rotation=(0, math.radians(yaw), 0), collision_layer=1 if f[2] > 1.5 else 3); node('CollisionShape3D', 'S', b, shape=0, size=(f[0] * s, f[2] * s, f[1] * s)); c, n = math.cos(math.radians(yaw)), math.sin(math.radians(yaw)); R = .22
        for i in range(NZ):
            pz = Z0 + (i + .5) * C
            if abs(pz - z) > 3: continue
            for j in range(NX):
                px = X0 + (j + .5) * C; dx, dz = px - x, pz - z
                if abs(dx) < 3 and abs(dx * c - dz * n) < f[0] * s / 2 + R and abs(dx * n + dz * c) < f[1] * s / 2 + R: walk[i, j] = False
def decal(name, x, y, z, w, h, face='floor', rot=0.):
    r = {'floor': (-90, rot, 0), '+z': (0, 0, rot), '-z': (0, 180, rot), '+x': (0, 90, rot), '-x': (0, -90, rot)}[face]; e = {} if name.startswith(('p_', 'w_')) else {}; p = f'res://tex/{name}.jpg' if name.startswith('p_') else f'res://tex/d_{name}.png'; k = dict(transparency=1, alpha_scissor_threshold=.42, roughness=.02 if name == 'water' else .10 if not name.startswith('w_') else .35) if not name.startswith('p_') else dict(roughness=.85)
    if not name.startswith(('p_', 'w_')): k['normal_texture'] = f'res://tex/d_{name}_n.jpg'
    node('MeshInstance3D', name, 'Decals', position=(x, y, z), rotation=tuple(math.radians(a) for a in r), mesh=8, plane_size=(w, h), albedo_texture=p, cast_shadow=False, **k)
_dy = [0]
def fl(name, x, z, w, h=None, rot=0.): _dy[0] = (_dy[0] + 1) % 6; decal(name, x, .004 + _dy[0] * .0012, z, w, h or w, 'floor', rot)
def light(x, y, z, e, rng, c=(1, .93, .80), flick=0., kind='omni', shadow=True, prop_=None, yaw=0, on=True, room=''):
    n = f'L{len(LAMPS)}'
    if kind == 'omni': node('OmniLight3D', n, 'Lights', position=(x, y, z), light_color=col(*c), light_energy=e, omni_range=rng, light_size=.12, shadow_enabled=False)
    else: node('SpotLight3D', n, 'Lights', position=(x, y, z), rotation=(math.radians(-90), 0, 0), light_color=col(*c), light_energy=e, spot_range=rng, spot_angle=62, light_size=.12, shadow_enabled=False)
    LAMPS.append((n, x, y, z, e, rng, flick, 1 if kind == 'omni' else 2, shadow))
    if prop_: node('MeshInstance3D', prop_, 'Props', position=(x, y + (.14 if prop_.startswith('lamp') else .70 if prop_ == 'bulb' else 1.1), z), rotation=(0, math.radians(yaw), 0), mesh=9, mesh_file=f'res://props/{prop_}.glb')


COLD = (.80, .92, 1.); WARM = (1, .74, .44); SICK = (.80, 1, .66); RED = (1, .10, .06)
def populate():
    # --- морг: пробуждение ---
    light(-3.9, 2.4, -.6, 1.6, 5, (.30, .85, .75), 0, 'omni', False); light(-.5, 3.02, -4, 12, 9, COLD, .25, 'spot', True, 'lamp', 90); light(2.8, 2.35, -6.9, 2.2, 5, WARM, 0, 'omni', True, 'bulb'); prop('drawers', -4.62, -2.2, 90); prop('drawers', -4.62, -5.0, 90); prop('tray', -3.2, -5.78, 90); prop('autopsy', .2, -4.3, 90); node('MeshInstance3D', 'corpse', 'Props', position=(.2, .885, -4.3), rotation=(0, math.radians(90), 0), mesh=9, mesh_file='res://models/corpse.glb'); prop('rack', .7, -5.6, 8); prop('autopsy', 1.2, -1.5, 90); prop('sink', 3.68, -4.3, -90, room='morg'); prop('cabinet', 3.75, -2.6, -90); prop('gurney_body', -1.6, -1.2, 86); prop('bucket', 1.15, -4.95, 0, 0, solid=False)
    fl('pool', .5, -4.7, 1.9); fl('splat1', -.5, -3.5, 1.3); fl('drag', .2, -6.6, 2.9, .8, 88); fl('splat4', 1.9, -3.4, 1.); decal('wall', .2, 1.6, -7.995 + .003, 1.6, 1.6, '+z'); decal('p_hygiene', 3.994, 1.6, -5.6, .55, .78, '-x'); decal('hand', -4.24, 1.2, -5.0, .24, .30, '+x', 10); decal('w_efir', -2.6, 2.0, -7.993, 2.6, 1.3, '+z')
    GAME['start'] = (1.2, -2.55, 0); GAME['items'] += [('radio', 2.75, .5, -6.9), ('knife', .72, .90, -5.62)]; prop('table', 2.8, -7.1, 0); GAME['items'][0] = ('radio', 2.5, .80, -7.05); GAME['items'].append(('pills', 3.15, .765, -7.15)); GAME['doors'].append(('d1', .25, -8.25, 0, 1.5, 'radio', 'Сначала рация: без связи отсюда не выйти')); decal('p_s_morg', .25, 2.42, -8.498, .9, .22, '-z')
    # --- коридор 1 ---
    light(0, 2.86, -11.5, 7, 8, COLD, .9, 'spot', True, 'lamp'); node('MeshInstance3D', 'lamp_off', 'Props', position=(0, 3, -16), mesh=9, mesh_file='res://props/lamp_off.glb'); light(0, 2.86, -22.8, 6.5, 8, SICK, .15, 'spot', True, 'lamp'); node('MeshInstance3D', 'lamp_off', 'Props', position=(0, 3, -26.4), rotation=(0, 0, .16), mesh=9, mesh_file='res://props/lamp_off.glb')
    prop('gurney', 1.05, -10.8, 2); prop('wheelchair', -1.0, -17.4, 140); prop('radiator', -1.40, -13.5, 90, solid=False); prop('radiator', 1.40, -20, 90, solid=False); prop('gurney_body', 1.08, -25.2, -3); prop('carton', -1.15, -26.9, 12); prop('carton', -1.12, -26.95, -20, .4, solid=False); prop('barrel', -2.15, -19.5, 0); prop('carton', -1.1, -10, 10)
    fl('drag', .1, -10.2, 3.2, .8, 91); fl('drag', .0, -13.2, 3.2, .8, 88); fl('splat3', .4, -15.6, 1.4); fl('pool', .9, -25, 1.4); [fl('foot', -.3 + (i % 2) * .22, -16.3 - i * .62, .13, .31, 180 + (i % 3 - 1) * 6) for i in range(9)]; decal('wall', 1.494, 1.5, -11.6, 1.6, 1.6, '-x'); decal('hand', -1.494, 1.25, -14.6, .22, .28, '+x', -12); decal('hand', -1.494, 1.1, -15.2, .22, .28, '+x', -30); decal('p_efir', 1.494, 1.65, -17.9, .62, .87, '-x', 2); decal('p_missing', -1.494, 1.6, -23.6, .42, .60, '+x', -3); decal('w_run', 1.494, 1.75, -22.6, 2.2, 1.1, '-x'); decal('p_s_wash', .25, 2.42, -28.496, 1.1, .27, '+z')
    GAME['doors'] += [('ds', 1.75, -15, 1, 1.0, None, ''), ('d2', .25, -28.75, 0, 1.5, None, '')]
    light(4.2, 2.3, -15.4, 2.6, 6, WARM, .1, 'omni', True, 'bulb'); prop('shelf', 5.68, -15.2, 90); prop('table', 3.2, -17.55, 0); prop('barrel', 2.4, -13.0); prop('barrel', 3.0, -12.9); prop('carton', 5.2, -12.9, 8); prop('carton', 5.15, -12.95, -9, .4, solid=False); prop('bed', 4.6, -17.2, 90, solid=True); GAME['items'] += [('pipe', 3.2, .80, -17.5), ('bottle', 3.0, .1, -14.0), ('bottle', 3.2, .1, -13.7), ('pills', 2.75, .765, -17.6)]; fl('splat2', 4.2, -15.8, 1.6); fl('pool', 5.0, -16.4, 1.1)
    GAME['enemies'].append(('orderly', 0, -24, 'club', [(0, -26.6), (0, -13.2)], 1.0)); GAME['hide'] += [(-2.0, -20.6)]
    # --- душевая ---
    light(-2, 3.05, -32, 6.0, 8.5, SICK, .5, 'spot', True, 'lamp', 90); light(-6.4, 3.05, -38, 6.5, 8, COLD, .1, 'spot', True, 'lamp', 90); light(2.6, 3.05, -37.4, 2.2, 5, RED, 0, 'omni', False, 'bulb')
    for x in (-5, -2, 1): prop('pillar', x, -34.5)
    for x in (-5.6, -3.4, 1.6): prop('rebar', x, -30.1, 0)
    prop('rebar', -.2, -38.9, 0); prop('rebar', -3.4, -38.9, 0); prop('bath', 3.1, -31.6, 4); prop('bath', 3.1, -34.2, -3); prop('bath', -1.8, -36.5, 88); [prop('sink', x, -29.32, 180) for x in (-7.2, -4.5, -2.4)]; prop('gurney_body', -7.3, -33.4, 2); prop('barrel', 3.4, -39.4); prop('barrel', 2.8, -39.5); prop('bucket', -2.7, -35.9, solid=False); prop('wheelchair', .4, -31.8, -50)
    GAME['hang'] += [('runner', -3.4, -32.6, 40, 3.4), ('orderly', 1.4, -36.4, 200, 3.4), ('hunter', -6.6, -35.6, 100, 3.4)]; [fl('pool', x, z, 1.5) for x, z in ((-3.4, -32.6), (1.4, -36.4), (-6.6, -35.6), (-1.8, -37.4))]; fl('drag', -5.6, -37.8, 3.4, .8, 4); fl('drag', -2.4, -37.4, 3.4, .8, 8); fl('splat1', .4, -33, 1.8); fl('splat3', 2.4, -33, 1.5); decal('wall', -7.994, 1.7, -31.4, 1.8, 1.8, '+x'); decal('wall', 3.994, 1.6, -36, 2, 2, '-x'); decal('w_live', -2, 2.3, -39.993, 3.4, 1.7, '+z'); decal('hand', -4.74, 1.3, -34.5, .22, .28, '+x')
    GAME['doors'].append(('d3', -8.25, -37.75, 1, 1.5, None, '')); GAME['items'] += [('cable', -1.8, .80, -36.5), ('bottle', 3.2, .1, -32.8), ('pills', 3.2, .1, -38.6), ('bottle', -7.3, .1, -29.9)]
    GAME['enemies'] += [('hunter', -4, -33.4, 'cleaver', [(-6.6, -31.6), (-.6, -31.4), (-.4, -33.4), (-6.4, -33.4)], 1.0), ('orderly', -1, -37.8, 'club', [(-6.8, -37.6), (2.2, -37.8), (2.2, -33.2), (2, -37.8)], 1.0)]; GAME['hide'] += [(-4.5, -31), (3.4, -38.6), (-3.9, -39)]
    # --- коридор 2: мигающий свет, прорыв бегуна ---
    light(-11.5, 2.86, -38, 6.5, 7.5, COLD, 1., 'spot', True, 'lamp', 90); light(-20.5, 2.86, -38, 6.5, 7.5, COLD, 1., 'spot', True, 'lamp', 90); prop('bed', -12.6, -36.95, 90); prop('gurney', -19.2, -39.05, 91); prop('chair', -22.6, -36.9, 200); prop('carton', -9.0, -39.1, 5); prop('barrel', -14.8, -35.9); prop('cabinet', -23.0, -39.27, 0); prop('tv', -23.0, -39.27, 0, 1.86, solid=False); GAME['decor'].append(('screen', -23.056, 2.072, -39.072, 0))
    fl('drag', -11, -38.2, 3.4, .8, 2); fl('drag', -14.2, -38, 3.4, .8, -3); fl('pool', -16.2, -37.7, 1.7); fl('splat4', -18.6, -38, 1.7); decal('wall', -15.8, 1.6, -39.494, 2., 2., '+z'); decal('p_smile', -11, 1.65, -39.494, .60, .84, '+z', -2); decal('p_efir', -20.4, 1.65, -36.506, .60, .84, '-z', 2); decal('hand', -18.2, 1.3, -39.494, .22, .28, '+z', 20); decal('p_s_oper', -24.496, 2.42, -37.75, 1.1, .27, '+x'); GAME['doors'].append(('d4', -24.75, -37.75, 1, 1.5, None, '')); GAME['triggers'].append(('rush', -13.5, -38, 1.6)); GAME['enemies'].append(('runner', -22.8, -37.6, 'knife', [(-22.8, -37.6)], .8, 'rush')); GAME['items'] += [('pills', -23.2, .1, -36.8), ('bottle', -9.1, .45, -39.1)]; GAME['hide'] += [(-16.2, -36.0)]
    # --- операционная ---
    light(-30.4, 2.45, -38, 12, 7, (1, .96, .86), 0, 'spot', True, None); node('MeshInstance3D', 'oplamp', 'Props', position=(-30.5, 3.6, -38), mesh=9, mesh_file='res://props/oplamp.glb'); light(-27, 3.2, -41.6, 2.6, 5, COLD, .4, 'omni', False, 'lamp', 90); prop('autopsy', -30.4, -38, 0); prop('rack', -29.3, -37.4, 80); prop('rack', -31.6, -38.6, 100); prop('cabinet', -35.75, -36, 90); prop('cabinet', -35.75, -37.2, 90); prop('screen', -33.6, -40.2, 20); prop('screen', -28.0, -35.0, -14); prop('sink', -29, -33.3, 180); prop('sink', -30.2, -33.3, 180); prop('gurney_body', -26.0, -34.8, 0); prop('gurney', -34.6, -33.9, 90); prop('ecorche', -35.1, -42.1, 40, base='models'); prop('skeleton', -33.9, -42.4, 10, base='models', solid=False); walk[int((-42.3 - Z0) / C) - 1:int((-42.3 - Z0) / C) + 2, int((-35.2 - X0) / C) - 1:int((-33.6 - X0) / C) + 1] = False; prop('table', -26.2, -42.3, 0); prop('bucket', -30.9, -36.6, solid=False)
    fl('pool', -30.2, -38.9, 2.3); fl('pool', -31.1, -37.1, 1.6); fl('splat1', -29, -39.4, 1.7); fl('drag', -27.2, -37.7, 3.2, .8, 0); fl('splat3', -32.8, -37.6, 1.5); fl('splat4', -30, -35.4, 1.6); decal('wall', -30.4, 1.7, -33.006, 2, 2, '-z'); decal('p_hygiene', -35.994, 1.7, -39.4, .55, .78, '+x', 2); decal('w_vera', -33.2, 2.5, -42.994, 2.6, 1.3, '+z')
    GAME['decor'].append(('opbody', -30.4, .885, -38, 0)); GAME['items'] += [('key', -26.4, .80, -42.25), ('axe', -31.6, .92, -38.65), ('pills', -35.0, .1, -34.8), ('bottle', -28.4, .1, -34.0)]; GAME['doors'].append(('d5', -30.75, -43.25, 0, 1.5, 'key', 'Заперто. Нужен ключ от отделения')); GAME['enemies'] += [('orderly', -30.6, -36.2, 'cleaver', [(-29.2, -36.0), (-31.8, -36.0), (-32.8, -38.6), (-31.2, -40.4), (-28.6, -40.4), (-28.2, -37.4)], 1.4), ('hunter', -27.0, -41, 'club', [(-26.6, -41.0), (-33, -41.2), (-34.4, -38.4)], 1.0)]; GAME['hide'] += [(-34.8, -40.6), (-26.9, -33.6)]; decal('p_s_oper', -30.75, 2.42, -43.504, 1.1, .27, '-z')
    # --- коридор 3 ---
    light(-31, 2.86, -46.8, 6.5, 8, COLD, .2, 'spot', True, 'lamp'); light(-31, 2.86, -55.0, 5.5, 7.5, SICK, .8, 'spot', True, 'lamp'); light(-31, 2.86, -65.8, 6.5, 8, COLD, .3, 'spot', True, 'lamp'); [node('MeshInstance3D', 'lamp_off', 'Props', position=(-31, 3, z), mesh=9, mesh_file='res://props/lamp_off.glb') for z in (-51, -60.4)]
    prop('gurney', -32.05, -47.6, -2); prop('wheelchair', -30.1, -50.6, 200); prop('gurney_body', -30.0, -54.2, 3); prop('barrel', -33.0, -51.0); prop('carton', -29.0, -58.5); prop('carton', -29.0, -58.5, 24, .4, solid=False); prop('chair', -32.1, -62.6, 60); prop('chair', -32.1, -63.3, 110); prop('radiator', -32.40, -45.4, 90, solid=False); prop('radiator', -32.40, -66.4, 90, solid=False); prop('bed', -32.0, -59.6, 0); prop('cabinet', -29.72, -67.8, -90)
    fl('drag', -31, -45.6, 3.2, .8, 90); fl('drag', -30.8, -49, 3.4, .8, 92); fl('pool', -30.3, -53.6, 1.6); fl('splat1', -31.4, -57.3, 1.7); fl('splat3', -31, -66.8, 1.6); [fl('foot', -31.3 + (i % 2) * .22, -58.2 - i * .62, .13, .31, 180 + (i % 3 - 1) * 7) for i in range(12)]; decal('wall', -32.494, 1.6, -56.6, 2., 2., '+x'); decal('w_live', -32.494, 1.8, -64.9, 3, 1.5, '+x'); decal('p_missing', -29.506, 1.6, -60.4, .42, .60, '-x', 4); decal('p_smile', -32.494, 1.65, -49, .60, .84, '+x', 3); decal('hand', -29.506, 1.3, -47.6, .22, .28, '-x', 15); decal('wall', -29.506, 1.4, -51.8, 1.5, 1.5, '-x')
    GAME['enemies'] += [('hunter', -31, -52, 'cleaver', [(-31, -45.4), (-31, -56.8)], 1.0), ('orderly', -31.3, -64, 'club', [(-31.2, -68.2), (-31.2, -59.4)], 1.0), ('runner', -31.3, -61, 'knife', [(-31.3, -61.4), (-31.2, -67.4)], .8)]; GAME['hide'] += [(-33.0, -52.2), (-28.9, -57.4)]
    GAME['doors'] += [('dw', -29.25, -64, 1, 1.0, None, ''), ('d6', -30.75, -69.75, 0, 1.5, None, '')]; light(-25.8, 2.2, -64.2, 2.4, 6, WARM, .3, 'omni', True, 'bulb'); [prop('bed', x, -66.0, 0) for x in (-27.6, -25.4)]; prop('bed', -24.0, -62.2, 0); prop('table', -26.6, -61.45, 0); prop('chair', -26.6, -62.2, 180); GAME['items'] += [('pistol', -26.4, .80, -61.45), ('ammo', -26.9, .76, -61.4), ('pills', -27.0, .765, -61.55), ('bottle', -23.5, .1, -64.6), ('note', -26.55, .765, -61.6)]; GAME['decor'] += [('sit', -27.6, .0, -63.2, 150)]; fl('pool', -27.5, -62.8, 1.4); decal('wall', -28.994, 1.2, -62.2, 1.5, 1.5, '+x'); decal('p_missing', -25, 1.65, -66.994, .42, .6, '+z', 2); decal('p_s_arch', -30.75, 2.42, -69.496, .9, .22, '+z')
    # --- архив ---
    light(-31, 3.05, -75.6, 7, 9, WARM, .15, 'spot', True, 'lamp', 90); light(-35.4, 3.05, -78.0, 8.0, 8.5, WARM, .7, 'spot', True, 'lamp', 90); light(-26.4, 3.05, -79.4, 9, 9, COLD, .2, 'spot', True, 'lamp', 90)
    for z in (-73.4, -75.6, -77.8):
        for x in (-36.2, -34.2, -30.0, -28.0): prop('shelf', x, z, 0)
    prop('shelf', -32.1, -80.0, 90); prop('shelf', -37.7, -80.2, 90); prop('table', -26.2, -72, 0); prop('chair', -26.2, -72.7, 170); prop('carton', -25, -74.8, 14); prop('carton', -24.7, -75.4, 60); prop('barrel', -24.5, -77.2); prop('table', -35.2, -81.4, 0); prop('tv', -26.4, -71.9, 0, .77, solid=False); GAME['decor'].append(('screen', -26.456, .982, -71.702, 0)); fl('splat3', -31.9, -75, 1.5); fl('pool', -33, -78.9, 1.7); fl('drag', -28.6, -79.8, 3.4, .8, 0); decal('wall', -37.994, 1.7, -75, 2., 2., '+x'); decal('w_efir', -31, 2.2, -81.994, 3.2, 1.6, '+z'); decal('p_efir', -24.006, 1.7, -73.6, .6, .84, '-x')
    GAME['enemies'] += [('hunter', -32, -74.6, 'cleaver', [(-37.0, -74.5), (-32.1, -74.5), (-26.0, -74.4), (-32.1, -74.5)], 1.0), ('hunter', -26, -78, 'club', [(-26, -76.6), (-32.2, -76.7), (-36.8, -76.7), (-32.2, -76.7)], 1.0), ('runner', -34, -79, 'knife', [(-35.6, -79.2), (-33.4, -79.2)], .8), ('orderly', -28, -80, 'cleaver', [(-25.4, -80.2), (-30.8, -80.4)], 1.4)]; GAME['items'] += [('pills', -35.4, .765, -81.4), ('ammo', -34.8, .78, -81.4), ('bottle', -37.2, .1, -72.4), ('bottle', -24.6, .1, -71.2), ('reel', -35.9, .77, -81.35)]; GAME['hide'] += [(-37.4, -72.4), (-24.8, -76.2), (-33.0, -81.2)]; GAME['doors'].append(('d7', -23.75, -79.75, 1, 1.5, None, ''))
    # --- коридор 4: стена телевизоров ---
    light(-20.2, 2.7, -79.5, 1.8, 5, RED, .2, 'omni', True, 'bulb'); light(-12.8, 2.7, -79.5, 2.0, 5, RED, 0, 'omni', False, 'bulb'); rng = np.random.default_rng(5)
    for i in range(7):
        for j in range(3): x, y = -21.4 + i * .56 + rng.uniform(-.02, .02), j * .43; prop('tv', x, -78.24, 180, y, solid=False); GAME['decor'].append(('screen', x + .056, y + .212, -78.438, 180))
    b = node('StaticBody3D', 'B_tvwall', 'Solid', position=(-19.7, .7, -78.2), collision_layer=1); node('CollisionShape3D', 'S', b, shape=0, size=(4.1, 1.5, .5)); walk[int((-78.5 - Z0) / C):int((-78 - Z0) / C), int((-21.8 - X0) / C):int((-17.6 - X0) / C)] = False; decal('p_s_efir', -11.504, 2.42, -79.75, 1.2, .3, '-x'); fl('drag', -20, -79.8, 3.4, .8, 0); fl('drag', -16.6, -79.7, 3.4, .8, 2); fl('splat4', -14.4, -79.6, 1.6); GAME['items'] += [('pills', -13, .1, -78.5), ('ammo', -12.6, .02, -80.5)]; GAME['doors'].append(('d8', -11.25, -79.75, 1, 1.5, None, '')); GAME['triggers'].append(('tvwall', -21, -79.7, 1.6)); GAME['notes'] = []; decal('p_smile', -15.6, 1.65, -78.006, .6, .84, '-z', -3)
    # --- студия ---
    light(-2, 4.7, -81, 26, 11, (1, .93, .82), 0, 'spot', True, None); light(-7.6, 4.6, -75, 9, 9, (.55, .70, 1), 0, 'spot', True, None); light(3.6, 4.6, -87, 9, 9, (1, .45, .30), 0, 'spot', True, None); light(4.6, 2.6, -75, 3, 6, RED, 0, 'omni', False, None)
    for x in (-8.9, -4.9, -.9, 3.1): node('MeshInstance3D', 'curtainwall', 'Props', position=(x, 0, -89.6), mesh=9, mesh_file='res://props/curtainwall.glb')
    for z in (-74.2, -86.6): node('MeshInstance3D', 'curtainwall', 'Props', position=(6.7, 0, z), rotation=(0, math.radians(-90), 0), mesh=9, mesh_file='res://props/curtainwall.glb')
    prop('camera', -6.4, -77.6, 135); prop('camera', 2.6, -77.2, -140); prop('camera', 2.8, -85.2, -40); prop('spot', -8.6, -84.8, 50); prop('spot', 4.6, -82.0 + 3.6, -100); prop('spot', -8.8, -76, 120); prop('barrel', -9.9, -73.2); prop('barrel', -9.2, -73.0); prop('carton', 5.6, -73.2, 10); prop('shelf', -10.7, -87, 90); prop('pillar', -6.0, -81.0, s=1.0); prop('pillar', 2.0, -81.0); prop('desk', 1.2, -73.0, 180); prop('table', -2, -88.2, 0); prop('chair', -2, -87.3, 180); prop('gurney_body', -9.6, -82.8, 0); fl('pool', -2, -81, 3.2); fl('splat1', -.4, -79.4, 2.); fl('splat2', -3.8, -82.6, 2.2); fl('splat3', -1, -84.6, 1.9); fl('drag', -8.4, -79.8, 3.4, .8, 0); fl('drag', -5.4, -80.2, 3.4, .8, 10); GAME['hang'] += [('runner', -8.6, -87.4, 130, 5.), ('hunter', 4.6, -86.8, 220, 5.)]
    GAME['items'] += [('pills', -9.8, .1, -74.4), ('pills', 5.4, .1, -88.2), ('ammo', -2.4, .78, -88.2), ('ammo', 1.2, .77, -73.25), ('bottle', -10.2, .1, -77.8), ('bottle', 5.8, .1, -78.4)]; GAME['boss'] = (-2, -84.6); GAME['doors'].append(('d9', 7.25, -81.25, 1, 1.5, 'boss', 'Заперто снаружи. Режиссёр ещё в кадре'))
    # --- пультовая и лифт ---
    light(10.4, 2.1, -80.6, 2.6, 6, (.6, .85, 1), .15, 'omni', True, 'bulb'); prop('desk', 11.2, -78.7, 180); prop('chair', 11.0, -79.7, 0); prop('cabinet', 13.25, -82, -90)
    for i in range(5): x = 9.4 + i * .8; prop('tv', x, -78.35, 180, 1.35, solid=False); GAME['decor'].append(('screen', x + .056, 1.562, -78.548, 180))
    prop('breaker', 13.4, -80.2, -90, 1.1, solid=False); node('MeshInstance3D', 'liftcab', 'Props', position=(10, 0, -85.4), mesh=9, mesh_file='res://props/liftcab.glb'); decal('p_s_lift', 10, 2.42, -83.994, .7, .18, '+z'); GAME['doors'].append(('dl', 10, -84.25, 0, 1.0, 'choice', 'Лифт обесточен. Сначала — пульт эфира')); light(10, 2.1, -85.3, 1.6, 3.5, (1, .95, .85), 0, 'omni', False, None); GAME['decor'].append(('sit', 12.7, 0, -83.2, -50)); fl('pool', 12.4, -83, 1.3); GAME['console'] = (10.2, -79.9); GAME['lift'] = (10, -85.3)


def dress_up():
    """фотосканы: камеры слежения, трубы, мусор"""
    P = lambda n, x, y, z, yaw=0, s=1.: node('MeshInstance3D', n, 'Props', position=(x, y, z), rotation=(0, math.radians(yaw), 0), **({'scale': (s, s, s)} if s != 1 else {}), mesh=9, mesh_file=f'res://props/{n}.glb')
    # камеры «Эфира»: в каждой комнате
    for x, y, z, yaw in ((3.7, 2.7, -7.7, -45), (-1.2, 2.6, -9.0, 160), (1.2, 2.6, -27.9, -20), (-7.6, 2.7, -39.6, 40), (-9.0, 2.6, -36.8, 215), (-35.6, 2.8, -42.6, 40), (-32.2, 2.6, -44.0, 160), (-29.8, 2.6, -68.8, -25), (-37.6, 2.7, -81.6, 40), (-12.0, 2.6, -80.7, -70)): P('seccam', x, y, z, yaw)
    # стояки и трубы вдоль коридоров
    for x, z, yaw in ((-1.49, -11.9, 90), (1.49, -13.4, -90), (-1.49, -25.0, 90), (1.49, -27.6, -90), (-32.49, -53.6, 90), (-29.51, -45.0, -90), (-32.49, -68.6, 90), (-29.51, -62.0, -90)): P('pipe_v', x, 0, z, yaw)
    for x, z, yaw in ((-1.49, -21.6, 90), (-29.51, -56.0, -90)): P('pipe_s', x, 0, z, yaw)
    for z in (-10.0, -13.0, -16.0, -19.0, -22.0, -25.0): P('pipe_h', 1.25, 2.72, z)
    for z in (-46.0, -49.0, -52.0, -55.0, -58.0, -61.0, -64.0, -67.0): P('pipe_h', -32.22, 2.72, z)
    for x in (-10.5, -13.5, -16.5, -19.5, -22.5): P('pipe_h', x, 2.72, -36.78, 90)
    for x, z, yaw in ((-1.30, -24.3, 0), (5.6, -13.7, 40), (-7.6, -39.4, 10), (-23.4, -36.8, 70), (-35.5, -34.3, 20), (-32.1, -52.4, 160), (-28.6, -58.9, 30), (-37.5, -73.6, 0), (-24.5, -80.8, 90), (6.0, -73.9, 30)): prop('trashbag', x, z, yaw)
    for x, z, yaw in ((-1.05, -12.3, 90), (-29.9, -48.9, -90), (-10.3, -39.1, 5)): prop('trashcan', x, z, yaw)
    for x, z, yaw in ((-1.35, -9.2, 90), (-29.62, -58.4, -90), (-24.0, -74.0, -90), (13.3, -79.2, -90)): P('exting', x, 0, z, yaw)
    for x, z, yaw in ((-10.6, -75.4, 90), (5.75, -80.0 - 4.2, -90)): prop('ubox', x, z, yaw)
    P('pbox', -1.49, 1.55, -18.9, 90); P('pbox', -29.51, 1.55, -53.0, -90); P('sledge', -30.0, .02, -42.4, 20); P('gasmask', 3.2, 1.78, -12.86); P('sledge', 4.9, 0, -13.4, 60)
    for x, z, yaw in ((.95, -15.0, 40), (-3.0, -38.7, 200), (-30.2, -60.0, 120), (-34.0, -80.6, 20)): P('rat', x, .004, z, yaw)


def emergency():
    """дежурный свет в мёртвых зонах: не влияет на скрытность, только показывает форму коридора"""
    A = (1, .42, .14); T = (.30, .85, .75); R_ = (1, .10, .05); B = (.45, .65, 1)
    for i, (x, y, z, c, e, r) in enumerate(((-1.35, 2.3, -16.3, A, .9, 4.6), (1.35, 2.3, -26.6, T, .8, 4.5), (-2.3, 2.0, -20.2, R_, .6, 3), (3.6, 2.6, -29.6, T, .8, 4.5), (-7.7, 2.4, -31.0, B, .8, 4.5), (-15.8, 2.2, -36.0, A, .9, 4.5), (-24.2, 2.4, -39.2, R_, .7, 4), (-35.6, 2.6, -33.6, T, 1., 5.5), (-25.5, 2.4, -34.0, B, .8, 5),
        (-32.35, 2.3, -51.2, A, .9, 4.6), (-29.65, 2.3, -60.6, T, .9, 4.6), (-28.8, 2.0, -57.8, R_, .6, 3), (-23.4, 2.3, -66.5, B, .8, 4.5), (-37.6, 2.6, -70.8, T, .9, 5), (-37.6, 2.6, -81.4, A, .9, 5), (-24.4, 2.6, -72.0, B, .8, 5), (-16.5, 2.3, -78.2, A, .8, 4.5), (-10.4, 3.0, -89.4, T, 1.2, 6.5), (6.4, 3.0, -89.4, A, 1.2, 6.5), (6.4, 3., -72.6, T, 1.2, 6.5), (13., 2.2, -83.4, A, .8, 4))):
        GAME.setdefault('em', []).append((f'Em{i}', x, z)); node('OmniLight3D', f'Em{i}', 'Lights', position=(x, y, z), light_color=col(*c), light_energy=e * 1.6, omni_range=r, light_size=.08, shadow_enabled=False); node('MeshInstance3D', 'EmB', 'Lights', position=(x, y, z), mesh=2, radius=.035, height=.07, shading_mode=0, albedo_color=col(*c), emission=col(*c), emission_energy=5, cast_shadow=False)


def clutter():
    """обломки штукатурки и бумаги вдоль стен, провода с потолка, лужи воды посреди прохода: без коллизий"""
    rng = np.random.default_rng(44); N_ = {'morg': (4, 1, 1, 3), 'c1': (13, 5, 5, 7), 'store': (4, 3, 1, 1), 'wash': (9, 0, 3, 12), 'c2': (11, 4, 4, 5), 'oper': (5, 3, 2, 3), 'c3': (16, 7, 7, 8), 'ward': (5, 4, 1, 2), 'arch': (6, 16, 3, 2), 'c4': (8, 3, 4, 4), 'stud': (6, 7, 0, 2), 'ctrl': (2, 5, 2, 0), 'n1': (1, 1, 0, 0), 'n2': (1, 1, 0, 0), 'n3': (1, 1, 0, 0), 'n4': (1, 1, 0, 0)}
    P = lambda n, x, y, z, s: node('MeshInstance3D', n, 'Props', position=(x, y, z), rotation=(0, rng.uniform(0, 6.28), 0), scale=(s, s, s), mesh=9, mesh_file=f'res://props/{n}.glb')
    for k, (a, b, c, w) in N_.items():
        x0, z0, x1, z1, h = ROOMS[k][:5]
        def edge(m):
            u = rng.random(); L, W = x1 - x0, z1 - z0
            if rng.random() < L / (L + W): return x0 + m + u * (L - 2 * m), (z0 + m if rng.random() < .5 else z1 - m)
            return (x0 + m if rng.random() < .5 else x1 - m), z0 + m + u * (W - 2 * m)
        for i in range(a): x, z = edge(rng.uniform(.15, .4)); P(('rubble1', 'rubble2', 'rubble2', 'rubble3')[rng.integers(4)], x, 0, z, rng.uniform(.7, 1.2))
        for i in range(b): x, z = edge(rng.uniform(.3, 1.0)); P(('papers1', 'papers2')[rng.integers(2)], x, .002, z, 1)
        for i in range(c): P(('wires1', 'wires2')[rng.integers(2)], rng.uniform(x0 + .5, x1 - .5), h + .01, rng.uniform(z0 + .5, z1 - .5), rng.uniform(.8, 1.2))
        for i in range(w): fl('water', rng.uniform(x0 + .5, x1 - .5), rng.uniform(z0 + .6, z1 - .6), s := rng.uniform(.9, 2.2), s * rng.uniform(.6, 1.1), rng.uniform(0, 360))


def parkour():
    """завалы поперёк коридоров: Марк перемахивает с разбега, охотники протискиваются сбоку"""
    for n, x, z, yaw in (('gurney', -.42, -22.7, 90), ('bed', .44, -19.2, 90), ('gurney', -12.4, -37.6, 0), ('bed', -18.2, -38.42, 0), ('bed', -31.42, -58.05, 90), ('gurney', -30.58, -65.6, 90), ('bed', -14.2, -79.9, 0)): prop(n, x, z, yaw)


def colliders():
    """стены: прямоугольники из пустых клеток вокруг комнат"""
    v = grid < 0; near = np.zeros_like(v); 
    for dx in (-1, 0, 1):
        for dz in (-1, 0, 1): near |= np.roll(np.roll(~v, dx, 1), dz, 0)
    m = v & near; done = np.zeros_like(m); n = 0; b = node('StaticBody3D', 'Walls', 'Solid')
    for i in range(NZ):
        for j in range(NX):
            if not m[i, j] or done[i, j]: continue
            best = None
            for horiz in (0, 1):
                a = j; e = i
                if horiz:
                    while a + 1 < NX and m[i, a + 1] and not done[i, a + 1]: a += 1
                    while e + 1 < NZ and (m[e + 1, j:a + 1] & ~done[e + 1, j:a + 1]).all(): e += 1
                else:
                    while e + 1 < NZ and m[e + 1, j] and not done[e + 1, j]: e += 1
                    while a + 1 < NX and (m[i:e + 1, a + 1] & ~done[i:e + 1, a + 1]).all(): a += 1
                s = (a - j + 1) * (e - i + 1)
                if best is None or s > best[0]: best = (s, a, e)
            _, a, e = best; done[i:e + 1, j:a + 1] = True; w, d = (a - j + 1) * C, (e - i + 1) * C; node('CollisionShape3D', 'W', b, position=(X0 + j * C + w / 2, 2.5, Z0 + i * C + d / 2), shape=0, size=(w, 5, d)); n += 1
    b = node('StaticBody3D', 'Ground', 'Solid', position=(X0 + NX * C / 2, -.5, Z0 + NZ * C / 2)); node('CollisionShape3D', 'S', b, shape=0, size=(NX * C, 1, NZ * C)); print('стен-коллизий', n)


def lua(v):
    if isinstance(v, bool): return 'true' if v else 'false'
    if isinstance(v, str): return json.dumps(v, ensure_ascii=False)
    if v is None: return 'nil'
    if isinstance(v, (tuple, list)): return '{' + ', '.join(lua(x) for x in v) + '}'
    if isinstance(v, dict): return '{' + ', '.join(f'{k} = {lua(x)}' for k, x in v.items()) + '}'
    return f'{v:.4g}'
def main(out):
    parts = shell(f'{out}/level'); populate(); dress_up(); parkour(); clutter(); emergency(); colliders(); rows = [''.join('#' if grid[i, j] < 0 else '.' if walk[i, j] else 'o' for j in range(NX)) for i in range(NZ)]
    # проверка: до всех точек можно дойти
    from collections import deque
    cell = lambda x, z: (int((z - Z0) / C), int((x - X0) / C)); s = cell(GAME['start'][0], GAME['start'][1]); seen = {s}; q = deque([s])
    while q:
        i, j = q.popleft()
        for a, b in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            c = (i + a, j + b)
            if c not in seen and rows[c[0]][c[1]] == '.': seen.add(c); q.append(c)
    bad = []
    for n, pts in [('старт', [GAME['start'][:2]]), ('босс', [GAME['boss']]), ('пульт', [GAME['console']]), ('лифт', [GAME['lift']]), ('укрытия', GAME['hide'])] + [('враг ' + e[0], [(e[1], e[2])] + e[4]) for e in GAME['enemies']]: bad += [(n, p) for p in pts if cell(*p) not in seen]
    for it in GAME['items']:
        i, j = cell(it[1], it[3])
        if not any((i + a, j + b) in seen for a in range(-3, 4) for b in range(-3, 4) if a * a + b * b < 8): bad.append(('предмет', it))
    print('недоступно:', bad)
    env = f'''[quanta_scene format=1]

[node name="Main" type="Node3D"]
script = "res://scripts/main.lua"

[node name="Env" type="WorldEnvironment" parent="."]
background_mode = 1
background_color = Color(0, 0, 0, 1)
ambient_light_source = 2
ambient_light_color = Color(0.42, 0.5, 0.56, 1)
ambient_light_energy = 0.3
tonemap_mode = 3
tonemap_exposure = 1.35
ssr_enabled = true
ssao_enabled = true
ssao_intensity = 2.6
glow_enabled = true
glow_intensity = 0.7
volumetric_fog_enabled = true
volumetric_fog_density = 0.035
volumetric_fog_length = 40
ssil_enabled = true
film_grain = 0.35
chromatic_aberration = 0.35
vignette = 0.55
adjustment_enabled = true
adjustment_saturation = 0.88

[node name="Level" type="Node3D" parent="."]

[node name="Props" type="Node3D" parent="."]

[node name="Solid" type="Node3D" parent="."]

[node name="Decals" type="Node3D" parent="."]

[node name="Lights" type="Node3D" parent="."]

'''
    head = [f'[node name="R_{k}" type="MeshInstance3D" parent="Level"]\nmesh = 9\nmesh_file = "res://level/{k}.glb"\n\n' for k in parts]; open(f'{out}/main.tscn', 'w').write(env + ''.join(head) + ''.join(N))
    os.makedirs(f'{out}/scripts', exist_ok=True); g = GAME; o = ['-- создано tools/level.py', 'return {', f'  C = {C}, X0 = {X0}, Z0 = {Z0}, NX = {NX}, NZ = {NZ},', '  rooms = ' + lua([(k, *ROOMS[k][:5]) for k in IDS]) + ',', '  lamps = ' + lua(LAMPS) + ',']
    for k, v in g.items(): o.append(f'  {k} = {lua(v)},')
    open(f'{out}/scripts/level_data.lua', 'w').write('\n'.join(o + ['  grid = {'] + [f'    "{r}",' for r in rows] + ['  },', '}']) + '\n'); print('узлов', len(N) + len(parts) + 7, 'ламп', len(LAMPS), 'врагов', len(g['enemies']))
if __name__ == '__main__': main(sys.argv[1])
