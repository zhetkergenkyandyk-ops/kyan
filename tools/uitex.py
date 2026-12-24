"""Текстуры интерфейса. python3 uitex.py <папка ui>"""
import sys, os
import numpy as np
from PIL import Image, ImageFilter
from mh import fbm, ss
d = sys.argv[1]; os.makedirs(d, exist_ok=True); W, H = 960, 540
y, x = np.mgrid[0:H, 0:W]; u, v = x / W * 2 - 1, y / H * 2 - 1; P = np.stack([x / 60., y / 60., x * 0], -1); n = fbm(P, 5); n2 = fbm(P * 3 + 9, 4)
r = np.sqrt((u * .92) ** 2 + v ** 2); a = ss(.72, 1.15, r + (n - .5) * .8); spots = ss(.66, .70, n2) * ss(.45, 1.0, r); a = np.clip(a + spots * .8, 0, 1); c = np.stack([.30 * (.5 + n), .012 + 0 * n, .012 + 0 * n], -1)
Image.fromarray((np.concatenate([np.clip(c, 0, 1), a[..., None]], -1) * 255).astype(np.uint8), 'RGBA').save(f'{d}/blood.png')
a = ss(.55, 1.35, r); Image.fromarray((np.stack([0 * a, 0 * a, .02 + 0 * a, a], -1) * 255).astype(np.uint8), 'RGBA').save(f'{d}/vign.png')
ln = (y % 3 == 0) * .30; g = np.random.default_rng(1); band = ss(.10, 0, np.abs(v - .62)) * (g.random((H, 1)) > .4) * .22; ns = g.random((H, W)) * .10; a = np.clip(ln + band + ns, 0, 1); col = (band + ns * .5) / np.maximum(a, 1e-3); Image.fromarray((np.stack([col, col, col * 1.05, a], -1).clip(0, 1) * 255).astype(np.uint8), 'RGBA').save(f'{d}/scan.png')


# ---- значки оружия: силуэты настоящих моделей; звёзды; рамка видоискателя ----
import json, struct
from PIL import ImageDraw
def tris(p):
    b = open(p, 'rb').read(); n = struct.unpack('<I', b[12:16])[0]; j = json.loads(b[20:20 + n]); o = 28 + n; out = []
    def acc(i): a = j['accessors'][i]; v = j['bufferViews'][a['bufferView']]; c = {'SCALAR': 1, 'VEC3': 3}[a['type']]; t = {5126: '<f4', 5125: '<u4', 5123: '<u2'}[a['componentType']]; return np.frombuffer(b, t, a['count'] * c, o + v.get('byteOffset', 0) + a.get('byteOffset', 0)).reshape(-1, c)
    for m in j['meshes']:
        for q in m['primitives']: V = acc(q['attributes']['POSITION']); out.append(V[acc(q['indices']).ravel()].reshape(-1, 3, 3))
    return np.concatenate(out)
def icon(src, dst, w, h, rot, ax=(2, 1)):
    T = tris(src); P = T[:, :, list(ax)].astype(float); c, s = np.cos(np.radians(rot)), np.sin(np.radians(rot)); P = P @ np.array([[c, s], [-s, c]]); lo, hi = P.reshape(-1, 2).min(0), P.reshape(-1, 2).max(0); k = min((w * 4 - 24) / (hi[0] - lo[0]), (h * 4 - 24) / (hi[1] - lo[1])); im = Image.new('L', (w * 4, h * 4)); g = ImageDraw.Draw(im); m = (lo + hi) / 2
    nz = np.cross(T[:, 1] - T[:, 0], T[:, 2] - T[:, 0]); nz = nz / np.maximum(np.linalg.norm(nz, axis=1, keepdims=True), 1e-12); a3 = ({0, 1, 2} - set(ax)).pop(); order = np.argsort(T[:, :, a3].mean(1))
    for i in order: q = (P[i] - m) * k * [1, -1] + [w * 2, h * 2]; g.polygon([tuple(p) for p in q], fill=int(150 + 105 * abs(nz[i, a3])))
    a = np.asarray(im.resize((w, h), Image.LANCZOS)).astype(float); A = np.asarray(im.point(lambda v: 255 if v else 0).resize((w, h), Image.LANCZOS)); Image.fromarray(np.stack([np.where(A > 0, np.minimum(a * 255 / np.maximum(A, 1), 255), 255)] * 3 + [A], -1).astype(np.uint8), 'RGBA').save(dst)
