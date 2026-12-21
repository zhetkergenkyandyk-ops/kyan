"""Синтез всех звуков игры: петли моторов (i4 / v6 / v8), шины, удары, отсчёт, нитро, интерфейс, музыка меню и гонки."""
import numpy as np, wave, os, sys
SR = 44100
OUT = os.path.join(os.path.dirname(__file__), '..', 'game', 'audio')
os.makedirs(OUT, exist_ok=True)
rng = np.random.default_rng(3)

def save(name, x, stereo=False):
    x = np.asarray(x, np.float64)
    peak = np.max(np.abs(x)) or 1
    x = x / peak * 0.89
    if stereo and x.ndim == 1: x = np.stack([x, x], 1)
    ch = 2 if x.ndim == 2 else 1
    d = (np.clip(x, -1, 1) * 32767).astype('<i2')
    with wave.open(os.path.join(OUT, name), 'wb') as w:
        w.setnchannels(ch); w.setsampwidth(2); w.setframerate(SR); w.writeframes(d.tobytes())
    print(name, '%.1fs' % (len(x) / SR))

def lp(x, a):   # однополюсный ФНЧ
    from scipy.signal import lfilter
    return lfilter([a], [1, a - 1], x, axis=0)
def bp(x, lo, hi, order=2):
    from scipy.signal import butter, sosfilt
    return sosfilt(butter(order, [lo, hi], 'band', fs=SR, output='sos'), x, axis=0)
def hp(x, f, order=2):
    from scipy.signal import butter, sosfilt
    return sosfilt(butter(order, f, 'high', fs=SR, output='sos'), x, axis=0)
def lpf(x, f, order=2):
    from scipy.signal import butter, sosfilt
    return sosfilt(butter(order, f, 'low', fs=SR, output='sos'), x, axis=0)

def engine(name, cyl, base_rpm, char):
    """Бесшовная петля на холостых ~ base_rpm; в игре высота меняется pitch_scale.
    Импульсы зажигания с неравномерностью + резонанс выпуска + впуск."""
    turbo = char == 'i4t'
    if turbo: char = 'i4'
    dur = 2.0
    n = int(SR * dur)
    f_fire = base_rpm / 60 * cyl / 2          # частота вспышек
    # целое число вспышек в петле → бесшовность
    pulses = int(round(f_fire * dur)); f_fire = pulses / dur
    t = np.arange(n) / SR
    x = np.zeros(n)
    period = SR / f_fire
    pulse_len = int(period * 1.6)
    k = np.arange(pulse_len) / SR
    for i in range(pulses):
        st = int(i * period + rng.normal(0, period * 0.015))
        amp = 1.0 + 0.12 * np.sin(2 * np.pi * i / cyl) + rng.normal(0, 0.05)
        if char == 'v8' and i % 8 in (1, 6): amp *= 1.25         # «булькающий» кросс-план
        decay = np.exp(-k * (1200 if char == 'i4' else 900)) * amp
        ring = np.sin(2 * np.pi * k * (char == 'v8' and 180 or char == 'v6' and 230 or 290)) * decay
        thump = decay * (1 - k * 2000).clip(0)
        p = ring * 0.7 + thump * 1.2 + rng.normal(0, 0.15, pulse_len) * decay
        idx = (st + np.arange(pulse_len)) % n
        np.add.at(x, idx, p)
    # выпускная труба: гребенчатый резонанс
    d = int(SR / (char == 'v8' and 95 or char == 'v6' and 120 or 150))
    y = x.copy()
    for _ in range(2): y = y + 0.45 * np.roll(y, d)
    y = lpf(y, 2400 if char != 'i4' else 3200, 2)
    # впуск/механика
    mech = bp(rng.normal(0, 1, n), 1800, 5000) * 0.05
    whine = np.sin(2 * np.pi * f_fire * 4 * t) * 0.015
    out = y + mech + whine
    if turbo: out = out + np.sin(2 * np.pi * 3100 * t) * 0.03 + bp(rng.normal(0, 1, n), 2800, 3600) * 0.04
    # бесшовность: прогон фильтров по петле дважды
    out = np.concatenate([out, out])
    out = out[n:]
    fade = int(SR * 0.01)
    out[:fade] = out[:fade] * np.linspace(0, 1, fade) + out[-fade:] * np.linspace(1, 0, fade)
    save(name, out)

