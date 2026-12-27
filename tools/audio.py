"""Музыка и звуки игры, синтезированные с нуля (numpy → FLAC/WAV).

Запуск: python3 tools/audio.py   (нужен ffmpeg для FLAC)
"""
import os
import subprocess
import wave

import numpy as np

SR = 32000
OUT = os.path.join(os.path.dirname(__file__), '..', 'game', 'assets', 'audio')
rng = np.random.default_rng(7)


def hz(m):
    return 440.0 * 2 ** ((m - 69) / 12)


def tt(dur):
    return np.arange(int(dur * SR)) / SR


def env(n, a=0.005, d=None, r=0.03):
    e = np.ones(n)
    na, nr = min(n, int(a * SR)), min(n, int(r * SR))
    if na:
        e[:na] = np.linspace(0, 1, na)
    if d:
        e *= np.exp(-np.arange(n) / SR / d)
    if nr:
        e[-nr:] *= np.linspace(1, 0, nr)
    return e


def lowpass(x, cutoff):
    # однополюсный фильтр через FFT (без scipy)
    f = np.fft.rfftfreq(len(x), 1 / SR)
    return np.fft.irfft(np.fft.rfft(x) / np.sqrt(1 + (f / cutoff) ** 4), len(x))


def bandpass(x, lo, hi):
    f = np.fft.rfftfreq(len(x), 1 / SR)
    g = (f / lo) ** 2 / (1 + (f / lo) ** 2) / (1 + (f / hi) ** 4)
    return np.fft.irfft(np.fft.rfft(x) * g, len(x))


def noise(n):
    return rng.uniform(-1, 1, n)


# ───────────── инструменты ─────────────
def marimba(m, dur):
    t = tt(0.9)
    f = hz(m)
    s = np.sin(2 * np.pi * f * t) * np.exp(-t / 0.28)
    s += 0.35 * np.sin(2 * np.pi * f * 3.98 * t) * np.exp(-t / 0.05)
    s += 0.12 * np.sin(2 * np.pi * f * 9.9 * t) * np.exp(-t / 0.018)
    return s * env(len(t), 0.002)


def kalimba(m, dur):
    t = tt(1.4)
    f = hz(m)
    s = np.sin(2 * np.pi * f * t + 0.6 * np.sin(2 * np.pi * f * 2 * t) * np.exp(-t / 0.08)) * np.exp(-t / 0.45)
    s += 0.18 * np.sin(2 * np.pi * f * 5.4 * t) * np.exp(-t / 0.03)
    return s * env(len(t), 0.003)


def bell(m, dur):
    t = tt(2.2)
    f = hz(m)
    s = np.sin(2 * np.pi * f * t + 1.4 * np.sin(2 * np.pi * f * 3.5 * t) * np.exp(-t / 0.5)) * np.exp(-t / 0.8)
    return s * env(len(t), 0.004) * 0.8


def flute(m, dur):
    t = tt(dur + 0.12)
    f = hz(m)
    vib = 1 + 0.006 * np.sin(2 * np.pi * 5.2 * t) * np.clip((t - 0.15) * 4, 0, 1)
    ph = 2 * np.pi * np.cumsum(f * vib) / SR
    s = np.sin(ph) + 0.22 * np.sin(2 * ph) + 0.06 * np.sin(3 * ph)
    s += bandpass(noise(len(t)), f * 0.9, f * 2.5) * 0.12
    return s * env(len(t), 0.06, None, 0.12) * 0.7


def brass(m, dur):
    t = tt(dur + 0.08)
    f = hz(m)
    s = sum(np.sin(2 * np.pi * f * k * t) / k for k in range(1, 9))
    return lowpass(s, f * 4) * env(len(t), 0.04, None, 0.1) * 0.55


def pad(m, dur):
    t = tt(dur + 0.9)
    f = hz(m)
    s = 0
    for det in (-0.06, 0.0, 0.07):
        ff = f * 2 ** (det / 12)
        s = s + sum(np.sin(2 * np.pi * ff * k * t + rng.uniform(0, 6)) / k ** 1.8 for k in range(1, 6))
    return s * env(len(t), 0.5, None, 0.9) * 0.22


