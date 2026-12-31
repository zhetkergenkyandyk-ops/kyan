#!/usr/bin/env python3
"""Скалы-оболочки (без задней стенки) должны стоять спиной в склоне. Убирает из готовых локаций те, у которых видна изнанка.

python3 tools/maps/shells.py game [alps …]      сразу после build.py; картинки мини-карт не меняются
"""
import math
import os
import re
import sys

import numpy as np

# модель: x от, x до, z задней кромки, высота (метры модели), радиус преграды
SHELL = {"mountainside": (-5., 5.2, -3.7, 10.3, 4.3), "rock_face_01": (-2.1, 2.8, -3.5, 3.5, 1.9), "rock_face_02": (-2.3, .5, -1.2, 2.3, 1.15), "coastal_cliff_01": (-45, 46.9, -6.2, 9.7, 0), "coastal_cliff_02": (-20.5, 20.4, -4.5, 9.8, 6),
         "coastal_cliff_04": (-47.4, 39.3, -9., 10.4, 0), "namaqualand_cliff_01": (-3.9, 4.4, -3.6, 4.5, 2.6), "namaqualand_cliff_02": (-9.7, 10.5, -4.4, 7., 4.4)}


def heights(data):
    num = lambda k: float(re.search(k + r"=(-?[\d.]+)", data).group(1))
    alph = re.search(r"alph=\[==\[(.*?)\]==\]", data, re.S).group(1); enc = re.search(r"h=\[=====\[(.*?)\]=====\]", data, re.S).group(1)
    lut = np.zeros(256); lut[np.frombuffer(alph.encode(), "u1")] = np.arange(len(alph)); q = lut[np.frombuffer(enc.encode(), "u1")]
    n = int(num("hn")); h = (q[::2] * 90 + q[1::2]).reshape(n, n) * num("hk") + num("h0"); size = num("size")

    def at(x, z):
        i = min(max((x + size / 2) / size * (n - 1), 0), n - 1.01); j = min(max((z + size / 2) / size * (n - 1), 0), n - 1.01); a, b = int(i), int(j); u, v = i - a, j - b
        return (h[b, a] * (1 - u) + h[b, a + 1] * u) * (1 - v) + (h[b + 1, a] * (1 - u) + h[b + 1, a + 1] * u) * v
    return at


def prune(game, mid):
    tp, dp = os.path.join(game, "maps", mid + ".tscn"), os.path.join(game, "maps", mid + "_data.lua")
    scene, data = open(tp).read(), open(dp).read(); at = heights(data); out, gone, total = [], [], 0
    for node in re.split(r"(?m)^(?=\[node )", scene):
        m = re.match(r'\[node name="(\w+?)_\d+"', node)
        if m and m.group(1) in SHELL:
            total += 1; x0, x1, zb, top, R = SHELL[m.group(1)]; v = lambda k: [float(a) for a in re.search(k + r" = Vector3\((.*?)\)", node).group(1).split(",")]
            (x, y, z), yaw, s = v("position"), v("rotation")[1], v("scale")[0]; c, sn = math.cos(yaw), math.sin(yaw); bare = 0
            for t in (.1, .3, .5, .7, .9):      # задняя кромка: сколько метров изнанки торчит над землёй
                lx, lz = (x0 + (x1 - x0) * t) * s, zb * s; bare += max(y + top * s * (1 if .2 < t < .8 else .7) - max(at(x + lx * c + lz * sn, z - lx * sn + lz * c), 0), 0) / 5
            if bare > .42 * top * s:
                gone.append(m.group(1))
                if R:      # числа округлены по-разному, поэтому ищем с допуском
                    same = lambda o: abs(float(o[1]) - x) < .11 and abs(float(o[2]) - z) < .11 and abs(float(o[3]) - R * s * .95) < .03
                    data = re.sub(r"\{([-\d.]+),([-\d.]+),([\d.]+),[-\d.]+,[-\d.]+\},?", lambda o: "" if same(o) else o.group(0), data)
                continue
        out.append(node)
    if gone:
        open(tp, "w").write("".join(out)); open(dp, "w").write(data)
    return f"{mid}: оболочек {total}, убрано {len(gone)}: " + ", ".join(f"{n} {gone.count(n)}" for n in sorted(set(gone)))


if __name__ == "__main__":
    for i in sys.argv[2:] or ["alps", "amazon", "coast", "canyon", "taiga"]:
        print(prune(sys.argv[1], i))
