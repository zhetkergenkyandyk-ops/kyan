"""Лепка моделей из «метаболов»: примитивы плавно сливаются, поверхность извлекается marching cubes.
Даёт гладкие мягкие формы вместо склеенных шариков."""
import numpy as np
import fast_simplification
from skimage.measure import marching_cubes

from glb import srgb


def _rot(rx=0, ry=0, rz=0):
    cx, sx, cy, sy, cz, sz = np.cos(rx), np.sin(rx), np.cos(ry), np.sin(ry), np.cos(rz), np.sin(rz)
    X = np.array([[1, 0, 0], [0, cx, -sx], [0, sx, cx]])
    Y = np.array([[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]])
    Z = np.array([[cz, -sz, 0], [sz, cz, 0], [0, 0, 1]])
    return Y @ X @ Z


class Blob:
    """Набор частей: (функция расстояния, цвет, k-сглаживание, габарит)."""

    def __init__(self, k=0.05):
        self.parts = []
        self.cuts = []
        self.paints = []
        self.k = k

    def _add(self, fn, color, k, lo, hi):
        self.parts.append((fn, np.array(srgb(color)), self.k if k is None else k, np.array(lo, float), np.array(hi, float)))
        return self

    def sphere(self, c, r, color, k=None):
        c = np.array(c, float)
        return self._add(lambda p: np.linalg.norm(p - c, axis=-1) - r, color, k, c - r, c + r)

    def ellipsoid(self, c, radii, color, k=None, rot=(0, 0, 0)):
        c = np.array(c, float)
        rad = np.array(radii, float)
        R = _rot(*rot)

        def fn(p):
            q = (p - c) @ R
            k0 = np.linalg.norm(q / rad, axis=-1)
            k1 = np.linalg.norm(q / (rad * rad), axis=-1)
            return k0 * (k0 - 1) / np.maximum(k1, 1e-9)

        m = rad.max()
        return self._add(fn, color, k, c - m, c + m)

    def capsule(self, a, b, r1, color, r2=None, k=None):
        a, b = np.array(a, float), np.array(b, float)
        r2 = r1 if r2 is None else r2
        ab = b - a

        def fn(p):
            h = np.clip(((p - a) @ ab) / max(ab @ ab, 1e-9), 0, 1)
            return np.linalg.norm(p - a - h[..., None] * ab, axis=-1) - (r1 + (r2 - r1) * h)

        r = max(r1, r2)
        return self._add(fn, color, k, np.minimum(a, b) - r, np.maximum(a, b) + r)

    def box(self, c, half, color, r=0.05, k=None, rot=(0, 0, 0)):
        c, half = np.array(c, float), np.array(half, float)
        R = _rot(*rot)

        def fn(p):
            q = np.abs((p - c) @ R) - half + r
            return np.linalg.norm(np.maximum(q, 0), axis=-1) + np.minimum(q.max(axis=-1), 0) - r

        m = np.linalg.norm(half)
        return self._add(fn, color, k, c - m, c + m)

    def torus(self, c, R_, r, color, k=None, rot=(0, 0, 0), arc=None):
        c = np.array(c, float)
        M = _rot(*rot)

        def fn(p):
            q = (p - c) @ M
            a = np.sqrt(q[..., 0] ** 2 + q[..., 2] ** 2) - R_
            return np.sqrt(a * a + q[..., 1] ** 2) - r

        m = R_ + r
        return self._add(fn, color, k, c - m, c + m)

    def cut(self, c, r):
        self.cuts.append((np.array(c, float), r))
        return self

    def paint(self, c, radii, color, soft=0.25):
        """Перекрашивает поверхность внутри эллипсоида (живот, морда, румянец)."""
        self.paints.append((np.array(c, float), np.array(radii, float), np.array(srgb(color)), soft))
        return self

    def mesh(self, res=64, target=None):
        lo = np.min([p[3] for p in self.parts], axis=0)
        hi = np.max([p[4] for p in self.parts], axis=0)
        pad = (hi - lo).max() * 0.06
        lo, hi = lo - pad, hi + pad
        step = (hi - lo).max() / res
        n = np.maximum(((hi - lo) / step).astype(int) + 2, 4)
        axes = [lo[i] + np.arange(n[i]) * step for i in range(3)]
        P = np.stack(np.meshgrid(*axes, indexing='ij'), axis=-1)
        d = self.dist(P)
        v, f, _, _ = marching_cubes(d, 0.0, spacing=(step,) * 3, allow_degenerate=False)
        v = (v + lo).astype(np.float32)
        f = f.astype(np.int32)
        if target and len(f) > target:
            v, f = fast_simplification.simplify(v, f, 1 - target / len(f))
            v, f = np.asarray(v, np.float32), np.asarray(f, np.int32)
        normals = self._normals(v, step * 0.5)
        # порядок обхода треугольников: наружу
        a, b, c = v[f[:, 0]], v[f[:, 1]], v[f[:, 2]]
        fn = np.cross(b - a, c - a)
        if np.mean(np.sum(fn * normals[f[:, 0]], axis=1) > 0) < 0.5:
            f = f[:, ::-1]
        return v, f, normals, self.colors(v)

    def dist(self, P):
        d = None
        for fn, _, k, _, _ in self.parts:
            e = fn(P)
            if d is None:
                d = e
            elif k > 0:
                h = np.clip(0.5 + 0.5 * (d - e) / k, 0, 1)
                d = d * (1 - h) + e * h - k * h * (1 - h)
            else:
                d = np.minimum(d, e)
        for c, r in self.cuts:
            d = np.maximum(d, r - np.linalg.norm(P - c, axis=-1))
        return d

    def _normals(self, v, e):
        g = np.zeros_like(v, dtype=float)
        for i in range(3):
            o = np.zeros(3)
            o[i] = e
            g[:, i] = self.dist(v + o) - self.dist(v - o)
        return (g / np.maximum(np.linalg.norm(g, axis=1, keepdims=True), 1e-9)).astype(np.float32)

    def colors(self, v):
        d = np.stack([p[0](v) for p in self.parts], axis=1)
        w = np.exp(-(d - d.min(axis=1, keepdims=True)) / 0.015)
        w /= w.sum(axis=1, keepdims=True)
        col = w @ np.stack([p[1] for p in self.parts])
        for c, radii, color, soft in self.paints:
            q = np.linalg.norm((v - c) / radii, axis=1)
            t = np.clip((1 + soft - q) / (2 * soft), 0, 1)[:, None]
            col = col * (1 - t) + color * t
        # лёгкое затенение снизу — объёмнее при плоском свете
        y = v[:, 1]
        h = (y - y.min()) / max(np.ptp(y), 1e-6)
        col = col * (0.82 + 0.18 * np.clip(h * 1.6, 0, 1))[:, None]
        return col.astype(np.float32)
