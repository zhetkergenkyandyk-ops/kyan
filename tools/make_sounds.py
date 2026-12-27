"""Все звуки игры синтезируются здесь (свои, без чужих записей) → game/assets/audio/*.wav"""
import wave
from pathlib import Path
import numpy as np
from scipy.signal import butter, lfilter, fftconvolve

SR = 22050
OUT = Path(__file__).resolve().parent.parent / 'game' / 'assets' / 'audio'
rng = np.random.RandomState(11)


def t(d):
    return np.arange(int(SR * d)) / SR


def noise(d):
    return rng.randn(int(SR * d))


def lp(x, f, o=2):
    b, a = butter(o, f / (SR / 2)); return lfilter(b, a, x)


def hp(x, f, o=2):
    b, a = butter(o, f / (SR / 2), 'high'); return lfilter(b, a, x)


def bp(x, f1, f2, o=2):
    b, a = butter(o, [f1 / (SR / 2), f2 / (SR / 2)], 'band'); return lfilter(b, a, x)


def env(n, a=0.01, r=0.1):
    e = np.ones(n); na = min(int(a * SR), n); nr = min(int(r * SR), n)
    e[:na] = np.linspace(0, 1, na); e[-nr:] *= np.linspace(1, 0, nr) ** 1.5
    return e


def decay(d, k):
    return np.exp(-t(d) * k)


def osc(f, shape='sin'):
    ph = np.cumsum(f) / SR
    if shape == 'saw':
        return 2 * (ph % 1) - 1
    return np.sin(2 * np.pi * ph)


def reverb(x, d=1.0, wet=0.3):
    ir = noise(d) * np.exp(-t(d) * 6 / d); ir = lp(ir, 3500); ir[0] = 0
    w = fftconvolve(x, ir)[:len(x) + int(SR * d * 0.6)]
    w /= np.abs(w).max() + 1e-9
    out = np.zeros(len(w)); out[:len(x)] = x / (np.abs(x).max() + 1e-9)
    return out * (1 - wet) + w * wet


def loopify(x, f=0.6):
    n = int(f * SR); y = x[:-n].copy()
    k = np.linspace(0, 1, n)
    y[:n] = x[:n] * k + x[-n:] * (1 - k)
    return y


def save(name, x, peak=0.85):
    x = np.asarray(x, float); x = x - x.mean(); x = x / (np.abs(x).max() + 1e-9) * peak
    with wave.open(str(OUT / (name + '.wav')), 'wb') as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR)
        w.writeframes((x * 32767).astype(np.int16).tobytes())


def vowel(f0, forms, d, rough=0.2, breath=0.1):
    """голос: пилообразный тон через форманты"""
    n = int(SR * d)
    f = np.asarray(f0, float) if np.ndim(f0) else np.full(n, f0)
    f = f * (1 + rough * 0.15 * lp(noise(d), 30) * 6)
    src = osc(f, 'saw') + breath * noise(d) + rough * noise(d) * (osc(f * 0.5) > 0)
    return sum(bp(src, fr * 0.85, fr * 1.15) * g for fr, g in forms)


def cat(d, *parts):
    """склеить куски и подогнать ровно под длительность d"""
    x = np.concatenate(parts); n = int(SR * d)
    return x[:n] if len(x) >= n else np.pad(x, (0, n - len(x)), 'edge')