def skid():
    n = SR * 2
    x = rng.normal(0, 1, n)
    y = bp(x, 700, 2600, 3) + 0.6 * bp(x, 2600, 4200, 2)
    t = np.arange(n) / SR
    y *= 1 + 0.35 * np.sin(2 * np.pi * 9 * t) + 0.2 * np.sin(2 * np.pi * 23 * t)
    # тональный визг
    y += 0.25 * np.sin(2 * np.pi * (1350 + 40 * np.sin(2 * np.pi * 3 * t)) * t) * (1 + 0.5 * np.sin(2 * np.pi * 7 * t))
    y = np.concatenate([y, y])[n:]
    f = int(SR * 0.02); y[:f] = y[:f] * np.linspace(0, 1, f) + y[-f:] * np.linspace(1, 0, f)
    save('skid.wav', y)

def hit():
    n = int(SR * 0.9); t = np.arange(n) / SR
    thud = np.sin(2 * np.pi * (70 + 60 * np.exp(-t * 20)) * t) * np.exp(-t * 9)
    crunch = hp(rng.normal(0, 1, n), 900) * np.exp(-t * 14) * 0.6
    metal = sum(np.sin(2 * np.pi * f * t + rng.random() * 6) * np.exp(-t * d) for f, d in ((523, 7), (1170, 9), (1873, 12), (2611, 15))) * 0.12
    save('hit.wav', thud + crunch + metal)

def beep(name, f, dur):
    n = int(SR * dur); t = np.arange(n) / SR
    env = np.minimum(1, t * 200) * np.minimum(1, (dur - t) * 30)
    y = (np.sin(2 * np.pi * f * t) + 0.35 * np.sin(2 * np.pi * f * 2 * t) + 0.15 * np.sin(2 * np.pi * f * 3 * t)) * env
    save(name, y)

def nitro():
    n = int(SR * 1.6); t = np.arange(n) / SR
    x = rng.normal(0, 1, n)
    sweep = np.concatenate([[0], np.cumsum(np.full(n - 1, 1.0))])
    y = bp(x, 400, 6000, 2) * np.minimum(1, t * 12) * np.exp(-t * 1.4)
    y += 0.5 * lpf(x, 300) * np.exp(-t * 3)
    whoosh = np.sin(2 * np.pi * (200 + 900 * t) * t) * 0.15 * np.exp(-t * 2)
    save('nitro.wav', y + whoosh)

def click():
    n = int(SR * 0.08); t = np.arange(n) / SR
    save('click.wav', (np.sin(2 * np.pi * 1800 * t) * 0.6 + hp(rng.normal(0, 1, n), 3000) * 0.4) * np.exp(-t * 90))

def cash():
    n = int(SR * 1.0); t = np.arange(n) / SR
    y = np.zeros(n)
    for k, f in enumerate((1318.5, 1760, 2637)):
        s = int(k * 0.07 * SR); tt = t[: n - s]
        y[s:] += np.sin(2 * np.pi * f * tt) * np.exp(-tt * 6) * (0.8 - 0.15 * k)
    y += hp(rng.normal(0, 1, n), 5000) * np.exp(-t * 25) * 0.2
    save('cash.wav', y)

# ---------------------------------------------------------------- музыка: синтвейв (меню) и драйв-электроника (гонка)
def note(m): return 440 * 2 ** ((m - 69) / 12)
def adsr(n, a=0.01, d=0.1, s=0.7, r=0.1):
    t = np.arange(n) / SR; L = n / SR
    e = np.where(t < a, t / a, np.where(t < a + d, 1 - (1 - s) * (t - a) / d, s))
    return e * np.clip((L - t) / r, 0, 1)
