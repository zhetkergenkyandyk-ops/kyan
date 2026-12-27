"""Внешний вид всех 50 монстров: M[id] = (описание тела, стиль анимации).
Игровые параметры и досье — в game/data/monsters.lua (те же id)."""

PALE = (178, 164, 152); DEAD = (138, 140, 128); DROWN = (112, 132, 126); ASH = (112, 104, 100)
TAN = (172, 128, 100); RAW = (150, 46, 40); WHITE = (206, 196, 188); GREY = (150, 146, 140)

M = {}


def mon(i, style=None, **spec):
    spec.setdefault('seed', len(M) + 3)
    M[i] = (spec, style or {})


# ===================== ОБЫЧНЫЕ (16) =====================
mon('kopirshik', dict(arms='down', twitch=0.8, attack='grab', special='twist', tilt=0.22),
    head='faceless', skin=(170, 162, 158), skinkind='porcelain', finger=1.45, arms=1.08, wear=('shirt', 'pants'),
    c1=(96, 74, 52), c2=(38, 46, 62), blood=0.3, build=0.9, feet='shoe')
mon('polzun', dict(arms='claws', twitch=1.0, gait='crawl', attack='claw', special='twist'),
    head='gaunt', mouth='wide', eyes='milky', skin=(150, 140, 128), skinkind='rot', build=0.68, arms=1.3, legs=1.1,
    finger=1.4, claws=0.035, hair='bald_tufts', wear=('loincloth',), c2=(70, 62, 50), blood=1.2, height=1.75)
mon('utoplennik', dict(arms='forward', twitch=0.25, limp=0.4, attack='grab', special='emerge', tilt=0.3, jaw=0.18),
    head='human', mouth='open', eyes='milky', skin=DROWN, skinkind='wet', build=1.12, wear=('shirt', 'pants'),
    c1=(46, 64, 62), c2=(28, 34, 34), hair='short', haircol=(20, 24, 18), blood=0.4, feats=('leeches',), feet='foot')
mon('poveshenny', dict(arms='hang', twitch=0.3, attack='grab', special='hang', tilt=0.75, jaw=0.2),
    head='gaunt', mouth='open', eyes='red', skin=(128, 112, 124), neck=2.1, build=0.82, wear=('suit',), c1=(34, 30, 34),
    blood=0.6, feats=('rope_neck',), feet='shoe', height=1.88)
mon('krikunya', dict(arms='claws', twitch=0.7, attack='scream', special='scream', jaw=0.15),
    head='long', skin=PALE, hair='long', haircol=(14, 10, 10), build=0.75, wear=('gown',), c1=(182, 176, 168),
    claws=0.02, blood=1.4)
mon('gvozdar', dict(arms='hang', twitch=0.55, limp=0.6, attack='claw', special='cry'),
    head='human', mouth='stitched', eyes='red', skin=TAN, build=1.15, wear=('pants',), c2=(62, 48, 34),
    feats=('nails', 'hook'), blood=2.0, ribs=False)
mon('sheptun', dict(arms='pray', twitch=0.9, attack='bite', special='lurk', tilt=-0.3),
    head='gaunt', mouth='stitched', eyes='black', skin=ASH, build=0.7, neck=1.25, finger=1.5, wear=('robe', 'hood'),
    c1=(28, 26, 30), blood=0.3, height=1.72)
mon('razduty', dict(arms='wide', twitch=0.2, limp=0.3, attack='grab', special='cry'),
    head='human', mouth='open', eyes='dead', skin=(158, 148, 108), skinkind='rot', build=1.3, shoulders=1.6, waist=1.4, hips=1.2,
    wear=('pants',), c2=(58, 46, 30), feats=('bloat',), blood=1.0, headsize=0.95, height=1.82)
mon('medsestra', dict(arms='weapon', twitch=1.0, limp=0.25, attack='weapon', special='twist', tilt=0.35),
    head='faceless', skin=PALE, build=0.85, shoulders=0.88, hips=1.05, wear=('dress', 'apron', 'cap_nurse'),
    c1=(192, 188, 176), c2=(170, 164, 150), hair='bob', haircol=(36, 20, 14), feats=('syringe',), blood=1.8, height=1.72)
mon('malchik', dict(arms='behind', twitch=0.45, attack='bite', special='laugh', tilt=0.2),
    head='human', eyes='black', mouth='closed', skin=WHITE, height=1.18, headsize=1.32, build=0.8, legs=0.9,
    wear=('shirt', 'shortsleeve', 'pants'), c1=(150, 148, 140), c2=(30, 34, 54), hair='short', haircol=(16, 12, 10), blood=0.5)