PR = os.path.join(d, '..', 'props')
for n, f, r, ax in (('knife', 'w_knife', 90, (2, 1)), ('pipe', 'w_pipe', 90, (2, 1)), ('axe', 'w_axe', 90, (2, 1)), ('pistol', 'w_pistol', 0, (2, 1))): icon(f'{PR}/{f}.glb', f'{d}/i_{n}.png', 192, 72, r, ax)
icon(f'{PR}/w_bottle.glb', f'{d}/i_bottle.png', 32, 48, 0)
def mono(im, w, h, f): A = np.asarray(im.resize((w, h), Image.LANCZOS)); Image.fromarray(np.stack([A * 0 + 255] * 3 + [A], -1), 'RGBA').save(f)
im = Image.new('L', (128, 192)); g = ImageDraw.Draw(im); g.rounded_rectangle((22, 62, 106, 180), 12, fill=255); g.rounded_rectangle((14, 14, 114, 50), 8, fill=255); g.rectangle((36, 96, 92, 146), fill=0); g.rectangle((58, 102, 70, 140), fill=255); g.rectangle((45, 115, 83, 127), fill=255); mono(im, 32, 48, f'{d}/i_pills.png')
im = Image.new('L', (768, 288)); g = ImageDraw.Draw(im); [g.ellipse((250 + i * 16, 50 + i * 9, 530 - i * 10, 240 - i * 7), outline=255, width=13) for i in range(4)]; g.line((120, 90, 300, 215), fill=255, width=13); g.line((480, 215, 660, 90), fill=255, width=13); g.line((96, 130, 146, 50), fill=255, width=30); g.line((634, 50, 684, 130), fill=255, width=30); mono(im, 192, 72, f'{d}/i_cable.png')
im = Image.new('L', (768, 288)); g = ImageDraw.Draw(im); [g.rounded_rectangle((250 + i * 62, 60 + abs(i - 1.3) * 8, 306 + i * 62, 170), 22, fill=255) for i in range(4)]; g.rounded_rectangle((250, 150, 492, 250), 40, fill=255); g.line((262, 176, 420, 190), fill=0, width=9); g.rounded_rectangle((236, 164, 400, 214), 24, fill=255); mono(im, 192, 72, f'{d}/i_fists.png')
im = Image.new('L', (256, 256)); a = np.arange(10) * np.pi / 5 - np.pi / 2; r = np.where(np.arange(10) % 2, 48, 120); ImageDraw.Draw(im).polygon([(128 + np.cos(t) * q, 134 + np.sin(t) * q) for t, q in zip(a, r)], fill=255); A = np.asarray(im.resize((64, 64), Image.LANCZOS)); Image.fromarray(np.stack([A * 0 + 255] * 3 + [A], -1), 'RGBA').save(f'{d}/star.png')
im = Image.new('RGBA', (1920, 1080)); g = ImageDraw.Draw(im); L, M = 90, 24
for sx in (0, 1):
    for sy in (0, 1): x0, y0 = (M, 1919 - M)[sx], (M, 1079 - M)[sy]; g.line((x0, y0, x0 + L * (1 - 2 * sx), y0), fill=(255, 255, 255, 170), width=3); g.line((x0, y0, x0, y0 + L * (1 - 2 * sy) * .7), fill=(255, 255, 255, 170), width=3)
im.save(f'{d}/frame.png')
im = Image.new('L', (128, 128)); ImageDraw.Draw(im).ellipse((14, 14, 114, 114), fill=255); A = np.asarray(im.resize((32, 32), Image.LANCZOS)); Image.fromarray(np.stack([A * 0 + 255] * 3 + [A], -1), 'RGBA').save(f'{d}/dot.png')
