"""python3 -I tools/life/convert.py <папка с исходными glb> <куда> [имена…] — звери, лодки, постройки: чужие glb любого устройства → лёгкие модели для движка.

Что делает: ставит модель носом в −Z, ногами на землю, длиной 1 (звери) или в метрах (предметы); скелет расплющивает — каждая кость получает готовое
движение сама, без родителей; куски, которые двигались объектами, тоже становятся костями; лишние кости сливает; картинки уменьшает.
Движок отсекает анимированные модели по постоянной коробке ±0,6 м, поэтому звери записаны длиной 1 и растягиваются уже в игре."""
import io
import json
import os
import struct
import sys

import bpy
import numpy as np
from PIL import Image
from scipy.spatial import cKDTree

A = np.array
# имя: файл, куда смотрит нос (ось Blender), клипы {имя: (действие, кадр от, до, шаг)}, прочее
BEASTS = {
    "bighorn": dict(src="d02aca3", fwd="-x", clips={"walk": (None, 0, 30, 1), "idle": (None, 4, None, 0)}),
    "bear": dict(src="ce0d5eb", fwd="-y", clips={"idle": (None, 0, 192, 4)}, spike=.09),
    "fox": dict(src="4e37c30", fwd="-y", clips={"idle": (None, 250, 440, 5), "sleep": (None, 0, 100, 5)}),
    "moose": dict(src="5d274fc", fwd="-y", clips={"idle": (None, 0, 560, 6)}, tint=(.50, .56, .62)),
    "boar": dict(src="92abe05", fwd="-y", clips={"walk": (None, 0, 25, 1), "idle": (None, 13, None, 0)}, tint=(1.9, 1.7, 1.5)),
    "rabbit": dict(src="e721358", fwd="-y", clips={"walk": (None, 0, 10, 1), "idle": (None, 0, None, 0)}),
    "horse": dict(src="6b16309", fwd="-x", clips={"walk": (None, 0, 74, 2), "idle": (None, 0, None, 0)}),
    "horse2": dict(src="dbd3c65", fwd="-y", clips={"idle": (None, 0, 1600, 16)}, lim=70),
    "jaguar": dict(src="91c61c3", fwd="-y", clips={"idle": (None, 0, 90, 4)}, lim=110, spike=.09),
    "capybara": dict(src="95f171f", fwd="-y", clips={"idle": ("capybara_skeleton|idle", 0, 66, 3)}),
    "croc": dict(src="2b7c062", fwd="-y", clips={"idle": (None, 0, 120, 3)}),
    "dolphin": dict(src="b621ec8", fwd="-y", clips={"swim": (None, 0, 46, 2)}, sea=True, tint=(2., 2., 1.9)),
    "orca": dict(src="63b680d", fwd="-y", clips={"swim": (None, 0, 48, 2)}, sea=True),
    "whale": dict(src="bd64878", fwd="-x", clips={"swim": (None, 0, 220, 6)}, sea=True),
    "morpho": dict(src="ab9192b", fwd="-y", clips={"fly": (None, 0, 24, 1)}, sea=True, tex=256),
    "monarch": dict(src="9e17d57", fwd="-y", clips={"fly": (None, 0, 40, 2)}, sea=True, tex=512),
    "windpump": dict(src="747c168", fwd="-y", clips={"spin": (None, 0, 124, 2)}, rough=.9),
}
# имя: файл, нос, наибольший размер в метрах
THINGS = {
    "cabin": dict(src="459f2d5", fwd="-y", size=11.5),
    "campfire": dict(src="1f6834e", fwd="-y", size=4.4),
    "boat": dict(src="f4b38cc", fwd="-y", size=5.2, sea=.3),
    "boat2": dict(src="3e9093b", fwd="-y", size=7.0, sea=.3),
    "canoe": dict(src="45bd80f", fwd="-x", size=6.2, sea=.25),
    "longship": dict(src="01098ad", fwd="-y", size=17., sea=.12),
    "lighthouse": dict(src="dab9803", fwd="-y", size=36.),
    "tent": dict(src="3f624d5", fwd="-y", size=4.6),
    "balloon": dict(src="7dc8c30", fwd="-y", size=24., smooth=True, swap=(.72, .06, .03)),
    "balloon2": dict(src="7dc8c30", fwd="-y", size=24., smooth=True, swap=(.03, .20, .50)),
    "balloon3": dict(src="7dc8c30", fwd="-y", size=24., smooth=True, swap=(.90, .42, .03)),
    "tumbleweed": dict(src="747c168", fwd="-y", size=1.7, only="perekatipole", mid=True),
    "parrot": dict(src="12232_amazon", fwd="-x", size=1.5),            # файл владельца игры: сидит на ветке
}


