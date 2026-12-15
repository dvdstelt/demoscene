"""Play CONTRAST.EXE's music through the MIDAS port (midas.py) and MIDAS's screen-synchronised timer, and compare the
GUS register writes with a capture.

usage (inside the toolbox, from contrast/re/models/music):
  python3 player.py full ../../full.gus --positions ../../full.ticks --dram ../../full.dram
  options: --out FILE (write the stream), --ticks FILE (write every player tick: interrupt, time, refresh, order,
           row, tick, sync), --positions FILE (compare the music position per refresh), --irqs N (stop after
           interrupt N; default: the capture's last), --dram FILE (compare the sample memory at the end); the run
           ends with the demo (the tick that sets sync 13: the module stopped, MIDAS closed) unless --no-end, which
           plays on (without --irqs: one pass through the song)

The timer (0x1cd80..0x1d485, the same code as VIVID.EXE's) is simulated in PIT clocks like run_contrast.py runs it: the
retrace of refresh k starts at k * FRAME + 412 * LINE; interrupt handlers take no time except their retrace waits.
The main-line events that the music cannot know (when tmrSyncScr waits for its retrace, after which interrupt the
module starts) are the run's parameters below (RUNS), read off the capture's .ticks / .gus.
"""
import argparse
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import midas  # noqa: E402

PIT_HZ = 1193182
VGA_HZ = 25175000 / (800 * 449)
FRAME = PIT_HZ / VGA_HZ
LINE = FRAME / 449
ORIG = os.path.join(os.path.dirname(midas.RE), 'original')

# per part: the refresh whose retrace tmrSyncScr waits for, the interrupts before it, the interrupt after which
# midasPlayModule runs, the sync value after whose first tick the music stops (None: the end of the run)
# Contrast (main, NOTES.md "Main"): midasInit (Detect, Init: stamp 0) and the module's upload run with MIDAS's 50 Hz
# timer (interrupts 1..11, records 0..14); tmrGetScrSync stops the timer while it measures (records 15..17);
# tmrSyncScr restarts it at the retrace of refresh 19 (record 18 waits in it at 0x1d3d2), and midasPlayModule runs
# right after it, before the first interrupt of the synchronised timer (OpenChannels stamped 11). The demo ends when
# part 9 sees sync 13 (order 118 row 32, interrupt 68024): main stops the module (midasStopModule's CloseChannels) and
# closes MIDAS (the device's Close) before the next interrupt (NOTES.md "Main" 8).
RUNS = {
    'full': [dict(xm='CONTRAST.XM', sync_frame=19, irqs0=11, start_after=11, stop_on_sync=13, init='first')],
}


def retrace(k):
    return k * FRAME + 412 * LINE + 1e-4


