#!/usr/bin/env python3
"""python3 tools/build_audio.py <папка игры> [имена] — все звуки игры синтезом: голоса птиц, крылья, удары, среда, музыка."""
import multiprocessing as mp
import os
import subprocess
import sys

import numpy as np
from scipy.signal import butter, fftconvolve, sosfilt

SR = 44100
rng = np.random.default_rng(7)


def T(d):
    return np.arange(int(d * SR)) / SR


def bp(x, lo, hi, o=2):
    lo, hi = max(lo, 15), min(hi, SR * .49); return sosfilt(butter(o, [lo, hi], "band", fs=SR, output="sos"), x)


def lp(x, f, o=2):
    return sosfilt(butter(o, f, fs=SR, output="sos"), x)


def noise(d):
    return rng.standard_normal(int(d * SR))


def curve(d, pts):
    """Кусочно-гладкая кривая: [(доля, значение), …]."""
    x, y = zip(*pts); t = np.linspace(0, 1, int(d * SR)); return np.interp(t, x, y)


def env(d, a=.01, r=.1, p=1.):
    t = T(d); return np.minimum(1, t / a) * np.minimum(1, np.maximum(d - t, 0) / r) ** p


def voice(d, f, harm=(1,), vib=0., vr=6., jit=0., rough=0., breath=0.):
    """Тон с гармониками, вибрато, дрожью и хрипом — основа всех птичьих голосов."""
    n = int(d * SR); f = np.asarray(f) * np.ones(n); t = np.arange(n) / SR
    if jit: f = f * (1 + jit * lp(rng.standard_normal(n), 40) * 25)
    f = f * (1 + vib * np.sin(2 * np.pi * vr * t)); ph = 2 * np.pi * np.cumsum(f) / SR
    x = sum(a * np.sin(ph * (k + 1)) for k, a in enumerate(harm))
    if rough: x = x * (1 - rough + rough * (np.sin(ph * .5) > 0)) * (1 + rough * .8 * lp(rng.standard_normal(n), 220) * 6)
    if breath: x = x + breath * bp(rng.standard_normal(n), 1500, 9000)
    return x


def put(o, x, at, g=1.):
    i = int(at * SR); n = min(len(x), len(o) - i)
    if n > 0: o[i:i + n] += x[:n] * g


def hall(x, d=1.6, mix=.25, dark=5000):
    n = int(d * SR); w = 1 if x.ndim == 1 else x.shape[1]; out = []
    X = np.pad(x if x.ndim == 2 else x[:, None], ((0, n), (0, 0)))
    for c in range(max(w, 1)):
        ir = lp(rng.standard_normal(n), dark) * np.exp(-np.linspace(0, 6.5, n)); ir /= np.sqrt((ir ** 2).sum()); out.append(X[:, c] * (1 - mix) + fftconvolve(X[:, c], ir)[:len(X)] * mix)
    o = np.stack(out, -1); return o[:, 0] if x.ndim == 1 else o


