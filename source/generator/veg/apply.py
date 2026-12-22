"""apply.py [трассы] — в готовые track.tscn: деревья, кусты и трава берут фотоскан-карточки (tex/veg) вместо нарисованных листьев. Запускать после tracks.py"""
import re, sys, glob, os
G = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'game', 'tracks')
#        листва       оттенок леса        кора             кусты        оттенок кустов      оттенок травы
CFG = {'gp': ('leaf_oak', (1, .97, .74), 'bark_brown_02', 'leaf_island', (1, 1, .85), (.78, .84, .55)), 'coast': ('leaf_island', (1, 1, .9), 'bark_willow_02', 'leaf_island', (1, 1, .85), (.86, .86, .6)),
       'alpine': ('leaf_fir', (1, 1, .9), 'pine_bark', 'leaf_oak', (1, .97, .74), (.8, .85, .56)), 'pines': ('leaf_fir', (1, 1, .86), 'pine_bark', 'leaf_island', (1, 1, .85), (.78, .82, .55)),
       'frozen': ('leaf_fir', (.86, .95, 1), 'pine_bark', 'leaf_fir', (1, 1, 1), (.9, .9, .85)), 'autumn': ('leaf_autumn', (1, 1, 1), 'bark_brown_02', 'leaf_autumn', (1, .96, .9), (.92, .84, .6)),
       'lakes': ('leaf_oak', (1, .98, .72), 'bark_brown_02', 'leaf_oak', (1, .97, .74), (.78, .85, .52)), 'jungle': ('leaf_jungle', (.86, 1, .7), 'bark_willow_02', 'leaf_island', (.85, 1, .75), (.7, .84, .5)),
       'sf': ('leaf_island', (1, 1, .9), 'bark_willow_02', 'leaf_island', (1, 1, .9), (.85, .86, .6))}
DEF = ('leaf_oak', (1, .97, .74), 'bark_brown_02', 'leaf_island', (1, 1, .85), (.88, .86, .62))
SIZE = {'jungle': (.62, 1.7), 'gp': (.78, 1.3), 'autumn': (.75, 1.35), 'lakes': (.78, 1.3), 'coast': (.85, 1.15), 'sf': (.85, 1.15)}   # размер карточки и густота: листья не крупнее настоящих
def col(c): return 'Color(%g, %g, %g, 1)' % tuple(c)
for p in sorted(glob.glob(G + '/*/track.tscn')):
    t = os.path.basename(os.path.dirname(p))
    if sys.argv[1:] and t not in sys.argv[1:]: continue
    lf, lt, bk, bl, bt, gt = CFG.get(t, DEF); s = open(p, encoding='utf-8').read(); out = []; n = [0, 0]
    for b in re.split(r'(?=^\[node )', s, flags=re.M):
        h = b.split('\n', 1)[0]
        if 'type="Tree3D"' in h or 'type="Grass3D"' in h:
            b = re.sub(r'^(leaf_texture|leaf_normal|bark_texture|bark_normal|clump_texture|clump_tint) = .*\n', '', b, flags=re.M); body = b.rstrip('\n')
            if 'type="Tree3D"' in h:
                bush = 'name="Bush' in h; l = bl if bush else lf; body = re.sub(r'\nleaf_tint = .*' if bush else r'\n(leaf_tint|leaf_size|leaf_density) = .*', '', body); nl = 'leaf_oak' if l == 'leaf_autumn' else l
                body = re.sub(r'\ntree_type = \d', '\ntree_type = %d' % (1 if l == 'leaf_fir' else 0), body)
                body += '\nleaf_texture = "res://tex/veg/%s.png"\nleaf_normal = "res://tex/veg/%s_n.png"\nbark_texture = "res://tex/veg/%s_d.webp"\nbark_normal = "res://tex/veg/%s_n.webp"\nleaf_tint = %s' % (l, nl, bk, bk, col(bt if bush else lt)); body += '' if bush or l == 'leaf_fir' else '\nleaf_size = %g\nleaf_density = %g' % SIZE.get(t, (.8, 1.2)); n[0] += 1
            else: body = re.sub(r'\nblade_height = ([\d.]+)', lambda m: '\nblade_height = %g' % max(float(m[1]), 0.24), body); body += '\nclump_texture = "res://tex/veg/grass.png"\nclump_tint = %s' % col(gt); n[1] += 1
            b = body + '\n\n'
        out.append(b)
    open(p, 'w', encoding='utf-8').write(''.join(out)); print(t, 'деревья', n[0], 'трава', n[1])
