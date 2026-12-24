"""Бесшовные материалы уровня и наклейки. python3 tex.py <папка tex> [имя …]"""
import sys, os
import numpy as np, numba as nb
from PIL import Image, ImageDraw, ImageFont, ImageFilter
from mh import _h1, ss, lerp
from gore_tex import nrm, to8


@nb.njit(parallel=True, cache=True)
def _pf(n, m, fx, fy, o, seed, wx, wy):
    r = np.empty((n, m))
    for j in nb.prange(n):
        for i in range(m):
            s = 0.; a = 1.; t = 0.
            for k in range(o):
                px = fx << k; py = fy << k; X = ((i + .5) / m + wx[j, i]) * px; Y = ((j + .5) / n + wy[j, i]) * py; x0 = int(np.floor(X)); y0 = int(np.floor(Y)); x = X - x0; y = Y - y0; x = x * x * (3 - 2 * x); y = y * y * (3 - 2 * y); z = seed * 57 + k; a0 = _h1(x0 % px, y0 % py, z); b0 = _h1((x0 + 1) % px, y0 % py, z); c0 = _h1(x0 % px, (y0 + 1) % py, z); d0 = _h1((x0 + 1) % px, (y0 + 1) % py, z); s += a * ((a0 * (1 - x) + b0 * x) * (1 - y) + (c0 * (1 - x) + d0 * x) * y); t += a; a *= .5
            r[j, i] = s / t
    return r
class T:
    def __init__(s, n, m=None): s.n, s.m = n, m or n; s.y, s.x = (np.mgrid[0:s.n, 0:s.m] + .5) / np.array([s.n, s.m])[:, None, None]; s.z = np.zeros((s.n, s.m))
    def f(s, fx, fy=None, o=5, seed=0, warp=0.):
        wx = wy = s.z
        if warp: wx = (_pf(s.n, s.m, fx, fy or fx, 3, seed + 91, s.z, s.z) - .5) * warp; wy = (_pf(s.n, s.m, fx, fy or fx, 3, seed + 92, s.z, s.z) - .5) * warp
        return _pf(s.n, s.m, fx, fy or fx, o, seed, wx, wy)
def C(*a): return np.array(a, float)
def save(out, name, c, h, r, k=4., m=0., ao=None, q=88):
    Image.fromarray(to8(c)).save(f'{out}/{name}_c.jpg', quality=q); Image.fromarray(nrm(h, k * c.shape[0] / 1024)).save(f'{out}/{name}_n.jpg', quality=q); r = np.broadcast_to(r, h.shape); Image.fromarray(to8(np.stack([ao if ao is not None else np.ones_like(h), r, np.broadcast_to(m, h.shape)], -1))).save(f'{out}/{name}_r.jpg', quality=q); print(name, flush=True)
def cells(t, nx, ny, gap, off=0.):
    """плитка: (маска тела, случайное на плитку, край)"""
    v = t.y * ny; row = np.floor(v); u = t.x * nx + (row % 2) * off; col = np.floor(u) % nx; fu, fv = u % 1, v % 1; gx = gap * nx; gy = gap * ny; d = np.minimum(np.minimum(fu, 1 - fu) / nx, np.minimum(fv, 1 - fv) / ny); body = ss(gap * .45, gap * .8, d); from mh import _hash; rnd = [_hash(np.stack([col, row, col * 0 + k], -1)) for k in range(4)]; return body, rnd, d, fu, fv
def crack(t, f, seed, w=.012): a = t.f(f, f, 5, seed, .12); return 1 - ss(0, w, np.abs(a - .5))
def blood_on(t, c, r, amt, seed):
    b = ss(1 - amt, 1 - amt + .06, t.f(5, 5, 5, seed, .1)); return lerp(c, C(.16, .012, .010), b * .85), r * (1 - b * .6)


