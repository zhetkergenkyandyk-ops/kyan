#!/usr/bin/env python3
"""Рисует звуки и музыку игры «Милый Офис» (свои, без чужих файлов): python3 tools/make_sounds.py"""
import math, os, random, struct, wave

OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'game', 'sounds')
RATE = 22050


def save(name, buf):
    peak = max(1e-6, max(abs(x) for x in buf))
    k = min(1.0, 0.9 / peak)
    with wave.open(os.path.join(OUT, name + '.wav'), 'wb') as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(b''.join(struct.pack('<h', int(x * k * 32767)) for x in buf))


def tone(buf, start, freq, dur, vol=0.5, decay=6.0, slide=0.0, harm=0.25):
    i0, n = int(start * RATE), int(dur * RATE)
    if len(buf) < i0 + n:
        buf.extend([0.0] * (i0 + n - len(buf)))
    ph = 0.0
    for i in range(n):
        t = i / RATE
        ph += 2 * math.pi * (freq + slide * t) / RATE
        env = min(1.0, t * 200) * math.exp(-decay * t) * min(1.0, (dur - t) * 100)
        buf[i0 + i] += vol * env * (math.sin(ph) + harm * math.sin(2 * ph) + harm * 0.4 * math.sin(3 * ph))


def note(n):                       # n — полутоны от ля первой октавы
    return 440.0 * 2 ** (n / 12)


def make(name, notes):
    buf = []
    for args in notes:
        tone(buf, *args)
    save(name, buf)


os.makedirs(OUT, exist_ok=True)
random.seed(7)
make('pop', [(0, 420, .12, .35, 28, 2600)])
make('coin', [(0, note(14), .09, .35, 20), (.07, note(19), .28, .35, 12)])
make('level', [(0, note(3), .12, .4, 12), (.09, note(7), .12, .4, 12), (.18, note(10), .3, .4, 9)])
make('join', [(0, note(-2), .14, .45, 10), (.12, note(5), .3, .45, 8)])
make('place', [(0, 180, .16, .6, 22, -500)])
make('oops', [(0, 330, .3, .4, 7, -700)])
make('ring', [(i * .11, note(17 if i % 2 == 0 else 15), .1, .3, 10) for i in range(5)])
make('click', [(0, 900, .05, .25, 60)])
make('fanfare', [(0, note(3), .15, .35, 7), (.13, note(3), .1, .3, 9), (.24, note(10), .6, .35, 4),
                 (.24, note(7), .6, .25, 4), (.24, note(15), .6, .2, 4)])

# музыка: спокойная «шкатулка» по кругу, 16 тактов
buf = [0.0]
beat = 0.42
chords = [(-9, -5, -2), (-12, -9, -5), (-16, -12, -9), (-14, -10, -7)]  # до, ля минор, фа, соль
scale = [3, 5, 7, 10, 12, 15, 17, 19]
last = 3
for bar in range(16):
    c = chords[bar % 4]
    t0 = bar * beat * 4
    tone(buf, t0, note(c[0] - 12), beat * 3.6, .22, 1.2, 0, .1)
    for i in range(8):
        tone(buf, t0 + i * beat / 2, note(c[[0, 1, 2, 1][i % 4]]), beat * .9, .09, 4.0, 0, .1)
    for i in range(4):
        if random.random() < .72:
            last = max(0, min(len(scale) - 1, last + random.choice([-2, -1, -1, 1, 1, 2])))
            tone(buf, t0 + i * beat, note(scale[last]), beat * 1.6, .17, 3.2, 0, .15)
n = int(16 * beat * 4 * RATE)
tail = buf[n:]
buf = buf[:n]
for i, x in enumerate(tail):          # хвост последних нот — в начало, чтобы петля не щёлкала
    buf[i] += x
save('music', buf)
print('звуки готовы:', sorted(os.listdir(OUT)))
