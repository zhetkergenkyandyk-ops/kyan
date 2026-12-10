#!/usr/bin/env python3
"""Генератор реалистичных персонажей «Протокол Тень» на базе CC0-меша MakeHuman (hm08).

Что делает:
  * морфинг базового меша макро-таргетами (пол, возраст, мускулатура, вес, рост, этнос);
  * процедурная одежда-«оболочки» (смокинг, костюм, форма охраны, официант, платья, бармен,
    рабочая одежда, кожанка, медицинский халат...), волосы, глаза, губы, брови;
  * разбиение на жёсткие сегменты по весам скелета (бёдра, торс, голова, плечо, предплечье,
    кисть, бедро, голень, стопа) — движок Quanta не проигрывает скиннинг, поэтому персонажи
    анимируются процедурно в Lua поворотом сегментов в суставах;
  * экспорт .glb на каждый сегмент + rig.lua с опорными точками суставов.

Запуск: humans.py <makehuman/data> <выходная папка ассетов> [имя ...]
"""
import json, os, sys, math, re
import numpy as np
from scipy import sparse

sys.path.insert(0, os.path.dirname(__file__))
from glb import write_glb, smooth_normals

SCALE = 0.1  # дециметры MakeHuman -> метры

SEGMENTS = {
    "hips": ["root", "pelvis.L", "pelvis.R", "spine05", "spine04"],
    "torso": ["spine03", "spine02", "spine01", "breast.L", "breast.R", "clavicle.L", "clavicle.R",
              "shoulder01.L", "shoulder01.R"],
    "head": ["neck01", "neck02", "neck03", "head", "jaw"],  # + все лицевые кости
    "uarm_L": ["upperarm01.L", "upperarm02.L"], "uarm_R": ["upperarm01.R", "upperarm02.R"],
    "farm_L": ["lowerarm01.L", "lowerarm02.L"], "farm_R": ["lowerarm01.R", "lowerarm02.R"],
    "hand_L": ["wrist.L"], "hand_R": ["wrist.R"],
    "thigh_L": ["upperleg01.L", "upperleg02.L"], "thigh_R": ["upperleg01.R", "upperleg02.R"],
    "shin_L": ["lowerleg01.L", "lowerleg02.L"], "shin_R": ["lowerleg01.R", "lowerleg02.R"],
    "foot_L": ["foot.L"], "foot_R": ["foot.R"],
}
PARENT = {"hips": None, "torso": "hips", "head": "torso",
          "uarm_L": "torso", "farm_L": "uarm_L", "hand_L": "farm_L",
          "uarm_R": "torso", "farm_R": "uarm_R", "hand_R": "farm_R",
          "thigh_L": "hips", "shin_L": "thigh_L", "foot_L": "shin_L",
          "thigh_R": "hips", "shin_R": "thigh_R", "foot_R": "shin_R"}
PIVOT = {"hips": "spine05____head", "torso": "spine03____head", "head": "neck01____head",
         "uarm_L": "upperarm01.L____head", "farm_L": "lowerarm01.L____head", "hand_L": "wrist.L____head",
         "uarm_R": "upperarm01.R____head", "farm_R": "lowerarm01.R____head", "hand_R": "wrist.R____head",
         "thigh_L": "upperleg01.L____head", "shin_L": "lowerleg01.L____head", "foot_L": "foot.L____head",
         "thigh_R": "upperleg01.R____head", "shin_R": "lowerleg01.R____head", "foot_R": "foot.R____head"}
SEG_NAMES = list(SEGMENTS.keys())


def bone_segment(bone):
    for s, bl in SEGMENTS.items():
        if bone in bl:
            return s
    m = re.search(r"\.(L|R)$", bone)
    side = m.group(1) if m else None
    if bone.startswith(("finger", "metacarpal")):
        return "hand_" + side
    if bone.startswith("toe"):
        return "foot_" + side
    return "head"  # лицо, глаза, язык, special*


# ------------------------------------------------------------------ загрузка данных
class Base:
    def __init__(self, data):
        self.data = data
        v, faces, groups = [], [], []
        g = None
        for line in open(os.path.join(data, "3dobjs/base.obj")):
            if line.startswith("v "):
                v.append([float(x) for x in line.split()[1:4]])
            elif line.startswith("g "):
                g = line.split()[1]
            elif line.startswith("f "):
                faces.append([int(t.split("/")[0]) - 1 for t in line.split()[1:]])
                groups.append(g)
        self.v = np.array(v, np.float64)
        self.faces = faces
        self.groups = groups
        self.body_faces = [f for f, gg in zip(faces, groups) if gg == "body"]
        sk = json.load(open(os.path.join(data, "rigs/default.mhskel")))
        self.joints = sk["joints"]
        self.bones = sk["bones"]
        w = json.load(open(os.path.join(data, "rigs/default_weights.mhw")))["weights"]
        nv = len(self.v)
        best = np.zeros(nv)
        self.dom = np.array(["root"] * nv, dtype=object)
        self.bw = {}
        for bone, lst in w.items():
            arr = np.array(lst)
            ids = arr[:, 0].astype(int)
            ws = arr[:, 1]
            full = np.zeros(nv)
            full[ids] = ws
            self.bw[bone] = full
            m = full > best
            best[m] = full[m]
            self.dom[m] = bone
        self.seg = np.array([bone_segment(b) for b in self.dom], dtype=object)
        self._tcache = {}

    def target(self, rel):
        if rel in self._tcache:
            return self._tcache[rel]
        path = os.path.join(self.data, "targets", rel)
        idx, d = [], []
        for line in open(path):
            if line.startswith("#") or not line.strip():
                continue
            p = line.split()
            idx.append(int(p[0]))
            d.append([float(p[1]), float(p[2]), float(p[3])])
        t = (np.array(idx, int), np.array(d))
        self._tcache[rel] = t
        return t


