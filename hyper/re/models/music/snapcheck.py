"""Compare the model's state with run_hyper.py's snapshots (hyper/re/snaps/f*.snap): after the interrupt the snapshot
counted last, the timer's counts, the GMP's play handle and channels, the GUS SD's voice records and globals, the sample
records and the GUS memory.

usage (inside the toolbox, from hyper/re/models/music): python3 snapcheck.py ../../snaps/f*.snap
"""
import pickle
import struct
import sys

import player

H = 0x56a834        # the play handle pointer
VOICES = 0x45b3e4   # GUS SD voice records, 0x48 bytes
SAMPLES = 0x45bce4  # pointer to the sample records, 0x2c bytes

# (offset, size, attribute) of the GMP channel (0x74 bytes)
CHANNEL = [(0x00, 4, 'period'), (0x04, 4, 'inst'), (0x08, 4, 'newinst'), (0x0c, 4, 'target'), (0x10, 4, 'offset'),
           (0x14, 1, 'sample'), (0x15, 1, 'sdch'), (0x16, 1, 'volcol'), (0x17, 1, 'note'), (0x40, 1, 'vol'),
           (0x41, 1, 'cmd'), (0x42, 1, 'info'), (0x43, 1, 'portaspeed'), (0x44, 1, 'vol2'), (0x45, 1, 'vdone'),
           (0x46, 1, 'pdone'), (0x48, 4, 'pan'), (0x4c, 4, 'vpos'), (0x50, 4, 'ppos'), (0x54, 4, 'fade'),
           (0x58, 1, 'keyoff'), (0x59, 1, 'retrig'), (0x5a, 1, 'final'), (0x5b, 1, 'lastnote'), (0x5c, 1, 'vibspeed'),
           (0x5d, 1, 'vibdepth'), (0x5e, 1, 'vibpos'), (0x5f, 1, 'offmem'), (0x60, 4, 'realperiod'),
           (0x64, 4, 'finalperiod'), (0x68, 4, 'avdepth'), (0x6c, 1, 'avpos'), (0x6d, 1, 'looprow'),
           (0x6e, 1, 'loopcount'), (0x6f, 1, 'volslidemem'), (0x70, 1, 'flags')]
HANDLE = [(0x0c, 'pos'), (0x10, 'pattern'), (0x14, 'row'), (0x18, 'loopend'), (0x1c, 'restart'), (0x20, 'tempo'),
          (0x24, 'speed'), (0x28, 'tick'), (0x2c, 'patdelay'), (0x30, 'nchan'), (0x34, 'maxper'), (0x38, 'minper'),
          (0x3c, 'shift'), (0x40, 'maxvol'), (0x54, 'sync')]
VOICE = ['flags', 'sample', 'playing', 'fc', 'rate', 'volume', 'stype', 'loopmode', 'loop1', 'loop2', 'start', 'lstart',
         'lend', 'l2start', 'l2end', 'pan', 'gf1pan', 'active']


def check_module(run, s):
    """The module the loader built (header, orders, every converted pattern, instruments, envelopes, samples) against
    a snapshot's."""
    mem = s['mem']

    def d(a, n=4):
        return int.from_bytes(mem[a:a + n], 'little')
    m = run.module
    mod = d(0x45db8c)
    diffs = []
    want = {0x20: m['type'], 0x24: m['length'], 0x28: m['restart'], 0x30: len(m['patterns'])}
    for off, v in want.items():
        if d(mod + off) != v:
            diffs.append('module +%#x: capture %d model %d' % (off, d(mod + off), v))
    b = bytes(mem[mod + 0x34:mod + 0x38])
    if b != bytes((m['nchan'], m['gv'], m['speed'], m['tempo'])):
        diffs.append('module +0x34: capture %s' % b.hex())
    if (d(mod + 0x48) >> 3 & 1) != int(m['linear']):
        diffs.append('module flags %#x' % d(mod + 0x48))
    orders = d(mod + 0x3c)
    if [d(orders + 2 * i, 2) for i in range(m['length'])] != m['orders']:
        diffs.append('orders differ')
    pats = d(mod + 0x44)
    for i, p in enumerate(m['patterns']):
        pa = d(pats + 4 * i)
        size, rows = d(pa), d(pa + 4)
        if rows != p['rows'] or size != len(p['data']) + 8 or bytes(mem[pa + 8:pa + size]) != p['data']:  # size: with the header
            diffs.append('pattern %d: capture size %d rows %d, model %d %d' % (i, size, rows, len(p['data']), p['rows']))
    inss = d(mod + 0x40)
    for i, ins in enumerate(m['instruments']):
        ia = d(inss + 4 * i)
        if d(ia + 0x20) != ins.n or d(ia + 0x30) != ins.fadeout or d(ia + 0x38) != ins.used:
            diffs.append('instrument %d: n / fadeout / used' % (i + 1))
        if bytes(mem[ia + 0x34:ia + 0x38]) != bytes((ins.vibtype, ins.vibsweep, ins.vibdepth, ins.vibrate)):
            diffs.append('instrument %d: auto-vibrato' % (i + 1))
        if (d(ia + 0x24) != 0) != (ins.keymap is not None):
            diffs.append('instrument %d: keymap' % (i + 1))
        for k, env in ((0x28, ins.volenv), (0x2c, ins.panenv)):
            ea = d(ia + k)
            if (ea != 0) != (env is not None) or (env is not None and bytes(mem[ea:ea + 0x34]) != env['raw']):
                diffs.append('instrument %d: envelope +%#x' % (i + 1, k))
        for j, sm in enumerate(ins.samples):
            sa = ia + 0x3c + 0x54 * j
            got = (d(sa + 0x20), d(sa + 0x28), mem[sa + 0x2c], mem[sa + 0x2d], mem[sa + 0x2e], d(sa + 0x30),
                   d(sa + 0x34), d(sa + 0x40), d(sa + 0x44), player.midas.s32(d(sa + 0x48)),
                   player.midas.s32(d(sa + 0x4c)))
            want = (sm.handle, sm.length, sm.type, sm.loop, sm.looptype, sm.loopstart, sm.loopend, sm.volume,
                    sm.panning, sm.relnote, sm.finetune)
            if got != want:
                diffs.append('instrument %d sample %d: capture %s model %s' % (i + 1, j, got, want))
    return diffs


