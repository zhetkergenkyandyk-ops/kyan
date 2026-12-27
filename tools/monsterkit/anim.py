"""Процедурные анимации: idle, walk, run, attack, special, hit, death.
Монстр смотрит в −Z. rx>0 — конечность вперёд; для позвоночника и головы rx<0 — наклон вперёд;
rz: левая рука в сторону — отрицательный, правая — положительный; челюсть открывается при rx<0."""
import numpy as np

S = np.sin
TAU = 2 * np.pi


def add(P, bone, x=0.0, y=0.0, z=0.0):
    a = P.get(bone, (0, 0, 0)); P[bone] = (a[0] + x, a[1] + y, a[2] + z)


def arms(P, side, x=0.0, z=0.0, el=0.0, y=0.0, wrist=0.0):
    sg = -1 if side == 'l' else 1
    add(P, side + '_arm', x, y * sg, z * sg); add(P, side + '_fore', el); add(P, side + '_hand', wrist)


def legs(P, side, th=0.0, knee=0.0, foot=0.0, out=0.0):
    sg = -1 if side == 'l' else 1
    add(P, side + '_thigh', th, 0, out * sg); add(P, side + '_shin', knee); add(P, side + '_foot', foot)


def extras(P, t, amp=1.0):
    w = t * TAU
    for side, sg in (('l', -1), ('r', 1)):
        add(P, side + '_wing', 0, sg * (0.1 + 0.16 * amp * S(w)), sg * 0.09 * amp * S(w))
        add(P, side + '_wing2', 0, sg * 0.2 * amp * S(w - 0.9), sg * 0.12 * amp * S(w - 0.9))
        add(P, side + '2_arm', 0.5 + 0.35 * S(w * 2 + sg), 0, sg * (0.15 * S(w + sg * 2)))
        add(P, side + '2_fore', 0.9 + 0.3 * S(w * 2))
    for i, n in enumerate(('tail1', 'tail2', 'tail3')):
        add(P, n, 0.08 * S(w - i), 0.25 * S(w * 1 - i * 0.9))
    add(P, 'head2', 0.14 * S(w + 1.7), 0.3 * S(w + 0.6), 0.16 * S(w))
    add(P, 'head3', 0.14 * S(w + 3.9), 0.3 * S(w * 2 + 2.1), -0.16 * S(w + 1))
    add(P, 'neck2', 0.08 * S(w), 0, 0.1 * S(w + 2)); add(P, 'neck3', 0.08 * S(w + 2), 0, -0.1 * S(w))


def jerk(t, seed, n=9, amp=0.35):
    """дёрганые рывки головы"""
    rng = np.random.RandomState(seed)
    keys = rng.randn(n) * amp * (rng.rand(n) < 0.45)
    keys[0] = keys[-1] = 0
    x = t * (n - 1); i = min(int(x), n - 2); f = x - i
    f = min(1.0, f * 3.5)
    return keys[i] + (keys[i + 1] - keys[i]) * f * f * (3 - 2 * f)


def base_pose(P, st):
    a = st['arms']
    if a == 'down':
        for s in 'lr':
            arms(P, s, x=0.04, z=0.09, el=0.22)
    elif a == 'hang':
        for s in 'lr':
            arms(P, s, x=0.18, z=0.05, el=0.05)
    elif a == 'forward':
        for s in 'lr':
            arms(P, s, x=1.3, z=0.08, el=0.25, wrist=-0.3)
    elif a == 'claws':
        for s in 'lr':
            arms(P, s, x=0.35, z=0.42, el=1.15, wrist=0.3)
    elif a == 'weapon':
        arms(P, 'r', x=0.2, z=0.16, el=0.9); arms(P, 'l', x=0.05, z=0.1, el=0.3)
    elif a == 'hold':
        arms(P, 'l', x=0.5, z=0.1, el=1.2); arms(P, 'r', x=0.05, z=0.09, el=0.25)
    elif a == 'pray':
        for s in 'lr':
            arms(P, s, x=0.55, z=-0.06, el=1.7, y=-0.55)
    elif a == 'wide':
        for s in 'lr':
            arms(P, s, x=0.12, z=0.45, el=0.35)
    elif a == 'out':
        for s in 'lr':
            arms(P, s, x=0.05, z=1.45, el=0.05)
    elif a == 'behind':
        for s in 'lr':
            arms(P, s, x=-0.5, z=0.05, el=0.2)
    elif a == 'up':
        for s in 'lr':
            arms(P, s, x=2.7, z=0.25, el=0.3)


