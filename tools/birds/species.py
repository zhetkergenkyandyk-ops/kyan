"""25 настоящих видов: пропорции (см), окраска, приметы. s, a — см. birdgen.py."""
import numpy as np

from birdgen import fill, mix, rgb, st, vnoise


def solid(c):
    return lambda t, x: fill(t.shape, c)


def tipped(base, tip, at=.82, soft=.05):
    return lambda t, x: mix(fill(t.shape, base), st(at - soft, at + soft, t), rgb(tip))


def barred(base, bar, n=7, w=.45, tip=None, inner=True, edge=.12):
    """Поперечные полосы на пере (ястребиные, совы)."""
    def f(t, x):
        k = np.sin((t * n + np.abs(x) * .22) * 2 * np.pi) * .5 + .5
        m = st(1 - w - edge, 1 - w + edge, k)
        if inner:
            m = m * (.55 + .45 * st(-.6, .3, x))
        c = mix(fill(t.shape, base), m, rgb(bar))
        return mix(c, st(.9, .96, t), rgb(tip)) if tip else c
    return f


def beak(base, tip, at=.6, soft=.2, cere=None, ce=.16):
    def f(t, q):
        c = mix(fill(t.shape, base), st(at - soft, at + soft, t), rgb(tip))
        return mix(c, 1 - st(ce - .03, ce + .03, t), rgb(cere)) if cere else c
    return f


SPECIES = {}


def sp(id, **k):
    k["id"] = id
    SPECIES[id] = k


# ---------------------------------------------------------------- хищные
def c_peregrine(s, a, n):
    c = mix(fill(s.shape, "#4f5d6c"), st(.44, .54, a + n * .03), rgb("#e9e0cf"))
    bars = st(.2, .6, np.sin(s * 40 + n * 1.2)) * st(.52, .62, a) * (1 - st(.95, 1.15, s))
    c = mix(c, bars * .8, rgb("#3d3a3a"))
    cap = st(1.75, 1.95, s) * (1 - st(.42, .47, a))
    mal = st(2.35, 2.45, s) * (1 - st(2.75, 2.85, s)) * (1 - st(.66, .74, a))
    return mix(c, np.maximum(cap, mal), rgb("#20242c"))


sp("peregrine", span=102, body=(27, 11.5, 11), neck=(4, 8.2), head=(6.2, 5.6, 5.6), col=c_peregrine,
   beak=dict(l=2.6, d=2.3, w=1.9, hook=.85, arch=.5, c=beak("#7d8791", "#23262b", .5, .3, "#e8b52a", .3)), eye=dict(r=.78, c="#1c120b", ring="#e6b52c", lid=.24),
   wing=dict(type="pointed", chord=15.5, ns=12, prim=barred("#3e4753", "#8f8f8c", 9, .28), sec=barred("#4a5663", "#8d9296", 8, .25, "#a9a9a4"), covg_c="#56646f", covm_c="#5c6a77", lesser="#55626f", under="#d9d2c4", pw=.15),
   tail=dict(l=15, w=3.6, shape="square", c=barred("#5b6773", "#2c333c", 8, .4, "#cfcabb"), cov="#6b7884", ucov="#e6dfd2", fan=.26),
   leg=dict(l=5, r=.42, toe=5.2, c="#e3b22e", curl=.8, claw=.34), arm=(.17, .24, .17), flap=dict(amp=.62, bias=.10))


def c_golden(s, a, n):
    c = mix(fill(s.shape, "#4b3423"), st(-.2, .8, n), rgb("#5d4330"))
    return mix(c, st(1.05, 1.5, s + n * .2) * (1 - st(.45, .75, a)), rgb("#bd8743"))


sp("golden_eagle", span=215, body=(52, 22, 21), neck=(10, 14), head=(11, 9, 9), col=c_golden,
   beak=dict(l=6.2, d=4.6, w=3.4, hook=.9, arch=.45, c=beak("#5b5f63", "#15161a", .45, .25, "#e7b22c", .26)), eye=dict(r=1.1, c="#b9772a", ring="#7d5a1e", lid=.28),
   wing=dict(type="slotted", chord=39, ns=15, prim=tipped("#5b4634", "#221a15", .42, .14), sec=barred("#5d4735", "#33261d", 5, .35, "#2a1f18"), covg_c="#6c5139", covm_c="#7e6143", lesser="#6a4c33", under="#513a29", pw=.155),
   tail=dict(l=33, w=8, shape="round", c=barred("#6b5641", "#35291f", 5, .35, "#231a14"), cov="#6a4d36", ucov="#7d5c3d", fan=.42),
   leg=dict(l=9, r=1.05, toe=10, c="#e3ae2e", curl=.8, claw=.42, thigh=.24), flap=dict(amp=.55, bias=.13), crest=None)


def c_bald(s, a, n):
    c = mix(fill(s.shape, "#3a2a20"), st(-.1, .9, n), rgb("#4c392c"))
    return mix(c, st(1.12, 1.3, s + n * .13), rgb("#f3f0ea"))


sp("bald_eagle", span=210, body=(53, 23, 22), neck=(11, 14.5), head=(12.5, 9.6, 9.6), col=c_bald,
   beak=dict(l=7.6, d=5.4, w=3.8, hook=.85, arch=.5, c=beak("#f0b429", "#e6a51f", .8, .2)), eye=dict(r=1.12, c="#efd367", ring="#d9a32a", lid=.25),
   wing=dict(type="slotted", chord=41, ns=16, prim=tipped("#33271f", "#17120f", .5, .2), sec=solid("#392b21"), covg_c="#4a382b", covm_c="#543f30", lesser="#493629", under="#42321f", pw=.16),
   tail=dict(l=29, w=8, shape="wedge", c=solid("#f1eee8"), cov="#efece6", ucov="#f1eee8", fan=.5),
   leg=dict(l=9, r=1.1, toe=10.5, c="#eab42f", curl=.8, claw=.42, thigh=.24), flap=dict(amp=.52, bias=.10))


def c_osprey(s, a, n):
    c = mix(fill(s.shape, "#4b392c"), st(.40, .50, a + n * .04), rgb("#f2eee6"))
    c = mix(c, st(1.6, 1.9, s) * (1 - st(.0, .25, np.abs(a - .02))) * 0 + st(1.8, 2.0, s) * (1 - st(.43, .5, a)), rgb("#f2eee6"))
    c = mix(c, st(1.2, 1.4, s) * (1 - st(.08, .12, np.abs(a - .36))), rgb("#33261d"))
    return mix(c, st(.2, .7, n) * st(.7, .85, s) * (1 - st(1.0, 1.15, s)) * st(.5, .6, a) * .6, rgb("#8a6b4e"))