def choir(m, dur):
    t = tt(dur + 0.6)
    f = hz(m)
    s = 0
    for det in (-0.1, 0.02, 0.11):
        ph = 2 * np.pi * np.cumsum(f * 2 ** (det / 12) * (1 + 0.005 * np.sin(2 * np.pi * 4.6 * t + det * 30))) / SR
        s = s + np.sin(ph) + 0.5 * np.sin(2 * ph) + 0.28 * np.sin(3 * ph) + 0.1 * np.sin(5 * ph)
    return s * env(len(t), 0.35, None, 0.6) * 0.16


def bass(m, dur):
    t = tt(dur + 0.05)
    f = hz(m)
    s = np.sin(2 * np.pi * f * t) + 0.35 * np.sin(4 * np.pi * f * t) * np.exp(-t / 0.2) + 0.1 * np.sin(6 * np.pi * f * t)
    return s * env(len(t), 0.008, 0.6, 0.05)


def kick(*_):
    t = tt(0.3)
    f = 48 + 90 * np.exp(-t / 0.03)
    return np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-t / 0.11) * env(len(t), 0.001)


def tom(m=45, *_):
    t = tt(0.5)
    f = hz(m) * (1 + 0.5 * np.exp(-t / 0.03))
    s = np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-t / 0.16)
    return s + lowpass(noise(len(t)), 900) * np.exp(-t / 0.03) * 0.5


def bongo(m=62, *_):
    t = tt(0.2)
    f = hz(m) * (1 + 0.25 * np.exp(-t / 0.012))
    return np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-t / 0.055) * env(len(t), 0.001)


def shaker(*_):
    t = tt(0.09)
    return bandpass(noise(len(t)), 5000, 9000) * np.exp(-t / 0.03) * env(len(t), 0.012) * 1.6


def snare(*_):
    t = tt(0.22)
    return bandpass(noise(len(t)), 1200, 6000) * np.exp(-t / 0.06) * 1.3 + np.sin(2 * np.pi * 190 * t) * np.exp(-t / 0.05) * 0.5


def wood(m=80, *_):
    t = tt(0.08)
    return np.sin(2 * np.pi * hz(m) * t) * np.exp(-t / 0.014) * env(len(t), 0.001)


def drop(m=84, *_):
    t = tt(0.16)
    f = hz(m) * (1 + 1.2 * t / 0.16)
    return np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-t / 0.045) * env(len(t), 0.004)


# ───────────── сборка трека ─────────────
class Song:
    def __init__(self, bpm, bars, beats=4):
        self.beat = 60 / bpm
        self.beats = beats
        self.n = int(bars * beats * self.beat * SR)
        self.L = np.zeros(self.n)
        self.R = np.zeros(self.n)
        self.wet = np.zeros(self.n)

    def put(self, inst, at, m=60, dur=1, vol=0.3, pan=0.0, rev=0.25):
        s = inst(m, dur * self.beat) * vol
        i = int(at * self.beat * SR + rng.integers(-60, 60)) % self.n
        idx = (np.arange(len(s)) + i) % self.n  # хвосты заворачиваются: петля без шва
        np.add.at(self.L, idx, s * (1 - max(0, pan)))
        np.add.at(self.R, idx, s * (1 + min(0, pan)))
        np.add.at(self.wet, idx, s * rev)

    def mix(self):
        # реверберация: круговая свёртка с затухающим шумом
        ln = int(1.6 * SR)
        out = []
        for ch, seed in ((self.L, 1), (self.R, 2)):
            r = np.random.default_rng(seed)
            ir = r.uniform(-1, 1, ln) * np.exp(-np.arange(ln) / SR / 0.45)
            ir[:int(0.02 * SR)] = 0
            ir = lowpass(ir, 4200)
            ir /= np.sqrt(np.sum(ir ** 2))
            irp = np.zeros(self.n)
            irp[:ln] = ir[:min(ln, self.n)]
            wet = np.fft.irfft(np.fft.rfft(self.wet) * np.fft.rfft(irp), self.n)
            out.append(ch + wet * 0.45)
        st = np.stack(out, 1)
        st = np.tanh(st / (np.percentile(np.abs(st), 99.7) + 1e-9) * 0.9)
        return st * 0.82