def calls():
    C = {}
    def seq(n, gap, f, d):
        o = np.zeros(int((n * gap + d + .1) * SR))
        for i in range(n): put(o, f(i), i * gap, .7 + .3 * np.sin(np.pi * (i + .5) / n))
        return o
    H = (1, .7, .45, .3, .2, .12)
    C["falcon"] = seq(7, .13, lambda i: voice(.11, curve(.11, [(0, 1700), (.3, 2500), (1, 1900)]), H, rough=.45, jit=.02) * env(.11, .008, .05), .11)
    C["hummer"] = seq(9, .055, lambda i: voice(.04, curve(.04, [(0, 7800 - i * 120), (1, 6200)]), (1, .3)) * env(.04, .003, .03), .04)
    C["eagle"] = np.concatenate([voice(.9, curve(.9, [(0, 1900), (.15, 2900), (.6, 2500), (1, 1700)]), H, vib=.02, vr=18, rough=.35, jit=.015, breath=.08) * env(.9, .02, .5), seq(3, .16, lambda i: voice(.12, curve(.12, [(0, 2600), (1, 1900)]), H, rough=.4) * env(.12, .01, .06), .12) * .7])
    C["owl"] = np.concatenate([voice(.42, curve(.42, [(0, 330), (.4, 372), (1, 330)]), (1, .18, .05), breath=.01) * env(.42, .07, .2), np.zeros(int(.12 * SR)), voice(.6, curve(.6, [(0, 340), (.3, 380), (1, 300)]), (1, .18, .05), breath=.01) * env(.6, .08, .35)])
    C["barnowl"] = (voice(1.1, curve(1.1, [(0, 1500), (.2, 2700), (.8, 2900), (1, 2000)]), H, rough=.7, jit=.05, breath=.5) + bp(noise(1.1), 1800, 5200) * 1.2) * env(1.1, .06, .25)
    C["raven"] = seq(3, .34, lambda i: voice(.27, curve(.27, [(0, 330), (.3, 420), (1, 300)]), (1, .9, .9, .8, .7, .6, .5, .4, .3), rough=.75, jit=.03, breath=.1) * env(.27, .02, .08), .27)
    C["magpie"] = seq(9, .075, lambda i: (voice(.055, 1500, H, rough=.8, jit=.06) + bp(noise(.055), 1500, 6000)) * env(.055, .004, .025), .055)
    C["gull"] = seq(4, .27, lambda i: voice(.24, curve(.24, [(0, 700), (.25, 1250), (1, 820)]), H, rough=.35, jit=.01) * env(.24, .02, .1), .24)
    C["kingfisher"] = seq(6, .12, lambda i: voice(.09, curve(.09, [(0, 5600), (.5, 6900), (1, 5800)]), (1, .25)) * env(.09, .008, .05), .09)
    C["toucan"] = seq(3, .42, lambda i: voice(.32, curve(.32, [(0, 620), (.5, 780), (1, 560)]), H, rough=.55, jit=.02) * env(.32, .04, .1), .32)
    C["macaw"] = seq(3, .36, lambda i: voice(.30, curve(.30, [(0, 800), (.2, 1300), (1, 700)]), (1, 1, .9, .8, .6, .5, .4), rough=.8, jit=.07, breath=.4) * env(.30, .015, .1), .30)
    C["flamingo"] = seq(5, .17, lambda i: voice(.14, curve(.14, [(0, 420), (.3, 540), (1, 400)]), H, rough=.65, jit=.02) * env(.14, .015, .05), .14)
    C["peacock"] = np.concatenate([voice(.6, curve(.6, [(0, 700), (.35, 1250), (.7, 1150), (1, 620)]), H, rough=.25, jit=.01) * env(.6, .04, .18), voice(.7, curve(.7, [(0, 750), (.3, 1320), (.7, 1100), (1, 560)]), H, rough=.25, jit=.01) * env(.7, .04, .25)])
    C["swan"] = np.concatenate([voice(.5, curve(.5, [(0, 300), (.4, 480), (1, 330)]), H, rough=.5, breath=.1) * env(.5, .05, .2), bp(noise(.5), 1200, 6000) * env(.5, .1, .3) * .8])
    C["pelican"] = seq(3, .28, lambda i: voice(.24, 190 - i * 12, (1, .9, .8, .7, .5, .4, .3), rough=.8, jit=.03) * env(.24, .03, .1), .24)
    C["swift"] = voice(.8, curve(.8, [(0, 5200), (.2, 6200), (1, 4300)]), (1, .5, .2), vib=.05, vr=42, jit=.01) * env(.8, .04, .3)
    C["woodpecker"] = seq(17, .05, lambda i: (bp(noise(.035), 700, 2600) * 2 + voice(.035, 950, (1, .4))) * np.exp(-T(.035) * 120), .035)
    C["crane"] = np.concatenate([voice(.45, curve(.45, [(0, 640), (.3, 900), (1, 820)]), H, vib=.03, vr=24, rough=.35) * env(.45, .03, .1), voice(.75, curve(.75, [(0, 900), (.4, 1000), (1, 720)]), H, vib=.04, vr=22, rough=.3) * env(.75, .03, .35)])
    C["condor"] = (bp(noise(1.), 500, 3200) * 1.4 + voice(1., 150, H, rough=.9, jit=.05) * .8) * env(1., .12, .5)
    C["puffin"] = seq(2, .5, lambda i: voice(.42, curve(.42, [(0, 210), (.5, 270), (1, 190)]), (1, .8, .6, .5, .3), rough=.5, jit=.02) * env(.42, .08, .16), .42)
    ly = np.zeros(int(1.7 * SR)); put(ly, voice(.3, curve(.3, [(0, 2200), (.5, 4200), (1, 2600)]), (1, .3)) * env(.3, .02, .1), 0); put(ly, (bp(noise(.03), 2000, 8000)) * np.exp(-T(.03) * 150) * 3, .42); put(ly, bp(noise(.05), 2500, 9000) * np.exp(-T(.05) * 90) * 3, .50)
    for i in range(5): put(ly, voice(.1, curve(.1, [(0, 3000 + 500 * i), (1, 4200 + 300 * i)]), (1, .3)) * env(.1, .01, .04), .68 + i * .12)
    put(ly, voice(.35, curve(.35, [(0, 5200), (1, 2400)]), (1, .3), vib=.04, vr=30) * env(.35, .02, .15), 1.32); C["lyrebird"] = ly
    C["sparrow"] = seq(3, .13, lambda i: voice(.08, curve(.08, [(0, 3600), (.4, 4800), (1, 3500)]), (1, .4, .15)) * env(.08, .006, .04), .08)
    C["boss"] = (voice(2.2, curve(2.2, [(0, 180), (.15, 420), (.6, 340), (1, 110)]), (1, 1, .9, .9, .7, .6, .5, .4, .3), rough=.6, jit=.03, breath=.5) + bp(noise(2.2), 200, 1800) * 1.2) * env(2.2, .06, .9)
    return {"call_" + k: hall(v, 1.4, .22) for k, v in C.items()}