sp("osprey", span=165, body=(36, 15, 14), neck=(7, 9.5), head=(8.5, 6.8, 6.8), col=c_osprey,
   beak=dict(l=4.6, d=3, w=2.4, hook=1.1, arch=.5, c=beak("#2b2c30", "#111216", .5, .3, "#8496a4", .2)), eye=dict(r=.92, c="#f0c437", ring="#2a2019"),
   wing=dict(type="slotted", chord=26, ns=16, prim=tipped("#574536", "#211a15", .4, .12), sec=barred("#5b4a3b", "#cfc3b1", 6, .25, "#2a201a"), covg_c="#5a4636", covm_c="#564334", lesser="#4a382b", under="#efe9df", pw=.13),
   tail=dict(l=20, w=5.2, shape="square", c=barred("#7a6553", "#3a2c22", 7, .4, "#e5ddcf"), cov="#5a4636", ucov="#f1ece3", fan=.34),
   leg=dict(l=6, r=.75, toe=6.8, c="#a9b4ba", curl=.9, claw=.45, zygo=True, thigh=.2), arm=(.2, .28, .15), flap=dict(amp=.55, bias=.06, glide=.02))


def c_harpy(s, a, n):
    c = mix(fill(s.shape, "#33383f"), st(.42, .5, a + n * .03), rgb("#eeeae4"))
    c = mix(c, st(.82, .92, s) * (1 - st(1.35, 1.5, s)), rgb("#23262b"))
    return mix(c, st(1.4, 1.6, s + n * .06), rgb("#a7adb3"))


sp("harpy", span=200, body=(58, 25, 24), neck=(9, 15), head=(12.5, 11.5, 11), col=c_harpy,
   beak=dict(l=6.2, d=5.8, w=4, hook=.9, arch=.5, c=beak("#2e3136", "#101114", .5, .3, "#55595f", .2)), eye=dict(r=1.2, c="#a8763a", ring="#4c4e52"),
   wing=dict(type="round", chord=43, ns=15, prim=barred("#5d636a", "#23262b", 6, .5), sec=barred("#5a6067", "#25282d", 5, .5, "#8d9298"), covg_c="#494f57", covm_c="#434951", lesser="#393e46", under="#ddd8cf", pw=.17),
   tail=dict(l=40, w=8.5, shape="round", c=barred("#90959a", "#26292e", 3.5, .5, "#a7abaf"), cov="#3d434b", ucov="#e6e2da", fan=.34),
   leg=dict(l=11, r=1.5, toe=13, c="#dcae3a", curl=.8, claw=.55, thigh=.25), arm=(.2, .25, .16), flap=dict(amp=.58, bias=.10), crest=dict(n=10, l=12, wd=4.2, c="#6b7178", pair=True, el=1.0, s=2.25, bend=-.08))


def c_condor(s, a, n):
    c = mix(fill(s.shape, "#16171b"), st(0, 1, n), rgb("#23252b"))
    return mix(c, st(1.22, 1.3, s), rgb("#8d5f56") + (rgb("#5a4744") - rgb("#8d5f56")) * st(.3, .0, a)[..., None])


sp("condor", span=310, body=(74, 33, 31), neck=(18, 13), head=(15, 9, 10), col=c_condor, bare_head=True, ruff="#efece6", neck_rows=0,
   beak=dict(l=7.4, d=4.6, w=3.4, hook=.75, arch=.35, c=beak("#4a3f39", "#e6ddc8", .5, .15)), eye=dict(r=1.05, c="#a14c2c", ring="#6f4a43", s=2.5),
   wing=dict(type="slotted", chord=60, ns=20, prim=solid("#17181c"), sec=lambda t, x: mix(fill(t.shape, "#c9c7c2"), st(.86, .92, t), rgb("#1b1c20")), covg_c="#d5d2cc", covm_c="#26282d", lesser="#1b1c21", under="#1d1f24", pw=.15),
   tail=dict(l=34, w=9.5, shape="round", c=solid("#17181c"), cov="#1c1e22", fan=.4), leg=dict(l=11, r=1.1, toe=10, c="#8e8a84", curl=.5, claw=.22, strike=1.3, thigh=.2),
   crest=dict(n=3, l=6, wd=4.5, c="#7a4037", el=1.2, s=2.5, fan=.1, w=.1), arm=(.2, .27, .17), flap=dict(amp=.45, bias=.10, glide=.13))


# ---------------------------------------------------------------- совы
def c_eagleowl(s, a, n):
    base = mix(fill(s.shape, "#9b7446"), st(.45, .65, a), rgb("#c99c62"))
    streak = st(.25, .75, vnoise(a * 34, s * 5, 3) * .7 + n * .4 + .15)
    c = mix(base, streak * .9, rgb("#241910"))
    return mix(c, st(.80, .95, a) * st(1.7, 1.9, s), rgb("#ece4d4"))


sp("eagle_owl", span=170, body=(44, 25, 24), neck=(3, 21), head=(12, 19, 17), col=c_eagleowl, face="owl", disc=("#b18a59", "#2a1d13"), head_round=1.35, fluff=1.15, disc_r=.31, scale_dens=.85,
   beak=dict(l=4.6, d=4, w=2.8, hook=1., arch=.5, c=beak("#2e2a28", "#0f0e0e", .5, .3)), eye=dict(r=2.0, c="#f07a12", ring="#17110c", th=.78),
   wing=dict(type="round", chord=37, ns=14, prim=barred("#a9814f", "#2b1f15", 6, .5), sec=barred("#a37c4c", "#2e2117", 6, .5), covg_c="#8c6b43", covm_c="#6d5134", lesser="#654a30", under="#d0ab77", pw=.18),
   tail=dict(l=26, w=7.5, shape="round", c=barred("#a9814f", "#2b1f15", 6, .45), cov="#8f6d44", ucov="#cfa873", fan=.36),
   leg=dict(l=7, r=1.4, toe=7.5, c="#b9935e", curl=.8, claw=.45, thigh=.22), arm=(.19, .26, .17), flap=dict(amp=.6, bias=.10), crest=dict(n=8, l=9.5, wd=2.6, c="#2b1f15", pair=True, el=.95, s=2.5, bend=.06))