def pose_idle(t, st, seed):
    P = {}; base_pose(P, st); w = t * TAU; tw = st['twitch']
    add(P, 'chest', 0.035 * S(w)); add(P, 'spine', -0.012 * S(w))
    add(P, 'head', 0.05 * S(w * 2 + 1) + jerk(t, seed, 11, tw * 0.45), jerk(t, seed + 1, 9, tw * 0.8), jerk(t, seed + 2, 13, tw * 0.55) + st['tilt'])
    add(P, 'jaw', -0.04 - 0.05 * max(0, S(w * 2)) - st['jaw'])
    for i, s in enumerate('lr'):
        arms(P, s, x=0.03 * S(w + i * 2) + jerk(t, seed + 3 + i, 9, tw * 0.25), el=0.03 * S(w + i), wrist=jerk(t, seed + 5 + i, 15, tw * 0.5))
    add(P, 'hips', 0, 0, 0.025 * S(w))
    extras(P, t, 0.45)
    return P, (0, -0.004 + 0.004 * S(w), 0)


def pose_walk(t, st, seed, run=False):
    P = {}; base_pose(P, st); w = t * TAU; s_, c_ = S(w), np.cos(w); tw = st['twitch']
    th = 0.82 if run else 0.44; kn = 1.6 if run else 0.95
    limp = st['limp']
    legs(P, 'l', th * s_, -(0.2 if run else 0.07) - kn * max(c_, 0) ** 1.4, -(th * s_) * 0.25)
    legs(P, 'r', -th * s_ * (1 - limp), -(0.2 if run else 0.07) - kn * max(-c_, 0) ** 1.4 * (1 - limp), (th * s_) * 0.25)
    add(P, 'r_thigh', 0, 0, 0.14 * limp); add(P, 'spine', 0, 0, 0.14 * limp * s_); add(P, 'head', 0, 0, -0.1 * limp * s_)
    if st['arms'] in ('down', 'hang'):
        am = 0.7 if run else 0.34
        arms(P, 'l', x=-am * s_, el=(0.9 if run else 0.1) * 1.0)
        arms(P, 'r', x=am * s_, el=(0.9 if run else 0.1) * 1.0)
    else:
        for i, s in enumerate('lr'):
            arms(P, s, x=0.11 * S(w * 2 + i * 3.1), el=0.09 * S(w + i))
    add(P, 'hips', 0, 0.12 * s_, 0.04 * c_)
    add(P, 'chest', 0, -0.17 * s_, 0)
    add(P, 'spine', -0.28 if run else -0.06)
    add(P, 'head', (0.24 if run else 0.05) + jerk(t, seed + 7, 7, tw * 0.35), 0.05 * s_, jerk(t, seed + 8, 7, tw * 0.5) + st['tilt'])
    add(P, 'jaw', -(0.25 if run else 0.05) - st['jaw'])
    extras(P, t, 0.9 if run else 0.55)
    bob = (0.05 * np.cos(w * 2) - 0.035) if run else (0.024 * np.cos(w * 2) - 0.012 - 0.03 * limp * max(s_, 0))
    return P, (0, bob, 0)