def saw(f, n, det=0.0):
    t = np.arange(n) / SR; y = 0
    for dd in (-det, 0, det):
        ph = (f * (1 + dd)) * t; y = y + 2 * (ph - np.floor(ph + 0.5))
    return y / 3
def kick(n):
    t = np.arange(n) / SR
    return np.sin(2 * np.pi * (45 * t + 110 * (1 - np.exp(-t * 30)) / 30)) * np.exp(-t * 7)
def snare(n):
    t = np.arange(n) / SR
    return (hp(rng.normal(0, 1, n), 1500) * 0.7 + np.sin(2 * np.pi * 190 * t) * 0.5) * np.exp(-t * 16)
def hat(n, open_=False):
    t = np.arange(n) / SR
    return hp(rng.normal(0, 1, n), 7000) * np.exp(-t * (14 if open_ else 60))

def reverb(x, mix=0.25):
    from scipy.signal import fftconvolve
    L = int(SR * 2.2); t = np.arange(L) / SR
    ir = rng.normal(0, 1, (L, 2)) * np.exp(-t * 2.6)[:, None]; ir[:, 0] = lpf(ir[:, 0], 6000); ir[:, 1] = lpf(ir[:, 1], 6000)
    w = np.stack([fftconvolve(x[:, c], ir[:, c])[: len(x)] for c in range(2)], 1)
    w /= np.max(np.abs(w)) / (np.max(np.abs(x)) + 1e-9)
    return x * (1 - mix) + w * mix

def song(name, bpm, prog, bars, style):
    beat = 60 / bpm; bar = beat * 4
    n = int(SR * bar * bars)
    mix = np.zeros((n, 2))
    def put(sig, start, pan=0.0, gain=1.0):
        s = int(start * SR); e = min(n, s + len(sig)); sig = sig[: e - s] * gain
        mix[s:e, 0] += sig * (1 - pan) ; mix[s:e, 1] += sig * (1 + pan)
    for b in range(bars):
        root = prog[b % len(prog)]
        chord = [root, root + (3 if style == 'menu' else 3), root + 7, root + 10 if style == 'menu' else root + 12]
        t0 = b * bar
        # пэд
        pn = int(bar * SR)
        pad = sum(saw(note(m + 12), pn, 0.004) for m in chord) * adsr(pn, 0.4, 0.5, 0.8, 0.4)
        pad = lpf(pad, 1400 if style == 'menu' else 1100)
        put(pad, t0, -0.2, 0.22); put(pad, t0, 0.2, 0.18)
        # бас: восьмые
        for k in range(8):
            bn = int(beat / 2 * SR)
            f = note(root - 12 + (12 if (style == 'race' and k % 2) else 0))
            bs = lpf(saw(f, bn, 0.002), 500 + 400 * (k % 2)) * adsr(bn, 0.005, 0.08, 0.6, 0.05)
            put(bs, t0 + k * beat / 2, 0, 0.55)
        # арпеджио
        steps = 16
        for k in range(steps):
            m = chord[(k * (3 if style == 'race' else 1)) % 4] + 24 + (12 if k % 8 == 7 else 0)
            an = int(beat / 4 * SR * 0.9)
            ar = lpf(saw(note(m), an, 0.003), 3500) * adsr(an, 0.003, 0.05, 0.3, 0.05)
            put(ar, t0 + k * beat / 4, 0.5 if k % 2 else -0.5, 0.12 if style == 'menu' else 0.10)
        # ударные
        if style == 'race' or b >= 2:
            for k in range(4):
                put(kick(int(SR * 0.4)), t0 + k * beat, 0, 0.9)
                if k % 2 == 1: put(snare(int(SR * 0.3)), t0 + k * beat, 0, 0.45)
            for k in range(8):
                put(hat(int(SR * 0.15), k % 2 == 1), t0 + k * beat / 2 + (beat / 2 if style == 'menu' and False else 0), 0.3, 0.12 if k % 2 else 0.07)
            if style == 'race':
                for k in range(16):
                    if k % 4 != 0: put(hat(int(SR * 0.05)), t0 + k * beat / 4, -0.3, 0.05)
    # сайдчейн-«дыхание» от бочки
    t = np.arange(n) / SR
    duck = 1 - 0.35 * np.exp(-((t % beat) / beat) * 8)
    mix *= duck[:, None]
    mix = reverb(mix, 0.22)
    mix = np.tanh(mix / np.max(np.abs(mix)) * 1.4)
    # бесшовная петля: хвост реверберации переносим в начало
    f = int(SR * 0.03); mix[:f] *= np.linspace(0, 1, f)[:, None]; mix[-f:] *= np.linspace(1, 0, f)[:, None]
    save(name, mix)

