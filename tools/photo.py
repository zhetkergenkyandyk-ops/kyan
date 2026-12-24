"""Фотосканированные материалы Poly Haven (CC0) поверх сделанных кодом. python3 -I photo.py <папка tex> <папка с загрузками>
Скачивание: python3 -I photo.py --get <папка>"""
import sys, os, json, subprocess
import numpy as np
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
A = ['peeling_painted_wall', 'cracked_concrete_wall', 'long_white_tiles', 'concrete_wall_007', 'concrete_floor_02', 'floor_tiles_06', 'floor_tiles_09', 'old_wood_floor', 'rusty_metal_04', 'green_metal_rust']
if sys.argv[1] == '--get':
    from concurrent.futures import ThreadPoolExecutor
    d = sys.argv[2]; UA = ['-A', 'Mozilla/5.0']; jobs = []
    def info(a): return a, json.loads(subprocess.run(['curl', '-sS', '-m', '30', *UA, f'https://api.polyhaven.com/files/{a}'], capture_output=True).stdout), json.loads(subprocess.run(['curl', '-sS', '-m', '30', *UA, f'https://api.polyhaven.com/info/{a}'], capture_output=True).stdout)
    with ThreadPoolExecutor(5) as ex:
        for a, j, i in ex.map(info, A):
            print(a, i.get('dimensions'), list(i.get('authors', {})))
            for k, n in (('Diffuse', 'c'), ('nor_gl', 'n'), ('Rough', 'r')): jobs.append((j[k]['2k']['jpg']['url'], f'{d}/{a}_{n}.jpg'))
        print(max(ex.map(lambda t: subprocess.run(['curl', '-sSf', '-m', '60', *UA, t[0], '-o', t[1]]).returncode, jobs)))
    sys.exit()
from mh import fbm, ss
out, src = sys.argv[1:3]; N = 2048
def L(a, k, rep=1): im = Image.open(f'{src}/{a}_{k}.jpg').convert('RGB').resize((N // rep, N // rep), Image.LANCZOS); return np.tile(np.asarray(im).astype(np.float32) / 255, (rep, rep, 1))
lum = lambda c: c @ np.array([.3, .59, .11], np.float32)
yy, xx = np.mgrid[0:N, 0:N].astype(np.float32) / N
def per(fx, fy, o, s):   # бесшовный шум: тор в 3D-шуме
    a, b = xx * 2 * np.pi, yy * 2 * np.pi; return fbm(np.stack([np.cos(a) * fx / 6.28 + s, np.sin(a) * fx / 6.28 + np.cos(b) * fy / 6.28, np.sin(b) * fy / 6.28 + s * 2.], -1).astype(float), o).astype(np.float32)
def mix(a, b, k): return a + (b - a) * (k[..., None] if np.ndim(k) == 2 and np.ndim(a) == 3 else k)
def put(name, c, n, r, metal=0.):
    for k, x in (('c', c), ('n', n), ('r', np.stack([np.ones_like(r), np.clip(r, .04, 1), np.full_like(r, metal) if np.isscalar(metal) else metal], -1))): Image.fromarray((np.clip(x, 0, 1) * 255).astype(np.uint8)).save(f'{out}/{name}_{k}.jpg', quality=88)
    print(name)
def grime(c, r, k=.6, drips=False):
    g = ss(.45, .72, per(5, 5, 6, 3.1)) * k; 
    if drips: g = np.maximum(g, ss(.30, .48, per(70, 2, 4, 9.) * per(9, 2, 3, 5.) * 1.15) * k)
    return c * mix(np.ones(3, np.float32), np.array([.42, .34, .23], np.float32), g[..., None]), r * (1 - g * .15)
def grey(c, col, k=1.): l = lum(c); l = l / l.mean(); return mix(c, l[..., None] * np.array(col, np.float32), k)
v = 1 - yy; low = 1 - ss(.469, .471, v)
c, n, r = (L('peeling_painted_wall', k) for k in 'cnr'); red = c[..., 0] - c[..., 1]; paint = ss(.05, .13, red); w = grey(c, (.60, .58, .50)); g = grey(c, (.15, .27, .215)); q = mix(grey(c, (.40, .36, .30)), mix(w, g, low), paint); st = np.exp(-((v - .47) / .004) ** 2); q = mix(q, np.array([.09, .11, .10], np.float32) * np.ones_like(q), st * paint * .9); q, rr = grime(q, r[..., 0], .75, True); foot = np.exp(-v / .06) * .6; q = q * (1 - foot)[..., None]; put('wall_hosp', q, n, mix(rr, .36 + .3 * rr, low * paint))
c, n, r = (L('long_white_tiles', k, 2) for k in 'cnr'); c2, n2, r2 = (L('cracked_concrete_wall', k) for k in 'cnr'); z = 1 - ss(.666, .667, v); band = (np.abs(v - .655) < .012) * 1.; t = c * mix(np.ones(3, np.float32), np.array([.20, .36, .28], np.float32), (band * 1.)[..., None]); q = mix(grey(c2, (.46, .44, .38), .7), t * .86, z); q, rr = grime(q, mix(r2[..., 0], r[..., 0], z), .85, True); put('wall_tile', q * (1 - .5 * np.exp(-v / .05))[..., None], mix(n2, n, z), rr)
for name, a, rep, col, k, dr, gain in (('wall_conc', 'concrete_wall_007', 1, (.34, .33, .30), .6, True, 1.), ('floor_conc', 'concrete_floor_02', 1, (.27, .26, .24), .5, False, 1.), ('floor_tile', 'floor_tiles_06', 1, (.36, .35, .32), .25, False, .85), ('floor_white', 'floor_tiles_09', 1, (.50, .51, .47), .85, False, 1.), ('ceil', 'cracked_concrete_wall', 1, (.50, .48, .42), .75, False, 1.), ('wood', 'old_wood_floor', 1, (.24, .17, .11), .4, False, 1.)):
    c, n, r = (L(a, kk, rep) for kk in 'cnr'); q, rr = grime(grey(c, col, k) * gain, r[..., 0], .7, dr); put(name, q, n, rr * (.72 if name.startswith('floor_') else 1))
c, n, r = (L('rusty_metal_04', k) for k in 'cnr'); put('rust', c, n, r[..., 0], .25); c, n, r = (L('green_metal_rust', k) for k in 'cnr'); q, rr = grime(grey(c, (.17, .27, .20), .6), r[..., 0], .5); put('m_green', q, n, rr)