def _tri(v, lo, mid, hi):
    """Веса трёх опорных значений (min/avg/max) для v в [0,1]."""
    if v < 0.5:
        return {lo: 1 - 2 * v, mid: 2 * v}
    return {mid: 1 - (v - 0.5) * 2, hi: (v - 0.5) * 2}


def morph(base, gender=1.0, age=0.5, muscle=0.5, weight=0.5, height=0.5,
          race=(0.34, 0.33, 0.33), proportions=0.5):
    v = base.v.copy()
    gw = {"female": 1 - gender, "male": gender}
    if age < 0.5:
        aw = {"child": 1 - (age - 0.1875) / 0.3125, "young": (age - 0.1875) / 0.3125}
    else:
        aw = {"young": 1 - (age - 0.5) * 2, "old": (age - 0.5) * 2}
    mw = _tri(muscle, "minmuscle", "averagemuscle", "maxmuscle")
    ww = _tri(weight, "minweight", "averageweight", "maxweight")
    hw = {"minheight": max(0, 0.5 - height) * 2, "maxheight": max(0, height - 0.5) * 2}

    def add(rel, wt):
        if wt <= 1e-4:
            return
        try:
            i, d = base.target(rel)
        except FileNotFoundError:
            return
        if len(i):
            v[i] += d * wt

    for g, a in gw.items():
        for ag, b in aw.items():
            for m, c in mw.items():
                for wn, e in ww.items():
                    add(f"macrodetails/universal-{g}-{ag}-{m}-{wn}.target", a * b * c * e)
                    for hn, h in hw.items():
                        add(f"macrodetails/height/{g}-{ag}-{m}-{wn}-{hn}.target", a * b * c * e * h)
            for rn, rw in zip(("african", "asian", "caucasian"), race):
                add(f"macrodetails/{rn}-{g}-{ag}.target", a * b * rw)
    return v


def joint_pos(base, v, name):
    return v[base.joints[name]].mean(axis=0)


def rot_to(a, b):
    a = a / np.linalg.norm(a)
    b = b / np.linalg.norm(b)
    ax = np.cross(a, b)
    s_ = np.linalg.norm(ax)
    c = float(np.dot(a, b))
    if s_ < 1e-8:
        return np.eye(3)
    ax /= s_
    K = np.array([[0, -ax[2], ax[1]], [ax[2], 0, -ax[0]], [-ax[1], ax[0], 0]])
    return np.eye(3) + s_ * K + (1 - c) * K @ K


def axis_angle(ax, ang):
    ax = np.asarray(ax, float) / np.linalg.norm(ax)
    K = np.array([[0, -ax[2], ax[1]], [ax[2], 0, -ax[0]], [-ax[1], ax[0], 0]])
    return np.eye(3) + math.sin(ang) * K + (1 - math.cos(ang)) * K @ K


def pose_arms(base, v):
    """Перевод из A-позы: руки опущены вдоль тела, локти чуть согнуты (линейный скиннинг по весам)."""
    v = v.copy()
    J = lambda n: joint_pos(base, v, n)
    segw = {}
    for bone, w in base.bw.items():
        sgm = bone_segment(bone)
        segw[sgm] = segw.get(sgm, 0) + w
    for side, sx in (("L", 1), ("R", -1)):
        sh = J(f"upperarm01.{side}____head")
        el = J(f"lowerarm01.{side}____head")
        wr = J(f"wrist.{side}____head")
        # MakeHuman: +X — левая сторона персонажа, +Z — вперёд
        target = np.array([0.16 * sx, -1.0, 0.06])
        R1 = rot_to(el - sh, target)
        el2 = sh + R1 @ (el - sh)
        wr2 = sh + R1 @ (wr - sh)
        # сгиб в локте вперёд ~14°
        R2 = axis_angle(np.array([1.0, 0, 0]), -0.24)
        W1 = segw[f"uarm_{side}"] + segw[f"farm_{side}"] + segw[f"hand_{side}"]
        W2 = segw[f"farm_{side}"] + segw[f"hand_{side}"]
        p1 = sh + (v - sh) @ R1.T                      # всё плечо
        p2 = el2 + (p1 - el2) @ R2.T                   # предплечье и кисть
        v = v + W1[:, None] * (p1 - v)
        v = v + W2[:, None] * (p2 - v)
    return v


# ------------------------------------------------------------------ геометрия
def quads_to_tris(faces):
    t = []
    for f in faces:
        if len(f) == 4:
            t.append([f[0], f[1], f[2]])
            t.append([f[0], f[2], f[3]])
        else:
            t.append(f[:3])
    return np.array(t, int)


def laplacian_smooth(pos, tris, iters, lam=0.5, fixed=None):
    n = len(pos)
    rows = np.concatenate([tris[:, 0], tris[:, 1], tris[:, 2], tris[:, 1], tris[:, 2], tris[:, 0]])
    cols = np.concatenate([tris[:, 1], tris[:, 2], tris[:, 0], tris[:, 0], tris[:, 1], tris[:, 2]])
    A = sparse.coo_matrix((np.ones(len(rows)), (rows, cols)), shape=(n, n)).tocsr()
    A.data[:] = 1
    deg = np.asarray(A.sum(axis=1)).ravel()
    deg[deg == 0] = 1
    p = pos.copy()
    for _ in range(iters):
        avg = (A @ p) / deg[:, None]
        newp = p + lam * (avg - p)
        if fixed is not None:
            newp[fixed] = p[fixed]
        p = newp
    return p


def uv_sphere(center, r, seg=24, ring=16):
    pts, tris = [], []
    for i in range(ring + 1):
        th = math.pi * i / ring
        for j in range(seg + 1):
            ph = 2 * math.pi * j / seg
            pts.append([r * math.sin(th) * math.cos(ph), r * math.cos(th), r * math.sin(th) * math.sin(ph)])
    for i in range(ring):
        for j in range(seg):
            a = i * (seg + 1) + j
            b = a + seg + 1
            tris += [[a, a + 1, b], [a + 1, b + 1, b]]
    p = np.array(pts) + center
    return p, np.array(tris)