def wall_hosp(out):
    t = T(2048); y = 1 - t.y; edge = .47 + (t.f(6, 1, 2, 3) - .5) * .004; low = 1 - ss(edge - .001, edge + .001, y); n1 = t.f(4, 4, 6, 1, .06); n2 = t.f(24, 24, 5, 2); fine = t.f(180, 180, 2, 4)
    up = lerp(C(.50, .48, .42), C(.70, .68, .60), n1) * (.9 + .16 * n2)[..., None]; gr = lerp(C(.13, .22, .18), C(.22, .33, .27), n1) * (.88 + .2 * n2)[..., None]; c = lerp(up, gr, low); st = np.exp(-((y - edge) / .004) ** 2); c = lerp(c, C(.09, .11, .10), st * .9)
    pl = t.f(5, 5, 6, 7, .10); th = lerp2(.60, .575, low) - .06 * np.exp(-((y - .05) / .10) ** 2) - .05 * np.exp(-((y - 1) / .1) ** 2); peel = ss(th, th + .006, pl); rim = ss(th - .02, th, pl) * (1 - peel); br = ss(th + .10, th + .105, pl)
    plc = lerp(C(.36, .32, .26), C(.52, .47, .39), n2) * (.85 + .3 * fine)[..., None]; body, rd, d, fu, fv = cells(t, 13, 40, .0035, .5); brick = lerp(C(.30, .31, .29), lerp(C(.30, .12, .08), C(.46, .22, .14), rd[0]) * (.8 + .4 * n2)[..., None], body); c = lerp(c, plc, peel); c = lerp(c, brick, br); c = c * (1 - .35 * rim)[..., None]
    drip = t.f(70, 2, 4, 9) * t.f(9, 2, 3, 10); dk = ss(.28, .5, drip) * ss(.2, 1., y) * .7; c = c * lerp(C(1, 1, 1), C(.52, .43, .30), dk); damp = ss(.50, .7, t.f(3, 3, 5, 12, .1)) * .55; c = c * lerp(C(1, 1, 1), C(.55, .52, .42), damp); foot = np.exp(-y / .07); c = c * (1 - .6 * foot * n2 * 1.4)[..., None]; ck = crack(t, 3, 21, .006) * (1 - br); c = c * (1 - .6 * ck)[..., None]
    h = n2 * .25 + fine * .08 + low * .1 - peel * (.8 + .25 * n2) - br * (.7 + (1 - body) * .7) - ck * .7 + rim * .3; r = lerp2(.90, .38 + .25 * n2, low); r = lerp2(r, .95, np.maximum(peel, dk * .6)); save(out, 'wall_hosp', c, h, r, 5.)
def lerp2(a, b, k): return a * (1 - k) + b * k
def wall_tile(out):
    t = T(2048); y = 1 - t.y; body, rd, d, fu, fv = cells(t, 21, 21, .0022); n1 = t.f(4, 4, 6, 1, .06); n2 = t.f(30, 30, 5, 2); zone = 1 - ss(.6665, .667, y); tone = lerp(C(.60, .62, .57), C(.74, .75, .69), rd[0]); g = (rd[1] > .93)[..., None]; tone = np.where(g, tone * [.62, .78, .70], tone); c = lerp(C(.16, .13, .10), tone * (.93 + .1 * n2)[..., None], body); band = (np.floor(t.y * 21) == 7); c = lerp(c, lerp(C(.16, .13, .10), C(.10, .20, .17), body), band * 1.)
    miss = (rd[2] > .955) * 1.; ck = (rd[3] > .84) * (1 - ss(0, .012, np.abs(t.f(16, 16, 3, 31) - .5))); c = lerp(c, lerp(C(.30, .27, .22), C(.44, .40, .33), n2), miss); c = c * (1 - .75 * ck)[..., None]; up = lerp(C(.44, .43, .38), C(.62, .61, .54), n1) * (.85 + .25 * n2)[..., None]; peel = ss(.56, .57, t.f(6, 6, 6, 8, .1)); up = lerp(up, C(.34, .30, .25) * 1., peel * .8); c = lerp(up, c, zone)
    gm = ss(.35, .75, t.f(5, 5, 6, 9, .1)) * .6 + (1 - ss(.0, .010, d)) * .35; dr = ss(.27, .45, t.f(80, 2, 4, 12) * t.f(8, 2, 3, 13)) * .75; c = c * lerp(C(1, 1, 1), C(.45, .36, .24), np.clip(gm + dr, 0, 1) * .8); mold = ss(.56, .68, t.f(14, 14, 5, 15, .06)) * np.maximum(1 - body, .3) * ss(.5, .0, y); c = lerp(c, C(.06, .07, .05), mold * .7)
    h = lerp2(-peel * .8 + n2 * .3, body * 1. + ss(0, .006, d) * .25 + (rd[0] - .5) * .12 - miss * 1.1 - ck * .6, zone); r = lerp2(.93, lerp2(.85, .14 + .5 * np.clip(gm + dr, 0, 1) * n2 * 1.4, body * (1 - miss)), zone); save(out, 'wall_tile', c, h, r, 5.)
