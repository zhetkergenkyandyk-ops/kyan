#!/usr/bin/env python3
"""python3 tools/export.py <Quanta.exe> <папка игры> <итоговый exe> — один файл «всё внутри»: игра дописывается в конец движка."""
import os
import shutil
import struct
import sys

exe, game, out = sys.argv[1:4]
files = sorted(os.path.relpath(os.path.join(d, f), game).replace(os.sep, "/") for d, _, fs in os.walk(game) for f in fs if "/.quanta" not in d.replace(os.sep, "/") and f not in ("autotest.lua",))
shutil.copyfile(exe, out)
with open(out, "r+b") as o:                                                                # комплект для экспорта в APK (tools/kit.py движка) игре не нужен
    o.seek(-24, 2); t = o.read(24)
    if t[16:] == b"QKITEND!": o.truncate(struct.unpack("<Q", t[:8])[0])
with open(out, "ab") as o:
    start = o.tell(); o.write(b"QPCK" + struct.pack("<I", len(files)))
    for r in files:
        b = open(os.path.join(game, r), "rb").read(); n = r.encode(); o.write(struct.pack("<I", len(n)) + n + struct.pack("<Q", len(b)) + b)
    o.write(struct.pack("<Q", start) + b"QPCKEND!")
print(f"{out}: {len(files)} файлов, {os.path.getsize(out) / 1e6:.0f} МБ")
