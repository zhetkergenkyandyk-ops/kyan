#!/usr/bin/env python3
"""Процедурный звук для «Ловкость рук»: музыка (вечеринка, напряжение, меню), гул толпы и эффекты. Только numpy."""
import os, wave
import numpy as np

SR = 32000
OUT = os.path.join(os.path.dirname(__file__), '..', 'game', 'audio')
os.makedirs(OUT, exist_ok=True)
rng = np.random.default_rng(11)


def save(name, x, stereo=None):
    if stereo is not None:
        data = np.stack([x, stereo], 1)
    else:
        data = x[:, None]
    peak = np.max(np.abs(data)) + 1e-9
    data = data / peak * 0.89
    pcm = (data * 32767).astype('<i2')
    with wave.open(os.path.join(OUT, name), 'wb') as w:
        w.setnchannels(data.shape[1]); w.setsampwidth(2); w.setframerate(SR); w.writeframes(pcm.tobytes())
    print(name, f'{len(x) / SR:.1f} c')


def t_(sec): return np.arange(int(sec * SR)) / SR
def midi(n): return 440.0 * 2 ** ((n - 69) / 12)


def env(n, a=0.005, d=0.3, s=0.0, r=0.05, total=None):
    total = total or n
    e = np.zeros(total)
    ia, idd = int(a * SR), int(d * SR)
    e[:ia] = np.linspace(0, 1, max(ia, 1))[:min(ia, total)]
    end = min(total, ia + idd)
    e[ia:end] = np.linspace(1, s, max(idd, 1))[:end - ia]
    e[end:] = s
    ir = int(r * SR)
    if ir and total > ir: e[-ir:] *= np.linspace(1, 0, ir)
    return e


def lowpass(x, cut):
    a = np.exp(-2 * np.pi * cut / SR)
    y = np.empty_like(x); acc = 0.0
    # быстрый однополюсный фильтр через lfilter-подобную рекурсию
    from itertools import accumulate
    y = np.array(list(accumulate(x * (1 - a), lambda p, v: p * a + v)))
    return y


def reverb(x, wet=0.3, length=1.6):
    n = int(length * SR)
    ir = rng.standard_normal(n) * np.exp(-np.linspace(0, 7, n))
    ir[0] = 0
    y = fft_conv(x, ir)
    y = y / (np.max(np.abs(y)) + 1e-9) * np.max(np.abs(x))
    return x * (1 - wet) + y * wet


def fft_conv(x, h):
    n = len(x) + len(h)
    N = 1 << (n - 1).bit_length()
    y = np.fft.irfft(np.fft.rfft(x, N) * np.fft.rfft(h, N), N)
    return y[:len(x)]


def epiano(f, dur, vel=1.0):
    t = t_(dur)
    m = np.sin(2 * np.pi * f * 14 * t) * np.exp(-t * 6) * 1.2
    x = np.sin(2 * np.pi * f * t + m) * np.exp(-t * 1.6) + 0.3 * np.sin(2 * np.pi * f * 2 * t) * np.exp(-t * 3)
    return x * vel * env(len(t), 0.003, dur, 0.0, 0.05)


def loop_fix(x, fade=0.4):
    """Склейка хвоста с началом, чтобы петля была бесшовной."""
    n = int(fade * SR)
    head = x[:n].copy()
    x[:n] = head * np.linspace(0, 1, n) + x[-n:] * np.linspace(1, 0, n)
    return x[:-n]