def wall_conc(out):
    t = T(2048); y = 1 - t.y; n1 = t.f(3, 3, 7, 1, .05); n2 = t.f(40, 40, 5, 2); pn = cells(t, 2, 3, .0025); c = lerp(C(.21, .20, .185), C(.40, .385, .355), n1) * (.82 + .34 * n2)[..., None]; hole = 1 - ss(.007, .009, np.hypot((pn[3] - .5 + np.where(pn[3] > .5, -.35, .35)) / 2, (pn[4] - .5) / 3)); ck = crack(t, 3, 11, .005); dr = ss(.27, .47, t.f(60, 2, 4, 5) * t.f(7, 2, 3, 6)); rust = dr * ss(.45, .6, t.f(4, 1, 3, 7)); c = lerp(c, c * [.5, .48, .45], dr * .8); c = lerp(c, C(.26, .12, .05), rust * .6); c = c * (1 - .7 * np.maximum(1 - pn[0], np.maximum(hole, ck)))[..., None]; pit = ss(.70, .78, t.f(90, 90, 2, 9)); c = c * (1 - .5 * pit)[..., None]; save(out, 'wall_conc', c, n2 * .4 + n1 * .4 - (1 - pn[0]) * .8 - hole * 1.2 - ck * .6 - pit * .5, .88 - dr * .25, 4.5)
def floor_tile(out):
    t = T(2048); body, rd, d, fu, fv = cells(t, 10, 10, .0022); n1 = t.f(4, 4, 6, 1, .08); n2 = t.f(40, 40, 5, 2); chk = (np.floor(t.x * 10) + np.floor(t.y * 10)) % 2; c = lerp(C(.42, .39, .32), C(.20, .105, .075), chk) * (.75 + .4 * rd[0] * .6 + .2 * n2)[..., None]; c = lerp(C(.10, .085, .07), c, body); br = (rd[1] > .93) * 1.; c = lerp(c, C(.22, .20, .17) * 1., br); ck = (rd[2] > .72) * (1 - ss(0, .012, np.abs(t.f(12, 12, 3, 31) - .5))); c = c * (1 - .7 * ck)[..., None]; g = ss(.32, .72, t.f(3, 3, 7, 9, .1)); c = c * lerp(C(1, 1, 1), C(.36, .31, .24), g * .85); wet = ss(.56, .66, t.f(2, 2, 6, 17, .1)); c = c * (1 - .35 * wet)[..., None]; r = lerp2(.88, .26 + .45 * g, body * (1 - br)); r = lerp2(r, .06, wet); h = (body * .8 + (rd[3] - .5) * .2 - br * .9 - ck * .4 + n2 * .08) * (1 - wet * .75); save(out, 'floor_tile', c, h, r, 5.)
def floor_white(out):
    t = T(2048); body, rd, d, fu, fv = cells(t, 28, 28, .0016); n1 = t.f(4, 4, 6, 1, .08); n2 = t.f(40, 40, 5, 2); c = lerp(C(.13, .11, .09), lerp(C(.42, .42, .38), C(.60, .60, .54), rd[0]) * (.88 + .2 * n2)[..., None], body); br = (rd[1] > .97) * 1.; c = lerp(c, C(.2, .18, .15), br); g = ss(.35, .7, t.f(3, 3, 7, 9, .1)); c = c * lerp(C(1, 1, 1), C(.40, .33, .23), g * .85); wet = ss(.50, .60, t.f(2, 2, 6, 23, .1)); c = c * (1 - .3 * wet)[..., None]; r = lerp2(lerp2(.85, .22 + .45 * g, body), .05, wet); save(out, 'floor_white', c, (body * .7 - br * .8 + (rd[3] - .5) * .15) * (1 - wet * .8), r, 5.)
def floor_conc(out):
    t = T(2048); n1 = t.f(3, 3, 7, 1, .08); n2 = t.f(50, 50, 5, 2); c = lerp(C(.13, .125, .115), C(.31, .295, .27), n1) * (.8 + .4 * n2)[..., None]; ck = crack(t, 4, 11, .006); c = c * (1 - .65 * ck)[..., None]; oil = ss(.58, .7, t.f(4, 4, 5, 6, .1)); c = c * (1 - .55 * oil)[..., None]; wet = ss(.55, .64, t.f(2, 2, 6, 27, .1)); c = c * (1 - .4 * wet)[..., None]; save(out, 'floor_conc', c, (n2 * .4 + n1 * .3 - ck * .6) * (1 - wet * .8), lerp2(.85 - oil * .35, .05, wet), 4.)
def ceil(out):
    t = T(1024); n1 = t.f(3, 3, 6, 1, .1); n2 = t.f(40, 40, 4, 2); p = t.f(5, 5, 6, 5, .1); peel = ss(.58, .59, p); c = lerp(C(.40, .385, .34), C(.55, .53, .47), n1) * (.88 + .2 * n2)[..., None]; c = lerp(c, C(.27, .25, .22), peel); lk = ss(.50, .72, t.f(3, 3, 5, 9, .12)); ring = np.exp(-((lk - .5) / .16) ** 2) * lk; c = c * lerp(C(1, 1, 1), C(.56, .42, .24), np.clip(lk * .6 + ring * .6, 0, 1)); ck = crack(t, 4, 13, .008); c = c * (1 - .5 * ck)[..., None]; save(out, 'ceil', c, n2 * .2 - peel * .9 - ck * .5, .93, 4.)


