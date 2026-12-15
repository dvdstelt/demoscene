"""Compare the port's state with run_contrast.py's snapshots: the loaded module (header, orders, converted patterns,
instruments and sample records), the GUS sample memory after loading, and, after the same number of timer
interrupts, the GMP play handle and channels (0x50 bytes each at [handle + 0x44]), the module's global volume and the
GUS voice records (0x4c bytes at 0x389d8).

usage (inside the toolbox, from contrast/re/models/music): python3 statecheck.py ../../snaps
"""
import glob
import os
import pickle
import struct
import sys

import unicorn  # noqa: F401  (the snapshots' pickled context)

import midas
import player

HANDLE = 0x698dc        # the GMP's current play handle
VOICES = 0x389d8        # GUS voice records, 0x4c bytes


class Mem:
    def __init__(self, mem):
        self.mem = mem

    def d32(self, a):
        return struct.unpack_from('<i', self.mem, a)[0]

    def u32(self, a):
        return struct.unpack_from('<I', self.mem, a)[0]

    def u16(self, a):
        return struct.unpack_from('<H', self.mem, a)[0]

    def u8(self, a):
        return self.mem[a]

    def s8(self, a):
        return midas.s8(self.mem[a])

    def raw(self, a, n):
        return bytes(self.mem[a:a + n])


def snap_state(m, irqs):
    h = m.d32(HANDLE)
    st = {'irqs': irqs}
    st['pos'], st['pattern'], st['row'] = m.d32(h + 0xc), m.d32(h + 0x10), m.d32(h + 0x14)
    st['speed'], st['tick'], st['tempo'] = m.d32(h + 0x24), m.d32(h + 0x28), m.d32(0x698e4)
    st['patdelay'], st['sync'] = m.d32(h + 0x2c), m.d32(h + 0x50)
    info = m.d32(h + 0x48)
    st['info'] = (m.d32(info), m.d32(info + 4), m.d32(info + 8))
    mod = m.d32(h + 4)
    st['gv'] = m.u8(mod + 0x35)
    n = m.d32(h + 0x30)
    chans = []
    base = m.d32(h + 0x44)
    for i in range(n):
        c = base + 0x50 * i
        chans.append({'period': m.d32(c), 'inst': m.d32(c + 4), 'newinst': m.d32(c + 8), 'target': m.d32(c + 0xc),
                      'offset': m.d32(c + 0x10), 'sample': m.u8(c + 0x14), 'note': m.u8(c + 0x17),
                      'info': m.u8(c + 0x18), 'vol': m.u8(c + 0x1c), 'vol2': m.u8(c + 0x20), 'pan': m.u8(c + 0x21),
                      'portaspeed': m.u8(c + 0x1f), 'vpt': m.u8(c + 0x22), 'ppt': m.u8(c + 0x23),
                      'vpos': m.d32(c + 0x24), 'vval': m.d32(c + 0x28), 'vdelta': m.d32(c + 0x2c),
                      'ppos': m.d32(c + 0x30), 'pval': m.d32(c + 0x34), 'pdelta': m.d32(c + 0x38),
                      'fade': m.d32(c + 0x3c), 'vhold': m.u8(c + 0x40), 'vnew': m.u8(c + 0x41),
                      'phold': m.u8(c + 0x42), 'pnew': m.u8(c + 0x43), 'release': m.u8(c + 0x44),
                      'retrig': m.u8(c + 0x45), 'final': m.u8(c + 0x46), 'lastnote': m.u8(c + 0x47),
                      'vibspeed': m.u8(c + 0x48), 'vibdepth': m.u8(c + 0x49), 'vibpos': m.u8(c + 0x4a),
                      'offmem': m.u8(c + 0x4b), 'flags': m.u8(c + 0x4c) & 0x1f})
    st['chans'] = chans
    voices = []
    for v in range(n):
        a = VOICES + 0x4c * v
        voices.append({'flags': m.d32(a), 'sample': m.d32(a + 4), 'playing': m.d32(a + 8), 'fc': m.d32(a + 0xc),
                       'rate': m.d32(a + 0x10), 'volume': m.d32(a + 0x14), 'start': m.d32(a + 0x2c),
                       'lstart': m.d32(a + 0x30), 'lend': m.d32(a + 0x34), 'pan': m.d32(a + 0x40),
                       'gf1pan': m.d32(a + 0x44), 'active': m.d32(a + 0x48)})
    st['voices'] = voices
    return st