# ---------------- музыка вечеринки: лаунж-джаз ----------------
def party():
    bpm = 104; beat = 60 / bpm; bars = 16; L = int(bars * 4 * beat * SR) + SR
    x = np.zeros(L); y = np.zeros(L)
    prog = [(50, [62, 65, 69, 72]), (55, [62, 65, 67, 71]), (48, [60, 64, 67, 71]), (57, [61, 64, 67, 69])]  # Dm9 G13 Cmaj7 A7
    for bar in range(bars):
        root, ch = prog[bar % 4]
        t0 = int(bar * 4 * beat * SR)
        # аккорды электропиано
        for k, n in enumerate(ch):
            for hit in (0, 2.5):
                s = epiano(midi(n), beat * 2.2, 0.22)
                i = t0 + int((hit * beat + k * 0.012) * SR)
                x[i:i + len(s)] += s[:L - i] * (0.8 + 0.4 * (k % 2)); y[i:i + len(s)] += s[:L - i] * (1.2 - 0.4 * (k % 2))
        # шагающий бас
        walk = [root, root + 7, root + 12, root + 10] if bar % 2 == 0 else [root, root + 3, root + 5, root + 6]
        for b, n in enumerate(walk):
            tt = t_(beat * 0.95); f = midi(n - 12)
            s = (np.sin(2 * np.pi * f * tt) + 0.3 * np.sin(4 * np.pi * f * tt)) * np.exp(-tt * 3) * 0.55
            i = t0 + int(b * beat * SR); x[i:i + len(s)] += s; y[i:i + len(s)] += s
        # щётки и райд
        for b in range(8):
            i = t0 + int(b * beat / 2 * SR) + (int(0.04 * SR) if b % 2 else 0)
            n = int(0.12 * SR)
            s = rng.standard_normal(n) * np.exp(-np.linspace(0, 8, n)) * (0.07 if b % 2 else 0.1)
            x[i:i + n] += s * 0.7; y[i:i + n] += s
            ride = np.sin(2 * np.pi * 5200 * t_(0.25)) * rng.standard_normal(int(0.25 * SR)) * np.exp(-t_(0.25) * 14) * 0.05
            y[i:i + len(ride)] += ride
        for b in (0, 2):
            i = t0 + int(b * beat * SR); tt = t_(0.25)
            k = np.sin(2 * np.pi * (55 + 60 * np.exp(-tt * 30)) * tt) * np.exp(-tt * 14) * 0.35
            x[i:i + len(k)] += k; y[i:i + len(k)] += k
        # мелодия саксофона-синта на каждом втором такте
        if bar % 2 == 1:
            mel = [ch[-1] + 12, ch[-2] + 12, ch[1] + 12, ch[2] + 12]
            for j, n in enumerate(mel):
                d = beat * 0.9; tt = t_(d); f = midi(n)
                vib = 1 + 0.004 * np.sin(2 * np.pi * 5.5 * tt)
                ph = 2 * np.pi * np.cumsum(f * vib) / SR
                s = (np.sin(ph) + 0.4 * np.sin(2 * ph) + 0.2 * np.sin(3 * ph)) * env(len(tt), 0.04, 0.2, 0.7, 0.12) * 0.12
                i = t0 + int((j * beat) * SR); x[i:i + len(s)] += s * 0.6; y[i:i + len(s)] += s
    x = reverb(x, 0.25, 1.4); y = reverb(y, 0.25, 1.5)
    n = int(1.0 * SR)
    return loop_fix(x, 1.0), loop_fix(y, 1.0)


# ---------------- напряжение / тревога ----------------
def tension():
    dur = 24; t = t_(dur)
    pulse = (np.sin(2 * np.pi * 2.0 * t) > 0.6).astype(float)
    pulse = np.convolve(pulse, np.ones(200) / 200, 'same')
    drone = np.sin(2 * np.pi * 36.7 * t) * 0.5 + np.sin(2 * np.pi * 55 * t + 0.4 * np.sin(2 * np.pi * 0.2 * t)) * 0.3
    x = drone * (0.5 + 0.5 * pulse)
    # струнный кластер
    for n, p in [(62, 0), (63, 1.3), (69, 2.1)]:
        f = midi(n)
        x = x + np.sin(2 * np.pi * f * t + p) * 0.06 * (0.6 + 0.4 * np.sin(2 * np.pi * 0.11 * t + p))
    beat = 60 / 140
    for b in range(int(dur / beat)):
        i = int(b * beat * SR); tt = t_(0.2)
        k = np.sin(2 * np.pi * (48 + 80 * np.exp(-tt * 40)) * tt) * np.exp(-tt * 18) * (0.9 if b % 2 == 0 else 0.5)
        x[i:i + len(k)] += k[:len(x) - i]
        if b % 4 == 2:
            n = int(0.18 * SR); s = rng.standard_normal(n) * np.exp(-np.linspace(0, 6, n)) * 0.3
            x[i:i + n] += s[:len(x) - i]
    y = np.roll(x, 300)
    return loop_fix(reverb(x, 0.2)), loop_fix(reverb(y, 0.2))


# ---------------- меню: тёмный эмбиент и фортепиано ----------------
def menu():
    dur = 48; t = t_(dur)
    x = np.zeros(len(t)); y = np.zeros(len(t))
    for n, ph in [(38, 0), (45, 1), (50, 2), (57, 0.5), (64, 1.7)]:
        f = midi(n)
        a = 0.08 * (0.6 + 0.4 * np.sin(2 * np.pi * (0.03 + ph * 0.01) * t + ph))
        x += np.sin(2 * np.pi * f * t + ph) * a; y += np.sin(2 * np.pi * f * 1.002 * t + ph) * a
    notes = [74, 72, 69, 67, 69, 72, 76, 74, 69, 65, 67, 69, 62, 64, 65, 69]
    for i, n in enumerate(notes):
        s = epiano(midi(n), 3.0, 0.3)
        k = int((1.0 + i * 2.8) * SR)
        if k + len(s) < len(x): x[k:k + len(s)] += s * 0.9; y[k:k + len(s)] += s
    return loop_fix(reverb(x, 0.45, 2.5), 1.5), loop_fix(reverb(y, 0.45, 2.6), 1.5)


