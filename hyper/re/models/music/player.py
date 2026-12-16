"""Play HYPER.exe's music through the MIDAS 0.7 port (midas07.py) and MIDAS's screen-synchronised timer, and compare
the GUS register writes with a capture of run_hyper.py.

usage (inside the toolbox, from hyper/re/models/music):
  python3 player.py ../../full.gus --positions ../../full.ticks [--dram ../../full.dram]
  options: --out FILE (write the model's stream), --ticks FILE (write every player tick: interrupt, PIT time,
           refresh, order, row, tick, sync), --positions FILE (compare the order / row columns of a .ticks file),
           --irqs N (stop after interrupt N; default: the capture's last), --dram FILE (the sample memory)

The timer (dostimer.c, 0x41d8ff..0x41e4e0) is simulated in PIT clocks like run_hyper.py runs it: refresh k starts at
k * FRAME, its retrace at k * FRAME + 490 * LINE (640x480 timing, 59.94 Hz); interrupt handlers take no time except
their retrace waits. The main-line events the music cannot know (the retrace tmrSyncScr waits for, the interrupts
before it) are read off the capture's .ticks / .gus (START below).
"""
import argparse
import bisect
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import midas07 as midas  # noqa: E402

PIT_HZ = 1193182
VGA_HZ = 25175000 / (800 * 525)
FRAME = PIT_HZ / VGA_HZ          # 19906.1148 PIT clocks
LINE = FRAME / 525
ORIG = os.path.join(os.path.dirname(midas.RE), 'original')

# HYPER.exe main (0x4005xx, NOTES.md "Main"): MIDASinit (two Detects, Init: stamp 0) and MIDASloadModule run with the
# 50 Hz timer of the SD (interrupts 1..5, no GUS writes: the device is not open yet); MIDASsetTimerCallbacks ->
# tmrSyncScr waits for the retrace of refresh 431 and programs the PIT with S there; MIDASplayModule (OpenChannels:
# stamp 5) runs before the first interrupt of the synchronised timer (interrupt 6, the end of refresh 431's S).
START = dict(sync_frame=431, irqs0=5, play_count=0x5d37)


def retrace(k):
    return k * FRAME + 490 * LINE + 1e-4