def write(name, data, flac=False):
    os.makedirs(OUT, exist_ok=True)
    data = np.clip(data, -1, 1)
    ch = 1 if data.ndim == 1 else data.shape[1]
    path = os.path.join(OUT, name + '.wav')
    with wave.open(path, 'wb') as w:
        w.setnchannels(ch)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes((data * 32767).astype('<i2').tobytes())
    if flac:
        subprocess.run(['ffmpeg', '-y', '-loglevel', 'error', '-i', path, '-compression_level', '8',
                        os.path.join(OUT, name + '.flac')], check=True)
        os.remove(path)


def chord(root, kind):
    return [root + i for i in {'M': (0, 4, 7), 'm': (0, 3, 7), 'M7': (0, 4, 7, 11), 'm7': (0, 3, 7, 10),
                               'sus': (0, 5, 7), '7': (0, 4, 7, 10)}[kind]]


def melody(song, inst, phrases, start_bar, vol, pan=0.0, rev=0.35):
    """phrases: список тактов, такт = [(доля, нота, длительность), …]"""
    for b, bar in enumerate(phrases):
        for beat, note, dur in bar:
            song.put(inst, (start_bar + b) * song.beats + beat, note, dur, vol, pan, rev)


def track_title():
    s = Song(76, 16)
    prog = [(48, 'M7'), (45, 'm7'), (41, 'M7'), (43, 'sus')] * 4
    for bar, (r, k) in enumerate(prog):
        notes = chord(r, k)
        for n in notes:
            s.put(pad, bar * 4, n + 12, 4, 0.22, rev=0.5)
        s.put(bass, bar * 4, r - 12, 3, 0.3)
        arp = notes + [notes[0] + 12, notes[1] + 12]
        for i in range(8):
            s.put(kalimba, bar * 4 + i * 0.5, arp[(i * 3) % len(arp)] + 24, 0.5, 0.11, 0.4 if i % 2 else -0.4)
    a = [[(0, 76, 1.5), (1.5, 79, 0.5), (2, 81, 2)], [(0, 79, 1), (1, 76, 1), (2, 72, 2)],
         [(0, 77, 1.5), (1.5, 76, 0.5), (2, 72, 1), (3, 69, 1)], [(0, 74, 3)],
         [(0, 76, 1.5), (1.5, 79, 0.5), (2, 84, 2)], [(0, 83, 1), (1, 81, 1), (2, 79, 2)],
         [(0, 81, 1), (1, 79, 1), (2, 76, 1), (3, 74, 1)], [(0, 72, 3.5)]]
    melody(s, flute, a, 8, 0.24, 0.1)
    return s.mix()


def track_hub():
    s = Song(92, 16)
    prog = [(48, 'M'), (53, 'M'), (45, 'm'), (43, 'M')] * 4
    for bar, (r, k) in enumerate(prog):
        notes = chord(r, k)
        s.put(bass, bar * 4, r - 12, 1.5, 0.3)
        s.put(bass, bar * 4 + 2, r - 5, 1.5, 0.22)
        for i, st in enumerate([0, 0.75, 1.5, 2, 2.75, 3.5]):
            s.put(marimba, bar * 4 + st, notes[i % 3] + 12, 0.5, 0.16, -0.3)
        for n in notes:
            s.put(pad, bar * 4, n + 12, 4, 0.13, rev=0.5)
        for i in range(8):
            s.put(shaker, bar * 4 + i * 0.5, vol=0.05 if i % 2 else 0.09, pan=0.35)
        s.put(wood, bar * 4 + 3, 79, vol=0.1, pan=0.5)
    a = [[(0, 76, 0.5), (0.5, 79, 0.5), (1, 84, 1), (2.5, 81, 0.5), (3, 79, 1)], [(0, 81, 1.5), (1.5, 77, 0.5), (2, 72, 2)],
         [(0, 76, 0.5), (0.5, 81, 0.5), (1, 84, 1), (2, 83, 1), (3, 81, 1)], [(0, 79, 2), (2.5, 74, 0.5), (3, 76, 1)]]
    melody(s, kalimba, a, 4, 0.24, 0.2)
    melody(s, flute, a, 12, 0.2, 0.2)
    return s.mix()


