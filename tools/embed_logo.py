#!/usr/bin/env python3
"""Логотип Quanta Engine (res/branding/quanta_logo.jpg) → значки редактора, иконка окна и exe.

Фон картинки тёмно-синий: прозрачность берём по отличию от фона, цвет «отклеиваем» от фона.
Пишет: src/editor/gen_icons.inc (заменяет Logo/LogoBig/LogoFull в готовом атласе),
src/editor/gen_logo.inc (PNG иконок окна), res/quanta.ico (иконка exe Windows; res/app.rc создаётся, только если его нет).
Запуск: python3 tools/embed_logo.py"""
import io, os, re
import numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, 'res', 'branding', 'quanta_logo.jpg')
OUT = os.path.join(ROOT, 'src', 'editor')
BG = np.array([11, 19, 31], float)

def cutout(im):
    a = np.asarray(im.convert('RGB')).astype(float)
    d = np.abs(a - BG).max(axis=2)
    al = np.clip((d - 6) / 150.0, 0, 1)
    al = np.sqrt(al)                       # тонкое свечение остаётся мягким, линии — плотными
    rgb = (a - BG * (1 - al[..., None])) / np.maximum(al[..., None], 1e-3)
    rgb = np.clip(rgb, 0, 255)
    out = np.dstack([rgb, al * 255]).astype(np.uint8)
    return Image.fromarray(out, 'RGBA')

def fit(im, size):
    return im.resize((size, size), Image.LANCZOS)

def boost(im, k):
    a = np.asarray(im).astype(float); a[..., 3] = np.clip(a[..., 3] * k, 0, 255)
    return Image.fromarray(a.astype(np.uint8), 'RGBA')

def app_icon(emblem, size):
    """скруглённый тёмный квадрат с эмблемой"""
    S = 512
    from PIL import ImageDraw
    base = Image.new('RGBA', (S, S), (0, 0, 0, 0))
    g = np.zeros((S, S, 4), np.uint8)
    y = np.linspace(0, 1, S)[:, None]
    top, bot = np.array([18, 30, 50]), np.array([8, 13, 24])
    col = top * (1 - y) + bot * y
    g[..., :3] = col[:, None, :].repeat(S, axis=1)[:, :, 0, :] if col.ndim == 3 else np.broadcast_to(col[:, None, :], (S, S, 3))
    g[..., 3] = 255
    grad = Image.fromarray(g, 'RGBA')
    mask = Image.new('L', (S, S), 0); ImageDraw.Draw(mask).rounded_rectangle([8, 8, S - 9, S - 9], radius=110, fill=255)
    base.paste(grad, (0, 0), mask)
    e = fit(emblem, int(S * .80)); o = (S - e.width) // 2
    base.alpha_composite(e, (o, o + 6))
    r = base.resize((size, size), Image.LANCZOS)
    return boost(r, 1.0) if size > 32 else r

def c_bytes(name, data):
    out = ['static const unsigned char %s[%d] = {' % (name, len(data))]
    for i in range(0, len(data), 24): out.append(','.join(str(b) for b in data[i:i + 24]) + ',')
    out.append('};')
    return '\n'.join(out)

def png_bytes(im):
    b = io.BytesIO(); im.save(b, 'PNG', optimize=True); return b.getvalue()

def read_atlas():
    t = open(os.path.join(OUT, 'gen_icons.inc')).read()
    m = re.search(r'kIconAtlasPng\[\d+\] = \{(.*?)\};', t, re.S)
    data = bytes(int(x) for x in m.group(1).replace('\n', '').split(',') if x.strip())
    atlas = Image.open(io.BytesIO(data)).convert('RGBA')
    rects = {n: tuple(map(int, r)) for n, *r in re.findall(r'\{"([^"]+)", (\d+), (\d+), (\d+), (\d+)\}', t)}
    head = t.split('static const unsigned char')[0]
    return atlas, rects, head

def pack(items):
    W = 512; x = y = rowh = 0; rects = {}
    for name, im in sorted(items, key=lambda t: (-t[1].height, t[0])):
        if x + im.width > W: x = 0; y += rowh + 1; rowh = 0
        rects[name] = (x, y, im.width, im.height); x += im.width + 1; rowh = max(rowh, im.height)
    H = 1
    while H < y + rowh: H *= 2
    atlas = Image.new('RGBA', (W, H))
    for name, im in items: atlas.paste(im, rects[name][:2])
    return atlas, rects

def main():
    src = Image.open(SRC)
    cut = cutout(src)
    emblem = cut.crop((515, 121, 887, 493))          # атом с джойстиком и стрелкой
    full = cut.crop((421, 112, 955, 652))            # эмблема с надписью QUANTA ENGINE
    emblem.save(os.path.join(ROOT, 'res', 'branding', 'emblem.png'))
    full.save(os.path.join(ROOT, 'res', 'branding', 'logo_full.png'))
    atlas, rects, head = read_atlas()
    items = [(n, atlas.crop((x, y, x + w, y + h))) for n, (x, y, w, h) in rects.items() if not n.startswith('Logo')]
    items += [('Logo@1', boost(fit(emblem, 32), 1.25)), ('Logo@2', boost(fit(emblem, 64), 1.1)), ('LogoBig@1', fit(emblem, 128)),
              ('LogoFull@1', full.resize((300, 303), Image.LANCZOS))]
    atlas, rects = pack(items)
    png = png_bytes(atlas)
    lines = [head.rstrip('\n'), c_bytes('kIconAtlasPng', png), 'static const int kIconAtlasW = %d, kIconAtlasH = %d;' % atlas.size,
             'struct IconRect { const char* name; int x, y, w, h; };', 'static const IconRect kIconRects[] = {']
    for n, (x, y, w, h) in sorted(rects.items()): lines.append('  {"%s", %d, %d, %d, %d},' % (n, x, y, w, h))
    lines.append('};')
    open(os.path.join(OUT, 'gen_icons.inc'), 'w').write('\n'.join(lines) + '\n')
    print('атлас', atlas.size, len(png), 'байт')
    sizes = [16, 24, 32, 48, 64, 128, 256]
    icons = {s: app_icon(emblem, s) for s in sizes}
    icons[256].save(os.path.join(ROOT, 'res', 'branding', 'app_icon.png'))
    icons[256].save(os.path.join(ROOT, 'res', 'quanta.ico'), sizes=[(s, s) for s in sizes], append_images=[icons[s] for s in sizes[:-1]])
    rc = os.path.join(ROOT, 'res', 'app.rc')       # app.rc правится руками (версия exe) — создаём, только если его нет
    if not os.path.exists(rc): open(rc, 'w').write('IDI_ICON1 ICON "quanta.ico"\nGLFW_ICON ICON "quanta.ico"\n')
    gl = ['// создано tools/embed_logo.py — не править', '// иконка окна Quanta Engine (PNG разных размеров)']
    for s in (16, 32, 48, 64, 128, 256): gl.append(c_bytes('kAppIcon%d' % s, png_bytes(icons[s])))
    gl.append('static const unsigned char* const kAppIcons[] = {kAppIcon16, kAppIcon32, kAppIcon48, kAppIcon64, kAppIcon128, kAppIcon256};')
    gl.append('static const unsigned kAppIconSizes[] = {sizeof kAppIcon16, sizeof kAppIcon32, sizeof kAppIcon48, sizeof kAppIcon64, sizeof kAppIcon128, sizeof kAppIcon256};')
    open(os.path.join(OUT, 'gen_logo.inc'), 'w').write('\n'.join(gl) + '\n')
    print('иконки окна и exe готовы')

main()