# ------------------------------------------------------------------ персонаж
class Character:
    def __init__(self, base, spec):
        self.b = base
        self.spec = spec
        v = morph(base, **spec.get("body", {})) * SCALE
        allv = np.unique(np.array([i for f in base.body_faces for i in f]))
        # нормализация роста: 1.52..1.98 м
        hb = spec.get("body", {})
        want = (1.50 + 0.34 * hb.get("height", 0.5)) if hb.get("gender", 1) < 0.5 else (1.62 + 0.34 * hb.get("height", 0.5))
        cur = v[allv][:, 1].max() - v[allv][:, 1].min()
        v *= want / cur
        v = pose_arms(base, v)
        self.v = v
        J = lambda n: joint_pos(base, v, n)
        self.J = J
        self.ground = v[np.unique(np.array([i for f in base.body_faces for i in f]))][:, 1].min()
        v[:, 1] -= self.ground
        self.L = {
            "waist": J("spine04____head")[1],
            "hip": J("upperleg01.L____head")[1],
            "knee": J("lowerleg01.L____head")[1],
            "ankle": J("foot.L____head")[1],
            "neck": J("neck01____head")[1],
            "neck_top": J("head____head")[1],
            "eye": J("eye.L____head")[1],
            "eye_z": J("eye.L____head")[2],
            "head_c": J("head____head"),
            "head_top": v[:, 1].max(),
            "chest": J("spine02____head")[1],
            "shoulder": J("upperarm01.L____head")[1],
        }

    # -- регионы ---------------------------------------------------------
    def body_tris(self):
        return quads_to_tris(self.b.body_faces)


def face_of(tris, mask):
    """треугольники, все вершины которых в маске"""
    return tris[mask[tris].all(axis=1)]


OUTFITS = {}


def outfit(name):
    def deco(fn):
        OUTFITS[name] = fn
        return fn
    return deco