def pose_crawl(t, st, seed, run=False):
    P = {}; w = t * TAU; s_, c_ = S(w), np.cos(w)
    add(P, 'hips', -1.3, 0.1 * s_, 0.09 * s_)
    add(P, 'spine', 0.02 + 0.06 * S(w * 2)); add(P, 'chest', -0.05, -0.16 * s_)
    add(P, 'neck', 0.55); add(P, 'head', 0.72 + jerk(t, seed, 9, 0.3), jerk(t, seed + 1, 7, 0.45), st['tilt'] + jerk(t, seed + 2, 11, 0.35))
    add(P, 'jaw', -0.22 - 0.12 * max(0, s_))
    amp = 0.55 if run else 0.34
    for i, (s, ph) in enumerate((('l', 0), ('r', np.pi))):
        u = S(w + ph); lift = max(0, np.cos(w + ph))
        arms(P, s, x=1.38 + amp * u + 0.3 * lift, z=0.3, el=0.34 + 0.5 * lift, wrist=0.5)
        v = S(w + ph + np.pi); lf = max(0, np.cos(w + ph + np.pi))
        legs(P, s, 2.0 + amp * v * 0.8 + 0.2 * lf, -2.0 - 0.3 * lf, 0.5, out=0.3)
    extras(P, t, 0.3)
    return P, (0, -0.47 + 0.025 * np.cos(w * 2), 0)


def pose_float(t, st, seed, run=False):
    P = {}; base_pose(P, st); w = t * TAU
    add(P, 'spine', -0.34 if run else -0.05 + 0.04 * S(w)); add(P, 'head', (0.34 if run else 0.02) + jerk(t, seed, 9, st['twitch'] * 0.4), 0.14 * S(w), st['tilt'])
    for i, s in enumerate('lr'):
        legs(P, s, (-0.45 if run else 0.06) + 0.09 * S(w + i * 2), -0.22 - 0.1 * S(w + i), -0.6)
        arms(P, s, x=(-0.55 if run and st['arms'] in ('down', 'hang') else 0.08 * S(w + i)), z=0.28 + 0.08 * S(w + i * 3))
    add(P, 'jaw', -0.12 - st['jaw'])
    extras(P, t, 1.6 if run else 1.0)
    return P, (0, 0.24 + 0.07 * S(w), 0)


def ease(a, b, x):
    f = np.clip((x - a) / (b - a), 0, 1); return f * f * (3 - 2 * f)


def pose_attack(t, st, seed):
    P = {}; base_pose(P, st)
    wind = ease(0, 0.35, t) * (1 - ease(0.38, 0.52, t))
    hit = ease(0.36, 0.52, t) * (1 - ease(0.7, 1.0, t))
    kind = st['attack']
    lunge = hit
    add(P, 'spine', 0.18 * wind - 0.42 * hit)
    add(P, 'head', -0.1 * wind + 0.3 * hit, 0, 0.2 * wind)
    add(P, 'jaw', -0.55 * max(wind, hit))
    legs(P, 'l', 0.6 * lunge, -0.55 * lunge); legs(P, 'r', -0.4 * lunge, -0.15 * lunge)
    drop = -0.09 * lunge
    if kind == 'claw':
        for i, s in enumerate('lr'):
            arms(P, s, x=2.1 * wind + 1.15 * hit, z=0.75 * wind + 0.02, el=0.7 * wind + 0.4 * hit, wrist=0.6 * wind - 0.5 * hit)
    elif kind == 'weapon':
        arms(P, 'r', x=2.75 * wind + 0.85 * hit, z=0.35 * wind, el=0.6 * wind, y=0.3 * wind)
        add(P, 'chest', 0, 0.55 * wind - 0.5 * hit)
        arms(P, 'l', x=0.3 * wind - 0.3 * hit, z=0.4 * wind)
    elif kind == 'grab':
        for s in 'lr':
            arms(P, s, x=0.5 * wind + 1.55 * hit, z=1.0 * wind - 0.1 * hit, el=0.3 * wind + 0.5 * hit)
    elif kind == 'bite':
        for s in 'lr':
            arms(P, s, x=-0.5 * wind + 1.0 * hit, z=0.5 * wind)
        add(P, 'neck', 0.3 * wind - 0.3 * hit); add(P, 'head', -0.25 * wind + 0.25 * hit)
        lunge = hit
    elif kind == 'throw':
        arms(P, 'r', x=2.6 * wind + 1.2 * hit, z=0.4 * wind, el=1.2 * wind - 0.1 * hit)
        add(P, 'chest', 0, 0.45 * wind - 0.35 * hit)
    elif kind == 'scream':
        for s in 'lr':
            arms(P, s, x=-0.45 * (wind + hit), z=0.9 * hit + 0.5 * wind, el=0.5 * hit)
        add(P, 'spine', 0.3 * hit); add(P, 'head', 0.75 * hit, jerk(t, seed, 17, 0.5) * hit); add(P, 'jaw', -0.6 * hit)
    extras(P, t, 1.4)
    return P, (0, drop, -0.14 * lunge)