def c_barnowl(s, a, n):
    c = mix(fill(s.shape, "#d9a457"), st(.35, .9, n), rgb("#a7a39c"))
    dots = (vnoise(a * 46, s * 26, 9) > .66).astype(float) * (1 - st(.4, .5, a))
    c = mix(c, dots, rgb("#3a332c"))
    c = mix(c, st(.44, .56, a + n * .03), rgb("#f7f3ea"))
    return mix(c, (vnoise(a * 40, s * 22, 4) > .8) * st(.55, .6, a) * (1 - st(1.8, 2, s)) * .8, rgb("#6d5a41"))


sp("barn_owl", span=90, body=(21, 11, 10.5), neck=(1.6, 9.5), head=(6.4, 9.6, 9.2), col=c_barnowl, face="owl", disc=("#fbf7ef", "#c08a45"), head_round=1.35, fluff=1.1, disc_r=.38, scale_dens=.9,
   beak=dict(l=2.6, d=2, w=1.3, hook=.9, arch=.4, c=beak("#e9d9c2", "#d5bfa2", .6, .3)), eye=dict(r=.82, c="#17110e", ring="#c79a63", th=.72),
   wing=dict(type="round", chord=19, ns=13, prim=barred("#ddb06c", "#9c8764", 5, .3), sec=barred("#dcae69", "#9a8664", 5, .3), covg_c="#d8a862", covm_c="#c7a573", lesser="#cf9f5a", under="#fbf8f1", pw=.18),
   tail=dict(l=12, w=3.8, shape="square", c=barred("#e2bb7c", "#a48f6c", 5, .3), cov="#d8a65c", ucov="#fbf8f1", fan=.32), leg=dict(l=6, r=.5, toe=3.8, c="#d9c4ae", curl=.7, claw=.45, thigh=.16), arm=(.2, .28, .16), flap=dict(amp=.62, bias=.14))


def c_snowy(s, a, n):
    c = mix(fill(s.shape, "#f6f6f4"), st(.2, 1., n) * .3, rgb("#dcdfe2"))
    bars = st(.55, .8, np.sin(s * 46 + vnoise(a * 14, s * 3, 2) * 3)) * st(-.1, .4, vnoise(a * 20, s * 12, 7)) * (1 - st(1.6, 1.9, s)) * (1 - .6 * st(.5, .8, a))
    return mix(c, bars * .8, rgb("#4c4742"))


sp("snowy_owl", span=150, body=(41, 23, 22), neck=(2.6, 18), head=(11, 15.5, 14.5), col=c_snowy, face="owl", disc=("#ffffff", "#eceae6"), head_round=1.35, fluff=1.2, disc_r=.30, scale_dens=.85,
   beak=dict(l=3.6, d=3.2, w=2.2, hook=1., arch=.5, c=beak("#26262a", "#0d0d10", .5, .3)), eye=dict(r=1.5, c="#f7c81e", ring="#121113", th=.76),
   wing=dict(type="round", chord=33, ns=14, prim=barred("#f6f6f4", "#5d5751", 5, .22), sec=barred("#f7f7f5", "#6a645d", 5, .18), covg_c="#f3f3f1", covm_c="#eceded", lesser="#f3f4f4", under="#ffffff", pw=.17),
   tail=dict(l=22, w=6.8, shape="round", c=barred("#f6f6f4", "#6a635c", 4, .18), cov="#f4f4f2", ucov="#ffffff", fan=.36), leg=dict(l=6, r=1.5, toe=6, c="#efeeea", curl=.8, claw=.5, thigh=.23), arm=(.19, .26, .17), flap=dict(amp=.6, bias=.09))


# ---------------------------------------------------------------- врановые и лесные
def c_raven(s, a, n):
    return mix(fill(s.shape, "#13151c"), st(.0, .9, n) * (1 - .5 * a), rgb("#2a3350"))


sp("raven", span=130, body=(34, 15, 14.5), neck=(8, 11), head=(10, 8.2, 8.2), col=c_raven, gloss=.75, fluff=1.1,
   beak=dict(l=8, d=3.6, w=2.6, hook=.28, arch=.6, pow=2.2, c=beak("#1c1d21", "#0c0d10", .5, .3)), eye=dict(r=.75, c="#2a1a10", ring="#0c0c10"),
   wing=dict(type="slotted", chord=24, ns=13, prim=solid("#14161d"), sec=solid("#171a24"), covg_c="#1b2030", covm_c="#1a1f2e", lesser="#191d2a", under="#17181d", pw=.16),
   tail=dict(l=23, w=5.4, shape="wedge", c=solid("#14161e"), cov="#171a24", fan=.36), leg=dict(l=7, r=.55, toe=5.5, c="#1b1c1f", curl=.6, claw=.3), flap=dict(amp=.62, bias=.10))


def c_magpie(s, a, n):
    c = mix(fill(s.shape, "#11131a"), st(.2, 1, n), rgb("#1d2a44"))
    sc = (1 - st(.06, .12, np.abs(a - .30))) * st(.45, .55, s) * (1 - st(.95, 1.05, s))
    bel = st(.48, .54, a) * st(.12, .2, s) * (1 - st(.80, .88, s))
    return mix(c, np.maximum(sc, bel), rgb("#f6f5f0"))


sp("magpie", span=56, body=(15, 7.2, 6.8), neck=(2.6, 5), head=(5, 4.2, 4.1), col=c_magpie, gloss=.9,
   beak=dict(l=3.3, d=1.4, w=1.1, hook=.25, arch=.5, pow=2.1, c=beak("#191a1e", "#0b0b0e", .5, .3)), eye=dict(r=.42, c="#2c1b11", ring="#0d0d10"),
   wing=dict(type="round", chord=14.5, ns=11, prim=lambda t, x: mix(fill(t.shape, "#161b2a"), st(-.05, .1, x) * st(.18, .24, t) * (1 - st(.80, .86, t)), rgb("#f6f5f0")), sec=solid("#14407a"), covg_c="#17589a", covm_c="#1a4f7e", lesser="#141926", under="#1a1c22", pw=.21),
   tail=dict(l=25, w=2.9, shape="long", c=lambda t, x: mix(mix(fill(t.shape, "#0f5a4c"), st(.55, .8, t), rgb("#4a2a78")), st(.86, .95, t), rgb("#10131c")), cov="#12151f", fan=.24, n=12), leg=dict(l=4.6, r=.26, toe=3, c="#17181b", curl=.6, claw=.28), arm=(.17, .23, .18), flap=dict(amp=.75, bias=.12))


