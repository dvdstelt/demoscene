"""Model of MIDAS 0.50a's screen-synchronised timer as CONTRAST.EXE runs it (notes-core.md section 9), driven by
CONTRAST.XM's speed / tempo commands, in PIT clocks: the refresh counts (line 389.54), the retraces where the
main line resumes (line 412), and every player tick with the row it plays. Compared with full.ticks: the record at
which every music position appears.

usage: python3 timer_model.py [--events N]     (N: print the first N events)
In Python: simulate(until_order) -> (ticks, counts): ticks = [(time, order, row or None)], counts = [time]
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, '..', '..'))
import xmscan  # noqa: E402

PIT_HZ = 1193182
VGA_HZ = 25175000 / (800 * 449)
FRAME = PIT_HZ / VGA_HZ          # PIT clocks per refresh (17024.6)
LINE = FRAME / 449
SYNC = 34049                     # tmrGetScrSync in the capture
S = (950 * SYNC // 1000) >> 1    # 16,173
RM = (SYNC >> 1) - S             # 851
T0 = (19 + 412 / 449) * FRAME + 1e-4   # tmrSyncScr's PIT write: the retrace of period 19


def rate_to_p(bpm):
    return 0x71ca5f0 // (40 * bpm)


def song_rows(m):
    """(order, row, speed after the row's commands, bpm after) for the whole song"""
    speed, bpm = m['tempo'], m['bpm']
    for o, pi in enumerate(m['orders']):
        for r, row in enumerate(m['pats'][pi]):
            for (n, i, v, fx, par) in row:
                if fx == 0xf and par:
                    if par < 32:
                        speed = par
                    else:
                        bpm = par
            yield o, r, speed, bpm


def next_retrace(t):
    p = int((t - 412 * LINE) // FRAME) + 1
    return (p + 412 / 449) * FRAME + 1e-4


def simulate(play_count0=23863, first_row_tick=4):
    m = xmscan.load()
    rows = list(song_rows(m))
    st = dict(playCount=play_count0, scrCount=S, P=rate_to_p(m['bpm']), mode=2, next=T0 + S)

    def set_next(t):
        if st['playCount'] < 0:
            st['playCount'] = 10; st['mode'] = 1; st['next'] = t + 10
        elif st['playCount'] < st['scrCount']:
            st['mode'] = 1; st['next'] = t + st['playCount']
        else:
            if st['scrCount'] < 0:
                st['scrCount'] = 10
            st['mode'] = 2; st['next'] = t + st['scrCount']

    ticks, counts = [], []
    ntick = 0
    ri = 0                      # next row index
    due = first_row_tick        # tick number at which row ri is played
    while ri < len(rows):
        t = st['next']
        if st['mode'] == 2:
            counts.append(t)
            st['playCount'] -= st['scrCount'] + RM
            st['scrCount'] = S
            set_next(next_retrace(t))
        else:
            if st['playCount'] >= 0:
                st['scrCount'] -= st['playCount']
            st['playCount'] = st['P']
            set_next(t)
            ntick += 1
            row = None
            if ntick == due:
                o, r, speed, bpm = rows[ri]
                row = (o, r)
                ri += 1
                due += speed
                p = rate_to_p(bpm)
                if p != st['P']:
                    st['P'] = p
                    st['playCount'] = p
                    if st['mode'] == 1:
                        set_next(t)
            ticks.append((t, row))
    return ticks, counts


def main():
    from sheet import read_ticks
    ticks, counts = simulate()
    t = read_ticks(os.path.join(HERE, '..', '..', 'full.ticks'))
    first = {}
    for k in sorted(t):
        p = (t[k].order, t[k].row)
        if p[0] >= 0 and p not in first:
            first[p] = k
    if '--events' in sys.argv:
        n = int(sys.argv[sys.argv.index('--events') + 1])
        for tt, row in ticks[:n]:
            print('%.1f period %d line %.2f %s' % (tt, int(tt // FRAME), (tt / FRAME - int(tt // FRAME)) * 449, row or ''))
    ok = bad = 0
    for tt, row in ticks:
        if row is None or row == (0, 0) or row not in first:
            continue
        rec = int(tt // FRAME)
        if rec == first[row]:
            ok += 1
        else:
            bad += 1
            if bad <= 10:
                print('row %d:%02d model record %d (line %.1f), capture %d' % (
                    row[0], row[1], rec, (tt / FRAME - rec) * 449, first[row]))
    print('rows compared with full.ticks: %d at the same record, %d differ' % (ok, bad))
    end = [tt for tt, row in ticks if row == (118, 32)]
    print('model: 118:32 (sync 13, the end) at PIT %.0f = period %.2f' % (end[0], end[0] / FRAME))


if __name__ == '__main__':
    main()