def track_jungle():
    s = Song(114, 24)
    prog = [(48, 'M'), (48, 'M'), (53, 'M'), (55, 'M'), (45, 'm'), (52, 'm'), (53, 'M'), (55, '7')] * 3
    for bar, (r, k) in enumerate(prog):
        notes = chord(r, k)
        for i, st in enumerate([0, 1.5, 2, 3]):
            s.put(bass, bar * 4 + st, (r - 12) if i != 2 else (r - 5), 0.5, 0.33)
        pat = [0, 1, 2, 1, 2, 0, 1, 2]
        for i in range(8):
            s.put(marimba, bar * 4 + i * 0.5, notes[pat[i] % len(notes)] + 12 + (12 if i in (3, 6) else 0), 0.4, 0.14, -0.35)
        for st, m in [(0, 57), (0.75, 62), (1.5, 62), (2, 57), (2.5, 64), (3, 62), (3.5, 64), (3.75, 64)]:
            s.put(bongo, bar * 4 + st, m, vol=0.2, pan=0.4, rev=0.15)
        for i in range(16):
            s.put(shaker, bar * 4 + i * 0.25, vol=[0.1, 0.03, 0.06, 0.03][i % 4], pan=-0.4, rev=0.1)
        s.put(kick, bar * 4, vol=0.42, rev=0.05)
        s.put(kick, bar * 4 + 2, vol=0.34, rev=0.05)
        if bar >= 8:
            for n in notes:
                s.put(pad, bar * 4, n + 12, 4, 0.1, rev=0.4)
    a = [[(0, 79, 0.5), (0.5, 81, 0.5), (1, 84, 1), (2, 79, 0.5), (2.5, 76, 0.5), (3, 79, 1)], [(0, 76, 1), (1.5, 74, 0.5), (2, 72, 2)],
         [(0, 77, 0.5), (0.5, 79, 0.5), (1, 81, 1), (2, 84, 1), (3, 81, 1)], [(0, 79, 2.5), (3, 74, 0.5), (3.5, 76, 0.5)],
         [(0, 81, 1), (1, 84, 0.5), (1.5, 88, 1), (3, 84, 1)], [(0, 83, 1), (1, 79, 1), (2, 76, 2)],
         [(0, 77, 0.75), (0.75, 81, 0.75), (1.5, 84, 0.5), (2, 86, 1), (3, 84, 1)], [(0, 83, 1), (1, 86, 1), (2, 84, 2)]]
    melody(s, flute, a, 8, 0.25, 0.15)
    melody(s, kalimba, a, 16, 0.22, 0.25)
    melody(s, flute, [[(0, 72, 4)], [(0, 76, 4)], [(0, 77, 4)], [(0, 74, 4)]] * 2, 16, 0.12, -0.2)
    return s.mix()


def track_swamp():
    s = Song(92, 20)
    prog = [(50, 'm7'), (55, 'M'), (50, 'm7'), (48, 'M7'), (46, 'M7')] * 4
    for bar, (r, k) in enumerate(prog):
        notes = chord(r, k)
        for n in notes:
            s.put(pad, bar * 4, n + 12, 4, 0.16, rev=0.6)
        s.put(bass, bar * 4, r - 12, 2, 0.34)
        s.put(bass, bar * 4 + 2.5, r - 12, 0.5, 0.24)
        s.put(bass, bar * 4 + 3, r - 5, 0.75, 0.22)
        for i, st in enumerate([0.5, 1.25, 2, 2.75, 3.5]):
            s.put(kalimba, bar * 4 + st, notes[(i * 2) % len(notes)] + 24, 0.4, 0.1, 0.4 if i % 2 else -0.4, 0.5)
        for st in [0, 1.75, 2.5]:
            s.put(bongo, bar * 4 + st, 50, vol=0.22, pan=0.3)
        for i in range(8):
            s.put(shaker, bar * 4 + i * 0.5 + 0.25, vol=0.05, pan=-0.4)
        for _ in range(3):
            s.put(drop, bar * 4 + rng.uniform(0, 4), int(rng.integers(78, 92)), vol=0.06, pan=rng.uniform(-0.7, 0.7), rev=0.8)
    a = [[(0, 74, 2), (2, 77, 1), (3, 81, 1)], [(0, 79, 3)], [(0, 77, 1.5), (1.5, 76, 0.5), (2, 74, 2)], [(0, 72, 1), (1, 76, 1), (2, 79, 2)],
         [(0, 77, 4)]]
    melody(s, flute, a, 5, 0.2, -0.15, 0.6)
    melody(s, bell, a, 10, 0.1, 0.3, 0.7)
    melody(s, flute, a, 15, 0.2, 0.15, 0.6)
    return s.mix()