def pose_special(t, st, seed):
    P = {}; base_pose(P, st); w = t * TAU; kind = st['special']; root = (0, 0, 0)
    if kind == 'scream':
        for i, s in enumerate('lr'):
            arms(P, s, x=-0.3 + 0.1 * S(w * 6 + i), z=1.05 + 0.08 * S(w * 7), el=0.45, wrist=0.3 * S(w * 8 + i))
        add(P, 'spine', 0.22); add(P, 'head', 0.65 + 0.07 * S(w * 9), 0.18 * S(w * 5)); add(P, 'jaw', -0.95 - 0.06 * S(w * 11))
    elif kind == 'spread':
        for i, s in enumerate('lr'):
            arms(P, s, x=0.25, z=1.5 + 0.05 * S(w), el=0.12, wrist=-0.2)
        add(P, 'head', -0.2 + 0.05 * S(w), 0, 0.1 * S(w)); add(P, 'jaw', -0.2)
        for s, sg in (('l', -1), ('r', 1)):
            add(P, s + '_wing', 0, sg * -0.45, sg * 0.22 + sg * 0.08 * S(w)); add(P, s + '_wing2', 0, sg * -0.55, sg * 0.1)
        root = (0, 0.08 + 0.05 * S(w), 0)
    elif kind == 'cry':
        for s in 'lr':
            arms(P, s, x=0.9, z=-0.02, el=2.05, y=-0.45, wrist=0.2 * S(w * 6))
        add(P, 'spine', -0.28); add(P, 'head', -0.45, 0.14 * S(w * 2)); add(P, 'chest', 0.05 * S(w * 8)); add(P, 'jaw', -0.25)
    elif kind == 'laugh':
        for s in 'lr':
            arms(P, s, x=0.25, z=0.55, el=1.3 + 0.2 * S(w * 8))
        add(P, 'spine', 0.14 + 0.1 * S(w * 8)); add(P, 'head', 0.3 + 0.14 * S(w * 8), 0, 0.25 * S(w)); add(P, 'jaw', -0.5 - 0.3 * max(0, S(w * 8)))
        root = (0, 0.02 * S(w * 8), 0)
    elif kind == 'twist':   # голова проворачивается неестественно
        a = ease(0.1, 0.5, t) - ease(0.75, 0.95, t)
        add(P, 'head', 0.1 * S(w * 3), 3.0 * a, 0.5 * S(w * 2) * a); add(P, 'neck', 0, 0, 0.3 * a); add(P, 'jaw', -0.4 * a)
        for i, s in enumerate('lr'):
            arms(P, s, x=jerk(t, seed + i, 11, 0.7), z=abs(jerk(t, seed + 4 + i, 9, 0.6)), el=abs(jerk(t, seed + 8 + i, 13, 1.0)))
    elif kind == 'point':
        arms(P, 'r', x=1.5, z=0.02, el=0.0); add(P, 'head', 0, 0, 0.35 + 0.05 * S(w)); add(P, 'jaw', -0.35 - 0.2 * max(0, S(w * 3)))
    elif kind == 'offer':
        for s in 'lr':
            arms(P, s, x=0.75 + 0.05 * S(w), z=0.05, el=0.85)
        add(P, 'spine', -0.16); add(P, 'head', 0.14, 0, 0.22 * S(w))
    elif kind == 'raise':
        for i, s in enumerate('lr'):
            arms(P, s, x=2.6 + 0.12 * S(w * 2 + i), z=0.5, el=0.35)
        add(P, 'head', 0.45, 0.2 * S(w)); add(P, 'jaw', -0.55); add(P, 'spine', 0.14)
    elif kind == 'bow':
        a = 0.5 - 0.5 * np.cos(w)
        add(P, 'spine', -0.75 * a); add(P, 'head', -0.25 * a); arms(P, 'r', x=0.9 * a, z=0.4 * a, el=0.9 * a)
    elif kind == 'hang':
        for i, s in enumerate('lr'):
            arms(P, s, x=2.85 + 0.15 * S(w + i), z=0.18, el=0.15)
            legs(P, s, 0.12 * S(w + i * 2), -0.2)
        add(P, 'head', -0.5, jerk(t, seed, 9, 0.6), 0.3 * S(w)); add(P, 'jaw', -0.4)
    elif kind == 'lurk':
        add(P, 'spine', -0.42); add(P, 'head', 0.3, 0.6 * S(w), 0.3 * S(w * 2))
        for i, s in enumerate('lr'):
            arms(P, s, x=0.6, z=0.25, el=1.5 + 0.2 * S(w * 3 + i), wrist=0.5 * S(w * 4 + i))
            legs(P, s, 0.55, -1.0, 0.45)
        root = (0, -0.2, 0)
    elif kind == 'emerge':
        a = ease(0.0, 0.7, t)
        for s in 'lr':
            arms(P, s, x=2.9 - 1.6 * a, z=0.35, el=0.6)
        root = (0, -1.5 * (1 - a), 0)
    extras(P, t, 1.0)
    return P, root


