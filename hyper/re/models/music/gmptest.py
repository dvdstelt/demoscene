"""Check the port's GMP (midas07.Gmp: playRow, tickCommands, update, every command, the volume column, envelopes with
sustain and loops, fadeout, auto-vibrato) against HYPER.exe's own gmpPlay (0x41f28c), run in unicorn on snapshot f432's
memory (the song set up by gmpPlaySong, before its first tick) with made-up patterns and instruments: Hypermmx.xm
uses few of the commands and no envelope sustain, loop, fadeout or auto-vibrato, so the capture does not exercise them.

Per test: Amiga or linear frequencies, one random pattern (64 rows, 6 channels: notes, key offs, instruments 1..8, the volume column 0x00..0xff,
commands 1..0x21 with random info) that every order plays; instruments 1..8 get random volume / panning envelopes
(2..12 points, sustain, loops), fadeout, auto-vibrato and sample volume / panning / finetune / relative note. Both
sides then run the same number of ticks; the sound device's calls (every call through the device structure, the
timer's update-rate callback and the sync callback, with their arguments) and, after every tick, the 36 fields of
each channel, the per-command info memory, and the handle's position, pattern, row, speed, tick, pattern delay,
global volume and tempo must be equal.

usage (inside the toolbox, from hyper/re/models/music): python3 gmptest.py ../../snaps/f432.snap [tests] [ticks]
"""
import copy
import os
import pickle
import random
import struct
import sys

import unicorn
from unicorn import x86_const as X

import midas07 as midas
import player
import snapcheck

STUB, FAKE_SD, AREA, STACK, SENTINEL = 0x3820000, 0x3810000, 0x3800000, 0x3830000, 0x3840000
SD_NAMES = {0x68: 'PlaySound', 0x6c: 'ReleaseSound', 0x70: 'StopSound', 0x74: 'SetRate', 0x7c: 'SetVolume',
            0x84: 'SetSample', 0x8c: 'SetPosition', 0x98: 'SetPanning', 0xac: 'SetUpdRate'}
NARGS = {'SetUpdRate': 1, 'StopSound': 1, 'ReleaseSound': 1}


class LogSD:
    """The port's side of the device: records the calls as the stubs record the original's."""

    def __init__(self, log):
        self.log = log

    def play_sound(self, ch, rate):
        self.log.append(('PlaySound', ch, rate))
        return 0

    def release_sound(self, ch):
        self.log.append(('ReleaseSound', ch))

    def stop_sound(self, ch):
        self.log.append(('StopSound', ch))

    def set_rate(self, ch, rate):
        self.log.append(('SetRate', ch, rate))

    def set_volume(self, ch, v):
        self.log.append(('SetVolume', ch, v & 0xffffffff))

    def set_sample(self, ch, h):
        self.log.append(('SetSample', ch, h))
        return 0

    def set_position(self, ch, pos):
        self.log.append(('SetPosition', ch, pos & 0xffffffff))

    def set_panning(self, ch, p):
        self.log.append(('SetPanning', ch, p & 0xffffffff))

    def set_upd_rate(self, r):
        self.log.append(('SetUpdRate', r))


def random_env(rng):
    n = rng.randint(2, 12)
    x = 0
    raw = b''
    for k in range(12):
        raw += struct.pack('<HH', x, rng.randint(0, 64))
        x += rng.choice((1, 2, 3, 5, 8, 13))
    sus = rng.choice((0xff, 0xff, rng.randrange(n)))
    if rng.random() < 0.6:
        ls = rng.randrange(n)
        le = rng.randrange(ls, n)
        if ls == le:
            ls = le = 0xff                      # the loader's rule: loop start = end -> no loop
    else:
        ls = le = 0xff
    return midas.make_env(n, sus, ls, le, raw)