def build(base, spec, outdir):
    ch = Character(base, spec)
    v = ch.v
    b = base
    L = ch.L
    seg = b.seg
    nv = len(v)
    body_tris = ch.body_tris()
    used = np.zeros(nv, bool)
    used[body_tris.ravel()] = True
    nrm = smooth_normals(v, body_tris)

    # ---- материалы кожи
    skin = spec.get("skin", (0.80, 0.62, 0.52))
    mats = {}  # key -> dict(color, rough, metal)

    def mat(key, color, rough=0.6, metal=0.0, emissive=None):
        lin = tuple(float(c) ** 2.2 for c in color[:3])
        mats[key] = dict(color=lin + (1.0,), rough=rough, metal=metal, emissive=emissive)
        return key

    mat("skin", skin, 0.55)
    lip = np.array(skin) * np.array([0.88, 0.70, 0.70])
    mat("lips", lip, 0.4)
    hcb = np.array(spec.get("brow", spec.get("hair_color", (0.08, 0.06, 0.05))))
    mat("brow", hcb * 0.6 + np.array(skin) * 0.4, 0.9)

    vclass = np.array(["skin"] * nv, dtype=object)
    # губы: вершины с сильным весом костей рта
    oris = sum(b.bw[k] for k in b.bw if k.startswith("oris"))
    mc = ch.J("oris01____head") if "oris01____head" in b.joints else None
    lipm = (oris > 0.8)
    if mc is not None:
        lipm &= (np.abs(v[:, 0] - mc[0]) < 0.026) & (np.abs(v[:, 1] - mc[1]) < 0.012)
    vclass[lipm] = "lips"
    # брови: веса бровных мышц
    eL, eR = ch.J("eye.L____head"), ch.J("eye.R____head")
    for e in (eL, eR):
        dx = (v[:, 0] - e[0]) * np.sign(e[0] - ch.L["head_c"][0])  # наружу от центра лица
        t = np.clip((dx + 0.016) / 0.048, 0, 1)  # 0 у переносицы, 1 у виска
        yc = e[1] + 0.019 + 0.006 * np.sin(t * math.pi * 0.9) - 0.004 * t
        thick = 0.0042 * (1 - 0.45 * t)
        bm = (dx > -0.016) & (dx < 0.032) & (np.abs(v[:, 1] - yc) < thick) & (v[:, 2] > e[2] - 0.004) & \
            (seg == "head")
        vclass[bm] = "brow"

    # ---- одежда
    pieces = []  # list of dict(mask(vertex), off, smooth, cls(fn pos,nrm,idx)->key)
    extra = []  # дополнительные меши: dict(seg, pos, tris, key)
    fn = OUTFITS[spec.get("outfit", "suit")]
    fn(ch, spec, mat, pieces, extra)

    # причёска
    hair = spec.get("hair", "short")
    hc = spec.get("hair_color", (0.08, 0.06, 0.05))
    if hair != "bald":
        mat("hair", hc, 0.75)
        hy = L["eye"]
        hcz = L["head_c"][2]
        p = v
        front_z = L["eye_z"]
        is_head = seg == "head"
        # линия роста волос: плавная кривая (лоб — виски — за ушами — затылок)
        dz = front_z - p[:, 2]            # глубина от плоскости глаз назад
        line = hy + 0.05 - np.clip(dz - 0.03, 0, 0.09) * 0.75 - np.clip(dz - 0.10, 0, 1) * 0.6
        hm = is_head & (p[:, 1] > line) & (p[:, 1] > ch.L["neck_top"] - (0.01 if hair != "buzz" else -0.02))
        if hair in ("long", "medium"):
            ln = 0.22 if hair == "long" else 0.08
            hc2 = L["head_c"]
            backm = np.isin(seg, ["head", "torso"]) & (p[:, 2] < hc2[2] - 0.02) & \
                (p[:, 1] > L["shoulder"] - ln) & (np.abs(p[:, 0] - hc2[0]) < 0.075 + 0.25 * max(0, ln - 0.1))
            hm |= backm
        if hair == "receding":
            hm &= ~((p[:, 1] > hy + 0.045) & (p[:, 2] > hcz + 0.03))
        thick = {"buzz": 0.003, "short": 0.008, "medium": 0.013, "long": 0.015, "bun": 0.009, "slick": 0.006,
                 "receding": 0.006}[hair]
        pieces.append(dict(mask=hm, off=thick, smooth=10, cls=lambda P, N, I: "hair", seg_override=None,
                           hair=True))
        if hair == "bun":
            c = L["head_c"] + np.array([0, 0.07, -0.085])
            ps, ts = uv_sphere(c, 0.042, 16, 10)
            extra.append(dict(seg="head", pos=ps, tris=ts, key="hair"))

    # ---- сборка оболочек: тело под одеждой скрываем
    hidden = np.zeros(nv, bool)
    shells = []
    for pc in pieces:
        m = pc["mask"] & used
        tri = face_of(body_tris, m)
        if len(tri) == 0:
            continue
        ids = np.unique(tri)
        remap = -np.ones(nv, int)
        remap[ids] = np.arange(len(ids))
        st = remap[tri]
        sp = v[ids] + nrm[ids] * pc["off"]
        if pc.get("smooth"):
            # края оболочки фиксируем, чтобы не отлипали от тела
            edge_cnt = {}
            for t in st:
                for a, c in ((t[0], t[1]), (t[1], t[2]), (t[2], t[0])):
                    k = (min(a, c), max(a, c))
                    edge_cnt[k] = edge_cnt.get(k, 0) + 1
            border = np.zeros(len(ids), bool)
            for (a, c), n in edge_cnt.items():
                if n == 1:
                    border[a] = border[c] = True
            sp = laplacian_smooth(sp, st, pc["smooth"], 0.5, border)
            # не даём сгладиться внутрь тела
            d = ((sp - v[ids]) * nrm[ids]).sum(1)
            sp += nrm[ids] * np.maximum(0, pc["off"] * 0.6 - d)[:, None]
        keys = np.array([pc["cls"](sp[i], nrm[ids[i]], ids[i]) for i in range(len(ids))], dtype=object)
        shells.append(dict(ids=ids, pos=sp, tris=st, keys=keys, hair=pc.get("hair", False)))
        if not pc.get("hair"):
            hidden |= m
    # тело: скрываем треугольники, полностью закрытые одеждой (кроме волос)
    body_keep = body_tris[~hidden[body_tris].all(axis=1)]

    # ---- глаза
    eyes = []
    mat("sclera", (0.92, 0.90, 0.88), 0.15)
    mat("iris", spec.get("iris", (0.28, 0.18, 0.09)), 0.1)
    mat("pupil", (0.01, 0.01, 0.01), 0.05)
    for side in ("L", "R"):
        c = ch.J(f"eye.{side}____head")
        r = 0.0118
        ps, ts = uv_sphere(c, r, 24, 16)
        d = (ps - c) / r
        keys = np.where(d[:, 2] > 0.93, "pupil", np.where(d[:, 2] > 0.80, "iris", "sclera"))
        eyes.append(dict(seg="head", pos=ps, tris=ts, keys=keys))

    # ---- раскладка по сегментам и материалам
    pivots = {s: ch.J(PIVOT[s]) for s in SEG_NAMES}
    out = {s: {} for s in SEG_NAMES}  # seg -> key -> (pos list, tri list)

    def emit(segname, key, pos, tris):
        lst = out[segname].setdefault(key, [])
        lst.append((pos, tris))

    def split_by_segment(pos, tris, keys, vseg):
        # треугольник попадает во все сегменты своих вершин (перекрытие закрывает щели в суставах)
        for s in SEG_NAMES:
            tm = (vseg[tris] == s).any(axis=1)
            if not tm.any():
                continue
            st = tris[tm]
            # материал треугольника — по большинству вершин
            k0, k1, k2 = keys[st[:, 0]], keys[st[:, 1]], keys[st[:, 2]]
            tk = np.where(k1 == k2, k1, k0)
            for k in np.unique(tk):
                emit(s, k, pos, st[tk == k])

    split_by_segment(v, body_keep, vclass, seg)
    for sh in shells:
        split_by_segment(sh["pos"], sh["tris"], sh["keys"], seg[sh["ids"]])
    for e in eyes:
        emit("head", None, e["pos"], e["tris"])  # обрабатываем ниже
    os.makedirs(outdir, exist_ok=True)
    total_tris = 0
    rig = []
    for s in SEG_NAMES:
        prims = []
        pv = pivots[s]
        for key, chunks in out[s].items():
            if key is None:
                continue
            P, T = [], []
            base_i = 0
            for pos, tris in chunks:
                ids = np.unique(tris)
                remap = -np.ones(len(pos), int)
                remap[ids] = np.arange(len(ids))
                P.append(pos[ids])
                T.append(remap[tris] + base_i)
                base_i += len(ids)
            P = np.concatenate(P)
            T = np.concatenate(T)
            prims.append((key, P, T))
        if s == "head":
            for e in eyes:
                for k in ("sclera", "iris", "pupil"):
                    m = e["keys"] == k
                    tm = m[e["tris"]].any(axis=1)
                    prims.append((k, e["pos"], e["tris"][tm]))
        for ex in extra:
            if ex["seg"] == s:
                prims.append((ex["key"], ex["pos"], ex["tris"]))
        glprims = []
        for key, P, T in prims:
            ids = np.unique(T)
            remap = -np.ones(len(P), int)
            remap[ids] = np.arange(len(ids))
            P2 = P[ids]
            T2 = remap[T]
            Pl = to_engine(P2 - pv)
            N = smooth_normals(Pl, T2)
            m = mats[key]
            glprims.append(dict(pos=Pl, nrm=N, idx=T2.ravel(), color=m["color"], rough=m["rough"],
                                metal=m["metal"], emissive=m.get("emissive"), name=key,
                                double=key in ("hair",)))
            total_tris += len(T2)
        write_glb(os.path.join(outdir, s + ".glb"), glprims, s)
        par = PARENT[s]
        rel = pv - (pivots[par] if par else np.array([0, 0, 0]))
        rig.append((s, par, to_engine(rel[None])[0]))
    # rig.lua
    with open(os.path.join(outdir, "rig.lua"), "w") as f:
        f.write("-- сгенерировано tools/humans.py\nreturn {\n")
        f.write(f'  name = "{spec["name"]}",\n')
        f.write(f"  height = {L['head_top']:.4f},\n  eye = {L['eye']:.4f},\n")
        f.write("  segments = {\n")
        for s, par, rel in rig:
            f.write(f'    {{ "{s}", {("\"" + par + "\"") if par else "nil"}, {rel[0]:.4f}, {rel[1]:.4f}, {rel[2]:.4f} }},\n')
        f.write("  },\n}\n")
    return total_tris


