"""Какие движения Kimodo во что превращаются. Отрезки (секунды) выбраны по раскадровкам kimodo_rt.py."""
from motion import *
def apply(name, rig, H, out):
    import anims as A
    K = dict; new = []; FS = {**A.ST, **K(ry=1.18, ly=1.2, lc=1.)}
    def loop_(n, src, a=0, b=None, **kw):
        if A.km(src): new.extend(A.loops(rig, [(n, 'km:' + src, a, b, kw)]))
    def tr(n, src, a, b, **kw):
        if A.km(src): new.append(A.trav(rig, n, 'km:' + src, a, b, **kw))
    def ac(n, src, a, b, stance=None, tail=True, **kw):
        if A.km(src): new.append(A.act(rig, n, 'km:' + src, a, b, ends=(stance, H, tail) if stance else None, **kw))
    if name == 'hero':
        loop_('run', 'h_roll_1', 0, 1.15, tmin=.45, tmax=.9, curl=.8, vmin=2.)
        tr('roll', 'h_roll_1', 1.10, 2.42)
        tr('vault', 'h_vault_1', 1.70, 2.80)
        RUN = {**A.ST, **K(py=-.06, sx=14, prx=8, fr=(-.09, 0, -.30, 5), frp=35, fl=(.09, .02, .34, 0), rx=-.24, ry=1.15, rz=.25, lx=.26, ly=1.05, lz=-.10, rc=.9, lc=.9)}
        SL = {**A.ST, **K(py=-.70, prx=-34, pry=16, sx=16, sy=-10, hx=14, fr=(-.10, .10, .80, 8), frp=-30, fl=(.16, .03, .20, -30), flp=0, kr=(-.1, 1, .5), kl=(.6, 1, .5), rx=-.30, ry=.95, rz=.30, lx=.36, ly=.05, lz=-.28, lg=(0, 0, 0), lc=.1)}
        new.append(A.keyroot(rig, H, 'slide', [(0, RUN), (.22, SL, 'o'), (.62, {**SL, **K(sx=20, ry=.90)}), (.92, {**A.LOW, **K(sx=26)}, 'i'), (1.12, RUN)], [(0, 0), (.25, 1.3), (.62, 2.7), (.9, 3.4), (1.12, 4.2)]))
        ac('death', 'h_death_1', .1, 3.0, A.ST, False)
        h = lambda y, z: K(rx=-.20, ry=y, rz=z, lx=.20, ly=y, lz=z, rg=(0, 0, 0), lg=(0, 0, 0), rc=.5, lc=.5, rp=(-.6, -.6, -.3), lp=(.6, -.6, -.3))
        new.append(A.keyroot(rig, H, 'climb', [(0, RUN), (.18, {**A.ST, **h(1.98, .42), **K(py=.22, prx=4, sx=-4, hx=-22, fr=(-.10, .28, -.25, 0), frp=40, fl=(.10, .34, .10, 0), flp=20)}, 'o'), (.40, {**A.ST, **h(1.80, .34), **K(py=.52, prx=10, sx=8, hx=-10, fr=(-.12, .70, .20, 0), frp=20, fl=(.12, .55, .05, 0), flp=30)}), (.64, {**A.ST, **h(1.80, .10), **K(py=.98, prx=30, sx=24, hx=-20, fr=(-.12, 1.10, -.30, 0), frp=50, fl=(.14, 1.45, .10, 0), flp=30)}),
            (.88, {**A.ST, **h(1.84, -.06), **K(py=1.02, prx=10, prz=10, sx=22, hx=0, fr=(-.14, 1.70, .30, 0), frp=10, fl=(.16, 1.82, .34, 0), flp=10)}), (1.10, {**A.ST, **h(1.62, .20), **K(py=.50, prx=4, sx=6, hx=16, fr=(-.11, .52, .06, 0), frp=30, fl=(.11, .44, .14, 0), flp=30, rx=-.42, lx=.42)}, 'i'), (1.30, {**A.LOW, **K(sx=30)}, 'o'), (1.52, RUN)],
            [(0, 0), (.18, .28), (.40, .45), (.64, .72), (.88, 1.30), (1.10, 1.85), (1.30, 2.1), (1.52, 2.6)], top=1.75))
        KK = {**RUN, **K(py=.26, prx=-26, pry=-24, sx=4, sy=-8, hx=20, fr=(-.08, 1.22, .92, 0), frp=-20, fl=(.12, .62, .02, 0), flp=25, kl=(.3, .4, 1), kr=(-.2, 1, .4), rx=-.42, ry=1.45, rz=-.20, lx=.36, ly=1.50, lz=.30)}
        new.append(A.keyroot(rig, H, 'kick', [(0, RUN), (.16, {**RUN, **K(py=.14, sx=4, fr=(-.10, .70, .20, 0), frp=20, fl=(.10, .10, -.30, 0), flp=45)}, 'o'), (.30, KK, 'o'), (.50, {**KK, **K(py=.20)}), (.72, {**A.LOW, **K(sx=24)}, 'i'), (.95, RUN)], [(0, 0), (.16, .7), (.30, 1.6), (.50, 2.4), (.72, 2.9), (.95, 3.3)]))
        new.append(A.key(rig, H, 'doorkick', [(0, RUN), (.14, {**A.ST, **K(py=-.02, prx=-14, sx=8, fr=(-.08, .95, .72, 0), frp=-10, fl=(.12, 0, -.05, -10), kr=(-.2, 1, .4))}, 'o'), (.26, K()), (.55, RUN)]))
        new.append(A.keyroot(rig, H, 'wallkick', [(0, RUN), (.16, {**RUN, **K(py=.16, prx=-6, sx=4, fr=(-.10, .85, .50, 0), frp=-50, fl=(.10, .18, -.20, 0), flp=45, ry=1.35, rz=.42, ly=1.35, lz=.42)}, 'o'), (.30, {**RUN, **K(py=.14, prx=-4, sx=20, fr=(-.10, .80, .40, 0), frp=-60, fl=(.10, .60, .10, 0), flp=30, ry=1.25, rz=.40, ly=1.25, lz=.40)}),
            (.55, {**RUN, **K(py=.30, sx=16, fr=(-.10, .55, -.30, 0), frp=50, fl=(.10, .62, .30, 0), flp=0)}, 'o'), (.80, {**A.LOW, **K(sx=26)}, 'i'), (1.0, RUN)], [(0, 0), (.16, .55), (.30, .62), (.55, 1.7), (.80, 2.5), (1.0, 3.2)], kick=.30))
    else:
        ac('death1', 'e_death1_1', .30, 2.4, FS, False)
        ac('death2', 'e_death2_1', .72, 3.0, FS, False)
        ac('stagger', 'e_stagger_1', .12, 1.95, FS)
        ac('hurt', 'e_hurt_1', .30, 1.2, FS)
        ac('attack2', 'h_swing_1', .46, 1.84, FS)
        if name == 'director': ac('bow', 'd_bow_1', .2, 3., A.ST); ac('taunt', 'd_taunt_1', .3, 4., A.ST)
    have = {c[0] for c in new}; return [c for c in out if c[0] not in have] + new