def c_wood(s, a, n):
    c = mix(fill(s.shape, "#14141a"), st(.42, .5, a + n * .02), rgb("#ece3d2"))
    c = mix(c, (1 - st(.05, .09, np.abs(a - .27))) * st(.35, .5, s) * (1 - st(.95, 1.02, s)), rgb("#f6f3ea"))
    c = mix(c, st(.5, .6, a) * (1 - st(.30, .40, s)), rgb("#d32a22"))
    c = mix(c, st(1.2, 1.5, s) * st(.28, .33, a) * (1 - st(.95, 1.05, a)), rgb("#f3efe4"))
    c = mix(c, (1 - st(.04, .07, np.abs(a - .52 + .04 * np.sin(s * 6)))) * st(1., 1.3, s) * (1 - st(2.95, 3, s)), rgb("#15151a"))
    return mix(c, st(1.85, 1.95, s) * (1 - st(2.18, 2.28, s)) * (1 - st(.22, .28, a)), rgb("#d5281f"))


sp("woodpecker", span=39, body=(12, 5.4, 5.2), neck=(2, 3.8), head=(4, 3.2, 3.3), col=c_wood,
   beak=dict(l=2.9, d=.85, w=.85, hook=0, arch=.1, pow=1.5, c=beak("#4b4d52", "#1d1e22", .5, .3)), eye=dict(r=.36, c="#5c1a14", ring="#111114"),
   wing=dict(type="round", chord=10.5, ns=10, prim=barred("#17171c", "#f2efe6", 6, .34), sec=barred("#17171c", "#f0ede4", 5, .34), covg_c="#17171c", covm_c="#17171c", lesser="#16161b", under="#d9d6cd", pw=.2),
   tail=dict(l=8.5, w=1.8, shape="wedge", tip="point", c=solid("#16161b"), co=barred("#16161b", "#f1eee5", 4, .4), cov="#16161b", ucov="#d32a22", fan=.26), leg=dict(l=2, r=.2, toe=1.9, c="#6a6d68", curl=.8, claw=.4, zygo=True), arm=(.16, .22, .18), flap=dict(amp=.8, bias=.12))


def c_lyre(s, a, n):
    c = mix(fill(s.shape, "#5d4a3a"), st(.4, .6, a), rgb("#8b7a68"))
    c = mix(c, st(.2, .9, n) * .5, rgb("#3f3127"))
    return mix(c, st(1.1, 1.4, s) * (1 - st(2.5, 2.8, s)) * st(.55, .7, a), rgb("#9a5230"))


sp("lyrebird", span=76, body=(27, 13, 13), neck=(8, 6.8), head=(6.6, 5, 5), col=c_lyre,
   beak=dict(l=3.6, d=1.3, w=1.2, hook=.2, arch=.3, c=beak("#33302e", "#18171a", .5, .3)), eye=dict(r=.6, c="#24160d", ring="#3a4c60", lid=.35),
   wing=dict(type="round", chord=19, ns=12, prim=solid("#6b4630"), sec=solid("#774c30"), covg_c="#7f5434", covm_c="#6f4c35", lesser="#604636", under="#7d6a59", pw=.22),
   tail=dict(l=24, w=3.6, shape="round", c=solid("#4b3a2e"), cov="#5a4636", fan=.4, n=8), leg=dict(l=10, r=.55, toe=6, c="#4d4a48", curl=.5, claw=.4),
   train=dict(n=14, l=52, w=6.5, fan=.44, rows=1, up=.18, bend=.10), spec=(lambda t, x: mix(fill(t.shape, "#8b7763"), st(.25, .8, t), rgb("#d3ccbf")), dict(tip="plume", seed=21, pale=.4)),
   lyre=dict(l=58, w=6.4), spec2=(lambda t, x: mix(mix(fill(t.shape, "#cfc8bb"), st(.1, .6, np.sin(t * 60)) * (x > 0), rgb("#9c4f27")), st(.86, .93, t), rgb("#1c1613")), dict(tip="strap", seed=22, fray=.6)),
   arm=(.16, .22, .17), flap=dict(amp=.75, bias=.14))


# ---------------------------------------------------------------- тропические
def c_macaw(s, a, n):
    c = mix(fill(s.shape, "#d4180f"), st(-.2, .8, n), rgb("#ee3a1c"))
    c = mix(c, (1 - st(.22, .34, s)) * (1 - st(.5, .6, a)), rgb("#3f9be0"))
    face = st(2.42, 2.5, s) * st(.26, .32, a) * (1 - st(.68, .76, a))
    return mix(c, face, rgb("#f7ece2"))


sp("scarlet_macaw", span=105, body=(29, 14, 13.5), neck=(4, 11), head=(9, 8.8, 9), col=c_macaw, head_round=1.3,
   beak=dict(l=6.4, d=7, w=4, hook=.95, arch=.4, up=.62, pow=1.5, tip=.1, low=.55, c=lambda t, q: mix(fill(t.shape, "#f0e4cf"), np.maximum(st(.6, .66, q), st(.72, .85, t)), rgb("#1a1717"))), eye=dict(r=.75, c="#f2e067", ring="#eadccd", s=2.55),
   wing=dict(type="round", chord=21, ns=12, prim=tipped("#1551b5", "#0c2c6d", .5, .3), sec=tipped("#1a63c9", "#0f3f94", .6, .3), covg_c="#2a7ad8", covm_c="#fbc41a", lesser="#d9190f", under="#cf2a18", pw=.19),
   tail=dict(l=52, w=4.2, shape="long", tip="point", c=tipped("#d01b12", "#2a63c2", .72, .16), co=tipped("#a32028", "#1f5fc4", .4, .2), cov="#59a9e6", ucov="#58a6e2", fan=.13, n=12), leg=dict(l=3.2, r=.8, toe=5, c="#3b3936", curl=.7, claw=.35, zygo=True), arm=(.18, .24, .18), flap=dict(amp=.62, bias=.06))