class Timer:
    """MIDAS's timer in screen-synchronised mode with a tempo-polled sound device (the GUS)."""

    def __init__(self, sync, on_player, frame0, irqs0):
        self.S = (0x3b6 * sync // 1000) >> 1      # scrTmrCnt [0x3785e]: 95 % of a refresh
        self.R = (sync >> 1) - self.S             # [0x37862]
        self.P = 0x5d37                           # playTmrCnt [0x37802]: 50 Hz until the player sets its tempo
        self.play_count = 0x5d37                  # [0x377fe] (tmrPlaySD)
        self.scr_count = self.S                   # [0x3785a]
        self.irqs = irqs0
        self.on_player = on_player
        self.frame = frame0                       # refresh of the retrace the PIT was last programmed at
        self.mode = 2
        self.t = retrace(frame0)                  # tmrSyncScr: PIT = scrTmrCnt at the retrace
        self.count = self.S
        self.events = []

    def set_upd_rate(self, rate):                 # 0x1d461 tmrSetUpdRate
        self.P = 0x71ca5f0 // rate

    def set_next(self, t):                        # 0x1cd8d
        if self.play_count < 0:
            self.play_count = 10
            self.mode, c = 1, 10
        elif self.play_count < self.scr_count:
            self.mode, c = 1, self.play_count
        else:
            if self.scr_count < 0:
                self.scr_count = 10
            self.mode, c = 2, self.scr_count
        self.t, self.count = t, c

    def next_time(self):
        return self.t + self.count

    def interrupt(self):
        """Run the next interrupt; returns its kind."""
        t = self.next_time()
        self.irqs += 1
        if self.mode == 2:                        # 0x1ce42..: the refresh
            k = int((t - 412 * LINE) // FRAME) + 1
            while retrace(k) <= t:
                k += 1
            e = self.scr_count + self.R
            self.play_count -= e
            self.scr_count = self.S
            self.frame = k
            self.set_next(retrace(k))
            return 'sync'
        e = self.play_count                       # the player
        self.scr_count -= e
        self.play_count = self.P
        self.set_next(t)
        p0 = self.P
        self.on_player(self.irqs, t)
        if self.P != p0:
            self.play_count = self.P
            if self.mode == 1:
                self.set_next(t)
        return 'player'


class Run:
    def __init__(self, which, answers='capture'):
        self.port = midas.Gf1Port(answers)
        self.sd = midas.GusDevice(self.port)
        self.which = which
        self.ticks = []          # (irq, time, refresh, order, row, tick, sync)
        self.gmp = None

    def go(self, sync=34049, on_irq=None, irqs=None, on_start=None, no_end=False):
        """sync: tmrGetScrSync's result ([0x44e44] = 34049 in the capture). irqs: stop after this interrupt."""
        port, sd = self.port, self.sd
        midas.check_tables()
        for part in RUNS[self.which]:
            port.stamp = 0
            sd.detect()                            # midasDetectSD: one Detect (VIVID.EXE: two)
            sd.init(0)                             # midasInit; Contrast's Init makes it stereo whatever the mode
            self.gmp = None
            module = midas.load_xm(os.path.join(ORIG, part['xm']), sd)
            self.module = module
            port.stamp = part['start_after']       # midasPlayModule, after tmrSyncScr, before its first interrupt
            sd.open_channels(module['nchan'])
            self.gmp = midas.Gmp(module, sd)
            self.gmp.play_song()
            timer = Timer(sync, self.player_tick, part['sync_frame'], part['irqs0'])
            self.timer = timer
            self.gmp.setup_rate_callback(timer.set_upd_rate)
            stop = irqs
            ended = False
            if on_start:
                on_start(self)
            while True:
                if stop is not None and timer.irqs >= stop:
                    break
                if stop is None and (no_end or part['stop_on_sync'] is None) and len(self.ticks) > 1 and \
                        self.ticks[-1][3] < self.ticks[-2][3]:
                    break                          # no limit and no end: one pass through the song
                n = len(self.ticks)
                timer.interrupt()
                if on_irq:
                    on_irq(self)
                end = None if no_end else part['stop_on_sync']
                if end is not None and len(self.ticks) > n and self.ticks[-1][6] == end and \
                        (n == 0 or self.ticks[n - 1][6] != end):
                    ended = True                   # part 9 has seen it: the demo ends before the next interrupt
                    break
            if ended:
                port.stamp = timer.irqs
                sd.close_channels()                # midasStopModule
                sd.close()                         # midasClose

    def player_tick(self, irq, t):
        self.port.stamp = irq
        if self.sd.play() and self.gmp is not None:
            g = self.gmp
            g.play()
            self.ticks.append((irq, t, t / FRAME, g.info[0], g.info[2], g.tick, g.sync))


def check_dram(sd, path):
    want = open(path, 'rb').read()
    got = bytes(sd.dram)
    diff = [i for i in range(len(want)) if want[i] != got[i]]
    print('%s: %d of %d bytes equal' % (os.path.basename(path), len(want) - len(diff), len(want)),
          ('first differences at ' + ', '.join('%#x' % i for i in diff[:8])) if diff else '')


def check_positions(ticks, path, parts):
    """The capture's order / row columns (the info block at handle +0x48 when the record is written) against the
    GMP's position (the row read last) at the record's time, and at the retrace before it."""
    import bisect
    times = [x[1] for x in ticks]
    rec = []
    for line in open(path):
        if line.startswith('#'):
            continue
        a = line.split()
        rec.append((int(a[0]), int(a[2]), int(a[3]), 1))

    def at(t):
        i = bisect.bisect_right(times, t) - 1
        return (ticks[i][3], ticks[i][4]) if i >= 0 else None
    n = same_rec = same_ret = either = 0
    misses = []
    for k, o, r, part in rec:
        tr = (k + 1) * FRAME
        p1 = at(tr)
        if p1 is None or ticks[bisect.bisect_right(times, tr) - 1][0] < parts.get(part, 0):
            continue
        kr = k
        while retrace(kr) > tr:
            kr -= 1
        p2 = at(retrace(kr))
        n += 1
        same_rec += p1 == (o, r)
        same_ret += p2 == (o, r)
        if p1 == (o, r) or p2 == (o, r):
            either += 1
        elif len(misses) < 10:
            misses.append((k, (o, r), p1, p2))
    print('positions: %d records with the music playing; position at the record = capture: %d, at the retrace '
          'before it: %d, one of the two: %d' % (n, same_rec, same_ret, either))
    for m in misses:
        print('  record %d capture %s model (record) %s (retrace) %s' % m)
    # how stale is the main line's copy: the time since the GMP left the captured position (0: still current)
    hist = {}
    worst = []
    for k, o, r, part in rec:
        tr = (k + 1) * FRAME
        i = bisect.bisect_right(times, tr) - 1
        if i < 0 or ticks[i][0] < parts.get(part, 0):
            continue
        lag = None
        j = i
        while j >= 0 and tr - times[j] < 20 * FRAME:
            if (ticks[j][3], ticks[j][4]) == (o, r):
                lag = 0.0 if j == i else (times[j + 1] - 0) / FRAME
                lag = 0.0 if j == i else (tr - times[j + 1]) / FRAME
                break
            j -= 1
        key = 'never' if lag is None else '%d' % int(lag)
        hist[key] = hist.get(key, 0) + 1
        if lag is None or lag >= 1:
            worst.append((k, (o, r), lag))
    print('records by how many refreshes ago the GMP left the captured position:', dict(sorted(hist.items())))
    for w in sorted(worst, key=lambda w: -(w[2] or 99))[:12]:
        print('  record %d capture %s lag %s' % w)


def compare(got, path, limit=12):
    want = []
    for line in open(path):
        a = line.split(None, 1)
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
    return same, len(want)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('which', choices=sorted(RUNS))
    ap.add_argument('capture', nargs='?')
    ap.add_argument('--out')
    ap.add_argument('--ticks')
    ap.add_argument('--positions', help='the capture\'s .ticks: compare the music position per refresh')
    ap.add_argument('--dram', help='the capture\'s .dram: compare the sample memory at the end')
    ap.add_argument('--irqs', type=int, help='stop after this interrupt (default: the capture\'s last)')
    ap.add_argument('--no-end', action='store_true', help='play on after the demo\'s end (sync 13)')
    a = ap.parse_args()
    irqs = a.irqs
    if irqs is None and (a.capture or a.positions):
        irqs = 0
        if a.capture:
            with open(a.capture) as f:
                for line in f:
                    pass
                irqs = int(line.split()[0])
        if a.positions:
            with open(a.positions) as f:
                for line in f:
                    pass
                irqs = max(irqs, int(line.split()[7]) + 1)
    r = Run(a.which)
    r.go(irqs=irqs, no_end=a.no_end)
    if a.out:
        with open(a.out, 'w') as f:
            for s, t in r.port.log:
                f.write('%d %s\n' % (s, t))
    if a.ticks:
        with open(a.ticks, 'w') as f:
            f.write('# irq time_pit refresh order row tick sync   (refresh: time / FRAME; record k is written at '
                    'refresh k + 1)\n')
            for irq, t, fr, o, row, tk, sy in r.ticks:
                f.write('%d %.3f %.4f %d %d %d %d\n' % (irq, t, fr, o, row, tk, sy))
    if a.capture:
        compare(r.port.log, a.capture)
    if a.dram:
        check_dram(r.sd, a.dram)
    if a.positions:
        check_positions(r.ticks, a.positions, {p + 1: x['start_after'] for p, x in enumerate(RUNS[a.which])})


if __name__ == '__main__':
    main()