def model_state(r):
    g = r.gmp
    st = {'irqs': r.timer.irqs, 'pos': g.pos, 'pattern': g.pattern, 'row': g.row, 'speed': g.speed, 'tick': g.tick,
          'tempo': g.tempo, 'patdelay': g.patdelay, 'sync': g.sync, 'info': tuple(g.info), 'gv': g.m['gv']}
    keys = ('period', 'inst', 'newinst', 'target', 'offset', 'sample', 'note', 'info', 'vol', 'vol2', 'pan',
            'portaspeed', 'vpt', 'ppt', 'vpos', 'vval', 'vdelta', 'ppos', 'pval', 'pdelta', 'fade', 'vhold', 'vnew',
            'phold', 'pnew', 'release', 'retrig', 'final', 'lastnote', 'vibspeed', 'vibdepth', 'vibpos', 'offmem')
    st['chans'] = []
    for c in g.chans:
        d = {k: getattr(c, k) for k in keys}
        d['info'] &= 0xff
        d['flags'] = c.flags & 0x1f
        st['chans'].append(d)
    voices = []
    for v in range(len(g.chans)):
        x = r.sd.voices[v]
        voices.append({'flags': x.flags, 'sample': x.sample, 'playing': x.playing, 'fc': x.fc, 'rate': x.rate,
                       'volume': x.volume, 'start': x.start, 'lstart': x.lstart, 'lend': x.lend, 'pan': x.pan,
                       'gf1pan': x.gf1pan, 'active': x.active})
    st['voices'] = voices
    return st


# fields gmpPlaySong (0x1d830) does not initialise: heap garbage until the GMP first writes them
UNINIT = ('vpt', 'ppt', 'vpos', 'vval', 'vdelta', 'ppos', 'pval', 'pdelta', 'fade', 'vhold', 'vnew', 'phold', 'pnew',
          'retrig', 'final', 'info', 'offmem', 'flags')


def clean(s, m, written):
    for i, (cs, cm) in enumerate(zip(s['chans'], m['chans'])):
        for k in UNINIT:
            if (i, k) not in written:
                cs[k] = cm[k]
        cs['flags'] &= 0x0f
        cm['flags'] &= 0x0f
        if (i, 'flags') not in written:
            cs['flags'] = cm['flags']


def diff(a, b, path=''):
    out = []
    if isinstance(a, dict):
        for k in a:
            out += diff(a[k], b[k], path + '.' + str(k))
    elif isinstance(a, list):
        for i, (x, y) in enumerate(zip(a, b)):
            out += diff(x, y, '%s[%d]' % (path, i))
    elif a != b:
        out.append('%s: snapshot %s model %s' % (path, a, b))
    return out


def check_module(m, mod, sd_dram, gus_dram):
    """The module the loader (0x1badc) built, against the model's."""
    out = []
    h = m.d32(HANDLE)
    a = m.d32(h + 4)
    hdr = {'type': m.d32(a + 0x20), 'length': m.d32(a + 0x24), 'restart': m.d32(a + 0x28),
           'nchan': m.u8(a + 0x34), 'speed': m.u8(a + 0x36), 'tempo': m.u8(a + 0x37),
           'linear': bool(m.d32(a + 0x48) & 8)}
    for k, v in hdr.items():
        if mod[k] != v:
            out.append('module %s: snapshot %s model %s' % (k, v, mod[k]))
    npat, ninst = m.d32(a + 0x30), m.d32(a + 0x2c)
    if npat != len(mod['patterns']) or ninst != len(mod['instruments']):
        out.append('counts: snapshot %d patterns %d instruments, model %d %d' % (
            npat, ninst, len(mod['patterns']), len(mod['instruments'])))
    pan = [m.d32(m.d32(a + 0x38) + 4 * i) for i in range(mod['nchan'])]
    orders = [m.u16(m.d32(a + 0x3c) + 2 * i) for i in range(mod['length'])]
    if orders != mod['orders']:
        out.append('orders differ')
    pbytes = 0
    for i in range(npat):
        p = m.d32(m.d32(a + 0x44) + 4 * i)
        size, rows = m.d32(p), m.d32(p + 4)
        data = m.raw(p + 8, size - 8)
        want = mod['patterns'][i]
        if rows != want['rows'] or data != want['data']:
            out.append('pattern %d differs (size %d rows %d, model size %d rows %d)' % (
                i, size, rows, len(want['data']) + 8, want['rows']))
        pbytes += size
    nsamp = 0
    for i in range(ninst):
        p = m.d32(m.d32(a + 0x40) + 4 * i)
        ins = mod['instruments'][i]
        n = m.d32(p + 0x20)
        got = {'n': n, 'keymap': m.d32(p + 0x24) != 0, 'volenv': m.d32(p + 0x28) != 0,
               'panenv': m.d32(p + 0x2c) != 0, 'fadeout': m.d32(p + 0x30), 'used': m.d32(p + 0x38)}
        want = {'n': ins.n, 'keymap': ins.keymap is not None, 'volenv': ins.volenv is not None,
                'panenv': ins.panenv is not None, 'fadeout': ins.fadeout, 'used': ins.used}
        for k in got:
            if bool(got[k]) != bool(want[k]) if k in ('keymap', 'volenv', 'panenv') else got[k] != want[k]:
                out.append('instrument %d %s: snapshot %s model %s' % (i, k, got[k], want[k]))
        for e, env in (('volenv', ins.volenv), ('panenv', ins.panenv)):
            ea = m.d32(p + {'volenv': 0x28, 'panenv': 0x2c}[e])
            if ea and env is not None and m.raw(ea, 0x34) != env['raw']:
                out.append('instrument %d %s bytes differ' % (i, e))
        for k in range(min(n, ins.n)):
            s = p + 0x3c + 0x54 * k
            sm = ins.samples[k]
            got = (m.d32(s + 0x20), m.d32(s + 0x28), m.u8(s + 0x2c), m.u8(s + 0x2d), m.u8(s + 0x2e),
                   m.d32(s + 0x30), m.d32(s + 0x34), m.d32(s + 0x40), m.d32(s + 0x44), m.d32(s + 0x48),
                   m.d32(s + 0x4c))
            want = (sm.handle, sm.length, sm.type, sm.loop, sm.looptype, sm.loopstart, sm.loopend, sm.volume,
                    sm.panning, sm.relnote, sm.finetune)
            if got != want:
                out.append('instrument %d sample %d: snapshot %s model %s' % (i, k, got, want))
            nsamp += 1
    print('module: type %d, %d orders, %d patterns (%d bytes converted), %d instruments, %d samples, panning %s' % (
        hdr['type'], hdr['length'], npat, pbytes, ninst, nsamp, sorted(set(pan))))
    if gus_dram is not None:
        d = [i for i in range(len(gus_dram)) if gus_dram[i] != sd_dram[i]]
        print('GUS memory after loading: %d of %d bytes equal%s' % (
            len(gus_dram) - len(d), len(gus_dram), (', first differences at ' + ', '.join(
                '%#x' % i for i in d[:8])) if d else ''))
        out += ['GUS memory differs'] if d else []
    return out