def sfx():
    R = {}
    wh = lambda d, a, b, q=1.6, p=.4: sum(bp(noise(d), f / q, f * q) * w for f, w in ((a, curve(d, [(0, 1), (1, 0)])), ((a * b) ** .5, curve(d, [(0, 0), (.5, 1), (1, 0)])), (b, curve(d, [(0, 0), (1, 1)])))) * env(d, d * p, d * (1 - p))
    thump = lambda d, f0, f1, k: np.sin(2 * np.pi * np.cumsum(f1 + (f0 - f1) * np.exp(-T(d) * k)) / SR) * np.exp(-T(d) * 5 / d)
    bell = lambda f, d=1.2, h=((1, 1), (2.01, .5), (3.02, .25), (4.6, .12)): sum(a * np.sin(2 * np.pi * f * m * T(d)) * np.exp(-T(d) * (3 + 2.5 * m) / d) for m, a in h)
    pluck = lambda f, d=.9: sum((.75 ** k) * np.sin(2 * np.pi * f * k * T(d)) * np.exp(-T(d) * (4 + 2.2 * k)) for k in range(1, 8))
    def arp(fs, gap, d=.9, g=pluck):
        o = np.zeros(int((gap * len(fs) + d) * SR))
        for i, f in enumerate(fs): put(o, g(f, d), i * gap)
        return o
    R["flap"] = wh(.22, 260, 900, 1.8, .35); R["flap_big"] = wh(.42, 90, 420, 2.0, .4) + thump(.42, 80, 45, 9) * .5
    R["hit"] = thump(.18, 260, 80, 30) + bp(noise(.18), 900, 4200) * np.exp(-T(.18) * 38) * .9
    R["hit_heavy"] = thump(.45, 190, 38, 14) * 1.4 + bp(noise(.45), 300, 2600) * np.exp(-T(.45) * 17)
    R["crit"] = R["hit_heavy"] + np.pad(bell(1320, .4) * .5, (0, max(0, len(R["hit_heavy"]) - int(.4 * SR))))[:len(R["hit_heavy"])]
    R["shot"] = wh(.26, 1500, 500, 1.5, .1); R["dash"] = wh(.5, 300, 1900, 1.8, .3) * 1.2
    d = 1.5; R["dive"] = (bp(noise(d), 500, 1300) * curve(d, [(0, .1), (.8, 1), (1, 0)]) + voice(d, curve(d, [(0, 500), (.85, 2100), (1, 2300)]), (1, .3)) * curve(d, [(0, 0), (.8, .25), (1, 0)]))
    R["boom"] = thump(1.1, 130, 28, 6) * 1.6 + lp(noise(1.1), 900) * np.exp(-T(1.1) * 6) * 1.4
    sp = bp(noise(.9), 700, 7000) * np.exp(-T(.9) * 6)
    for i in range(26): f = rng.uniform(500, 1800); put(sp, np.sin(2 * np.pi * np.cumsum(curve(.05, [(0, f), (1, f * 1.7)])) / SR) * env(.05, .004, .04), rng.uniform(.05, .8), .3)
    R["splash"] = sp + np.pad(thump(.4, 120, 50, 12), (0, int(.9 * SR) - int(.4 * SR)))
    ic = np.zeros(int(1.1 * SR))
    for i in range(22): put(ic, bell(rng.uniform(2200, 6200), .35), rng.uniform(0, .6) ** 1.3, .3)
    R["ice"] = ic + bp(noise(1.1), 3000, 9000) * np.exp(-T(1.1) * 7) * .5
    R["fire"] = lp(noise(.9), 1400) * (1 + .7 * lp(noise(.9), 30) * 25) * env(.9, .05, .6) * 1.3; R["wind"] = wh(1.3, 250, 900, 1.7, .4) * 1.2
    R["heal"] = hall(arp([523, 659, 784, 1047], .07, 1., bell), 1.2, .3); R["shield"] = hall(bell(392, 1.) + bell(588, 1.) * .7 + np.pad(wh(.4, 400, 1800), (0, int(.6 * SR))) * .5, 1., .3)
    R["buff"] = hall(arp([440, 554, 659], .05, .7), .8, .25); R["debuff"] = hall(arp([330, 277, 220], .07, .7), .8, .25)
    R["sonic"] = sum(voice(.7, curve(.7, [(0, f * 1.5), (1, f)]), (1, .6, .4), vib=.05, vr=28, rough=.3) for f in (620, 925)) * env(.7, .01, .5)
    R["stun"] = hall(arp([1568, 1318, 1568, 1318], .08, .4, bell), .5, .2); R["invis"] = hall(wh(.7, 3000, 500, 1.4, .5), 1., .4)
    R["coin"] = arp([1760, 2349], .045, .35, bell) * .8; R["buy"] = arp([880, 1175, 1760], .05, .5, bell)
    R["error"] = arp([196, 174], .09, .25); R["click"] = (thump(.06, 900, 300, 80) + bp(noise(.06), 1800, 5000) * np.exp(-T(.06) * 130) * .7); R["hover"] = bp(noise(.05), 2500, 7000) * np.exp(-T(.05) * 100) * .6 + bell(2100, .05) * .15
    R["level"] = hall(arp([392, 523, 659, 784, 1047], .08, 1.2), 1.6, .35); R["rune"] = hall(arp([659, 988, 1319], .06, 1., bell), 1.4, .35)
    R["kill"] = hall(arp([523, 784, 1047], .06, .9) + np.pad(thump(.5, 160, 45, 10), (0, int((.18 + .9) * SR) - int(.5 * SR))), 1., .25); R["death"] = hall(arp([392, 330, 262, 196], .14, 1.1), 1.6, .35)
    def horn(fs, d):
        t = T(d); return sum(lp(sum(np.sin(2 * np.pi * f * k * t * (1 + .0006 * np.sin(5 * t))) / k for k in range(1, 12)), 1600) for f in fs) * env(d, .09, .6)
    R["horn"] = hall(horn((147, 220, 294), 2.4), 2.4, .4, 3500)
    vic = np.zeros(int(4.4 * SR)); [put(vic, horn(c, l), a) for c, a, l in (((196, 294, 392), 0, .8), ((220, 330, 440), .7, .8), ((262, 392, 523, 659), 1.4, 2.8))]; put(vic, arp([523, 659, 784, 1047, 1319], .1, 1.6, bell), 1.5, .8); R["victory"] = hall(vic, 2.6, .4)
    dft = np.zeros(int(4.2 * SR)); [put(dft, horn(c, l), a) for c, a, l in (((220, 262, 330), 0, 1.1), ((196, 233, 294), 1., 1.1), ((147, 175, 220), 2., 2.1))]; R["defeat"] = hall(dft, 2.6, .4, 2500)
    fall = lp(noise(2.2), 1600) * np.exp(-T(2.2) * 2.4) * 1.3 + thump(2.2, 90, 26, 3) * 1.6
    for i in range(30): put(fall, bp(noise(.06), 500, 3500) * np.exp(-T(.06) * 70), rng.uniform(0, 1.5) ** 1.2, rng.uniform(.4, 1.6))
    R["tower_fall"] = hall(fall, 1.8, .3); R["tower_shot"] = hall(bell(523, .6) * .5 + np.pad(wh(.3, 500, 1600), (0, int(.3 * SR))), .8, .25)
    return R