mon('babka', dict(arms='hold', twitch=0.25, limp=0.35, attack='throw', special='offer', tilt=0.18),
    head='gaunt', mouth='open', eyes='milky', skin=(160, 130, 108), height=1.55, hunch=0.55, build=1.05, waist=1.2,
    wear=('dress', 'apron', 'hood'), c1=(78, 30, 34), c2=(150, 136, 108), hair='bob', haircol=(178, 174, 168),
    feats=('pie',), blood=0.9)
mon('motyl', dict(arms='claws', twitch=0.9, gait='float', attack='bite', special='spread'),
    head='eye', eyes='red', skin=(112, 92, 76), skinkind='rot', build=0.72, feats=('bwings',), claws=0.04,
    blood=0.4, height=1.7)
mon('osvezhevanny', dict(arms='claws', twitch=0.8, limp=0.2, attack='claw', special='scream', jaw=0.2),
    head='skull', eyes='hollow', skin=RAW, skinkind='raw', build=0.92, claws=0.03, blood=2.2, ribs=True)
mon('istukan', dict(arms='down', twitch=0.0, attack='grab', special='point'),
    head='faceless', skin=(132, 130, 120), skinkind='stone', build=1.3, shoulders=1.2, height=2.05, hand=1.25,
    blood=0.8, wear=('loincloth',), c2=(90, 84, 70))
mon('pugalo', dict(arms='out', twitch=0.6, limp=0.3, attack='claw', special='twist', tilt=0.45),
    head='sack', eyes='glow', eyecol=(255, 140, 30), eyeglow=1.8, skin=(116, 90, 56), skinkind='sack', build=0.8,
    wear=('shirt', 'pants', 'hat'), c1=(92, 46, 34), c2=(56, 50, 34), feats=('straw', 'pole'), blood=0.7, height=1.9, feet='shoe')
mon('krysolov', dict(arms='weapon', twitch=0.4, attack='weapon', special='bow', tilt=0.12),
    head='gaunt', mouth='open', eyes='dead', skin=(140, 124, 104), build=0.85, hunch=0.3, wear=('coat', 'pants', 'hat', 'gloves'),
    c1=(48, 40, 30), c2=(34, 30, 26), hair='long', haircol=(70, 60, 48), feats=('rats', 'hook'), blood=0.8, feet='shoe')

# ===================== НЕОБЫЧНЫЕ (14) =====================
mon('zheztyrnak', dict(arms='claws', twitch=0.35, attack='claw', special='bow'),
    head='human', eyes='glow', eyecol=(255, 190, 40), eyeglow=1.4, skin=(186, 134, 98), build=0.82, wear=('gown', 'vest'),
    c1=(20, 70, 66), c2=(110, 20, 26), hair='verylong', haircol=(10, 8, 8), claws=0.17, clawcol=(196, 118, 52),
    blood=1.3, height=1.78)
mon('dvoynik', dict(arms='down', twitch=0.15, attack='grab', special='twist'),
    head='human', eyes='black', mouth='closed', skin=(190, 170, 158), wear=('coat', 'pants', 'shirt'), c1=(66, 72, 52),
    c2=(36, 36, 40), hair='short', haircol=(40, 28, 18), feats=('bag',), blood=0.35, feet='shoe')
mon('pochtalyon', dict(arms='hold', twitch=0.5, limp=0.5, attack='throw', special='offer', tilt=-0.2),
    head='skull', eyes='glow', eyecol=(120, 220, 255), eyeglow=1.6, skin=(130, 116, 96), skinkind='rot', build=0.72,
    wear=('coat', 'pants', 'hat'), c1=(30, 46, 70), c2=(26, 30, 40), feats=('bag',), blood=0.7, feet='shoe', height=1.9)
mon('protivogaz', dict(arms='weapon', twitch=0.3, attack='weapon', special='point'),
    head='gasmask', eyes='human', skin=(130, 112, 96), build=1.08, wear=('coat', 'pants', 'hood', 'gloves'), c1=(56, 62, 38),
    c2=(40, 44, 30), feats=('cleaver',), blood=1.0, feet='shoe', height=1.86)
mon('marionetka', dict(arms='out', twitch=1.3, limp=0.5, attack='claw', special='twist', tilt=0.55, jaw=0.3),
    head='porcelain', skinkind='bark', skin=(168, 118, 70), eyes='human', eyecol=(20, 20, 20), build=0.66, arms=1.12,
    wear=('vest', 'loincloth'), c1=(110, 24, 28), c2=(60, 16, 20), hair='bob', haircol=(120, 52, 20), feats=('strings',),
    blood=0.6, height=1.7)
