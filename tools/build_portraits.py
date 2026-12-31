#!/usr/bin/env python3
"""python3 tools/build_portraits.py <двоичный файл quanta> <папка игры> — портреты птиц: снимок на чёрном и белом фоне → прозрачность."""
import json
import os
import shutil
import struct
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

import numpy as np
from PIL import Image
from scipy.ndimage import label

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "birds"))
from species import HEROES, SPECIES  # noqa: E402

exe, game = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
ids = sys.argv[3:] or HEROES
COLS, CELL = int(os.environ.get("COLS", 5)), 512


def one_wing(src, dst):
    """Копия модели без дальнего крыла и без кончика ближнего: на портрете они торчали бы из-за клюва и залезали к соседям."""
    b = open(src, "rb").read(); n = struct.unpack("<I", b[12:16])[0]; j = json.loads(b[20:20 + n]); ks = [i for i, x in enumerate(j["nodes"]) if x.get("name") in ("shR", "elL")]
    for k in ks:
        j["nodes"][k]["scale"] = [.01] * 3
    for a in j["animations"]:
        a["channels"] = [c for c in a["channels"] if not (c["target"].get("node") in ks and c["target"]["path"] == "scale")]
    s = json.dumps(j, separators=(",", ":")).encode(); s += b" " * (-len(s) % 4); rest = b[20 + n:]
    open(dst, "wb").write(struct.pack("<4sIIII", b"glTF", 2, 20 + len(s) + len(rest), len(s), 0x4E4F534A) + s + rest)


def sheet(group, bg):
    """Пять птиц в ряд за один снимок."""
    d = tempfile.mkdtemp(); os.symlink(game + "/assets", d + "/assets")
    t = ["[quanta_scene format=1]\n", '[node name="R" type="Node3D"]\n',
         f'[node name="E" type="WorldEnvironment" parent="."]\nbackground_mode = 1\nbackground_color = Color({bg},{bg},{bg},1)\nambient_light_source = 2\nambient_light_color = Color(0.62,0.72,0.86,1)\nambient_light_energy = 0.75\nssao_enabled = true\nglow_enabled = false\nvignette = 0.0\nchromatic_aberration = 0.0\ntonemap_mode = 2\ncontact_shadows = true\n',
         '[node name="S" type="DirectionalLight3D" parent="."]\nlight_energy = 3.4\nlight_color = Color(1,0.93,0.82,1)\nrotation = Vector3(-0.72, 0.75, 0)\n',
         '[node name="F" type="DirectionalLight3D" parent="."]\nlight_energy = 1.6\nlight_color = Color(0.7,0.85,1,1)\nrotation = Vector3(0.35, -2.5, 0)\nshadow_enabled = false\n']
    for i, b in enumerate(group):
        one_wing(f"{game}/assets/birds/{b}.glb", f"{d}/{b}.glb")
        sp = SPECIES[b]; k = 1 / sp["span"]
        body = (sp["body"][0] + sp["neck"][0] + sp["head"][0]) * k; big = max(body * .86, .36); s = .95 / big
        t.append(f'[node name="B{i}" type="Node3D" parent="."]\nposition = Vector3({(i - (len(group) - 1) / 2) * 1.0:.3f}, -0.02, 0)\nrotation = Vector3(0.10, 2.42, 0.0)\nscale = Vector3({s},{s},{s})\n')
        z = (sp["neck"][0] + sp["head"][0]) * k * .62 + sp["body"][0] * k * .16
        y = -(sp["neck"][0] * sp.get("neck_rise", .1)) * k * .6
        t.append(f'[node name="M" type="MeshInstance3D" parent="B{i}"]\nmesh = 9\nmesh_file = "res://{b}.glb"\nanimation = "dive"\nposition = Vector3(0,{y:.3f},{z:.3f})\n')
    n = len(group)
    t.append(f'[node name="C" type="Camera3D" parent="."]\ncurrent = true\nfov = 5.0\nnear = 1.0\nfar = 60\nposition = Vector3(0,0,{0.5 / np.tan(np.radians(2.5)):.3f})\n')
    open(d + "/main.tscn", "w").write("\n".join(t))
    open(d + "/project.quanta", "w").write(f'[application]\nconfig/name = "p"\nrun/main_scene = "res://main.tscn"\n[display]\nwindow/width = {CELL * n}\nwindow/height = {CELL}\ndebug/poly_counter = false\n[rendering]\nquality = 3\n')
    o = d + "/o.png"; subprocess.run(["timeout", "100", "xvfb-run", "-a", exe, "--run", d, "--shot", o, "--frames", "8"], capture_output=True, env=dict(os.environ, VK_ICD_FILENAMES="/usr/share/vulkan/icd.d/lvp_icd.json"))
    a = np.asarray(Image.open(o).convert("RGB")).astype(float); shutil.rmtree(d)
    return a


def crop(a):
    """Оставить только саму птицу (крылья соседей убрать) и подвинуть кадр к голове."""
    lab, n = label(a[..., 3] > 14); m = lab == np.argmax(np.bincount(lab[lab > 0])); a[..., 3] *= m
    y, x = np.where(m & (a[..., 3] > 60)); h, w = np.ptp(y), np.ptp(x); s = int(min(max(h * 1.22, w * .70), a.shape[1]))
    x0, y0 = x.min() - int(s * .05), (y.min() + y.max()) // 2 - s // 2; o = np.zeros((s, s, 4)); H, W = a.shape[:2]
    ya, xa = max(y0, 0), max(x0, 0); yb, xb = min(y0 + s, H), min(x0 + s, W); o[ya - y0:yb - y0, xa - x0:xb - x0] = a[ya:yb, xa:xb]
    return Image.fromarray(o.astype("u1"), "RGBA").resize((320, 320), Image.LANCZOS)


def one(g):
    b, w = sheet(g, 0), sheet(g, 1)
    lo, hi = np.median(b[:8]), np.median(w[:8]); al = np.clip(1 - (w - b).mean(-1) / max(hi - lo, 1), 0, 1); al = np.where(al < .04, 0, al)
    c = np.clip((b - lo * (1 - al[..., None])) / np.maximum(al[..., None], .05), 0, 255)
    os.makedirs(game + "/ui/birds", exist_ok=True)
    for i, k in enumerate(g):
        x = i * CELL; im = crop(np.dstack([c, al * 255])[:, x:x + CELL]); im.save(f"{game}/ui/birds/{k}.png", optimize=True)
    return g


solo = [i for i in ids if i in ("mute_swan", "peacock")]      # длинные шея и хвост задевают соседей
rest = [i for i in ids if i not in solo]
gs = [rest[i:i + COLS] for i in range(0, len(rest), COLS)] + [[i] for i in solo]
with ThreadPoolExecutor(3) as ex:
    for r in ex.map(one, gs):
        print(*r)
