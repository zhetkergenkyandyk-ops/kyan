import numpy as np
def rect_path(pts, r=30.0, k=3):
    """Ломаная (замкнутая) → контрольные точки со скруглёнными углами радиуса ~r"""
    P = np.asarray(pts, float); M = len(P); out = []
    for i in range(M):
        a, b, c = P[i - 1], P[i], P[(i + 1) % M]
        d1 = (b - a) / np.linalg.norm(b - a); d2 = (c - b) / np.linalg.norm(c - b)
        th = np.arccos(np.clip(np.dot(d1, d2), -1, 1)); t = r * np.tan(th / 2)
        nrm = d2 - d1; nrm /= np.linalg.norm(nrm); cen = b + nrm * np.sqrt(r * r + t * t)
        p0 = b - d1 * t; p1 = b + d2 * t; a0 = np.arctan2(*(p0 - cen)[::-1]); a1 = np.arctan2(*(p1 - cen)[::-1])
        da = np.angle(np.exp(1j * (a1 - a0)))
        for q in np.linspace(0, 1, 5): out.append(cen + r * np.array([np.cos(a0 + da * q), np.sin(a0 + da * q)]))
        r_used = t
        # промежуточные точки на прямой
        L = np.linalg.norm(c - b) - 2 * r_used; n = max(0, int(L / 120))
        for j in range(1, n + 1): out.append(b + d2 * (r_used + L * j / (n + 1)))
    out = np.array(out); first_mid = 5 if len(out) > 3 else 0
    return np.roll(out, -first_mid, 0)
def centered(P):
    P = np.asarray(P, float); return P - (P.max(0) + P.min(0)) / 2
CITY = centered(rect_path([(0, 0), (900, 0), (900, 350), (1250, 350), (1250, 1000), (820, 1000), (820, 1400), (250, 1400), (250, 900), (-250, 900), (-250, 450), (0, 450)], 48))
GP = centered([(0, 0), (300, 0), (600, 0), (900, 0), (1050, 40), (1110, 170), (1040, 300), (900, 330), (760, 300), (640, 330), (580, 440), (640, 560),
               (800, 600), (980, 640), (1080, 760), (1020, 880), (860, 900), (650, 860), (450, 760), (300, 640), (180, 600), (60, 640), (-60, 700), (-180, 640),
               (-230, 480), (-200, 300), (-150, 120), (-90, 30)])
PORT = centered(rect_path([(0, 0), (1100, 0), (1100, 260), (700, 260), (700, 520), (1300, 520), (1300, 900), (400, 900), (400, 600), (-200, 600), (-200, 250), (0, 250)], 48))