def c_toucan(s, a, n):
    c = mix(fill(s.shape, "#0f0f13"), st(.3, 1, n), rgb("#1f2028"))
    bib = st(1.1, 1.3, s) * (1 - st(2.75, 2.9, s)) * st(.42, .5, a)
    c = mix(c, bib, rgb("#fbf7ec"))
    c = mix(c, st(2.42, 2.48, s) * (1 - st(2.8, 2.86, s)) * st(.20, .24, a) * (1 - st(.42, .46, a)), rgb("#f08a1c"))
    return mix(c, st(.6, .7, a) * (1 - st(.14, .2, s)), rgb("#d8231c"))


sp("toco_toucan", span=68, body=(25, 12.5, 12), neck=(5, 9), head=(8, 7.6, 7.8), col=c_toucan,
   beak=dict(l=20, d=6.8, w=4.2, hook=.38, arch=.5, pow=3.2, tip=.16, ridge=1.1, c=lambda t, q: mix(mix(mix(fill(t.shape, "#f59a16"), st(.25, .6, q), rgb("#f06a12")), st(.80, .84, t + .06 * np.sin(q * 6)) * (1 - st(.72, .78, q)), rgb("#111013")), 1 - st(.025, .04, t), rgb("#101013"))),
   eye=dict(r=.7, c="#2b4fb0", ring="#2f63d8", lid=.42),
   wing=dict(type="round", chord=17.5, ns=11, prim=solid("#121217"), sec=solid("#14141a"), covg_c="#191a21", covm_c="#17181f", lesser="#14151b", under="#1b1b20", pw=.22),
   tail=dict(l=15, w=3.7, shape="square", c=solid("#111116"), cov="#f7f3ea", ucov="#d8231c", fan=.22, n=10), leg=dict(l=4, r=.5, toe=4, c="#5a7fae", curl=.6, claw=.3, zygo=True), arm=(.17, .22, .18), flap=dict(amp=.75, bias=.14))


def c_humming(s, a, n):
    c = mix(fill(s.shape, "#128a4a"), st(.1, .8, n), rgb("#3fd07a"))
    c = mix(c, st(.52, .64, a + n * .05) * (1 - st(1.1, 1.2, s)), rgb("#c8ccc2"))
    c = mix(c, st(1.1, 1.25, s) * st(.42, .5, a), rgb("#f0f0ea"))
    return mix(c, st(1.55, 1.68, s) * st(.46, .54, a), rgb("#e0123f"))


sp("hummingbird", span=10.5, body=(3.9, 1.95, 1.95), neck=(.7, 1.35), head=(1.45, 1.3, 1.3), col=c_humming, gloss=1., scale_dens=.8,
   beak=dict(l=2.1, d=.20, w=.20, hook=0, arch=.05, pow=5, tip=.35, c=beak("#1b1b1e", "#0c0c0e")), eye=dict(r=.19, c="#160f0b", ring="#dfe3da", lid=.16),
   wing=dict(type="sickle", chord=1.5, ns=6, prim=solid("#5b5560"), sec=solid("#625c66"), covg_c="#1f8a50", covm_c="#279a5b", lesser="#1c8f4f", under="#8a8790", pw=.20, thick=1.3),
   tail=dict(l=2.6, w=.55, shape="fork", c=tipped("#17553a", "#15151a", .4, .2), cov="#1c9450", ucov="#c4c8be", fan=.38, n=10), leg=dict(l=.4, r=.045, toe=.42, c="#1a1a1c", curl=.8, claw=.4, thigh=.12), arm=(.07, .07, .24), hover=True, flap=dict(glide=.3))


# ---------------------------------------------------------------- водные
def c_king(s, a, n):
    c = mix(fill(s.shape, "#0c7fae"), st(0, .8, n), rgb("#1aa6d6"))
    c = mix(c, (1 - st(.10, .18, a)) * (1 - st(1.05, 1.2, s)), rgb("#34cdf5"))
    c = mix(c, st(.44, .52, a) * (1 - st(1.2, 1.35, s)), rgb("#e8781f"))
    c = mix(c, st(1.25, 1.4, s) * st(.72, .8, a), rgb("#f8f3e8"))
    c = mix(c, st(2.3, 2.4, s) * st(.34, .38, a) * (1 - st(.60, .66, a)), rgb("#e8781f"))
    return mix(c, st(1.6, 1.75, s) * (1 - st(2.15, 2.25, s)) * st(.36, .4, a) * (1 - st(.58, .64, a)), rgb("#fbf6ec"))


sp("kingfisher", span=25, body=(8.2, 4.3, 4.2), neck=(1, 3.4), head=(3.8, 2.9, 3.0), col=c_king, gloss=.7,
   beak=dict(l=4.1, d=1.0, w=.9, hook=0, arch=.05, pow=1.7, c=lambda t, q: mix(fill(t.shape, "#17181b"), st(.6, .7, q) * (1 - st(.4, .8, t)) * .8, rgb("#c4562a"))), eye=dict(r=.36, c="#20130c", ring="#17120f"),
   wing=dict(type="round", chord=6.6, ns=11, prim=tipped("#1576a6", "#123a55", .5, .3), sec=tipped("#128fc2", "#0f5d86", .6, .3), covg_c="#19a4d4", covm_c="#1296c6", lesser="#0f86b4", under="#e59a55", pw=.2),
   tail=dict(l=3.6, w=1.1, shape="short", c=solid("#1470b4"), cov="#2fc6f0", ucov="#e8781f", fan=.3, n=10), leg=dict(l=.9, r=.13, toe=1.2, c="#e0432a", curl=.7, claw=.3, thigh=.12), arm=(.17, .23, .18), flap=dict(amp=.85, bias=.12))


def c_puffin(s, a, n):
    c = mix(fill(s.shape, "#15161b"), st(.46, .52, a + n * .02) * (1 - st(.98, 1.04, s)), rgb("#f7f6f2"))
    return mix(c, st(2.05, 2.18, s) * st(.20, .26, a) * (1 - st(.90, .97, a)), rgb("#eeeeea"))


