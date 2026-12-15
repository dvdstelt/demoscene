"""Regenerate main's start-up tables (0x3a51a with 0x3a259, 0x3a18f, 0x3a0e7) from the formulas in
notes-core.md section 2 and compare them with the snapshot taken when main calls 0x5b359 (right after 0x3a51a).
Also writes pictures of the tables to models/core/ (tex64.png, tex256.png, radial.png, tunnel_u.png, tunnel_v.png).

  python3 models/core/tables.py [snaps/part_5b359.snap]
"""
import os, sys, pickle, struct
import numpy as np
import unicorn  # noqa: F401 (needed to unpickle the snapshot)
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
RE = os.path.dirname(os.path.dirname(HERE))
img = open(os.path.join(RE, 'unpacked', 'religion.bin'), 'rb').read()
B = 0xec0
snap = pickle.load(open(sys.argv[1] if len(sys.argv) > 1 else os.path.join(RE, 'snaps', 'part_5b359.snap'), 'rb'))
mem = snap['mem']
L = 0x8fc0
def m8(a, n): return np.frombuffer(mem[L + a:L + a + n], np.uint8)
def p32(a): return struct.unpack_from('<I', mem, L + a)[0]
ptr = {k: p32(k) for k in (0xbbc4, 0xbbc8, 0xbbcc, 0xbbd0, 0xbbdc, 0xbbf0)}
print('buffers:', ' '.join('[%#x]=%#x' % kv for kv in ptr.items()))

def report(name, ok, extra=''):
    print('%-44s %s %s' % (name, 'EQUAL' if ok else 'DIFFERENT', extra))

# 1. 0x3a0e7 part 1: 256-byte ramp at 0x39a0a (quartic by finite differences, 6-bit)
ramp = np.zeros(256, np.uint8)
v = d1 = s3 = 0; d2 = 3000
for i in range(256):
    e = (v & 0xffffffff) >> 22
    ramp[i] = min(max(e, 0), 255) >> 2
    v = (v + d1) & 0xffffffff; d1 = (d1 + d2) & 0xffffffff; d2 = (d2 + s3) & 0xffffffff; s3 += 6