def track_ember():
    s = Song(132, 24)
    prog = [(40, 'm'), (40, 'm'), (41, 'M'), (40, 'm'), (45, 'm'), (43, 'M'), (41, 'M'), (47, '7')] * 3
    for bar, (r, k) in enumerate(prog):
        notes = chord(r, k)
        for i in range(8):
            s.put(bass, bar * 4 + i * 0.5, r - 12 + (12 if i in (3, 7) else 0), 0.4, 0.3)
        for st in [0, 1.5, 3]:
            s.put(kick, bar * 4 + st, vol=0.45, rev=0.05)
        s.put(snare, bar * 4 + 1, vol=0.2)
        s.put(snare, bar * 4 + 3.0, vol=0.22)
        for i, m in enumerate([43, 43, 47, 40, 43, 47, 50, 45]):
            s.put(tom, bar * 4 + i * 0.5 + 0.25, m, vol=0.12, pan=(i % 3 - 1) * 0.4)
        for i in range(16):
            s.put(shaker, bar * 4 + i * 0.25, vol=0.07 if i % 4 == 0 else 0.03, pan=0.4, rev=0.1)
        for i, st in enumerate([0, 0.75, 1.5, 2.5, 3.25]):
            s.put(marimba, bar * 4 + st, notes[i % 3] + 24, 0.3, 0.13, -0.3)
        if bar % 2 == 0:
            for n in notes:
                s.put(brass, bar * 4, n + 12, 0.7, 0.09)
    a = [[(0, 76, 1), (1, 79, 0.5), (1.5, 77, 0.5), (2, 76, 2)], [(0, 71, 1), (1, 74, 1), (2, 76, 2)],
         [(0, 77, 1), (1, 81, 1), (2, 84, 1), (3, 81, 1)], [(0, 79, 1.5), (1.5, 77, 0.5), (2, 76, 2)],
         [(0, 81, 1.5), (1.5, 84, 0.5), (2, 88, 2)], [(0, 86, 1), (1, 83, 1), (2, 79, 2)],
         [(0, 84, 1), (1, 81, 1), (2, 77, 1), (3, 81, 1)], [(0, 83, 2), (2, 87, 2)]]
    melody(s, brass, [[(b, n - 12, d) for b, n, d in bar] for bar in a], 8, 0.19, 0.1)
    melody(s, flute, a, 16, 0.22, 0.2)
    return s.mix()


def track_night():
    s = Song(80, 16)
    prog = [(45, 'm7'), (41, 'M7'), (48, 'M'), (43, 'sus'), (45, 'm7'), (50, 'm7'), (41, 'M7'), (52, 'm')] * 2
    for bar, (r, k) in enumerate(prog):
        notes = chord(r, k)
        for n in notes:
            s.put(pad, bar * 4, n + 12, 4, 0.2, rev=0.7)
        s.put(choir, bar * 4, notes[-1] + 12, 4, 0.1, rev=0.7)
        s.put(bass, bar * 4, r - 12, 3.5, 0.28)
        for i in range(4):
            s.put(kalimba, bar * 4 + i + (0.5 if i % 2 else 0), notes[(i * 2 + bar) % len(notes)] + 24, 0.5, 0.11, rng.uniform(-0.6, 0.6), 0.7)
        s.put(tom, bar * 4, 33, vol=0.16, rev=0.5)
        s.put(wood, bar * 4 + 2.5, 86, vol=0.05, pan=0.6, rev=0.8)
    a = [[(0, 81, 2), (2, 84, 2)], [(0, 88, 3)], [(0, 86, 1.5), (1.5, 84, 0.5), (2, 79, 2)], [(0, 81, 4)],
         [(0, 76, 1), (1, 81, 1), (2, 84, 2)], [(0, 86, 2), (2, 89, 2)], [(0, 88, 2), (2, 84, 2)], [(0, 83, 4)]]
    melody(s, bell, a, 4, 0.14, 0.2, 0.8)
    melody(s, flute, a, 8, 0.15, -0.2, 0.8)
    return s.mix()