sp("puffin", span=58, body=(19, 10.5, 10), neck=(2.4, 7.6), head=(6.2, 6, 6.4), col=c_puffin,
   beak=dict(l=4.6, d=4.6, w=1.9, hook=.5, arch=.1, pow=1.35, tip=.1, up=.55, c=lambda t, q: mix(mix(mix(fill(t.shape, "#f0591c"), 1 - st(.34, .37, t), rgb("#4a5f7e")), (1 - st(.02, .035, np.abs(t - .38))), rgb("#f7dc7a")), (1 - st(.015, .03, np.abs(t - .62))) + (1 - st(.015, .03, np.abs(t - .78))), rgb("#f6c33a"))),
   eye=dict(r=.52, c="#2a1a12", ring="#cf3b22", lid=.3),
   wing=dict(type="pointed", chord=9.5, ns=12, prim=solid("#17181d"), sec=solid("#191a20"), covg_c="#1b1c22", covm_c="#191a20", lesser="#17181d", under="#a7a5a2", pw=.16, sec_in=.9),
   tail=dict(l=5, w=1.9, shape="short", c=solid("#15161b"), cov="#17181d", ucov="#f5f4f0", fan=.34), leg=dict(l=3.4, r=.4, toe=4.4, c="#f0621e", curl=.2, claw=.16, web=True), arm=(.2, .27, .17), flap=dict(amp=.72, bias=.10))


def c_alba(s, a, n):
    c = mix(fill(s.shape, "#f8f8f6"), st(.3, 1, n) * .25, rgb("#d9dcdf"))
    v = st(.3, .7, np.sin(s * 70 + n * 3)) * (1 - st(.3, .45, a)) * (1 - st(1.1, 1.4, s)) * .28
    return mix(c, v, rgb("#8c9096"))


sp("albatross", span=330, body=(74, 30, 27), neck=(14, 14), head=(17, 12, 12), col=c_alba, neck_lift=.2,
   beak=dict(l=16, d=6.2, w=4.4, hook=.55, arch=-.2, pow=3, tip=.3, c=beak("#f0c3ab", "#e6d6b2", .82, .12)), eye=dict(r=1.2, c="#1c130f", ring="#2a2624"),
   wing=dict(type="long", chord=30, ns=30, prim=tipped("#2a2b30", "#121317", .3, .2), sec=lambda t, x: mix(fill(t.shape, "#efefec"), st(.62, .72, t), rgb("#1d1e23")), covg_c="#e7e7e4", covm_c="#f6f6f4", lesser="#f8f8f6", under="#fbfbf9", pw=.12, sec_in=.95),
   tail=dict(l=20, w=7, shape="wedge", c=tipped("#f7f7f4", "#2a2b30", .84), cov="#f8f8f6", fan=.4), leg=dict(l=11, r=1.0, toe=13, c="#d9b7a8", curl=.15, claw=.12, web=True), arm=(.29, .35, .12), flap=dict(amp=.32, bias=.05, glide=.03, fold=.2))


def c_swan(s, a, n):
    c = mix(fill(s.shape, "#fbfaf7"), st(.2, 1, n) * .22, rgb("#dfe2e6"))
    return mix(c, st(2.72, 2.84, s) * (1 - st(.62, .7, a)), rgb("#17151a"))


sp("mute_swan", span=220, body=(72, 34, 31), neck=(62, 11), head=(15, 8.8, 9.2), col=c_swan, neck_rise=.05, neck_lift=.3, neck_rows=22, knob=1.9,
   beak=dict(l=9.5, d=5, w=4.6, hook=.12, arch=-.3, pow=2.6, tip=.34, c=lambda t, q: mix(mix(fill(t.shape, "#ea7a26"), 1 - st(.08, .14, t), rgb("#151316")), st(.9, .95, t) + st(.88, .95, q) * .6, rgb("#1a1618"))), eye=dict(r=.95, c="#231610", ring="#17151a"),
   wing=dict(type="round", chord=42, ns=20, prim=solid("#fbfaf8"), sec=solid("#faf9f6"), covg_c="#f6f5f2", covm_c="#fbfaf8", lesser="#fbfaf8", under="#f4f3f0", pw=.15),
   tail=dict(l=20, w=7.5, shape="wedge", c=solid("#fbfaf8"), cov="#faf9f6", fan=.45), leg=dict(l=11, r=1.4, toe=14, c="#2c2a2c", curl=.1, claw=.1, web=True), arm=(.22, .27, .15), flap=dict(amp=.55, bias=.12))


def c_peli(s, a, n):
    c = mix(fill(s.shape, "#fbf5ee"), st(.2, 1, n) * .3, rgb("#f3dccb"))
    c = mix(c, st(.80, .95, s) * (1 - st(1.1, 1.25, s)) * st(.7, .85, a), rgb("#efcf79"))
    return mix(c, st(2.42, 2.55, s) * st(.18, .26, a), rgb("#f2bfa8"))


sp("pelican", span=300, body=(82, 37, 34), neck=(34, 13), head=(17, 11, 12), col=c_peli, neck_rise=.32, neck_lift=.35, neck_rows=15,
   beak=dict(l=40, d=6.4, w=7.6, hook=.3, arch=-.12, pow=4, tip=.35, up=.45, pouch=1.25, low=.97, c=lambda t, q: mix(mix(fill(t.shape, "#8fa0ad"), st(.52, .6, q), rgb("#f6bd3a")), st(.95, .97, t) * (1 - st(.45, .5, q)), rgb("#d6452a"))), eye=dict(r=1.15, c="#7a2a18", ring="#eeb49c"),
   wing=dict(type="slotted", chord=50, ns=24, prim=solid("#1a1a1f"), sec=tipped("#4c4a4d", "#1d1d21", .4, .2), covg_c="#fbf6ef", covm_c="#fbf6f0", lesser="#faf4ec", under="#f8f1e8", pw=.135),
   tail=dict(l=18, w=8, shape="short", c=solid("#fbf5ee"), cov="#fbf5ee", fan=.42), leg=dict(l=11, r=1.3, toe=13, c="#efb39a", curl=.1, claw=.1, web=True), arm=(.23, .30, .14), flap=dict(amp=.45, bias=.10))


def c_flam(s, a, n):
    c = mix(fill(s.shape, "#f79a94"), st(.1, 1, n), rgb("#fbc3b8"))
    return mix(c, st(1.0, 1.9, s) * .55, rgb("#f26a66"))


sp("flamingo", span=150, body=(40, 18.5, 17), neck=(58, 5.6), head=(9.5, 5.4, 6), col=c_flam, neck_rise=.02, neck_lift=.2, neck_rows=24,
   beak=dict(l=11, d=4.2, w=3.2, hook=.2, arch=.3, bent=.62, pow=2.6, tip=.14, c=beak("#f6c7bd", "#17141a", .62, .08)), eye=dict(r=.62, c="#f2d24a", ring="#e8847c"),
   wing=dict(type="round", chord=27, ns=17, prim=solid("#17151a"), sec=solid("#1b181d"), covg_c="#f0554f", covm_c="#ee4a47", lesser="#f3706a", under="#ef4f4c", pw=.16),
   tail=dict(l=11, w=4.2, shape="short", c=solid("#f8a59d"), cov="#f79a94", fan=.36), leg=dict(l=62, r=.75, toe=8.5, c="#f0857c", curl=.05, claw=.08, web=True, strike=1.0, thigh=.15), arm=(.2, .27, .16), flap=dict(amp=.6, bias=.10))


