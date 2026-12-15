"""Impulse response of the set-up's in-place cross blur (0x5b472..0x5b49e, three passes), in floats, without the
integer truncation: its centroid and variance, for the remake's Gaussian."""
import numpy as np

W, H = 320, 200
N = W * H
for passes in (1, 3):
    img = np.zeros(N + 2 * 1920)
    o = 1920
    img[o + 100 * W + 160] = 1.0
    for _ in range(passes):
        for i in range(o, o + N):          # address order, in place
            img[i] = (img[i - 6] + img[i + 6] + img[i + 1920] + img[i - 1920]) / 4
    k = img[o:o + N].reshape(H, W)
    ys, xs = np.mgrid[0:H, 0:W]
    s = k.sum()
    mx, my = (k * xs).sum() / s, (k * ys).sum() / s
    vx, vy = (k * (xs - mx) ** 2).sum() / s, (k * (ys - my) ** 2).sum() / s
    print('%d pass(es): sum %.4f, centroid offset (%.3f, %.3f) px, sigma (%.3f, %.3f) px, peak %.4f' % (
        passes, s, mx - 160, my - 100, vx ** 0.5, vy ** 0.5, k.max()))
    # the kernel only has taps on a lattice of 6 px: which offsets are nonzero
    nz = np.nonzero(k > 1e-6)
    print('   nonzero x offsets mod 6:', sorted(set(((nz[1] - 160) % 6).tolist())),
          ' y offsets mod 6:', sorted(set(((nz[0] - 100) % 6).tolist())))

# the real background: integer version (the original) against the same filter in floats
import setup_model as SM
pic = SM.logo()
win = pic[70:120, 70:150]
big = np.repeat(np.repeat((win >> 3).astype(float), 4, 0), 4, 1)
img = np.concatenate([np.zeros(1920), big.reshape(-1), np.zeros(1920)])
for _ in range(3):
    for i in range(1920, 1920 + N):
        img[i] = (img[i - 6] + img[i + 6] + img[i + 1920] + img[i - 1920]) / 4
flt = img[1920:1920 + N].reshape(H, W) * 170 / 256
ref = np.load('bg.npy').astype(float)
d = flt - ref
print('background: integer original vs float filter: mean difference %.3f, max %.3f, float max %.2f, int max %d' % (
    d.mean(), d.max(), flt.max(), ref.max()))
