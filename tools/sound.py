"""Звук: синтез (numpy), Freedoom (BSD) и речь RHVoice (голоса Анна, Александр, Елена, Ирина — LGPL).
python3 sound.py <папка sfx> <freedoom/sounds>   — нужен ffmpeg и RHVoice-test"""
import sys, os, subprocess, wave, re
import numpy as np
from concurrent.futures import ThreadPoolExecutor
SR = 32000; R = np.random.default_rng(4)
def T(s): return np.arange(int(s * SR)) / SR
def noise(s): return R.standard_normal(int(s * SR))
def bp(x, lo, hi, k=2): f = np.fft.rfft(x); q = np.fft.rfftfreq(len(x), 1 / SR); return np.fft.irfft(f * (1 / np.sqrt(1 + (lo / np.maximum(q, 1e-3)) ** (2 * k))) * (1 / np.sqrt(1 + (q / hi) ** (2 * k))), len(x))
def ex(s, tau, a=.002): t = T(s); return np.minimum(t / a, 1) * np.exp(-t / tau)
def mix(n, *p):
    o = np.zeros(int(n * SR))
    for x, at, g in p: i = int(at * SR); m = min(len(x), len(o) - i); o[i:i + m] += x[:m] * g
    return o
def norm(x, p=.9): return x / (np.abs(x).max() + 1e-9) * p
def sat(x, g): return np.tanh(x * g) / np.tanh(g)
def sweep(s, f0, f1, k=1.): t = np.linspace(0, 1, int(s * SR)); return np.sin(2 * np.pi * np.cumsum(f0 + (f1 - f0) * t ** k) / SR)
def rev(x, s=1.2, wet=.3, lo=200, hi=3500): ir = bp(noise(s), lo, hi) * np.exp(-T(s) / (s / 5)); n = len(x) + len(ir); y = np.fft.irfft(np.fft.rfft(x, n) * np.fft.rfft(ir, n), n); return mix(n / SR, (x, 0, 1.), (y / (np.abs(y).max() + 1e-9) * np.abs(x).max(), 0, wet))
def loop(x, f=1.): n = int(f * SR); a = np.linspace(0, 1, n); y = x[:-n].copy(); y[:n] = y[:n] * np.sqrt(a) + x[-n:] * np.sqrt(1 - a); return y
def wet(s, dens=60, lo=250, hi=1800):
    """мокрое чавканье: рой коротких резонансов"""
    o = np.zeros(int(s * SR))
    for _ in range(int(dens * s)): f = np.exp(R.uniform(np.log(lo), np.log(hi))); d = R.uniform(.008, .04); g = sweep(d * 4, f, f * R.uniform(1.2, 2.2)) * ex(d * 4, d * .7, .003); i = int(R.uniform(0, max(s - d * 4, .01)) * SR); o[i:i + len(g)] += g[:len(o) - i] * R.uniform(.2, 1)
    return o + bp(noise(s), 300, 2600) * .35
out = {}
def S(name, x, p=.9): out[name] = norm(x, p)