def sweep(a, b, d):
    return np.linspace(a, b, int(SR * d))


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    # --- камера и интерфейс
    x = np.zeros(int(SR * 0.45))
    for at, k, f in ((0.0, 160, 2500), (0.07, 110, 1500)):
        s = int(at * SR); c = hp(noise(0.09), f) * decay(0.09, k); x[s:s + len(c)] += c
    s = int(0.1 * SR); c = osc(sweep(900, 5200, 0.3)) * 0.12 * env(int(SR * 0.3), 0.02, 0.1); x[s:s + len(c)] += c
    save('shutter', x)
    save('camera_up', hp(noise(0.12), 1800) * decay(0.12, 35) + osc(sweep(300, 500, 0.12)) * 0.3 * decay(0.12, 30), 0.4)
    save('flash_ready', osc(sweep(1800, 4200, 0.5)) * env(int(SR * 0.5), 0.3, 0.05), 0.15)
    save('click', hp(noise(0.05), 2000) * decay(0.05, 110) + osc(np.full(int(SR * 0.05), 700.0)) * decay(0.05, 80) * 0.5, 0.4)
    save('stars', sum(np.concatenate([np.zeros(int(SR * 0.09 * i)), osc(np.full(int(SR * 0.6), f)) * decay(0.6, 6), np.zeros(int(SR * 0.09 * (3 - i)))]) for i, f in enumerate((880, 1108, 1318, 1760))), 0.5)
    save('money', sum(np.concatenate([np.zeros(int(SR * 0.05 * i)), osc(np.full(int(SR * 0.3), f)) * decay(0.3, 18), np.zeros(int(SR * 0.05 * (5 - i)))]) for i, f in enumerate((2100, 2600, 2100, 3100, 2600, 3500))), 0.4)
    # --- шаги и тело
    for i in range(3):
        save('step%d' % (i + 1), lp(noise(0.16), 600 + i * 150) * decay(0.16, 30) + bp(noise(0.16), 1500, 3500) * decay(0.16, 55) * 0.2, 0.5)
    x = np.zeros(int(SR * 0.9))
    for at, a in ((0.0, 1.0), (0.22, 0.7)):
        s = int(at * SR); c = osc(sweep(70, 40, 0.2)) * decay(0.2, 18) * a; x[s:s + len(c)] += c
    save('heartbeat', x, 0.9)
    save('breath', bp(noise(1.6), 400, 1600) * (np.sin(np.pi * t(1.6) / 0.8) ** 2), 0.35)
    save('pain', vowel(sweep(190, 120, 0.4), [(700, 1), (1200, 0.5)], 0.4, 0.4) * env(int(SR * 0.4), 0.02, 0.2), 0.8)
    save('flesh', lp(noise(0.3), 900) * decay(0.3, 14) + bp(noise(0.3), 1500, 4000) * decay(0.3, 30) * 0.5 + osc(sweep(120, 50, 0.3)) * decay(0.3, 16), 0.9)
    # --- монстры
    d = 1.4; save('growl', reverb(vowel(sweep(70, 55, d) + 8 * np.sin(2 * np.pi * 7 * t(d)), [(350, 1), (900, 0.6), (2200, 0.2)], d, 1.0, 0.3) * env(int(SR * d), 0.2, 0.4), 1.0, 0.25))
    d = 1.6; f = cat(d, sweep(500, 1150, 0.25), sweep(1150, 850, d - 0.25)) * (1 + 0.04 * np.sin(2 * np.pi * 11 * t(d)))
    save('scream', reverb(vowel(f, [(900, 1), (1800, 0.9), (3200, 0.6)], d, 0.7, 0.4) * env(int(SR * d), 0.05, 0.5), 1.4, 0.3), 0.95)
    d = 0.8; save('screech', reverb((vowel(sweep(900, 600, d), [(2000, 1), (3500, 0.8)], d, 1.0, 0.8) + bp(noise(d), 2500, 6000) * 0.4) * env(int(SR * d), 0.02, 0.3), 0.8, 0.25), 0.9)
    d = 1.2; save('roar', reverb(vowel(cat(d, sweep(60, 130, 0.3), sweep(130, 45, d - 0.3)), [(450, 1), (800, 0.9), (1600, 0.4)], d, 1.4, 0.6) * env(int(SR * d), 0.08, 0.4), 1.2, 0.3), 0.95)
    d = 2.2; w = np.zeros(int(SR * d))
    for i in range(11):
        s = int((0.1 + i * 0.18 + rng.rand() * 0.05) * SR); n = int(SR * (0.08 + rng.rand() * 0.12))
        c = bp(rng.randn(n), 1500 + rng.rand() * 1500, 5200) * np.sin(np.linspace(0, np.pi, n)) ** 2
        w[s:s + n] += c[:len(w[s:s + n])]
    save('whisper', reverb(w, 1.0, 0.35), 0.6)
    d = 1.8; f = 620 + 140 * np.sin(2 * np.pi * 0.9 * t(d)); trem = 0.5 + 0.5 * np.clip(np.sin(2 * np.pi * 5.5 * t(d)) * 3, -1, 1)
    save('laugh_child', reverb(vowel(f, [(1000, 1), (2400, 0.6)], d, 0.15, 0.15) * trem * env(int(SR * d), 0.05, 0.4), 1.6, 0.45), 0.6)
    f = 230 - 60 * t(d); save('laugh_low', reverb(vowel(f, [(600, 1), (1100, 0.6), (2600, 0.3)], d, 0.6, 0.2) * trem * env(int(SR * d), 0.05, 0.4), 1.4, 0.35), 0.8)
    d = 2.4; f = 420 + 50 * np.sin(2 * np.pi * 1.3 * t(d)) - 40 * t(d); sob = 0.4 + 0.6 * np.abs(np.sin(2 * np.pi * 1.6 * t(d)))
    save('cry', reverb(vowel(f, [(800, 1), (1400, 0.5)], d, 0.25, 0.35) * sob * env(int(SR * d), 0.2, 0.6), 1.8, 0.45), 0.6)
    save('moan', reverb(vowel(sweep(130, 90, 2.0), [(500, 1), (850, 0.5)], 2.0, 0.6, 0.3) * env(int(SR * 2.0), 0.5, 0.8), 1.4, 0.4), 0.7)
    d = 1.3; cl = np.zeros(int(SR * d))
    for i in range(26):
        s = int(rng.rand() * (d - 0.05) * SR); c = hp(noise(0.02), 2000) * decay(0.02, 220) * (0.3 + rng.rand()); cl[s:s + len(c)] += c
    save('skitter', reverb(cl, 0.5, 0.2), 0.6)
    d = 1.5; save('static', (noise(d) * 0.5 + osc(np.full(int(SR * d), 60.0), 'saw') * 0.3) * (0.6 + 0.4 * (lp(noise(d), 12) * 8 > 0)) * env(int(SR * d), 0.05, 0.2), 0.4)
    d = 3.2; song = np.concatenate([osc(np.full(int(SR * 0.8), f)) * env(int(SR * 0.8), 0.15, 0.3) for f in (523, 659, 587, 494)])
    vib = vowel(np.concatenate([np.full(int(SR * 0.8), f, float) for f in (523, 659, 587, 494)]) * (1 + 0.015 * np.sin(2 * np.pi * 5 * t(d)[:int(SR * 0.8) * 4])), [(700, 1), (1150, 0.4)], int(SR * 0.8) * 4 / SR, 0.05, 0.05)
    save('siren_song', reverb(song[:len(vib)] * 0.4 + vib[:len(song)], 2.0, 0.55), 0.6)
    # --- оружие
    save('shot', reverb(lp(noise(0.5), 3500) * decay(0.5, 18) + osc(sweep(160, 40, 0.5)) * decay(0.5, 14), 1.2, 0.3), 1.0)
    save('shotgun', reverb(lp(noise(0.7), 2200) * decay(0.7, 11) * 1.3 + osc(sweep(110, 30, 0.7)) * decay(0.7, 9), 1.5, 0.3), 1.0)
    save('bolt', bp(noise(0.25), 300, 2500) * decay(0.25, 25) + osc(sweep(400, 90, 0.25)) * decay(0.25, 20), 0.7)
    save('empty', hp(noise(0.08), 2500) * decay(0.08, 90), 0.4)
    save('swing', bp(noise(0.35), 300, 1800) * np.sin(np.pi * t(0.35) / 0.35) ** 3, 0.6)
    save('snip', np.concatenate([hp(noise(0.07), 3000) * decay(0.07, 70), np.zeros(int(SR * 0.05)), hp(noise(0.09), 2200) * decay(0.09, 55)]), 0.6)
    x = hp(noise(0.7), 2800) * decay(0.7, 9)
    for f in (2400, 3100, 3900, 5200):
        x += osc(np.full(int(SR * 0.7), float(f + rng.rand() * 200))) * decay(0.7, 14) * 0.25
    save('splash', x + lp(noise(0.7), 800) * decay(0.7, 8), 0.8)
    ch = np.zeros(int(SR * 1.0))
    for i in range(40):
        s = int(rng.rand() ** 1.5 * 0.85 * SR)
        c = sum(osc(np.full(int(SR * 0.09), f * (0.9 + 0.2 * rng.rand()))) for f in (1900, 2900, 4300)) * decay(0.09, 55); ch[s:s + len(c)] += c * (0.3 + rng.rand())
    save('chains', ch, 0.7)
    save('salt', hp(noise(0.8), 3000) * (lp(noise(0.8), 25) * 5).clip(0, 2) * env(int(SR * 0.8), 0.05, 0.4), 0.45)
    save('chalk', bp(noise(0.9), 2000, 6000) * np.abs(np.sin(2 * np.pi * 4 * t(0.9))) * env(int(SR * 0.9), 0.05, 0.2), 0.3)

    def bell(f, d):
        return sum(osc(np.full(int(SR * d), f * m)) * decay(d, k) * a for m, k, a in ((1, 2.0, 1), (2.01, 2.6, 0.6), (2.76, 3.5, 0.5), (5.4, 6, 0.25), (0.5, 1.5, 0.4)))
    save('bell', reverb(bell(780, 2.5), 2.0, 0.35), 0.8)
    save('church_bell', reverb(bell(190, 4.0), 2.5, 0.35), 0.8)
    d = 2.0; ch = sum(vowel(np.full(int(SR * d), f) * (1 + 0.006 * np.sin(2 * np.pi * (4.5 + i) * t(d))), [(600, 1), (1040, 0.5), (2250, 0.2)], d, 0.0, 0.03) for i, f in enumerate((196, 247, 294, 392)))
    save('choir', reverb(ch * env(int(SR * d), 0.3, 0.9), 2.2, 0.5), 0.6)
    fire = lp(noise(2.0), 1200) * (0.6 + 0.4 * lp(noise(2.0), 8) * 7).clip(0, 2)
    for i in range(60):
        s = int(rng.rand() * 1.95 * SR); c = hp(noise(0.012), 1800) * decay(0.012, 300); fire[s:s + len(c)] += c * rng.rand() * 3
    save('fire', loopify(fire, 0.3), 0.6)
    save('bang', reverb(noise(0.6) * decay(0.6, 14) + osc(sweep(200, 40, 0.6)) * decay(0.6, 10), 1.6, 0.35), 1.0)
    save('thud', lp(noise(0.3), 300) * decay(0.3, 15) + osc(sweep(90, 45, 0.3)) * decay(0.3, 14), 0.8)
    save('buzz', loopify((osc(np.full(int(SR * 1.5), 100.0), 'saw') * 0.5 + osc(np.full(int(SR * 1.5), 203.0), 'saw') * 0.3 + hp(noise(1.5), 4000) * 0.1), 0.2), 0.2)
    mel = (392, 330, 330, 349, 294, 294, 262, 294, 330, 349, 392, 392, 392)
    lull = np.concatenate([(osc(np.full(int(SR * 0.4), float(f) * 2)) + 0.3 * osc(np.full(int(SR * 0.4), float(f) * 4))) * decay(0.4, 5) for f in mel])
    save('lullaby', reverb(lull, 1.4, 0.35), 0.5)
    save('heal', osc(sweep(330, 660, 0.8)) * env(int(SR * 0.8), 0.2, 0.4) + bp(noise(0.8), 800, 2000) * 0.2 * env(int(SR * 0.8), 0.1, 0.3), 0.4)
    save('banish', reverb((osc(sweep(900, 60, 1.6), 'saw') * 0.5 + noise(1.6) * np.linspace(1, 0, int(SR * 1.6))) * env(int(SR * 1.6), 0.02, 0.6), 1.8, 0.45), 0.8)
    save('door', reverb(bp(osc(sweep(90, 140, 1.2), 'saw') * (lp(noise(1.2), 20) * 6).clip(0, 1.5), 300, 2500) * env(int(SR * 1.2), 0.1, 0.3), 0.8, 0.3), 0.6)
    save('thunder', reverb(lp(noise(3.0), 180) * cat(3.0, np.linspace(0, 1, int(SR * 0.1)), np.exp(-t(2.9) * 1.4)), 2.0, 0.4), 0.9)
    d = 4.0; rpm = 42 + 3 * np.sin(2 * np.pi * 0.5 * t(d))
    eng = lp(osc(rpm, 'saw') + 0.6 * osc(rpm * 2.02, 'saw') + noise(d) * 0.5 * (0.5 + 0.5 * osc(rpm)), 500)
    save('engine', loopify(eng, 0.5), 0.55)

    # --- амбиент (зацикленный)
    def drone(freqs, d, noise_f, na):
        x = sum(osc(np.full(int(SR * d), f) * (1 + 0.003 * np.sin(2 * np.pi * (0.07 + i * 0.03) * t(d)))) * (0.6 + 0.4 * np.sin(2 * np.pi * (0.11 + 0.05 * i) * t(d) + i * 2)) / (i + 1)
                for i, f in enumerate(freqs))
        return x + lp(noise(d), noise_f) * na * (0.7 + 0.3 * np.sin(2 * np.pi * 0.09 * t(d))) * 3

    def sprinkle(x, gen, count, amp):
        for i in range(count):
            c = gen(); s = int(rng.rand() * (len(x) - len(c) - 1)); x[s:s + len(c)] += c / (np.abs(c).max() + 1e-9) * amp * (0.4 + 0.6 * rng.rand())
        return x

    d = 24
    x = drone((49, 73.5, 98.3), d, 350, 0.5)
    x = sprinkle(x, lambda: reverb(osc(sweep(1500, 700, 0.06)) * decay(0.06, 40), 1.2, 0.5), 22, 0.35)      # капли
    x = sprinkle(x, lambda: reverb(lp(noise(0.3), 500) * decay(0.3, 12), 2.0, 0.6), 7, 0.6)                 # стуки
    save('amb_tunnel', loopify(x, 1.5), 0.45)
    x = drone((55, 82.5, 116.5, 233), d, 260, 0.35)
    x = sprinkle(x, lambda: reverb(bp(osc(sweep(150, 190, 0.7), 'saw') * (lp(noise(0.7), 25) * 7).clip(0, 1), 400, 2000) * env(int(SR * 0.7), 0.1, 0.2), 1.5, 0.5), 6, 0.3)   # скрипы
    x = sprinkle(x, lambda: reverb(lp(noise(0.2), 700) * decay(0.2, 20), 1.5, 0.6), 10, 0.45)
    save('amb_indoor', loopify(x, 1.5), 0.45)
    wind = bp(noise(d), 120, 700) * (0.55 + 0.45 * np.sin(2 * np.pi * 0.083 * t(d)) * np.sin(2 * np.pi * 0.19 * t(d))) * 4
    x = wind + drone((43.6, 65.4), d, 150, 0.1) * 0.5
    x = sprinkle(x, lambda: osc(np.full(int(SR * 0.5), 4300.0)) * (np.sin(2 * np.pi * 31 * t(0.5)) > 0.2) * env(int(SR * 0.5), 0.1, 0.1), 26, 0.12)      # сверчки
    x = sprinkle(x, lambda: reverb(vowel(cat(0.9, sweep(380, 420, 0.3), sweep(420, 300, 0.6)), [(400, 1)], 0.9, 0.0, 0.05) * env(int(SR * 0.9), 0.1, 0.3), 1.5, 0.5), 4, 0.5)   # сова
    save('amb_outdoor', loopify(x, 1.5), 0.5)
    x = drone((65.4, 77.8, 98, 130.8), d, 200, 0.15)
    x = sprinkle(x, lambda: reverb(bell(523, 2.0), 2.0, 0.6), 5, 0.12)
    save('amb_menu', loopify(x, 1.5), 0.45)
    print('звуков:', len(list(OUT.glob('*.wav'))), '%.1f МБ' % (sum(p.stat().st_size for p in OUT.glob('*.wav')) / 1e6))


if __name__ == '__main__':
    main()