closed = np.array([min(255, (3000 * i * (i - 1) // 2 + i * (i - 1) * (i - 2) * (i - 3) // 4) >> 22) >> 2
                   for i in range(256)], np.uint8)
report('ramp 0x39a0a (256 bytes)', np.array_equal(ramp, m8(0x39a0a, 256)),
       '(closed form equal: %s; first nonzero at %d)' % (np.array_equal(ramp, closed), int(np.nonzero(ramp)[0][0])))

# 2. 0x3a0e7 part 2: radial map in [0xbbc8] (256x256)
rad = np.zeros((256, 256), np.uint8)
for y in range(-128, 128):
    for x in range(-128, 128):
        r2 = x * x + y * y
        n = 1
        while n * n < r2:          # the odd-number subtraction loop: smallest n >= 1 with n*n >= r2
            n += 1
        col = (x + 128) & 0xff
        row = (y + 128 + (1 if x < 0 else 0)) & 0xff
        rad[row, col] = ramp[(256 - n) & 0xff]
report('radial map [0xbbc8] (64 KB)', np.array_equal(rad.ravel(), m8(ptr[0xbbc8], 65536)))
report('its copy [0xbbf0]', np.array_equal(rad.ravel(), m8(ptr[0xbbf0], 65536)))

# 3. 0x3a259: cosine table 0xbc00 (4096 words) by the Chebyshev recurrence
t = [0x1000000, 0xffffec]
for n in range(2, 4096):
    p = t[-1] * 0xffffec
    t.append(((p >> 23) - t[-2]) & 0xffffffff if False else ((p >> 23) - t[-2]))
def s32(x): x &= 0xffffffff; return x - (1 << 32) if x & 0x80000000 else x
tt = []
a0, a1 = 0x1000000, 0xffffec
tt = [a0, a1]
for n in range(2, 4096):
    prod = tt[-1] * 0xffffec                       # imul ebx: signed 64-bit
    nxt = s32((prod >> 23) - tt[-2])               # shrd eax, edx, 23 keeps the low 32 bits
    tt.append(nxt)
cos = np.array([s32(x) >> 14 for x in tt], np.int64)
got = np.frombuffer(mem[L + 0xbc00:L + 0xbc00 + 8192], np.int16).astype(np.int64)
report('cosine table 0xbc00 (4096 x s16)', np.array_equal(cos & 0xffff, got & 0xffff),
       '(zero crossings at %s; period %.2f entries; max %d min %d)' % (
           [int(i) for i in np.nonzero(np.diff(np.sign(cos)))[0][:4]],
           2 * np.pi / np.arccos(0xffffec / 2 ** 24), cos.max(), cos.min()))
c16 = got.astype(np.int16)

# 4. 0x3a18f x 625: tunnel table (before the plane reordering), then the reordering of 0x3a51a
tun = np.zeros(64000, np.uint16)
occ = np.zeros(64000, np.uint8)
def s16(x): x &= 0xffff; return x - 0x10000 if x & 0x8000 else x
u_last = 0
for n in range(1, 626):
    u = (0x1e00 // ((n - 1 >> 1) + 0x13)) & 0xff     # [0xdc01], set before [0xbbbc] is incremented: n-1
    u_last = u
    acc = n << 8
    for k in range(2048):
        a = 2 * k
        y = s16((n * int(c16[a])) >> 11) >> 1        # imul si; shrd ax,dx,11; sar ax,1
        y = s16(y + 100)
        if 0 <= y < 200:
            b = a + 0x400
            if b >= 0x1000:
                b -= 0x1000
            x = s16(((n * s16(-int(c16[b]))) >> 11) + 160)
            if 0 <= x < 320:
                i = y * 320 + x
                if occ[i] == 0:
                    hi = (acc >> 16) & 0xffff
                    lo8, hi8 = hi & 0xff, ((hi >> 8) + u) & 0xff
                    occ[i] = 1
                    tun[i] = hi8 | lo8 << 8          # xchg ah, al: low byte = u (+carry), high byte = angle
        acc += 0x2000
pl = np.concatenate([tun[p::4] for p in range(4)])   # plane p: pixels p, p+4, ...
got = np.frombuffer(mem[L + ptr[0xbbc4]:L + ptr[0xbbc4] + 128000], np.uint16)
report('tunnel table [0xbbc4] (plane order, 64000 words)', np.array_equal(pl, got),
       '(%d differences; uncovered pixels %d; [0xdc01] = %d, model %d)' % (
           int((pl != got).sum()), int((occ == 0).sum()), mem[L + 0xdc01], u_last))

# 5. 0x3a51a: the 64x64 texture 0x38708 doubled and mirrored into [0xbbdc]
tex = np.frombuffer(img[B + 0x38708:B + 0x38708 + 4096], np.uint8).reshape(64, 64)
idx = np.arange(256)
fold = np.where(idx < 128, idx, 255 - idx) >> 1
t256 = tex[fold[:, None], fold[None, :]]
report('mirrored texture [0xbbdc] (256x256)', np.array_equal(t256.ravel(), m8(ptr[0xbbdc], 65536)))
report('texture in memory equals the file', np.array_equal(tex.ravel(), m8(0x38708, 4096)))

# 6. the font shift
f0 = np.frombuffer(img[B + 0x23fa:B + 0x23fa + 0x9740], np.uint8)
report('font 0x23fa shifted left by 6', np.array_equal((f0 << 6).astype(np.uint8), m8(0x23fa, 0x9740)))

# statistics of the texture
print('texture 0x38708: values %d..%d, %d distinct; histogram of the top bits: %s' % (
    tex.min(), tex.max(), len(np.unique(tex)), np.bincount(tex.ravel() >> 4, minlength=16).tolist()))
gx = np.abs(np.diff(tex.astype(int), axis=1)).mean(); gy = np.abs(np.diff(tex.astype(int), axis=0)).mean()
print('mean |horizontal step| %.2f, |vertical step| %.2f; edges: left/right column equal %s, top/bottom row equal %s' % (
    gx, gy, np.array_equal(tex[:, 0], tex[:, -1]), np.array_equal(tex[0], tex[-1])))

# pictures
pal = np.frombuffer(img[B + 0x3970a:B + 0x3970a + 768], np.uint8).reshape(256, 3)
pal8 = (pal.astype(np.uint16) * 255 // 63).astype(np.uint8)
Image.fromarray(np.repeat(np.repeat(tex, 8, 0), 8, 1)).resize((512, 512)).save(os.path.join(HERE, 'tex64.png'))
Image.fromarray(pal8[np.repeat(np.repeat(tex, 8, 0), 8, 1)]).save(os.path.join(HERE, 'tex64_pal3970a.png'))
Image.fromarray(np.repeat(np.repeat(t256, 2, 0), 2, 1)).save(os.path.join(HERE, 'tex256.png'))
Image.fromarray((rad.astype(np.uint16) * 4).clip(0, 255).astype(np.uint8)).save(os.path.join(HERE, 'radial.png'))
Image.fromarray((tun & 0xff).astype(np.uint8).reshape(200, 320)).save(os.path.join(HERE, 'tunnel_u.png'))
Image.fromarray((tun >> 8).astype(np.uint8).reshape(200, 320)).save(os.path.join(HERE, 'tunnel_v.png'))