mon('dantist', dict(arms='claws', twitch=0.6, attack='grab', special='offer', tilt=0.15),
    head='human', mouth='wide', eyes='dead', skin=(176, 148, 130), build=1.1, hunch=0.25, wear=('coat', 'apron', 'pants', 'shirt'),
    c1=(176, 178, 164), c2=(120, 96, 72), hair='bald_tufts', haircol=(120, 112, 100), feats=('dentist',), blood=2.0, feet='shoe')
mon('myasnik', dict(arms='weapon', twitch=0.2, limp=0.2, attack='weapon', special='raise'),
    head='sack', eyes='hollow', skin=(182, 126, 108), build=1.45, waist=1.3, shoulders=1.28, arms=1.05, hand=1.3,
    wear=('pants', 'apron'), c1=(80, 60, 44), c2=(150, 132, 112), feats=('cleaver', 'hook'), blood=2.6, height=2.12, feet='shoe')
mon('nevesta', dict(arms='pray', twitch=0.2, gait='float', attack='claw', special='cry', tilt=-0.25),
    head='long', eyes='glow', eyecol=(200, 230, 255), eyeglow=1.0, skin=(184, 186, 190), build=0.74, wear=('gown', 'hood'),
    c1=(212, 206, 194), hair='verylong', haircol=(34, 26, 22), claws=0.025, blood=1.2, height=1.82)
mon('telegolovy', dict(arms='hang', twitch=1.1, attack='grab', special='twist'),
    head='tv', skin=(128, 112, 104), build=0.86, wear=('suit',), c1=(46, 40, 30), blood=0.4, feet='shoe', finger=1.25, height=1.95)
mon('ten', dict(arms='hang', twitch=0.5, attack='claw', special='lurk'),
    head='faceless', skin=(20, 16, 26), skinkind='void', build=0.7, arms=1.45, legs=1.12, finger=1.8, claws=0.07,
    clawcol=(8, 6, 10), blood=0.0, height=2.0)
mon('piyavochnik', dict(arms='forward', twitch=0.4, limp=0.45, attack='grab', special='emerge'),
    head='maw', eyes='none', skin=(96, 110, 82), skinkind='wet', build=1.18, wear=('loincloth',), c2=(40, 36, 24),
    feats=('leeches',), blood=0.8)
mon('sshity', dict(arms='down', twitch=0.6, limp=0.55, attack='claw', special='raise', tilt=0.3),
    head='human', mouth='stitched', eyes='milky', skin=(154, 150, 122), skinkind='rot', build=1.3, shoulders=1.35,
    extra_arms=True, arms=1.1, wear=('wraps', 'loincloth'), c1=(128, 110, 84), c2=(70, 52, 36), blood=1.6, height=2.15)
mon('slepoy', dict(arms='claws', twitch=1.0, attack='claw', special='lurk', jaw=0.25),
    head='maw', eyes='none', skin=(182, 150, 138), build=0.8, hunch=0.5, arms=1.25, claws=0.11, clawcol=(208, 192, 150),
    wear=('loincloth',), c2=(60, 50, 40), blood=1.3, height=1.9, feats=('spikes',))
mon('zemleroy', dict(arms='claws', twitch=0.5, gait='crawl', attack='bite', special='emerge'),
    head='beast', eyes='red', skin=(108, 78, 56), skinkind='rot', build=1.2, shoulders=1.3, arms=1.25, legs=0.8,
    hand=1.6, claws=0.12, clawcol=(150, 138, 110), blood=0.7, height=1.6)

# ===================== РЕДКИЕ (10) =====================
mon('albasty', dict(arms='claws', twitch=0.45, attack='grab', special='laugh', tilt=0.15),
    head='gaunt', mouth='wide', eyes='glow', eyecol=(255, 70, 30), eyeglow=1.5, skin=(196, 162, 120), build=1.02,
    hips=1.15, wear=('gown',), c1=(94, 74, 40), hair='verylong', haircol=(186, 138, 44), claws=0.05,
    blood=1.4, height=2.08, feats=('fire',))
mon('mystan', dict(arms='weapon', twitch=0.6, limp=0.7, attack='throw', special='point', tilt=0.25),
    head='long', eyes='glow', eyecol=(150, 255, 70), eyeglow=1.6, skin=(128, 124, 92), height=1.62, hunch=0.85, build=0.7,
    wear=('robe', 'hood'), c1=(46, 26, 40), hair='wild', haircol=(160, 156, 140), claws=0.06, feats=('lantern', 'bones'), blood=0.8)
