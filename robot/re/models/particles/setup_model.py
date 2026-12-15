"""Model of the set-up 0x5b359 (particle target points from the logo, the blurred background).

Reads the logo 0x4b24a from unpacked/religion.bin and the generator seed [0x40008] and the memory around [0xbbd4] from
snaps/part_5b359.snap; compares the point table 0x4000c, the count [0x3feb8], the final [0x40008] and the background
[0xbbd4] with snaps/part_5b4bc.snap.
"""
import numpy as np

import snapmem as S

M32 = 0xffffffff


def ror32(x, n):
    return ((x >> n) | (x << (32 - n))) & M32


def step40008(x):
    """the generator at [0x40008]: x = ror32(x + 0x9d, 13) ^ 0x13e4c"""
    return ror32((x + 0x9d) & M32, 13) ^ 0x13e4c


def logo(img=None):
    img = img or S.binfile()
    return np.frombuffer(img[0xec0 + 0x4b24a:0xec0 + 0x4b24a + 64000], np.uint8).reshape(200, 320)


def points(seed, pic, n=0x15e0):
    """rejection sampling 0x5b37f..0x5b420: n points (x, y) in logo coordinates, centred and scaled by 194/128"""
    flat = pic.reshape(-1)
    pts, x = [], seed
    tries = 0
    while len(pts) < n:
        x = step40008(x)
        row = (x & 0xffff) // 0x148        # 0..199
        x = step40008(x)
        col = (x & 0xffff) // 0xcd         # 0..319
        tries += 1
        if flat[row * 320 + col]:
            pts.append((((col - 0xa0) * 0xc2) >> 7, ((row - 0x64) * 0xc2) >> 7))
    return np.array(pts, np.int32), x, tries


def background(pic_bytes_window, before, after):
    """0x5b426..0x5b4bb. pic_bytes_window: the 80x50 crop at (70, 70). before: the 1920 bytes before the buffer,
    after: the 1920 bytes after its 64000 (memory the blur reads)."""
    small = (pic_bytes_window >> 3).astype(np.uint8)            # 255 -> 31
    big = np.repeat(np.repeat(small, 4, axis=0), 4, axis=1)     # 4x4 blocks -> 320x200
    ext = np.concatenate([before, big.reshape(-1), after]).astype(np.int32)
    o = len(before)
    for _ in range(3):                                          # in place, in address order (recursive filter)
        for i in range(o, o + 64000):
            ext[i] = ((ext[i - 6] + ext[i + 6] + ext[i + 0x780] + ext[i - 0x780]) & 0xff) >> 2
    out = ext[o:o + 64000]
    return ((out * 0xaa) >> 8).astype(np.uint8).reshape(200, 320)


def main():
    s0 = S.Mem('part_5b359')
    s1 = S.Mem('part_5b4bc')
    pic = logo()
    seed = s0.u32(0x40008)
    pts, xfin, tries = points(seed, pic)
    ref = s1.arr(0x4000c, 2 * 0x15e0, np.int32).reshape(-1, 2)
    print('seed %08x: %d tries for %d points; final state %08x (snapshot %08x); count %d' % (
        seed, tries, len(pts), xfin, s1.u32(0x40008), s1.u32(0x3feb8)))
    print('points equal:', np.array_equal(pts, ref), ' x range', pts[:, 0].min(), pts[:, 0].max(),
          ' y range', pts[:, 1].min(), pts[:, 1].max())
    bbd4 = s1.u32(0xbbd4)
    before = s0.arr(bbd4 - 0x780, 0x780)
    after = s0.arr(bbd4 + 64000, 0x780)
    print('memory around the buffer at set-up time: before nonzero %d, after nonzero %d' % (
        np.count_nonzero(before), np.count_nonzero(after)))
    win = pic[70:120, 70:150]
    bg = background(win, before, after)
    ref_bg = s1.arr(bbd4, 64000).reshape(200, 320)
    print('background equal:', np.array_equal(bg, ref_bg), ' range', bg.min(), bg.max(),
          ' histogram', np.bincount(bg.reshape(-1)).tolist())
    np.save('bg.npy', bg)
    np.save('points.npy', pts)


if __name__ == '__main__':
    main()
