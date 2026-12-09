#!/usr/bin/env python3
"""Габариты моделей glTF (с учётом трансформаций узлов) -> game/assets/models/bounds.lua"""
import json, os, sys
import numpy as np

def mat_of(node):
    if "matrix" in node:
        return np.array(node["matrix"]).reshape(4, 4).T
    t = np.eye(4)
    if "scale" in node:
        t = t @ np.diag(list(node["scale"]) + [1])
    if "rotation" in node:
        x, y, z, w = node["rotation"]
        r = np.array([[1-2*(y*y+z*z), 2*(x*y-z*w), 2*(x*z+y*w)],
                      [2*(x*y+z*w), 1-2*(x*x+z*z), 2*(y*z-x*w)],
                      [2*(x*z-y*w), 2*(y*z+x*w), 1-2*(x*x+y*y)]])
        R = np.eye(4); R[:3, :3] = r
        t = R @ t
    if "translation" in node:
        T = np.eye(4); T[:3, 3] = node["translation"]
        t = T @ t
    return t

root = sys.argv[1]
out = ["-- габариты моделей: {min x,y,z, max x,y,z}", "return {"]
for d in sorted(os.listdir(root)):
    f = os.path.join(root, d, d + ".gltf")
    if not os.path.exists(f):
        continue
    g = json.load(open(f))
    lo = np.array([1e9] * 3); hi = -lo
    def walk(ni, M):
        global lo, hi
        n = g["nodes"][ni]
        M2 = M @ mat_of(n)
        if "mesh" in n:
            for p in g["meshes"][n["mesh"]]["primitives"]:
                a = g["accessors"][p["attributes"]["POSITION"]]
                mn, mx = np.array(a["min"]), np.array(a["max"])
                for cx in (mn[0], mx[0]):
                    for cy in (mn[1], mx[1]):
                        for cz in (mn[2], mx[2]):
                            v = M2 @ np.array([cx, cy, cz, 1])
                            lo = np.minimum(lo, v[:3]); hi = np.maximum(hi, v[:3])
        for c in n.get("children", []):
            walk(c, M2)
    for ni in g["scenes"][g.get("scene", 0)]["nodes"]:
        walk(ni, np.eye(4))
    out.append(f'  ["{d}"] = {{ {lo[0]:.3f}, {lo[1]:.3f}, {lo[2]:.3f}, {hi[0]:.3f}, {hi[1]:.3f}, {hi[2]:.3f} }},')
out.append("}")
open(os.path.join(root, "bounds.lua"), "w").write("\n".join(out) + "\n")
print(len(out) - 3, "моделей")