mon('glaz', dict(arms='hang', twitch=0.2, attack='grab', special='spread'),
    head='eye', eyes='human', eyecol=(40, 120, 190), skin=(188, 140, 128), build=0.62, arms=1.35, legs=1.2, finger=1.55,
    neck=1.3, blood=0.9, height=2.02, claws=0.02)
mon('tonky', dict(arms='hang', twitch=0.15, attack='grab', special='point', tilt=0.2),
    head='faceless', skin=(208, 204, 200), build=0.6, legs=1.45, arms=1.55, finger=1.9, neck=1.2, headsize=0.9,
    wear=('suit',), c1=(14, 14, 18), blood=0.0, height=2.55, feet='shoe')
mon('chumnoy', dict(arms='weapon', twitch=0.2, attack='throw', special='bow'),
    head='beak', eyes='glow', eyecol=(255, 60, 20), eyeglow=1.2, skin=(120, 100, 90), build=0.95, wear=('robe', 'hat', 'gloves'),
    c1=(22, 18, 16), feats=('lantern', 'bag'), blood=0.6, height=2.02)
mon('pauchiha', dict(arms='claws', twitch=0.8, attack='bite', special='spread'),
    head='maw', eyes='none', skin=(140, 110, 110), build=0.76, wear=('vest',), c1=(30, 18, 22), hair='long',
    haircol=(12, 8, 10), feats=('spiderlegs',), extra_arms=True, claws=0.04, blood=1.1, height=1.95)
mon('klown', dict(arms='hold', twitch=0.7, attack='bite', special='laugh', tilt=0.3),
    head='clown', mouth='wide', eyes='glow', eyecol=(255, 210, 40), eyeglow=1.3, skin=(208, 204, 196), build=1.15,
    wear=('shirt', 'pants', 'gloves'), c1=(150, 40, 36), c2=(34, 44, 110), hair='wild', haircol=(176, 60, 12),
    feats=('balloon',), claws=0.02, blood=1.7, feet='shoe', height=1.92)
mon('svyashennik', dict(arms='pray', twitch=0.35, attack='weapon', special='raise'),
    head='skull', eyes='glow', eyecol=(255, 30, 20), eyeglow=2.2, skin=(122, 100, 84), skinkind='burnt', build=1.0,
    wear=('robe', 'hood'), c1=(16, 12, 14), feats=('candle', 'chains'), blood=1.1, height=2.0)
mon('snezhnaya', dict(arms='hold', twitch=0.1, gait='float', attack='scream', special='cry', tilt=-0.2),
    head='porcelain', skinkind='frost', skin=(150, 186, 214), eyes='glow', eyecol=(130, 210, 255), eyeglow=2.0,
    build=0.78, wear=('gown', 'hood'), c1=(148, 172, 196), hair='verylong', haircol=(214, 226, 236), claws=0.05,
    clawcol=(150, 210, 240), feats=('frostspikes', 'doll'), blood=0.25, height=2.1)
mon('kukla', dict(arms='forward', twitch=1.2, attack='grab', special='twist', tilt=0.4),
    head='porcelain', skinkind='porcelain', skin=(226, 208, 196), eyes='human', eyecol=(50, 130, 200), height=1.22,
    headsize=1.4, build=0.85, wear=('dress', 'apron'), c1=(104, 26, 40), c2=(206, 196, 176), hair='long',
    haircol=(178, 134, 56), blood=1.0, feet='shoe')

# ===================== ЭПИЧЕСКИЕ (6) =====================
mon('byk', dict(arms='weapon', twitch=0.35, attack='weapon', special='raise', jaw=0.1),
    head='bull', eyes='glow', eyecol=(255, 50, 10), eyeglow=2.0, skin=(104, 66, 52), build=1.5, shoulders=1.4, waist=1.15,
    hand=1.35, feet='hoof', wear=('loincloth',), c2=(78, 30, 24), feats=('bighorns', 'machete', 'chains'), blood=1.6,
    height=2.45, hunch=0.2)
mon('graf', dict(arms='behind', twitch=0.05, attack='bite', special='bow'),
    head='human', mouth='open', eyes='glow', eyecol=(255, 20, 20), eyeglow=1.8, skin=(204, 196, 196), build=0.95,
    shoulders=1.08, wear=('suit', 'coat'), c1=(20, 8, 12), c2=(60, 6, 10), hair='bob', haircol=(12, 10, 14),
    claws=0.04, feats=('fangs',), blood=1.3, feet='shoe', height=1.98)
