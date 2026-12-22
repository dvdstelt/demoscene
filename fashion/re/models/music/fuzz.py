"""Compares the port of the player with the original's code on modules the song does not have: random events (every effect
and volume column value, key offs, instruments without notes) and random envelopes, loops, fadeouts, pans and finetunes.

The original: main's code in unicorn, with the module's memory of a snapshot of the headless run (snaps/part_03.snap). The
start 0x6132 and then the interrupt handler's part for timer 2 (the three register writes and the tick 0x64e9), with
[0x5dff] = 0. Segments are flat with near pointer = linear address, so the two loads of ds and es in 0x64e9 are taken out.
The port: runs/playvrf (playvrf.cpp) on the same module as a VRF file. Both logs have every register write and the
position after every tick. The volume that register 0x89 returns is where the last ramp ended.

One difference is evened out: a slide past the ends of the frequency table reads other memory in the original and the
table's last entry in the port, so here the original's index is limited in the same way (the song never gets there).

usage (toolbox): python3 -B fuzz.py [TESTS] [TICKS] [SEED]
"""
import os
import pickle
import random
import struct
import subprocess
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_32, UC_HOOK_CODE, UC_HOOK_INSN
from unicorn.x86_const import (UC_X86_INS_IN, UC_X86_INS_OUT, UC_X86_REG_EAX, UC_X86_REG_ESP)

import vrf

HERE = os.path.dirname(os.path.abspath(__file__))
RE = os.path.join(HERE, '..', '..')
EXE = os.path.join(RE, '..', 'original', 'FASHION.EXE')
RUNS = os.path.join(HERE, 'runs')
C32 = 0x10000
BASE = 0x240
STACK = 0xf00000
RETURN = 0xf10000
VOICE16 = {1, 2, 3, 4, 5, 9, 0xa, 0xb}


class Original:
    """main's player in unicorn"""
    def __init__(self, mem):
        self.uc = Uc(UC_ARCH_X86, UC_MODE_32)
        self.uc.mem_map(0, 0x1000000)
        self.uc.mem_write(0, mem[C32:])
        image = open(os.path.join(RE, 'unpacked', 'fashion_img.bin'), 'rb').read()
        self.uc.mem_write(0x1f370, image[0x1f370:0x1f370 + 0x9000])     # not scaled yet: 0x6132 does that
        self.uc.mem_write(0x64e9, b'\x90' * 11)                         # mov ax, cs:[0x1e]; mov ds, eax; mov es, eax
        self.uc.hook_add(UC_HOOK_INSN, self.out, None, 1, 0, UC_X86_INS_OUT)
        self.uc.hook_add(UC_HOOK_INSN, self.inp, None, 1, 0, UC_X86_INS_IN)
        self.uc.hook_add(UC_HOOK_CODE, self.lookup, None, 0x6ec4, 0x6ec4)
        self.log, self.tick, self.voice, self.reg = [], 0, 0, 0
        self.ramp = [[0, 0, 0] for _ in range(32)]                      # low, high, current
        self.dword = lambda a: struct.unpack('<I', self.uc.mem_read(a, 4))[0]

    def lookup(self, uc, address, size, _):
        uc.reg_write(UC_X86_REG_EAX, min(max(uc.reg_read(UC_X86_REG_EAX), 64), 63 + 0x2400))

    def write(self, reg, value):
        self.log.append('%d v%d r%02x %x' % (self.tick, self.voice, reg, value))
        r = self.ramp[self.voice]
        if reg == 7: r[0] = value
        elif reg == 8: r[1] = value
        elif reg == 9: r[2] = value >> 8
        elif reg == 0xd and not value & 3: r[2] = r[0] if value & 0x40 else r[1]

    def out(self, uc, port, size, value, _):
        p = port - BASE
        if p == 0x102: self.voice = value & 31
        elif p == 0x103: self.reg = value & 0xff
        elif p == 0x104 and size == 2: self.write(self.reg, value & 0xffff)
        elif p == 0x105: self.write(self.reg, value & 0xff)
        elif p != 8: self.log.append('%d p%03x %x' % (self.tick, port, value))

    def inp(self, uc, port, size, _):
        return self.ramp[self.voice][2] << 8 if port - BASE == 0x104 and self.reg == 0x89 else 0

    def call(self, address):
        self.uc.mem_write(STACK, struct.pack('<I', RETURN))
        self.uc.reg_write(UC_X86_REG_ESP, STACK)
        self.uc.emu_start(address, RETURN)

    def start(self):
        self.call(0x6132)
        self.uc.mem_write(0x5dff, b'\0')

    def interrupt(self):
        self.tick += 1
        self.write(0x47, self.uc.mem_read(0x5e04, 1)[0])
        self.write(0x45, 0)
        self.write(0x45, 8)
        self.call(0x64e9)
        p = self.uc.mem_read(0x63fe, 8)
        self.log.append('%d pos %d %d %d %d' % (self.tick, p[0], p[1], p[6], p[7]))