def loopify(x, f=2.):
    """Бесшовная петля: конец плавно переходит в начало."""
    n = int(f * SR); k = np.sin(np.linspace(0, np.pi / 2, n)) ** 2; k = k[:, None] if x.ndim == 2 else k
    y = x[:-n].copy(); y[:n] = x[:n] * k + x[-n:] * (1 - k); return y


def ambient(kind):
    D = 34.; n = int(D * SR); t = T(D); o = np.zeros((n, 2)); C = CALLS = calls()
    slow = lambda per, lo, hi: lo + (hi - lo) * (.5 + .5 * np.sin(2 * np.pi * t / per + rng.uniform(0, 6)))
    def wind(lo, hi, g):
        for c in range(2): o[:, c] += (bp(noise(D), lo, hi) * slow(11.3, .3, 1) + bp(noise(D), hi, hi * 2.6) * slow(7.1, 0, .35)) * g
    def birds(names, cnt, g):
        for _ in range(cnt):
            x = lp(C["call_" + names[rng.integers(len(names))]], rng.uniform(2200, 6500)); x = hall(x, 2., .5, 3500); x = x / np.abs(x).max(); p = rng.uniform(.1, .9); a = rng.uniform(0, D - 3); k = g * rng.uniform(.3, 1)
            put(o[:, 0], x, a, k * (1 - p)); put(o[:, 1], x, a + .006, k * p)
    if kind == "alps": wind(120, 420, .5); birds(["sparrow", "falcon", "raven", "sparrow", "sparrow"], 13, .16)
    if kind == "amazon":
        wind(150, 380, .16)
        for f, r in ((4700, 23), (5600, 31), (3900, 17)):
            for c in range(2): o[:, c] += voice(D, f + c * 13, (1,)) * np.clip(np.sin(2 * np.pi * r * t), 0, 1) ** 2 * slow(rng.uniform(5, 13), .0, 1) * .035
        birds(["macaw", "toucan", "kingfisher", "lyrebird", "peacock", "sparrow"], 26, .22)
    if kind == "coast":
        wind(140, 480, .22)
        for a in np.arange(-3, D, 5.1):
            for c in range(2):
                w = bp(noise(7.), 180, 2600) * curve(7., [(0, 0), (.3, 1), (.45, .55), (1, 0)]) * .8; i = int(max(a, 0) * SR); s = int(max(-a, 0) * SR); m = min(len(w) - s, n - i); o[i:i + m, c] += w[s:s + m]
        birds(["gull", "gull", "puffin"], 12, .16)
    if kind == "canyon": wind(90, 330, .6); birds(["falcon", "eagle", "raven"], 6, .12); o += (voice(D, 4300, (1,)) * np.clip(np.sin(2 * np.pi * 14 * t), 0, 1) ** 3 * slow(9, 0, .035))[:, None]
    if kind == "taiga":
        wind(130, 520, .42)
        for c in range(2): o[:, c] += bp(noise(D), 600, 2400) * .07 * (1 + .5 * lp(noise(D), 9) * 40)
        birds(["owl", "woodpecker", "raven", "sparrow", "crane"], 13, .17)
    if kind == "under":                                                                  # под водой: глухой гул, дальние волны и пузыри
        for c in range(2): o[:, c] += lp(noise(D), 170, 3) * 2.2 * slow(9.1, .5, 1) + bp(noise(D), 180, 420) * slow(5.3, 0, .30)
        for _ in range(120):
            f = rng.uniform(220, 780); k = rng.integers(2, 7); a = rng.uniform(0, D - 1); p = rng.uniform(.15, .85)
            for j in range(k):
                x = np.sin(2 * np.pi * np.cumsum(curve(.07, [(0, f), (1, f * 1.9)])) / SR) * env(.07, .008, .05) * .16; f *= rng.uniform(.9, 1.25); q = a + j * rng.uniform(.04, .11); put(o[:, 0], x, q, 1 - p); put(o[:, 1], x, q, p)
    return loopify(o)