def random_pattern(rng, nchan, ninst):
    out = bytearray()
    for r in range(64):
        for c in range(nchan):
            if rng.random() < 0.35:
                continue
            flag = 0
            body = b''
            if rng.random() < 0.6:
                flag |= 0x20
                u = rng.random()
                note = 0xfe if u < 0.1 else 0xff if u < 0.2 else (rng.randint(1, 7) << 4) | rng.randrange(12)
                inst = rng.randrange(ninst) if rng.random() < 0.6 else 0xff
                body += bytes((note, inst))
            if rng.random() < 0.4:
                flag |= 0x40
                body += bytes((rng.randint(0, 0x40) if rng.random() < 0.5 else rng.randint(0x41, 0xff),))
            if rng.random() < 0.6:
                flag |= 0x80
                cmd = rng.randint(1, 0x21)
                info = rng.choice((0, rng.randint(0, 255), rng.randint(0, 15)))
                if cmd == 0xf:
                    info = rng.randint(1, 4) if rng.random() < 0.95 else 0
                if cmd == 0x10:
                    info = rng.randint(0x20, 0xff)
                if cmd in (0x13, 0x14, 0x15, 0x18, 0x19, 0x1a):  # E commands: info 0..15
                    info &= 0xf
                if cmd == 0x1a:
                    info &= 3
                if cmd in (0x1f, 0x20):
                    info &= 0xf
                if cmd == 0xc:
                    info = rng.randrange(60)
                if cmd == 0xe:                  # a BCD row past the pattern's 64 would read past its data
                    r = rng.randrange(64)
                    info = rng.choice((0, ((r // 10) << 4) | (r % 10), rng.randint(0x64, 255)))
                body += bytes((cmd, info))
            if flag:
                out += bytes((flag | c,)) + body
        out.append(0)
    return bytes(out)


def main():
    snap = sys.argv[1]
    tests = int(sys.argv[2]) if len(sys.argv) > 2 else 100
    ticks = int(sys.argv[3]) if len(sys.argv) > 3 else 400
    s = pickle.load(open(snap, 'rb'))
    mem = s['mem']
    mu = unicorn.Uc(unicorn.UC_ARCH_X86, unicorn.UC_MODE_32)
    size = (max(len(mem), SENTINEL + 0x10000) + 0xfff) & ~0xfff
    mu.mem_map(0, size)
    mu.mem_write(0, bytes(mem))
    rd32 = lambda a: struct.unpack('<I', bytes(mu.mem_read(a, 4)))[0]
    wr32 = lambda a, v: mu.mem_write(a, struct.pack('<I', v & 0xffffffff))
    wr8 = lambda a, v: mu.mem_write(a, bytes((v & 0xff,)))

    h = rd32(0x56a834)
    mod = rd32(h + 4)
    nch = rd32(h + 0x30)
    chans = rd32(h + 0x48)
    inss = rd32(mod + 0x40)
    pats = rd32(mod + 0x44)
    npat = rd32(mod + 0x30)
    sd = rd32(0x56a91c)
    # the device: a copy of the GUS structure whose calls go to stubs (xor eax, eax; ret) that log their arguments
    mu.mem_write(FAKE_SD, bytes(mu.mem_read(sd, 0xc0)))
    for off in range(0x30, 0xb8, 4):
        wr32(FAKE_SD + off, STUB + off)
        mu.mem_write(STUB + off, b'\x31\xc0\xc3')
    wr32(0x56a91c, FAKE_SD)
    wr32(0x56a920, STUB + 0x100)                      # the timer's tmrSetUpdRate
    mu.mem_write(STUB + 0x100, b'\x31\xc0\xc3')
    wr32(h + 0x50, STUB + 0x104)                      # the demo's sync callback
    mu.mem_write(STUB + 0x104, b'\x31\xc0\xc3')
    calls = []

    def hook(uc, addr, size, _):
        esp = uc.reg_read(X.UC_X86_REG_ESP)
        a = struct.unpack('<3I', bytes(uc.mem_read(esp + 4, 12)))
        off = addr - STUB
        if off & 3:
            return                                    # the stub's ret
        if off == 0x100:
            calls.append(('updRate', a[0]))
        elif off == 0x104:
            calls.append(('sync', a[0], a[1], a[2]))
        else:
            name = SD_NAMES.get(off, '+%#x' % off)
            calls.append((name,) + a[:NARGS.get(name, 2)])
    mu.hook_add(unicorn.UC_HOOK_CODE, hook, begin=STUB, end=STUB + 0x104)

    # what the tests change: saved once, restored before each test
    regions = [(h, 0x58), (rd32(h + 0x4c), 0x1c), (chans, nch * 0x74), (0x56a900, 0x30), (pats, npat * 4)]
    ninst = 8
    for i in range(ninst):
        regions.append((rd32(inss + 4 * i), 0x3c + 0x54))
    saved = [(a, bytes(mu.mem_read(a, n))) for a, n in regions]

    sd0 = midas.GusDevice(midas.Gf1Port())
    base = midas.load_xm(os.path.join(player.ORIG, 'Hypermmx.xm'), sd0)
    rng = random.Random(7)
    fails = 0
    total = 0
    errors = 0
    seen = {}
    rows_run = 0
    for test in range(tests):
        for a, b in saved:
            mu.mem_write(a, b)
        m = copy.deepcopy(base)
        m['linear'] = rng.random() < 0.5              # module +0x48 bit 3: linear frequencies (the song: Amiga)
        wr32(mod + 0x48, 8 if m['linear'] else 0)
        # the pattern every order plays
        data = random_pattern(rng, nch, ninst)
        pa = AREA
        mu.mem_write(pa, struct.pack('<II', len(data), 64) + data + bytes(16))
        for k in range(npat):
            wr32(pats + 4 * k, pa)
        pat = {'rows': 64, 'data': data}
        m['patterns'] = [pat] * len(m['patterns'])
        # instruments 1..8: envelopes, fadeout, auto-vibrato, sample volume, panning, finetune, relative note
        for i in range(ninst):
            ia = rd32(inss + 4 * i)
            ins = m['instruments'][i]
            for k, attr in enumerate(('volenv', 'panenv')):
                env = random_env(rng) if rng.random() < 0.8 else None
                setattr(ins, attr, env)
                ea = AREA + 0x8000 + 0x100 * (2 * i + k)
                if env is None:
                    wr32(ia + 0x28 + 4 * k, 0)
                else:
                    mu.mem_write(ea, env['raw'] + bytes(0x100 - len(env['raw'])))
                    wr32(ia + 0x28 + 4 * k, ea)
            ins.fadeout = rng.choice((0, 0x100, 0x800, 0x2000))
            wr32(ia + 0x30, ins.fadeout)
            if rng.random() < 0.6:
                ins.vibtype, ins.vibsweep = rng.randrange(4), rng.choice((0, 0, rng.randint(1, 255)))
                ins.vibdepth, ins.vibrate = rng.randint(0, 15), rng.randint(0, 63)
            else:
                ins.vibtype = ins.vibsweep = ins.vibdepth = ins.vibrate = 0
            mu.mem_write(ia + 0x34, bytes((ins.vibtype, ins.vibsweep, ins.vibdepth, ins.vibrate)))
            sm = ins.samples[0]
            sm.volume, sm.panning = rng.randint(0, 64), rng.randint(0, 255)
            sm.finetune, sm.relnote = rng.randint(-128, 127), rng.randint(-24, 24)
            sa = ia + 0x3c
            wr32(sa + 0x40, sm.volume)
            wr32(sa + 0x44, sm.panning)
            wr32(sa + 0x48, sm.relnote)
            wr32(sa + 0x4c, sm.finetune)
        log = []
        g = midas.Gmp(m, LogSD(log))
        g.play_song()
        log.clear()
        g.upd_funct = lambda r: log.append(('updRate', r))
        g.sync_cb = lambda v, pos, row: log.append(('sync', v, pos, row))
        for t in range(ticks):
            calls.clear()
            log.clear()
            mu.reg_write(X.UC_X86_REG_ESP, STACK)
            wr32(STACK, SENTINEL)
            mu.emu_start(0x41f28c, SENTINEL)
            err = mu.reg_read(X.UC_X86_REG_EAX)
            perr = None
            try:
                g.play()
            except ValueError as e:
                perr = str(e)
            total += 1
            for x in log:
                seen[x[0]] = seen.get(x[0], 0) + 1
            if g.tick == 0:
                rows_run += 1
            if err or perr:
                errors += 1
                if not (err and perr):
                    fails += 1
                    print('test %d tick %d: original error %#x, port %s' % (test, t, err, perr))
                break
            diffs = []
            if calls != log:
                diffs.append('calls: original %s\n      port     %s' % (calls, log))
            for i, c in enumerate(g.ch):
                b = chans + i * 0x74
                for off, n, name in snapcheck.CHANNEL:
                    got = int.from_bytes(bytes(mu.mem_read(b + off, n)), 'little')
                    want = getattr(c, name) & ((1 << (8 * n)) - 1)
                    if got != want:
                        diffs.append('channel %d +%#x %s: original %#x port %#x' % (i, off, name, got, want))
                im = list(mu.mem_read(b + 0x1c, 0x22))
                if im != c.infomem:
                    diffs.append('channel %d info memory: original %s port %s' % (i, im, c.infomem))
            for off, name in snapcheck.HANDLE:
                got = midas.s32(rd32(h + off))
                if got != getattr(g, name):
                    diffs.append('handle %s: original %d port %d' % (name, got, getattr(g, name)))
            if mu.mem_read(h + 0x46, 1)[0] != g.gv:
                diffs.append('global volume: original %d port %d' % (mu.mem_read(h + 0x46, 1)[0], g.gv))
            if rd32(0x56a924) != g.tempo_global:
                diffs.append('tempo: original %d port %d' % (rd32(0x56a924), g.tempo_global))
            if diffs:
                fails += 1
                if fails > 6:
                    break
                print('test %d tick %d (order %d row %d):' % (test, t, g.pos, g.row))
                for d in diffs[:12]:
                    print('   ', d)
                break
    print('%d tests, %d ticks (%d rows), %d ended by a player error on both sides: %d tests differ' % (
        tests, total, rows_run, errors, fails))
    print('calls compared:', ', '.join('%s %d' % kv for kv in sorted(seen.items())))


if __name__ == '__main__':
    main()