def fx():
    for i in range(4): f = R.uniform(.9, 1.12); S(f'step_t{i+1}', mix(.28, (bp(noise(.05), 900 * f, 4200) * ex(.05, .008), 0, 1), (sweep(.09, 150 * f, 70) * ex(.09, .025), 0, .8), (bp(noise(.12), 1500, 6000) * ex(.12, .03), .055, .22)), .55); S(f'step_c{i+1}', mix(.3, (bp(noise(.09), 200 * f, 1800) * ex(.09, .018), 0, 1), (sweep(.1, 110 * f, 55) * ex(.1, .03), 0, .9), (bp(noise(.18), 2000, 7000) * ex(.18, .05), .03, .18)), .55); S(f'step_w{i+1}', mix(.35, (sweep(.16, 190 * f, 95) * ex(.16, .035), 0, 1), (bp(noise(.06), 400, 2200) * ex(.06, .012), 0, .7), (sweep(.2, 420 * f, 520) * ex(.2, .06, .05), .08, .05)), .55)
    for i in range(3): S(f'stab{i+1}', mix(.5, (bp(noise(.05), 1500, 7000) * ex(.05, .01), 0, .7), (sweep(.12, 160, 60) * ex(.12, .04), .01, 1), (wet(.35, 90) * ex(.35, .1), .02, .8))); S(f'crack{i+1}', mix(.6, *[(bp(noise(.03), R.uniform(700, 1500), 5000) * ex(.03, .004), a, g) for a, g in ((0, 1.2), (.016, .9), (.034, .7), (.06, .35))], (sweep(.18, 130, 45) * ex(.18, .05), 0, 1.1), (wet(.4, 70) * ex(.4, .1), .03, .55)))
    for i in range(2): S(f'slash{i+1}', mix(.55, (bp(noise(.2), 2500, 9000) * np.hanning(int(.2 * SR)), 0, .7), (wet(.42, 110) * ex(.42, .12), .06, 1))); S(f'chop{i+1}', mix(.8, (sweep(.22, 120, 38) * ex(.22, .07), 0, 1.4), (bp(noise(.05), 900, 5000) * ex(.05, .008), 0, 1), (wet(.7, 100) * ex(.7, .18), .02, 1)))
    S('saw', wet(.42, 130, 300, 2400) * np.sin(np.pi * np.linspace(0, 1, int(.42 * SR))) + bp(noise(.42), 1200, 3400) * np.abs(np.sin(2 * np.pi * 4.8 * T(.42))) * .5, .8); S('gurgle', wet(1.1, 45, 140, 700) * (np.sin(2 * np.pi * 7 * T(1.1)) * .4 + .6) * np.hanning(int(1.1 * SR)) + bp(noise(1.1), 300, 900) * np.hanning(int(1.1 * SR)) * .5); S('spray', bp(noise(.9), 1800, 8000) * ex(.9, .25, .03) * (.6 + .4 * np.sin(2 * np.pi * 9 * T(.9))) + wet(.9, 40) * ex(.9, .3) * .4, .6)
    S('thud', mix(.7, (sweep(.3, 95, 34) * ex(.3, .1), 0, 1.4), (bp(noise(.2), 150, 1100) * ex(.2, .04), 0, .7), (bp(noise(.25), 800, 3500) * ex(.25, .07), .07, .15))); S('smash', mix(1., (sweep(.25, 140, 35) * ex(.25, .08), 0, 1.3), *[(bp(noise(.04), 900, 6000) * ex(.04, .006), a, .9) for a in (0, .02, .05)], (wet(.9, 150, 200, 2200) * ex(.9, .22), .02, 1.2))); S('fountain', bp(noise(2.2), 900, 6500) * (.35 + .65 * np.abs(np.sin(2 * np.pi * 1.3 * T(2.2)))) * ex(2.2, 1.) + wet(2.2, 50) * ex(2.2, .9) * .5, .6)
    S('swing', bp(noise(.32), 500, 2600) * np.hanning(int(.32 * SR)) ** 2, .5); m = lambda f, t: sum(np.sin(2 * np.pi * f * k * T(t) + k) * np.exp(-T(t) * (5 + k * 3)) / k ** .6 for k in (1, 2.76, 5.4, 8.93)); S('metal', rev(m(420, .9) + mix(.9, (bp(noise(.03), 2000, 9000) * ex(.03, .005), 0, 1.)), .8, .25)); S('clink', m(1650, .35), .5)
    S('bottle', rev(mix(.9, (bp(noise(.05), 3000, 11000) * ex(.05, .01), 0, 1.3), *[(m(R.uniform(2200, 5200), .25), R.uniform(0, .4), R.uniform(.05, .3)) for _ in range(26)]), 1., .3)); S('shot', rev(sat(mix(.6, (noise(.02) * ex(.02, .005), 0, 2.), (bp(noise(.35), 100, 3800) * ex(.35, .06), .001, 1.6), (sweep(.25, 170, 40) * ex(.25, .06), 0, 1.6)), 2.4), 1.6, .4)); S('empty', mix(.15, (bp(noise(.02), 1800, 8000) * ex(.02, .003), 0, 1), (m(2400, .08), .01, .3)), .4)
    cr = sum(np.sin(2 * np.pi * np.cumsum((310 + 120 * np.sin(2 * np.pi * .7 * T(1.3)) + 40 * bp(noise(1.3), .5, 9) * 6) * k) / SR) / k for k in (1, 2, 3, 5)); S('door', rev(mix(1.6, (bp(cr, 300, 3000) * np.hanning(len(cr)) * (bp(noise(1.3), 1, 30) * 5 > -.2), .05, .6), (bp(noise(.05), 300, 3000) * ex(.05, .01), 0, 1.), (sweep(.2, 100, 50) * ex(.2, .06), 1.3, .8)), .8, .25), .7); S('locked', mix(.5, *[(bp(noise(.04), 500, 4000) * ex(.04, .008) + mix(.04, (m(900, .04), 0, .4)), a, 1) for a in (0, .09, .22, .3)]), .6)
    S('pick', mix(.25, (bp(noise(.12), 700, 3500) * np.hanning(int(.12 * SR)), 0, 1), (m(1300, .1), .06, .25)), .5); S('pills', mix(1.2, *[(m(R.uniform(2500, 4200), .05) * .5 + bp(noise(.05), 2000, 7000) * ex(.05, .006), a, R.uniform(.4, 1)) for a in np.sort(R.uniform(0, .5, 14))], (bp(noise(.3), 250, 900) * np.hanning(int(.3 * SR)), .75, 1.2)), .6); S('radio_on', mix(.4, (bp(noise(.35), 700, 3200) * ex(.35, .15), .02, .6), (bp(noise(.01), 1000, 6000), 0, 1.5)), .4); S('radio_off', mix(.25, (bp(noise(.16), 700, 3200) * ex(.16, .05), 0, .8), (bp(noise(.01), 1000, 6000), .17, 1.4)), .4)
    S('alert', rev(sum(sweep(1.1, f, f * 1.035) * ex(1.1, .4, .01) for f in (233, 247, 262, 466, 494, 740)) + mix(1.1, (sweep(.5, 80, 34) * ex(.5, .2), 0, 5)), 1.5, .4), .75); S('sting', rev(sat(sum(sweep(2., f, f * .94) * ex(2., .8, .02) for f in (55, 58, 116.5, 123, 311, 330, 622)), 1.5), 2., .5), .8); S('tension', rev(sweep(1.6, 60, 210, 2.) * np.linspace(0, 1, int(1.6 * SR)) ** 2, .5, .4), .6); S('vhs', bp(noise(.5), 200, 5500) * ex(.5, .2, .01) + np.sign(np.sin(2 * np.pi * 50 * T(.5))) * ex(.5, .1) * .4, .5); S('tvoff', sweep(.6, 15000 / 2, 60, .3) * ex(.6, .14) + mix(.6, (bp(noise(.05), 100, 4000) * ex(.05, .01), 0, .8)), .5); S('switch', mix(.5, (sweep(.12, 130, 50) * ex(.12, .04), 0, 1), (m(700, .3), 0, .4), (bp(noise(.03), 900, 6000) * ex(.03, .006), 0, 1)))
    for i in range(3): S(f'far{i+1}', bp(rev(mix(1.4, *[(sweep(.5, R.uniform(60, 140), 34) * ex(.5, .14), a, 1) for a in ((0,), (0, .5), (0, .33, .8))[i]], (m(R.uniform(140, 260), 1.2), .02, .5)), 3.2, 1.2, 60, 900), 40, 700), .6)
    h = mix(1., (sweep(.13, 78, 42) * ex(.13, .05, .01), 0, 1), (sweep(.13, 66, 38) * ex(.13, .05, .01), .26, .75)); S('heart', h, .8)
    t = T(.62); br = lambda lo, hi: bp(noise(.62), lo, hi) * np.hanning(len(t)); S('breath', mix(1.6, (br(700, 2600), 0, 1), (br(350, 1500), .75, .8)), .35)