def to_engine(p):
    """MakeHuman: +Z вперёд. Движок: персонаж смотрит в −Z. Поворот на 180° вокруг Y."""
    q = np.array(p, np.float64).copy()
    q[:, 0] *= -1
    q[:, 2] *= -1
    return q


def hair_curtain(ch, length, key):
    """Длинные волосы: изогнутая «занавесь» вдоль затылка и плеч."""
    hc = ch.L["head_c"]
    top = ch.L["eye"] + 0.05
    pts, tris = [], []
    cols, rows = 22, 14
    for i in range(rows + 1):
        t = i / rows
        y = top - t * (0.12 + length)
        rad = 0.098 + 0.03 * t
        for j in range(cols + 1):
            a = math.pi * (0.08 + 0.84 * j / cols)  # полукруг за головой
            x = math.cos(a) * rad
            z = hc[2] - math.sin(a) * rad * (0.95 + 0.25 * t) - 0.01
            pts.append([hc[0] + x, y, z])
    for i in range(rows):
        for j in range(cols):
            a = i * (cols + 1) + j
            b = a + cols + 1
            tris += [[a, b, a + 1], [a + 1, b, b + 1]]
    return dict(seg="head", pos=np.array(pts), tris=np.array(tris), key=key)


def skirt_mesh(ch, hem_y, flare, key, seg="hips"):
    """Юбка/подол платья: конус от талии до hem_y."""
    v = ch.v
    b = ch.b
    wy = ch.L["waist"] - 0.02
    band = (np.abs(v[:, 1] - wy) < 0.012) & np.isin(b.seg, ["hips", "torso"])
    c = v[band].mean(axis=0)
    rx = np.abs(v[band][:, 0] - c[0]).max() + 0.012
    rz = np.abs(v[band][:, 2] - c[2]).max() + 0.012
    hipy = ch.L["hip"] - 0.06
    hipmask = (np.abs(v[:, 1] - hipy) < 0.012) & np.isin(b.seg, ["hips", "thigh_L", "thigh_R"])
    hx = np.abs(v[hipmask][:, 0] - c[0]).max() + 0.025
    hz = np.abs(v[hipmask][:, 2] - c[2]).max() + 0.025
    pts, tris = [], []
    cols, rows = 48, 18
    for i in range(rows + 1):
        t = i / rows
        y = wy + (hem_y - wy) * t
        th = min(1, (wy - y) / max(1e-3, wy - hipy))
        sx = rx + (hx - rx) * th + flare * max(0, t - 0.25) ** 1.3
        sz = rz + (hz - rz) * th + flare * 0.9 * max(0, t - 0.25) ** 1.3
        for j in range(cols + 1):
            a = 2 * math.pi * j / cols
            wob = 1 + 0.025 * math.sin(a * 9) * t  # складки ткани
            pts.append([c[0] + math.cos(a) * sx * wob, y, c[2] + math.sin(a) * sz * wob])
    for i in range(rows):
        for j in range(cols):
            a = i * (cols + 1) + j
            bb = a + cols + 1
            tris += [[a, a + 1, bb], [a + 1, bb + 1, bb]]
    return dict(seg=seg, pos=np.array(pts), tris=np.array(tris), key=key)


# ------------------------------------------------------------------ наряды
def arm_cuff(ch, P, idx, wrist_gap=0.035):
    return ch.b.seg[idx] in ("farm_L", "farm_R")


def lapel_shirt_tie(ch, P, idx, open_y, tie=True):
    """Лацканы: V-образный вырез спереди, рубашка, галстук/бабочка."""
    c = ch.L["head_c"]
    x = P[0] - c[0]
    y = P[1]
    front = P[2] > c[2] - 0.02
    if not front or ch.b.seg[idx] != "torso" and ch.b.seg[idx] != "head":
        return None
    if y > open_y:
        w = 0.012 + (y - open_y) * 0.55
        if abs(x) < w:
            if tie == "bow" and y > ch.L["neck"] - 0.03 and abs(x) < 0.03:
                return "tie"
            if tie is True and abs(x) < 0.013 + (y - open_y) * 0.04:
                return "tie"
            return "shirt"
    return None