def painted(out, name, a, b, rust=.60, seed=0):
    t = T(1024); n1 = t.f(4, 4, 6, 1 + seed, .06); n2 = t.f(50, 50, 4, 2 + seed); p = t.f(7, 7, 6, 3 + seed, .08) * .75 + n2 * .25; chip = ss(rust, rust + .012, p); hal = ss(rust - .07, rust, p) * (1 - chip); c = lerp(C(*a), C(*b), n1) * (.9 + .15 * n2)[..., None]; rs = lerp(C(.13, .055, .025), C(.34, .16, .07), t.f(30, 30, 5, 5 + seed)); c = lerp(c, c * [.72, .5, .32], hal * .8); c = lerp(c, rs, chip); dr = ss(.28, .45, t.f(60, 2, 4, 7 + seed) * t.f(8, 2, 3, 8 + seed)); c = c * lerp(C(1, 1, 1), C(.55, .42, .28), dr * .7); sc = (1 - ss(0, .004, np.abs(t.f(3, 40, 3, 11 + seed) - .5))) * ss(.5, .6, n1); c = lerp(c, C(.4, .39, .37), sc * .5); save(out, name, c, n1 * .1 - chip * (.6 + n2 * .5), lerp2(.42 + .2 * n1, .92, chip), 3.5, m=chip * .25)
def m_white(out): painted(out, 'm_white', (.50, .50, .45), (.64, .63, .57))
def m_green(out): painted(out, 'm_green', (.10, .17, .14), (.17, .25, .20), .60, 20)
def m_grey(out): painted(out, 'm_grey', (.17, .18, .19), (.27, .28, .28), .58, 40)
def m_red(out): painted(out, 'm_red', (.28, .035, .025), (.42, .06, .04), .60, 60)
def rust(out):
    t = T(1024); a = t.f(6, 6, 7, 1, .08); b = t.f(60, 60, 4, 2); c = lerp(C(.07, .035, .022), C(.38, .17, .065), a) * (.65 + .6 * b)[..., None]; c = lerp(c, C(.17, .16, .155), ss(.58, .7, t.f(9, 9, 5, 4, .1)) * .7); save(out, 'rust', c, a * .5 + b * .5, .62 + .32 * a, 4., m=.55)
def steel(out):
    t = T(1024); a = t.f(3, 200, 3, 1); b = t.f(5, 5, 6, 2, .1); c = lerp(C(.34, .345, .35), C(.52, .53, .53), a * .6 + b * .4); g = ss(.5, .75, t.f(6, 6, 6, 5, .1)); c = c * lerp(C(1, 1, 1), C(.45, .36, .27), g * .8); sc = 1 - ss(0, .003, np.abs(t.f(4, 30, 3, 9, .1) - .5)); save(out, 'steel', c, a * .15 - sc * .2, .26 + .4 * g + .12 * a, 2., m=.9 - g * .5)
def wood(out):
    t = T(1024); w = t.f(3, 3, 3, 3) * .10; rg = np.abs(np.sin(((t.x + w) * 14 + t.f(3, 1, 3, 5) * 5) * np.pi)); fb = t.f(160, 3, 4, 6); pl = np.floor(t.x * 5); d = np.abs((t.x * 5) % 1 - .5); gap = ss(.488, .494, d); from mh import _hash; k = _hash(np.stack([pl, pl * 0, pl * 0], -1)); c = lerp(C(.13, .070, .036), C(.33, .20, .11), rg * .45 + fb * .55) * (.7 + .5 * k)[..., None]; g = ss(.45, .75, t.f(5, 5, 5, 8, .1)); c = c * (1 - .5 * g)[..., None]; c = c * (1 - .85 * gap)[..., None]; save(out, 'wood', c, fb * .4 - gap * 1., .62 + .25 * g, 3.)
