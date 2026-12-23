# Дальний фон не выше основной земли: внутри основной карты он опускается под неё (иначе грубые горы фона
# прорастают сквозь трассу). Запускать после tracks.py. python3 fix_backdrop.py <game/tracks>
import os, sys, struct, numpy as np, zlib
from scipy.ndimage import minimum_filter, map_coordinates
from terrainfile import write_terrain

def read_terrain(p):
    b = open(p, 'rb').read(); ver, n, size, rev = struct.unpack_from('<IIfI', b, 4)
    gen = struct.unpack_from('<IIIffff', b, 20); base, rawn, compn = struct.unpack_from('<fII', b, 48)
    raw = np.frombuffer(zlib.decompress(b[60:], -15), np.uint8); N = n * n
    zz = sum(raw[k * N:(k + 1) * N].astype(np.uint32) << (8 * k) for k in range(4))
    d = ((zz >> 1).astype(np.int64)) ^ -((zz & 1).astype(np.int64))
    h = base + np.cumsum(np.cumsum(d.reshape(n, n), 0), 1) / 1024
    sp = np.stack([np.cumsum(raw[(4 + k) * N:(5 + k) * N].reshape(n, n).astype(np.int64), 1) & 255 for k in range(4)], -1)
    return size, rev, gen, h, sp.astype(np.uint8)

for t in sorted(os.listdir(sys.argv[1])):
    D = os.path.join(sys.argv[1], t)
    if not os.path.exists(os.path.join(D, 'backdrop.terrain')): continue
    size, _, _, h, _ = read_terrain(os.path.join(D, 'terrain.terrain'))
    sb, rev, gen, hb, sp = read_terrain(os.path.join(D, 'backdrop.terrain'))
    n, nb = h.shape[0], hb.shape[0]; c = size / (n - 1)
    low = minimum_filter(h, int(160 / c) | 1, mode='nearest')          # самое низкое место основной земли в 80 м вокруг
    xs = np.arange(nb) * sb / (nb - 1) - sb / 2; X, Z = np.meshgrid(xs, xs)
    inside = (np.abs(X) < size / 2 - 8) & (np.abs(Z) < size / 2 - 8)   # ближе к краю фон и так совпадает с землёй
    lim = map_coordinates(low, [(Z[inside] + size / 2) / c, (X[inside] + size / 2) / c], order=1, mode='nearest') - 12.0
    new = hb.copy(); new[inside] = np.minimum(hb[inside], lim)
    moved = int((new < hb - 0.01).sum())
    write_terrain(os.path.join(D, 'backdrop.terrain'), new.astype(np.float32), sp, sb, rev=rev, gen=gen)
    print(t, 'опущено вершин фона:', moved)
