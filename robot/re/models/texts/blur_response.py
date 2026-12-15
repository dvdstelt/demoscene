"""Impulse response of the in-place 4-neighbour blurs (0x61511 / 0x6a813 two passes, 0x6b323 three passes),
evaluated without the integer truncation: mean shift and variance per axis, for choosing an equivalent Gaussian."""
import numpy as np


def inplace(img, passes):
    a = img.copy()
    H, W = a.shape
    f = a.reshape(-1)
    for _ in range(passes):
        for p in range(W + 1, H * W - W - 1):
            f[p] = (f[p - 1] + f[p + 1] + f[p - W] + f[p + W]) / 4
    return a


for passes in (1, 2, 3):
    img = np.zeros((41, 41)); img[20, 20] = 1.0
    r = inplace(img, passes)
    y, x = np.mgrid[0:41, 0:41]
    s = r.sum()
    mx, my = (r * x).sum() / s, (r * y).sum() / s
    vx, vy = (r * (x - mx) ** 2).sum() / s, (r * (y - my) ** 2).sum() / s
    print('%d pass(es): sum %.3f, centre shift (%.3f, %.3f) px, variance x %.3f y %.3f (sigma %.2f, %.2f)' % (
        passes, s, mx - 20, my - 20, vx, vy, np.sqrt(vx), np.sqrt(vy)))


def inplace_diag(img, passes):
    """0x6aff0's blur: the four diagonal neighbours at (+-2, +-2), in place, ascending (torus ignored)"""
    a = img.copy()
    H, W = a.shape
    f = a.reshape(-1)
    for _ in range(passes):
        for p in range(2 * W + 2, H * W - 2 * W - 2):
            f[p] = (f[p + 2 * W + 2] + f[p - 2 * W - 2] + f[p + 2 * W - 2] + f[p - 2 * W + 2]) / 4
    return a


for passes in (1, 4):
    img = np.zeros((81, 81)); img[40, 40] = 1.0
    r = inplace_diag(img, passes)
    y, x = np.mgrid[0:81, 0:81]
    s = r.sum()
    mx, my = (r * x).sum() / s, (r * y).sum() / s
    vx, vy = (r * (x - mx) ** 2).sum() / s, (r * (y - my) ** 2).sum() / s
    print('diagonal, %d pass(es): sum %.3f, centre shift (%.3f, %.3f) px, variance x %.3f y %.3f (sigma %.2f, %.2f)' % (
        passes, s, mx - 40, my - 40, vx, vy, np.sqrt(vx), np.sqrt(vy)))
