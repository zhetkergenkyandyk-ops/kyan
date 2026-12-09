#!/usr/bin/env python3
"""Скачивает CC0-ассеты Poly Haven (модели glTF и PBR-текстуры) в проект.
Использование:
  polyhaven_fetch.py model <id> <res> <dest_dir>
  polyhaven_fetch.py texture <id> <res> <dest_dir>
"""
import json, os, sys, urllib.request, hashlib

API = "https://api.polyhaven.com"

def get(url):
    req = urllib.request.Request(url, headers={"User-Agent": "shadow-protocol-asset-fetch/1.0"})
    with urllib.request.urlopen(req, timeout=120) as r:
        return r.read()

def save(url, path, md5=None):
    if os.path.exists(path) and md5:
        if hashlib.md5(open(path, "rb").read()).hexdigest() == md5:
            return
    os.makedirs(os.path.dirname(path), exist_ok=True)
    data = get(url)
    with open(path, "wb") as f:
        f.write(data)

def model(aid, res, dest):
    files = json.loads(get(f"{API}/files/{aid}"))
    g = files["gltf"].get(res) or files["gltf"]["1k"]
    g = g["gltf"]
    out = os.path.join(dest, aid)
    save(g["url"], os.path.join(out, aid + ".gltf"), g.get("md5"))
    for rel, info in g.get("include", {}).items():
        save(info["url"], os.path.join(out, rel), info.get("md5"))
    print("model", aid, "->", out)

def texture(aid, res, dest):
    files = json.loads(get(f"{API}/files/{aid}"))
    out = os.path.join(dest, aid)
    picks = {"Diffuse": "diff", "nor_gl": "nor", "arm": "arm"}
    for key, short in picks.items():
        if key not in files:
            continue
        r = files[key].get(res) or files[key].get("1k")
        f = r.get("jpg") or r.get("png")
        save(f["url"], os.path.join(out, f"{aid}_{short}.jpg"), f.get("md5"))
    print("texture", aid, "->", out)

if __name__ == "__main__":
    kind, aid, res, dest = sys.argv[1:5]
    {"model": model, "texture": texture}[kind](aid, res, dest)
