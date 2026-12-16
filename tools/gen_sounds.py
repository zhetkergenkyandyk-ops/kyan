#!/usr/bin/env python3
"""Синтез всех звуков «ЗАПИСЬ 0417» (без чужих сэмплов): выстрелы, затвор, шаги, ветер,
артиллерия, дрон, рация, сердцебиение, эмбиент-музыка. Запуск: python3 tools/gen_sounds.py game/snd"""
import os, sys, wave
import numpy as np
from scipy import signal

SR = 44100
OUT = sys.argv[1] if len(sys.argv) > 1 else 'game/snd'
os.makedirs(OUT, exist_ok=True)
R = np.random.default_rng(417)


def t(sec): return np.arange(int(SR * sec)) / SR
def noise(sec): return R.standard_normal(int(SR * sec))


def lp(x, f, o=2): b, a = signal.butter(o, min(f / (SR / 2), .99), 'low'); return signal.lfilter(b, a, x)
def hp(x, f, o=2): b, a = signal.butter(o, f / (SR / 2), 'high'); return signal.lfilter(b, a, x)
def bp(x, f1, f2, o=2): b, a = signal.butter(o, [f1 / (SR / 2), min(f2 / (SR / 2), .99)], 'band'); return signal.lfilter(b, a, x)


def env(n, a, d, curve=1.0):
    """атака a c, затухание экспонентой с постоянной d c"""
    tt = np.arange(n) / SR
    e = np.exp(-np.maximum(tt - a, 0) / d) ** curve
    if a > 0: e = np.where(tt < a, tt / a, e)
    return e


def reverb(x, size=1.2, mix=.35, damp=3000, pre=.012):
    """Простая «комнатная/полевая» реверберация: экспоненциально затухающий шум как импульсный отклик."""
    n = int(SR * size)
    ir = R.standard_normal(n) * np.exp(-np.arange(n) / SR / (size / 6.9))
    ir = lp(ir, damp)
    ir = np.concatenate([np.zeros(int(SR * pre)), ir]) / np.sqrt(np.sum(ir ** 2))
    wet = signal.fftconvolve(x, ir)[:len(x) + n]
    dry = np.concatenate([x, np.zeros(len(wet) - len(x))])
    return dry * (1 - mix) + wet * mix * .6


def save(name, x, peak=.89, loop=False):
    x = np.asarray(x, float)
    if loop:  # мягкий переход конца в начало
        f = int(SR * .25); x[:f] = x[:f] * np.linspace(0, 1, f) + x[-f:] * np.linspace(1, 0, f); x = x[:-f]
    else:
        f = int(SR * .004); x[-f:] *= np.linspace(1, 0, f)
    m = np.max(np.abs(x)) + 1e-9
    x = np.clip(x / m * peak, -1, 1)
    with wave.open(os.path.join(OUT, name + '.wav'), 'wb') as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR)
        w.writeframes((x * 32767).astype(np.int16).tobytes())
    print('  ', name, '%.2f c' % (len(x) / SR))


# ---------- выстрел своего автомата (близко, на улице) ----------
def rifle_shot(seed, dist=0.0):
    r = np.random.default_rng(seed)
    n = int(SR * 1.6)
    crack = r.standard_normal(n) * env(n, 0, .006)                          # дульная волна
    body = lp(r.standard_normal(n), 900) * env(n, .0005, .045) * 2.5         # «тело» выстрела
    thump = np.sin(2 * np.pi * (55 + 40 * np.exp(-t(1.6)[:n] * 30)) * t(1.6)[:n]) * env(n, .001, .06) * 1.8
    mech = bp(r.standard_normal(n), 2500, 6000) * env(n, .0, .01) * .3        # механика
    x = crack + body + thump + mech
    x = np.tanh(x * 1.5)
    if dist > 0:   # дальний: без верхов, больше эха
        x = lp(x, 2200 - dist * 1400) * .7
        return reverb(x, 2.4, .7, 1500, .05)
    return reverb(x, 1.8, .4, 3500)


# ---------- щелчок пули рядом (сверхзвук) ----------
def crack():
    n = int(SR * .5)
    x = hp(noise(.5), 1500) * env(n, 0, .004) * 1.5
    x += bp(noise(.5), 300, 1200) * env(n, .002, .03) * .3
    return reverb(x, .9, .4, 4000)


def click(freqs, dur=.08, nz=.4, seed=0):
    r = np.random.default_rng(seed)
    n = int(SR * dur); tt = np.arange(n) / SR
    x = sum(np.sin(2 * np.pi * f * tt) * np.exp(-tt / (dur / (3 + i))) for i, f in enumerate(freqs))
    x = x + hp(r.standard_normal(n), 2000) * env(n, 0, .004) * nz * 3
    return x