def pose_hit(t, st, seed):
    P = {}; base_pose(P, st)
    a = S(np.pi * min(1, t * 1.3)) * (1 - 0.4 * t)
    add(P, 'spine', 0.42 * a); add(P, 'head', 0.35 * a, 0.45 * a, 0.3 * a); add(P, 'jaw', -0.6 * a)
    for s in 'lr':
        arms(P, s, x=0.7 * a, z=0.7 * a, el=0.5 * a)
    legs(P, 'r', -0.3 * a, -0.2 * a)
    extras(P, t, 2.0)
    return P, (0, -0.05 * a, 0.08 * a)


def pose_death(t, st, seed):
    P = {}; base_pose(P, st)
    k = ease(0.0, 0.45, t); f = ease(0.3, 0.85, t)
    legs(P, 'l', 1.1 * k - 1.0 * f, -1.9 * k + 1.45 * f, 0.4 * f); legs(P, 'r', 0.8 * k - 0.55 * f, -1.7 * k + 0.9 * f, 0.3 * f, out=0.25 * f)
    add(P, 'hips', 1.45 * f); add(P, 'spine', -0.35 * k + 0.45 * f)
    add(P, 'head', -0.5 * k + 0.75 * f, 0.55 * f, 0.35 * f); add(P, 'jaw', -0.55 * f)
    for i, s in enumerate('lr'):
        arms(P, s, x=0.7 * k - 0.5 * f, z=1.25 * f + 0.1 * i, el=0.6 * k - 0.2 * f)
    extras(P, t, 1.0 - f)
    y = -0.45 * k - (0.95 - 0.45 - 0.13) * f
    return P, (0, y, 0.18 * f)


def clips(m, style):
    st = dict(arms='down', twitch=0.35, limp=0.0, gait='walk', attack='claw', special='scream', tilt=0.0, jaw=0.0)
    st.update(style)
    seed = m.s['seed'] * 31 + 5
    gait = {'walk': pose_walk, 'crawl': pose_crawl, 'float': pose_float}[st['gait']]

    def clip(fn, dur, fps=20, loop=True, **kw):
        n = max(2, int(dur * fps) + 1)
        times, poses, root = [], [], []
        for i in range(n):
            t = i / (n - 1)
            tt = t if (not loop or i < n - 1) else 0.0
            P, r = fn(tt, st, seed, **kw)
            times.append(t * dur); poses.append(P); root.append(r)
        return times, poses, root

    return {
        'idle': clip(pose_idle, 3.2),
        'walk': clip(gait, 1.6 if st['gait'] == 'float' else 1.15, **({} if gait is pose_walk else {})),
        'run': clip(lambda t, s, sd: gait(t, s, sd, run=True), 1.0 if st['gait'] == 'float' else 0.66),
        'attack': clip(pose_attack, 1.0, loop=False),
        'special': clip(pose_special, 2.4),
        'hit': clip(pose_hit, 0.55, loop=False),
        'death': clip(pose_death, 1.5, loop=False),
    }
