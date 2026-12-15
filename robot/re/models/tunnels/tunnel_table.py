"""Rebuild main's tunnel table (0x3a259 with the ring plotter 0x3a18f, reordered into planes at 0x3a5d7) and the
radial spot map (0x3a0e7) and compare them with the snapshots; then compare the continuous formulas of the notes.

usage: python3 tunnel_table.py

- the table in snaps/part_5e143.snap (before part 2 halves byte 0) must equal the model in all 128,000 bytes;
- the map [0xbbc8] in snaps/part_675a5.snap (main's copy from [0xbbf0]) must equal the model in all 65,536 bytes;
- the continuous formulas (section 1 of notes-tunnels.md) are evaluated at every pixel centre and compared with the
  table (statistics printed; images cont_*.png).
"""
import math
import os

import numpy as np

from common import Snap, cos_table, RE, HERE


def sine_words():
    """0x3a259: c[0] = 2^24, c[1] = 2^24 - 20, 4096 terms; words at 0xbc00 = c >> 14 (S[n] = 1024 cos(n w))"""
    c = cos_table(0x1000000, 0xffffec, 4096)
    return [((x >> 14) + 0x8000) % 0x10000 - 0x8000 for x in c]


def s16(v):
    v &= 0xffff
    return v - 0x10000 if v & 0x8000 else v


