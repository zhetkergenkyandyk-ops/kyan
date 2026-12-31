"""Исходные модели (опорные точки, z и y в долях размаха исходника) и рецепты видов.

Точка тела — (z, y); eye — (x или None, y, z, радиус, направление взгляда); head — изгибы головы (z, y, градусы, мягкость).
"""
import numpy as np

from birdgen import lin, rgb, st
from species import SPECIES

# как получены npz: файл → параметры source.py
PREP = dict(falcon="peregrine_falcon.blend pitch=-20 target=16000", owl="OWL.blend fwd=+y target=13000", eagle="EAGLE_2.OBJ target=24000", eagle2="562526b4 fwd=+y pitch=-62 target=20000", eagle3="684b0add fwd=+y target=18000",
            snowy="745c1055 t=.3 pitch=-22 sub=1 target=24000", crow="d5a9b0df t=.95 sub=1 target=16000", gull="dc42ffc8 fwd=-x t=.3 sub=1 target=18000", gull2="f3fa166f pitch=-22 target=18000", toucan="eb77223e t=.3 target=18000", macaw="0bb61160 t=.3 sub=2 target=20000",
            stork="224ec84e fwd=+y t=.3 sub=1 target=26000", hummer="db761226 fwd=-x pitch=-48 target=14000", finch="a2a614da t=.15 pitch=-12 sub=1 target=14000", puffin="65084cd5 fwd=-x pitch=-52 target=9000", king="9dcdf52f fwd=-x pitch=-58 target=12000")

