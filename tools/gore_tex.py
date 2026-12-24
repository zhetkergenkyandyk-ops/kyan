"""Текстуры мяса, срезов и крови (numpy)."""
import numpy as np
from PIL import Image
from mh import noise, fbm, ss, lerp


def grid(n, ny=None):
    y, x = np.mgrid[0:(ny or n), 0:n]; return (x + .5) / n, (y + .5) / (ny or n)
def p3(x, y, z=0.): return np.stack([x, y, np.zeros_like(x) + z], -1)
def to8(c): return (np.clip(c, 0, 1) * 255 + .5).astype(np.uint8)
def nrm(h, k):
    gx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * k; gy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * k; n = np.stack([-gx, gy, np.ones_like(h)], -1); n /= np.linalg.norm(n, axis=-1, keepdims=True); return to8(n * .5 + .5)


def meat(x, y, s=1., seed=0.):
    """сырое мясо: волокна, прожилки жира, сгустки"""
    w = fbm(p3(x * 5 * s, y * 5 * s, seed), 3) - .5; f = fbm(p3((x + w * .25) * 60 * s, (y + w * .3) * 7 * s, seed + 3), 4); c = lerp(np.array([.21, .012, .012]), np.array([.55, .085, .07]), ss(.3, .72, f))
    c = lerp(c, np.array([.80, .58, .42]), ss(.66, .74, fbm(p3((x + w * .3) * 14 * s, (y - w * .3) * 9 * s, seed + 9), 4)) * .6)
    cl = ss(.5, .68, fbm(p3(x * 9 * s, y * 9 * s, seed + 21), 4)); return lerp(c, np.array([.10, .004, .006]), cl * .85), f - cl * .4


def section(n, neck):
    x, y = grid(n); u, v = x * 2 - 1, y * 2 - 1; r = np.hypot(u, v); a = np.arctan2(v, u); wob = (fbm(p3(np.cos(a) * 2, np.sin(a) * 2, 5 if neck else 1), 3) - .5) * .09
    c, h = meat(x, y, 1.2, 40 if neck else 0)
    # пучки мышц: ячейки, разделённые фасциями
    rng = np.random.default_rng(7 if neck else 3); k = 13 if neck else 9; an = np.linspace(0, 2 * np.pi, k, endpoint=False) + rng.uniform(-.2, .2, k); rad = rng.uniform(.42, .7, k); cx, cy = np.cos(an) * rad, np.sin(an) * rad
    d = np.sort(np.stack([np.hypot(u - a1, v - b1) * w for a1, b1, w in zip(cx, cy, rng.uniform(.8, 1.2, k))]), 0); e = d[1] - d[0]
    c = lerp(c, np.array([.74, .56, .46]), (1 - ss(.0, .035, e)) * .75); h = h - (1 - ss(0, .05, e)) * .5
    fat = ss(.80, .85, r + wob); c = lerp(c, lerp(np.array([.78, .52, .22]), np.array([.88, .70, .38]), fbm(p3(x * 40, y * 40, 2), 3)), fat); h = h + fat * .3 * fbm(p3(x * 40, y * 40, 2), 2)
    c = lerp(c, np.array([.62, .30, .24]), ss(.95, .97, r + wob * .4))
    def disc(px, py, R, q=1.): return np.hypot((u - px), (v - py) * q) / R
    def bone(px, py, R, mar=.5):
        nonlocal c, h; q = disc(px, py, R) + (fbm(p3(x * 18, y * 18, 9), 2) - .5) * .2; c = lerp(c, np.array([.86, .80, .66]) * (.8 + .3 * fbm(p3(x * 90, y * 90, 1), 2))[..., None], 1 - ss(.96, 1.04, q)); m = 1 - ss(mar - .04, mar + .04, q); c = lerp(c, meat(x, y, 4, 77)[0] * 1.1, m); h = h + (1 - ss(.95, 1.05, q)) * .5 - m * .6
    def tube(px, py, R, wall, col):
        nonlocal c, h; q = disc(px, py, R); c = lerp(c, np.array(col), 1 - ss(.95, 1.03, q)); m = 1 - ss(wall - .05, wall + .05, q); c = lerp(c, np.array([.03, .0, .002]), m); h = h + (1 - ss(.95, 1.05, q)) * .4 - m
    if neck:
        bone(0, .22, .27, .0); tube(0, .30, .10, .72, (.80, .74, .62)); tube(0, -.42, .19, .80, (.84, .70, .66)); tube(.02, -.17, .10, .45, (.62, .22, .20))
        for s in (-1, 1): tube(s * .36, -.25, .075, .6, (.72, .26, .24)); tube(s * .47, -.22, .09, .75, (.36, .10, .16)); tube(s * .30, .20, .04, .6, (.7, .25, .22))
    else:
        bone(0, .02, .24, .55); tube(.42, .12, .06, .55, (.72, .26, .24)); tube(.40, .27, .05, .6, (.36, .10, .16))
    bl = ss(.52, .70, fbm(p3(x * 6, y * 6, 31), 4)); c = lerp(c, np.array([.16, .004, .006]), bl * .8)
    return c, h, .28 - bl * .14


def gore_atlas(n=1024):
    """четверти: [срез конечности | срез шеи] / [кость | мясо]"""
    h2 = n // 2; C = np.zeros((n, n, 3)); H = np.zeros((n, n)); R = np.zeros((n, n))
    for i, nk in enumerate((False, True)): c, h, r = section(h2, nk); C[:h2, i * h2:(i + 1) * h2] = c; H[:h2, i * h2:(i + 1) * h2] = h; R[:h2, i * h2:(i + 1) * h2] = r
    x, y = grid(h2); b = fbm(p3(x * 50, y * 8, 4), 4); c = lerp(np.array([.70, .60, .44]), np.array([.90, .84, .70]), b); bl = ss(.42, .62, fbm(p3(x * 6, y * 6, 8), 4)); C[h2:, :h2] = lerp(c, np.array([.30, .01, .01]), bl * .85); H[h2:, :h2] = b * .4; R[h2:, :h2] = .45 - bl * .3
    c, h = meat(x, y, 1.4, 5); C[h2:, h2:] = c; H[h2:, h2:] = h; R[h2:, h2:] = .18
    orm = np.stack([np.ones_like(R), R, np.zeros_like(R)], -1); return to8(C), nrm(H, 5.), to8(orm)


if __name__ == '__main__':
    import sys; a, b, c = gore_atlas(); Image.fromarray(np.concatenate([a, b], 1)).save(sys.argv[1])
