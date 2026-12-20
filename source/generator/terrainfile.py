# Запись ландшафта Quanta (.terrain, «QTRN» версия 1)
import numpy as np, struct, zlib

def write_terrain(path, h, splat, size, rev=1, gen=(5, 0, 1, 40.0, 256.0, 0.5, 0.5)):
    """h — (n, n) высоты (строки по Z), splat — (n, n, 4) веса 0..255 (сумма 255)"""
    n = h.shape[0]; assert h.shape == (n, n) and (n - 1) % 64 == 0
    N = n * n; base = float(h.min())
    q = np.round((h.astype(np.float64) - base) * 1024).astype(np.int64)
    l = np.zeros_like(q); u = np.zeros_like(q); ul = np.zeros_like(q)
    l[:, 1:] = q[:, :-1]; l[1:, 0] = q[:-1, 0]          # x ? q[i-1] : (z ? q[i-n] : 0)
    u[1:, :] = q[:-1, :]; u[0, :] = l[0, :]              # z ? q[i-n] : l
    ul[1:, 1:] = q[:-1, :-1]; ul[0, :] = u[0, :]; ul[1:, 0] = u[1:, 0]   # x&&z ? q[i-n-1] : u
    dl = (q - (l + u - ul)).astype(np.int64)
    zz = ((dl << 1) ^ (dl >> 63)).astype(np.uint64) & 0xFFFFFFFF
    zz = zz.astype(np.uint32).ravel()
    raw = bytearray(N * 8)
    planes = [(zz >> (8 * k)) & 0xFF for k in range(4)]
    sp = splat.astype(np.uint8)
    for k in range(4):
        raw[k * N:(k + 1) * N] = planes[k].astype(np.uint8).tobytes()
    for k in range(4):
        b = sp[:, :, k].astype(np.int16); d = np.zeros_like(b); d[:, 0] = b[:, 0]; d[:, 1:] = b[:, 1:] - b[:, :-1]
        raw[(4 + k) * N:(5 + k) * N] = (d & 0xFF).astype(np.uint8).tobytes()
    co = zlib.compressobj(9, zlib.DEFLATED, -15); comp = co.compress(bytes(raw)) + co.flush()
    hdr = b'QTRN' + struct.pack('<IIfI', 1, n, size, rev) + struct.pack('<IIIffff', gen[0], gen[1], gen[2], gen[3], gen[4], gen[5], gen[6])
    hdr += struct.pack('<fII', base, len(raw), len(comp))
    open(path, 'wb').write(hdr + comp)
    return len(hdr) + len(comp)

def normalize_splat(w):
    """w — (n, n, 4) float веса → uint8 с суммой 255"""
    w = np.clip(w, 0, None); s = w.sum(-1, keepdims=True); s[s == 0] = 1; w = w / s
    b = np.floor(w * 255).astype(np.int32); rem = 255 - b.sum(-1)
    idx = np.argmax(w, -1); np.put_along_axis(b, idx[..., None], np.take_along_axis(b, idx[..., None], -1) + rem[..., None], -1)
    return b.astype(np.uint8)