class Timer:
    """dostimer.c 0.7 in display-synchronised mode (tmrSyncScr) with a tempo-polled sound device (the GUS)."""

    def __init__(self, rate_mhz, on_player, frame0, irqs0, play_count):
        f = 0x471e7b60 // rate_mhz                # 0x41e2e4: 1193180000 / 59940 = 19906 PIT clocks per refresh
        self.S = f * 0x3c5 // 1000                # [0x56a76c] 96.5 %: the PIT runs S from the retrace
        self.R = f - self.S                       # [0x56a778]: the rest, counted as passed at the screen interrupt
        self.P = 0x5d37                           # [0x56a794]: 50 Hz until gmpSetUpdRateFunct sets the tempo
        self.play_count = play_count              # [0x56a7a4]: as the last 50 Hz interrupt left it (tmrSyncScr
        #                                           does not reset it)
        self.scr_count = self.S                   # [0x56a760]
        self.irqs = irqs0
        self.on_player = on_player
        self.mode = 2
        self.t = retrace(frame0)                  # tmrSyncScr: PIT = S at the start of the retrace
        self.count = self.S

    def set_upd_rate(self, rate):                 # 0x41e4bc tmrSetUpdRate
        self.P = 0x71ca5f0 // rate

    def set_next(self, t):                        # 0x41d92c (scrSync, playSD, not noSync)
        if self.play_count < self.scr_count:
            self.play_count = max(self.play_count, 10)
            self.mode, c = 1, self.play_count
        else:
            self.scr_count = max(self.scr_count, 10)
            self.mode, c = 2, self.scr_count
        self.t, self.count = t, c

    def next_time(self):
        return self.t + self.count

    def interrupt(self):
        """Run the next interrupt; returns its kind."""
        t = self.next_time()
        self.irqs += 1
        self.last_t = t
        if self.mode == 2:                        # 0x41db58 the screen: (wait for the end of the retrace) preVR,
            k = int((t - 490 * LINE) // FRAME) + 1   # wait for the start of the next retrace, immVR, set the PIT
            while retrace(k) <= t:
                k += 1
            self.play_count -= self.scr_count + self.R
            self.scr_count = self.S
            self.set_next(retrace(k))
            return 'screen'
        self.scr_count -= self.play_count         # the player: 0x41da90 SD Play, then gmpPlay
        self.play_count = self.P
        self.set_next(t)
        p0 = self.P
        self.on_player(self.irqs, t)
        if self.P != p0:                          # the tempo changed: the new period from now
            self.play_count = self.P
            if self.mode == 1:
                self.set_next(t)
        return 'player'


class Run:
    def __init__(self, answers='capture'):
        self.port = midas.Gf1Port(answers)
        self.sd = midas.GusDevice(self.port)
        self.ticks = []          # (irq, time, refresh, order, row, tick, sync)
        self.syncs = []          # (irq, value, order, row): the calls of the demo's sync callback 0x400d2c
        self.gmp = None

    def go(self, irqs=None, on_irq=None, rate=59940, end=None):
        """irqs: stop after this interrupt. end: the interrupt after which main ends the demo (MIDASstopModule's
        CloseChannels and MIDASclose's Close, stamped with it)."""
        port, sd = self.port, self.sd
        midas.check_tables()
        port.stamp = 0
        sd.detect()                                # MIDASinit: midasDetectSD, then MIDASinit's own Detect
        sd.detect()
        sd.init(0)                                 # mode 0: stereo
        module = midas.load_xm(os.path.join(ORIG, 'Hypermmx.xm'), sd)
        self.module = module
        port.stamp = START['irqs0']                # MIDASplayModule
        sd.open_channels(module['nchan'])
        g = midas.Gmp(module, sd)
        self.gmp = g
        g.play_song()
        timer = Timer(rate, self.player_tick, START['sync_frame'], START['irqs0'], START['play_count'])
        self.timer = timer
        g.set_upd_rate_funct(timer.set_upd_rate)   # tmrPlayMusic + gmpSetUpdRateFunct: P from the song's tempo
        g.sync_cb = lambda v, pos, row: self.syncs.append((timer.irqs, v, pos, row))
        while irqs is None or timer.irqs < irqs:
            if end is not None and timer.irqs >= end:
                break
            timer.interrupt()
            if on_irq:
                on_irq(self)
            if irqs is None and end is None and len(self.ticks) > 1 and self.ticks[-1][3] < self.ticks[-2][3]:
                break                              # no limit: one pass through the song
        if end is not None and timer.irqs == end:
            port.stamp = end
            sd.close_channels()                    # MIDASstopModule 0x40abe8: SD CloseChannels (ClearChannels)
            sd.close()                             # MIDASclose 0x40a688: SD Close

    def player_tick(self, irq, t):
        self.port.stamp = irq
        if self.sd.play():
            g = self.gmp
            g.play()
            self.ticks.append((irq, t, t / FRAME, g.info[0], g.info[2], g.tick, g.sync))


def check_dram(sd, path):
    want = open(path, 'rb').read()
    n = min(len(want), len(sd.dram))
    diff = [i for i in range(n) if want[i] != sd.dram[i]]
    print('%s: %d of %d bytes equal' % (os.path.basename(path), n - len(diff), n),
          ('first differences at ' + ', '.join('%#x' % i for i in diff[:8])) if diff else '')


def read_records(path):
    rec = []
    for line in open(path):
        if line.startswith('#'):
            continue
        a = line.split()
        if a[2] == '-1':
            continue
        rec.append((int(a[0]), int(a[2]), int(a[4]), int(a[10])))   # frame, order, row, interrupts so far
    return rec


def check_positions(ticks, path):
    """The capture's order / row columns (the info block at handle +0x4c when the record is written, at the end of
    refresh k) against the GMP's position at that time; and the interrupt count of the record."""
    times = [x[1] for x in ticks]
    rec = read_records(path)
    n = same = same_irqs = 0
    misses = []
    for k, o, r, irqs in rec:
        tr = (k + 1) * FRAME
        i = bisect.bisect_right(times, tr) - 1
        if i < 0:
            continue
        n += 1
        if (ticks[i][3], ticks[i][4]) == (o, r):
            same += 1
        elif len(misses) < 10:
            misses.append((k, (o, r), (ticks[i][3], ticks[i][4])))
    print('positions: %d records with the music playing, %d with the model\'s order and row' % (n, same))
    for m in misses:
        print('  record %d capture %s model %s' % m)
    return n, same


def check_irqs(timer_log, path):
    """The interrupt count of every record against the model's (interrupts delivered before (k + 1) * FRAME)."""
    rec = read_records(path)
    times = [t for t, _ in timer_log]
    same = 0
    misses = []
    for k, o, r, irqs in rec:
        tr = (k + 1) * FRAME
        i = bisect.bisect_right(times, tr) - 1
        got = timer_log[i][1] if i >= 0 else START['irqs0']   # before the synchronised timer's first interrupt
        if got == irqs:
            same += 1
        elif len(misses) < 10:
            misses.append((k, irqs, got))
    print('interrupts: %d of %d records with the model\'s interrupt count' % (same, len(rec)))
    for m in misses:
        print('  record %d capture %s model %s' % m)


def compare(got, path, limit=12):
    want = []
    for line in open(path):
        a = line.split(None, 1)
        if len(a) < 2:
            continue
        want.append((int(a[0]), a[1].strip()))
    n = min(len(got), len(want))
    same = 0
    first = None
    for i in range(n):
        if got[i] == want[i]:
            same += 1
        elif first is None:
            first = i
    print('capture %d writes, model %d writes, %d equal in place' % (len(want), len(got), same))
    if first is not None:
        print('first difference at write %d:' % first)
        for j in range(max(0, first - 6), min(n, first + limit)):
            print('  %s %-22s | %s' % ('*' if got[j] != want[j] else ' ', '%d %s' % got[j], '%d %s' % want[j]))
    return same, len(want), first


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('capture', nargs='?')
    ap.add_argument('--out')
    ap.add_argument('--ticks')
    ap.add_argument('--positions')
    ap.add_argument('--dram')
    ap.add_argument('--irqs', type=int)
    ap.add_argument('--end', type=int, help='the interrupt after which the demo ends (stamp of the end writes)')
    a = ap.parse_args()
    irqs = a.irqs
    if irqs is None and (a.capture or a.positions):
        irqs = 0
        if a.capture:
            last = None
            for line in open(a.capture):
                if line.strip():
                    last = line
            irqs = int(last.split()[0])
        if a.positions:
            rec = read_records(a.positions)
            if rec:
                irqs = max(irqs, rec[-1][3])
    r = Run()
    tlog = []
    r.go(irqs=irqs, on_irq=lambda run: tlog.append((run.timer.last_t, run.timer.irqs)), end=a.end)
    if a.out:
        with open(a.out, 'w') as f:
            for s, t in r.port.log:
                f.write('%d %s\n' % (s, t))
    if a.ticks:
        with open(a.ticks, 'w') as f:
            f.write('# irq time_pit refresh order row tick sync   (refresh: PIT time / FRAME; .ticks record k is '
                    'written at refresh k + 1)\n')
            for irq, t, fr, o, row, tk, sy in r.ticks:
                f.write('%d %.3f %.4f %d %d %d %d\n' % (irq, t, fr, o, row, tk, sy))
    if a.capture:
        compare(r.port.log, a.capture)
    if a.dram:
        check_dram(r.sd, a.dram)
    if a.positions:
        check_positions(r.ticks, a.positions)
        check_irqs(tlog, a.positions)


if __name__ == '__main__':
    main()
