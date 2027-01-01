#!/usr/bin/env python3
"""python3 tools/build_portraits.py <двоичный файл quanta> <папка игры> — портреты птиц: снимок на чёрном и белом фоне → прозрачность."""
import os
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "birds"))
from species import HEROES, SPECIES  # noqa: E402

exe, game = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
ids = sys.argv[3:] or HEROES
CELL, SIZE = int(os.environ.get("CELL", 640)), int(os.environ.get("SIZE", 320))
# как снимать: поворот, наклон, крен, сколько тела в кадре, сдвиг головы вверх; у кого голова большая или шея длинная — своё
POSE = dict(all=(2.62, .10, .20, 1.12, -.03), mute_swan=(2.25, .05, .12, 1.25, -.02), flamingo=(2.1, .05, .12, 1.2, -.02), red_crane=(2.2, .05, .12, 1.2, -.02), pelican=(2.3, .05, .15, 1.15, -.04), toco_toucan=(2.35, .05, .2, 1.15, -.04), hummingbird=(2.2, .0, .2, 1., -.06), kingfisher=(2.35, .05, .2, 1.05, -.05), puffin=(2.5, .05, .15, .78, -.17), barn_owl=(2.62, .1, .2, 1., -.03), snowy_owl=(2.62, .1, .2, 1., -.05), eagle_owl=(2.62, .1, .2, 1., -.05))


def shot(b, bg):
    """Птица в полёте вполоборота: голова и грудь крупно, крылья уходят за кадр."""
    d = tempfile.mkdtemp(); os.symlink(game + "/assets", d + "/assets"); yaw, pitch, roll, fill, up = POSE.get(b, POSE["all"]); sp = SPECIES[b]; k = 1 / sp["span"]
    hd, nk, bd = sp["head"][0] * k, sp["neck"][0] * k, sp["body"][0] * k; rise = sp["neck"][0] * sp.get("neck_rise", .1) * k
    s = fill / (hd * 1.25 + nk * .8 + bd * .62); z = bd * .34 + (nk + hd) * .45
    t = ["[quanta_scene format=1]\n", '[node name="R" type="Node3D"]\n',
         f'[node name="E" type="WorldEnvironment" parent="."]\nbackground_mode = 1\nbackground_color = Color({bg},{bg},{bg},1)\nambient_light_source = 2\nambient_light_color = Color(0.62,0.72,0.86,1)\nambient_light_energy = 0.8\nssao_enabled = true\nglow_enabled = false\nvignette = 0.0\nchromatic_aberration = 0.0\ntonemap_mode = 2\ncontact_shadows = true\n',
         '[node name="S" type="DirectionalLight3D" parent="."]\nlight_energy = 3.5\nlight_color = Color(1,0.92,0.80,1)\nrotation = Vector3(-0.62, -0.55, 0)\n',
         '[node name="F" type="DirectionalLight3D" parent="."]\nlight_energy = 1.8\nlight_color = Color(0.7,0.85,1,1)\nrotation = Vector3(-0.5, 2.6, 0)\nshadow_enabled = false\n',
         f'[node name="B" type="Node3D" parent="."]\nposition = Vector3(0, {up}, 0)\nrotation = Vector3({pitch}, {yaw}, {roll})\nscale = Vector3({s},{s},{s})\n',
         f'[node name="M" type="MeshInstance3D" parent="B"]\nmesh = 9\nmesh_file = "res://assets/birds/{b}.glb"\nanimation = "glide"\nposition = Vector3(0,{-rise * .5:.3f},{z:.3f})\n',
         f'[node name="C" type="Camera3D" parent="."]\ncurrent = true\nfov = 8.0\nnear = 1.0\nfar = 60\nposition = Vector3(0,0,{0.5 / np.tan(np.radians(4)):.3f})\n']
    open(d + "/main.tscn", "w").write("\n".join(t))
    open(d + "/project.quanta", "w").write(f'[application]\nconfig/name = "p"\nrun/main_scene = "res://main.tscn"\n[display]\nwindow/width = {CELL}\nwindow/height = {CELL}\ndebug/poly_counter = false\n[rendering]\nquality = 2\n')
    o = d + "/o.png"; subprocess.run(["timeout", "100", "xvfb-run", "-a", exe, "--run", d, "--shot", o, "--frames", "10"], capture_output=True, env=dict(os.environ, VK_ICD_FILENAMES="/usr/share/vulkan/icd.d/lvp_icd.json"))
    a = np.asarray(Image.open(o).convert("RGB")).astype(float); shutil.rmtree(d)
    return a


def one(k):
    b, w = shot(k, 0), shot(k, 1)
    lo, hi = np.median(b[:8]), np.median(w[-10:, : len(w) // 3]); al = np.clip(1 - (w - b).mean(-1) / max(hi - lo, 1), 0, 1); al = np.where(al < .05, 0, al)
    c = np.clip((b - lo * (1 - al[..., None])) / np.maximum(al[..., None], .05), 0, 255); n = len(al)
    e = np.minimum(np.arange(n), np.arange(n)[::-1]) / (n * .07); e = np.clip(e, 0, 1); e = e * e * (3 - 2 * e); al = al * e[None] * e[:, None]      # к краям тает: крылья не обрублены
    os.makedirs(game + "/ui/birds", exist_ok=True); Image.fromarray(np.dstack([c, al * 255]).astype("u1"), "RGBA").resize((SIZE, SIZE), Image.LANCZOS).save(f"{game}/ui/birds/{k}.png", optimize=True)
    return k


with ThreadPoolExecutor(3) as ex:
    print(*ex.map(one, ids))
