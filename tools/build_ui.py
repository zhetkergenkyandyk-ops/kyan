#!/usr/bin/env python3
"""python3 tools/build_ui.py <icons.json набора game-icons> <кэш fetch_assets> <папка игры> — значки способностей и предметов, дерево и листья для интерфейса."""
import io
import json
import math
import multiprocessing as mp
import os
import re
import sys

import cairosvg
import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter

EXTRA = {"heart": "hearts", "shield": "bordered-shield", "speed": "feathered-wing", "sword": "bird-claw", "skull": "vulture", "seed": "plant-seed", "nest": "nest-eggs", "tower": "crow-nest", "clock": "sands-of-time", "crown": "laurel-crown",
         "star": "star-swirl", "bolt": "lightning-tree", "eye": "all-seeing-eye", "gear": "cog", "map": "treasure-map", "bird": "hummingbird", "play": "feather", "ult": "sunrise", "stun": "knocked-out-stars", "silence": "silenced", "slow": "snowflake-1", "exit": "exit-door", "potion": "apple-seeds",
         "haste": "sprint", "double": "wolverine-claws", "regen": "healing", "lock": "padlock", "check": "check-mark", "egg": "big-egg", "claw": "claws", "mountain": "mountains", "leaf": "oak-leaf", "maple": "maple-leaf", "wave": "big-wave", "palm": "palm-tree", "cactus": "cactus", "pine": "pine-tree"}


def svg(d, name, size, col="#ffffff"):
    while name not in d["icons"]:
        name = d["aliases"][name]["parent"]
    b = d["icons"][name]["body"].replace("currentColor", col)
    s = f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 512 512" width="{size}" height="{size}">{b}</svg>'
    return Image.open(io.BytesIO(cairosvg.svg2png(bytestring=s.encode(), output_width=size, output_height=size))).convert("RGBA")


def rounded(w, h, r, ss=4):
    m = Image.new("L", (w * ss, h * ss)); ImageDraw.Draw(m).rounded_rectangle((0, 0, w * ss - 1, h * ss - 1), r * ss, fill=255)
    return m.resize((w, h), Image.LANCZOS)


def tile(cache, name, size, zoom=1.):
    im = Image.open(os.path.join(cache, "textures", name, "Diffuse.jpg")).convert("RGB")
    k = int(im.width / zoom); return im.crop((0, 0, k, k)).resize((size, size), Image.LANCZOS)


def grade(im, dark, light, k=1.):
    """Перекрасить фактуру между двумя цветами."""
    g = np.asarray(im.convert("L")).astype(float) / 255; g = (g - g.min()) / max(np.ptp(g), 1e-6); g = np.clip((g - .5) * k + .5, 0, 1)[..., None]
    return Image.fromarray((np.array(dark) * (1 - g) + np.array(light) * g).astype("u1"))


