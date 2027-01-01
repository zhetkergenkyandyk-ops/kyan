#!/usr/bin/env python3
"""python3 tools/life/place.py <папка игры> [карты…] [--look папка] — расставляет зверей, лодки, дома и добавочную природу: maps/<карта>_life.lua.

Места выбираются по готовой карте (maps/<карта>_data.lua и .tscn): ровно, не на тропе, не в камне. С --look рисует схему поверх миникарты."""
import json
import math
import os
import re
import struct
import sys

import numpy as np
from scipy.ndimage import distance_transform_edt, gaussian_filter, map_coordinates, maximum_filter, minimum_filter
from scipy.spatial import cKDTree

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "maps"))
from build import BASE_Z, BOSS, K, MAPS, SOLID  # noqa: E402

LEN = dict(bighorn=2.6, bear=3.3, fox=1.8, moose=4.3, boar=2.3, rabbit=1.05, horse=3.7, horse2=3.7, jaguar=3.0, capybara=2.0, croc=6.0, dolphin=4.4, orca=8.5, whale=19., morpho=.8, monarch=.7, windpump=7.4)
# стада: вид, сколько стад, зверей в стаде, где (луг, лес, берег, кромка воды)
PLAN = {
    "alps": dict(herds=[("bighorn", 5, 4, "луг"), ("horse", 2, 4, "луг"), ("horse2", 1, 2, "луг"), ("bear", 3, 1, "луг"), ("fox", 4, 1, "луг"), ("rabbit", 6, 2, "луг")], fly=[("monarch", 16)], cabins=3, camps=2, boats=["boat", "boat2"], balloons=5,
                 flocks=[("golden_eagle", 2, 46), ("swift", 14, 40), ("magpie", 6, 34)], air="pollen", still=(16, 90)),
    "amazon": dict(herds=[("jaguar", 4, 1, "луг"), ("capybara", 5, 3, "берег"), ("croc", 7, 1, "кромка")], fly=[("morpho", 26), ("monarch", 8)], cabins=0, camps=1, boats=["canoe", "canoe", "boat"], perch=16, balloons=0,
                   flocks=[("scarlet_macaw", 7, 38), ("scarlet_macaw", 5, 44), ("flamingo", 9, 52)], air="firefly", still=(14, 60)),
    "coast": dict(herds=[("horse", 2, 4, "луг"), ("horse2", 1, 2, "луг"), ("rabbit", 8, 2, "луг"), ("fox", 3, 1, "луг")], fly=[("monarch", 12)], cabins=2, camps=1, boats=["boat2", "boat", "boat2", "boat"], light=1, ships=2, balloons=0,
                  sea=[("dolphin", 3, 4), ("orca", 1, 3), ("whale", 2, 1)], flocks=[("albatross", 9, 34), ("albatross", 7, 44), ("puffin", 12, 28)], air="spray", still=(20, 220)),
    "canyon": dict(herds=[("horse", 3, 4, "луг"), ("horse2", 1, 3, "луг"), ("bighorn", 4, 4, "луг"), ("fox", 3, 1, "луг"), ("rabbit", 5, 2, "луг")], fly=[("monarch", 10)], cabins=0, camps=3, boats=[], pumps=4, balloons=7, weeds=14, devils=3,
                   flocks=[("condor", 3, 52), ("swift", 14, 36), ("raven", 6, 40)], air="dust", still=(14, 60)),
    "taiga": dict(herds=[("moose", 5, 1, "луг"), ("bear", 4, 1, "луг"), ("boar", 4, 4, "луг"), ("fox", 5, 1, "луг"), ("rabbit", 7, 2, "луг")], fly=[], cabins=3, camps=2, boats=["canoe", "boat"], balloons=0,
                  flocks=[("mute_swan", 9, 46), ("red_crane", 7, 54), ("raven", 6, 36)], air="leaves", still=(18, 80)),
}