SRC = dict(
    falcon=dict(tw=(.10, .45), tip=(-.452, -.40), face=(-.422, -.372), nape=(-.325, -.355), neck=(-.25, -.385), body=(-.08, -.39), tail=(.11, -.37), end=(.445, -.40), xs=.082, ys=-.30, zs=-.12, hip=(.10, -.405),
                legs=lambda x, y, z: (z > .085) & (y < -.412) & (z < .24), eye=(None, -.356, -.393, .0135)),
    owl=dict(tip=(-.213, .034), face=(-.198, .055), nape=(-.125, .07), neck=(-.09, .055), body=(-.03, .04), tail=(.11, .055), end=(.215, .038), xs=.064, ys=.105, zs=-.05, hip=(.05, .03), legback=70, poly=2,
             legs=lambda x, y, z: (y < .0) & (z > .02) & (y < .055 - (z - .03) * .4), eye=(.0255, .0655, -.186, .0088, (.28, .02, -1)), beakbox=(.0085, .054)),
    eagle=dict(tw=(.032, .4), tip=(-.17, -.035), face=(-.147, -.022), nape=(-.115, -.018), neck=(-.09, -.02), body=(-.02, -.025), tail=(.04, -.02), end=(.17, -.035), xs=.036, ys=.0, zs=-.04, hip=(.02, -.05), legback=58,
               legs=lambda x, y, z: (y < -.056) & (z > -.0), eye=(None, -.012, -.133, .0046)),
    eagle2=dict(tip=(-.181, -.025), face=(-.176, .004), nape=(-.135, .042), neck=(-.105, .035), body=(-.01, .03), tail=(.085, .05), end=(.187, .06), xs=.046, ys=.058, zs=-.05, hip=(.075, -.01), head=[(-.125, .045, 42, .03)],
                legs=lambda x, y, z: (y < -.018) & (z > .078), eye=(None, .0165, -.171, .0052)),
    eagle3=dict(tip=(-.16, .048), face=(-.137, .052), nape=(-.108, .055), neck=(-.08, .05), body=(-.02, .045), tail=(.065, .058), end=(.172, .06), xs=.036, ys=.069, zs=-.03, hip=(.05, .03), legback=60, poly=2,
                legs=lambda x, y, z: (y < .022) & (z > .028), jaw=(lambda x, y, z: (z < -.1235) & (y < .0440), 15, (-.118, .044)), eye=(None, .058, -.133, .0040)),
    snowy=dict(tip=(-.206, .02), face=(-.200, .05), nape=(-.13, .09), neck=(-.09, .065), body=(-.02, .025), tail=(.10, .06), end=(.222, .065), xs=.078, ys=.10, zs=-.04, hip=(.06, -.02), legback=62,
               legs=lambda x, y, z: (y < -.056) & (z > .045), eye=(.036, .060, -.199, .017, (.55, .0, -1)), beakbox=(.013, .041)),
    crow=dict(tw=(.035, .5), tip=(-.263, -.04), face=(-.236, -.026), nape=(-.17, -.02), neck=(-.13, -.045), body=(-.03, -.09), tail=(.108, -.088), end=(.262, -.118), xs=.054, ys=-.025, zs=-.05, hip=(.04, -.14), pitch=-12, legback=45,
              legs=lambda x, y, z: (y < -.161) | (z > .047) & (y < -.137) | (np.abs(x) > .03) & (y < -.15) & (z > .0), eye=(None, -.0165, -.1905, .0056)),
    gull=dict(tip=(-.249, -.01), face=(-.205, .004), nape=(-.165, .018), neck=(-.13, .02), body=(-.01, .02), tail=(.11, .03), end=(.248, .02), xs=.052, ys=.052, zs=-.04, poly=6, eye=(None, .0175, -.2005, .0055)),
    gull2=dict(tip=(-.217, -.15), face=(-.199, -.122), nape=(-.155, -.09), neck=(-.125, -.09), body=(-.0, -.10), tail=(.094, -.105), end=(.212, -.137), xs=.042, ys=-.05, zs=-.04, hip=(.035, -.138), legback=35, head=[(-.15, -.1, 34, .02)],
               legs=lambda x, y, z: (y < -.152) & (z > .02) & (z < .17) | (z > .058) & (y < -.137) & (z < .16), eye=(None, -.0965, -.185, .0052)),
    toucan=dict(tip=(-.455, -.15), face=(-.343, -.02), nape=(-.25, -.02), neck=(-.18, -.035), body=(-.06, -.045), tail=(.122, -.04), end=(.455, -.01), xs=.055, ys=.008, zs=-.08, curve=[(.055, .008), (.10, .010), (.140, .014), (.150, .026), (.128, .050), (.108, .072), (.118, .096), (.2, .125), (.4, .185), (.5, .20)], hip=(.02, -.09), legback=55, head=[(-.335, -.02, 16, .02)],
                legs=lambda x, y, z: (y < -.112) & (z > -.1) & (z < .06), eye=(None, -.008, -.312, .012)),
    macaw=dict(tip=(-.395, .135), face=(-.345, .155), nape=(-.27, .165), neck=(-.21, .145), body=(-.10, .11), tail=(.13, .065), end=(.39, -.115), xs=.064, ys=.172, zs=-.16, hip=(-.06, .055), pitch=-13, bend_tail=[(.15, .05, -24, .03)], legback=60,
               legs=lambda x, y, z: (y < .035) & (z > -.10) & (z < .03), eye=(None, .158, -.325, .0088)),
    stork=dict(tip=(-.425, -.078), face=(-.27, .012), nape=(-.235, .028), neck=(-.09, .02), body=(.05, .03), tail=(.18, .02), end=(.262, .025), xs=.05, ys=.074, zs=.02, hip=(.165, .0), head=[(-.25, .02, 24, .02)],
               legs=lambda x, y, z: (z > .163) & (y < .012), kill=lambda x, y, z: (z < -.28) & (y < -.045), eye=(None, .036, -.285, .0062)),
    hummer=dict(tip=(-1.33, -.84), face=(-.89, -.47), nape=(-.62, -.40), neck=(-.42, -.42), body=(-.05, -.5), tail=(.30, -.44), end=(1.23, -.65), xs=.175, ys=-.29, zs=-.2, hip=(.05, -.67), head=[(-.62, -.42, 34, .1)], bend_tail=[(.35, -.45, -10, .1)],
                tw=(.15, .35), legs=lambda x, y, z: (y < -.665) & (z > .02) & (z < .35), eye=(None, -.415, -.83, .034)),
    finch=dict(tip=(-.337, -.12), face=(-.300, -.095), nape=(-.20, -.07), neck=(-.165, -.1), body=(-.04, -.13), tail=(.11, -.10), end=(.34, -.07), xs=.088, ys=-.085, zs=-.09, hip=(.10, -.15), legback=10,
               legs=lambda x, y, z: (z > .1) & (y < -.142), eye=(None, -.072, -.275, .0095), beakbox=(.0215, -.0785)),
    puffin=dict(tip=(-.79, -.25), face=(-.83, .07), nape=(-.60, .45), neck=(-.42, .28), body=(.1, .1), tail=(.62, .45), end=(.77, .62), xs=.40, ys=.42, zs=.0, hip=(.68, .2), nowing=True, head=[(-.55, .38, 74, .12)], bend_tail=[(.62, .45, 25, .06)],
                legs=lambda x, y, z: (z > .66) & (y < .28), eye=(None, .345, -.856, .048)),
    king=dict(tip=(-1.0, -.55), face=(-1.01, .18), nape=(-.80, .55), neck=(-.62, .35), body=(-.1, .35), tail=(.5, .55), end=(1.0, .33), xs=.40, ys=.62, zs=.0, nowing=True, head=[(-.72, .45, 76, .14)], bend_tail=[(.5, .55, -22, .1)],
              kill=lambda x, y, z: (y < -.12) & (z > -.6) | (z > .3) & (y < .3), eye=(None, .335, -1.035, .075)),
)


