#!/usr/bin/env python3
"""cleantex.py in.png out.png mode x0,y0,x1,y1 ...  — закрасить эмблемы (доли UV). mode: black | clear | color:r,g,b"""
import sys
from PIL import Image, ImageDraw
src, dst, mode = sys.argv[1:4]
im = Image.open(src).convert('RGBA'); W, H = im.size; d = ImageDraw.Draw(im)
fill = (0, 0, 0, 255) if mode == 'black' else (0, 0, 0, 0) if mode == 'clear' else tuple(int(v) for v in mode.split(':')[1].split(',')) + (255,)
for r in sys.argv[4:]:
    x0, y0, x1, y1 = (float(v) for v in r.split(','))
    d.rectangle([x0 * W, y0 * H, x1 * W - 1, y1 * H - 1], fill=fill)
im.save(dst)