def read_map(path):
    s = open(path).read(); a = re.search(r"alph=\[==\[(.*?)\]==\]", s, re.S).group(1); n = int(re.search(r"hn=(\d+)", s).group(1)); h0, hk, size = (float(re.search(k + r"=(-?[\d.]+)", s).group(1)) for k in ("h0", "hk", "size"))
    e = np.frombuffer(re.search(r"h=\[=====\[(.*?)\]=====\]", s, re.S).group(1).encode(), "u1"); lut = np.zeros(256, int); lut[np.frombuffer(a.encode(), "u1")] = np.arange(len(a)); q = lut[e].reshape(-1, 2); H = (h0 + (q[:, 0] * len(a) + q[:, 1]) * hk).reshape(n, n)
    nums = lambda k: np.array([[float(v) for v in t.split(",")] for t in re.findall(r"\{(-?[\d.]+(?:,-?[\d.]+)+)\}", re.search(k + r"=\{(.*?)\},\n", s, re.S).group(1))])
    tw = np.array([[float(x), float(z)] for x, z in re.findall(r"tier=\d,x=(-?[\d.]+),y=-?[\d.]+,z=(-?[\d.]+)", s)])
    return dict(H=H, n=n, size=size, lanes=nums("lanes"), camps=nums("camps"), obs=nums("obs"), towers=tw, runes=nums("runes"))


def verts(path, cache={}):
    if path not in cache:
        d = open(path, "rb").read(); n = struct.unpack("<I", d[12:16])[0]; g = json.loads(d[20:20 + n]); P = []
        for m in g["meshes"]:
            for p in m["primitives"]:
                a = g["accessors"][p["attributes"]["POSITION"]]; v = g["bufferViews"][a["bufferView"]]; o = 28 + n + v.get("byteOffset", 0) + a.get("byteOffset", 0); P.append(np.frombuffer(d, "<f4", a["count"] * 3, o).reshape(-1, 3))
        cache[path] = np.concatenate(P)
    return cache[path]