def loopify(x, xf=0.5):
    """бесшовная петля: перекрёстное затухание конца в начало"""
    f = int(SR * xf); y = x[:-f].copy(); r = np.linspace(0, 1, f)
    if y.ndim == 2: r = r[:, None]
    y[:f] = y[:f] * r + x[-f:] * (1 - r); return y

def rain():
    n = SR * 8
    w = rng.standard_normal((n, 2))
    base = bp(w, 400, 9000) * 0.6 + lpf(w, 600) * 0.5          # шум ливня
    # капли: короткие щелчки разной высоты
    drops = np.zeros((n, 2))
    for _ in range(9000):
        i = rng.integers(0, n - 800); f = rng.uniform(1800, 6000); L = rng.integers(120, 600); t = np.arange(L) / SR
        d = np.sin(2 * np.pi * f * t * (1 + 2.5 * t)) * np.exp(-t * rng.uniform(80, 220)) * rng.uniform(0.05, 0.35)
        ch = rng.integers(0, 2); drops[i:i + L, ch] += d; drops[i:i + L, 1 - ch] += d * 0.4
    save('rain.wav', loopify(base + hp(drops, 1200)))

def thunder(name, seed, dur=7.0):
    r = np.random.default_rng(seed); n = int(SR * dur); t = np.arange(n) / SR
    w = r.standard_normal(n)
    crack = hp(w, 900) * np.exp(-t * 9) * (t < 0.6) * 0.9                    # треск разряда
    env = np.zeros(n)
    for k in range(7):                                                      # раскаты
        t0 = r.uniform(0.1, dur * 0.55); a = r.uniform(0.4, 1.0); L = r.uniform(0.8, 2.5)
        env += a * np.exp(-((t - t0) / L) ** 2 * 3) * (t > t0 - L)
    rumble = lpf(w, 140, 3) * 4 * env + lpf(w, 420) * env * 0.8
    x = rumble + crack
    x *= np.minimum(1, (dur - t) / 1.5)
    x = np.stack([x, np.roll(x, 300)], 1)
    save(name, x)

def wind():
    n = SR * 10; w = rng.standard_normal((n, 2)); t = np.arange(n) / SR
    g = 0.6 + 0.4 * np.sin(2 * np.pi * t / 10 * 3) * np.sin(2 * np.pi * t / 10 * 2 + 1)
    x = bp(w, 150, 900) * g[:, None] + bp(w, 900, 2500) * (g[:, None] ** 3) * 0.3
    save('wind.wav', loopify(x))

if __name__ == '__main__':
    if 'weather' in sys.argv:
        rain(); thunder('thunder1.wav', 5); thunder('thunder2.wav', 9, 8.0); wind(); sys.exit()
    engine('engine_i4.wav', 4, 1500, 'i4')
    engine('engine_i4t.wav', 4, 1400, 'i4t')
    engine('engine_v6.wav', 6, 1300, 'v6')
    engine('engine_v8.wav', 8, 1100, 'v8')
    skid(); hit(); nitro(); click(); cash()
    beep('beep.wav', 880, 0.25); beep('beep_go.wav', 1760, 0.7)
    # A минор: Am F C G — меню; гонка — E минор, быстрее
    song('menu_music.wav', 96, [57, 53, 48, 55], 16, 'menu')
    song('race_music.wav', 128, [52, 48, 55, 50], 16, 'race')
    rain(); thunder('thunder1.wav', 5); thunder('thunder2.wav', 9, 8.0); wind()
