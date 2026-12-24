"""Скачивает модели Poly Haven (CC0): python3 -I ph_get.py <папка> <разрешение> имя …"""
import sys, os, json, subprocess
from concurrent.futures import ThreadPoolExecutor
d, res = sys.argv[1:3]; UA = ['-A', 'Mozilla/5.0']
def get(u, p): os.makedirs(os.path.dirname(p), exist_ok=True); return 0 if os.path.exists(p) and os.path.getsize(p) else subprocess.run(['curl', '-sSf', '--retry', '3', '-m', '80', *UA, u, '-o', p]).returncode
def one(a):
    j = json.loads(subprocess.run(['curl', '-sS', '-m', '30', *UA, f'https://api.polyhaven.com/files/{a}'], capture_output=True).stdout)
    if 'gltf' not in j: return a, 'нет gltf', []
    g = j['gltf'].get(res) or j['gltf']['1k']; g = g['gltf']; L = [(g['url'], f'{d}/{a}/{a}.gltf')]
    for p, x in g['include'].items():
        q = os.path.normpath(p)
        if q.startswith('..') or os.path.isabs(q): continue
        L.append((x['url'], f'{d}/{a}/{q}'))
    return a, 'ok', L
with ThreadPoolExecutor(8) as ex:
    J = list(ex.map(one, sys.argv[3:])); print([x[:2] for x in J if x[1] != 'ok']); R = list(ex.map(lambda t: get(*t), [t for x in J for t in x[2]])); print(len(R), 'файлов, ошибок', sum(r != 0 for r in R))