def c_crane(s, a, n):
    c = mix(fill(s.shape, "#fafaf8"), st(.3, 1, n) * .2, rgb("#dadee2"))
    c = mix(c, st(1.18, 1.3, s) * (1 - st(2.02, 2.12, s)) * np.maximum(st(.30, .42, a), 1 - st(1.7, 1.8, s)), rgb("#15151a"))
    c = mix(c, st(2.2, 2.35, s) * st(.42, .5, a), rgb("#17171c"))
    return mix(c, st(2.28, 2.36, s) * (1 - st(.24, .3, a)), rgb("#d11f1c"))


sp("red_crane", span=235, body=(62, 26, 24), neck=(56, 8.4), head=(14, 7.4, 7.8), col=c_crane, neck_rise=.05, neck_lift=.25, neck_rows=22,
   beak=dict(l=16, d=3.2, w=2.4, hook=.03, arch=.05, pow=1.7, c=beak("#7d8067", "#a9a58a", .5, .3)), eye=dict(r=.95, c="#2b1a10", ring="#17171c"),
   wing=dict(type="slotted", chord=44, ns=18, prim=solid("#fbfbf9"), sec=solid("#141419"), covg_c="#f7f7f5", covm_c="#fbfbf9", lesser="#fbfbf9", under="#f4f4f1", pw=.14),
   tail=dict(l=22, w=7, shape="short", c=solid("#fafaf8"), cov="#fafaf8", fan=.34), leg=dict(l=66, r=1.05, toe=11, c="#25262b", curl=.12, claw=.15, strike=1.1, thigh=.16), arm=(.21, .27, .16), flap=dict(amp=.55, bias=.12))


# ---------------------------------------------------------------- открытые пространства
def c_swift(s, a, n):
    c = mix(fill(s.shape, "#2f2823"), st(.1, .9, n), rgb("#453b34"))
    return mix(c, st(1.6, 1.9, s) * (1 - st(2.75, 2.9, s)) * st(.72, .8, a), rgb("#cfc4b6"))


sp("swift", span=42, body=(9.6, 4.2, 3.7), neck=(1.1, 3.3), head=(3.1, 3.2, 2.7), col=c_swift, gloss=.25,
   beak=dict(l=.75, d=.7, w=1.2, hook=.4, arch=.3, c=beak("#1a1817", "#0e0d0d")), eye=dict(r=.38, c="#1a100b", ring="#1c1815"),
   wing=dict(type="sickle", chord=5.4, ns=8, prim=tipped("#3a322c", "#221d1a", .4, .3), sec=solid("#3e352f"), covg_c="#40372f", covm_c="#3b322c", lesser="#352d28", under="#4a3f38", pw=.125),
   tail=dict(l=7.4, w=1.35, shape="fork", c=solid("#332b26"), cov="#332b26", fan=.22, n=10), leg=dict(l=.8, r=.16, toe=1, c="#5d4c44", curl=.9, claw=.5), arm=(.09, .11, .22), flap=dict(amp=.55, bias=.02, glide=-.04, fold=.35))


def c_peacock(s, a, n):
    c = mix(fill(s.shape, "#0a4f3f"), st(0, .9, n), rgb("#1a8a63"))
    sc = st(.0, .6, np.sin(s * 60) * np.sin(a * 50)) * (1 - st(.4, .5, a)) * (1 - st(.95, 1.05, s))
    c = mix(c, sc * .8, rgb("#c69a35"))
    c = mix(c, st(.85, 1.05, s + n * .05), rgb("#0b3fc4") + (rgb("#0f8fd6") - rgb("#0b3fc4")) * st(-.4, .8, n)[..., None])
    return mix(c, st(2.4, 2.46, s) * (st(.26, .30, a) * (1 - st(.34, .38, a)) + st(.56, .60, a) * (1 - st(.70, .74, a))), rgb("#f4f4ee"))


def eye_feather(t, x):
    c = mix(fill(t.shape, "#1f7a46"), st(.2, .9, np.abs(x)), rgb("#8a8b2e"))
    d = np.hypot((t - .86) / .115, x * .92 / .8)
    for r, col in ((1., "#b98a2c"), (.86, "#6f8f2e"), (.72, "#a8651f"), (.55, "#12b0b0"), (.34, "#101a78")):
        c = mix(c, 1 - st(r - .05, r + .03, d), rgb(col))
    return c


sp("peacock", span=140, body=(46, 23, 22), neck=(26, 8.6), head=(9, 6.2, 6.4), col=c_peacock, neck_rise=.62, neck_lift=.4, neck_rows=16, gloss=.95,
   beak=dict(l=4.2, d=2.2, w=1.9, hook=.45, arch=.4, c=beak("#b8b2a6", "#8b857a", .5, .3)), eye=dict(r=.75, c="#3a2210", ring="#e6e6df", lid=.3),
   wing=dict(type="round", chord=32, ns=14, prim=solid("#a35f2c"), sec=solid("#3a3a34"), covg_c="#0f6f86", covm_c="#b7a67e", lesser="#a89670", under="#6d5a48", pw=.2),
   tail=dict(l=30, w=6, shape="round", c=solid("#5a4a3a"), cov="#17805c", fan=.34, n=10), leg=dict(l=11, r=.95, toe=7.5, c="#8d8478", curl=.4, claw=.25),
   train=dict(n=17, l=118, w=11, fan=.30, rows=4, up=.0, bend=-.05), spec=(eye_feather, dict(tip="round", fray=2.2, vein=.6, seed=31)),
   crest=dict(n=14, l=7, wd=2.0, c="#1450c0", fan=.55, el=1.05, s=2.4, w=.05, bend=.0, spec=False), arm=(.17, .23, .17), flap=dict(amp=.68, bias=.14))


