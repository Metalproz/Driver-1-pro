"""Stand-in for OpenCV in the player's own Python (numpy / scipy / pillow only, pins.json has no OpenCV): exactly the seven
calls the menu pictures use (design/previews/make_c206.py), same results. Copied to the setup's site-packages by backend.py
ensure_site(); a developer Python with the real OpenCV never sees it (#391)."""
import heapq
import math

import numpy as np
from scipy import ndimage

COLOR_RGB2GRAY, INTER_AREA, BORDER_REPLICATE, INPAINT_TELEA = 7, 3, 1, 1


def cvtColor(a, code):
    if code != COLOR_RGB2GRAY:
        raise NotImplementedError("cv2 stand-in: cvtColor %r" % code)
    a = a.astype(np.int32)
    return ((a[..., 0] * 9798 + a[..., 1] * 19235 + a[..., 2] * 3735 + 16384) >> 15).astype(np.uint8)


def medianBlur(a, k):
    return ndimage.median_filter(a, size=k, mode="nearest")


def dilate(m, kernel, iterations=1):
    for _ in range(iterations):
        m = ndimage.grey_dilation(m, footprint=kernel != 0, mode="constant", cval=0)
    return m


def copyMakeBorder(a, t, b, l, r, kind):
    return np.pad(a, ((t, b), (l, r)) + ((0, 0),) * (a.ndim - 2), mode="edge")


def GaussianBlur(a, ksize, sigmaX, sigmaY=0, borderType=BORDER_REPLICATE):
    for axis, s in ((1, sigmaX), (0, sigmaY or sigmaX)):
        n = int(round(s * 8 + 1)) | 1                       # float pictures: 4 sigma each side
        x = np.arange(n) - (n - 1) / 2.0
        k = np.exp(-x * x / (2.0 * s * s))
        a = ndimage.correlate1d(a, k / k.sum(), axis=axis, mode="nearest", output=np.float32)
    return a


def _area(n, m):
    """m x n weights of the area average from n source to m target pixels"""
    w = np.zeros((m, n))
    s = n / m
    for d in range(m):
        a, b = d * s, min((d + 1) * s, n)
        for i in range(int(a), min(int(math.ceil(b)), n)):
            w[d, i] = max(0.0, min(b, i + 1) - max(a, i))
    return w / w.sum(1, keepdims=True)


def resize(a, size, interpolation=INTER_AREA):
    if interpolation != INTER_AREA or size[0] > a.shape[1] or size[1] > a.shape[0]:
        raise NotImplementedError("cv2 stand-in: only the area average that makes a picture smaller")
    o = np.einsum("yi,ijc,xj->yxc", _area(a.shape[0], size[1]), a.astype(np.float64), _area(a.shape[1], size[0]), optimize=True)
    return np.clip(np.rint(o), 0, 255).astype(np.uint8) if a.dtype == np.uint8 else o.astype(np.float32)


_KNOWN, _BAND, _INSIDE, _CHANGE = 0, 1, 2, 3
_F = np.float32


def _solve(f, t, i1, j1, i2, j2):
    a, b = float(t[i1, j1]), float(t[i2, j2])
    if f[i1, j1] != _INSIDE:
        if f[i2, j2] != _INSIDE:
            return 1 + min(a, b) if abs(a - b) >= 1 else (a + b + math.sqrt(2 - (a - b) * (a - b))) * 0.5
        return 1 + a
    return 1 + b if f[i2, j2] != _INSIDE else 1 + min(a, b)


def _march(f, t, band, visit, known):
    """fast marching from the band into f == INSIDE; visit(i, j) fills a pixel once its distance is known"""
    h, w = f.shape
    heap = [(0.0, n, int(i), int(j)) for n, (i, j) in enumerate(zip(*np.nonzero(band)))]
    n = len(heap)
    while heap:
        _t, _n, ii, jj = heapq.heappop(heap)
        f[ii, jj] = known
        for i, j in ((ii - 1, jj), (ii, jj - 1), (ii + 1, jj), (ii, jj + 1)):
            if i <= 0 or j <= 0 or i >= h - 1 or j >= w - 1 or f[i, j] != _INSIDE:
                continue
            d = _F(min(_solve(f, t, i - 1, j, i, j - 1), _solve(f, t, i + 1, j, i, j - 1),
                       _solve(f, t, i - 1, j, i, j + 1), _solve(f, t, i + 1, j, i, j + 1)))
            t[i, j] = d
            if visit:
                visit(i, j)
            f[i, j] = _BAND
            heapq.heappush(heap, (float(d), n, i, j))
            n += 1