def rd_images(path):
    if path.endswith(".obj"):
        base = dict(f=[1, 1, 1, 1], n=None, alpha="OPAQUE", two=True, rough=.7, mr=None, off=(0, 0), sc=(1, 1)); d = os.path.dirname(path)
        return {"wood": dict(base, im=Image.open(d + "/wood_diffuse.jpg")), "amazon": dict(base, im=Image.open(d + "/amazon_diffuse.jpg"))}
    d = open(path, "rb").read(); n = struct.unpack("<I", d[12:16])[0]; g = json.loads(d[20:20 + n]); b = d[28 + n:]

    def img(ti):
        t = g["textures"][ti]; s = t.get("source", (t.get("extensions") or {}).get("EXT_texture_webp", {}).get("source")); im = g["images"][s]; v = g["bufferViews"][im["bufferView"]]; o = v.get("byteOffset", 0)
        return Image.open(io.BytesIO(b[o:o + v["byteLength"]]))
    M = {}
    for i, m in enumerate(g.get("materials", [])):
        p = m.get("pbrMetallicRoughness", {}); sg = (m.get("extensions") or {}).get("KHR_materials_pbrSpecularGlossiness")
        bt, fc = (sg.get("diffuseTexture"), sg.get("diffuseFactor", [1, 1, 1, 1])) if sg else (p.get("baseColorTexture"), p.get("baseColorFactor", [1, 1, 1, 1]))
        tr = ((bt or {}).get("extensions") or {}).get("KHR_texture_transform", {})
        M.setdefault(m.get("name", f"m{i}"), dict(im=img(bt["index"]) if bt else None, f=fc, n=img(m["normalTexture"]["index"]) if "normalTexture" in m else None, alpha=m.get("alphaMode", "OPAQUE"), two=m.get("doubleSided", False), rough=1. if sg else p.get("roughnessFactor", 1.),
                     mr=img(p["metallicRoughnessTexture"]["index"]) if "metallicRoughnessTexture" in p and not sg else None, off=tr.get("offset", (0, 0)), sc=tr.get("scale", (1, 1))))
    return M


def quat(R):
    """Матрицы n×3×3 → кватернионы xyzw."""
    q = np.empty((len(R), 4)); t = np.trace(R, axis1=1, axis2=2)
    K = np.stack([R[:, 0, 0] - R[:, 1, 1] - R[:, 2, 2], R[:, 1, 1] - R[:, 0, 0] - R[:, 2, 2], R[:, 2, 2] - R[:, 0, 0] - R[:, 1, 1], t], 1); k = K.argmax(1)
    for i, (m, c) in enumerate(zip(R, k)):
        s = np.sqrt(max(1e-12, 1 + K[i, c])) * 2
        if c == 3:
            q[i] = ((m[2, 1] - m[1, 2]) / s, (m[0, 2] - m[2, 0]) / s, (m[1, 0] - m[0, 1]) / s, s / 4)
        elif c == 0:
            q[i] = (s / 4, (m[0, 1] + m[1, 0]) / s, (m[0, 2] + m[2, 0]) / s, (m[2, 1] - m[1, 2]) / s)
        elif c == 1:
            q[i] = ((m[0, 1] + m[1, 0]) / s, s / 4, (m[1, 2] + m[2, 1]) / s, (m[0, 2] - m[2, 0]) / s)
        else:
            q[i] = ((m[0, 2] + m[2, 0]) / s, (m[1, 2] + m[2, 1]) / s, s / 4, (m[1, 0] - m[0, 1]) / s)
    for i in range(1, len(q)):
        if q[i] @ q[i - 1] < 0:
            q[i] = -q[i]
    return q / np.linalg.norm(q, axis=1, keepdims=True)


def play(ac):
    for o in bpy.context.scene.objects:
        if o.type == "ARMATURE" and o.animation_data:
            for t in o.animation_data.nla_tracks:
                t.mute = True
            o.animation_data.action = ac
            if getattr(ac, "slots", None):
                o.animation_data.action_slot = next((q for q in ac.slots if q.identifier == "OB" + o.name), ac.slots[0])


