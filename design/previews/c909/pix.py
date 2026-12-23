"""C909: the few picture operations city_vegas.py needs, with numpy / scipy only (the player's Python has no OpenCV, install/pins.json).
Same definitions as OpenCV's: area average, cubic with a = -0.75, 4 sigma Gaussian with mirrored border, linear affine warp."""
import numpy as np
from scipy import ndimage as nd


def area(a, w, h):
    """float picture -> w x h, whole-number reduction = block mean"""
    ky, kx = a.shape[0] // h, a.shape[1] // w
    assert a.shape == (h * ky, w * kx), "whole-number reductions only"
    return a.reshape(h, ky, w, kx).mean((1, 3)).astype(np.float32)


def blur(a, s):
    n = int(round(s * 8 + 1)) | 1; x = np.arange(n) - (n - 1) / 2; k = np.exp(-x * x / (2. * s * s)); k /= k.sum()
    for ax in (1, 0): a = nd.correlate1d(a, k, axis=ax, mode="mirror", output=np.float32)
    return a


def _cubic(n, pos):
    """len(pos) x n weights: cubic (a = -0.75) samples at pos, border repeated"""
    A = -.75; w = np.zeros((len(pos), n)); f = np.floor(pos).astype(int); r = np.arange(len(pos))
    for k in range(-1, 3):
        t = np.abs(pos - (f + k)); v = np.where(t <= 1, (A + 2) * t ** 3 - (A + 3) * t ** 2 + 1, np.where(t < 2, A * t ** 3 - 5 * A * t ** 2 + 8 * A * t - 4 * A, 0))
        np.add.at(w, (r, np.clip(f + k, 0, n - 1)), v)
    return w


def zoom4(a):
    p = lambda n: (np.arange(n * 4) + .5) / 4 - .5
    return (_cubic(a.shape[0], p(a.shape[0])) @ a @ _cubic(a.shape[1], p(a.shape[1])).T).astype(np.float32)


def scale_shift(a, kx, ky, ox, oy, w, h):
    """canvas (x, y) = source * k + o, cubic, border repeated"""
    return (_cubic(a.shape[0], (np.arange(h) - oy) / ky) @ a @ _cubic(a.shape[1], (np.arange(w) - ox) / kx).T).astype(np.float32)


def warp(a, M, w, h):
    """M = 2 x 3 source -> canvas (x, y), linear, 0 outside"""
    I = np.linalg.inv(np.asarray(M, float)[:, :2]); I = I[::-1, ::-1]; o = -I @ np.asarray(M, float)[::-1, 2]
    return nd.affine_transform(a.astype(np.float32), I, o, (h, w), order=1, mode="grid-constant", cval=0.)


def grad(d):
    """summed Sobel x / y of a patch"""
    return nd.sobel(d, 1, mode="mirror").sum(), nd.sobel(d, 0, mode="mirror").sum()