def inpaint(src, mask, radius, method):
    """Telea's fast marching inpainting, 8-bit RGB"""
    if method != INPAINT_TELEA:
        raise NotImplementedError("cv2 stand-in: inpaint %r" % method)
    rng = max(1, min(100, int(round(radius))))
    out = src.copy()
    h, w = mask.shape
    m = np.zeros((h + 2, w + 2), np.uint8)
    m[1:-1, 1:-1] = (mask != 0) * _INSIDE
    H, W = m.shape
    inside = m != 0
    band = ndimage.binary_dilation(inside, ndimage.generate_binary_structure(2, 1)) & ~inside
    band[[0, -1]] = False
    band[:, [0, -1]] = False
    f = np.zeros_like(m)
    f[band] = _BAND
    f[inside] = _INSIDE
    t = np.full((H, W), 1.0e6, _F)
    t[band] = 0
    near = ndimage.binary_dilation(inside, np.ones((2 * rng + 1,) * 2, bool)) & ~inside & ~band
    near[[0, -1]] = False
    near[:, [0, -1]] = False
    g = near.astype(np.uint8) * _INSIDE                     # distances outside the hole, negative
    _march(g, t, band, None, _CHANGE)
    t[g == _CHANGE] *= -1

    def fill(i, j):
        def grad(a, b, ta, tb):
            if a != _INSIDE:
                return (ta - tb) * _F(0.5) if b != _INSIDE else ta - t[i, j]
            return t[i, j] - tb if b != _INSIDE else _F(0)
        gx = grad(f[i, j + 1], f[i, j - 1], t[i, j + 1], t[i, j - 1])
        gy = grad(f[i + 1, j], f[i - 1, j], t[i + 1, j], t[i - 1, j])
        ia, jx, jy, s = np.zeros(3, _F), np.zeros(3, _F), np.zeros(3, _F), np.full(3, 1.0e-20, _F)
        for k in range(max(1, i - rng), min(H - 2, i + rng) + 1):
            km, kp = k - 1 + (k == 1), k - 1 - (k == H - 2)
            for l in range(max(1, j - rng), min(W - 2, j + rng) + 1):
                q = (l - j) * (l - j) + (k - i) * (k - i)
                if f[k, l] == _INSIDE or q > rng * rng:
                    continue
                lm, lp = l - 1 + (l == 1), l - 1 - (l == W - 2)
                ry, rx = _F(i - k), _F(j - l)
                dst = _F(1.0 / (q * math.sqrt(q)))
                lev = _F(1.0 / (1 + abs(float(t[k, l]) - float(t[i, j]))))
                d = rx * gx + ry * gy
                if abs(d) <= 0.01:
                    d = _F(0.000001)
                wt = abs(dst * lev * d)
                px = lambda y, x: out[y, x].astype(_F)      # noqa: E731
                if f[k, l + 1] != _INSIDE:
                    ix = (px(km, lp + 1) - px(km, lm - 1)) * _F(2) if f[k, l - 1] != _INSIDE else px(km, lp + 1) - px(km, lm)
                else:
                    ix = px(km, lp) - px(km, lm - 1) if f[k, l - 1] != _INSIDE else _F(0)
                if f[k + 1, l] != _INSIDE:
                    iy = (px(kp + 1, lm) - px(km - 1, lm)) * _F(2) if f[k - 1, l] != _INSIDE else px(kp + 1, lm) - px(km, lm)
                else:
                    iy = px(kp, lm) - px(km - 1, lm) if f[k - 1, l] != _INSIDE else _F(0)
                ia += wt * px(k - 1, l - 1)
                jx -= wt * (ix * rx)
                jy -= wt * (iy * ry)
                s += wt
        v = ia / s + (jx + jy) / (np.sqrt(jx * jx + jy * jy) + _F(1.0e-20)) + _F(0.5)
        out[i - 1, j - 1] = np.clip(np.rint(v), 0, 255).astype(np.uint8)

    _march(f, t, band, fill, _KNOWN)
    return out