def boss_track(bpm, root, final=False):
    s = Song(bpm, 16)
    prog = [(root, 'm'), (root, 'm'), (root - 4, 'M'), (root - 2, 'M'), (root, 'm'), (root + 5, 'm'), (root - 4, 'M'), (root - 5, '7')] * 2
    for bar, (r, k) in enumerate(prog):
        notes = chord(r, k)
        for i in range(8):
            s.put(bass, bar * 4 + i * 0.5, r - 12, 0.35, 0.34 if i % 2 == 0 else 0.24)
        for st in [0, 1, 2, 3]:
            s.put(kick, bar * 4 + st, vol=0.46, rev=0.05)
        s.put(snare, bar * 4 + 1, vol=0.24)
        s.put(snare, bar * 4 + 3, vol=0.24)
        if bar % 4 == 3:
            for i in range(8):
                s.put(tom, bar * 4 + 2 + i * 0.25, 52 - i * 2, vol=0.2, pan=i / 8 - 0.5)
        for i in range(8):
            s.put(tom, bar * 4 + i * 0.5 + (0.25 if i in (2, 5) else 0), 38 if i % 3 else 45, vol=0.13, pan=-0.3)
            s.put(shaker, bar * 4 + i * 0.5 + 0.25, vol=0.06, pan=0.5)
        for i, n in enumerate([0, 1, 2, 1, 0, 2, 1, 2]):
            s.put(marimba, bar * 4 + i * 0.5, notes[n % len(notes)] + 24, 0.3, 0.13, 0.35)
        for n in notes:
            s.put(brass, bar * 4, n + 12, 0.4, 0.1)
            s.put(brass, bar * 4 + 1.5, n + 12, 0.3, 0.08)
            if final or bar >= 8:
                s.put(choir, bar * 4, n + 24, 4, 0.14 if final else 0.08, rev=0.6)
    d = root + 24
    a = [[(0, d, 1.5), (1.5, d + 3, 0.5), (2, d + 7, 2)], [(0, d + 5, 1), (1, d + 3, 1), (2, d, 2)],
         [(0, d + 8, 1.5), (1.5, d + 7, 0.5), (2, d + 3, 2)], [(0, d + 5, 2), (2, d + 10, 2)],
         [(0, d + 12, 1.5), (1.5, d + 10, 0.5), (2, d + 7, 2)], [(0, d + 8, 1), (1, d + 5, 1), (2, d + 12, 2)],
         [(0, d + 15, 1), (1, d + 12, 1), (2, d + 8, 1), (3, d + 7, 1)], [(0, d + 11, 4)]]
    melody(s, brass, [[(b, n - 12, dd) for b, n, dd in bar] for bar in a], 4, 0.17, 0.1)
    melody(s, flute, a, 8, 0.22, -0.1)
    return s.mix()


def track_credits():
    s = Song(88, 16)
    prog = [(48, 'M'), (55, 'M'), (45, 'm'), (52, 'm'), (53, 'M'), (48, 'M'), (53, 'M'), (55, 'sus')] * 2
    for bar, (r, k) in enumerate(prog):
        notes = chord(r, k)
        for n in notes:
            s.put(choir, bar * 4, n + 12, 4, 0.14, rev=0.6)
            s.put(pad, bar * 4, n + 12, 4, 0.12, rev=0.5)
        s.put(bass, bar * 4, r - 12, 3, 0.3)
        arp = notes + [notes[0] + 12]
        for i in range(8):
            s.put(kalimba, bar * 4 + i * 0.5, arp[i % len(arp)] + 24, 0.5, 0.12, 0.3 if i % 2 else -0.3)
        if bar >= 8:
            s.put(kick, bar * 4, vol=0.3)
            s.put(wood, bar * 4 + 2, 76, vol=0.1)
    a = [[(0, 76, 2), (2, 79, 2)], [(0, 83, 3), (3, 81, 1)], [(0, 84, 2), (2, 81, 2)], [(0, 79, 4)],
         [(0, 81, 2), (2, 84, 2)], [(0, 88, 3), (3, 86, 1)], [(0, 84, 1), (1, 81, 1), (2, 84, 2)], [(0, 86, 4)]]
    melody(s, flute, a, 0, 0.22, 0.1)
    melody(s, flute, a, 8, 0.24, 0.1)
    melody(s, bell, a, 8, 0.09, -0.3)
    return s.mix()