# ---------------- гул толпы ----------------
def crowd():
    dur = 20; t = t_(dur)
    x = np.zeros(len(t))
    for v in range(40):
        f0 = rng.uniform(95, 230)
        syl = rng.uniform(3, 6)
        amp = np.clip(np.sin(2 * np.pi * syl * t + rng.uniform(0, 6)) + rng.uniform(-0.6, 0.2), 0, 1)
        amp *= np.clip(np.sin(2 * np.pi * rng.uniform(0.05, 0.2) * t + rng.uniform(0, 6)) + 0.3, 0, 1)
        f = f0 * (1 + 0.08 * np.sin(2 * np.pi * rng.uniform(0.5, 2) * t))
        ph = 2 * np.pi * np.cumsum(f) / SR
        voice = np.sin(ph) + 0.5 * np.sin(2 * ph) + 0.35 * np.sin(3 * ph) + 0.2 * np.sin(5 * ph)
        x += voice * amp * rng.uniform(0.3, 1)
    noise = rng.standard_normal(len(t)) * 0.4
    x = x / 20 + np.convolve(noise, np.ones(30) / 30, 'same')
    # звон бокалов
    for _ in range(14):
        i = rng.integers(0, len(t) - SR)
        tt = t_(0.8)
        s = sum(np.sin(2 * np.pi * rng.uniform(2500, 4200) * m * tt) for m in (1, 2.76)) * np.exp(-tt * 7) * 0.25
        x[i:i + len(s)] += s
    y = np.roll(x, 5000)
    return loop_fix(reverb(x, 0.35)), loop_fix(reverb(y, 0.35))


# ---------------- эффекты ----------------
def sfx():
    out = {}
    tt = t_(0.35)
    n = rng.standard_normal(len(tt))
    sweep = np.sin(2 * np.pi * np.cumsum(1800 + 2600 * tt / 0.35) / SR)
    out['card_throw.wav'] = (n * 0.4 + sweep * 0.3) * np.sin(np.pi * tt / 0.35) ** 2
    tt = t_(0.12)
    out['card_hit.wav'] = (rng.standard_normal(len(tt)) * 0.6 + np.sin(2 * np.pi * 1900 * tt)) * np.exp(-tt * 45)
    tt = t_(1.6)
    n = rng.standard_normal(len(tt))
    out['smoke.wav'] = np.convolve(n, np.ones(25) / 25, 'same') * (np.exp(-tt * 2.5) * (1 - np.exp(-tt * 60))) * 3 + \
        np.sin(2 * np.pi * (70 + 90 * np.exp(-tt * 12)) * tt) * np.exp(-tt * 6) * 0.8
    tt = t_(1.6)
    f = 700 + 350 * (np.sin(2 * np.pi * 2.5 * tt) > 0)
    out['alarm.wav'] = np.sign(np.sin(2 * np.pi * np.cumsum(f) / SR)) * 0.35 * env(len(tt), 0.01, 1.5, 0.8, 0.1)
    tt = t_(0.5)
    out['spotted.wav'] = sum(np.sin(2 * np.pi * midi(n) * tt) for n in (74, 80, 86)) * np.exp(-tt * 5) * 0.4
    tt = t_(0.45)
    out['pickpocket.wav'] = np.convolve(rng.standard_normal(len(tt)), np.ones(12) / 12, 'same') * np.sin(np.pi * tt / 0.45) * 2 + \
        np.sin(2 * np.pi * 2400 * tt) * np.exp(-(tt - 0.38) ** 2 * 3000) * 0.5
    tt = t_(1.4)
    out['door.wav'] = (np.sin(2 * np.pi * 85 * tt) * 0.5 + np.convolve(rng.standard_normal(len(tt)), np.ones(40) / 40, 'same') * 3) * \
        env(len(tt), 0.05, 1.2, 0.6, 0.2) + np.sin(2 * np.pi * 1200 * tt) * np.exp(-tt * 30) * 0.5
    tt = t_(0.2)
    out['click.wav'] = np.sin(2 * np.pi * 1400 * tt) * np.exp(-tt * 40) * 0.6
    tt = t_(0.6)
    out['laser.wav'] = np.sin(2 * np.pi * np.cumsum(2400 - 1800 * tt / 0.6) / SR) * np.exp(-tt * 5) * 0.6
    tt = t_(0.35)
    out['woosh.wav'] = np.convolve(rng.standard_normal(len(tt)), np.ones(8) / 8, 'same') * np.sin(np.pi * tt / 0.35) * 1.5
    tt = t_(0.7)
    out['grab.wav'] = (np.sin(2 * np.pi * 110 * tt) * 0.6 + rng.standard_normal(len(tt)) * 0.3) * np.exp(-tt * 6)
    # джингл успеха и провала
    def jingle(notes, dur=2.6):
        x = np.zeros(int(dur * SR))
        for i, (n, at) in enumerate(notes):
            s = epiano(midi(n), dur - at, 0.6)
            k = int(at * SR); x[k:k + len(s)] += s[:len(x) - k]
        return reverb(x, 0.4, 1.8)
    out['success.wav'] = jingle([(62, 0), (66, 0.12), (69, 0.24), (74, 0.36), (78, 0.6), (81, 0.6)])
    out['fail.wav'] = jingle([(62, 0), (61, 0.35), (60, 0.7), (55, 1.05), (51, 1.05)], 3.0)
    out['swap.wav'] = jingle([(81, 0), (86, 0.1), (93, 0.2)], 1.6)
    for k, v in out.items(): save(k, v)


save('party.wav', *party())
save('tension.wav', *tension())
save('menu.wav', *menu())
save('crowd.wav', *crowd())
sfx()
