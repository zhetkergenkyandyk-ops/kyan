#!/usr/bin/env python3
"""python3 tools/birds/build.py <папка_проекта>/assets/birds [виды…] — собрать модели птиц (по одной на ядро)."""
import multiprocessing as mp
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from birdgen import Bird  # noqa: E402
from species import GAME_SPAN, HEROES, LOW, SPECIES  # noqa: E402


def one(a):
    k, out = a
    t = time.time()
    b = Bird(SPECIES[k], lo=k in LOW)
    p = os.path.join(out, k + ".glb")
    n = b.save(p, GAME_SPAN[k])
    return f"{k:14s} {n:6d} тр. {os.path.getsize(p) / 1e6:5.2f} МБ  размах {GAME_SPAN[k]:.2f} м  {time.time() - t:.1f} с"


if __name__ == "__main__":
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    ids = sys.argv[2:] or HEROES + LOW + ["argentavis"]
    with mp.Pool(min(4, len(ids))) as p:
        for r in p.imap(one, [(k, out) for k in ids]):
            print(r, flush=True)