def suit_like(ch, spec, mat, pieces, extra, jacket_col, trouser_col, shirt_col, tie_col, tie=True,
              shoe_col=(0.02, 0.02, 0.02), open_frac=0.55, rough=0.75, sheen=0.0):
    L = ch.L
    seg = ch.b.seg
    v = ch.v
    mat("jacket", jacket_col, rough, sheen)
    mat("trousers", trouser_col, rough + 0.05)
    mat("shirt", shirt_col, 0.65)
    mat("tie", tie_col, 0.45)
    mat("shoes", shoe_col, 0.25, 0.0)
    open_y = L["waist"] + (L["neck"] - L["waist"]) * open_frac
    upper = np.isin(seg, ["torso", "uarm_L", "uarm_R", "farm_L", "farm_R"]) | \
        ((seg == "hips") & (v[:, 1] > L["hip"] - 0.03)) | \
        ((seg == "head") & (v[:, 1] < L["neck"] + 0.045) & (v[:, 2] < L["head_c"][2] + 0.04))

    def ucls(P, N, i):
        r = lapel_shirt_tie(ch, P, i, open_y, tie)
        if r:
            return r
        if seg[i] == "head":
            return "shirt"
        return "jacket"
    pieces.append(dict(mask=upper, off=0.011, smooth=8, cls=ucls))
    lower = np.isin(seg, ["hips", "thigh_L", "thigh_R", "shin_L", "shin_R"]) & (v[:, 1] > L["ankle"] + 0.01) & ~upper
    pieces.append(dict(mask=lower | ((seg == "hips") & (v[:, 1] <= L["hip"] - 0.03)), off=0.008, smooth=8,
                       cls=lambda P, N, i: "trousers"))
    feet = np.isin(seg, ["foot_L", "foot_R"]) | (np.isin(seg, ["shin_L", "shin_R"]) & (v[:, 1] <= L["ankle"] + 0.01))
    pieces.append(dict(mask=feet, off=0.007, smooth=10, cls=lambda P, N, i: "shoes"))


@outfit("tuxedo")
def _tux(ch, spec, mat, pieces, extra):
    suit_like(ch, spec, mat, pieces, extra, (0.015, 0.015, 0.018), (0.015, 0.015, 0.018), (0.92, 0.92, 0.9),
              (0.01, 0.01, 0.01), tie="bow", open_frac=0.45, rough=0.55)


@outfit("suit")
def _suit(ch, spec, mat, pieces, extra):
    c = spec.get("color", (0.08, 0.09, 0.12))
    suit_like(ch, spec, mat, pieces, extra, c, c, spec.get("shirt", (0.88, 0.89, 0.92)),
              spec.get("tie", (0.35, 0.04, 0.05)), tie=True)


@outfit("guard")
def _guard(ch, spec, mat, pieces, extra):
    c = spec.get("color", (0.03, 0.03, 0.035))
    suit_like(ch, spec, mat, pieces, extra, c, c, (0.85, 0.85, 0.87), (0.02, 0.02, 0.02), tie=True,
              open_frac=0.62)


@outfit("waiter")
def _waiter(ch, spec, mat, pieces, extra):
    suit_like(ch, spec, mat, pieces, extra, (0.93, 0.92, 0.88), (0.02, 0.02, 0.02), (0.95, 0.95, 0.95),
              (0.02, 0.02, 0.02), tie="bow", open_frac=0.5, rough=0.7)


@outfit("bartender")
def _bartender(ch, spec, mat, pieces, extra):
    # жилет поверх рубашки: «пиджак» без рукавов, рукава — рубашка
    L = ch.L
    seg = ch.b.seg
    v = ch.v
    suit_like(ch, spec, mat, pieces, extra, (0.06, 0.05, 0.05), (0.03, 0.03, 0.03), (0.9, 0.9, 0.9),
              (0.25, 0.03, 0.03), tie="bow", open_frac=0.42)
    up = pieces[0]
    old = up["cls"]
    up["cls"] = lambda P, N, i: "shirt" if seg[i] in ("uarm_L", "uarm_R", "farm_L", "farm_R") else old(P, N, i)


@outfit("tactical")
def _tactical(ch, spec, mat, pieces, extra):
    c = spec.get("color", (0.10, 0.11, 0.10))
    suit_like(ch, spec, mat, pieces, extra, c, (0.07, 0.075, 0.07), c, c, tie=False, open_frac=2.0, rough=0.9,
              shoe_col=(0.05, 0.04, 0.03))
    # бронежилет
    mat("vest", (0.04, 0.045, 0.04), 0.85)
    L = ch.L
    seg = ch.b.seg
    v = ch.v
    m = (seg == "torso") & (v[:, 1] < L["neck"] - 0.04) | ((seg == "hips") & (v[:, 1] > L["waist"] - 0.05))
    pieces.append(dict(mask=m, off=0.03, smooth=14, cls=lambda P, N, i: "vest", hair=True))


@outfit("worker")
def _worker(ch, spec, mat, pieces, extra):
    c = spec.get("color", (0.12, 0.2, 0.32))
    suit_like(ch, spec, mat, pieces, extra, c, c, c, c, tie=False, open_frac=2.0, rough=0.9,
              shoe_col=(0.12, 0.08, 0.05))


@outfit("medic")
def _medic(ch, spec, mat, pieces, extra):
    suit_like(ch, spec, mat, pieces, extra, (0.93, 0.94, 0.95), (0.2, 0.3, 0.35), (0.6, 0.75, 0.8),
              (0.2, 0.3, 0.4), tie=True, open_frac=0.5, rough=0.8, shoe_col=(0.9, 0.9, 0.9))
    extra.append(skirt_mesh(ch, ch.L["knee"] - 0.02, 0.06, "jacket"))


@outfit("casual")
def _casual(ch, spec, mat, pieces, extra):
    top = spec.get("color", (0.25, 0.1, 0.1))
    suit_like(ch, spec, mat, pieces, extra, top, spec.get("pants", (0.08, 0.12, 0.22)), top, top, tie=False,
              open_frac=2.0, rough=0.85, shoe_col=spec.get("shoes", (0.85, 0.85, 0.85)))


@outfit("leather")
def _leather(ch, spec, mat, pieces, extra):
    suit_like(ch, spec, mat, pieces, extra, (0.03, 0.025, 0.02), (0.05, 0.06, 0.08), (0.1, 0.1, 0.1),
              (0.1, 0.1, 0.1), tie=False, open_frac=0.55, rough=0.35, shoe_col=(0.02, 0.02, 0.02))