# ---------------------------------------------------------------- стаи (крипы), лесные птицы (нейтралы) и гигант
def c_sparrow(s, a, n):
    c = mix(fill(s.shape, "#8a5a34"), st(.44, .54, a), rgb("#d9d2c4"))
    c = mix(c, st(.35, .7, vnoise(a * 26, s * 6, 2)) * (1 - st(.4, .48, a)) * (1 - st(1.2, 1.4, s)), rgb("#2c2019"))
    c = mix(c, st(1.9, 2.1, s) * (1 - st(.2, .28, a)), rgb("#7f7f80"))
    return mix(c, st(1.3, 1.5, s) * st(.80, .86, a), rgb("#1c1817"))


sp("sparrow", span=24, body=(8, 4.4, 4.3), neck=(.9, 3.6), head=(3, 2.9, 2.9), col=c_sparrow,
   beak=dict(l=1.2, d=.95, w=.9, hook=.2, arch=.3, c=beak("#3a3632", "#1d1b1a")), eye=dict(r=.34, c="#1a100a", ring="#1a1512"),
   wing=dict(type="round", chord=6.4, ns=10, prim=solid("#5d452f"), sec=solid("#6f5034"), covg_c="#8f5e36", covm_c="#efe6d6", lesser="#9a5f33", under="#cfc6b6", pw=.2),
   tail=dict(l=5.6, w=1.05, shape="square", c=solid("#5a4331"), cov="#8a6a4a", fan=.24, n=10), leg=dict(l=1.5, r=.13, toe=1.4, c="#b07b5c", curl=.7, claw=.3), arm=(.17, .22, .18), flap=dict(amp=.85, bias=.12))


def c_starling(s, a, n):
    c = mix(fill(s.shape, "#17201f"), st(0, 1, n), rgb("#2f2352"))
    return mix(c, (vnoise(a * 44, s * 26, 6) > .62) * (1 - .5 * st(2, 2.4, s)), rgb("#d8c79a"))


sp("starling", span=39, body=(11, 5.6, 5.4), neck=(1.4, 4.4), head=(3.9, 3.4, 3.3), col=c_starling, gloss=.8,
   beak=dict(l=2.6, d=.85, w=.8, hook=.05, arch=.1, c=beak("#e8c43a", "#d9b12c")), eye=dict(r=.36, c="#1d120c", ring="#12110f"),
   wing=dict(type="pointed", chord=8, ns=10, prim=solid("#3d3630"), sec=solid("#39322d"), covg_c="#2b3431", covm_c="#27302f", lesser="#202a2b", under="#6a6058", pw=.17),
   tail=dict(l=6.4, w=1.4, shape="square", c=solid("#322b27"), cov="#20292a", fan=.24, n=10), leg=dict(l=2, r=.18, toe=1.9, c="#a5563c", curl=.7, claw=.3), arm=(.17, .23, .18), flap=dict(amp=.8, bias=.12))


def c_jay(s, a, n):
    c = mix(fill(s.shape, "#b98a6c"), st(-.2, .9, n), rgb("#cda389"))
    c = mix(c, (1 - st(.26, .34, s)), rgb("#f2eee6"))
    c = mix(c, st(2.55, 2.62, s) * st(.60, .66, a) * (1 - st(.82, .88, a)), rgb("#17151a"))
    return mix(c, st(2.0, 2.2, s) * (1 - st(.2, .3, a)) * st(.0, .5, n + .3), rgb("#2c2523"))


sp("jay", span=55, body=(16, 8, 7.8), neck=(2.4, 6), head=(5.2, 4.8, 4.7), col=c_jay,
   beak=dict(l=2.8, d=1.3, w=1.1, hook=.25, arch=.4, c=beak("#2a2a2d", "#121214")), eye=dict(r=.44, c="#8fb4d9", ring="#3a2e2a"),
   wing=dict(type="round", chord=14, ns=11, prim=solid("#3b3a3e"), sec=lambda t, x: mix(fill(t.shape, "#17171b"), (1 - st(.35, .42, t)), rgb("#f4f1ea")), covg_c="#2f8fe6", covm_c="#b08468", lesser="#b5886c", under="#a89a8e", pw=.21),
   tail=dict(l=14, w=2.7, shape="square", c=solid("#17171b"), cov="#f4f1ea", ucov="#f4f1ea", fan=.26, n=12), leg=dict(l=3.6, r=.3, toe=3, c="#a87f68", curl=.6, claw=.28), arm=(.17, .23, .18), flap=dict(amp=.72, bias=.12))


def c_argent(s, a, n):
    c = mix(fill(s.shape, "#3a2c26"), st(0, 1, n), rgb("#5a463a"))
    c = mix(c, st(.5, .62, a) * (1 - st(1.05, 1.2, s)), rgb("#a08464"))
    return mix(c, st(1.22, 1.3, s), rgb("#a8452c") + (rgb("#d08a2c") - rgb("#a8452c")) * st(.6, 0., a)[..., None])


_c = dict(SPECIES["condor"])
_c.update(col=c_argent, ruff="#c9a273", beak=dict(l=13, d=7, w=5, hook=.8, arch=.35, c=beak("#d9a53a", "#3a2c1c", .55, .2)), eye=dict(r=1.3, c="#ffcf2e", ring="#5a1d12", s=2.5),
          wing=dict(type="slotted", chord=62, ns=20, prim=tipped("#4a382e", "#17110e", .4, .2), sec=barred("#7a5e47", "#33261f", 4, .4, "#1a1310"), covg_c="#8a6b50", covm_c="#6a4f3d", lesser="#4f3b30", under="#b39372", pw=.155),
          tail=dict(l=44, w=10, shape="wedge", c=barred("#7a5e47", "#33261f", 4, .4, "#1a1310"), cov="#5a4639", fan=.46))
sp("argentavis", **{k: v for k, v in _c.items() if k != "id"})

HEROES = ["peregrine", "hummingbird", "golden_eagle", "bald_eagle", "eagle_owl", "barn_owl", "snowy_owl", "raven", "magpie", "albatross", "harpy", "osprey", "kingfisher", "toco_toucan", "scarlet_macaw",
          "flamingo", "peacock", "mute_swan", "pelican", "swift", "woodpecker", "red_crane", "condor", "puffin", "lyrebird"]
# размах модели в игре, м (настоящие соотношения сжаты, чтобы колибри было видно рядом с кондором)
GAME_SPAN = {k: round(2.0 * (SPECIES[k]["span"] / 100) ** .42, 2) for k in SPECIES}
GAME_SPAN["argentavis"] = 11.0
LOW = ["sparrow", "starling", "jay"]
