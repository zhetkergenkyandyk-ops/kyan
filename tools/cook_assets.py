#!/usr/bin/env python3
"""Из кэша fetch_assets.py делает компактные ассеты игры.

    python3 tools/cook_assets.py <кэш> <путь к cook_model> <путь к cook_tree> game/assets

Модели → assets/models/*.dm, картинки → assets/tex/*, список материалов → assets/models/materials.txt.
Лёд и лава рисуются здесь же (для них нет файлов на Poly Haven).
"""
import os
import subprocess
import sys

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from fetch_assets import MODELS, PLANTS, TEXTURES, TREES  # noqa: E402


def save(img, path, size, quality=88):
    img = img.resize((size, size), Image.LANCZOS) if img.size != (size, size) else img
    if path.endswith(".png"):
        img.save(path, optimize=True)
    else:
        img.convert("RGB").save(path, quality=quality)


def cook_models(cache, tool, tree_tool, out):
    mdir, tdir = os.path.join(out, "models"), os.path.join(out, "tex")
    lines = []
    jobs = [(n, b, [tool, "{gltf}", "{out}", n, str(b), "1" if s else "0"]) for n, (_, b, s) in MODELS.items()]
    jobs += [(n, b, [tool, "{gltf}", "{out}", n, str(b), "1", "1"]) for n, (_, b) in PLANTS.items()]
    jobs += [(n, 9000, [tree_tool, "{gltf}", "{out}", n, os.path.join(tdir, n + "_cards_col.png"), str(cell), str(bark)])
             for n, (_, cell, bark) in TREES.items()]
    for name, budget, cmd in jobs:
        d = os.path.join(cache, "models", name)
        cmd = [c.replace("{gltf}", os.path.join(d, "model.gltf")).replace("{out}", os.path.join(mdir, name + ".dm")) for c in cmd]
        r = subprocess.run(cmd, capture_output=True, text=True, check=True)
        if name in TREES:
            lines.append("\t".join([name + "_cards", "1", name + "_cards_col.png", "-", "-", "1", "1", "1", "1"]))
            atlas = os.path.join(tdir, name + "_cards_col.png")
            Image.open(atlas).quantize(colors=255, method=Image.FASTOCTREE).save(atlas, optimize=True)
        for ln in r.stdout.splitlines():
            f = ln.split("\t")
            if f[0] == "TRIS":
                print(f"  {name}: вариантов {f[1]}, треугольников {f[2]}")
                continue
            _, key, mask, col, nrm, mr, cr, cg, cb, ca = f
            mask = int(mask)
            grass_mean = (96, 112, 46) if name.startswith("grass_") else None
            size = 1024 if budget >= 9000 and name not in TREES else 512
            colf = nrmf = ormf = "-"
            alpha_path = next((os.path.join(d, a) for a in ("alpha.png", "alpha.jpg") if os.path.exists(os.path.join(d, a))), None)
            if col != "-":
                img = Image.open(os.path.join(d, col)).convert("RGB")
                if mask and alpha_path:
                    a = Image.open(alpha_path).convert("L").resize(img.size, Image.LANCZOS)
                    rgba = img.convert("RGBA")
                    rgba.putalpha(a)
                    if grass_mean:   # сканы травы очень тёмные: приводим средний цвет к живой зелени, сохраняя оттенки
                        a4 = np.array(rgba).astype(float)
                        m = a4[..., 3] > 127
                        a4[..., :3] = np.clip(a4[..., :3] * (np.array(grass_mean) / np.maximum(a4[m][:, :3].mean(0), 1)), 0, 255)
                        rgba = Image.fromarray(a4.astype(np.uint8))
                    colf = key + "_col.png"
                    save(rgba, os.path.join(tdir, colf), size)
                else:
                    colf = key + "_col.jpg"
                    save(img, os.path.join(tdir, colf), size)
            if nrm != "-":
                nrmf = key + "_nrm.jpg"
                save(Image.open(os.path.join(d, nrm)).convert("RGB"), os.path.join(tdir, nrmf), size)
            if mr != "-":
                ormf = key + "_orm.jpg"
                img = np.array(Image.open(os.path.join(d, mr)).convert("RGB"))
                if "arm" not in mr:  # только шероховатость: AO = 1, металл = 0
                    g = img[..., 1]
                    img = np.stack([np.full_like(g, 255), g, np.zeros_like(g)], axis=-1)
                save(Image.fromarray(img), os.path.join(tdir, ormf), size // 2)
            lines.append("\t".join([key, str(mask), colf, nrmf, ormf, cr, cg, cb, ca]))
    with open(os.path.join(mdir, "materials.txt"), "w") as f:
        f.write("\n".join(lines) + "\n")


def cook_textures(cache, out):
    tdir = os.path.join(out, "tex")
    for name in TEXTURES:
        d = os.path.join(cache, "textures", name)
        save(Image.open(os.path.join(d, "col.jpg")).convert("RGB"), os.path.join(tdir, name + "_col.jpg"), 1024)
        save(Image.open(os.path.join(d, "nrm.jpg")).convert("RGB"), os.path.join(tdir, name + "_nrm.jpg"), 1024)
        orm = os.path.join(d, "orm.jpg")
        if os.path.exists(orm):
            img = Image.open(orm).convert("RGB")
        else:
            g = Image.open(os.path.join(d, "rough.jpg")).convert("L")
            img = Image.merge("RGB", (Image.new("L", g.size, 255), g, Image.new("L", g.size, 0)))
        save(img, os.path.join(tdir, name + "_orm.jpg"), 512)
    # крашеный металл построек: потёртости синего листа без его цвета
    g = np.asarray(Image.open(os.path.join(tdir, "metal_blue_col.jpg")).convert("RGB")).astype(float).mean(-1)
    g = np.clip(196 + (g - g.mean()) / g.std() * 13, 90, 245)
    Image.fromarray(np.stack([g, g * .995, g * .985], -1).astype("uint8")).save(os.path.join(tdir, "b_paint_col.jpg"), quality=88)
    for k in ("nrm", "orm"):
        Image.open(os.path.join(tdir, "metal_blue_" + k + ".jpg")).save(os.path.join(tdir, "b_paint_" + k + ".jpg"), quality=88)


def fbm(n, seed, octaves=6, base=4):
    """Бесшовный фрактальный шум n×n в диапазоне 0..1."""
    rng = np.random.default_rng(seed)
    out, amp, total = np.zeros((n, n)), 1.0, 0.0
    for o in range(octaves):
        f = base * 2 ** o
        g = rng.random((f, f))
        x = np.arange(n) * f / n
        i = x.astype(int)
        t = x - i
        t = t * t * (3 - 2 * t)
        a = g[np.ix_(i % f, i % f)]
        b = g[np.ix_(i % f, (i + 1) % f)]
        c = g[np.ix_((i + 1) % f, i % f)]
        dd = g[np.ix_((i + 1) % f, (i + 1) % f)]
        out += amp * ((a * (1 - t) + b * t) * (1 - t[:, None]) + (c * (1 - t) + dd * t) * t[:, None])
        total += amp
        amp *= 0.55
    return out / total


def normal_from_height(h, strength):
    dx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * strength
    dy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * strength
    n = np.stack([-dx, dy, np.ones_like(h)], axis=-1)
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    return Image.fromarray(((n * 0.5 + 0.5) * 255).astype(np.uint8))


def ramp(t, stops):
    xs = [s[0] for s in stops]
    return np.stack([np.interp(t, xs, [s[1][c] for s in stops]) for c in range(3)], axis=-1).astype(np.uint8)


def cook_procedural(out):
    tdir = os.path.join(out, "tex")
    n = 1024
    # лёд: голубые разводы и тонкие трещины
    a, b = fbm(n, 1), fbm(n, 2, base=6)
    cracks = np.clip(1 - np.abs(b - 0.5) * 38, 0, 1)
    col = ramp(a, [(0.25, (105, 148, 176)), (0.5, (160, 196, 214)), (0.75, (222, 236, 244))]).astype(float)
    col = col * (1 - cracks[..., None] * 0.35) + 250 * cracks[..., None] * 0.35
    Image.fromarray(col.astype(np.uint8)).save(os.path.join(tdir, "ice_col.jpg"), quality=88)
    normal_from_height(a * 0.6 + cracks * 0.12, 10).save(os.path.join(tdir, "ice_nrm.jpg"), quality=88)
    rough = (30 + a * 70).astype(np.uint8)
    Image.fromarray(np.stack([np.full_like(rough, 255), rough, np.zeros_like(rough)], -1)).resize((512, 512)).save(os.path.join(tdir, "ice_orm.jpg"), quality=88)
    # лава: тёмная корка, в трещинах — раскалённое
    a, b = fbm(n, 7, base=5), fbm(n, 8, base=9)
    glow = np.clip(1 - np.abs(a - 0.5) * 16, 0, 1) ** 1.6 + np.clip(0.36 - b, 0, 1) * 2.2
    glow = np.clip(glow, 0, 1)
    crust = ramp(b, [(0.3, (18, 15, 14)), (0.7, (58, 48, 44))])
    Image.fromarray(crust).save(os.path.join(tdir, "lava_col.jpg"), quality=88)
    Image.fromarray(ramp(glow, [(0.0, (0, 0, 0)), (0.35, (120, 12, 0)), (0.7, (255, 90, 5)), (1.0, (255, 225, 120))])).save(os.path.join(tdir, "lava_em.jpg"), quality=90)
    normal_from_height(b * 0.5 - glow * 0.3, 14).save(os.path.join(tdir, "lava_nrm.jpg"), quality=88)


def main():
    cache, tool, tree_tool, out = sys.argv[1], os.path.abspath(sys.argv[2]), os.path.abspath(sys.argv[3]), sys.argv[4]
    os.makedirs(os.path.join(out, "models"), exist_ok=True)
    os.makedirs(os.path.join(out, "tex"), exist_ok=True)
    cook_models(cache, tool, tree_tool, out)
    cook_textures(cache, out)
    cook_procedural(out)


if __name__ == "__main__":
    main()