@outfit("gown")
def _gown(ch, spec, mat, pieces, extra):
    L = ch.L
    seg = ch.b.seg
    v = ch.v
    col = spec.get("color", (0.45, 0.02, 0.05))
    mat("dress", col, spec.get("rough", 0.45), spec.get("metal", 0.0))
    mat("shoes", (0.02, 0.02, 0.02), 0.2)
    neck = L["shoulder"] - 0.05 + spec.get("neckline", 0.0)
    top = ((seg == "torso") & (v[:, 1] < neck)) | (seg == "hips")
    if spec.get("sleeves"):
        top |= np.isin(seg, ["uarm_L", "uarm_R", "farm_L", "farm_R"])
    pieces.append(dict(mask=top, off=0.006, smooth=6, cls=lambda P, N, i: "dress"))
    hem = spec.get("hem", 0.02)
    extra.append(skirt_mesh(ch, hem, spec.get("flare", 0.16), "dress"))
    feet = np.isin(seg, ["foot_L", "foot_R"])
    pieces.append(dict(mask=feet, off=0.005, smooth=8, cls=lambda P, N, i: "shoes"))
    # ноги под длинным платьем не нужны — прячем их одеждой без геометрии
    if hem < L["ankle"] + 0.15:
        legs = np.isin(seg, ["thigh_L", "thigh_R", "shin_L", "shin_R"])
        pieces.append(dict(mask=legs, off=0.004, smooth=0, cls=lambda P, N, i: "dress"))


@outfit("cocktail")
def _cocktail(ch, spec, mat, pieces, extra):
    spec = dict(spec)
    spec.setdefault("hem", ch.L["knee"] + 0.02)
    spec.setdefault("flare", 0.05)
    _gown(ch, spec, mat, pieces, extra)


@outfit("maid")
def _maid(ch, spec, mat, pieces, extra):
    s = dict(spec)
    s.update(color=(0.03, 0.03, 0.04), hem=ch.L["knee"] - 0.04, flare=0.05, sleeves=True, neckline=0.12)
    _gown(ch, s, mat, pieces, extra)
    mat("apron", (0.93, 0.93, 0.92), 0.8)
    extra.append(skirt_mesh(ch, ch.L["knee"] + 0.02, 0.03, "apron"))
    ex = extra[-1]
    # только передняя половина фартука
    c = ex["pos"][:, 2].mean()
    keep = (ex["pos"][ex["tris"]][:, :, 2].mean(1) > c + 0.02)
    ex["tris"] = ex["tris"][keep]
    ex["pos"] = ex["pos"] + np.array([0, 0, 0.012])


# ------------------------------------------------------------------ каталог персонажей
SKIN = {
    "fair": (0.86, 0.68, 0.58), "light": (0.80, 0.60, 0.48), "olive": (0.68, 0.50, 0.36),
    "tan": (0.58, 0.40, 0.28), "brown": (0.42, 0.27, 0.18), "dark": (0.26, 0.16, 0.11),
}
HAIR = {
    "black": (0.02, 0.018, 0.016), "dark": (0.06, 0.04, 0.03), "brown": (0.16, 0.09, 0.05),
    "auburn": (0.30, 0.10, 0.05), "blond": (0.62, 0.48, 0.26), "grey": (0.45, 0.44, 0.42),
    "white": (0.78, 0.77, 0.75), "platinum": (0.85, 0.80, 0.68),
}


def M(name, outfit, skin="light", hair="short", hc="dark", g=1.0, age=0.5, mu=0.5, w=0.5, h=0.5,
      race=(0.15, 0.1, 0.75), **kw):
    s = dict(name=name, outfit=outfit, skin=SKIN[skin], hair=hair, hair_color=HAIR[hc],
             body=dict(gender=g, age=age, muscle=mu, weight=w, height=h, race=race))
    s.update(kw)
    return s