mon('zhnica', dict(arms='hang', twitch=0.15, gait='float', attack='weapon', special='raise'),
    head='skull', eyes='glow', eyecol=(90, 255, 200), eyeglow=2.4, skin=(150, 134, 110), build=0.62, wear=('robe', 'hood'),
    c1=(30, 28, 30), feats=('scythe', 'bones'), finger=1.3, blood=0.8, height=2.25)
mon('vendigo', dict(arms='claws', twitch=0.9, attack='claw', special='scream', jaw=0.15),
    head='deer', eyes='glow', eyecol=(160, 230, 255), eyeglow=2.5, skin=(96, 84, 74), skinkind='rot', build=0.64,
    arms=1.5, legs=1.3, digi=True, hand=1.3, finger=1.7, claws=0.12, clawcol=(40, 30, 22), hunch=0.45,
    feats=('antlers', 'spikes'), ribs=True, blood=1.8, height=2.5, wear=('loincloth',), c2=(46, 36, 26))
mon('zhalmauyz', dict(arms='claws', twitch=0.7, attack='bite', special='laugh'),
    head='gaunt', mouth='wide', eyes='glow', eyecol=(255, 160, 20), eyeglow=1.5, skin=(130, 118, 84), skinkind='rot',
    heads=3, build=1.15, hunch=0.35, hips=1.2, wear=('dress', 'vest'), c1=(70, 34, 24), c2=(30, 22, 18), hair='wild',
    haircol=(120, 112, 100), claws=0.09, blood=1.7, height=2.2)
mon('sirena', dict(arms='claws', twitch=0.3, gait='float', attack='scream', special='scream'),
    head='long', eyes='glow', eyecol=(60, 255, 130), eyeglow=1.6, skin=(92, 130, 108), skinkind='wet', build=0.76,
    wear=('loincloth',), c2=(30, 60, 40), hair='verylong', haircol=(24, 52, 34), claws=0.07, finger=1.5,
    feats=('tail', 'leeches'), blood=0.7, height=2.0)

# ===================== ЛЕГЕНДАРНЫЕ (4) =====================
mon('angel', dict(arms='weapon', twitch=0.1, gait='float', attack='weapon', special='spread'),
    head='gaunt', mouth='closed', eyes='glow', eyecol=(200, 90, 255), eyeglow=3.0, skin=(128, 122, 136), build=1.14,
    shoulders=1.22, wear=('loincloth', 'wraps'), c1=(26, 20, 34), c2=(20, 14, 28), hair='long', haircol=(208, 208, 220),
    feats=('wings', 'halo', 'sword', 'chains'), blood=0.7, height=2.4)
mon('ubyr', dict(arms='claws', twitch=0.5, attack='claw', special='emerge', jaw=0.2),
    head='beast', eyes='glow', eyecol=(255, 40, 20), eyeglow=2.4, skin=(84, 70, 60), skinkind='burnt', build=1.45,
    shoulders=1.45, arms=1.35, hand=1.6, claws=0.16, clawcol=(168, 148, 110), hunch=0.5, digi=True,
    feats=('horns', 'spikes', 'tail', 'bones'), ribs=True, wear=('loincloth',), c2=(40, 24, 18), blood=1.5, height=2.7)
mon('fotograf', dict(arms='hold', twitch=0.45, attack='weapon', special='point'),
    head='camera', skin=(176, 156, 140), build=0.82, legs=1.15, arms=1.15, finger=1.35, wear=('suit', 'coat', 'gloves'),
    c1=(38, 32, 26), feats=('bag', 'lantern'), blood=1.0, feet='shoe', height=2.15)
mon('mater', dict(arms='out', twitch=0.2, gait='float', attack='scream', special='spread', tilt=0.15),
    head='faceless', skin=(30, 22, 34), skinkind='void', build=0.82, extra_arms=True, arms=1.3, finger=1.7,
    wear=('robe', 'hood'), c1=(10, 6, 14), hair='verylong', haircol=(6, 4, 10), feats=('halo', 'bwings'), claws=0.08,
    clawcol=(10, 8, 12), blood=0.3, height=3.0)

assert len(M) == 50, len(M)

# главный редактор (не монстр — человек за столом)
mon('shef', dict(arms='hang', twitch=0.05, attack='grab', special='bow'),
    head='human', mouth='closed', eyes='human', skin=(196, 146, 118), skinkind='skin', build=1.05, waist=1.15,
    wear=('coat', 'pants', 'shirt'), c1=(70, 52, 38), c2=(36, 30, 26), hair='short', haircol=(130, 122, 112),
    feats=('glasses', 'mustache', 'cigar', 'tie'), blood=0.0, feet='shoe', height=1.76)