# ---------------------------------------------------------------- окраска, которой нет в species.py
def owl_face(disc, rim, rad, heart=False):
    """Лицевой диск: лучи перьев вокруг глаз и тёмный ободок."""
    def f(q, c, det, B):
        e = B.L["eye"]; k = B.eye_r / .0088; x, y = np.abs(q["x"]), q["y"]; dx, dy = x - e[0] * (.92 if not heart else .75), y - e[1] + (.004 * k if heart else 0); r = np.hypot(dx * (1. if not heart else .95), dy * (1.05 if dy.ndim and not heart else .82)) / (rad * k)
        an = np.arctan2(dy, dx); front = st(2.25, 2.5, q["s"]) * st(-.05, -.35, B.nrm[:, 2]); ray = .84 + .16 * np.sin(an * 46 + 2 * np.sin(an * 13)) * st(.2, .7, r); m = front * st(1.06, .97, r); rm = front * st(.86, .95, r) * st(1.16, 1.04, r); bk = st(2.97, 3.0, q["s"])
        dk = np.exp(-((r - .33) / .16) ** 2) * (.55 if not heart else .30); col = lin(rgb(disc)) * (ray * (1 - dk))[:, None]; br = front * np.exp(-((x - .0065 * k - .42 * np.maximum(dy, 0)) / (.0045 * k)) ** 2) * st(-.006 * k, .010 * k, dy) * st(.040 * k, .022 * k, dy) * (0 if heart else .85)
        for w, v in ((m * (1 - bk), col), (rm * .85 * (1 - bk), lin(rgb(rim))), (br * (1 - bk), lin(rgb("#efe6d2")))):
            c = c * (1 - w[:, None]) + v * w[:, None]
        return c
    return f


def c_eowl(s, a, n):
    c = np.where((a > .52)[..., None], rgb("#c49a63"), rgb("#8d683e")) * (1 - .45 * st(.35, .85, n))[..., None]; th = st(1.45, 1.7, s) * st(2.3, 2.05, s) * st(.72, .82, a); return c * (1 - th[..., None]) + rgb("#f0e8d8") * th[..., None]


def c_bowl(s, a, n):
    top = rgb("#c79a5e") * (1 - .30 * st(.45, .8, n))[..., None] + (rgb("#9d948a") - rgb("#c79a5e")) * (.75 * st(.5, .72, n))[..., None]; k = st(.46, .58, a + (n - .5) * .05); return top * (1 - k[..., None]) + rgb("#f7f2e8") * k[..., None]


def c_flam(s, a, n):
    return rgb("#f4958c") * (.94 + .10 * n)[..., None]


belly = lambda s, a, r: st(.42, .6, a) * (r < 0)
upper = lambda s, a, r: np.where(r >= 0, 1., st(.62, .48, a))

# ---------------------------------------------------------------- рецепты
B_ = {}


def bird(id, base, **k):
    B_[id] = dict(base=base, **k)


bird("peregrine", "falcon", keep=.93, feathers=.25, relief=.8, tint=(1.12, 1.14, 1.2), bump=.8, eye_r=.0088, eye_in=.5)
bird("golden_eagle", "eagle3", keep=.25, detail=.9, feathers=.55, body=1.05, chord=1.1, legfeather=.45, tint=(1.6, 1.35, 1.1), edge=("#b98a55", .5, .16))
bird("bald_eagle", "eagle2", detail=.35, feathers=.9, chord=1.05, edge=("#7d6350", .55, .15, lambda s, a, r: np.where(s > .9, 0., 1.)))
bird("osprey", "eagle3", detail=.8, feathers=.7, body=.95, chord=.92, tail=.95, edge=("#a08a74", .5, .14, upper))
bird("harpy", "eagle", detail=0, body=1.25, chord=1.22, tail=1.15, legfeather=.35, graft=("extras",), edge=("#6f757c", .5, .14))
bird("condor", "eagle", detail=0, feathers=.9, chord=1.25, graft=("extras",), graft_neck=.62, beakd=.9, edge=("#3a3d45", .6, .14))
bird("argentavis", "eagle3", detail=.9, feathers=.8, chord=1.12, size=1024, edge=("#9a7a5c", .6, .15))
bird("eagle_owl", "owl", detail=0, feathers=1., body=1.08, chord=1.12, scale=1.05, scalek=.8, graft=("extras",), post=owl_face("#b88f5a", "#2a1c11", .0235), spec=dict(col=c_eowl, face=None, crest={**SPECIES["eagle_owl"]["crest"], "c": "#8a623a", "n": 12, "l": 8., "wd": 2.2, "fan": .35}),
     streak=("#24170d", 1., .24), bars=("#4a321c", .42, 3.2), edge=("#d9b680", .45, .14))