def fabric(out):
    t = T(1024); wv = np.sin(t.x * np.pi * 2 * 170) * np.sin(t.y * np.pi * 2 * 170); st = ss(.42, .44, np.abs((t.x * 9) % 1 - .5)); c = lerp(C(.47, .43, .35), C(.25, .28, .33), st * .75) * (.86 + .08 * wv + .2 * t.f(20, 20, 4, 3))[..., None]; s1 = ss(.48, .68, t.f(3, 3, 6, 4, .1)); c = c * lerp(C(1, 1, 1), C(.60, .44, .24), s1 * .85); b = ss(.60, .66, t.f(3, 3, 6, 14, .1)); c = lerp(c, lerp(C(.21, .018, .014), C(.10, .012, .010), t.f(9, 9, 4, 8)), b * .92); save(out, 'fabric', c, wv * .12 + t.f(6, 6, 4, 9, .1) * 2.5, .93 - b * .35, 3.5)
def sheet(out):
    t = T(1024); wv = np.sin(t.x * np.pi * 2 * 200) * np.sin(t.y * np.pi * 2 * 200); f = t.f(4, 3, 4, 9, .15); c = lerp(C(.42, .40, .35), C(.60, .58, .51), f) * (.94 + .06 * wv)[..., None]; b = ss(.57, .64, t.f(3, 3, 6, 14, .1)); c = lerp(c, lerp(C(.27, .02, .016), C(.12, .012, .010), t.f(9, 9, 4, 8)), b * .93); save(out, 'sheet', c, wv * .08 + f * 4, .92 - b * .55, 4.)
def rubber(out):
    t = T(512); a = t.f(6, 6, 5, 1); b = t.f(80, 80, 2, 2); c = lerp(C(.012, .012, .013), C(.045, .043, .042), a) * (.8 + .4 * b)[..., None]; save(out, 'rubber', c, b * .4, .55 + .3 * a, 2.)