def main():
    d = sys.argv[1]
    snaps = {}
    first = None
    for p in sorted(glob.glob(os.path.join(d, '*.snap')), key=lambda p: int(os.path.basename(p)[1:-5])):
        s = pickle.load(open(p, 'rb'))
        m = Mem(s['mem'])
        if first is None:
            first = (p, m, s['gus'].get('dram'))
        snaps.setdefault(s['st']['irqs'], []).append((p, snap_state(m, s['st']['irqs'])))
    print('%d snapshots' % sum(len(v) for v in snaps.values()))
    results = []
    written = set()

    def on_irq(r):
        """Marks the GMP channel fields written since gmpPlaySong (the rest is heap garbage), then compares."""
        g = r.gmp
        ticks = len(r.ticks)
        for i, c in enumerate(g.chans):
            if c.flags & 4 or c.inst != -1:
                written.update((i, k) for k in ('vpt', 'ppt', 'fade', 'vhold', 'vnew', 'phold', 'pnew'))
                ins = g.ins(c.inst) if c.inst != -1 else None
                if ins is not None and ins.volenv is not None:
                    written.update((i, k) for k in ('vpos', 'vval', 'vdelta'))
                if ins is not None and ins.panenv is not None:
                    written.update((i, k) for k in ('ppos', 'pval', 'pdelta'))
            if c.info:
                written.add((i, 'info'))
            if c.offmem:
                written.add((i, 'offmem'))
            if c.retrig:
                written.add((i, 'retrig'))
            if ticks:                                  # update() has run
                written.add((i, 'final'))
            if any(t[5] == 0 for t in r.ticks[:g.speed + 1]):
                written.add((i, 'flags'))              # a row has cleared the low bits
        if r.timer.irqs in snaps:
            ms = model_state(r)
            for p, s in snaps.pop(r.timer.irqs):
                clean(s, ms, written)
                results.append((os.path.basename(p), s['irqs'], diff(s, ms)))

    r = player.Run('full')
    started = [False]

    def hook(r):
        if not started[0]:
            started[0] = True
            print('\n'.join(check_module(first[1], r.module, r.sd.dram, first[2])) or 'module: MATCH')
        on_irq(r)
    last = max(snaps) if snaps else 0
    r.go(on_irq=hook, irqs=last, on_start=hook)
    bad = 0
    for name, irq, dd in results:
        print('%-14s irq %6d: %s' % (name, irq, 'MATCH' if not dd else '%d differences' % len(dd)))
        for x in dd[:int(os.environ.get('SHOW', '8'))]:
            print('     ', x)
        bad += bool(dd)
    print('%d snapshots compared, %d with differences' % (len(results), bad))


if __name__ == '__main__':
    main()
