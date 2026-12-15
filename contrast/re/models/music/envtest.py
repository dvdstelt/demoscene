"""Check the port's envelope code (midas.Gmp.update / envelope, notes-music.md 4.3) against CONTRAST.EXE's own update
routine (0x1de38), run in unicorn on snapshot f19's memory with made-up envelopes: CONTRAST.XM has none, so the
capture does not exercise them.

Per test: random volume and panning envelopes (2..12 points, random sustain / loop or none, all 12 points filled),
random fadeout, volume and panning; the channel starts as playRow's instrument byte leaves it (0x1e540.., with the
sustain-0 rule of 0x1e6d3); a key off (newNote: key off 1, both hold flags 0) at a random tick or never. Each tick runs
the original update with the sound device's SetVolume (+0x7c) and SetPanning (+0x98) replaced by a stub that records
their arguments, and the port's update; the values passed to the device and the channel's envelope fields must be
equal.

Then playRow (0x1e220) reads a row with an instrument byte, for sustain points 0 / 1 / none on both envelopes: the
envelope fields must be reset as midas.Gmp.play_row resets them.

usage: python3 envtest.py ../../snaps/f19.snap [tests] [ticks]      (1000 x 250: about a minute)
"""
import pickle
import random
import struct
import sys

import unicorn
from unicorn import x86_const as X

import midas

STUB, FAKE_SD, ENV_AREA, STACK, SENTINEL = 0x3820000, 0x3810000, 0x3800000, 0x3830000, 0x3840000