def build_table():
    """returns (words[200][320] as (byte0, byte1), R[200][320], k[200][320]) exactly as 0x3a259 / 0x3a18f"""
    S = sine_words()
    word = np.zeros((64000, 2), np.uint8)
    flag = np.zeros(64000, np.uint8)
    Rof = np.zeros(64000, np.int32)
    Kof = np.zeros(64000, np.int32)
    for r in range(0, 0x271):                       # [0xbbbc] before the increment
        v = (0x1e00 // ((r >> 1) + 0x13)) & 0xff     # [0xdc01], idiv: positive, quotient's low byte
        R = r + 1
        acc = R << 8                                 # [0xbbc0]
        for k in range(2048):                        # bx = 2k
            prod = R * S[2 * k]
            y = s16(s16(prod >> 11) >> 1) + 0x64
            if 0 <= y < 200:
                xi = 2 * k + 0x400
                if xi >= 0x1000:
                    xi -= 0x1000
                prod = R * s16(-S[xi])
                x = s16(prod >> 11) + 0xa0
                if 0 <= x < 320:
                    p = 320 * y + x
                    if flag[p] == 0:
                        flag[p] = 1
                        hw = (acc >> 16) & 0xffff
                        word[p, 0] = ((hw >> 8) + v) & 0xff
                        word[p, 1] = hw & 0xff
                        Rof[p] = R
                        Kof[p] = k
            acc += 0x2000
    return word.reshape(200, 320, 2), Rof.reshape(200, 320), Kof.reshape(200, 320), flag.reshape(200, 320)


def to_planes(word):
    """0x3a5d7: plane p word j = pixel 4 j + p (reads every fourth word), 4 x 16000 words"""
    w = word.reshape(64000, 2)
    return np.stack([w[p::4] for p in range(4)])


def spot_map():
    """0x3a0e7: the ramp at 0x39a0a and the 256 x 256 radial map written to [0xbbc8] (copied to [0xbbf0])"""
    ramp = []
    ebx = edx = esi = 0
    ebp = 0xbb8
    for n in range(256):
        e = ebx >> 22
        e = min(max(e, 0), 255)
        ramp.append(e >> 2)
        ebx += edx
        edx += ebp
        ebp += esi
        esi += 6
    M = np.zeros(0x10000, np.uint8)
    for bh in range(256):
        for bl in range(256):
            x = bl - 256 if bl & 0x80 else bl
            y = bh - 256 if bh & 0x80 else bh
            d2 = x * x + y * y
            n, odd, c = 0, 1, d2                     # count odd numbers subtracted: max(1, ceil(sqrt(d2)))
            while True:
                c -= odd
                n += 1
                odd += 2
                if c <= 0:
                    break
            M[((bh << 8 | bl) + 0x8080) & 0xffff] = ramp[(-n) & 0xff]
    return np.array(ramp), M.reshape(256, 256)


def main():
    s2 = Snap(os.path.join(RE, 'snaps', 'part_5e143.snap'))
    tb = s2.lin(s2.u32(0xbbc4), 0x1f400).reshape(4, 16000, 2)
    word, R, K, flag = build_table()
    print('pixels never plotted:', int((flag == 0).sum()))
    planes = to_planes(word)
    print('tunnel table: %d of %d bytes differ' % (int((planes != tb).sum()), tb.size))
    np.savez_compressed(os.path.join(HERE, 'runs', 'tunnel_table.npz'), word=word, R=R, K=K)
    s5 = Snap(os.path.join(RE, 'snaps', 'part_675a5.snap'))
    ramp, M = spot_map()
    Ms = s5.lin(s5.u32(0xbbc8), 0x10000).reshape(256, 256)
    print('spot map: %d of 65536 bytes differ; ramp at 0x39a0a: %d of 256 differ' % (
        int((M != Ms).sum()), int((ramp != s5.b(0x39a0a, 256)).sum())))
    # closed form of the ramp: E(n) = 1500 n (n-1) + n (n-1) (n-2) (n-3) / 4, r(n) = min(255, E(n) >> 22) >> 2
    E = [1500 * n * (n - 1) + n * (n - 1) * (n - 2) * (n - 3) // 4 for n in range(256)]
    rc = np.array([min(255, e >> 22) >> 2 for e in E])
    print('ramp closed form: %d of 256 differ' % int((rc != ramp).sum()))

    # the recurrence's closed form: c[n] ~ 2^24 (1.0125 cos(n w) - 0.0125) (floor truncation drifts by -0.5 a step)
    w = math.acos(1 - 20 / 2 ** 24)
    e = 0.5 / (2 - 2 * math.cos(w)) / 2 ** 24
    S = np.array(sine_words(), np.float64)
    n = np.arange(4096)
    Sc = 1024 * ((1 + e) * np.cos(n * w) - e)
    print('ring step w = %.9f rad, 4096 w = %.6f (2 pi = %.6f), e = %.6f; |S - closed form| max %.2f' % (
        w, 4096 * w, 2 * math.pi, e, np.abs(S - Sc).max()))
    # continuous inverse at pixel centres (notes section 1)
    ys, xs = np.mgrid[0:200, 0:320]
    A = 2 * (xs + 0.5 - 160.0)
    B = 4 * (ys + 0.5 - 100.0)
    f = 1 + e
    qa = f * f - 2 * e * e
    Rc = (-e * (A - B) + np.sqrt(e * e * (A - B) ** 2 + qa * (A * A + B * B))) / qa
    th = np.arctan2(A - e * Rc, B + e * Rc) % (2 * math.pi)       # 0 = down, pi/2 = right
    dR = R - Rc
    print('R(stored) - R(pixel centre): mean %.3f, sd %.3f, min %.2f, max %.2f' % (dR.mean(), dR.std(), dR.min(),
                                                                                  dR.max()))
    th_k = 2 * K * w
    dth = (th_k - th + math.pi) % (2 * math.pi) - math.pi
    rr = Rc > 40
    print('theta(stored sample) - theta(pixel centre), R > 40: mean %.4f rad, sd %.4f' % (dth[rr].mean(), dth[rr].std()))
    v_exact = 15360 / (Rc + 37)
    d_exact = (v_exact % 256) / 2                               # part 2/5 depth after the halving
    d_tab = word[:, :, 0] >> 1
    dd = (d_tab - d_exact + 64) % 128 - 64
    print('depth (halved byte 0) - (15360/(R+37) mod 256)/2: mean %.3f, sd %.3f; R > 40: mean %.3f, sd %.3f' % (
        dd.mean(), dd.std(), dd[rr].mean(), dd[rr].std()))
    u_exact = (256 * th / (4096 * w) + Rc / 256) % 256
    du = (word[:, :, 1] - u_exact + 128) % 256 - 128
    print('angle byte 1 - (256 theta / (4096 w) + R / 256): mean %.3f, sd %.3f; R > 40: mean %.3f, sd %.3f' % (
        du.mean(), du.std(), du[rr].mean(), du[rr].std()))
    # with the offsets of the notes: R - 1.6 and u - 0.5 inside the floor
    u2 = np.floor((256 * th / (4096 * w) + Rc / 256) - 0.0) % 256
    print('floor form of the angle: %.1f%% of the pixels equal' % (100 * (u2 == word[:, :, 1]).mean()))
    np.savez_compressed(os.path.join(HERE, 'runs', 'tunnel_fit.npz'), Rc=Rc, th=th, dR=dR, dd=dd, du=du)


if __name__ == '__main__':
    main()