def icon(a):
    d, name, col, out, S, bark = a
    N = 160; c = np.array(col) * 255
    y, x = np.mgrid[0:N, 0:N] / N - .5
    r = np.hypot(x, y + .12)
    f = np.clip(1.15 - r * 1.35, .12, 1.)[..., None]
    n = np.asarray(bark.resize((N, N))).astype(float)[..., :1] / 255
    bg = (c * .62 * f + np.array([10, 16, 12]) * (1 - f)) * (.72 + .55 * n)
    im = Image.fromarray(np.clip(bg, 0, 255).astype("u1")).convert("RGBA")
    ic = svg(d, name, 112); al = ic.split()[3]
    pos = ((N - 112) // 2,) * 2
    full = Image.new("L", (N, N)); full.paste(al, pos)
    glow = full.filter(ImageFilter.GaussianBlur(9)); im = Image.composite(Image.new("RGBA", (N, N), tuple(int(v) for v in np.clip(c * 1.1 + 30, 0, 255)) + (255,)), im, glow.point(lambda v: int(v * .55)))
    sh = ImageChops.offset(full, 3, 4).filter(ImageFilter.GaussianBlur(3)); im = Image.composite(Image.new("RGBA", (N, N), (4, 8, 6, 255)), im, sh.point(lambda v: int(v * .75)))
    grad = np.linspace(0, 1, N)[:, None, None]; fc = np.array([255, 252, 238]) * (1 - grad) + (np.clip(c * .55 + 120, 0, 255)) * grad
    face = Image.fromarray(np.broadcast_to(fc, (N, N, 3)).astype("u1")).convert("RGBA"); im = Image.composite(face, im, full)
    im.putalpha(rounded(N, N, 20)); im.save(os.path.join(out, S + ".png"), optimize=True)
    return S


def main():
    src, cache, game = sys.argv[1:4]
    d = json.load(open(src)); out = os.path.join(game, "ui", "icons"); os.makedirs(out, exist_ok=True)
    bark = tile(cache, "bark_willow", 512, 2)
    jobs = []
    t = open(os.path.join(game, "scripts", "birds.lua")).read()
    for blk in re.split(r'\nbird\{', t)[1:]:
        col = [float(v) for v in re.search(r"color=Color\(([^)]*)\)", blk).group(1).split(",")]; bid = re.search(r'id="(\w+)"', blk).group(1)
        q, e = re.findall(r'icon="([^"]+)"', blk)
        jobs += [(d, q, col, out, bid + "_q", bark), (d, e, [col[0] * .75 + .12, col[1] * .75 + .16, col[2] * .75 + .10], out, bid + "_e", bark)]
    cc = {1: (.80, .32, .18), 2: (.42, .58, .30), 3: (.30, .62, .72), 4: (.62, .42, .78)}
    for i, c, n in re.findall(r'id="(\w+)",\s*cat=(\d).*?icon="([^"]+)"', open(os.path.join(game, "scripts", "items.lua")).read()):
        jobs.append((d, n, cc[int(c)], out, "item_" + i, bark))
    with mp.Pool(4) as p:
        print(len(p.map(icon, jobs, 4)), "значков")
    g = os.path.join(game, "ui", "glyph"); os.makedirs(g, exist_ok=True)
    for k, n in EXTRA.items():
        svg(d, n, 96).save(os.path.join(g, k + ".png"), optimize=True)
    u = os.path.join(game, "ui")
    # панель: тёмная кора в тонкой рамке, края тронуты мхом (для NinePatchRect)
    def panel(name, dark, light, edge, alpha, r=22, N=192, moss=True):
        b = grade(tile(cache, "bark_willow", N, 1.4), dark, light, 1.1).convert("RGBA")
        if moss:
            m = np.asarray(tile(cache, "rock_pitted_mossy", N, 1.2)).astype(float); y, x = np.mgrid[0:N, 0:N]
            e = np.minimum(np.minimum(x, N - 1 - x), np.minimum(y, N - 1 - y)); k = np.clip(1 - e / 17, 0, 1) ** 1.5 * (.35 + .75 * (np.asarray(tile(cache, "forrest_ground_01", N, 3).convert("L")) / 255.))
            a = np.asarray(b).astype(float); a[..., :3] = a[..., :3] * (1 - k[..., None]) + m * np.array([.55, .72, .38]) * k[..., None]; b = Image.fromarray(np.clip(a, 0, 255).astype("u1"), "RGBA")
        ln = Image.new("L", (N * 4, N * 4)); ImageDraw.Draw(ln).rounded_rectangle((3, 3, N * 4 - 4, N * 4 - 4), r * 4, outline=255, width=7); ln = ln.resize((N, N), Image.LANCZOS)
        b = Image.composite(Image.new("RGBA", (N, N), edge + (255,)), b, ln.point(lambda v: int(v * .8)))
        b.putalpha(rounded(N, N, r).point(lambda v: int(v * alpha))); b.save(os.path.join(u, name + ".png"), optimize=True)
    panel("panel", (14, 22, 16), (38, 50, 34), (122, 140, 82), .90)
    panel("panel_light", (30, 42, 28), (66, 82, 52), (190, 180, 110), .94)
    panel("panel_green", (34, 62, 18), (104, 150, 44), (206, 232, 120), .98)
    panel("panel_hot", (96, 34, 14), (168, 70, 30), (255, 190, 110), .95)
    panel("wood", (44, 30, 18), (110, 78, 46), (214, 176, 104), .97)
    panel("slot", (8, 13, 10), (24, 32, 23), (92, 106, 66), .88, 14, 96, False)
    # мягкие спрайты
    def rad(N, f):
        y, x = np.mgrid[0:N, 0:N]; return f(np.hypot(x - (N - 1) / 2, y - (N - 1) / 2) / (N / 2))
    def white(a, name):
        a = np.clip(a, 0, 1); Image.fromarray(np.dstack([np.full(a.shape + (3,), 255), a * 255]).astype("u1"), "RGBA").save(os.path.join(u, name + ".png"), optimize=True)
    white(rad(128, lambda r: np.clip(1 - r, 0, 1) ** 2), "glow")
    white(rad(128, lambda r: np.clip(1 - np.abs(r - .86) / .05, 0, 1)), "ring")
    white(rad(64, lambda r: np.clip((.94 - r) * 14, 0, 1)), "dot")
    y, x = np.mgrid[0:256, 0:512]; e = np.hypot((x - 255.5) / 256, (y - 127.5) / 128); white(st(e, .62, 1.18), "vignette")
    f = np.linspace(1, 0, 256) ** 1.3; f[0] = 0; white(np.tile(f[:, None], (1, 16)), "fade_d")                    # первый ряд пустой: текстура повторяется по краю
    # перо-прицел: четыре тонких штриха и точка
    N = 96; im = Image.new("L", (N * 4, N * 4)); dr = ImageDraw.Draw(im); c = N * 2
    for k in range(4):
        an = k * math.pi / 2 + math.pi / 4; dx, dy = math.cos(an), math.sin(an); p, q = 50, 104
        nx, ny = -dy * 7, dx * 7; dr.polygon([(c + dx * p, c + dy * p), (c + dx * 84 + nx, c + dy * 84 + ny), (c + dx * q, c + dy * q), (c + dx * 84 - nx, c + dy * 84 - ny)], fill=255)
    dr.ellipse((c - 9, c - 9, c + 9, c + 9), fill=255); im = im.resize((N, N), Image.LANCZOS); o = Image.new("RGBA", (N, N), (255, 255, 255, 0)); o.putalpha(im); o.save(os.path.join(u, "cross.png"), optimize=True)
    # стрелка миникарты
    im = Image.new("L", (256, 256)); ImageDraw.Draw(im).polygon([(128, 14), (212, 226), (128, 176), (44, 226)], fill=255); im = im.resize((64, 64), Image.LANCZOS); o = Image.new("RGBA", (64, 64), (255, 255, 255, 0)); o.putalpha(im); o.save(os.path.join(u, "arrow.png"), optimize=True)
    # частицы: перо и лист
    for n, k in (("feather", "p_feather"), ("oak-leaf", "p_leaf"), ("snowflake-1", "p_snow")):
        svg(d, n, 64).save(os.path.join(u, k + ".png"), optimize=True)


def st(x, a, b):
    t = np.clip((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t)


if __name__ == "__main__":
    main()