def music(kind):
    """Простая оркестровка: струнные подушки, флейта, арфа, барабаны."""
    bpm = 76 if kind == "menu" else 104; beat = 60 / bpm; bars = 24 if kind == "menu" else 32; D = bars * 4 * beat + 3; o = np.zeros((int(D * SR), 2))
    hz = lambda m: 440 * 2 ** ((m - 69) / 12)
    prog = [(50, 57, 62, 66), (47, 54, 59, 62), (43, 50, 55, 59), (45, 52, 57, 61)] if kind == "menu" else [(50, 57, 62, 65), (46, 53, 58, 62), (41, 48, 53, 57), (48, 55, 60, 64)]
    scale = [62, 64, 66, 69, 71, 74, 76, 78, 81] if kind == "menu" else [62, 64, 65, 67, 69, 72, 74, 76, 77]
    def pad(m, d, g, a, p):
        t = T(d)
        for c, dt in ((0, .9985), (1, 1.0015)):
            x = sum(np.sin(2 * np.pi * hz(m) * dt * k * t + k) / k ** 1.25 for k in range(1, 9)) + sum(np.sin(2 * np.pi * hz(m) * (2 - dt) * k * t) / k ** 1.3 for k in range(1, 7)); put(o[:, c], lp(x, 1500 if kind == "menu" else 2100) * env(d, .5 if kind == "menu" else .12, .6), a, g * (p if c else 1 - p) * 2)
    def flute(m, d, a, g=.15, p=.6):
        x = voice(d, hz(m), (1, .28, .1, .03), vib=.006, vr=5.2, breath=.05) * env(d, .06, .16); put(o[:, 0], x, a, g * (1 - p) * 2); put(o[:, 1], x, a, g * p * 2)
    def harp(m, a, g=.12, p=.4):
        t = T(1.6); x = sum(.7 ** k * np.sin(2 * np.pi * hz(m) * k * t) * np.exp(-t * (2.4 + 1.5 * k)) for k in range(1, 7)); put(o[:, 0], x, a, g * (1 - p) * 2); put(o[:, 1], x, a, g * p * 2)
    def drum(a, f, g, d=.7):
        t = T(d); x = np.sin(2 * np.pi * np.cumsum(f * (1 + 1.4 * np.exp(-t * 28))) / SR) * np.exp(-t * 7) + bp(noise(d), 200, 1600) * np.exp(-t * 30) * .4; put(o[:, 0], x, a, g); put(o[:, 1], x, a + .002, g)
    pos = 4
    for b in range(bars):
        a = b * 4 * beat; ch = prog[(b // (2 if kind == "menu" else 1)) % 4]; sec = b // 8
        for i, m in enumerate(ch):
            if kind == "menu" and b % 2 == 0: pad(m, 8 * beat + .5, .05, a, .3 + .13 * i)
            elif kind != "menu": pad(m, 4 * beat + .15, .04, a, .3 + .13 * i)
        for i in range(8):
            if kind == "menu": harp(ch[(i * 3) % 4] + 12 * (1 + (i % 3 == 2)), a + i * beat / 2, .07 + .03 * (i % 4 == 0), .3 + .05 * i)
            else:
                for k in range(2):
                    m = ch[(0, 2, 1, 3)[(i + k) % 4]]; t = T(.2); x = lp(sum(np.sin(2 * np.pi * hz(m) * h * t) / h for h in range(1, 10)), 1800) * env(.2, .008, .12); put(o[:, k], x, a + (i + k * .5) * beat / 2, .10 + .05 * (i % 4 == 0))
        if (kind == "menu" and sec != 0) or (kind != "menu" and sec in (1, 3)):
            q = 0.
            while q < 4:
                l = [1, 1, 2, .5, .5, 1.5][rng.integers(6)]; l = min(l, 4 - q); pos = int(np.clip(pos + rng.integers(-2, 3), 0, len(scale) - 1))
                if q == 0: pos = min(range(len(scale)), key=lambda z: (min((scale[z] - m) % 12 for m in ch), abs(z - pos)))
                if rng.random() < .85: flute(scale[pos] + (12 if kind != "menu" and sec == 3 else 0), l * beat * .95 + .08, a + q * beat, .11 if kind == "menu" else .13)
                q += l
        if kind != "menu":
            for q, f, g in ((0, 58, .75), (1.5, 58, .4), (2, 82, .45), (3, 58, .5), (3.5, 82, .35)): drum(a + q * beat, f, g * (.6 if sec == 0 else 1))
            if b % 8 == 7: [drum(a + (2 + i / 4) * beat, 70 + i * 6, .25 + .05 * i, .4) for i in range(8)]
        elif sec == 2 and b % 2 == 0: drum(a, 55, .3, 1.2)
    o = hall(o, 2.6, .34, 4200); L = int(bars * 4 * beat * SR); y = o[:L].copy(); tail = o[L:L * 2]; y[:len(tail)] += tail; return y


def save(name, x, out, peak=.86, q=5):
    x = np.asarray(x, float); x = x - x.mean(0); x = np.tanh(x / np.abs(x).max() * 1.35); x = x / np.abs(x).max() * peak
    f = 40
    if not name.startswith(("amb_", "music_")): x[-f * 8:] = (x[-f * 8:].T * np.linspace(1, 0, f * 8)).T
    raw = (x * 32767).astype("<i2").tobytes()
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-f", "s16le", "-ar", str(SR), "-ac", str(1 if x.ndim == 1 else 2), "-i", "-", "-c:a", "libvorbis", "-q:a", str(q), f"{out}/{name}.ogg"], input=raw, check=True)
    return name, round(len(x) / SR, 2)


def job(a):
    k, out = a; global rng; rng = np.random.default_rng(sum(map(ord, k)))
    if k == "calls": return [save(n, x, out) for n, x in calls().items()]
    if k == "sfx": return [save(n, x, out) for n, x in sfx().items()]
    if k.startswith("amb_"): return [save(k, ambient(k[4:]), out, .6, 4)]
    return [save(k, music(k[6:]), out, .72, 5)]


if __name__ == "__main__":
    out = os.path.join(sys.argv[1], "audio"); os.makedirs(out, exist_ok=True)
    J = sys.argv[2:] or ["music_battle", "music_menu", "calls", "sfx"] + ["amb_" + m for m in ("alps", "amazon", "coast", "canyon", "taiga", "under")]
    with mp.Pool(4) as p:
        r = sum(p.map(job, [(j, out) for j in J], 1), [])
    print(len(r), "звуков,", round(sum(os.path.getsize(f"{out}/{n}.ogg") for n, _ in r) / 1e6, 1), "МБ")
