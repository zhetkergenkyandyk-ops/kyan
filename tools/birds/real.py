#!/usr/bin/env python3
"""python3 tools/birds/real.py <папка с npz> <папка_проекта>/assets/birds [виды…] — собрать птиц из настоящих моделей (по одной на ядро)."""
import multiprocessing as mp
import os
import sys
import time

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from models import B_, SRC  # noqa: E402
from realbird import Base, Merged, build  # noqa: E402
from species import SPECIES  # noqa: E402


def one(a):
    k, src, out = a; t = time.time(); o = B_[k]
    try:
        f = lambda n: os.path.join(src, n + ".npz"); r = o.get("size", 2048); b = Base(f(o["base"]), SRC[o["base"]], res=1024 if o.get("wings") else r)
        if o.get("wings"):
            a = Base(f(o["wings"]), SRC[o["wings"]], res=1024); b = Merged(a, b, np.load(f(o["wings"])), np.load(f(o["base"])), res=r, **o["join"])
        p = os.path.join(out, k + ".glb"); n = build(b, {**SPECIES[k], **o.get("spec", {})}, o, p)
        return f"{k:14s} {n:6d} тр. {os.path.getsize(p) / 1e6:5.2f} МБ  {time.time() - t:.1f} с"
    except Exception:
        import traceback
        return f"{k}: ОШИБКА\n{traceback.format_exc()[-900:]}"


if __name__ == "__main__":
    src, out, ids = sys.argv[1], sys.argv[2], sys.argv[3:] or list(B_); os.makedirs(out, exist_ok=True)
    with mp.Pool(min(4, len(ids))) as p:
        for r in p.imap_unordered(one, [(k, src, out) for k in ids]):
            print(r, flush=True)