def random_event(rnd, m):
    note = rnd.choice([0, 0, 0, 0xff, rnd.randint(30, 80), rnd.randint(30, 80)])
    instrument = rnd.choice([0, 0, rnd.randint(1, m.instruments)])
    effect = rnd.choice([0, 1, 2, 3, 5, 9, 0xa, 0xb, 0xc, 0xd, 0xe, 0xe, 0xe, 0xf, rnd.randint(0, 40)])
    param = rnd.choice([0, rnd.randint(0, 255)])
    if effect in (1, 2) and rnd.random() < .9: param = rnd.randint(0, 9)
    elif effect in (0xb, 0xd):
        param = rnd.randint(0, 60)
        if rnd.random() < .8: effect = 0
    elif effect == 0xf: param = rnd.choice([rnd.randint(1, 5), rnd.randint(0x20, 255)])
    elif effect == 0xe and param >> 4 == 6 and rnd.random() < .8: param = 0x91
    column = rnd.choice([0, 0, rnd.randint(0, 255)])
    return bytes((note, instrument, effect, param, column))


def random_instrument(rnd, ins):
    ins = bytearray(ins)
    for points in (0x101, 0x131):
        x = 0
        for i in range(12):
            struct.pack_into('<HH', ins, points + 4 * i, x, rnd.randint(0, 64))
            x += rnd.randint(1, 9)
    for at in (0x161, 0x162):
        ins[at] = rnd.randint(1, 12)
    for at, n in ((0x163, 0x161), (0x164, 0x161), (0x165, 0x161), (0x166, 0x162), (0x167, 0x162), (0x168, 0x162)):
        ins[at] = rnd.randint(0, ins[n] - 1)
    ins[0x169] = rnd.randint(0, 0x7f)
    struct.pack_into('<H', ins, 0x16e, rnd.choice([0, rnd.randint(1, 4000)]))
    return bytes(ins)


def random_module(rnd, file, m):
    """the song's file with other events, orders, instruments and sample headers; the sizes stay"""
    d = bytearray(file)
    at = 0x18 + 0x16 + 8
    struct.pack_into('<%dH' % (m.orders * m.channels), d, at,
                     *[rnd.randint(0, len(m.tracks) - 5) for _ in range(m.orders * m.channels)])
    at += 2 * m.orders * m.channels + 2
    for i in range(len(m.events)):
        d[at + 5 * i:at + 5 * i + 5] = random_event(rnd, m)
    at += 5 * len(m.events) + 2
    for i in range(len(m.tracks) * 64):
        struct.pack_into('<H', d, at + 2 * i, rnd.randrange(len(m.events)))
    at += 128 * len(m.tracks)
    for i in range(m.instruments):
        d[at:at + 0x170] = random_instrument(rnd, d[at:at + 0x170])
        at += 0x170
    at += 2
    for i in range(len(m.sample)):
        struct.pack_into('<BbB', d, at + 0xc, rnd.randint(0, 64), rnd.randint(-128, 127), rnd.randint(0, 255))
        d[at + 0xf] = rnd.choice([0, 1, 3])
        at += 0x11
    return bytes(d)


def load_into(o, m):
    """puts the module where main's loader has put the song (0x3a4a)"""
    for i, order in enumerate(m.order):
        o.uc.mem_write(0x1556 + 0x40 * i, struct.pack('<%dH' % m.channels, *order))
    o.uc.mem_write(o.dword(0x39da), b''.join(m.events))
    o.uc.mem_write(o.dword(0x39e2), b''.join(struct.pack('<64H', *t) for t in m.tracks))
    for i, ins in enumerate(m.instrument):
        o.uc.mem_write(o.dword(0x35d6 + 4 * i), ins)
    for i, s in enumerate(m.sample):
        o.uc.mem_write(o.dword(0x37d6 + 4 * i), struct.pack('<IIIBbBBbI', *s, m.address[i]))


def main():
    tests, ticks, seed = (int(a) for a in (sys.argv[1:] + ['20', '300', '1'][len(sys.argv) - 1:]))
    os.makedirs(RUNS, exist_ok=True)
    snapshot = pickle.load(open(os.path.join(RE, 'snaps', 'part_03.snap'), 'rb'))['mem']
    file = open(vrf.FILE, 'rb').read()
    song = vrf.Module(file)
    total = compared = bad = 0
    for t in range(tests):
        rnd = random.Random(seed * 1000 + t)
        data = random_module(rnd, file, song)
        path = os.path.join(RUNS, 'fuzz%d.vrf' % seed)
        open(path, 'wb').write(data)
        o = Original(snapshot)
        load_into(o, vrf.Module(data))
        o.start()
        while o.tick < ticks:
            o.interrupt()
        good = len(o.log)
        port = subprocess.run([os.path.join(RUNS, 'playvrf'), EXE, path, str(o.tick)], capture_output=True, text=True).stdout.splitlines()
        n = next((i for i in range(good) if i >= len(port) or port[i] != o.log[i]), good)
        total += good
        compared += o.tick
        if n < good:
            bad += 1
            print('test %d: line %d of %d (tick %s): the original has %r, the port %r' % (
                t, n, good, o.log[n].split()[0], o.log[n], port[n] if n < len(port) else '(end)'))
    print('%d tests, %d ticks, %d lines compared, %d tests with a difference' % (tests, compared, total, bad))


if __name__ == '__main__':
    main()