def seq(parts, total):
    out = np.zeros(int(SR * total))
    for at, s in parts:
        i = int(at * SR); out[i:i + len(s)] += s[:len(out) - i]
    return out


# ---------- перезарядка: отстёгнуть магазин, вставить, затвор ----------
def reload():
    mag_out = click([820, 1650, 3300], .12, .8, 1) + lp(noise(.12), 600) * env(int(SR * .12), 0, .02) * .5
    rub = bp(noise(.35), 400, 2500) * env(int(SR * .35), .1, .1) * .15
    mag_in = click([640, 1280, 2900, 4100], .15, 1.2, 2)
    bolt_back = click([1100, 2300, 4800], .09, 1.0, 3)
    bolt_fwd = click([700, 1500, 3600], .14, 1.4, 4)
    return reverb(seq([(0, mag_out), (.25, rub), (.85, mag_in), (1.45, bolt_back), (1.62, bolt_fwd)], 2.1), .5, .15, 5000)


# ---------- шаги по земле/траве ----------
def step(seed, surface='dirt'):
    r = np.random.default_rng(seed)
    n = int(SR * .35)
    heel = lp(r.standard_normal(n), 300) * env(n, .003, .03) * 2
    grit = bp(r.standard_normal(n), 1500, 7000) * env(n, .01, .06) * (.6 if surface == 'dirt' else .15)
    gr = r.standard_normal(n) * (r.random(n) > .996) * env(n, .02, .08)       # камешки, травинки
    wood = 0
    if surface == 'wood':
        tt = np.arange(n) / SR
        wood = (np.sin(2 * np.pi * 160 * tt) + .5 * np.sin(2 * np.pi * 410 * tt)) * env(n, .002, .05) * .8
    return heel + grit + bp(gr, 2000, 8000) * .8 + wood


# ---------- попадания ----------
def impact(kind, seed):
    r = np.random.default_rng(seed); n = int(SR * .4)
    if kind == 'dirt':
        x = lp(r.standard_normal(n), 1200) * env(n, 0, .02) * 2 + bp(r.standard_normal(n), 2000, 8000) * env(n, .01, .05) * .3
    elif kind == 'body':
        x = lp(r.standard_normal(n), 400) * env(n, .001, .04) * 3 + np.sin(2 * np.pi * 90 * t(.4)[:n]) * env(n, 0, .05)
    else:  # metal / concrete
        tt = t(.4)[:n]
        x = hp(r.standard_normal(n), 2500) * env(n, 0, .01) * 1.5 + sum(np.sin(2 * np.pi * f * tt) * env(n, 0, .08) * .3 for f in (1800, 2900, 4300))
    return reverb(x, .7, .3, 5000)


# ---------- ветер (петля) ----------
def wind(sec=24):
    x = noise(sec)
    m = lp(R.standard_normal(int(SR * sec)), 0.4, 1); m = (m - m.min()) / (np.ptp(m) + 1e-9)
    low = lp(x, 350) * (0.5 + m)
    gust = bp(noise(sec), 500, 1600) * (m ** 3) * .25
    whistle = bp(noise(sec), 1800, 2200, 4) * (m ** 4) * .1
    return low + gust + whistle


# ---------- далёкая артиллерия ----------
def boom(seed, far=True):
    r = np.random.default_rng(seed); n = int(SR * (4 if far else 3))
    x = lp(r.standard_normal(n), 140 if far else 400) * env(n, .01, .5 if far else .35) * 4
    x += lp(r.standard_normal(n), 60) * env(n, .05, 1.2) * 3
    if not far:
        x += r.standard_normal(n) * env(n, 0, .02) * 2
        x = np.tanh(x * 2)
    return reverb(x, 3.5, .6, 600 if far else 1500, .08)


# ---------- FPV-дрон (петля): пила с гармониками и плавающей частотой ----------
def drone(sec=4.0):
    tt = t(sec)
    wob = 1 + .03 * np.sin(2 * np.pi * .5 * tt) + .015 * np.sin(2 * np.pi * 3.1 * tt)
    ph = 2 * np.pi * np.cumsum(180 * wob) / SR
    x = sum((1 / k) * np.sin(k * ph + k * .3) for k in range(1, 18))
    ph2 = 2 * np.pi * np.cumsum(186 * wob) / SR
    x += .7 * sum((1 / k) * np.sin(k * ph2) for k in range(1, 12))
    x = hp(x, 120) + hp(noise(sec), 3000) * .08
    return x


# ---------- рация ----------
def radio_on():
    n = int(SR * .35); tt = np.arange(n) / SR
    beep = np.sin(2 * np.pi * 1400 * tt) * ((tt > .02) & (tt < .1))
    st = bp(noise(.35), 600, 4000) * env(n, 0, .12) * .6
    return beep * .5 + st