def main():
    snaps = []
    stopped = []
    for p in sys.argv[1:]:
        s = pickle.load(open(p, 'rb'))
        if int.from_bytes(s['mem'][H:H + 4], 'little') == 0:
            stopped.append(p)                         # after MIDASstopModule (the play handle is gone)
            continue
        snaps.append((s['st']['irqs'], p, s))
    snaps.sort(key=lambda x: x[0])
    todo = list(snaps)
    results = []

    def check(run):
        while todo and todo[0][0] == run.timer.irqs:
            irqs, path, s = todo.pop(0)
            results.append((path, compare(run, s)))
    run = player.Run()
    first = [x for x in todo if x[0] <= player.START['irqs0']]
    for x in first:
        todo.remove(x)
    run.go(irqs=snaps[-1][0], on_irq=check)
    md = check_module(run, snaps[0][2])
    print('module (%s): %s' % (snaps[0][1].split('/')[-1], 'all equal: header, orders, %d patterns, %d instruments, '
          'envelopes, samples' % (len(run.module['patterns']), len(run.module['instruments'])) if not md else md))
    for path, diffs in results:
        print('%s: %s' % (path.split('/')[-1], 'all equal' if not diffs else '%d differences' % len(diffs)))
        for d in diffs[:20]:
            print('   ', d)
    for x in first:
        print('%s: before the music' % x[1].split('/')[-1])
    for p in stopped:
        print('%s: after MIDASstopModule, not compared' % p.split('/')[-1])


def compare(run, s):
    mem = s['mem']
    st = s['st']

    def d(a, n=4):
        return int.from_bytes(mem[a:a + n], 'little', signed=n == 4 and False)
    diffs = []
    tm = run.timer
    for name, a, want in (('scrCnt', 0x56a760, tm.scr_count), ('mode', 0x56a764, tm.mode), ('P', 0x56a794, tm.P),
                          ('playCnt', 0x56a7a4, tm.play_count)):
        got = player.midas.s32(d(a))
        if got != want:
            diffs.append('timer %s: capture %d model %d' % (name, got, want))
    if st['pit_count'] != tm.count:
        diffs.append('PIT count: capture %d model %d' % (st['pit_count'], tm.count))
    if abs(st['next_irq'] - tm.next_time()) > 1:
        diffs.append('next interrupt: capture %.3f model %.3f' % (st['next_irq'], tm.next_time()))
    g = run.gmp
    h = d(H)
    for off, name in HANDLE:
        got = player.midas.s32(d(h + off))
        want = getattr(g, name)
        if name == 'pos':
            want = g.pos
        if got != want:
            diffs.append('handle +%#x %s: capture %d model %d' % (off, name, got, want))
    info = d(h + 0x4c)
    for i, name in enumerate(('pos', 'pattern', 'row')):
        if d(info + 4 * i) != g.info[i]:
            diffs.append('info %s: capture %d model %d' % (name, d(info + 4 * i), g.info[i]))
    gv = mem[h + 0x46]
    if gv != g.gv:
        diffs.append('global volume: capture %d model %d' % (gv, g.gv))
    ch = d(h + 0x48)
    for i, c in enumerate(g.ch):
        base = ch + i * 0x74
        for off, n, name in CHANNEL:
            got = d(base + off, n)
            want = getattr(c, name) & ((1 << (8 * n)) - 1)
            if got != want:
                diffs.append('channel %d +%#x %s: capture %#x model %#x' % (i, off, name, got, want))
        mem_info = list(mem[base + 0x1c:base + 0x1c + 0x22])
        if mem_info != c.infomem:
            diffs.append('channel %d info memory: capture %s model %s' % (i, mem_info, c.infomem))
    sd = run.sd
    for v in range(sd.nchan):
        rec = struct.unpack('<18I', mem[VOICES + v * 0x48:VOICES + (v + 1) * 0x48])
        r = sd.voices[v]
        for k, name in enumerate(VOICE):
            want = getattr(r, name) & 0xffffffff
            if rec[k] != want:
                diffs.append('voice %d +%#x %s: capture %#x model %#x' % (v, 4 * k, name, rec[k], want))
    t = d(SAMPLES)
    for hnd, smp in sd.samples.items():
        rec = struct.unpack('<11I', mem[t + (hnd - 1) * 0x2c:t + hnd * 0x2c])
        want = (smp['type'], smp['addr'], smp['length'], smp['mode'], rec[4], smp['loop1'], smp['l1start'],
                smp['l1end'], smp['loop2'], smp['l2start'], smp['l2end'])
        if rec != want:
            diffs.append('sample %d: capture %s model %s' % (hnd, rec, want))
    dram = s['gus']['dram']
    n = sum(1 for i in range(len(dram)) if dram[i] != sd.dram[i])
    if n:
        first = next(i for i in range(len(dram)) if dram[i] != sd.dram[i])
        diffs.append('GUS memory: %d bytes differ, the first at %#x' % (n, first))
    return diffs


if __name__ == '__main__':
    main()
