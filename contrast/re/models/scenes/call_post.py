"""Call the program's own routines 0x100b5 (distortion), 0x145f4 (line) and 0x169b0 (feedback) in unicorn on test
data and compare them with post.py's models.

The program state comes from a snapshot (any: the routines only read the globals set here); the tables they need
are written into free memory (the sine and envelope tables from post.py, checked separately against the program's
own by check_tables.py; part 7's block and fade tables likewise).

usage: python3 call_post.py SNAP [--n 20]
"""
import argparse
import pickle
import struct

import numpy as np
from unicorn import Uc, UC_ARCH_X86, UC_MODE_32
from unicorn.x86_const import (UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EDX, UC_X86_REG_ESP,
                               UC_X86_REG_EIP)

import post

RAM = 0x4000000
FREE = 0x3000000          # scratch area for the test buffers (above everything the program uses)
STACK = 0x2ff0000
SENT = 0x7ffe0


class Prog:
    def __init__(self, snap):
        s = pickle.load(open(snap, 'rb'))
        self.mu = Uc(UC_ARCH_X86, UC_MODE_32)
        self.mu.mem_map(0, RAM)
        self.mu.mem_write(0, s['mem'])
        self.mu.context_restore(s['ctx'])
        self.mu.mem_write(SENT, b'\xf4')            # hlt (never reached: emulation stops at SENT)
        self.alloc_at = FREE

    def alloc(self, n):
        a = self.alloc_at
        self.alloc_at += (n + 0xfff) & ~0xfff
        return a

    def w32(self, a, v): self.mu.mem_write(a, struct.pack('<i' if v < 0 else '<I', v))
    def put(self, a, arr): self.mu.mem_write(a, np.ascontiguousarray(arr).tobytes())
    def get(self, a, n): return np.frombuffer(bytes(self.mu.mem_read(a, n)), np.uint8).copy()

    def call(self, addr, eax=0, edx=0, ebx=0, ecx=0, stack=()):
        mu = self.mu
        sp = STACK
        for v in reversed(stack):
            sp -= 4
            self.w32(sp, v)
        sp -= 4
        self.w32(sp, SENT)
        mu.reg_write(UC_X86_REG_ESP, sp)
        for r, v in ((UC_X86_REG_EAX, eax), (UC_X86_REG_EDX, edx), (UC_X86_REG_EBX, ebx), (UC_X86_REG_ECX, ecx)):
            mu.reg_write(r, v & 0xffffffff)
        mu.emu_start(addr, SENT)
        assert mu.reg_read(UC_X86_REG_EIP) == SENT


def test_distort(p, rng, n):
    S = post.sine_table().astype('<i2')
    a_sin, a_ty, a_tx = p.alloc(2048), p.alloc(200), p.alloc(320)
    p.put(a_sin, S)
    p.put(a_ty, post.tab_y().astype(np.uint8))
    p.put(a_tx, post.tab_x().astype(np.uint8))
    src, dst = p.alloc(64000), p.alloc(64000)
    p.w32(0x6291c, a_sin); p.w32(0x62a5c, a_ty); p.w32(0x62908, a_tx)
    p.w32(0x62a64, src); p.w32(0x44e38, dst)
    bad = moved = 0
    for t in range(n):
        img = rng.integers(0, 256, 64000, dtype=np.uint8)
        amp = [0, 1, 63, 17][t] if t < 4 else int(rng.integers(0, 64))
        p0, p1 = int(rng.integers(0, 256)), int(rng.integers(0, 256))
        p.put(src, img)
        p.put(dst, np.zeros(64000, np.uint8))
        p.w32(0x628f4, amp); p.w32(0x62900, p0); p.w32(0x62904, p1)
        p.call(0x100b5)
        got = p.get(dst, 64000)
        want = post.distort(img, amp, p0, p1).reshape(-1)
        d = int((got != want).sum())
        moved += int((got != img).sum())
        bad += d > 0
        if d:
            print('  distort amp %d p0 %d p1 %d: %d pixels different' % (amp, p0, p1, d))
    print('0x100b5: %d calls (random pictures, amp 0..63, random phases; %d pixels moved): %d different' % (
        n, moved, bad))