def paper(out):
    """корешки папок и книг"""
    t = T(1024); rng = np.random.default_rng(3); c = np.zeros((1024, 1024, 3)); h = np.zeros((1024, 1024)); f = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf', 13)
    for row in range(4):
        x = 0
        while x < 1024:
            w = int(rng.integers(16, 54)); w = min(w, 1024 - x); col = [(.42, .33, .20), (.36, .29, .19), (.20, .23, .20), (.30, .12, .08), (.15, .17, .22), (.46, .42, .34)][rng.integers(0, 6)]; top = int(rng.integers(6, 60)); y0 = row * 256; c[y0 + top:y0 + 256, x:x + w] = np.array(col) * rng.uniform(.6, 1.1); e = np.abs(np.linspace(-1, 1, w)); h[y0 + top:y0 + 256, x:x + w] = 1 - e ** 4 * .8; c[y0 + top:y0 + 256, x:x + w] *= (1 - .5 * e ** 6)[None, :, None]
            if w > 26: im = Image.new('RGB', (110, 20), (178, 168, 138)); ImageDraw.Draw(im).text((4, 2), f'№{rng.integers(100, 999)}-{rng.integers(61, 89)}', (40, 34, 30), font=f); a = np.asarray(im.rotate(90, expand=True)) / 255.; c[y0 + 110:y0 + 220, x + w // 2 - 10:x + w // 2 + 10] = a
            x += w
    c *= (.7 + .5 * t.f(6, 6, 5, 4))[..., None]; save(out, 'paper', c, h, .88, 3.)
def ceramic(out):
    t = T(512); a = t.f(4, 4, 6, 1, .1); d = ss(.45, .75, a); c = lerp(C(.66, .66, .61), C(.34, .26, .16), d * .75); save(out, 'ceramic', c, a * .2, .12 + .5 * d, 1.)
def card(out):
    t = T(512); a = t.f(5, 5, 5, 1); fl = np.sin(t.x * 2 * np.pi * 60) * .5 + .5; c = lerp(C(.25, .17, .09), C(.38, .27, .16), a) * (.93 + .07 * fl)[..., None]; save(out, 'card', c, fl * .1 + a * .4, .92, 2.)
def curtain(out):
    t = T(1024); f = np.sin(t.x * 2 * np.pi * 9 + t.f(3, 1, 3, 2) * 4) * .5 + .5; c = C(.30, .015, .018) * (.35 + .8 * f)[..., None] * (.7 + .5 * t.f(8, 8, 5, 3))[..., None]; save(out, 'curtain', c, f * 6 + t.f(150, 150, 2, 5) * .2, .85, 5.)


# ---------------- наклейки ----------------
def decal(out, name, a, h=None, seed=1, dry=.0, px=None):
    a = np.clip(a, 0, 1); n = a.shape[0]; t = T(*a.shape); th = ss(.4, 1, a); c = lerp(C(.25, .006, .008), C(.085, .004, .005), th * (.6 + .5 * t.f(6, 6, 4, seed))); 
    if dry: c = lerp(c, C(.13, .022, .014), dry)
    Image.fromarray(np.concatenate([to8(c), to8(a)[..., None]], -1)).save(f'{out}/d_{name}.png'); hh = np.asarray(Image.fromarray(to8(ss(.3, .9, a))).filter(ImageFilter.GaussianBlur(4))) / 255.; Image.fromarray(nrm(hh * 2 + t.f(8, 8, 4, seed) * .5, 4)).save(f'{out}/d_{name}_n.jpg', quality=88)
def decals(out):
    rng = np.random.default_rng(5); n = 768
    def spl(seed, big, k, ang=None, sp=1.):
        rng = np.random.default_rng(seed); t = T(n); u, v = t.x * 2 - 1, t.y * 2 - 1; w = (t.f(5, 5, 5, seed) - .5) * .28; w2 = (t.f(20, 20, 3, seed + 4) - .5) * .05; a = 1 - ss(big * .92, big, np.hypot(u, v) + w + w2)
        for i in range(k):
            th = rng.uniform(0, 2 * np.pi) if ang is None else rng.normal(ang, sp); d = big * .7 + abs(rng.normal(0, .30)); r = rng.uniform(.006, .05) * (1.25 - d) ; el = 1 + d * rng.uniform(.5, 5); c, s = np.cos(th), np.sin(th); du, dv = u - c * d, v - s * d; p, q = du * c + dv * s, -du * s + dv * c; a = np.maximum(a, 1 - ss(.8, 1, np.hypot(p / (r * el), q / r) + w2 * 3))
            if rng.random() < .25: L = d; q2 = np.abs(-u * s + v * c) / (r * .35 * np.clip((u * c + v * s) / L, .01, 1)); p2 = u * c + v * s; a = np.maximum(a, (1 - ss(.7, 1, q2)) * (p2 > 0) * (p2 < L))
        return a * (np.maximum(np.abs(u), np.abs(v)) < .99)
    for i in range(4): decal(out, f'splat{i + 1}', spl(11 + i, (.30, .16, .38, .08)[i], (90, 130, 60, 160)[i]), seed=i)
    t = T(n); u, v = t.x * 2 - 1, t.y * 2 - 1; decal(out, 'pool', 1 - ss(.70, .78, np.hypot(u, v) + (t.f(4, 4, 4, 3) - .5) * .55), seed=8)
    # настенный удар с потёками
    a = spl(31, .24, 120); rr = np.random.default_rng(6)
    for i in range(26): x0 = rr.normal(0, .22); w = rr.uniform(.006, .016); y0 = rr.uniform(-.15, .1); L = rr.uniform(.15, .8); yy = (v - y0) / L; a = np.maximum(a, (1 - ss(.75, 1, np.abs(u - x0 - .01 * np.sin(v * 9 + i)) / (w * (1 - .4 * yy)))) * (yy > 0) * (yy < 1)); a = np.maximum(a, 1 - ss(.8, 1, np.hypot(u - x0 - .01 * np.sin((y0 + L) * 9 + i), (v - y0 - L) * .7) / (w * 1.35)))
    decal(out, 'wall', a * (np.abs(v) < .99), seed=9)
    # волочение
    t = T(512, 1536); x = t.y * 2 - 1; fb = t.f(3, 60, 4, 7); s1 = t.f(2, 5, 4, 8); a = (1 - ss(.55, .8, np.abs(x) + (s1 - .5) * .5)) * ss(.30, .52, fb + .15 * np.exp(-(x / .3) ** 2)) * ss(0, .05, t.x) * (1 - ss(.86, 1, t.x)); decal(out, 'drag', a, seed=10, dry=.35)
    # след ботинка и ладонь
    im = Image.new('L', (256, 640), 0); d = ImageDraw.Draw(im); d.ellipse((38, 20, 218, 350), fill=255); d.polygon([(60, 230), (196, 230), (180, 470), (76, 470)], fill=255); d.ellipse((62, 420, 194, 625), fill=255); d.rectangle((0, 385, 256, 420), fill=0)
    for y in range(40, 620, 34): d.line((20, y, 236, y + 14), 0, 9)
    t = T(640, 256); decal(out, 'foot', np.asarray(im.filter(ImageFilter.GaussianBlur(2))) / 255. * ss(.30, .46, t.f(4, 10, 5, 2)), dry=.3)
    im = Image.new('L', (512, 640), 0); d = ImageDraw.Draw(im); d.rounded_rectangle((150, 300, 380, 540), 90, fill=255)
    for x0, y0, x1, y1, w in ((185, 330, 150, 110, 50), (240, 320, 228, 50, 54), (298, 320, 312, 70, 52), (350, 340, 390, 150, 44), (175, 460, 60, 330, 56)): d.line((x0, y0, x1, y1), 255, w); d.ellipse((x1 - w / 2, y1 - w / 2, x1 + w / 2, y1 + w / 2), fill=255)
    a = np.asarray(im.filter(ImageFilter.GaussianBlur(5))) / 255.; t = T(640, 512); sm = np.maximum(a, np.roll(a, 40, 0) * .55 * (t.y > .5)); decal(out, 'hand', sm * ss(.25, .5, t.f(5, 5, 5, 3) + .1), dry=.25)
    # надписи кровью
    F = '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'
    for k, txt in (('w_efir', 'НЕ СМОТРИ\nВ ЭФИР'), ('w_live', 'МЫ В ЭФИРЕ'), ('w_vera', 'ВЕРЫ НЕТ'), ('w_run', 'ОН СЛЫШИТ\nШАГИ')):
        im = Image.new('L', (1024, 512), 0); d = ImageDraw.Draw(im); rr = np.random.default_rng(len(txt)); ls = txt.split('\n'); sz = 190 if len(ls) > 1 else 150; f = ImageFont.truetype(F, min(sz, int(900 / max(len(l) for l in ls) * 1.18)))
        for i, l in enumerate(ls):
            x = (1024 - d.textlength(l, font=f)) / 2
            for ch in l: g = Image.new('L', (300, 300), 0); ImageDraw.Draw(g).text((60, 20), ch, 255, font=f); g = g.rotate(rr.uniform(-9, 9), center=(150, 150)); im.paste(255, (int(x) - 60, int(40 + i * 220 + (110 if len(ls) == 1 else 0) + rr.uniform(-14, 14)) - 20), g); x += d.textlength(ch, font=f)
        t = T(512, 1024); a = np.asarray(im.filter(ImageFilter.GaussianBlur(3))) / 255.; wx = ((t.f(12, 8, 4, 3) - .5) * 22).astype(int); yy, xx = np.mgrid[0:512, 0:1024]; a = a[np.clip(yy + wx, 0, 511), np.clip(xx + wx, 0, 1023)]; m = a.copy(); dk = t.f(120, 1, 2, 9)[0] > .74
        for s in range(1, 110): m = np.maximum(m, np.roll(a, s, 0) * (np.arange(1024) >= 0) * dk * (1 - s / 110) ** .5 * (yy >= s))
        decal(out, k, m * ss(.22, .45, t.f(30, 10, 4, 5) + .12), dry=.3)
    print('decals')
def posters(out):
    F = '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'; F2 = '/usr/share/fonts/truetype/dejavu/DejaVuSerif.ttf'
    def P(name, bg, fg, items, w=512, h=720, draw=None):
        im = Image.new('RGB', (w, h), bg); d = ImageDraw.Draw(im)
        if draw: draw(d)
        for y, s, txt in items:
            f = ImageFont.truetype(F if s > 24 else F2, s); mx = max(d.textlength(l, font=f) for l in txt.split('\n'))
            if mx > w * .9: f = ImageFont.truetype(F if s > 24 else F2, int(s * w * .9 / mx)); y += s * (1 - w * .9 / mx) / 2
            d.multiline_text((w / 2, y), txt, fg, font=f, anchor='ma', align='center', spacing=8)
        t = T(h, w); a = np.asarray(im) / 255. * (.62 + .45 * t.f(3, 4, 6, len(name)))[..., None]; st = ss(.5, .72, t.f(3, 3, 5, 5, .1)); a = a * lerp(C(1, 1, 1), C(.62, .46, .27), st * .8); fold = np.minimum(np.abs(t.x - .5) * w, np.abs(t.y - .5) * h); a = a * (1 - .25 * np.exp(-(fold / 1.6) ** 2))[..., None]; Image.fromarray(to8(a)).save(f'{out}/p_{name}.jpg', quality=90)
    def eye(d): d.ellipse((96, 220, 416, 420), fill=(226, 214, 180)); d.ellipse((186, 250, 326, 390), fill=(120, 22, 18)); d.ellipse((226, 290, 286, 350), fill=(10, 8, 8)); [d.line((256 + 190 * np.cos(a), 320 + 130 * np.sin(a), 256 + 240 * np.cos(a), 320 + 190 * np.sin(a)), (226, 214, 180), 8) for a in np.linspace(0, 2 * np.pi, 16, endpoint=False)]
    P('efir', (112, 24, 18), (232, 220, 188), [(48, 74, 'ЭФИР'), (140, 26, 'КАЖДУЮ НОЧЬ В 04:44'), (500, 34, 'ВАС УЖЕ\nСМОТРЯТ'), (640, 20, 'студия санатория «Заря-6»')], draw=eye)
    def cross(d): d.rectangle((216, 170, 296, 410), fill=(150, 30, 24)); d.rectangle((136, 250, 376, 330), fill=(150, 30, 24))
    P('hygiene', (196, 190, 160), (28, 52, 44), [(44, 44, 'ЧИСТЫЕ РУКИ'), (100, 26, 'ЧИСТАЯ СОВЕСТЬ'), (470, 24, 'Мойте инструмент\nпосле каждого пациента'), (600, 18, 'Памятка персоналу. Отделение № 6')], draw=cross)
    def tv(d): d.rounded_rectangle((116, 200, 396, 410), 26, fill=(40, 34, 30)); d.rounded_rectangle((140, 222, 340, 388), 34, fill=(150, 176, 168)); d.arc((180, 250, 300, 370), 20, 160, (20, 20, 20), 8); d.ellipse((196, 270, 216, 300), fill=(20, 20, 20)); d.ellipse((264, 270, 284, 300), fill=(20, 20, 20)); d.line((256, 200, 190, 130), (40, 34, 30), 7); d.line((256, 200, 322, 130), (40, 34, 30), 7)
    P('smile', (28, 60, 66), (230, 216, 170), [(40, 42, 'УЛЫБАЙТЕСЬ!'), (460, 30, 'РЕЖИССЁР\nЛЮБИТ СВОИХ ГЕРОЕВ'), (610, 20, 'не убегайте из кадра')], draw=tv)
    P('missing', (205, 200, 184), (24, 22, 22), [(36, 48, 'ПРОПАЛ'), (96, 24, 'ДАНИЛ ВЕТРОВ, 19 ЛЕТ'), (520, 22, 'Последний раз выходил на связь\nс радиовышки санатория «Заря-6».\nСерая куртка, шрам на брови.'), (650, 22, 'Марк, если найдёшь это — уходи.')], draw=lambda d: (d.rectangle((146, 150, 366, 490), fill=(70, 66, 62)), d.ellipse((196, 200, 316, 350), fill=(160, 140, 122)), d.pieslice((190, 186, 322, 320), 180, 360, fill=(36, 28, 24)), d.pieslice((156, 370, 356, 620), 180, 360, fill=(100, 100, 100)), d.rectangle((146, 490, 366, 640), fill=(205, 200, 184)), d.line((210, 262, 246, 258), (30, 22, 20), 6), d.line((268, 258, 302, 262), (30, 22, 20), 6), d.line((252, 262, 252, 300), (120, 100, 86), 5), d.line((234, 324, 278, 324), (90, 50, 46), 5)))
    for n, bg, txt in (('s_morg', (30, 52, 46), 'МОРГ'), ('s_wash', (30, 52, 46), 'САНПРОПУСКНИК'), ('s_oper', (30, 52, 46), 'ОПЕРАЦИОННАЯ'), ('s_arch', (30, 52, 46), 'АРХИВ'), ('s_efir', (96, 14, 12), 'ТИХО! ИДЁТ ЭФИР'), ('s_exit', (20, 84, 44), 'ВЫХОД'), ('s_lift', (30, 52, 46), 'ЛИФТ')): P(n, bg, (226, 222, 204), [(34, 52 if len(txt) < 14 else 46, txt)], 512, 128)
    print('posters')


def gore(out):
    import gore_tex; a, b, c = gore_tex.gore_atlas(); [Image.fromarray(x).save(f'{out}/gore_{k}.jpg', quality=90) for x, k in ((a, 'c'), (b, 'n'), (c, 'r'))]


def water(out):
    n = 512; t = T(n); u, v = t.x * 2 - 1, t.y * 2 - 1; a = 1 - ss(.55, .72, np.hypot(u, v) * .8 + (t.f(3, 3, 5, 21) - .5) * 1.1); a *= np.maximum(np.abs(u), np.abs(v)) < .98; c = lerp(C(.030, .034, .030), C(.012, .014, .013), a)
    Image.fromarray(np.concatenate([to8(c), to8(a * .86)[..., None]], -1)).save(f'{out}/d_water.png'); Image.fromarray(nrm(t.f(5, 5, 3, 8) * .10 + a * .12, 2)).save(f'{out}/d_water_n.jpg', quality=88)


ALL = [water, gore, wall_hosp, wall_tile, wall_conc, floor_tile, floor_white, floor_conc, ceil, m_white, m_green, m_grey, m_red, rust, steel, wood, fabric, sheet, rubber, paper, ceramic, card, curtain, decals, posters]
if __name__ == '__main__':
    out = sys.argv[1]; os.makedirs(out, exist_ok=True)
    for f in ALL:
        if len(sys.argv) < 3 or f.__name__ in sys.argv[2:]: f(out)