CAST = [
    # --- главные герои
    M("agent", "suit", "light", "buzz", "dark", 1.0, 0.56, 0.72, 0.42, 0.75, color=(0.05, 0.055, 0.07),
      tie=(0.5, 0.02, 0.03), iris=(0.35, 0.42, 0.48)),
    M("agent_tux", "tuxedo", "light", "buzz", "dark", 1.0, 0.56, 0.72, 0.42, 0.75, iris=(0.35, 0.42, 0.48)),
    M("handler", "suit", "fair", "bun", "auburn", 0.0, 0.62, 0.5, 0.45, 0.55, color=(0.18, 0.18, 0.2),
      tie=(0.18, 0.18, 0.2)),
    # --- цели
    M("valdenberg", "tuxedo", "fair", "receding", "grey", 1.0, 0.85, 0.4, 0.7, 0.55),
    M("dj_vortex", "leather", "tan", "medium", "black", 1.0, 0.52, 0.55, 0.35, 0.6, race=(0.3, 0.2, 0.5)),
    M("helios_ceo", "suit", "olive", "slick", "black", 1.0, 0.68, 0.45, 0.55, 0.6, color=(0.12, 0.13, 0.16),
      tie=(0.1, 0.2, 0.45), race=(0.05, 0.3, 0.65)),
    M("countess", "gown", "fair", "long", "platinum", 0.0, 0.6, 0.4, 0.4, 0.55, color=(0.06, 0.12, 0.35)),
    M("dr_kessler", "medic", "light", "receding", "white", 1.0, 0.8, 0.35, 0.5, 0.5),
    M("admiral", "suit", "brown", "buzz", "grey", 1.0, 0.75, 0.6, 0.6, 0.65, color=(0.08, 0.1, 0.18),
      race=(0.8, 0.05, 0.15)),
    # --- персонал и толпа
    M("guard_a", "guard", "light", "buzz", "dark", 1.0, 0.55, 0.8, 0.6, 0.7),
    M("guard_b", "guard", "brown", "buzz", "black", 1.0, 0.5, 0.85, 0.55, 0.75, race=(0.85, 0.05, 0.1)),
    M("guard_c", "guard", "olive", "short", "black", 1.0, 0.58, 0.7, 0.7, 0.6, race=(0.1, 0.4, 0.5)),
    M("merc_a", "tactical", "tan", "buzz", "brown", 1.0, 0.54, 0.85, 0.5, 0.65),
    M("merc_b", "tactical", "light", "short", "blond", 1.0, 0.5, 0.8, 0.45, 0.7),
    M("waiter_m", "waiter", "light", "slick", "brown", 1.0, 0.48, 0.45, 0.4, 0.55),
    M("waiter_f", "maid", "fair", "bun", "dark", 0.0, 0.47, 0.45, 0.4, 0.45),
    M("bartender", "bartender", "brown", "short", "black", 1.0, 0.5, 0.55, 0.45, 0.6, race=(0.7, 0.1, 0.2)),
    M("guest_m1", "tuxedo", "light", "short", "brown", 1.0, 0.65, 0.45, 0.55, 0.55),
    M("guest_m2", "suit", "olive", "slick", "black", 1.0, 0.6, 0.5, 0.65, 0.5, color=(0.25, 0.2, 0.15),
      tie=(0.6, 0.45, 0.1)),
    M("guest_m3", "tuxedo", "dark", "buzz", "black", 1.0, 0.58, 0.6, 0.5, 0.65, race=(0.9, 0.0, 0.1)),
    M("guest_m4", "suit", "fair", "receding", "grey", 1.0, 0.82, 0.35, 0.75, 0.45, color=(0.2, 0.22, 0.25)),
    M("guest_f1", "gown", "light", "long", "brown", 0.0, 0.55, 0.4, 0.4, 0.5, color=(0.5, 0.02, 0.06)),
    M("guest_f2", "gown", "brown", "bun", "black", 0.0, 0.52, 0.45, 0.45, 0.55, color=(0.85, 0.72, 0.35),
      metal=0.6, rough=0.3, race=(0.85, 0.05, 0.1)),
    M("guest_f3", "cocktail", "fair", "medium", "blond", 0.0, 0.5, 0.4, 0.35, 0.5, color=(0.02, 0.02, 0.025)),
    M("guest_f4", "gown", "olive", "long", "black", 0.0, 0.62, 0.4, 0.5, 0.45, color=(0.05, 0.3, 0.2),
      race=(0.05, 0.6, 0.35)),
    M("clubber_m1", "casual", "tan", "short", "dark", 1.0, 0.45, 0.6, 0.4, 0.6, color=(0.6, 0.6, 0.62)),
    M("clubber_m2", "leather", "light", "medium", "blond", 1.0, 0.44, 0.5, 0.35, 0.55),
    M("clubber_m3", "casual", "dark", "buzz", "black", 1.0, 0.46, 0.7, 0.45, 0.65, color=(0.05, 0.05, 0.06),
      pants=(0.03, 0.03, 0.04), race=(0.9, 0.0, 0.1)),
    M("clubber_f1", "cocktail", "light", "long", "black", 0.0, 0.44, 0.45, 0.35, 0.5, color=(0.75, 0.05, 0.4),
      metal=0.3, rough=0.3),
    M("clubber_f2", "cocktail", "brown", "medium", "auburn", 0.0, 0.45, 0.45, 0.4, 0.45, color=(0.85, 0.85, 0.9),
      metal=0.8, rough=0.25),
    M("clubber_f3", "cocktail", "fair", "bun", "platinum", 0.0, 0.43, 0.4, 0.35, 0.55, color=(0.1, 0.5, 0.9),
      metal=0.5, rough=0.3),
    M("office_m1", "suit", "light", "short", "brown", 1.0, 0.55, 0.4, 0.6, 0.5, color=(0.25, 0.27, 0.3),
      tie=(0.15, 0.25, 0.5)),
    M("office_m2", "suit", "olive", "receding", "dark", 1.0, 0.7, 0.35, 0.7, 0.45, color=(0.12, 0.1, 0.08),
      tie=(0.4, 0.1, 0.1), race=(0.1, 0.5, 0.4)),
    M("office_f1", "suit", "fair", "bun", "blond", 0.0, 0.5, 0.4, 0.4, 0.5, color=(0.15, 0.15, 0.17),
      tie=(0.9, 0.9, 0.92)),
    M("office_f2", "cocktail", "brown", "medium", "black", 0.0, 0.55, 0.4, 0.45, 0.5, color=(0.3, 0.32, 0.36),
      sleeves=True, neckline=0.1, race=(0.8, 0.05, 0.15)),
    M("janitor", "worker", "tan", "short", "grey", 1.0, 0.72, 0.5, 0.6, 0.45, color=(0.25, 0.3, 0.2)),
    M("dockworker", "worker", "light", "buzz", "brown", 1.0, 0.5, 0.8, 0.65, 0.6, color=(0.75, 0.35, 0.05)),
    M("mechanic", "worker", "brown", "short", "black", 1.0, 0.55, 0.7, 0.55, 0.55, color=(0.12, 0.2, 0.35),
      race=(0.6, 0.1, 0.3)),
    M("nurse", "maid", "light", "bun", "brown", 0.0, 0.5, 0.4, 0.4, 0.45),
    M("doctor", "medic", "olive", "short", "dark", 0.0, 0.55, 0.4, 0.4, 0.5, race=(0.05, 0.6, 0.35)),
    M("chef", "waiter", "light", "short", "dark", 1.0, 0.6, 0.5, 0.75, 0.5),
    M("musician", "tuxedo", "fair", "medium", "brown", 1.0, 0.5, 0.4, 0.35, 0.55),
]


def main():
    data, outroot = sys.argv[1], sys.argv[2]
    names = set(sys.argv[3:])
    base = Base(data)
    for spec in CAST:
        if names and spec["name"] not in names:
            continue
        n = build(base, spec, os.path.join(outroot, spec["name"]))
        print(f"{spec['name']}: {n} треугольников")


if __name__ == "__main__":
    main()