def test_line(p, rng, n):
    buf = p.alloc(0x14000)
    bad = drawn = 0
    for t in range(n):
        p.put(buf, np.zeros(0x14000, np.uint8))
        ref = np.zeros(0x14000, np.uint8)
        p.w32(0x44e38, buf + post.ORG)
        lines = []
        for k in range(30):
            r = int(rng.integers(0, 4))
            if r == 0:          # on screen
                v = [int(rng.integers(0, 320)), int(rng.integers(0, 200)), int(rng.integers(0, 320)), int(rng.integers(0, 200))]
            elif r == 1:        # far off screen (clipping)
                v = [int(rng.integers(-400, 720)), int(rng.integers(-300, 500)), int(rng.integers(-400, 720)), int(rng.integers(-300, 500))]
            elif r == 2:        # short
                x, y = int(rng.integers(0, 320)), int(rng.integers(0, 200))
                v = [x, y, x + int(rng.integers(-3, 4)), y + int(rng.integers(-3, 4))]
            else:               # near the edges
                v = [int(rng.integers(-5, 6)) + int(rng.integers(0, 2)) * 319, int(rng.integers(-5, 205)),
                     int(rng.integers(-20, 340)), int(rng.integers(-5, 6)) + int(rng.integers(0, 2)) * 199]
            col = int(rng.integers(1, 256))
            p.call(0x145f4, eax=v[0], edx=v[1], ebx=v[2], ecx=v[3], stack=(col,))
            post.line(ref, *v, col)
            lines.append(v)
        got = p.get(buf, 0x14000)
        d = int((got != ref).sum())
        drawn += int((got != 0).sum())
        bad += d > 0
        if d:
            print('  lines set %d: %d pixels different' % (t, d))
    print('0x145f4: %d sets of 30 lines (on screen, clipped, short, at the edges; %d pixels drawn): %d different' % (
        n, drawn, bad))


def test_feedback(p, rng, n):
    a_tab, a_blk = p.alloc(0x20000), p.alloc(0x500)
    p.put(a_tab, post.fade_table().astype('<u2'))
    p.put(a_blk, post.feedback_blocks().astype('<i4'))
    b1, b2 = p.alloc(0x14000), p.alloc(0x14000)
    p.w32(0x628e8, a_tab); p.w32(0x6290c, a_blk)
    bad = nz = 0
    for t in range(n):
        img = rng.integers(0, 128, 0x14000, dtype=np.uint8)       # indices below 128, as in part 7
        if t == 0:
            img[:] = 127
        p.put(b1, img)
        p.put(b2, np.zeros(0x14000, np.uint8))
        # 0x169b0: [0x44e38] = [0x628ec]; [0x628ec] = [0x628f0]; [0x628f0] = old [0x628ec]; then it reads
        # [0x628ec] and writes [0x628f0]: the picture to read must be in [0x628f0] before the call
        p.w32(0x628f0, b1 + post.ORG)
        p.w32(0x628ec, b2 + post.ORG)
        p.call(0x169b0)
        got = p.get(b2, 0x14000)
        want = post.feedback(img, dst=np.zeros(0x14000, np.uint8))
        d = int((got != want).sum())
        nz += int((got != 0).sum())
        bad += d > 0
        if d:
            print('  feedback %d: %d bytes different' % (t, d))
    print('0x169b0: %d random pictures (indices < 128; %d non-zero results): %d different' % (n, nz, bad))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('snap')
    ap.add_argument('--n', type=int, default=20)
    a = ap.parse_args()
    rng = np.random.default_rng(1996)
    p = Prog(a.snap)
    test_distort(p, rng, a.n)
    test_line(p, rng, a.n)
    test_feedback(p, rng, a.n)


if __name__ == '__main__':
    main()
