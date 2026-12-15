"""One pass through Hypermmx.xm as HYPER.exe plays it (player.py's timer and MIDAS port): the speed, tempo and sync
changes with the interrupt, PIT time and refresh of the tick that reads their row, the start of every order, and the
player tick statistics (intervals per tempo, ticks moved to 10 clocks after a retrace).

usage (inside the toolbox, from hyper/re/models/music):
  python3 songinfo.py [--irqs N] [--events FILE] [--orders FILE] [--ticks FILE]
"""
import argparse

import player


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--irqs', type=int)
    ap.add_argument('--events')
    ap.add_argument('--orders')
    ap.add_argument('--ticks')
    a = ap.parse_args()
    r = player.Run()
    events = []
    orders = []
    state = {'speed': None, 'tempo': None, 'sync': -1}

    def on_irq(run):
        g = run.gmp
        if not run.ticks or run.ticks[-1][0] != run.timer.irqs:
            return
        irq, t, fr, o, row, tk, sy = run.ticks[-1]
        if tk != 0:
            return
        ch = []
        if g.speed != state['speed']:
            ch.append('speed %d' % g.speed)
        if g.tempo_global != state['tempo']:
            ch.append('tempo %d' % g.tempo_global)
        if g.sync != state['sync'] or any(s[0] == irq for s in run.syncs):
            ch.append('sync %d' % g.sync)
        state.update(speed=g.speed, tempo=g.tempo_global, sync=g.sync)
        if ch:
            events.append((o, row, ', '.join(ch), irq, t, fr))
        if row == 0:
            orders.append((o, irq, t, fr))
    r.go(irqs=a.irqs, on_irq=on_irq)
    # every tick, not only row ticks: which ones the 10-clock clamp moved
    clamped = 0
    for irq, t, fr, o, row, tk, sy in r.ticks:
        k = int((t - 490 * player.LINE) // player.FRAME)
        if t - player.retrace(k) < 10.5:
            clamped += 1
    print('ticks: %d (interrupts %d .. %d), %d of them 10 clocks after a retrace (the count ran out between a screen '
          'interrupt and its retrace)' % (len(r.ticks), r.ticks[0][0], r.ticks[-1][0], clamped))
    print('first ticks:', ', '.join('irq %d t %.1f refresh %.3f' % (x[0], x[1], x[2]) for x in r.ticks[:6]))
    last = r.ticks[-1]
    print('last tick: irq %d refresh %.3f order %d row %d' % (last[0], last[2], last[3], last[4]))
    for e in events:
        print('order %2d row %2d  %-28s irq %6d  t %13.1f  refresh %10.3f' % e)
    if a.events:
        with open(a.events, 'w') as f:
            f.write('# order row change irq time_pit refresh (of the tick that reads the row)\n')
            for e in events:
                f.write('%d %d %s %d %.3f %.4f\n' % (e[0], e[1], e[2].replace(' ', ''), e[3], e[4], e[5]))
    if a.orders:
        with open(a.orders, 'w') as f:
            f.write('# order irq time_pit refresh (of the tick that reads row 0)\n')
            for o in orders:
                f.write('%d %d %.3f %.4f\n' % o)
    if a.ticks:
        with open(a.ticks, 'w') as f:
            f.write('# irq time_pit refresh order row tick sync\n')
            for irq, t, fr, o, row, tk, sy in r.ticks:
                f.write('%d %.3f %.4f %d %d %d %d\n' % (irq, t, fr, o, row, tk, sy))
    n = len(r.ticks)
    print('mean tick interval: %.3f PIT clocks over %d ticks' % ((r.ticks[-1][1] - r.ticks[0][1]) / (n - 1), n))
    return r


if __name__ == '__main__':
    main()
