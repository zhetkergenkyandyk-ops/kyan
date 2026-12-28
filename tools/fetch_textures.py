#!/usr/bin/env python3
"""Downloads CC0 PBR textures from Poly Haven and packs them into textures/.

For every layer two files are written:
  <layer>_a.webp  1024px albedo (AO baked in), normalised so that the linear mean is 0.5.
                  The shader multiplies by 2, so the model keeps its own material colours.
  <layer>_n.jpg   512px, R,G = normal (OpenGL), B = roughness / mean roughness / 2.
"""
import io, json, os, sys, urllib.request
import numpy as np
from PIL import Image

# layer: (asset, saturation, contrast)
LAYERS = {
    'paint':    ('green_metal_rust',        0.0, 0.45),
    'cladding': ('box_profile_metal_sheet', 0.0, 0.80),
    'corrug':   ('corrugated_iron_02',      0.0, 0.90),
    'panel':    ('blue_metal_plate',        0.0, 0.60),
    'shutter':  ('painted_metal_shutter',   0.0, 0.90),
    'concrete': ('concrete_floor_02',       0.25, 0.65),
    'plaster':  ('white_plaster_02',        0.15, 0.80),
    'pavement': ('concrete_pavement_02',    0.4, 1.0),
    'asphalt':  ('asphalt_04',              0.2, 0.80),
    'gravel':   ('gravel_floor_02',         0.4, 1.0),
    'rocks':    ('gray_rocks',              0.2, 1.1),
    'soil':     ('rocky_trail',             0.7, 1.0),
    'sand':     ('sand_01',                 0.5, 0.9),
    'grass':    ('leafy_grass',             0.8, 1.0),
    'grate':    ('metal_grate_rusty',       0.0, 0.8),
    'bark':     ('pine_bark',               0.6, 1.0),
}
UA = {'User-Agent': 'texture-fetch/1.0'}
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
CACHE = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, '.cache')
OUT = os.path.join(ROOT, 'textures')

def get(url):
    return urllib.request.urlopen(urllib.request.Request(url, headers=UA), timeout=90).read()

def source(asset, key, short):
    path = os.path.join(CACHE, f'{asset}_{short}.jpg')
    if not os.path.exists(path):
        files = json.loads(get(f'https://api.polyhaven.com/files/{asset}'))
        data = get(files[key]['1k']['jpg']['url'])
        open(path, 'wb').write(data)
    return np.asarray(Image.open(path).convert('RGB').resize((1024, 1024), Image.LANCZOS), np.float32) / 255

def lin(c):  return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)
def srgb(c): return np.where(c <= 0.0031308, c * 12.92, 1.055 * np.power(c, 1 / 2.4) - 0.055)
def img(a):  return Image.fromarray((np.clip(a, 0, 1) * 255 + 0.5).astype(np.uint8))

os.makedirs(CACHE, exist_ok=True); os.makedirs(OUT, exist_ok=True)
for name, (asset, sat, con) in LAYERS.items():
    diff = lin(source(asset, 'Diffuse', 'diff'))
    nor = source(asset, 'nor_gl', 'nor')
    arm = source(asset, 'arm', 'arm')
    lum = diff @ np.array([0.2126, 0.7152, 0.0722], np.float32)
    mean = lum.mean()
    rel = (lum[..., None] + (diff - lum[..., None]) * sat) / mean
    rel = np.clip(1 + (rel - 1) * con, 0.04, 2.0) * (0.6 + 0.4 * arm[..., :1])
    rel /= (rel @ np.array([0.2126, 0.7152, 0.0722], np.float32)).mean()
    img(srgb(np.clip(rel * 0.5, 0, 1))).save(os.path.join(OUT, f'{name}_a.webp'), quality=82, method=6)
    rough = arm[..., 1]
    nr = np.dstack([nor[..., 0], nor[..., 1], np.clip(rough / max(rough.mean(), 0.05) * 0.5, 0, 1)])
    img(nr).resize((512, 512), Image.LANCZOS).save(os.path.join(OUT, f'{name}_n.jpg'), quality=88, subsampling=0)
    print(name, asset, os.path.getsize(os.path.join(OUT, f'{name}_a.webp')) // 1024, os.path.getsize(os.path.join(OUT, f'{name}_n.jpg')) // 1024)