def main(out, mid, look):
    M = read_map(f"{out}/maps/{mid}_data.lua"); C = PLAN[mid]; rng = np.random.default_rng(sum(map(ord, mid))); H, n, size = M["H"], M["n"], M["size"]; cell = size / (n - 1); half = size / 2
    X, Z = np.meshgrid(np.linspace(-half, half, n), np.linspace(-half, half, n))
    at = lambda F, x, z: float(map_coordinates(F, [[(z + half) / cell], [(x + half) / cell]], order=1, mode="nearest")[0])
    gz, gx = np.gradient(gaussian_filter(H, .8), cell); ny = 1 / np.sqrt(1 + gx ** 2 + gz ** 2)

    def dist(pts):
        F = np.ones_like(H, bool); q = np.round((np.asarray(pts)[:, :2] + half) / cell).astype(int).clip(0, n - 1); F[q[:, 1], q[:, 0]] = False; return distance_transform_edt(F) * cell
    DL = dist(M["lanes"][:, [0, 2]]); DB = dist([(0, BASE_Z * K), (0, -BASE_Z * K)]); DT = dist(M["towers"]); DC = dist(np.r_[M["camps"][:, [0, 2]], M["runes"][:, [0, 2]], [[BOSS[0] * K, BOSS[1] * K]]])
    O = [tuple(o) for o in M["obs"]]; grid = {}

    def add(x, z, r, y0=0., y1=0.):
        for i in range(int((x - r - 12) // 12), int((x + r + 12) // 12) + 1):
            for j in range(int((z - r - 12) // 12), int((z + r + 12) // 12) + 1):
                grid.setdefault((i, j), []).append((x, z, r))
    for o in O:
        add(*o[:3])
    free = lambda x, z, r: all((x - a) ** 2 + (z - b) ** 2 > (r + c) ** 2 for a, b, c in grid.get((int(x // 12), int(z // 12)), []))
    rough = maximum_filter(H, 5) - minimum_filter(H, 5); wet = minimum_filter(H, 9)

    def pick(mask, r, tries=4000, near=None, sep=()):
        ii = np.flatnonzero(mask)
        for _ in range(tries if len(ii) else 0):
            k = ii[rng.integers(len(ii))]; x, z = X.flat[k] + rng.uniform(-1, 1), Z.flat[k] + rng.uniform(-1, 1)
            if near and (x - near[0]) ** 2 + (z - near[1]) ** 2 > near[2] ** 2:
                continue
            if free(x, z, r) and all((x - a) ** 2 + (z - b) ** 2 > c * c for a, b, c in sep):
                return x, z
    inside = (np.abs(X) < 232 * K) & (np.abs(Z) < 285 * K); land = H > 1.1; quiet = (DB > 42) & (DT > 13) & (DC > 15) & inside
    meadow = quiet & land & (ny > .93) & (DL < 95) & (DL > 5); flat = quiet & land & (ny > .985) & (rough < 2.2) & (DL > 17) & (DL < 95)
    shore = quiet & (H > .7) & (H < 4.5) & (wet < -.4) & (ny > .86); brink = quiet & (H > .05) & (H < .9) & (wet < -.4) & (ny > .84); water = (H < -1.6) & inside & (maximum_filter(H, 5) < -.8)
    where = {"луг": meadow, "берег": shore | (quiet & land & (wet < 0) & (ny > .9)), "кромка": brink}
    L = {"things": [], "herds": [], "perch": [], "obs": [], "loops": [], "still": []}; seps = []; note = []

    def thing(name, x, z, yaw, s=1., dy=0., r=0., top=0., y=None):
        y = at(H, x, z) if y is None else y; L["things"].append((name, x, y + dy, z, yaw, s)); note.append((name, x, z))
        if r:
            L["obs"].append((x, z, r, y - 1, y + top)); add(x, z, r)
    base = lambda x, z, r: min(at(H, x + r * math.sin(a), z + r * math.cos(a)) for a in np.linspace(0, 6.283, 9))       # чтобы угол дома не висел
    for _ in range(C.get("light", 0)):       # маяк: высокий мыс у воды
        p = pick((H > 6) & (ny > .9) & (wet < 99) & (minimum_filter(H, 21) < -1) & (DL > 20) & (DB > 40) & (np.abs(X) < 300 * K) & (np.abs(Z) < 320 * K), 12)
        if p:
            thing("lighthouse", *p, rng.uniform(0, 6.28), 1., 0, 7.5, 34, base(*p, 9) - .3)
    for _ in range(C.get("cabins", 0)):
        p = pick(flat, 9, sep=seps)
        if p:
            thing("cabin", *p, rng.uniform(0, 6.28), 1., 0, 5.6, 8.5, base(*p, 5) - .1); seps.append((*p, 60))
    for k in range(C.get("camps", 0)):
        p = pick(flat, 8, sep=seps)
        if p:
            thing("campfire", *p, a := rng.uniform(0, 6.28), .8, -.05, 1.0, 1.5); seps.append((*p, 60)); q = pick(flat, 3.4, near=(*p, 11), sep=[(*p, 6)])
            if q:
                thing("tent", *q, math.atan2(-(p[0] - q[0]), -(p[1] - q[1])), 1., -.08, 2.1, 2.4)
    for k in range(C.get("pumps", 0)):
        p = pick(flat | (quiet & land & (ny > .96) & (DL > 17) & (DL < 95)), 6, sep=seps)
        if p:
            thing("windpump", *p, rng.uniform(0, 6.28), LEN["windpump"], -.1, 1.9, 9.5, base(*p, 2)); seps.append((*p, 70))
    for b in C["boats"]:
        p = pick(water & (DL < 110), 5, sep=[(q[1], q[2], 45) for q in note if q[0] == b])
        if p:
            thing(b, *p, rng.uniform(0, 6.28), 1., 0, 0, 0, 0.)
    # звери
    for kind, cnt, k, wh in C["herds"]:
        for _ in range(round(cnt * 1.5)):
            c = pick(where[wh], 3, sep=[(x, z, 34 if len(a) > 1 else 24) for _k, a, x, z in L["herds"]])
            if not c:
                continue
            A = []
            for i in range(k if k < 3 else rng.integers(k - 1, k + 2)):
                q = pick(where[wh], 1.4, 600, (*c, 6 + 2.5 * k), [(x, z, 1.1 * LEN[kind]) for x, z, _y, _s in A])
                if q:
                    A.append((*q, rng.uniform(0, 6.28), LEN[kind] * rng.uniform(.86, 1.1)))
            if A:
                L["herds"].append((kind, A, *c)); note += [(kind, a[0], a[1]) for a in A]
    # насиженные места: вершины настоящих камней и пней
    if C.get("perch"):
        T = []
        for nm, x, y, z, rx, ry, rz, s in re.findall(r'nature/(rock_moss_set_0[12]|tree_stump_01|dead_tree_trunk_02|root_cluster_01)\.glb"\nposition = Vector3\((\S+), (\S+), (\S+)\)\nrotation = Vector3\((\S+), (\S+), (\S+)\)\nscale = Vector3\((\S+),', open(f"{out}/maps/{mid}.tscn").read()):
            x, y, z, rx, ry, rz, s = map(float, (x, y, z, rx, ry, rz, s)); P = verts(f"{out}/assets/nature/{nm}.glb") * s; cy, sy, cx, sx, cz, sz = math.cos(ry), math.sin(ry), math.cos(rx), math.sin(rx), math.cos(rz), math.sin(rz)
            R = np.array([[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]]) @ np.array([[1, 0, 0], [0, cx, -sx], [0, sx, cx]]) @ np.array([[cz, -sz, 0], [sz, cz, 0], [0, 0, 1]]); Q = P @ R.T + (x, y, z); t = Q[Q[:, 1].argmax()]
            if at(DL, t[0], t[2]) < 60 and at(DB, t[0], t[2]) > 30 and t[1] > at(H, t[0], t[2]) + .5:
                T.append((*t, rng.uniform(0, 6.28)))
        rng.shuffle(T); L["perch"] = T[:C["perch"]]; note += [("parrot", t[0], t[2]) for t in L["perch"]]
    # дорожки в воде: кит, дельфины, корабли — овалы, под которыми везде глубоко
    deep = distance_transform_edt(H < -2.2) * cell; ND = np.pad(H, 0)
    def loop(kind, k, r0, r1, need, tries=6000):
        lim = 420 * K
        for _ in range(tries):
            x, z = rng.uniform(-lim, lim), rng.uniform(-lim, lim); a, b, t = rng.uniform(r0, r1), rng.uniform(r0, r1) * .6, rng.uniform(0, 3.14); u = np.linspace(0, 6.283, 28); px, pz = x + a * np.cos(u) * math.cos(t) - b * np.sin(u) * math.sin(t), z + a * np.cos(u) * math.sin(t) + b * np.sin(u) * math.cos(t)
            if max(np.abs(px).max(), np.abs(pz).max()) > 600 * K:
                continue
            if min(at(deep, p, q) for p, q in zip(px, pz)) > need and at(DL, x, z) < 230 * K and all((x - l[2]) ** 2 + (z - l[3]) ** 2 > 55 ** 2 for l in L["loops"]):
                L["loops"].append((kind, k, x, z, a, b, t, int(rng.integers(0, 2)) * 2 - 1)); note.append((kind, x, z)); return
    for kind, cnt, k in C.get("sea", []):
        for _ in range(cnt):
            loop(kind, k, *((26, 48, 5) if kind == "dolphin" else (40, 70, 9)))
    for _ in range(C.get("ships", 0)):
        loop("longship", 1, 60, 130, 12)
    # добавочная природа: кучки у троп — камень или бревно и зелень вокруг
    groups, plants = (round(q * 1.4) for q in C["still"]); S_ = [q for q in MAPS[mid]["big"] if q[0] in ("rock_moss_set_01", "rock_moss_set_02", "dead_tree_trunk_02", "dead_tree_trunk", "tree_stump_01", "tree_stump_02", "root_cluster_01", "boulder_01", "coast_land_rocks_02", "coast_land_rocks_03", "coast_land_rocks_04",
                                                                                        "namaqualand_boulder_02", "namaqualand_boulder_03", "namaqualand_boulder_05", "dead_quiver_trunk", "searsia_lucida")]
    G = [q for q in MAPS[mid]["small"]]; edge = quiet & land & (ny > .84) & (DL > 11) & (DL < 34)
    for _ in range(groups):
        c = pick(edge, 4)
        if not c:
            continue
        for i in range(int(rng.integers(1, 4))):
            nm, _c, (s0, s1) = S_[rng.integers(len(S_))]; s = s0 + (s1 - s0) * rng.random() ** 1.4 * (.9 if i == 0 else .35); R_, cy = SOLID.get(nm, (1., .5)); q = pick(edge, R_ * s * .8, 400, (*c, 7))
            if q:
                y = at(H, *q); L["still"].append((nm, q[0], y - .12 * s, q[1], rng.uniform(0, 6.28), s, 1)); r = R_ * s * .95; add(*q, r)
                if r > .5:
                    L["obs"].append((*q, r, y - 2, y + cy * s + R_ * s * .7))
        for i in range(int(plants / groups)):
            nm, _c, (s0, s1) = G[rng.integers(len(G))]; q = pick(edge, .1, 300, (*c, 8))
            if q:
                s = rng.uniform(s0, s1); L["still"].append((nm, q[0], at(H, *q) - .04 * s, q[1], rng.uniform(0, 6.28), s, 0))
    f = lambda v: f"{v:.2f}".rstrip("0").rstrip(".") if isinstance(v, float) else (json.dumps(v) if isinstance(v, str) else str(v)); row = lambda t: "{" + ",".join(f(float(v) if isinstance(v, np.floating) else v) for v in t) + "}"
    lst = lambda T: "{" + ",\n".join(row(t) for t in T) + "}"
    with open(f"{out}/maps/{mid}_life.lua", "w") as fh:
        fh.write(f"-- Жизнь локации «{MAPS[mid]['name']}»: сделано скриптом tools/life/place.py\nreturn {{air={json.dumps(C['air'])}, balloons={C['balloons']}, weeds={C.get('weeds', 0)}, devils={C.get('devils', 0)},\nfly={lst(C['fly'])},\nflocks={lst(C['flocks'])},\nthings={lst(L['things'])},\n")
        fh.write("herds={" + ",\n".join(f'{{"{k}",{lst(A)}}}' for k, A, _x, _z in L["herds"]) + f"}},\nperch={lst(L['perch'])},\nloops={lst(L['loops'])},\nobs={lst(L['obs'])},\nstill={lst(L['still'])}}}\n")
    print(f"{mid:7s} зверей {sum(len(h[1]) for h in L['herds'])}, предметов {len(L['things'])}, попугаев {len(L['perch'])}, дорожек {len(L['loops'])}, добавочной природы {len(L['still'])}: " + ", ".join(sorted({t[0] for t in L['things']})), flush=True)
    if look:
        from PIL import Image, ImageDraw
        R = 2.2; im = Image.fromarray((np.clip((H - H.min()) / (H.max() - H.min()) * 200 + 40, 0, 255)).astype("u1")).convert("RGB"); a = np.asarray(im).copy(); a[H < 0] = (70, 120, 170); im = Image.fromarray(a).resize((1100, 1100)); d = ImageDraw.Draw(im); k = 1100 / size
        for x, _y, z in M["lanes"]:
            d.ellipse([(x + half) * k - 2, (z + half) * k - 2, (x + half) * k + 2, (z + half) * k + 2], fill=(230, 200, 90))
        for t in L["still"]:
            d.point([((t[1] + half) * k, (t[3] + half) * k)], fill=(90, 230, 90))
        for nm, x, z in note:
            d.text(((x + half) * k, (z + half) * k), nm[:5], fill=(255, 60, 60) if nm in LEN else (255, 255, 255))
        c = 1100 // 2; w = 320 if mid != "coast" else 520; im.crop((c - w, c - w, c + w, c + w)).save(f"{look}/place_{mid}.png")


if __name__ == "__main__":
    a = sys.argv[1:]; look = None
    if "--look" in a:
        i = a.index("--look"); look = a[i + 1]; del a[i:i + 2]
    for m in a[1:] or PLAN:
        main(a[0], m, look)