# ───────────── звуки ─────────────
def sweep(f0, f1, dur, decay=None, shape='sin'):
    t = tt(dur)
    f = f0 * (f1 / f0) ** (t / dur)
    ph = 2 * np.pi * np.cumsum(f) / SR
    s = np.sin(ph) if shape == 'sin' else np.sign(np.sin(ph)) * 0.5
    return s * env(len(t), 0.005, decay, 0.03)


def seq(parts):
    """[(смещение_сек, сигнал, громкость)]"""
    n = max(int(o * SR) + len(s) for o, s, _ in parts)
    out = np.zeros(n)
    for o, s, v in parts:
        i = int(o * SR)
        out[i:i + len(s)] += s * v
    return out


def hiss(dur, lo, hi, decay=None, a=0.01):
    t = tt(dur)
    return bandpass(noise(len(t)), lo, hi) * env(len(t), a, decay, 0.05)


def norm(x, peak=0.7):
    return x / (np.max(np.abs(x)) + 1e-9) * peak


def sfx():
    out = {
        'jump': (seq([(0, sweep(300, 720, 0.16, 0.1), 1), (0, hiss(0.1, 800, 3000, 0.04), 0.3)]), 0.45),
        'land': (seq([(0, sweep(160, 70, 0.1, 0.05), 1), (0, hiss(0.12, 200, 1500, 0.04), 0.8)]), 0.45),
        'spin': (hiss(0.34, 700, 3500, None, 0.14) * (1 + np.sin(2 * np.pi * 17 * tt(0.34))) * 0.5, 0.5),
        'bubble': (seq([(0, sweep(400, 1200, 0.12, 0.08), 1), (0.05, drop(86), 0.8)]), 0.55),
        'dash': (seq([(0, hiss(0.3, 500, 5000, 0.11, 0.02), 1), (0, sweep(900, 200, 0.2, 0.08), 0.4)]), 0.6),
        'hover': (hiss(0.09, 900, 2600, None, 0.04), 0.16),
        'hurt': (seq([(0, sweep(520, 160, 0.3, 0.2, 'sq'), 1), (0, hiss(0.15, 300, 2000, 0.05), 0.6)]), 0.55),
        'die': (seq([(i * 0.11, flute(n, 0.12), 1) for i, n in enumerate([76, 72, 67, 60])]), 0.55),
        'splash': (seq([(0, hiss(0.6, 300, 4000, 0.16), 1), (0.05, drop(70), 0.5), (0.12, drop(76), 0.4)]), 0.55),
        'spark': (seq([(0, bell(88, 1)[:int(0.25 * SR)] * env(int(0.25 * SR), 0.001, 0.07), 1), (0.04, marimba(95, 1)[:int(0.2 * SR)], 0.4)]), 0.3),
        'firefly': (seq([(i * 0.09, bell(n, 1), 1) for i, n in enumerate([76, 81, 85, 88, 93])]), 0.55),
        'page': (seq([(0, hiss(0.25, 2000, 7000, 0.09), 0.5)] + [(0.12 + i * 0.16, kalimba(n, 1), 1) for i, n in enumerate([69, 72, 76, 74])]), 0.6),
        'pop': (seq([(0, sweep(900, 200, 0.12, 0.06), 1), (0, hiss(0.08, 1000, 5000, 0.02), 0.7)]), 0.6),
        'stomp': (seq([(0, sweep(220, 60, 0.18, 0.08), 1), (0, drop(72), 0.5)]), 0.65),
        'spit': (seq([(0, sweep(250, 600, 0.1, 0.05), 1), (0, hiss(0.14, 1500, 5000, 0.05), 0.5)]), 0.35),
        'thud': (seq([(0, sweep(130, 35, 0.4, 0.15), 1), (0, hiss(0.35, 80, 900, 0.09, 0.002), 1)]), 0.75),
        'rumble': (hiss(2.0, 30, 220, None, 0.3) * (1 + 0.5 * np.sin(2 * np.pi * 9 * tt(2.0))), 0.75),
        'creak': (sweep(180, 130, 0.4, None, 'sq') * (0.5 + 0.5 * np.sign(np.sin(2 * np.pi * 34 * tt(0.4)))), 0.22),
        'boing': (np.sin(2 * np.pi * np.cumsum((180 + 420 * tt(0.45)) * (1 + 0.35 * np.sin(2 * np.pi * 22 * tt(0.45)) * np.exp(-tt(0.45) / 0.15))) / SR) * env(int(0.45 * SR), 0.005, 0.18, 0.05), 0.55),
        'chime': (seq([(0, bell(81, 1), 1), (0.12, bell(88, 1), 0.8)]), 0.55),
        'gate': (seq([(0, hiss(1.1, 100, 900, None, 0.2), 0.8)] + [(0.15 * i, bell(n, 1), 0.5) for i, n in enumerate([64, 69, 71, 76])]), 0.6),
        'crystal': (seq([(i * 0.025, bell(int(rng.integers(90, 104)), 1)[:int(0.5 * SR)], 0.5) for i in range(8)] + [(0, hiss(0.3, 3000, 9000, 0.08, 0.002), 1)]), 0.55),
        'checkpoint': (seq([(i * 0.1, marimba(n, 1), 1) for i, n in enumerate([72, 76, 79, 84])] + [(0.4, bell(84, 1), 0.5)]), 0.55),
        'cannon': (seq([(0, sweep(400, 60, 0.3, 0.1), 1), (0, hiss(0.7, 200, 3000, 0.2, 0.002), 1)]), 0.75),
        'light': (seq([(0, sweep(300, 1400, 0.5) * np.linspace(0.2, 1, int(0.5 * SR)), 0.4), (0.3, bell(88, 1), 1), (0.38, bell(95, 1), 0.6)]), 0.55),
        'drum': (seq([(0, tom(36), 1), (0, kick(), 1)]), 0.85),
        'throw': (hiss(0.3, 400, 2500, None, 0.18), 0.45),
        'roar': (lowpass(sum(np.sin(2 * np.pi * np.cumsum(f * (1 + 0.1 * np.sin(2 * np.pi * 27 * tt(1.1)) + 0.25 * np.sin(np.pi * tt(1.1) / 1.1))) / SR) for f in (90, 134, 181)) + noise(int(1.1 * SR)) * 1.2, 900) * env(int(1.1 * SR), 0.08, None, 0.35), 0.75),
        'bosshit': (seq([(0, sweep(200, 50, 0.4, 0.14, 'sq'), 1), (0, hiss(0.3, 500, 6000, 0.07, 0.002), 1), (0.08, bell(76, 1), 0.7)]), 0.75),
        'ui_move': (wood(84), 0.35),
        'ui_ok': (seq([(0, marimba(76, 1), 1), (0.07, marimba(83, 1), 1)]), 0.45),
        'buy': (seq([(i * 0.07, bell(n, 1), 1) for i, n in enumerate([83, 88, 95])]), 0.45),
    }
    for name, (sig, peak) in out.items():
        sig = sig[:int(2.4 * SR)].copy()
        sig[-400:] *= np.linspace(1, 0, 400)
        write(name, norm(sig, peak))
    # «голоса» для диалогов — короткий блип, высоту меняет игра
    t = tt(0.07)
    blip = (np.sin(2 * np.pi * 420 * t) + 0.4 * np.sin(2 * np.pi * 840 * t)) * env(len(t), 0.008, 0.04, 0.02)
    write('talk', norm(blip, 0.3))
    # победная фанфара
    win = seq([(0.00, brass(60, 0.18), 1), (0.18, brass(64, 0.18), 1), (0.36, brass(67, 0.18), 1), (0.54, brass(72, 0.7), 1.2),
               (0.54, brass(64, 0.7), 0.8), (0.54, brass(67, 0.7), 0.8), (0.54, bell(84, 1), 0.7), (0.72, bell(88, 1), 0.6),
               (0.90, bell(91, 1), 0.5), (0.0, tom(43), 0.6), (0.54, tom(36), 1)])
    write('win', norm(win, 0.7))


if __name__ == '__main__':
    sfx()
    tracks = {
        'music_title': track_title, 'music_hub': track_hub, 'music_jungle': track_jungle, 'music_swamp': track_swamp,
        'music_ember': track_ember, 'music_night': track_night, 'music_credits': track_credits,
        'music_boss': lambda: boss_track(140, 50), 'music_final': lambda: boss_track(128, 45, True),
    }
    for name, fn in tracks.items():
        write(name, fn(), flac=True)
        print(name)
    print('ok')