bird("barn_owl", "owl", detail=0, feathers=.9, body=.95, scalek=.6, post=owl_face("#faf5ec", "#b07c46", .0285, True), spec=dict(col=c_bowl, wing={**SPECIES["barn_owl"]["wing"], "lesser": "#b98f5b", "covm_c": "#a8967c", "covg_c": "#c29a66"}),
     dot=("#2c2622", .9, .32), bars=("#8d8478", .35, 2.6, upper))
bird("snowy_owl", "snowy", keep=.88, feathers=.8, body=.92, chord=1.12, eyes=False, tint=(1.12, 1.12, 1.12))
bird("raven", "crow", detail=.8, feathers=.9, chord=1.02, scalek=.8)
bird("magpie", "crow", detail=.6, feathers=.9, tail=1.75, tailw=.72)
bird("peacock", "crow", detail=.5, body=1.12, chord=1.05, neck=1.5, head=.85, scalek=.8, graft=("extras",), graft_big=True)
bird("lyrebird", "crow", detail=.7, body=1.1, chord=.95, graft=("extras",), spec=dict(train={**SPECIES["lyrebird"]["train"], "fan": .24, "n": 9, "up": .10}), edge=("#8d6c50", .4, .15))
bird("swift", "falcon", detail=.8, feathers=.6, body=.78, chord=.72, sweep=.12, beak=.5, head=1.05)
bird("woodpecker", "finch", detail=.45, feathers=.9, body=.95, beak=1.9, size=1024)
bird("sparrow", "finch", detail=.5, feathers=.9, size=1024, streak=("#2f2116", .9, .30, lambda s, a, r: st(.45, .3, a) * (s < 1.6)))
bird("starling", "finch", detail=.45, feathers=.9, beak=1.4, tail=.8, size=1024, dot=("#d9c9a4", .95, .26))
bird("jay", "finch", detail=.4, feathers=.9, beak=1.2, tail=1.15, size=1024)
bird("scarlet_macaw", "macaw", keep=.80, tail=1.15, tailw=1.2)
bird("toco_toucan", "toucan", wings="crow", join=dict(length=.86, root=.42), keep=lambda q: .9 * st(.5, .8, q["s"]) * (1 - q["w"]), detail=.8, feathers=.9, keepbeak=True, tint=(1.35, 1.35, 1.35), tail=.62, eyes=False)
bird("hummingbird", "hummer", detail=.9, feathers=.6, tail=.36, unfork=.45, tailw=.9, size=1024)
bird("kingfisher", "king", wings="finch", join=dict(length=.60, up=-.01), keep=lambda q: .95 * (1 - q["w"]), detail=.6, size=1024, eyes=False, nobeak=True)
bird("puffin", "puffin", wings="gull", join=dict(length=.50, up=-.01, chord=.9), keep=lambda q: .97 * (1 - q["w"]), detail=.4, size=1024, eyes=False, nobeak=True)
bird("albatross", "gull", detail=.5, feathers=.6, body=.72, chord=.62)
bird("pelican", "gull2", detail=.9, feathers=.5, body=.9, chord=1.05, graft=("build_beak",), cutbeak=True)
bird("mute_swan", "stork", wings="gull2", join=dict(length=.60, root=.55), detail=.45, feathers=.6, scalek=.35, neckw=1.0, neck=1.45, head=.74, beak=.55, beakd=.8, leglen=.4, graft=("extras",))
bird("flamingo", "stork", detail=.35, feathers=.7, scalek=.35, body=.95, neckw=.62, neck=1.45, head=.62, beak=.66, beakbend=58, beakd=1.15, beakw=1.35, leglen=1.15)
bird("red_crane", "stork", detail=.35, feathers=.7, scalek=.35, body=.95, neckw=.85, neck=1.2, head=.72, beak=.95, beakw=.8, beakd=.8)
