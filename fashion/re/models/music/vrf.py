"""Reads Fashion's module (overlay file 00, "Een Vaag Roulerende Mod", the VRF format of main's loader 0x3a4a) and prints
what is in it: the header, the order list, the instruments with their envelopes, the samples with their place in the
card's memory, and which effects and volume column commands the song uses (notes-music.md section 2).

usage (python3 -B, no packages needed):
  python3 vrf.py                 header, orders, instruments, samples, effects
  python3 vrf.py --order 0       the 64 rows of an order as text (note, instrument, volume column, effect)
  python3 vrf.py --played F      F = a .ticks file of the headless run: counts only the rows that run plays
"""
import argparse
import os
import struct
from collections import Counter

HERE = os.path.dirname(os.path.abspath(__file__))
FILE = os.path.join(HERE, '..', '..', 'unpacked', 'files', '00.bin')
NAMES = ['C-', 'C#', 'D-', 'D#', 'E-', 'F-', 'F#', 'G-', 'G#', 'A-', 'A#', 'B-']


class Module:
    def __init__(self, d):
        self.d = d
        self.p = 0
        self.signature = self.take(0x18)
        self.name = self.take(0x16)            # skipped by the loader
        (self.orders, self.instruments, chan, self.restart, self.speed, self.tempo) = struct.unpack('<HBBHBB', self.take(8))
        self.flag7, self.channels = chan >> 7, chan & 0x7f
        self.order = [struct.unpack('<%dH' % self.channels, self.take(2 * self.channels)) for _ in range(self.orders)]
        n, = struct.unpack('<H', self.take(2))
        self.events = [self.take(5) for _ in range(n)]
        n, = struct.unpack('<H', self.take(2))
        self.tracks = [struct.unpack('<64H', self.take(128)) for _ in range(n)]
        self.instrument = [self.take(0x170) for _ in range(self.instruments)]
        n, = struct.unpack('<H', self.take(2))
        self.sample = [struct.unpack('<IIIBbBBb', self.take(0x11)) for _ in range(n)]
        self.data_at = self.p
        at = 0
        self.address = []
        for s in self.sample:                  # 0x3d8c: every sample starts at the next multiple of 32 after the last
            at = ((at >> 5) + 1) << 5
            self.address.append(at)
            at += s[0]
        self.card_end = at
        self.p += sum(s[0] for s in self.sample)

    def take(self, n):
        r = self.d[self.p:self.p + n]
        self.p += n
        return r

    def event(self, order, row, ch):
        return self.events[self.tracks[self.order[order][ch]][row]]


def envelope(ins, pan):
    base, count = (0x131, ins[0x162]) if pan else (0x101, ins[0x161])
    return [struct.unpack_from('<HH', ins, base + 4 * i) for i in range(count)]


def note(n):
    return '...' if n == 0 else 'off' if n == 0xff else '%s%d' % (NAMES[(n - 1) % 12], (n - 1) // 12)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--order', type=int, action='append')
    ap.add_argument('--played')
    a = ap.parse_args()
    m = Module(open(FILE, 'rb').read())
    if a.order is not None:
        for o in a.order:
            print('order', o, 'tracks', m.order[o])
            for r in range(64):
                ev = [m.event(o, r, c) for c in range(m.channels)]
                print('%02d ' % r + ' | '.join('%s %02x %02x %x%02x' % (note(e[0]), e[1], e[4], e[2], e[3])
                                               if any(e) else '... .. .. ...' for e in ev))
        return
    print('signature', m.signature, 'name', m.name)
    print('orders', m.orders, 'instruments', m.instruments, 'channels', m.channels, 'flag', m.flag7, 'restart', m.restart,
          'speed', m.speed, 'tempo', m.tempo)
    print('events', len(m.events), 'tracks', len(m.tracks), 'samples', len(m.sample), 'sample data at', hex(m.data_at),
          'parsed', m.p, 'of', len(m.d), 'card memory up to', hex(m.card_end))
    for i, o in enumerate(m.order):
        print('order %3d (%02x):' % (i, i), o)
    print('\nsample: address length loopstart looplen vol fine pan type relnote')
    for i, s in enumerate(m.sample):
        print('%3d: %05x %6d %6d %6d %3d %4d %3d %02x %4d' % ((i, m.address[i]) + s))
    print('\ninstrument: byte 0, samples used by its note map, volume envelope, panning envelope, flags, fadeout')
    for i, ins in enumerate(m.instrument):
        used = sorted(set(ins[2:2 + 97]))
        print('%3d: b0 %02x map %s flags %02x fade %d' % (i + 1, ins[0], used, ins[0x169], struct.unpack_from('<H', ins, 0x16e)[0]))
        print('     vol', envelope(ins, 0), 'sustain', ins[0x163], 'loop', ins[0x164], ins[0x165])
        print('     pan', envelope(ins, 1), 'sustain', ins[0x166], 'loop', ins[0x167], ins[0x168], 'rest', ins[0x16a:0x16e].hex())
    rows = [(o, r) for o in range(m.orders) for r in range(64)]
    if a.played:
        rows, last = [], None
        for line in open(a.played):
            f = line.split()
            if f[0] == '#' or f[6] == 'init':
                continue
            pos = (int(f[2]), int(f[3]))       # the row counter is one past the row that sounds
            if pos != last:
                last = pos
                if pos[1]:
                    rows.append((pos[0], pos[1] - 1))
    eff, vol, notes, ins = Counter(), Counter(), Counter(), Counter()
    for o, r in rows:
        for c in range(m.channels):
            e = m.event(o, r, c)
            if e[2] or e[3]:
                eff['%x' % e[2] if e[2] != 14 else 'E%x' % (e[3] >> 4)] += 1
                if e[2] == 15:
                    eff['F%02x' % e[3]] += 1
                if e[2] in (0xb, 0xd) or e[2] == 14 and e[3] >> 4 in (6, 14):
                    print('order %d row %d channel %d: %x%02x' % (o, r, c, e[2], e[3]))
            if e[4]:
                vol['%x' % (e[4] >> 4)] += 1
            notes['off' if e[0] == 0xff else 'note' if e[0] else 'none'] += 1
            if e[1]:
                ins[e[1]] += 1
    print('\nrows', len(rows))
    print('effects', sorted(eff.items()))
    print('volume column', sorted(vol.items()))
    print('notes', dict(notes))
    print('instruments', sorted(ins.items()))


if __name__ == '__main__':
    main()