def radio_loop(sec=3):
    x = bp(noise(sec), 500, 3500) * .25
    crackle = R.standard_normal(int(SR * sec)) * (R.random(int(SR * sec)) > .998) * 2
    return x + hp(crackle, 1000)


# ---------- сердцебиение (петля, ~70 уд/мин) ----------
def heartbeat():
    period = .86; tot = period * 4
    out = np.zeros(int(SR * tot))
    for i in range(4):
        for dt, a in ((0, 1.0), (.18, .7)):
            n = int(SR * .2); tt = np.arange(n) / SR
            b = np.sin(2 * np.pi * (50 + 30 * np.exp(-tt * 40)) * tt) * env(n, .005, .04) * a
            j = int((i * period + dt) * SR); out[j:j + n] += b
    return lp(out, 200)


# ---------- звон в ушах после взрыва ----------
def tinnitus():
    tt = t(4.5)
    x = np.sin(2 * np.pi * 3900 * tt) * np.exp(-tt / 1.6) * .25 + lp(noise(4.5), 200) * np.exp(-tt / .4)
    return x


def dryfire(): return click([1800, 3700], .06, .6, 9)


def drone_hit():
    n = int(SR * 1.5)
    c = click([2200, 3700, 5100], .3, 1, 11)
    x = hp(noise(1.5), 1500) * env(n, 0, .02) * 2
    x[:len(c)] += c
    return reverb(x, 1.0, .3, 5000)


# ---------- эмбиент-музыка меню (тёмный пэд, петля) ----------
def music(sec=48):
    tt = t(sec)
    chords = [(55, 65.4, 82.4), (49, 61.7, 73.4), (43.65, 55, 65.4), (49, 58.3, 73.4)]   # Am, Gm, F, Gsus — минорная прогрессия
    seglen = sec / len(chords); out = np.zeros_like(tt)
    for i, ch in enumerate(chords):
        m = (tt >= i * seglen - 2) & (tt < (i + 1) * seglen + 2)
        local = tt[m] - i * seglen
        fade = np.clip(np.minimum(local + 2, (seglen + 2) - local) / 3, 0, 1)
        for f in ch:
            for det in (-.15, 0, .15):
                out[m] += np.sin(2 * np.pi * (f * 2 + det) * tt[m] + R.random() * 6) * fade * .2
                out[m] += np.sin(2 * np.pi * (f * 4 + det) * tt[m]) * fade * .05
    out = lp(out, 1200)
    pulse = np.sin(2 * np.pi * 27.5 * tt) * (np.sin(2 * np.pi * tt / 3.2) * .5 + .5) ** 4 * .6
    air = bp(noise(sec), 2000, 6000) * .015
    x = out + pulse + air
    return reverb(x, 4, .5, 2500)[:len(x)]


def stinger():
    """Удар-«стингер» для заставок глав."""
    n = int(SR * 5); tt = np.arange(n) / SR
    x = lp(noise(5), 120) * env(n, .005, .6) * 4 + np.sin(2 * np.pi * 36.7 * tt) * env(n, .01, 1.5) * 1.5
    x += sum(np.sin(2 * np.pi * f * tt) * env(n, .3, 1.8) * .15 for f in (220, 261.6, 329.6, 207.6))
    return reverb(np.tanh(x), 4, .5, 2000)


def ui_click(): return click([2400, 4800], .05, .3, 12) * .5


if __name__ == '__main__':
    print('Звуки →', OUT)
    for i in range(3): save('shot%d' % i, rifle_shot(100 + i))
    for i in range(3): save('enemy_shot%d' % i, rifle_shot(200 + i, dist=.6), .6)
    save('enemy_shot_near', rifle_shot(300, dist=.15), .8)
    save('crack', crack(), .7)
    save('reload', reload(), .7)
    save('dryfire', dryfire(), .5)
    for i in range(4): save('step%d' % i, step(400 + i), .35)
    for i in range(3): save('step_wood%d' % i, step(450 + i, 'wood'), .4)
    for i in range(2): save('hit_dirt%d' % i, impact('dirt', 500 + i), .5)
    for i in range(2): save('hit_body%d' % i, impact('body', 520 + i), .7)
    save('hit_hard', impact('hard', 540), .5)
    save('wind', wind(), .5, loop=True)
    for i in range(3): save('boom_far%d' % i, boom(600 + i), .8)
    save('explosion', boom(650, far=False), .98)
    save('drone', drone(), .6, loop=True)
    save('drone_hit', drone_hit(), .8)
    save('radio_on', radio_on(), .5)
    save('radio_loop', radio_loop(), .3, loop=True)
    save('heartbeat', heartbeat(), .8, loop=True)
    save('tinnitus', tinnitus(), .6)
    save('music_menu', music(), .7, loop=True)
    save('stinger', stinger(), .9)
    save('ui_click', ui_click(), .5)
