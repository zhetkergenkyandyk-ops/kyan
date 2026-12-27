"""Тело монстра по описанию: скелет, лепка (SDF), головы, одежда и детали. Монстр смотрит в −Z, ступни на y=0."""
import numpy as np
from .geom import V, Prim, tube, bezier, ellipsoid, torus, sheet, norm

DEF = dict(height=1.8, build=1.0, legs=1.0, arms=1.0, torso=1.0, neck=1.0, headsize=1.0, shoulders=1.0, hips=1.0, waist=1.0,
           hunch=0.0, digi=False, hand=1.0, finger=1.0, claws=0.0, clawcol=(30, 24, 22), feet='foot', skin=(196, 156, 136),
           skinkind='skin', head='human', eyes='human', eyecol=(90, 60, 40), eyeglow=0.0, mouth='closed', hair=None,
           haircol=(30, 22, 16), wear=(), c1=(70, 70, 76), c2=(40, 40, 44), blood=1.0, feats=(), ribs=False, heads=1,
           extra_arms=False, seed=1)


class Monster:
    def __init__(self, spec):
        s = dict(DEF); s.update(spec); self.s = s
        self.prims = []; self.parts = []; self.regions = []; self.ridx = {}
        self.rng = np.random.RandomState(s['seed'] * 977 + 13)
        self.skeleton()
        self.body()
        self.head_all()
        self.hands_feet()
        self.clothes()
        self.features()

    # ---------------- области материалов ----------------
    def reg(self, name, kind, col, rough=None, metal=None, glow=None):
        if name not in self.ridx:
            self.ridx[name] = len(self.regions)
            self.regions.append(dict(name=name, kind=kind, col=col, rough=rough, metal=metal, glow=glow))
        return self.ridx[name]

    # ---------------- скелет ----------------
    def skeleton(self):
        s = self.s; k = s['height'] / 1.8
        lg = s['legs']; tor = s['torso']; ar = s['arms']; sh = s['shoulders']; hp = s['hips']
        J = {}; par = {}
        def j(name, parent, pos):
            J[name] = np.array(pos, float); par[name] = parent
        ankle = 0.085; knee = ankle + 0.415 * lg; hipj = knee + 0.41 * lg
        hy = hipj + 0.04
        spine = hy + 0.12 * tor; chest = spine + 0.2 * tor; neck = chest + 0.2 * tor; head = neck + 0.09 * s['neck']
        j('root', None, (0, 0, 0)); j('hips', 'root', (0, hy, 0)); j('spine', 'hips', (0, spine, 0)); j('chest', 'spine', (0, chest, 0))
        j('neck', 'chest', (0, neck, 0.0)); j('head', 'neck', (0, head, -0.005)); j('jaw', 'head', (0, head + 0.045, -0.01))
        for side, sx in (('l', -1), ('r', 1)):
            shx = 0.185 * sh * (0.7 + 0.3 * s['build'])
            top = neck - 0.04
            j(side + '_arm', 'chest', (sx * shx, top, 0))
            j(side + '_fore', side + '_arm', (sx * (shx + 0.045), top - 0.285 * ar, 0.012))
            j(side + '_hand', side + '_fore', (sx * (shx + 0.07), top - 0.555 * ar, -0.01))
            lx = 0.092 * hp
            if s['digi']:
                j(side + '_thigh', 'hips', (sx * lx, hipj, 0))
                j(side + '_shin', side + '_thigh', (sx * lx, knee + 0.05, -0.15 * lg))
                j(side + '_foot', side + '_shin', (sx * lx, 0.24 * lg, 0.1 * lg))
            else:
                j(side + '_thigh', 'hips', (sx * lx, hipj, 0))
                j(side + '_shin', side + '_thigh', (sx * lx, knee, -0.012))
                j(side + '_foot', side + '_shin', (sx * lx, ankle, 0.012))
        # сутулость: всё выше поясницы наклоняется вперёд
        h = s['hunch']
        if h:
            piv = J['spine']
            def rot(p, a):
                d = p - piv; c, sn = np.cos(-a), np.sin(-a)
                return piv + V(d[0], d[1] * c - d[2] * sn, d[1] * sn + d[2] * c)
            old = {n: J[n].copy() for n in J}
            J['chest'] = rot(old['chest'], h * 0.6); J['neck'] = rot(old['neck'], h); J['head'] = rot(old['head'], h * 0.9)
            J['jaw'] = J['head'] + (old['jaw'] - old['head'])
            for side in 'lr':
                sh0 = rot(old[side + '_arm'], h)
                for n in ('_arm', '_fore', '_hand'):
                    J[side + n] = sh0 + (old[side + n] - old[side + '_arm'])
        if s['extra_arms']:
            for side, sx in (('l', -1), ('r', 1)):
                base = J['chest'] + V(sx * 0.14, -0.04, 0.02)
                j(side + '2_arm', 'chest', base)
                j(side + '2_fore', side + '2_arm', base + V(sx * 0.26, -0.12, 0.02))
                j(side + '2_hand', side + '2_fore', base + V(sx * 0.38, -0.36, -0.08))
        if 'wings' in s['feats'] or 'bwings' in s['feats']:
            for side, sx in (('l', -1), ('r', 1)):
                b = J['chest'] + V(sx * 0.08, 0.08, 0.12)
                j(side + '_wing', 'chest', b); j(side + '_wing2', side + '_wing', b + V(sx * 0.55, 0.42, 0.14))
        if 'tail' in s['feats']:
            b = J['hips'] + V(0, -0.02, 0.1)
            j('tail1', 'hips', b); j('tail2', 'tail1', b + V(0, -0.22, 0.25)); j('tail3', 'tail2', b + V(0, -0.45, 0.5))
        if s['heads'] > 1:
            for i, sx in ((2, -1), (3, 1)):
                j('neck%d' % i, 'chest', J['neck'] + V(sx * 0.09, -0.02, 0))
                j('head%d' % i, 'neck%d' % i, J['neck'] + V(sx * 0.22, 0.11, -0.03))
        if k != 1:
            for n in J:
                J[n] = J[n] * k
        self.J = J; self.par = par; self.k = k

    def P(self, kind, bone, mat, **kw):
        """примитив; размеры задаются для роста 1.8 и масштабируются (центры — уже в мировых)"""
        k = self.k
        for key in ('r1', 'r2', 'round', 'th'):
            if key in kw:
                kw[key] = kw[key] * k
        for key in ('r', 'h'):
            if key in kw:
                kw[key] = np.asarray(kw[key], float) * k
        opt = {o: kw.pop(o) for o in ('k', 'sub', 'skin', 'floor') if o in kw}
        self.prims.append(Prim(kind, bone, mat, **opt, **kw))

    def cap(self, bone, mat, a, b, r1, r2, **kw):
        self.P('cap', bone, mat, a=np.asarray(a, float), b=np.asarray(b, float), r1=r1, r2=r2, **kw)

    def ell(self, bone, mat, c, r, **kw):
        self.P('ell', bone, mat, c=np.asarray(c, float), r=r, **kw)

    def J_(self, n, off=(0, 0, 0)):
        return self.J[n] + np.array(off, float) * self.k

    def part(self, v, f, bone, mat, weights=None):
        self.parts.append(dict(v=np.asarray(v, float), f=np.asarray(f, int), bone=bone, mat=mat, weights=weights))

    # ---------------- туловище и конечности ----------------
    def body(self):
        s = self.s; b = s['build']; J = self.J_
        skin = self.skin = self.reg('skin', s['skinkind'], s['skin'])
        sh = s['shoulders']
        self.ell('hips', skin, J('hips', (0, -0.015, 0.005)), (0.138 * s['hips'] * b ** .6, 0.11, 0.098 * b), k=0.05)
        self.cap('spine', skin, J('spine', (0, -0.05, 0)), J('chest', (0, -0.04, 0)), 0.102 * b * s['waist'], 0.112 * b * s['waist'], k=0.05)
        self.ell('chest', skin, J('chest', (0, 0.045, 0.0)), (0.152 * sh * (0.5 + 0.5 * b), 0.165 * s['torso'], 0.108 * b), k=0.05)
        for side, sx in (('l', -1), ('r', 1)):
            self.ell('chest', skin, J('chest', (sx * 0.065 * sh, 0.07, -0.06 * b)), (0.078 * b, 0.055, 0.045 * b), k=0.03)   # грудные
            self.cap('chest', skin, J('neck', (0, 0.0, 0.01)), J(side + '_arm', (-sx * 0.02, 0.0, 0.005)), 0.045 * b, 0.05 * b, k=0.04)  # трапеции
            a, fo, ha = side + '_arm', side + '_fore', side + '_hand'
            self.ell(a, skin, J(a, (0, -0.02, 0)), (0.058 * b, 0.07, 0.058 * b), k=0.04)   # дельта
            self.cap(a, skin, J(a), J(fo), 0.048 * b, 0.033 * b, k=0.022)
            self.ell(a, skin, (J(a) + J(fo)) / 2 + V(0, 0.01, -0.012) * self.k, (0.043 * b, 0.09, 0.043 * b), k=0.03)     # бицепс
            self.cap(fo, skin, J(fo), J(ha), 0.037 * b, 0.022 * b ** .5, k=0.022)
            self.ell(fo, skin, J(fo) * 0.75 + J(ha) * 0.25, (0.039 * b, 0.075, 0.036 * b), k=0.025)
            t, sn, ft = side + '_thigh', side + '_shin', side + '_foot'
            self.cap(t, skin, J(t), J(sn), 0.08 * b, 0.047 * b, k=0.035)
            self.cap(sn, skin, J(sn), J(ft), 0.048 * b, 0.028 * b ** .5, k=0.022)
            self.ell(sn, skin, J(sn) * 0.7 + J(ft) * 0.3 + V(0, 0, 0.018) * self.k, (0.047 * b, 0.11, 0.047 * b), k=0.03)   # икра
            self.ell('hips', skin, J('hips', (sx * 0.062, -0.07, 0.048)), (0.072 * b, 0.075, 0.066 * b), k=0.05)
            if s['extra_arms']:
                a2, f2, h2 = side + '2_arm', side + '2_fore', side + '2_hand'
                self.cap(a2, skin, J(a2), J(f2), 0.038 * b, 0.027 * b, k=0.02)
                self.cap(f2, skin, J(f2), J(h2), 0.028 * b, 0.018 * b, k=0.02)
        if b < 0.82 or 'bones' in s['feats']:   # худые: рёбра, ключицы, позвоночник
            for i in range(5):
                y = -0.06 + i * 0.038
                for sx in (-1, 1):
                    self.cap('chest', skin, J('chest', (sx * 0.02, y, -0.104 * b)), J('chest', (sx * 0.14 * sh * (0.5 + 0.5 * b), y - 0.035, -0.03)), 0.011, 0.011, k=0.012)
            for i in range(8):
                p = J('hips', (0, 0.02 + i * 0.055, 0.085 * b))
                self.ell('spine' if i < 4 else 'chest', skin, p, (0.018, 0.02, 0.02), k=0.015)
            for sx in (-1, 1):
                self.cap('chest', skin, J('neck', (sx * 0.015, -0.045, -0.075 * b)), J('neck', (sx * 0.15 * sh, -0.02, -0.04)), 0.012, 0.012, k=0.01)
        if s['ribs']:   # вырванная грудь с торчащими рёбрами
            wound = self.reg('wound', 'raw', (120, 20, 16))
            c = J('chest', (0.02, -0.01, -0.12 * b))
            self.ell('chest', wound, c, (0.085, 0.11, 0.07), k=0.012, sub=True)
            self.ell('chest', wound, c + V(0, 0, 0.065) * self.k, (0.07, 0.095, 0.02), k=0.008)
            bone = self.reg('bone', 'skin', (214, 198, 160), rough=0.45)
            for i in range(4):
                y = -0.07 + i * 0.045
                for sx in (-1, 1):
                    a = J('chest', (sx * 0.1, y + 0.01, -0.07)); c2 = J('chest', (sx * 0.06, y, -0.15 * b)); e = J('chest', (sx * 0.012, y - 0.012, -0.118 * b))
                    v, f = tube(bezier(a, c2, e, 8), np.linspace(0.011, 0.006, 8) * self.k, 6)
                    self.part(v, f, 'chest', bone)
        neck_r = 0.045 * (0.5 + 0.5 * b)
        self.cap('neck', skin, J('neck', (0, -0.05, 0.005)), J('head', (0, 0.04, 0.008)), neck_r * 1.15, neck_r, k=0.03)
        for sx in (-1, 1):
            self.cap('neck', skin, J('head', (sx * 0.045, 0.045, 0.012)), J('neck', (sx * 0.012, -0.045, -0.035)), 0.012, 0.012, k=0.02)

    # ---------------- головы ----------------
    def head_all(self):
        self.head('head', 'jaw', self.s['head'])
        if self.s['heads'] > 1:
            for i in (2, 3):
                self.cap('neck%d' % i, self.skin, self.J['neck%d' % i], self.J['head%d' % i] + V(0, 0.04, 0) * self.k, 0.038, 0.032, k=0.025)
                self.head('head%d' % i, 'head%d' % i, self.s['head'], small=0.86)

    def eye_pair(self, bone, c, sep, r, depth, kind=None):
        s = self.s; kind = kind or s['eyes']; k = self.k
        for sx in (-1, 1):
            p = c + V(sx * sep, 0, -depth) * k
            self.eye(bone, p, r, kind)

    def eye(self, bone, p, r, kind, look=V(0, 0, -1)):
        s = self.s; k = self.k; r = r * k
        if kind == 'none':
            return
        if kind == 'glow':
            g = self.reg('eyeglow', 'flat', s['eyecol'], rough=0.3, glow=np.array(s['eyecol']) / 255.0 * max(s['eyeglow'], 1.0))
            v, f = ellipsoid(p, V(r, r * 0.8, r) * 0.8, 10, 6); self.part(v, f, bone, g); return
        if kind == 'hollow':
            g = self.reg('hollow', 'flat', (6, 3, 3), rough=0.9)
            v, f = ellipsoid(p + V(0, 0, 0.004), V(r, r, r) * 0.9, 10, 6); self.part(v, f, bone, g); return
        white = {'human': (205, 196, 186), 'dead': (170, 178, 172), 'black': (8, 6, 8), 'red': (170, 40, 30), 'milky': (200, 208, 205)}.get(kind, (205, 196, 186))
        w = self.reg('sclera_' + kind, 'eyeball', white, rough=0.08)
        v, f = ellipsoid(p, V(r, r, r), 14, 9); self.part(v, f, bone, w)
        if kind in ('black', 'milky'):
            return
        iris = self.reg('iris', 'flat', s['eyecol'], rough=0.08, glow=(np.array(s['eyecol']) / 255.0 * s['eyeglow']) if s['eyeglow'] else None)
        v, f = ellipsoid(p + look * r * 0.84, V(r * 0.45, r * 0.45, r * 0.22), 12, 6); self.part(v, f, bone, iris)
        pup = self.reg('pupil', 'flat', (4, 2, 2), rough=0.05)
        v, f = ellipsoid(p + look * r * 1.02, V(r * 0.2, r * 0.2, r * 0.08), 8, 5); self.part(v, f, bone, pup)

    def teeth_row(self, bone, c, half_w, depth_curve, n, length, down=True, sharp=True):
        tm = self.reg('teeth', 'flat', (206, 190, 148), rough=0.3); k = self.k
        for i in range(n):
            u = (i / (n - 1)) * 2 - 1
            p = c + V(u * half_w, 0, u * u * depth_curve) * k
            ln = length * (0.6 + 0.8 * self.rng.rand()) * k
            tip = p + V(self.rng.randn() * 0.002, -ln if down else ln, 0)
            v, f = tube([p, (p + tip) / 2, tip], np.array([0.0055, 0.004 if sharp else 0.0055, 0.0007 if sharp else 0.0045]) * k, 5)
            self.part(v, f, bone, tm)

    def head(self, hb, jb, kind, small=1.0):
        s = self.s; k = self.k; hs = s['headsize'] * small; skin = self.skin
        o = self.J[hb]
        c = o + V(0, 0.095, -0.008) * k * hs          # центр черепа
        Q = lambda x, y, z: c + V(x, y, z) * k * hs
        R = lambda *r: np.array(r) * hs
        mouth = s['mouth']
        lip = self.reg('mouthin', 'raw', (58, 8, 10), rough=0.25)

        def skull_base(cr=(0.08, 0.098, 0.096)):
            self.ell(hb, skin, Q(0, 0.012, 0.008), R(*cr), k=0.02)

        def jaw(open_=0.0, wide=1.0):
            y = -0.063 - open_
            self.ell(jb, skin, Q(0, y, -0.035), R(0.046 * wide, 0.028, 0.052), k=0.022)
            self.ell(jb, skin, Q(0, y - 0.002, -0.078), R(0.022 * wide, 0.018, 0.016), k=0.015)

        def mouth_cut(open_, w=0.033, teeth=True):
            if mouth == 'none':
                return
            if mouth == 'stitched':
                th = self.reg('thread', 'flat', (18, 12, 10), rough=0.7)
                for i in range(7):
                    x = -0.03 + i * 0.01
                    v, f = tube([Q(x - 0.003, -0.038, -0.088), Q(x, -0.046, -0.098), Q(x + 0.003, -0.058, -0.087)], np.ones(3) * 0.0018 * k, 4)
                    self.part(v, f, hb, th)
                self.cap(hb, lip, Q(-0.034, -0.048, -0.092), Q(0.034, -0.048, -0.092), 0.004, 0.004, k=0.003, sub=True)
                return
            h = 0.006 + open_ * 0.6
            self.ell(hb, lip, Q(0, -0.047 - open_ * 0.4, -0.078), R(w, h, 0.045), k=0.006, sub=True)
            self.ell(jb, lip, Q(0, -0.047 - open_ * 0.45, -0.05), R(w * 0.9, h * 0.9, 0.02), k=0.004)
            if teeth and mouth in ('open', 'wide'):
                sharp = 'fangs' in s['feats'] or mouth == 'wide'
                self.teeth_row(hb, Q(0, -0.047 - open_ * 0.4 + h * 0.85, -0.086), w * 0.8 * hs, 0.022 * hs, 10, 0.014 * hs, True, sharp)
                self.teeth_row(jb, Q(0, -0.047 - open_ * 0.4 - h * 0.85, -0.082), w * 0.72 * hs, 0.02 * hs, 9, 0.012 * hs, False, sharp)

        openv = {'closed': 0.0, 'open': 0.018, 'wide': 0.05, 'stitched': 0.0, 'none': 0.0}.get(mouth, 0)

        def face(nose=True, socket=1.0, brow=1.0, ears=True):
            self.ell(hb, skin, Q(0, -0.028, -0.046), R(0.052, 0.05, 0.045), k=0.03)     # верхняя челюсть/щёки
            for sx in (-1, 1):
                self.ell(hb, skin, Q(sx * 0.047, -0.014, -0.058), R(0.022, 0.018, 0.022), k=0.018)    # скулы
                self.ell(hb, skin, Q(sx * 0.031, 0.008, -0.094), R(0.022 * socket, 0.015 * socket, 0.022), k=0.012, sub=True)  # глазницы
                if ears:
                    self.ell(hb, skin, Q(sx * 0.081, -0.008, 0.006), R(0.011, 0.028, 0.019), k=0.008)
            if brow:
                self.cap(hb, skin, Q(-0.044, 0.028 * brow, -0.072), Q(0.044, 0.028 * brow, -0.072), 0.012 * hs, 0.012 * hs, k=0.015)
            if nose:
                self.cap(hb, skin, Q(0, 0.012, -0.082), Q(0, -0.022, -0.103), 0.007 * hs, 0.012 * hs, k=0.012)
                for sx in (-1, 1):
                    self.ell(hb, skin, Q(sx * 0.009, -0.025, -0.096), R(0.008, 0.007, 0.008), k=0.006)

        if kind == 'human':
            skull_base(); face(); jaw(openv); mouth_cut(openv)
            if mouth == 'closed':
                lips = self.reg('lips', 'skin', tuple(int(v * m) for v, m in zip(s['skin'], (0.82, 0.55, 0.55))), rough=0.35)
                self.cap(hb, lips, Q(-0.018, -0.047, -0.087), Q(0.018, -0.047, -0.087), 0.0055 * hs, 0.0055 * hs, k=0.005)
            self.eye_pair(hb, Q(0, 0.008, 0), 0.031 * hs, 0.0125 * hs, 0.074 * hs)
        elif kind == 'gaunt':
            skull_base((0.078, 0.097, 0.094)); face(socket=1.35, brow=1.1); jaw(openv, 0.85); mouth_cut(openv)
            for sx in (-1, 1):
                self.ell(hb, skin, Q(sx * 0.047, -0.042, -0.07), R(0.018, 0.022, 0.022), k=0.012, sub=True)   # впалые щёки
            self.eye_pair(hb, Q(0, 0.008, 0), 0.031 * hs, 0.011 * hs, 0.069 * hs)
        elif kind == 'skull':
            bone = self.reg('skullbone', 'porcelain', (196, 180, 140), rough=0.5)
            self.ell(hb, bone, Q(0, 0.018, 0.012), R(0.08, 0.09, 0.095), k=0.02)
            self.ell(hb, bone, Q(0, -0.028, -0.045), R(0.05, 0.04, 0.045), k=0.015)
            self.ell(jb, bone, Q(0, -0.072 - openv, -0.038), R(0.043, 0.016, 0.052), k=0.012)
            for sx in (-1, 1):
                self.ell(hb, lip, Q(sx * 0.03, 0.004, -0.085), R(0.025, 0.023, 0.04), k=0.006, sub=True)
            self.ell(hb, lip, Q(0, -0.025, -0.095), R(0.009, 0.014, 0.02), k=0.003, sub=True)
            self.teeth_row(hb, Q(0, -0.052, -0.082), 0.03 * hs, 0.02 * hs, 10, 0.012, True, False)
            self.teeth_row(jb, Q(0, -0.064 - openv, -0.082), 0.028 * hs, 0.02 * hs, 9, 0.01, False, False)
            self.eye_pair(hb, Q(0, 0.004, 0), 0.03 * hs, 0.007 * hs, 0.052 * hs, 'glow' if s['eyes'] == 'glow' else 'hollow')
        elif kind == 'faceless':
            self.ell(hb, skin, Q(0, -0.005, 0), R(0.079, 0.112, 0.093), k=0.03)
            self.ell(jb, skin, Q(0, -0.07, -0.035), R(0.036, 0.028, 0.04), k=0.04)
            for sx in (-1, 1):
                self.ell(hb, skin, Q(sx * 0.03, 0.008, -0.099), R(0.024, 0.016, 0.014), k=0.02, sub=True)
        elif kind == 'eye':
            self.ell(hb, skin, Q(0, 0.03, 0.01), R(0.135, 0.135, 0.12), k=0.03)
            self.ell(hb, lip, Q(0, 0.03, -0.11), R(0.1, 0.085, 0.07), k=0.01, sub=True)
            self.eye(hb, Q(0, 0.03, -0.042), 0.09 * hs, 'human' if s['eyes'] == 'human' else 'red')
            for sy in (1, -1):
                v = [Q(x, 0.03 + sy * 0.083 * np.sqrt(max(0, 1 - (x / 0.108) ** 2)), -0.098 - 0.025 * (1 - (x / 0.108) ** 2)) for x in np.linspace(-0.105, 0.105, 14)]
                lid = self.reg('eyelid', 'raw', (150, 66, 62), rough=0.3)
                vv, f = tube(v, np.ones(len(v)) * 0.013 * k * hs, 8); self.part(vv, f, hb, lid)
        elif kind == 'maw':
            skull_base((0.085, 0.1, 0.1))
            self.ell(hb, skin, Q(0, -0.045, -0.03), R(0.07, 0.085, 0.066), k=0.03)
            self.ell(hb, lip, Q(0, -0.03, -0.1), R(0.047, 0.098, 0.085), k=0.012, sub=True)
            self.ell(hb, lip, Q(0, -0.03, -0.01), R(0.04, 0.085, 0.02), k=0.005)
            tm = self.reg('teeth', 'flat', (206, 190, 148), rough=0.3)
            for i in range(26):
                a = i / 26 * 2 * np.pi
                p = Q(np.cos(a) * 0.046, -0.03 + np.sin(a) * 0.092, -0.079)
                d = norm(Q(0, -0.03, -0.098) - p)
                ln = (0.018 + 0.016 * self.rng.rand()) * k
                v, f = tube([p, p + d * ln * 0.5 + V(0, 0, -0.006), p + d * ln], np.array([0.0055, 0.0038, 0.0006]) * k, 5)
                self.part(v, f, hb, tm)
        elif kind == 'long':
            self.ell(hb, skin, Q(0, 0.03, 0.01), R(0.072, 0.11, 0.09), k=0.02)
            self.ell(hb, skin, Q(0, -0.055, -0.042), R(0.046, 0.075, 0.042), k=0.035)
            jaw(0.045 + openv)
            for sx in (-1, 1):
                self.ell(hb, lip, Q(sx * 0.027, 0.012, -0.085), R(0.015, 0.03, 0.028), k=0.008, sub=True)
            self.ell(hb, lip, Q(0, -0.09, -0.078), R(0.02, 0.046, 0.04), k=0.01, sub=True)
            self.eye_pair(hb, Q(0, 0.008, 0), 0.027 * hs, 0.007 * hs, 0.068 * hs, 'hollow' if s['eyes'] != 'glow' else 'glow')
        elif kind in ('beast', 'bull'):
            skull_base((0.085, 0.092, 0.095))
            wide = 1.25 if kind == 'bull' else 1.0
            self.cap(hb, skin, Q(0, -0.012, -0.05), Q(0, -0.045, -0.17), 0.053 * wide * hs, 0.033 * wide * hs, k=0.025)
            self.cap(jb, skin, Q(0, -0.062, -0.035), Q(0, -0.082 - openv, -0.16), 0.033 * wide * hs, 0.018 * wide * hs, k=0.015)
            for sx in (-1, 1):
                self.ell(hb, skin, Q(sx * 0.036, 0.016, -0.084), R(0.018, 0.013, 0.02), k=0.008, sub=True)
                self.ell(hb, lip, Q(sx * 0.015, -0.038, -0.198), R(0.008, 0.008, 0.015), k=0.004, sub=True)
                v, f = tube([Q(sx * 0.075, 0.05, 0.01), Q(sx * 0.115, 0.085, 0.015), Q(sx * 0.14, 0.14, 0.01)], np.array([0.022, 0.012, 0.002]) * k * hs, 7)
                self.part(v, f, hb, skin)
            self.teeth_row(hb, Q(0, -0.058, -0.158), 0.025 * hs, 0.03 * hs, 9, 0.02, True, True)
            self.teeth_row(jb, Q(0, -0.075 - openv, -0.15), 0.02 * hs, 0.03 * hs, 8, 0.016, False, True)
            self.eye_pair(hb, Q(0, 0.016, 0), 0.038 * hs, 0.011 * hs, 0.074 * hs, 'glow' if s['eyes'] == 'glow' else 'red')
        elif kind == 'deer':
            bone = self.reg('skullbone', 'porcelain', (172, 156, 122), rough=0.55)
            self.ell(hb, bone, Q(0, 0.015, 0.008), R(0.07, 0.078, 0.085), k=0.02)
            self.cap(hb, bone, Q(0, -0.008, -0.055), Q(0, -0.085, -0.19), 0.045 * hs, 0.018 * hs, k=0.02)
            self.cap(jb, bone, Q(0, -0.065, -0.03), Q(0, -0.125 - openv, -0.165), 0.018 * hs, 0.01 * hs, k=0.01)
            for sx in (-1, 1):
                self.ell(hb, lip, Q(sx * 0.035, 0.01, -0.07), R(0.023, 0.021, 0.038), k=0.004, sub=True)
            self.teeth_row(hb, Q(0, -0.08, -0.175), 0.016 * hs, 0.04 * hs, 7, 0.018, True, True)
            self.eye_pair(hb, Q(0, 0.01, 0), 0.034 * hs, 0.007 * hs, 0.048 * hs, 'glow')
        elif kind == 'sack':
            sk = self.reg('sack', 'sack', (128, 100, 62))
            self.ell(hb, sk, Q(0, 0.0, -0.002), R(0.096, 0.125, 0.104), k=0.02)
            self.cap(hb, sk, Q(0, 0.09, 0.02), Q(0.05, 0.17, 0.05), 0.05 * hs, 0.012 * hs, k=0.03)
            th = self.reg('thread', 'flat', (18, 12, 10), rough=0.7)
            for sx in (-1, 1):
                self.ell(hb, lip, Q(sx * 0.034, 0.012, -0.1), R(0.016, 0.016, 0.02), k=0.004, sub=True)
                for d in (1, -1):
                    v, f = tube([Q(sx * 0.034 - 0.022, 0.012 + d * 0.022, -0.096), Q(sx * 0.034, 0.012, -0.108), Q(sx * 0.034 + 0.022, 0.012 - d * 0.022, -0.096)], np.ones(3) * 0.0024 * k, 4)
                    self.part(v, f, hb, th)
            pts = [Q(x, -0.05 + 0.012 * (i % 2), -0.1 + abs(x) * 0.3) for i, x in enumerate(np.linspace(-0.05, 0.05, 11))]
            v, f = tube(pts, np.ones(len(pts)) * 0.003 * k, 4); self.part(v, f, hb, th)
            self.eye_pair(hb, Q(0, 0.012, 0), 0.034 * hs, 0.008 * hs, 0.086 * hs, 'glow' if s['eyes'] == 'glow' else 'hollow')
            v, f = torus(Q(0, -0.105, 0.004), 0.052 * k, 0.008 * k); self.part(v, f, hb, self.reg('rope', 'sack', (96, 74, 44)))
        elif kind == 'tv':
            body = self.reg('tvbody', 'bark', (70, 46, 28), rough=0.4)
            self.P('box', hb, body, c=Q(0, 0.04, 0.01), h=R(0.155, 0.115, 0.1), round=0.022, k=0.01)
            scr = self.reg('screen', 'static', (150, 170, 180), rough=0.1, glow=np.array((0.9, 1.0, 1.1)))
            v, f = sheet([[Q(x, y, -0.118 - 0.012 * (1 - (x / 0.11) ** 2)) for x in np.linspace(0.11, -0.11, 8)] for y in np.linspace(0.125, -0.045, 6)])
            self.part(v, f, hb, scr)
            met = self.reg('metal', 'metal', (150, 150, 156), metal=0.9)
            for sx in (-1, 1):
                v, f = tube([Q(sx * 0.02, 0.17, 0.02), Q(sx * 0.16, 0.42, 0.04)], np.array([0.006, 0.004]) * k, 5); self.part(v, f, hb, met)
        elif kind == 'gasmask':
            skull_base((0.084, 0.102, 0.098)); jaw(0)
            rub = self.reg('rubber', 'cloth', (38, 42, 34), rough=0.45)
            self.ell(hb, rub, Q(0, -0.012, -0.04), R(0.078, 0.095, 0.075), k=0.012)
            met = self.reg('metal', 'metal', (120, 118, 100), metal=0.8)
            glass = self.reg('lens', 'flat', (30, 60, 50) if s['eyes'] != 'glow' else s['eyecol'], rough=0.04, metal=0.4, glow=(np.array(s['eyecol']) / 255 * 1.5) if s['eyes'] == 'glow' else None)
            for sx in (-1, 1):
                v, f = torus(Q(sx * 0.034, 0.012, -0.112), 0.025 * k, 0.006 * k, V(0, 0, 1)); self.part(v, f, hb, met)
                v, f = ellipsoid(Q(sx * 0.034, 0.012, -0.11), R(0.024, 0.024, 0.008) * k, 14, 8); self.part(v, f, hb, glass)
            v, f = tube([Q(0, -0.055, -0.1), Q(0, -0.085, -0.155), Q(0, -0.1, -0.175)], np.array([0.028, 0.04, 0.04]) * k, 14); self.part(v, f, hb, met)
        elif kind == 'beak':
            leather = self.reg('leather', 'cloth', (52, 40, 30), rough=0.5)
            self.ell(hb, leather, Q(0, 0.0, 0.0), R(0.088, 0.108, 0.1), k=0.02)
            self.cap(hb, leather, Q(0, -0.012, -0.075), Q(0, -0.05, -0.165), 0.038 * hs, 0.022 * hs, k=0.02)
            self.cap(hb, leather, Q(0, -0.05, -0.165), Q(0, -0.11, -0.228), 0.022 * hs, 0.004 * hs, k=0.012)
            met = self.reg('metal', 'metal', (130, 112, 70), metal=0.85)
            glass = self.reg('lens', 'flat', (90, 20, 10), rough=0.04, metal=0.3, glow=np.array((0.5, 0.08, 0.02)) if s['eyes'] == 'glow' else None)
            for sx in (-1, 1):
                v, f = torus(Q(sx * 0.04, 0.012, -0.093), 0.02 * k, 0.005 * k, V(sx * 0.4, 0, -1)); self.part(v, f, hb, met)
                v, f = ellipsoid(Q(sx * 0.04, 0.012, -0.091), R(0.019, 0.019, 0.008) * k, 12, 7); self.part(v, f, hb, glass)
        elif kind == 'camera':
            body = self.reg('cambody', 'cloth', (16, 14, 14), rough=0.35)
            self.P('box', hb, body, c=Q(0, 0.03, 0.0), h=R(0.125, 0.095, 0.075), round=0.012, k=0.008)
            met = self.reg('metal', 'metal', (170, 165, 150), metal=0.95)
            v, f = tube([Q(0, 0.02, -0.08), Q(0, 0.02, -0.17)], np.array([0.062, 0.055]) * k, 20); self.part(v, f, hb, met)
            v, f = torus(Q(0, 0.02, -0.17), 0.05 * k, 0.008 * k, V(0, 0, 1)); self.part(v, f, hb, body)
            glass = self.reg('lens', 'flat', (140, 30, 30), rough=0.02, metal=0.5, glow=np.array((1.2, 0.15, 0.08)))
            v, f = ellipsoid(Q(0, 0.02, -0.168), R(0.04, 0.04, 0.016) * k, 16, 8); self.part(v, f, hb, glass)
            flash = self.reg('flashbulb', 'flat', (230, 230, 210), rough=0.05, glow=np.array((0.5, 0.5, 0.4)))
            v, f = ellipsoid(Q(0.07, 0.165, -0.04), R(0.04, 0.04, 0.026) * k, 12, 8); self.part(v, f, hb, flash)
            v, f = tube([Q(0.07, 0.12, -0.02), Q(0.07, 0.165, -0.015)], np.ones(2) * 0.01 * k, 6); self.part(v, f, hb, met)
        elif kind == 'porcelain':
            self.ell(hb, skin, Q(0, 0.012, 0.004), R(0.09, 0.098, 0.095), k=0.02)
            self.ell(hb, skin, Q(0, -0.035, -0.035), R(0.056, 0.052, 0.056), k=0.03)
            jaw(0, 0.75)
            self.cap(hb, skin, Q(0, -0.006, -0.09), Q(0, -0.02, -0.096), 0.005 * hs, 0.007 * hs, k=0.008)
            for sx in (-1, 1):
                self.ell(hb, lip, Q(sx * 0.033, 0.008, -0.099), R(0.022, 0.02, 0.022), k=0.004, sub=True)
            red = self.reg('lips', 'porcelain', (150, 24, 34), rough=0.1)
            self.ell(hb, red, Q(0, -0.048, -0.087), R(0.015, 0.008, 0.008), k=0.004)
            self.eye_pair(hb, Q(0, 0.008, 0), 0.033 * hs, 0.019 * hs, 0.072 * hs)
        elif kind == 'clown':
            skull_base(); face(); jaw(openv); mouth_cut(openv, 0.042)
            red = self.reg('clownred', 'porcelain', (165, 12, 14), rough=0.2)
            v, f = ellipsoid(Q(0, -0.022, -0.112), R(0.02, 0.02, 0.02) * k, 12, 8); self.part(v, f, hb, red)
            pts = [Q(x, -0.048 + 1.9 * x * x * 9, -0.098 + x * x * 9) for x in np.linspace(-0.055, 0.055, 9)]
            v, f = tube(pts, np.ones(len(pts)) * 0.0045 * k, 5); self.part(v, f, hb, red)
            dark = self.reg('clowndark', 'flat', (10, 8, 20), rough=0.6)
            for sx in (-1, 1):
                v, f = tube([Q(sx * 0.031, 0.052, -0.084), Q(sx * 0.031, 0.008, -0.095), Q(sx * 0.031, -0.028, -0.09)], np.array([0.001, 0.004, 0.001]) * k, 5)
                self.part(v, f, hb, dark)
            self.eye_pair(hb, Q(0, 0.008, 0), 0.031 * hs, 0.012 * hs, 0.074 * hs)
        self.head_c = c if hb == 'head' else self.__dict__.get('head_c', c)
        if s['hair'] and kind not in ('sack', 'tv', 'camera', 'beak', 'gasmask', 'deer', 'skull'):
            self.hair(hb, c, hs)

    def hair(self, hb, c, hs):
        s = self.s; k = self.k; st = s['hair']
        hm = self.reg('hair', 'fur', s['haircol'], rough=0.55)
        Q = lambda x, y, z: c + V(x, y, z) * k * hs
        if st == 'bald_tufts':
            for sx in (-1, 1):
                for i in range(26):
                    th = self.rng.uniform(0.2, 1.3); d = V(sx * np.sin(th), self.rng.uniform(-0.2, 0.6), np.cos(th) * self.rng.uniform(-0.4, 1))
                    p = Q(*(norm(d) * V(0.079, 0.09, 0.09)))
                    v, f = tube([p, p + norm(d) * 0.04 * k, p + norm(d) * 0.075 * k + V(0, -0.02, 0) * k], np.array([0.008, 0.005, 0.001]) * k, 4)
                    self.part(v, f, hb, hm)
            return
        self.ell(hb, hm, Q(0, 0.038, 0.02), np.array((0.086, 0.082, 0.096)) * hs, k=0.008)
        self.ell(hb, hm, Q(0, -0.0, 0.045), np.array((0.08, 0.085, 0.068)) * hs, k=0.015)
        if st == 'short':
            return
        length = {'long': 0.55, 'verylong': 1.05, 'bob': 0.17, 'wild': 0.38}[st]
        n = {'long': 44, 'verylong': 56, 'bob': 36, 'wild': 70}[st]
        for i in range(n):
            a = (i / n) * 2 * np.pi + self.rng.rand() * 0.1
            sx, sz = np.sin(a), np.cos(a)
            front = sz < -0.45
            if front and st not in ('wild', 'verylong'):
                continue
            if front and abs(sx) < (0.62 if st == 'wild' else 0.45):
                continue
            root = Q(sx * 0.07, 0.07 + self.rng.rand() * 0.025, sz * 0.08 + 0.012)
            ln = length * (0.75 + 0.45 * self.rng.rand())
            out = 0.115 + (0.06 if st == 'wild' else 0.0) * self.rng.rand()
            mid = Q(sx * out * 1.05, 0.0, sz * out + 0.02)
            zz = sz * out * 1.25 + 0.04 if not front else -0.125
            end = mid + V(sx * 0.02 + self.rng.randn() * 0.025, -ln, (zz - sz * out) * 0.6 + self.rng.randn() * 0.02) * k
            pts = bezier(root, mid, end, 9)
            if st == 'wild':
                pts += self.rng.randn(9, 3) * 0.012 * k * np.linspace(0, 1, 9)[:, None]
            side = norm(np.cross(pts[-1] - pts[0], V(sx, 0, sz) + V(0, 0.001, 0)))
            w = np.linspace(0.016, 0.003, 9) * k * (0.7 + 0.6 * self.rng.rand())
            v, f = sheet([[p - side * ww, p, p + side * ww] for p, ww in zip(pts, w)])
            # вес: корень — за головой, кончики — за грудью
            t = np.repeat(np.linspace(0, 1, 9), 3)
            wt = np.clip((t - 0.35) * 1.6, 0, 0.85) if length > 0.25 else t * 0
            self.part(v, f, hb, hm, weights=[(hb, 1 - wt), ('chest', wt)])

    # ---------------- кисти и стопы ----------------
    def hands_feet(self):
        s = self.s; k = self.k; skin = self.skin; b = s['build']
        claw = self.reg('claw', 'flat', s['clawcol'], rough=0.3, metal=0.85 if s['clawcol'][0] > 120 else 0.0)
        hands = ['l_hand', 'r_hand'] + (['l2_hand', 'r2_hand'] if s['extra_arms'] else [])
        for hand in hands:
            sx = -1 if hand[0] == 'l' else 1
            o = self.J[hand]; hz = s['hand'] * (0.75 if '2' in hand else 1.0)
            self.ell(hand, skin, o + V(0, -0.038, -0.002) * k * hz, np.array((0.018, 0.045, 0.036)) * hz, k=0.018)
            for i in range(4):
                z = (-0.026 + i * 0.0175) * hz
                base = o + V(0, -0.07 * hz, z) * k
                ln = 0.082 * s['finger'] * hz * (1.0 if i in (1, 2) else 0.84)
                mid = base + V(-sx * 0.004, -ln * 0.55, z * 0.25) * k
                tip = base + V(-sx * 0.018, -ln, z * 0.4 - 0.012 * s['finger']) * k
                r = 0.0105 * min(hz, 1.3) * (0.55 + 0.45 * b)
                v, f = tube([base + V(0, 0.018, 0) * k, base, mid, tip], np.array([r, r * 1.02, r * 0.86, r * 0.56]) * k, 7)
                self.part(v, f, hand, skin)
                if s['claws'] > 0:
                    d = norm(tip - mid)
                    cl = s['claws']
                    v, f = tube([tip - d * 0.006 * k, tip + d * cl * 0.55 * k + V(0, 0, -cl * 0.1) * k, tip + d * cl * k + V(0, 0, -cl * 0.32) * k],
                                np.array([r * 0.62, r * 0.36, 0.0004]) * k, 6)
                    self.part(v, f, hand, claw)
            base = o + V(-sx * 0.008, -0.028, -0.03 * hz) * k
            mid = base + V(-sx * 0.008, -0.035 * s['finger'], -0.022) * k * hz
            tip = mid + V(-sx * 0.004, -0.032 * s['finger'], -0.004) * k * hz
            v, f = tube([base, mid, tip], np.array([0.014, 0.0105, 0.007]) * k * min(hz, 1.3), 7); self.part(v, f, hand, skin)
            if s['claws'] > 0:
                d = norm(tip - mid)
                v, f = tube([tip, tip + d * s['claws'] * 0.8 * k], np.array([0.006, 0.0004]) * k, 6); self.part(v, f, hand, claw)
        feet = s['feet']
        for side, sx in (('l', -1), ('r', 1)):
            ft = side + '_foot'; o = self.J[ft]
            floor = V(o[0], 0, o[2])
            if s['digi']:
                toe = floor + V(0, 0.035, -0.16) * k
                self.cap(ft, skin, o, toe, 0.033 * b ** .5, 0.028, k=0.02)
                for i in (-1, 0, 1):
                    a = toe + V(i * 0.022, 0, 0) * k
                    e = a + V(i * 0.022, -0.025, -0.075) * k
                    v, f = tube([a, (a + e) / 2 + V(0, 0.012, 0) * k, e], np.array([0.017, 0.013, 0.004]) * k, 6); self.part(v, f, ft, claw)
            elif feet == 'hoof':
                hoof = self.reg('hoof', 'bark', (50, 38, 30), rough=0.45)
                self.cap(ft, hoof, o + V(0, -0.02, -0.01) * k, floor + V(0, 0.035, -0.04) * k, 0.042, 0.055, k=0.012)
            elif feet == 'shoe':
                shoe = self.reg('shoe', 'cloth', (22, 18, 18), rough=0.35)
                self.ell(ft, shoe, floor + V(0, 0.045, -0.065) * k, (0.055, 0.042, 0.135), k=0.012)
                self.cap(ft, shoe, o, floor + V(0, 0.06, -0.01) * k, 0.042, 0.048, k=0.015)
            else:
                self.ell(ft, skin, floor + V(0, 0.032, -0.06) * k, (0.045, 0.03, 0.115), k=0.03)
                self.cap(ft, skin, o, floor + V(0, 0.04, -0.02) * k, 0.032, 0.036, k=0.025)
                for i in range(5):
                    p = floor + V(sx * (-0.032 + i * 0.016), 0.016, -0.165 + abs(i - 1) * 0.008) * k
                    self.ell(ft, skin, p, np.array((0.009, 0.012, 0.02)) * (1.25 if i == 0 else 1), k=0.008)
                    if s['claws'] > 0:
                        v, f = tube([p + V(0, 0, -0.012) * k, p + V(0, -0.006, -0.012 - s['claws'] * 0.6) * k], np.array([0.006, 0.0004]) * k, 5); self.part(v, f, ft, claw)

    # ---------------- одежда ----------------
    def clothes(self):
        s = self.s; b = s['build']; J = self.J_; sh = s['shoulders']
        wear = s['wear']
        if not wear:
            return
        c1 = self.reg('cloth1', 'wrap' if 'wraps' in wear else 'cloth', s['c1'])
        c2 = self.reg('cloth2', 'cloth', s['c2'])
        def torso(mat, t):
            self.ell('chest', mat, J('chest', (0, 0.045, 0.0)), (0.152 * sh * (0.5 + 0.5 * b) + t, 0.168 * s['torso'] + t, 0.112 * b + t * 1.3), k=0.03)
            self.cap('spine', mat, J('spine', (0, -0.05, -0.006)), J('chest', (0, -0.04, -0.006)), 0.106 * b * s['waist'] + t, 0.117 * b * s['waist'] + t, k=0.03)
            for side, sx in (('l', -1), ('r', 1)):
                self.ell(side + '_arm', mat, J(side + '_arm', (0, -0.015, 0)), (0.058 * b + t, 0.072 + t, 0.058 * b + t), k=0.025)
        def sleeves(mat, t, full=True, flare=0.0):
            for side in 'lr':
                self.cap(side + '_arm', mat, J(side + '_arm'), J(side + '_fore'), 0.05 * b + t, 0.036 * b + t, k=0.02)
                if full:
                    a, e = J(side + '_fore'), J(side + '_hand')
                    self.cap(side + '_fore', mat, a, a + (e - a) * 0.92, 0.04 * b + t, 0.025 * b + t + flare, k=0.015)
        def legs(mat, t, full=True):
            self.ell('hips', mat, J('hips', (0, -0.015, 0.004)), (0.14 * s['hips'] * b ** .6 + t, 0.115 + t, 0.102 * b + t), k=0.03)
            for side, sx in (('l', -1), ('r', 1)):
                self.cap(side + '_thigh', mat, J(side + '_thigh'), J(side + '_shin'), 0.082 * b + t, 0.05 * b + t, k=0.025)
                if full:
                    a, e = J(side + '_shin'), J(side + '_foot')
                    self.cap(side + '_shin', mat, a, a + (e - a) * 0.93, 0.053 * b + t, 0.038 * b + t, k=0.02)
                self.ell('hips', mat, J('hips', (sx * 0.062, -0.07, 0.048)), (0.075 * b + t, 0.078 + t, 0.07 * b + t), k=0.035)
        knee = self.J['l_shin'][1]
        def skirt(mat, bottom, r0, r1):
            hy = self.J['hips'][1]
            top = J('hips', (0, 0.07, 0.004))
            bot = V(0, bottom, 0.01)
            sk = ('skirt', hy, knee)
            self.cap('hips', mat, top, V(0, (hy + bottom) / 2, 0.006), r0, (r0 + r1) / 2, k=0.04, skin=sk, floor=bottom)
            self.cap('hips', mat, V(0, (hy + bottom) / 2, 0.006), bot, (r0 + r1) / 2, r1, k=0.03, skin=sk, floor=bottom)
            self.rags(mat, bottom, r1 * self.k, sk)
        if 'pants' in wear:
            legs(c2, 0.009)
        if 'shirt' in wear:
            torso(c1, 0.01); sleeves(c1, 0.008, full='shortsleeve' not in wear)
        if 'vest' in wear:
            torso(c1, 0.013)
        if 'suit' in wear:
            torso(c1, 0.016); sleeves(c1, 0.012); legs(c1, 0.01)
            white = self.reg('collar', 'cloth', (196, 192, 184))
            v, f = sheet([[J('neck', (x * w, -y, -0.108 * b - 0.028 - y * 0.12)) for x in (-1, 0, 1)] for y, w in ((0.055, 0.045), (0.12, 0.03), (0.19, 0.012))])
            self.part(v, f, 'chest', white)
            tie = self.reg('tie', 'cloth', (96, 8, 10))
            v, f = sheet([[J('neck', (x * w, -y, -0.116 * b - 0.03 - y * 0.1)) for x in (-1, 0, 1)] for y, w in ((0.06, 0.012), (0.1, 0.018), (0.25, 0.028), (0.3, 0.002))])
            self.part(v, f, 'chest', tie)
        if 'coat' in wear:
            torso(c1, 0.024); sleeves(c1, 0.016, flare=0.012)
            skirt(c1, knee - 0.06, 0.15 * b + 0.015, 0.2 * b + 0.04)
        if 'dress' in wear or 'gown' in wear:
            torso(c1, 0.01); sleeves(c1, 0.007, full='gown' in wear)
            skirt(c1, knee - 0.2 if 'gown' in wear else knee - 0.06, 0.128 * b + 0.012, 0.21 * b + 0.04)
        if 'robe' in wear:
            torso(c1, 0.02); sleeves(c1, 0.014, flare=0.052)
            skirt(c1, 0.04 * self.k, 0.14 * b + 0.02, 0.28 * b + 0.06)
        if 'loincloth' in wear:
            skirt(c2, knee + 0.14, 0.14 * b + 0.01, 0.16 * b + 0.02)
        if 'wraps' in wear:
            torso(c1, 0.006); sleeves(c1, 0.005); legs(c1, 0.005)
        if 'apron' in wear:
            ap = self.reg('apron', 'cloth', s['c2'], rough=0.5)
            hy = self.J['hips'][1]; ch = self.J['chest'][1] + 0.08
            r = 0.135 * b + 0.05 + (0.04 if 'coat' in wear else 0)
            ys = np.linspace(ch, knee - 0.02, 12)
            rows = []
            for y in ys:
                t = (ch - y) / (ch - knee)
                w = 0.09 + 0.1 * t
                zc = -(0.135 * b + 0.035 + (0.11 * b) * max(0, t - 0.35))
                rows.append([V(x * w, y, zc + abs(x) ** 2 * 0.045) for x in np.linspace(-1, 1, 7)])
            v, f = sheet(rows)
            wt = np.clip((v[:, 1] - (hy - 0.1)) / 0.45, 0, 1)
            self.part(v, f, 'hips', ap, weights=[('chest', wt), ('hips', 1 - wt)])
        if 'hood' in wear:
            c = self.J['head'] + V(0, 0.1, 0.005) * self.k
            self.P('shell', 'head', c1, c=c, r=(0.112, 0.138, 0.128), th=0.02, cut_p=c + V(0, 0, -0.062) * self.k, cut_n=norm(V(0, -0.18, -1)), k=0.012)
            self.cap('neck', c1, J('head', (0, 0.01, 0.075)), J('chest', (0, 0.08, 0.075)), 0.075, 0.13, k=0.04)
        if 'hat' in wear:
            hm = self.reg('hat', 'cloth', (20, 16, 14), rough=0.6)
            c = self.head_c + V(0, 0.095, 0.008) * self.k
            v, f = tube([c, c + V(0, 0.012, 0) * self.k], np.array([0.17, 0.165]) * self.k * s['headsize'], 24); self.part(v, f, 'head', hm)
            v, f = tube([c + V(0, 0.01, 0) * self.k, c + V(0, 0.13, 0.005) * self.k], np.array([0.085, 0.072]) * self.k * s['headsize'], 20); self.part(v, f, 'head', hm)
        if 'cap_nurse' in wear:
            hm = self.reg('ncap', 'cloth', (205, 200, 190))
            c = self.head_c + V(0, 0.1, -0.02) * self.k
            v, f = tube([c, c + V(0, 0.055, 0.01) * self.k], np.array([0.072, 0.082]) * self.k, 16); self.part(v, f, 'head', hm)
            red = self.reg('redcross', 'flat', (140, 10, 10))
            for h in ((0.008, 0.022), (0.022, 0.008)):
                v, f = sheet([[c + V(x, 0.03 + y, -0.082) * self.k for x in (h[0], -h[0])] for y in (h[1], -h[1])]); self.part(v, f, 'head', red)
        if 'gloves' in wear:
            gm = self.reg('glove', 'cloth', (30, 24, 20), rough=0.45)
            for side in 'lr':
                a, e = self.J[side + '_fore'], self.J[side + '_hand']
                v, f = tube([a + (e - a) * 0.55, e, e + V(0, -0.02, 0) * self.k], np.array([0.042, 0.033, 0.03]) * self.k, 12); self.part(v, f, side + '_fore', gm)

    def rags(self, mat, bottom, r, sk):
        """рваные полосы по подолу"""
        k = self.k
        for i in range(22):
            a = i / 22 * 2 * np.pi + self.rng.rand() * 0.15
            d = V(np.sin(a), 0, np.cos(a))
            top = V(0, bottom + 0.035, 0.01) + d * (r * 0.97)
            ln = (0.05 + 0.16 * self.rng.rand() ** 2) * k
            side = V(np.cos(a), 0, -np.sin(a))
            w = (0.015 + 0.02 * self.rng.rand()) * k
            pts = [top + V(0, -ln * t, 0) + d * 0.02 * t for t in np.linspace(0, 1, 5)]
            v, f = sheet([[p - side * w * (1 - t * 0.85), p + side * w * (1 - t * 0.85)] for p, t in zip(pts, np.linspace(0, 1, 5))])
            self.part(v, f, 'hips', mat, weights=('skirt', sk[1], sk[2]))

    # ---------------- особые детали ----------------
    def features(self):
        s = self.s; k = self.k; F = s['feats']; J = self.J_
        rng = self.rng
        met = lambda: self.reg('metal', 'metal', (150, 150, 158), metal=0.9)
        dmet = lambda: self.reg('darkmetal', 'metal', (60, 58, 62), metal=0.9)
        wood = lambda: self.reg('wood', 'bark', (94, 62, 34), rough=0.6)
        bone = lambda: self.reg('bone', 'porcelain', (188, 172, 134), rough=0.5)
        hr = self.J['r_hand'] + V(-0.008, -0.055, -0.012) * k
        hl = self.J['l_hand'] + V(0.008, -0.055, -0.012) * k

        def blade(o, d, length, width, m, thick=0.006, curve=0.0, tip=True):
            d = norm(d); n = norm(np.cross(d, V(1, 0, 0)))
            ts = np.linspace(0, 1, 14)
            for sx in (-1, 1):
                rows = []
                for t in ts:
                    w = width * (1 if (t < 0.82 or not tip) else max(0.02, (1 - t) / 0.18))
                    c = o + d * length * t * k + n * curve * (t * t) * k
                    rows.append([c - n * w * k, c + V(sx * thick, 0, 0) * k, c + n * w * k])
                v, f = sheet(rows); self.part(v, f, 'r_hand', m)

        if 'horns' in F or 'bighorns' in F:
            big = 'bighorns' in F
            hm = self.reg('horn', 'bark', (58, 40, 28), rough=0.35)
            for sx in (-1, 1):
                c = self.head_c + V(sx * 0.055, 0.075, -0.01) * k
                m = c + V(sx * (0.14 if big else 0.06), 0.1 if big else 0.07, 0.0) * k
                e = m + V(sx * (0.03 if big else -0.01), 0.14 if big else 0.05, -0.1 if big else 0.04) * k
                pts = bezier(c, m, e, 12)
                v, f = tube(pts, np.linspace(0.034 if big else 0.022, 0.0015, 12) * k, 8); self.part(v, f, 'head', hm)
        if 'antlers' in F:
            hm = self.reg('antler', 'bark', (120, 96, 66), rough=0.5)
            for sx in (-1, 1):
                c = self.head_c + V(sx * 0.05, 0.07, 0.0) * k
                main = bezier(c, c + V(sx * 0.3, 0.18, 0.06) * k, c + V(sx * 0.33, 0.52, -0.02) * k, 14)
                v, f = tube(main, np.linspace(0.022, 0.004, 14) * k, 7); self.part(v, f, 'head', hm)
                for i, t in enumerate((3, 6, 9, 11)):
                    p = main[t]; e = p + V(sx * (0.02 + 0.03 * (i % 2)), 0.12 + rng.rand() * 0.07, (-0.09, 0.07, -0.06, 0.04)[i]) * k
                    br = bezier(p, (p + e) / 2 + V(0, -0.02, 0) * k, e, 7)
                    v, f = tube(br, np.linspace(0.012, 0.0015, 7) * k, 6); self.part(v, f, 'head', hm)
        if 'halo' in F:
            gl = self.reg('halo', 'flat', (80, 30, 140), rough=0.3, glow=np.array((1.6, 0.45, 2.6)))
            c = self.head_c + V(0, 0.2, 0.05) * k
            v, f = torus(c, 0.13 * k, 0.009 * k, V(0, 1, -0.35), 40, 8); self.part(v, f, 'head', gl)
            for i in range(9):
                a = i / 9 * 2 * np.pi
                d = V(np.cos(a), 0.0, np.sin(a))
                v, f = tube([c + d * 0.13 * k, c + d * (0.19 + 0.05 * (i % 2)) * k + V(0, 0.02, 0) * k], np.array([0.008, 0.0004]) * k, 5); self.part(v, f, 'head', gl)
        if 'wings' in F or 'bwings' in F:
            feather = 'wings' in F
            fm = self.reg('feather', 'fur', (26, 22, 30) if feather else (70, 30, 32), rough=0.45 if feather else 0.6)
            arm = self.reg('wingarm', 'skin', (60, 48, 56), rough=0.5)
            for side, sx in (('l', -1), ('r', 1)):
                b0 = self.J[side + '_wing']; b1 = self.J[side + '_wing2']; tip = b1 + V(sx * 0.62, -0.22, 0.06) * k
                v, f = tube([b0, (b0 + b1) / 2 + V(0, 0.07, 0) * k, b1], np.array([0.04, 0.033, 0.026]) * k, 9); self.part(v, f, side + '_wing', arm)
                v, f = tube([b1, (b1 + tip) / 2 + V(0, 0.03, 0) * k, tip], np.array([0.024, 0.015, 0.004]) * k, 8); self.part(v, f, side + '_wing2', arm)
                if feather:
                    for seg, bn, a, e, cnt, ln0, ln1 in ((0, side + '_wing', b0, b1, 16, 0.3, 0.62), (1, side + '_wing2', b1, tip, 20, 0.66, 0.4)):
                        for layer, (scale, zoff, yoff) in enumerate(((1.0, 0.0, 0.0), (0.55, -0.022, 0.012))):
                            for i in range(cnt):
                                t = (i + 0.5) / cnt
                                root = a + (e - a) * t + V(0, yoff, zoff + rng.rand() * 0.008) * k
                                ln = (ln0 + (ln1 - ln0) * t) * scale * (0.92 + 0.16 * rng.rand()) * k
                                d = norm(V(sx * (0.12 + seg * 0.45 * t * t), -1, 0.08))
                                side_v = norm(np.cross(d, V(0, 0, 1)))
                                w = 0.042 * scale ** 0.3 * k
                                pts = [root + d * ln * u + V(0, 0, 0.03 * u * u) * k for u in np.linspace(0, 1, 6)]
                                v, f = sheet([[p - side_v * w * ww, p + V(0, 0, -0.006 * ww) * k, p + side_v * w * ww] for p, ww in zip(pts, (0.5, 0.95, 1.0, 0.9, 0.62, 0.03))])
                                self.part(v, f, bn, fm)
                else:
                    anchors = [tip, b1 + V(sx * 0.35, -0.55, 0.05) * k, b1 + V(sx * 0.02, -0.7, 0.04) * k, b0 + V(sx * 0.05, -0.55, 0.0) * k]
                    spine = [b0, (b0 + b1) / 2 + V(0, 0.07, 0) * k, b1, (b1 + tip) / 2, tip]
                    edge = []
                    ctr = [b0 + V(sx * 0.02, -0.1, 0) * k, b1 + V(0, -0.1, 0) * k]
                    outline = [anchors[3]]
                    for p, q in ((anchors[3], anchors[2]), (anchors[2], anchors[1]), (anchors[1], anchors[0])):
                        mid = (p + q) / 2 + V(0, 0.14, 0) * k
                        outline += list(bezier(p, mid, q, 6)[1:])
                    top = [spine[min(4, int(i / (len(outline) - 1) * 4))] * (1 - (i / (len(outline) - 1) * 4) % 1) + spine[min(4, int(i / (len(outline) - 1) * 4) + 1)] * ((i / (len(outline) - 1) * 4) % 1) for i in range(len(outline))]
                    v, f = sheet([[t_ * (1 - u) + o_ * u for t_, o_ in zip(top, outline)] for u in np.linspace(0, 1, 7)])
                    self.part(v, f, side + '_wing', fm)
                    for a_ in anchors[1:3]:
                        v, f = tube([b1, a_], np.array([0.012, 0.003]) * k, 6); self.part(v, f, side + '_wing2', arm)
        if 'sword' in F:
            steel = self.reg('blade', 'metal', (150, 150, 170), metal=0.95, rough=0.22)
            rune = self.reg('rune', 'flat', (140, 30, 200), rough=0.2, glow=np.array((2.2, 0.3, 3.0)))
            d = V(0, -0.25, -1)
            d = norm(d)
            v, f = tube([hr - d * 0.13 * k, hr + d * 0.09 * k], np.ones(2) * 0.018 * k, 8); self.part(v, f, 'r_hand', dmet())
            n = norm(np.cross(d, V(1, 0, 0)))
            v, f = tube([hr + d * 0.1 * k - n * 0.13 * k, hr + d * 0.085 * k, hr + d * 0.1 * k + n * 0.13 * k], np.array([0.006, 0.022, 0.006]) * k, 8); self.part(v, f, 'r_hand', dmet())
            blade(hr + d * 0.1 * k, d, 1.05, 0.042, steel, 0.009)
            for i in range(7):
                p = hr + d * (0.22 + i * 0.1) * k
                v, f = sheet([[p + V(x, 0, 0) * k + n * y * k + d * z * k for x in (0.0105, ) for y in (-0.006, 0.006)] for z in (-0.012, 0.012)])
                self.part(v, f, 'r_hand', rune)
                v2 = v - V(0.021, 0, 0) * k; self.part(v2, f, 'r_hand', rune)
        if 'cleaver' in F:
            d = norm(V(0, -0.45, -1))
            v, f = tube([hr - d * 0.08 * k, hr + d * 0.1 * k], np.ones(2) * 0.02 * k, 8); self.part(v, f, 'r_hand', wood())
            blade(hr + d * 0.1 * k, d, 0.36, 0.085, met(), 0.008, tip=False)
        if 'machete' in F:
            d = norm(V(0, -0.45, -1))
            v, f = tube([hr - d * 0.08 * k, hr + d * 0.08 * k], np.ones(2) * 0.018 * k, 8); self.part(v, f, 'r_hand', wood())
            blade(hr + d * 0.08 * k, d, 0.58, 0.04, met(), 0.005)
        if 'scythe' in F:
            top = hr + V(0, 0.95, -0.05) * k
            v, f = tube([hr + V(0, -0.75, 0.04) * k, hr, top], np.array([0.022, 0.02, 0.02]) * k, 8); self.part(v, f, 'r_hand', wood())
            pts = bezier(top, top + V(-0.35, 0.16, -0.05) * k, top + V(-0.82, -0.18, -0.08) * k, 14)
            w = np.linspace(0.07, 0.003, 14) * k
            for sx in (-1, 1):
                v, f = sheet([[p, p + V(0, -ww * 0.5, sx * 0.006 * k), p + V(0, -ww, 0)] for p, ww in zip(pts, w)]); self.part(v, f, 'r_hand', met())
        if 'syringe' in F:
            glass = self.reg('glass', 'flat', (90, 130, 70), rough=0.05, glow=np.array((0.03, 0.12, 0.02)))
            d = norm(V(0, -0.35, -1))
            v, f = tube([hr - d * 0.03 * k, hr + d * 0.19 * k], np.ones(2) * 0.022 * k, 12); self.part(v, f, 'r_hand', glass)
            v, f = tube([hr + d * 0.19 * k, hr + d * 0.42 * k], np.array([0.006, 0.0012]) * k, 6); self.part(v, f, 'r_hand', met())
            v, f = tube([hr - d * 0.12 * k, hr - d * 0.03 * k], np.ones(2) * 0.008 * k, 6); self.part(v, f, 'r_hand', met())
        if 'lantern' in F:
            top = hl + V(0, -0.02, 0) * k; c = top + V(0, -0.17, 0) * k
            v, f = tube([top, c + V(0, 0.09, 0) * k], np.ones(2) * 0.004 * k, 5); self.part(v, f, 'l_hand', dmet())
            gl = self.reg('flame', 'flat', (255, 150, 40), rough=0.3, glow=np.array((3.2, 1.5, 0.35)))
            v, f = ellipsoid(c, V(0.045, 0.065, 0.045) * k, 12, 8); self.part(v, f, 'l_hand', gl)
            for y in (0.078, -0.078):
                v, f = tube([c + V(0, y, 0) * k, c + V(0, y * 1.3, 0) * k], np.array([0.065, 0.03]) * k, 10); self.part(v, f, 'l_hand', dmet())
            for i in range(4):
                a = i * np.pi / 2; d = V(np.cos(a), 0, np.sin(a)) * 0.058 * k
                v, f = tube([c + d + V(0, 0.08, 0) * k, c + d + V(0, -0.08, 0) * k], np.ones(2) * 0.004 * k, 4); self.part(v, f, 'l_hand', dmet())
        if 'candle' in F:
            wax = self.reg('wax', 'porcelain', (214, 196, 150), rough=0.4)
            gl = self.reg('flame', 'flat', (255, 160, 40), rough=0.3, glow=np.array((3.5, 1.7, 0.4)))
            c = hl + V(0, 0.01, -0.03) * k
            v, f = tube([c, c + V(0, 0.19, 0) * k], np.array([0.022, 0.02]) * k, 10); self.part(v, f, 'l_hand', wax)
            v, f = tube([c + V(0, 0.19, 0) * k, c + V(0, 0.215, 0) * k, c + V(0, 0.255, 0) * k], np.array([0.006, 0.012, 0.0005]) * k, 8); self.part(v, f, 'l_hand', gl)
        if 'bag' in F:
            lm = self.reg('bag', 'cloth', (74, 44, 22), rough=0.55)
            c = J('hips', (-0.21, 0.02, 0.02))
            v, f = ellipsoid(c, V(0.07, 0.11, 0.13) * k, 14, 9); self.part(v, f, 'hips', lm)
            v, f = tube([c + V(0.02, 0.1, 0) * k, J('chest', (0.02, 0.02, -0.15)), J('r_arm', (-0.04, 0.02, -0.02))], np.ones(3) * 0.012 * k, 6); self.part(v, f, 'chest', lm)
            paper = self.reg('paper', 'cloth', (200, 186, 150))
            for i in range(5):
                p = c + V(-0.02 + i * 0.012, 0.085 + rng.rand() * 0.04, -0.06 + i * 0.026) * k
                v, f = sheet([[p + V(x, y, x * 0.2) * k for x in (-0.035, 0.035)] for y in (0.05, -0.03)]); self.part(v, f, 'hips', paper)
        if 'chains' in F:
            cm = self.reg('chain', 'metal', (110, 100, 92), metal=0.9)
            def chain(a, mid, b, bone_name, n):
                pts = bezier(a, mid, b, n)
                for i in range(n - 1):
                    d = norm(pts[i + 1] - pts[i])
                    ax = norm(np.cross(d, V(0, 0, 1) if i % 2 else V(0, 1, 0)) + V(1e-4, 0, 0))
                    v, f = torus((pts[i] + pts[i + 1]) / 2, 0.022 * k, 0.0055 * k, ax, 10, 5)
                    self.part(v, f, bone_name, cm)
            r = 0.17 * s['build'] + 0.03
            chain(J('chest', (-0.2, 0.14, 0)), J('chest', (0, -0.05, -r * 1.5)), J('chest', (0.17, -0.16, 0)), 'chest', 20)
            chain(J('chest', (0.2, 0.14, 0)), J('chest', (0, -0.05, -r * 1.5)), J('chest', (-0.17, -0.16, 0)), 'chest', 20)
            for side, sx in (('l', -1), ('r', 1)):
                h = self.J[side + '_hand']
                v, f = torus(h, 0.035 * k, 0.012 * k); self.part(v, f, side + '_fore', cm)
                chain(h + V(0, -0.02, 0) * k, h + V(sx * 0.1, -0.35, 0.03) * k, h + V(sx * 0.02, -0.55, 0.08) * k, side + '_hand', 12)
        if 'hook' in F:
            v, f = tube([hr, hr + V(0, -0.12, 0) * k, hr + V(0, -0.2, -0.06) * k, hr + V(0, -0.15, -0.14) * k, hr + V(0, -0.06, -0.13) * k],
                        np.array([0.016, 0.016, 0.014, 0.01, 0.001]) * k, 8); self.part(v, f, 'r_hand', met())
        if 'scissors' in F:
            for sx in (-1, 1):
                p = hr
                v, f = tube([p + V(sx * 0.01, 0, 0) * k, p + V(sx * 0.02, -0.15, -0.2) * k, p + V(-sx * 0.035, -0.28, -0.42) * k], np.array([0.016, 0.012, 0.001]) * k, 6)
                self.part(v, f, 'r_hand', met())
                v, f = torus(p + V(sx * 0.035, 0.035, 0.035) * k, 0.028 * k, 0.008 * k, V(1, 0, 0), 14, 6); self.part(v, f, 'r_hand', met())
        if 'nails' in F:
            nm = self.reg('nail', 'metal', (130, 118, 108), metal=0.85)
            for i in range(46):
                d = norm(V(rng.randn(), abs(rng.randn()), rng.randn()))
                if d[2] < -0.55 and d[1] < 0.5:
                    continue
                p = self.head_c + d * V(0.076, 0.095, 0.092) * k
                e = p + d * (0.03 + 0.05 * rng.rand()) * k
                v, f = tube([p, e, e + d * 0.005 * k], np.array([0.0032, 0.003, 0.0085]) * k, 5); self.part(v, f, 'head', nm)
            for side in 'lr':
                for i in range(12):
                    p = self.J[side + '_arm'] + V(rng.randn() * 0.02, rng.rand() * -0.05 + 0.04, rng.randn() * 0.02) * k
                    d = norm(V((-1 if side == 'l' else 1) * rng.rand(), rng.rand(), rng.randn()))
                    v, f = tube([p, p + d * 0.1 * k, p + d * 0.106 * k], np.array([0.004, 0.0038, 0.011]) * k, 5); self.part(v, f, side + '_arm', nm)
        if 'spikes' in F:
            sm = bone()
            for i in range(13):
                t = i / 12
                p = J('hips', (0, -0.02, 0.09)) * (1 - t) + J('neck', (0, 0.0, 0.07)) * t
                bn = 'hips' if t < 0.25 else 'spine' if t < 0.55 else 'chest'
                ln = 0.07 + 0.1 * np.sin(t * np.pi)
                v, f = tube([p, p + V(0, 0.03, ln * 0.7) * k, p + V(0, ln * 0.9, ln) * k], np.array([0.022, 0.012, 0.001]) * k, 6); self.part(v, f, bn, sm)
            for side, sx in (('l', -1), ('r', 1)):
                for i in range(3):
                    p = self.J[side + '_fore'] + V(sx * 0.02, -0.03 - i * 0.05, 0.02) * k
                    v, f = tube([p, p + V(sx * 0.09, 0.04, 0.05) * k], np.array([0.012, 0.001]) * k, 5); self.part(v, f, side + '_fore', sm)
        if 'tail' in F:
            sk = self.skin
            a, b_, c = self.J['tail1'], self.J['tail2'], self.J['tail3']
            self.cap('tail1', sk, a, b_, 0.05, 0.033, k=0.03); self.cap('tail2', sk, b_, c, 0.033, 0.02, k=0.02)
            self.cap('tail3', sk, c, c + V(0, -0.05, 0.3) * k, 0.02, 0.004, k=0.012)
        if 'strings' in F:
            st = self.reg('string', 'flat', (160, 150, 130), rough=0.5)
            for bn in ('head', 'l_hand', 'r_hand', 'l_fore', 'r_fore', 'l_shin', 'r_shin'):
                p = self.J[bn] + V(0, 0.1 if bn == 'head' else 0, 0) * k
                top = V(p[0] * 0.6, self.J['head'][1] + 1.3 * k, p[2])
                v, f = tube([p, top], np.ones(2) * 0.0028 * k, 4)
                wt = np.clip((v[:, 1] - p[1]) / max(1e-3, top[1] - p[1]), 0, 1)
                self.part(v, f, bn, st, weights=[(bn, 1 - wt), ('root', wt)])
            wd = wood()
            c = V(0, self.J['head'][1] + 1.3 * k, 0)
            for d in (V(0.35, 0, 0), V(0, 0, 0.22)):
                v, f = tube([c - d * k, c + d * k], np.ones(2) * 0.02 * k, 6); self.part(v, f, 'root', wd)
        if 'spiderlegs' in F:
            sm = self.reg('chitin', 'bark', (28, 18, 20), rough=0.25)
            for side, sx in (('l', -1), ('r', 1)):
                for i in range(2):
                    a = J('spine', (sx * 0.08, 0.05 + i * 0.1, 0.09)); m = a + V(sx * (0.55 + i * 0.1), 0.45 - i * 0.2, 0.2) * k
                    e = V(m[0] * 1.45, 0.02, m[2] + (0.15 - i * 0.3) * k)
                    v, f = tube([a, m, m + (e - m) * 0.55 + V(sx * 0.12, 0, 0) * k, e], np.array([0.034, 0.027, 0.016, 0.002]) * k, 7); self.part(v, f, 'spine', sm)
        if 'ears' in F:   # пиявки/пузыри
            pass
        if 'leeches' in F:
            lm = self.reg('leech', 'wet', (24, 18, 14), rough=0.1)
            for i in range(26):
                bn = ['chest', 'spine', 'l_arm', 'r_arm', 'head', 'l_thigh', 'r_thigh'][rng.randint(7)]
                d = norm(V(rng.randn(), rng.randn() * 0.3, -abs(rng.randn()) - 0.2))
                rad = {'chest': 0.13, 'spine': 0.11, 'head': 0.095}.get(bn, 0.06)
                p = self.J[bn] + (V(0, 0.09, 0) if bn == 'head' else V(0, -0.1 if 'arm' in bn or 'thigh' in bn else 0.0, 0)) * k + d * rad * s['build'] * k
                t = norm(np.cross(d, V(0, 1, 0.1)))
                q = p + t * 0.05 * k + V(0, -0.06, 0) * k
                v, f = tube([p, (p + q) / 2 + d * 0.025 * k, q], np.array([0.008, 0.015, 0.006]) * k, 6); self.part(v, f, bn, lm)
        if 'bloat' in F:
            sk = self.reg('boils', 'raw', (150, 80, 60), rough=0.15)
            self.ell('spine', self.skin, J('spine', (0, 0.02, -0.07)), (0.2, 0.22, 0.19), k=0.04)
            for i in range(16):
                d = norm(V(rng.randn(), rng.randn(), -abs(rng.randn()) * 0.8))
                p = J('spine', (0, 0.02, -0.07)) + d * V(0.195, 0.21, 0.185) * k
                self.ell('spine', sk, p, np.ones(3) * (0.02 + 0.028 * rng.rand()), k=0.012)
        if 'frostspikes' in F:
            ice = self.reg('ice', 'flat', (170, 215, 240), rough=0.04, metal=0.2, glow=np.array((0.12, 0.25, 0.4)))
            for i in range(30):
                bn = ['chest', 'head', 'l_arm', 'r_arm', 'l_fore', 'r_fore'][rng.randint(6)]
                p = self.J[bn] + V(rng.randn() * 0.05, rng.randn() * 0.05 + (0.1 if bn == 'head' else 0), abs(rng.randn()) * 0.04 + 0.02) * k
                d = norm(V(rng.randn() * 0.7, rng.rand(), rng.rand()))
                v, f = tube([p, p + d * (0.08 + 0.14 * rng.rand()) * k], np.array([0.022, 0.0004]) * k, 5); self.part(v, f, bn, ice)
        if 'rats' in F:
            rm = self.reg('rat', 'fur', (70, 58, 50), rough=0.85)
            pink = self.reg('rattail', 'skin', (176, 120, 108), rough=0.5)
            for i in range(5):
                bn = ['chest', 'chest', 'l_arm', 'r_arm', 'hips'][i]
                p = self.J[bn] + V([-0.13, 0.11, -0.04, 0.05, 0.14][i], [0.17, 0.16, 0.05, -0.08, 0.05][i], [-0.05, 0.08, -0.05, -0.04, -0.08][i]) * k
                v, f = ellipsoid(p, V(0.032, 0.03, 0.06) * k, 10, 7); self.part(v, f, bn, rm)
                v, f = ellipsoid(p + V(0, 0.015, -0.065) * k, V(0.02, 0.018, 0.028) * k, 8, 6); self.part(v, f, bn, rm)
                v, f = tube([p + V(0, -0.005, 0.055) * k, p + V(0.02, -0.06, 0.12) * k, p + V(-0.01, -0.13, 0.12) * k], np.array([0.006, 0.004, 0.001]) * k, 5); self.part(v, f, bn, pink)
        if 'straw' in F:
            st = self.reg('straw', 'bark', (168, 132, 60), rough=0.8)
            for bn, n, r in (('l_hand', 30, 0.05), ('r_hand', 30, 0.05), ('neck', 40, 0.1), ('hips', 40, 0.16), ('l_foot', 14, 0.05), ('r_foot', 14, 0.05)):
                for i in range(n):
                    a = rng.rand() * 2 * np.pi; p = self.J[bn] + V(np.cos(a) * r * 0.7, rng.randn() * 0.02, np.sin(a) * r * 0.7) * k
                    e = p + V(np.cos(a) * 0.07, -0.05 - rng.rand() * 0.11, np.sin(a) * 0.07) * k
                    v, f = tube([p, e], np.array([0.0035, 0.0006]) * k, 4); self.part(v, f, bn, st)
        if 'pole' in F:
            wd = wood()
            v, f = tube([V(0, 0, 0.14) * k, J('neck', (0, 0.1, 0.13))], np.ones(2) * 0.035 * k, 8); self.part(v, f, 'chest', wd)
            y = self.J['l_arm'][1]
            v, f = tube([V(-0.75 * k, y, 0.11 * k), V(0.75 * k, y, 0.11 * k)], np.ones(2) * 0.028 * k, 8); self.part(v, f, 'chest', wd)
        if 'rope_neck' in F:
            rm = self.reg('rope', 'sack', (110, 86, 52))
            v, f = torus(J('neck', (0, 0.035, 0.002)), 0.058 * k, 0.012 * k); self.part(v, f, 'neck', rm)
            v, f = tube([J('neck', (0, 0.04, 0.06)), J('head', (0, 0.22, 0.09)), J('head', (0.02, 0.55, 0.06))], np.ones(3) * 0.012 * k, 6); self.part(v, f, 'neck', rm)
        if 'glasses' in F:
            gold = self.reg('gold', 'metal', (190, 150, 70), rough=0.25, metal=0.95)
            def ring(c, r, th):
                pts = [c + V(np.cos(a) * r, np.sin(a) * r * 0.82, 0) * k for a in np.linspace(0, 2 * np.pi, 22)]
                v, f = tube(pts, np.full(len(pts), th) * k, 6); self.part(v, f, 'head', gold)
            for sx in (-1, 1):
                c = self.head_c + V(sx * 0.033, 0.01, -0.102) * k
                ring(c, 0.025, 0.0028)
                v, f = tube([c + V(sx * 0.025, 0, 0) * k, c + V(sx * 0.052, 0.004, 0.02) * k, self.head_c + V(sx * 0.082, 0.008, 0.0) * k], np.full(3, 0.0024) * k, 5)
                self.part(v, f, 'head', gold)
            v, f = tube([self.head_c + V(-0.009, 0.018, -0.103) * k, self.head_c + V(0.009, 0.018, -0.103) * k], np.full(2, 0.0024) * k, 5); self.part(v, f, 'head', gold)
        if 'mustache' in F:
            mm = self.reg('mustache', 'cloth', (120, 112, 104), rough=0.8)
            for sx in (-1, 1):
                v, f = tube(bezier(self.head_c + V(0.002 * sx, -0.033, -0.098) * k, self.head_c + V(sx * 0.03, -0.035, -0.096) * k,
                                   self.head_c + V(sx * 0.047, -0.056, -0.08) * k, 8), np.linspace(0.011, 0.003, 8) * k, 8)
                self.part(v, f, 'head', mm)
        if 'cigar' in F:
            cm = self.reg('cigar', 'bark', (92, 48, 24), rough=0.6)
            em = self.reg('ember', 'flat', (255, 120, 30), glow=2.0)
            a = self.head_c + V(0.018, -0.056, -0.085) * k
            b = self.head_c + V(0.07, -0.066, -0.17) * k
            v, f = tube([a, b], np.array([0.0085, 0.01]) * k, 10); self.part(v, f, 'head', cm)
            v, f = ellipsoid(b, V(0.01, 0.01, 0.01) * k, 10, 6); self.part(v, f, 'head', em)
        if 'tie' in F:
            tm = self.reg('tie', 'cloth', (110, 14, 18), rough=0.5)
            top = self.J['neck'] + V(0, 0.01, -0.085) * k
            rows = []
            for t, w, z in ((0, 0.016, 0.0), (0.12, 0.022, -0.028), (0.5, 0.032, -0.052), (0.85, 0.04, -0.048), (1.0, 0.002, -0.046)):
                c = top + V(0, -0.4 * t, z) * k
                rows.append([c + V(-w, 0, 0) * k, c + V(0, 0, -0.008) * k, c + V(w, 0, 0) * k])
            v, f = sheet(rows); self.part(v, f, 'chest', tm)
        if 'pie' in F:
            pm = self.reg('pie', 'sack', (170, 112, 50), rough=0.5)
            tray = self.reg('tray', 'bark', (80, 52, 30), rough=0.4)
            c = hl + V(0.06, -0.03, -0.1) * k
            v, f = tube([c, c + V(0, 0.014, 0) * k], np.array([0.14, 0.15]) * k, 20); self.part(v, f, 'l_hand', tray)
            for i in range(3):
                v, f = ellipsoid(c + V(np.cos(i * 2.1) * 0.065, 0.04, np.sin(i * 2.1) * 0.065) * k, V(0.055, 0.032, 0.04) * k, 12, 7); self.part(v, f, 'l_hand', pm)
        if 'balloon' in F:
            red = self.reg('balloon', 'porcelain', (170, 12, 14), rough=0.08)
            c = hl + V(-0.12, 0.95, 0.0) * k
            v, f = ellipsoid(c, V(0.13, 0.17, 0.13) * k, 18, 12); self.part(v, f, 'l_hand', red)
            v, f = tube([hl, hl + V(-0.04, 0.45, 0.02) * k, c + V(0, -0.17, 0) * k], np.ones(3) * 0.002 * k, 4); self.part(v, f, 'l_hand', self.reg('thread', 'flat', (18, 12, 10)))
        if 'doll' in F:
            dm = self.reg('dollskin', 'porcelain', (204, 176, 160), rough=0.25)
            dc = self.reg('dollcloth', 'cloth', (110, 30, 40))
            c = hl + V(0, -0.06, -0.02) * k
            v, f = ellipsoid(c, V(0.042, 0.048, 0.042) * k, 12, 9); self.part(v, f, 'l_hand', dm)
            v, f = tube([c + V(0, -0.04, 0) * k, c + V(0, -0.17, 0) * k], np.array([0.022, 0.055]) * k, 10); self.part(v, f, 'l_hand', dc)
            eye = self.reg('pupil', 'flat', (4, 2, 2), rough=0.05)
            for sx in (-1, 1):
                v, f = ellipsoid(c + V(sx * 0.015, 0.008, -0.038) * k, V(0.008, 0.008, 0.006) * k, 8, 5); self.part(v, f, 'l_hand', eye)
        if 'fire' in F:
            gl = self.reg('flame', 'flat', (255, 120, 20), rough=0.3, glow=np.array((3.0, 1.0, 0.15)))
            for i in range(34):
                bn = ['head', 'chest', 'l_arm', 'r_arm', 'l_fore', 'r_fore', 'hips'][rng.randint(7)]
                p = self.J[bn] + V(rng.randn() * 0.06, rng.randn() * 0.04 + (0.16 if bn == 'head' else 0.03), rng.randn() * 0.06 + 0.02) * k
                h = (0.06 + 0.13 * rng.rand()) * k
                v, f = tube([p, p + V(rng.randn() * 0.02, h * 0.5, 0.01), p + V(rng.randn() * 0.04, h, 0.02)], np.array([0.016, 0.01, 0.0003]) * k, 5); self.part(v, f, bn, gl)
        if 'keys' in F:
            km = self.reg('brass', 'metal', (168, 128, 46), metal=0.95, rough=0.3)
            c = J('hips', (0.19, -0.02, -0.04))
            v, f = torus(c, 0.045 * k, 0.006 * k, V(1, 0, 0.3), 20, 6); self.part(v, f, 'hips', km)
            for i in range(6):
                a = 0.5 + i * 0.42
                p = c + V(0.008, -np.cos(a - 1.6) * 0.045, np.sin(a - 1.6) * 0.045) * k
                e = p + V(0, -0.09, np.sin(a - 1.6) * 0.04) * k
                v, f = tube([p, e, e + V(0, 0, -0.022) * k], np.array([0.005, 0.005, 0.006]) * k, 5); self.part(v, f, 'hips', km)
        if 'dentist' in F:
            v, f = tube([hr, hr + V(0, -0.06, -0.1) * k, hr + V(0, -0.02, -0.19) * k], np.array([0.012, 0.009, 0.001]) * k, 6); self.part(v, f, 'r_hand', met())
            v, f = tube([hl, hl + V(0, -0.1, -0.08) * k], np.array([0.012, 0.01]) * k, 6); self.part(v, f, 'l_hand', met())
            v, f = torus(hl + V(0, -0.14, -0.11) * k, 0.035 * k, 0.007 * k, V(0, 0.6, -1), 16, 6); self.part(v, f, 'l_hand', met())
            tm = self.reg('teeth', 'flat', (206, 190, 148), rough=0.3)
            for i in range(20):
                t = i / 19
                p = J('neck', (-0.1 + 0.2 * t, -0.07 - 0.09 * np.sin(t * np.pi), -0.12 - 0.04 * np.sin(t * np.pi)))
                v, f = tube([p, p + V(0, -0.028, -0.004) * k], np.array([0.009, 0.003]) * k, 5); self.part(v, f, 'chest', tm)