def show():
    """публика «Эфира»: аплодисменты и звон парирования"""
    s = 3.6; o = np.zeros(int(s * SR)); r = np.random.default_rng(9)
    for i in range(900): at = min(abs(r.normal(.9, 1.0)), s - .1); f = r.uniform(700, 2400); c = bp(r.standard_normal(int(.035 * SR)), f * .6, f * 1.7) * np.exp(-np.arange(int(.035 * SR)) / SR / r.uniform(.004, .010)); k = int(at * SR); m = min(len(c), len(o) - k); o[k:k + m] += c[:m] * r.uniform(.2, 1)
    out['applause'] = norm(sat(rev(bp(o, 180, 5200), .9, .4)[:len(o)] * np.minimum(1, (s - T(s)) / 1.6), 1.6), .7)
    out['clang'] = norm(sum(np.sin(2 * np.pi * f * T(1.1)) * ex(1.1, d) * g for f, d, g in ((1870, .22, 1), (2743, .16, .8), (4120, .10, .6), (6310, .05, .5), (933, .12, .5))) + bp(noise(1.1), 1500, 9000) * ex(1.1, .012) * 2, .9)


def beds():
    t = T(25); lf = lambda f, p=0: .5 + .5 * np.sin(2 * np.pi * f * t + p)
    S('amb', loop(sum(np.sin(2 * np.pi * f * t + 3 * np.sin(2 * np.pi * .05 * t + f)) * g * (.4 + .6 * lf(r, f)) for f, g, r in ((41, 1, .04), (43.5, .8, .08), (61.5, .5, .12), (82.7, .25, .08), (164, .05, .16))) + bp(noise(25), 60, 420) * .5 * (.4 + .6 * lf(.08)) + bp(noise(25), 900, 2600) * .035 * lf(.04), 2), .55)
    S('tense', loop(sum(np.sin(2 * np.pi * f * t + 4 * np.sin(2 * np.pi * r * t)) * g for f, g, r in ((55, 1, .1), (58.3, .8, .07), (233, .10, .3), (246.9, .10, .23), (349, .05, .37), (370, .05, .41))) * (.6 + .4 * lf(.24)) + bp(noise(25), 300, 1200) * .15 * lf(.12), 2), .5)
    def beat(bpm, bars, boss=False):
        b = 60 / bpm; n = b * 4 * bars; o = []; k = lambda: sat(sweep(.32, 150, 38, .35) * ex(.32, .1), 2.); sn = lambda: mix(.22, (bp(noise(.22), 500, 6500) * ex(.22, .05), 0, 1), (sweep(.12, 260, 140) * ex(.12, .04), 0, 1)); hat = lambda: bp(noise(.05), 5000, 13000) * ex(.05, .012); clang = lambda f: sum(np.sin(2 * np.pi * f * m * T(.6)) * np.exp(-T(.6) * (7 + m)) for m in (1, 2.76, 5.4)) * .5
        for q in range(bars * 16):
            at = q * b / 4; s = q % 16; bar = q // 16
            if s in ((0, 3, 6, 8, 11, 14) if boss else (0, 6, 8, 14)): o.append((k(), at, 1.))
            if s in (4, 12): o.append((sn(), at, .55))
            if q % 2 == 0: o.append((hat(), at, .16))
            if s == 10 or (boss and s == 2): o.append((clang((311, 233, 294, 220)[bar % 4]), at, .22))
        x = mix(n, *[(a, p, g) for a, p, g in o]); tt = T(n); note = np.array([41.2, 41.2, 43.65, 38.9] if not boss else [36.7, 38.9, 36.7, 43.65])[(tt // (b * 4)).astype(int) % 4]; ph = np.cumsum(note) / SR; gate = (np.floor(tt / (b / 4)) % 4 != 3) * np.exp(-((tt % (b / 4)) / (b / 4)) * 1.2); bass = sat(((ph * 2) % 1 * 2 - 1) + ((ph * 2.015) % 1 * 2 - 1), 1.6); f = bp(bass * gate, 40, 620); str_ = sum(np.sin(2 * np.pi * np.cumsum(note * m) / SR + 2 * np.sin(2 * np.pi * 5.5 * tt)) for m in (12, 12.71, 17.95)) * .05 * (.4 + .6 * np.sin(np.pi * (tt % (b * 16)) / (b * 16))); return sat(x + f * .8 + str_, 1.2)
    S('chase', beat(132, 8), .62); S('boss', beat(148, 8, True), .66); S('buzz', loop(sum(np.sign(np.sin(2 * np.pi * 100 * T(4) + k)) * .2 for k in (0, .3)) * (.8 + .2 * bp(noise(4), .5, 6)) + bp(noise(4), 3000, 9000) * .12, .5), .25); S('static', loop(bp(noise(5), 300, 9000) * (.8 + .4 * bp(noise(5), .5, 8)), .5), .3)
    m = T(24); notes = [220, 261.6, 329.6, 311.1, 220, 246.9, 293.7, 277.2]; o = [(sum(np.sin(2 * np.pi * f * k * T(3.4) * (1 + .0008 * np.sin(2 * np.pi * 5 * T(3.4)))) * np.exp(-T(3.4) * (1.1 + k)) / k ** 1.6 for k in (1, 2, 3, 4.02)), i * 1.5, 1.) for i, f in enumerate(notes * 2)]; w = rev(mix(26, *o), 2.4, .5); w = w[:25 * SR]; idx = np.arange(len(w)) + 60 * np.sin(2 * np.pi * .6 * np.arange(len(w)) / SR) + 18 * np.sin(2 * np.pi * 4.1 * np.arange(len(w)) / SR); w = np.interp(idx, np.arange(len(w)), w); S('music_box', loop(bp(w, 180, 3200) + out['amb'][:0].sum() + bp(noise(25), 500, 5000) * .02, 1), .55)


def load(p, tr=1.): 
    raw = subprocess.run(['ffmpeg', '-v', 'error', '-i', p, '-ac', '1', '-ar', str(int(SR / tr)), '-f', 's16le', '-'], capture_output=True).stdout; return np.frombuffer(raw, '<i2') / 32768.
def freedoom(d):
    g = lambda n, tr=1.: load(f'{d}/ds{n}.wav', tr)
    for name, src, tr in (('hurt1', 'plpain', .92), ('hurt2', 'oof', .9), ('die', 'pldeth', .9), ('e_die1', 'podth1', .82), ('e_die2', 'podth2', .82), ('e_die3', 'podth3', .8), ('e_die4', 'pdiehi', .8), ('e_pain1', 'popain', .82), ('e_pain2', 'dmpain', .85), ('growl1', 'posact', .8), ('growl2', 'bgact', .75), ('growl3', 'dmact', .8), ('roar', 'bossit', .85), ('boss_pain', 'bospit', .8), ('boss_die', 'bosdth', .8), ('rush', 'sgtsit', .8), ('slop', 'slop', .9)):
        try: S(name, rev(bp(g(src, tr), 90, 9000), .9, .18), .8)
        except Exception as e: print('нет', src, e)


V, D, B_, E1, E2, I_ = 'anna', 'director', 'brother', 'thug', 'thug2', 'narr'
LINES = {
 'v1': (V, 'Эй. Эй! Ты, в морге. Если слышишь — не кричи. Меня зовут Вера. Я заперта в пультовой.'),
 'v2': (V, 'Сейчас четыре сорок четыре. Ты в эфире. Они смотрят, как ты умираешь. Давай испортим им программу.'),
 'v3': (V, 'За дверью санитар. Держись темноты. Не видят — значит, тебя нет.'),
 'v4': (V, 'Подойди сзади и удерживай удар. Чем дольше держишь, тем выше рейтинг. Прости. Здесь так считают.'),
 'v5': (V, 'Душевая. Их двое. Брось бутылку, и они пойдут на звук.'),
 'v6': (V, 'Стой. Слышишь? Он бежит! Бей!'),
 'v7': (V, 'Операционная. Твой брат был здесь, Марк. Ключ от отделения на столе, у дальней стены.'),
 'v8': (V, 'Данила перевели в архив. Он сильный. Продержался в эфире одиннадцать минут.'),
 'v9': (V, 'Архив. Здесь хранят плёнки. Все они заканчиваются одинаково.'),
 'v10': (V, 'Ты слушал плёнку. Жаль. Зрители так тебя полюбили.'),
 'v11': (V, 'Сто процентов аудитории. Такого не делал никто. Подойди к пульту, Марк. Программе нужен новый режиссёр.'),
 'v12': (V, 'Не надо. Марк. Там темно. Там никого. Там'),
 'v13': (V, 'Добрый вечер, дорогие телезрители. В эфире второй сезон.'),
 'vk1': (V, 'Чисто.'), 'vk2': (V, 'Хороший кадр.'), 'vk3': (V, 'Рейтинг растёт.'), 'vk4': (V, 'Не смотри на него. Иди.'),
 'b1': (B_, 'Это Данил Ветров. Если кто-то найдёт плёнку. Веры нет. Слышите? Голос по рации — это и есть программа. Она ведёт тебя туда, где лучше свет. Марк, если это ты. Не слушай её.'),
 'r1': (D, 'Добро пожаловать в студию номер один. Финал сезона!'), 'r2': (D, 'Камеры! Свет! Кровь!'), 'r3': (D, 'Рейтинг растёт! Ещё!'), 'r4': (D, 'Не попал. Дубль второй!'), 'r5': (D, 'Снимаем. Без остановки.'),
 't_see1': (E1, 'Вон он!'), 't_see2': (E1, 'Режь его!'), 't_see3': (E2, 'Держи курьера!'), 't_lost1': (E1, 'Куда он делся?'), 't_lost2': (E2, 'Выходи. Всё равно найдём.'), 't_hear1': (E1, 'Кто здесь?'), 't_hear2': (E2, 'Я слышу тебя.'), 't_calm1': (E1, 'Показалось.'), 't_calm2': (E2, 'Крысы.'), 't_idle1': (E1, 'Камера смотрит. Улыбайся.'), 't_idle2': (E2, 'Скоро четыре сорок четыре.'), 't_body': (E1, 'Он убил наших!')}
def speech(k):
    who, txt = LINES[k]; prof, rate, pitch = {V: ('anna', 92, 88), D: ('aleksandr', 78, 60), B_: ('aleksandr', 96, 105), E1: ('aleksandr', 104, 74), E2: ('aleksandr', 86, 62)}[who]; f = f'/tmp/_rh_{os.getpid()}_{k}.wav'; subprocess.run(['RHVoice-test', '-p', prof, '-r', str(rate), '-t', str(pitch), '-o', f], input=txt.encode(), check=True, capture_output=True); tr = {V: 1., D: .80, B_: 1., E1: .86, E2: .80}[who]; x = load(f, tr); os.remove(f); g = np.random.default_rng(len(txt)); n = g.standard_normal(len(x)); env = np.convolve(np.abs(x), np.ones(1200) / 1200, 'same'); x = norm(x)
    if who == V: y = sat(bp(x, 420, 2900, 3), 3.) + bp(n, 600, 3200) * (.035 + .10 * env); y *= 1 - .5 * (bp(n, 1, 14) > .06)
    elif who == B_: i = np.arange(len(x)); y = np.interp(i + 26 * np.sin(2 * np.pi * .9 * i / SR) + 8 * np.sin(2 * np.pi * 6 * i / SR), i, bp(x, 200, 3400, 3)); y = sat(y, 2.) + bp(n, 800, 6000) * .05
    elif who == D: t = np.arange(len(x)) / SR; y = sat(x * (1 + .5 * np.sin(2 * np.pi * 50 * t)) + bp(x, 80, 300) * .8, 3.); y = rev(bp(y, 90, 4200), 1.1, .35)
    else: y = rev(sat(x, 2.2), .8, .25)
    out[k] = norm(y, .9)


def save(d, items):
    os.makedirs(d, exist_ok=True)
    def w(k): p = subprocess.Popen(['ffmpeg', '-v', 'error', '-y', '-f', 's16le', '-ar', str(SR), '-ac', '1', '-i', '-', '-compression_level', '8', f'{d}/{k}.flac'], stdin=subprocess.PIPE); p.communicate((np.clip(items[k], -1, 1) * 32767).astype('<i2').tobytes())
    with ThreadPoolExecutor(4) as e: list(e.map(w, items))
if __name__ == '__main__':
    d = sys.argv[1]; fx(); show(); beds(); freedoom(sys.argv[2])
    for k in LINES: speech(k)
    save(d, out); L = '\n'.join(f'  {k} = {{ who = "{v[0]}", t = {len(out[k]) / SR:.2f}, text = "{v[1]}" }},' for k, v in LINES.items()); open(os.path.join(d, '..', 'scripts', 'lines.lua'), 'w').write('-- создано tools/sound.py\nreturn {\n' + L + '\n}\n'); print(len(out), 'звуков')