def main():
    snap = sys.argv[1]
    tests = int(sys.argv[2]) if len(sys.argv) > 2 else 300
    ticks = int(sys.argv[3]) if len(sys.argv) > 3 else 160
    s = pickle.load(open(snap, 'rb'))
    mem = s['mem']
    mu = unicorn.Uc(unicorn.UC_ARCH_X86, unicorn.UC_MODE_32)
    mu.mem_map(0, len(mem))
    mu.mem_write(0, mem)
    rd32 = lambda a: struct.unpack('<i', bytes(mu.mem_read(a, 4)))[0]
    wr32 = lambda a, v: mu.mem_write(a, struct.pack('<i', v))
    wr8 = lambda a, v: mu.mem_write(a, bytes((v & 0xff,)))
    rd8 = lambda a: mu.mem_read(a, 1)[0]

    h = rd32(0x698dc)
    mod = rd32(h + 4)
    gv = rd8(mod + 0x35)
    nch = rd32(h + 0x30)
    chans = rd32(h + 0x44)
    ins0 = rd32(rd32(mod + 0x40))
    # the device: a copy of the GUS structure with SetVolume / SetPanning pointing at a stub (xor eax, eax; ret)
    sd = rd32(0x698e0)
    mu.mem_write(FAKE_SD, bytes(mu.mem_read(sd, 0xc0)))
    for off in range(0x30, 0xc0, 4):                 # every other device call: does nothing, returns 0
        if 0x10000 <= rd32(FAKE_SD + off) < 0x30000:
            wr32(FAKE_SD + off, STUB + 0x20)
    wr32(FAKE_SD + 0x7c, STUB)
    wr32(FAKE_SD + 0x98, STUB + 0x10)
    mu.mem_write(STUB, b'\x31\xc0\xc3')
    mu.mem_write(STUB + 0x10, b'\x31\xc0\xc3')
    mu.mem_write(STUB + 0x20, b'\x31\xc0\xc3')
    wr32(0x698e0, FAKE_SD)
    calls = []

    def hook(uc, addr, size, _):
        if addr not in (STUB, STUB + 0x10):
            return
        esp = uc.reg_read(X.UC_X86_REG_ESP)
        ch, v = struct.unpack('<ii', bytes(uc.mem_read(esp + 4, 8)))
        if ch == 0:
            calls.append(('vol' if addr == STUB else 'pan', v))
    mu.hook_add(unicorn.UC_HOOK_CODE, hook, begin=STUB, end=STUB + 0x10)
    for k in range(1, nch):                          # the other channels: no instrument
        wr32(chans + 0x50 * k + 4, -1)
        wr8(chans + 0x50 * k + 0x20, 0)
        wr8(chans + 0x50 * k + 0x21, 0x80)

    rng = random.Random(1)
    fails = 0
    for test in range(tests):
        envs = []
        for e in range(2):
            n = rng.randint(2, 12)
            x, pts = 0, []
            for k in range(12):
                pts.append((x, rng.randint(0, 64)))
                x += rng.choice((1, 2, 3, 5, 8, 13, 20))
            sus = rng.choice((0xff, rng.randrange(n)))
            if rng.random() < 0.5:
                ls = rng.randrange(n)
                le = rng.randrange(ls, n)
            else:
                ls = le = 0xff
            envs.append(midas.make_env(n, sus, (ls, le), pts))
            a = ENV_AREA + 0x1000 * e                 # zeros after the points, as midas.env_x reads them
            mu.mem_write(a, bytes(0x1000))
            mu.mem_write(a, envs[-1]['raw'])
        fadeout = rng.choice((0, 0x80, 0x400, 0x1000))
        wr32(ins0 + 0x28, ENV_AREA)
        wr32(ins0 + 0x2c, ENV_AREA + 0x1000)
        wr32(ins0 + 0x30, fadeout)
        ins = midas.Instrument()
        ins.volenv, ins.panenv, ins.fadeout = envs[0], envs[1], fadeout
        vol2, pan = rng.randint(0, 64), rng.randint(0, 255)
        keyoff_at = rng.choice((None, rng.randrange(ticks)))
        # the channel as playRow's instrument byte leaves it
        c = midas.Channel(0)
        c.inst, c.vol2, c.pan = 0, vol2, pan
        c.vpt = c.ppt = 1
        c.vhold = c.phold = 0
        c.vnew = c.pnew = 1
        c.fade = 0x10000
        c.release = 0
        if envs[0]['sus'] == 0:
            c.vhold = 1
        if envs[1]['sus'] == 0:
            c.phold = 1
        a = chans
        wr32(a + 4, 0)
        wr8(a + 0x20, vol2)
        wr8(a + 0x21, pan)
        for off, v in ((0x22, c.vpt), (0x23, c.ppt), (0x40, c.vhold), (0x41, c.vnew), (0x42, c.phold),
                       (0x43, c.pnew), (0x44, 0)):
            wr8(a + off, v)
        for off in (0x24, 0x28, 0x2c, 0x30, 0x34, 0x38):
            wr32(a + off, 0)
        wr32(a + 0x3c, 0x10000)
        g = object.__new__(midas.Gmp)
        g.m = {'gv': gv}
        g.chans = [c]
        g.cur = c
        got = []

        class SD:
            def set_volume(self, ch, v):
                got.append(('vol', v))

            def set_panning(self, ch, v):
                got.append(('pan', v))
        g.sd = SD()
        g.ins = lambda i: ins
        midas.CUR_TYPE[0] = 3
        for t in range(ticks):
            if t == keyoff_at:                       # newNote's key off
                c.release, c.vhold, c.phold = 1, 0, 0
                wr8(a + 0x44, 1)
                wr8(a + 0x40, 0)
                wr8(a + 0x42, 0)
            calls.clear()
            got.clear()
            mu.reg_write(X.UC_X86_REG_ESP, STACK)
            wr32(STACK, SENTINEL)
            mu.reg_write(X.UC_X86_REG_EAX, h)
            mu.emu_start(0x1de38, SENTINEL)
            g.update()
            fields = {'vpt': rd8(a + 0x22), 'ppt': rd8(a + 0x23), 'vpos': rd32(a + 0x24), 'vval': rd32(a + 0x28),
                      'vdelta': rd32(a + 0x2c), 'ppos': rd32(a + 0x30), 'pval': rd32(a + 0x34),
                      'pdelta': rd32(a + 0x38), 'fade': rd32(a + 0x3c), 'vhold': rd8(a + 0x40),
                      'vnew': rd8(a + 0x41), 'phold': rd8(a + 0x42), 'pnew': rd8(a + 0x43)}
            mine = {k: getattr(c, k) for k in fields}
            if calls != got or fields != mine:
                fails += 1
                print('test %d tick %d: original %s %s\n  port %s %s' % (test, t, calls, fields, got, mine))
                break
    print('%d tests of %d ticks: %d differ' % (tests, ticks, fails))

    # playRow's instrument byte (0x1e540.., 0x1e6d3): a row with a note and instrument 0 on channel 0, the channel's
    # envelope fields filled with junk first; afterwards they must be as the port's play_row leaves them
    row = ENV_AREA + 0x4000
    mu.mem_write(row, bytes((0x20, 0x40, 0x00, 0x00)))    # channel 0: note C-4, instrument 0; end of row
    bad = 0
    for sv in (0, 1, 0xff):
        for sp in (0, 2, 0xff):
            for e, sus in ((0, sv), (1, sp)):
                env = midas.make_env(4, sus, (0xff, 0xff), [(k * 4, 32) for k in range(12)])
                mu.mem_write(ENV_AREA + 0x1000 * e, env['raw'])
            for off in range(0x22, 0x45):
                wr8(a + off, 0x5a)
            wr32(h + 8, row)                                 # the pattern data pointer: read the row from here
            wr32(h + 0x14, 0)
            wr32(h + 0x2c, 0)
            mu.reg_write(X.UC_X86_REG_ESP, STACK)
            wr32(STACK, SENTINEL)
            mu.reg_write(X.UC_X86_REG_EAX, h)
            mu.emu_start(0x1e220, SENTINEL)
            want = {0x22: 1, 0x23: 1, 0x40: int(sv == 0), 0x41: 1, 0x42: int(sp == 0), 0x43: 1, 0x44: 0}
            have = {off: rd8(a + off) for off in want}
            if have != want or rd32(a + 0x3c) != 0x10000:
                bad += 1
                print('instrument byte, sustain %#x / %#x: original %s fade %#x, port %s' % (
                    sv, sp, have, rd32(a + 0x3c), want))
    print('instrument byte: 9 sustain combinations, %d differ' % bad)


if __name__ == '__main__':
    main()