def convert(name, d, src, out):
    f = next(os.path.join(src, q) for q in os.listdir(src) if q.startswith(d["src"]) and q.endswith((".glb", ".obj"))); T = rd_images(f)
    bpy.ops.wm.read_factory_settings(use_empty=True); bpy.ops.wm.obj_import(filepath=f, forward_axis='Y', up_axis='Z') if f.endswith('.obj') else bpy.ops.import_scene.gltf(filepath=f); sc = bpy.context.scene; beast = "clips" in d
    ob = [o for o in sc.objects if o.type == "MESH" and not o.name.startswith("Icosphere") and len(o.data.polygons)]
    acts = {}
    if beast:
        for k, (a, *_r) in d["clips"].items():
            acts[k] = next((q for q in bpy.data.actions if a and a in q.name), None)
        first = next(iter(d["clips"].values())); a0 = next(iter(acts.values()))
        if a0:
            play(a0)
        sc.frame_set(int(first[1]))
    # --- точки, нормали, развёртка, кости
    J, P_, N_, U_, W_, F_, base = [], [], [], [], [], [], 0      # J: (арматура, кость) или (объект, None)
    JI = {}
    mats = []
    for o in ob:
        m = o.data; M = A(o.matrix_world); nl = len(m.loops); m.calc_loop_triangles()
        v = np.empty(len(m.vertices) * 3); m.vertices.foreach_get("co", v)
        v = v.reshape(-1, 3) @ M[:3, :3].T + M[:3, 3]
        nr = np.empty(nl * 3); m.corner_normals.foreach_get("vector", nr); nr = nr.reshape(-1, 3) @ np.linalg.inv(M[:3, :3]); nr /= np.linalg.norm(nr, axis=1, keepdims=True) + 1e-9
        uv = np.zeros((nl, 2))
        if m.uv_layers:
            m.uv_layers[0].data.foreach_get("uv", q := np.empty(nl * 2)); uv = q.reshape(-1, 2).copy(); uv[:, 1] = 1 - uv[:, 1]
        li = np.empty(nl, int); m.loops.foreach_get("vertex_index", li); tl = np.empty(len(m.loop_triangles) * 3, int); m.loop_triangles.foreach_get("loops", tl); mi = np.empty(len(m.loop_triangles), int); m.loop_triangles.foreach_get("material_index", mi)
        w = np.zeros((len(v), 0)); ids = []
        arm = next((k.object for k in o.modifiers if k.type == "ARMATURE" and k.object), None)
        if beast and arm:
            gs = {g.index: g.name for g in o.vertex_groups}; w = np.zeros((len(v), len(gs)))
            for i, vt in enumerate(m.vertices):
                for g in vt.groups:
                    w[i, g.group] = g.weight
            for i in range(len(gs)):
                k = (arm.name, gs[i]); ids.append(JI.setdefault(k, len(JI)) if gs[i] in arm.data.bones else -1)
            for i, k in enumerate(ids):
                if k < 0:
                    w[:, i] = 0
        elif beast:
            w = np.ones((len(v), 1)); ids = [JI.setdefault((o.name, None), len(JI))]
        if beast and m.shape_keys:      # формы лица и тела: точка берётся из показанной позы и возвращается назад через кости
            e = o.evaluated_get(bpy.context.evaluated_depsgraph_get()); em = e.to_mesh(); q = np.empty(len(em.vertices) * 3); em.vertices.foreach_get("co", q); q = q.reshape(-1, 3) @ M[:3, :3].T + M[:3, 3]; e.to_mesh_clear(); aw = A(arm.matrix_world); B = np.zeros((len(gs), 4, 4))
            for i, g in gs.items():
                B[i] = aw @ A(arm.pose.bones[g].matrix) @ np.linalg.inv(A(arm.data.bones[g].matrix_local)) @ np.linalg.inv(aw)
            v = np.linalg.solve(np.einsum("vj,jab->vab", w / w.sum(1, keepdims=True), B), np.c_[q, np.ones(len(q))][..., None])[:, :3, 0]
        W_.append((w[li], ids)); P_.append(v[li]); N_.append(nr); U_.append(uv)
        tm = []
        for s in (o.material_slots or [None]):
            n = s.material.name if s and s.material else ""; n = n if n in T else n.rsplit(".", 1)[0]
            if n not in mats:
                mats.append(n)
            tm.append(mats.index(n))
        F_.append((tl.reshape(-1, 3) + base, A(tm)[np.clip(mi, 0, len(tm) - 1)])); base += nl
    P, N_, U_ = map(np.concatenate, (P_, N_, U_)); F = np.concatenate([f[0] for f in F_]); FM = np.concatenate([f[1] for f in F_]); nj = len(JI)
    W = np.zeros((len(P), max(nj, 1))); a = 0
    for w, ids in W_:
        for i, k in enumerate(ids):
            if k >= 0:
                W[a:a + len(w), k] += w[:, i]
        a += len(w)
    if "only" in d:       # один кусок: самый большой из одинаковых
        g = FM == mats.index(d["only"]); F, FM = F[g], FM[g]; c = P[F].mean(1); k = c[np.argmax(np.abs(c[:, 0]))]; r = np.ptp(P, axis=0).max() * .11
        for _ in range(8):
            k = c[np.linalg.norm(c - k, axis=1) < r].mean(0)
        g = np.linalg.norm(c - k, axis=1) < r; F, FM = F[g], FM[g]
    # --- движение костей: мир при кадре → относительно исходного кадра
    keys = list(JI); clips = {}
    if beast:
        obj = {k[0]: sc.objects[k[0]] for k in keys}; O0 = {n: np.linalg.inv(A(o.matrix_world)) for n, o in obj.items()}; rest = {k: np.linalg.inv(A(obj[k[0]].data.bones[k[1]].matrix_local)) if k[1] else np.eye(4) for k in keys}

        def snap(fr):
            sc.frame_set(int(fr), subframe=float(fr - int(fr))); ow = {n: A(o.matrix_world) for n, o in obj.items()}
            return np.stack([ow[k[0]] @ (A(obj[k[0]].pose.bones[k[1]].matrix) @ rest[k] if k[1] else np.eye(4)) @ O0[k[0]] for k in keys])
        for k, (an, f0, f1, st) in d["clips"].items():
            if acts[k]:
                play(acts[k])
            if f1 is None:         # стоит: одна поза с лёгким дыханием
                a_, b_ = snap(f0), snap(f0 + 1.2); w_ = .5 - .5 * np.cos(np.linspace(0, 2 * np.pi, 13)); clips[k] = (np.linspace(0, 3.2, 13), np.stack([a_ + (b_ - a_) * q for q in w_ * .5]))
            else:
                fr = np.arange(f0, f1 + .01, st); S = np.stack([snap(q) for q in fr]); nk = max(2, len(fr) // 6)
                e = np.clip((np.arange(len(fr)) - (len(fr) - 1 - nk)) / nk, 0, 1)[:, None, None, None]; S = S * (1 - e) + S[:1] * e     # конец плавно переходит в начало
                clips[k] = ((fr - f0) / 24., S)
        # куски, которые разлетаются (усы, шипы), и точки без костей
        s0 = next(iter(clips.values()))[1]; pw = W.sum(1)
        lost, good = np.where(pw < 1e-4)[0], np.where(pw >= 1e-4)[0]
        if len(lost):          # точки без костей держатся за ближайшую
            W[lost] = W[good[cKDTree(P[good]).query(P[lost])[1]]]
        W /= W.sum(1, keepdims=True)
        # лишние кости: оставить самые заметные
        use = np.where(W[np.unique(F)].sum(0) > 1e-3)[0]; W = W[:, use]; keys = [keys[i] for i in use]; clips = {k: (t, S[:, use]) for k, (t, S) in clips.items()}
        cen = (W.T @ P) / W.sum(0)[:, None]; alive = np.ones(len(keys), bool)
        pos = [(S[..., :3, :3] @ cen[None, :, :, None])[..., 0] + S[..., :3, 3] for _, S in clips.values()]; p0 = pos[0][0]; size = np.ptp(np.einsum("vj,jab,vb->va", W, s0[0][use][:, :3], np.c_[P, np.ones(len(P))])[np.unique(F)], axis=0).max()
        jump = np.max([np.abs(q - p0).max((0, 2)) for q in pos], 0); wild = jump > size * d.get("wild", .75)
        if wild.any():
            print("   оторвались:", [keys[i][1] for i in np.where(wild)[0]][:6]); bad = W[:, wild].sum(1) > .3; g = bad[F].any(1); F, FM = F[~g], FM[~g]; W[:, wild] = 0; e = np.where(W.sum(1) < 1e-4)[0]; g = np.where(W.sum(1) >= 1e-4)[0]; W[e] = W[g[cKDTree(P[g]).query(P[e])[1]]] if len(e) else W[e]; W /= W.sum(1, keepdims=True); alive &= ~wild
        lim = d.get("lim", 90)
        while alive.sum() > lim:
            s = np.where(alive, W.sum(0), 1e18); i = int(s.argmin()); q = np.where(alive, np.linalg.norm(cen - cen[i], axis=1), 1e18); q[i] = 1e18; j = int(q.argmin()); W[:, j] += W[:, i]; W[:, i] = 0; alive[i] = False
        use = np.where(alive)[0]; W = W[:, use]; keys = [keys[i] for i in use]; clips = {k: (t, S[:, use]) for k, (t, S) in clips.items()}
        if "spike" in d:       # треугольники, растянутые кривыми весами
            s0 = next(iter(clips.values()))[1]; t0 = s0[[0, len(s0) // 3, len(s0) // 2, -len(s0) // 4]]; Q = np.einsum("vj,fjab,vb->fva", W, t0[:, :, :3], np.c_[P, np.ones(len(P))]); E = np.linalg.norm(Q[:, F] - Q[:, np.roll(F, 1, 1)], axis=-1).max((0, 2))
            ok = E < np.ptp(np.percentile(Q[0], [5, 95], axis=0), axis=0).max() * d["spike"]; F, FM = F[ok], FM[ok]
    # --- в оси движка: нос в −Z, верх +Y
    R = {"-y": [[-1, 0, 0], [0, 0, 1], [0, 1, 0]], "+y": [[1, 0, 0], [0, 0, 1], [0, -1, 0]], "-x": [[0, 1, 0], [0, 0, 1], [1, 0, 0]], "+x": [[0, -1, 0], [0, 0, 1], [-1, 0, 0]]}[d["fwd"]]; R = A(R, float)
    ui = np.unique(F); Q = P[ui]
    if beast:          # размеры — по первой позе клипа
        S = next(iter(clips.values()))[1][0]; w = W[ui]; Q = np.einsum("vj,jab,vb->va", w, S[:, :3], np.c_[Q, np.ones(len(Q))])
    Q = Q @ R.T; lo, hi = np.percentile(Q, .3, 0), np.percentile(Q, 99.7, 0); s = 1 / max(hi[0] - lo[0], hi[2] - lo[2]) if beast else d["size"] / (hi - lo).max(); sea = d.get("sea")
    if name == "windpump":
        s = 1.7 / (hi[1] - lo[1])
    y0 = (lo[1] + hi[1]) / 2 - .5 / s * (sea is True) if sea is True else lo[1] + (hi[1] - lo[1]) * (sea or 0)
    if d.get("mid"):
        y0 = (lo[1] + hi[1]) / 2
    c = A([(lo[0] + hi[0]) / 2, y0, (lo[2] + hi[2]) / 2]); T4 = np.eye(4); T4[:3, :3] = R * s; T4[:3, 3] = -c * s; Ti = np.linalg.inv(T4)
    P = P @ (R * s).T - c * s; N_ = N_ @ R.T
    # --- лицевая сторона: у отражённых моделей порядок углов и нормали вывернуты
    if beast:
        S0 = T4 @ next(iter(clips.values()))[1][0] @ Ti; q = np.einsum("vj,jab->vab", W, S0[:, :3]); Q = np.einsum("vab,vb->va", q, np.c_[P, np.ones(len(P))]); NQ = np.einsum("vab,vb->va", q[..., :3], N_)
    else:
        Q, NQ = P, N_
    fn = np.cross(Q[F[:, 1]] - Q[F[:, 0]], Q[F[:, 2]] - Q[F[:, 0]]); vol = np.einsum("fa,fa->", fn, Q[F].mean(1) - Q[np.unique(F)].mean(0)); same = np.einsum("fa,fa->", fn, NQ[F].mean(1)); n0 = "="
    if beast and vol < 0:
        F = F[:, ::-1]; n0 = "грани перевёрнуты"; same = -same
    if same < 0:
        N_ = -N_; n0 += ", нормали перевёрнуты"
    # --- склейка одинаковых углов
    key = np.c_[np.round(P * 20000), np.round(N_ * 60), np.round(U_ * 8192)].astype(np.int64); used = np.unique(F); _, fi, inv = np.unique(key[used], axis=0, return_index=True, return_inverse=True); mp = np.zeros(len(P), int); mp[used] = inv.ravel(); pick = used[fi]; F = mp[F]
    P, N_, U_, W = P[pick], N_[pick], U_[pick], W[pick]
    if d.get("smooth"):
        _, g = np.unique(np.round(P, 3), axis=0, return_inverse=True); g = g.ravel(); q = np.zeros((g.max() + 1, 3)); np.add.at(q, g, N_); N_ = q[g]; N_ /= np.linalg.norm(N_, axis=1, keepdims=True) + 1e-9
    # --- запись
    blob, views, accs, ims, texs, M_, prims = bytearray(), [], [], [], [], [], []

    def buf(b, target=None):
        while len(blob) % 4:
            blob.append(0)
        v = {"buffer": 0, "byteOffset": len(blob), "byteLength": len(b)}; blob.extend(b); views.append({**v, "target": target} if target else v); return len(views) - 1

    def acc(a, ct, ty, target=None, mm=False):
        r = {"bufferView": buf(a.tobytes(), target), "componentType": ct, "count": len(a), "type": ty}
        if mm:
            r["min"], r["max"] = np.atleast_1d(a.min(0)).tolist(), np.atleast_1d(a.max(0)).tolist()
        accs.append(r); return len(accs) - 1

    def tex(im, size, alpha=False, q=86):
        im = im.convert("RGBA" if alpha else "RGB"); im.thumbnail((size, size), Image.LANCZOS); b = io.BytesIO(); im.save(b, "PNG" if alpha else "JPEG", **({"optimize": True} if alpha else {"quality": q}))
        ims.append({"bufferView": buf(b.getvalue()), "mimeType": "image/png" if alpha else "image/jpeg"}); texs.append({"source": len(ims) - 1, "sampler": 0}); return len(texs) - 1
    tint = A(d.get("tint", (1, 1, 1)), float); ts = d.get("tex", 1024)
    if beast and np.abs(tint - 1).max() > 0:                                    # осветление — прямо в картинке
        for n in mats:
            if T.get(n) and T[n]["im"]:
                T[n]["im"] = Image.fromarray((np.clip(A(T[n]["im"].convert("RGB")) / 255. * tint, 0, 1) * 255).astype("u1"))
    if nj and beast:
        o4 = np.argsort(-W, 1)[:, :4]; w4 = np.take_along_axis(W, o4, 1); w4 /= w4.sum(1, keepdims=True); o4[w4 <= 0] = 0
        if o4.shape[1] < 4:
            o4 = np.pad(o4, ((0, 0), (0, 4 - o4.shape[1]))); w4 = np.pad(w4, ((0, 0), (0, 4 - w4.shape[1])))
    for mi in np.unique(FM):
        t = T.get(mats[mi], dict(im=None, f=[.6, .6, .6, 1], n=None, alpha="OPAQUE", two=False, rough=1., mr=None, off=(0, 0), sc=(1, 1))); f3 = F[FM == mi]; u, inv = np.unique(f3, return_inverse=True); al = t["alpha"] != "OPAQUE" and t["im"] is not None and "A" in t["im"].getbands() and A(t["im"].getchannel("A").resize((64, 64))).min() < 200
        at = {"POSITION": acc(P[u].astype("<f4"), 5126, "VEC3", 34962, True), "NORMAL": acc(N_[u].astype("<f4"), 5126, "VEC3", 34962), "TEXCOORD_0": acc((U_[u] * t["sc"] + t["off"]).astype("<f4"), 5126, "VEC2", 34962)}
        if beast:
            at["JOINTS_0"] = acc(o4[u].astype("<u2"), 5123, "VEC4", 34962); at["WEIGHTS_0"] = acc(w4[u].astype("<f4"), 5126, "VEC4", 34962)
        if "swap" in d and t["f"][0] > .7 and t["f"][2] > .2 and t["f"][1] < .2:
            t = dict(t, f=[*d["swap"], 1])
        prims.append({"attributes": at, "indices": acc(inv.ravel().astype("<u4"), 5125, "SCALAR", 34963), "material": len(M_)})
        rough = float(np.clip(A(t["mr"].convert("RGB").resize((32, 32)))[..., 1].mean() / 255 * t["rough"] if t["mr"] else max(t["rough"], .55), .2, 1)); pb = {"metallicFactor": 0, "roughnessFactor": d.get("rough", rough), "baseColorFactor": [float(q) for q in t["f"]][:4]}
        if t["im"]:
            pb["baseColorTexture"] = {"index": tex(t["im"], ts, al)}
        m = {"name": mats[mi] or "m", "pbrMetallicRoughness": pb}
        if t["n"]:
            m["normalTexture"] = {"index": tex(t["n"], ts // 2, q=90)}
        if al:
            m.update(alphaMode="MASK", alphaCutoff=.45)
        if t["two"]:
            m["doubleSided"] = True
        M_.append(m)
    g = {"asset": {"version": "2.0", "generator": "quanta life"}, "scene": 0, "meshes": [{"primitives": prims}], "materials": M_, "samplers": [{"wrapS": 10497, "wrapT": 10497}]}
    if beast:
        nj = len(keys); cen = (W.T @ P) / (W.sum(0)[:, None] + 1e-9); nodes = [{"name": f"b{i}", "translation": cen[i].tolist()} for i in range(nj)]; ibm = np.tile(np.eye(4, dtype="<f4"), (nj, 1, 1)); ibm[:, 3, :3] = -cen
        nodes += [{"name": name, "mesh": 0, "skin": 0}, {"name": "root", "children": list(range(nj))}]; an = []
        for k, (t, S) in clips.items():
            S = T4 @ S @ Ti; C = np.tile(np.eye(4), (nj, 1, 1)); C[:, :3, 3] = cen; S = S @ C; ti = acc(t.astype("<f4"), 5126, "SCALAR", mm=True); ch, sm = [], []
            for j in range(nj):
                L = S[:, j, :3, :3]; sc_ = np.linalg.norm(L, axis=1); q = quat(L / np.maximum(sc_, 1e-6)[:, None, :])
                tr = [("rotation", q.astype("<f4"), "VEC4"), ("translation", S[:, j, :3, 3].astype("<f4"), "VEC3")]
                if np.abs(sc_ - 1).max() > .02:
                    tr.append(("scale", sc_.astype("<f4"), "VEC3"))
                for p, a, ty in tr:
                    sm.append({"input": ti, "output": acc(a, 5126, ty), "interpolation": "LINEAR"}); ch.append({"sampler": len(sm) - 1, "target": {"node": j, "path": p}})
            an.append({"name": k, "channels": ch, "samplers": sm})
        g.update(nodes=nodes, scenes=[{"nodes": [nj, nj + 1]}], skins=[{"joints": list(range(nj)), "skeleton": nj + 1, "inverseBindMatrices": acc(ibm.reshape(nj, 16), 5126, "MAT4")}], animations=an)
    else:
        g.update(nodes=[{"name": name, "mesh": 0}], scenes=[{"nodes": [0]}])
    if ims:
        g.update(images=ims, textures=texs)
    while len(blob) % 4:
        blob.append(0)
    g.update(bufferViews=views, accessors=accs, buffers=[{"byteLength": len(blob)}]); js = json.dumps(g, separators=(",", ":")).encode(); js += b" " * (-len(js) % 4); os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, name + ".glb"), "wb") as fh:
        fh.write(struct.pack("<4sII", b"glTF", 2, 28 + len(js) + len(blob)) + struct.pack("<I4s", len(js), b"JSON") + js + struct.pack("<I4s", len(blob), b"BIN\0") + blob)
    q = P.max(0) - P.min(0); print(f"{name:11s} {len(F):6d} тр. {len(keys) if beast else 0:3d} костей {(28 + len(js) + len(blob)) / 1e6:5.2f} МБ  {q.round(2)}  {n0}  {[m['name'][:14] for m in M_][:6]}", flush=True)


if __name__ == "__main__":
    src, out = sys.argv[1:3]; al = {**BEASTS, **THINGS}
    for n in sys.argv[3:] or al:
        try:
            convert(n, al[n], src, out)
        except Exception as e:
            import traceback; print("ОШИБКА", n, e, traceback.format_exc()[-500:], flush=True)
