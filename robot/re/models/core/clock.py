"""The clocks of notes-core.md section 4, from the event logs models/core/runs/p1..p7.ev (run_core.py, each part
from its snapshot; check_runs.py shows they reproduce full.ticks and full.gus).

For every part: where main enters it, the timer install and load, the first callback F, the callbacks (one per
refresh, scan line), the exit test that leaves (refresh X, line) and the music row that satisfied it, and, for every
record of full.frames, the callback count n of the image it shows and of its DAC:
  mode A parts 0x5b4bc, 0x61640, 0x6a942: the image last copied to A0000 before the end of the refresh (a copy that
      runs across the end gives a torn record);
  part 0x6b3a4: the same for its direct draw into A0000;
  mode B parts 0x5e143, 0x63069, 0x675a5: the page whose start address was written before the refresh's retrace
      (the address is latched at the retrace start, line 490);
  the DAC: the frame being drawn when it was last written.
A frame drawn after the retrace wait of refresh j has n = the callbacks done by then (the callback of j included).
Refreshes in which the main loop misses the retrace (its wait sees no retrace although the callback ran) are listed
with the GUS timer interrupt whose handler (it waits inside for volume-ramp interrupts, full.gus) covers the
retrace.

  python3 models/core/clock.py            summary
  python3 models/core/clock.py --table    also writes models/core/record_clock.txt
"""
import os, sys, bisect
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from capture import events, ticks

HERE = os.path.dirname(os.path.abspath(__file__))
RE = os.path.dirname(os.path.dirname(HERE))
RUNS = os.path.join(HERE, 'runs')
PARTS = ['5b4bc', '5e143', '63069', '61640', '675a5', '6a942', '6b3a4']
RUNOF = dict(zip(PARTS, ['p1', 'p2', 'p3', 'p4', 'p5', 'p6', 'p7']))
KIND = {'5b4bc': 'A', '5e143': 'B', '63069': 'B', '61640': 'A', '675a5': 'B', '6a942': 'A', '6b3a4': 'A7'}
VRS = {'A': 442, 'A7': 442, 'B': 490}
VT = {'A': 524, 'A7': 524, 'B': 527}
# exit conditions (pattern counter [0x3d986], row word [0x3d983]); 0x6b3a4 leaves on the volume fade
EXIT = {'5b4bc': lambda o, r: o >= 19 or (o >= 18 and r >= 61),
        '5e143': lambda o, r: o >= 27 or (o >= 26 and r >= 62),
        '63069': lambda o, r: o >= 35 or (o >= 34 and r >= 33),
        '61640': lambda o, r: o >= 43,
        '675a5': lambda o, r: o >= 51,
        '6a942': lambda o, r: o >= 55 or (o >= 54 and r >= 58),
        '6b3a4': None}


def gus_handlers():
    """[(tick, t_start, t_busy_end)] from full.gus: a timer interrupt and the last ramp interrupt before the next
    timer interrupt (the handler waits for them with interrupts on)"""
    out = []
    for ln in open(os.path.join(RE, 'full.gus')):
        f = ln.split()
        if len(f) == 4 and f[1] == 'irq':
            t = float(f[3])
            if 't' in f[2]:
                out.append([int(f[0]), t, t])
            elif out:
                out[-1][2] = t
    return out


def rows_list():
    rows = []
    for ln in open(os.path.join(HERE, 'rows.txt')):
        if ln.startswith('#'):
            continue
        f = ln.split()
        rows.append((int(f[0]), int(f[1]), int(f[4]), float(f[5])))   # order, row, tick, time
    return rows


def analyse(part, ev, T):
    kind = KIND[part]
    vrs = VRS[kind]
    out = dict(part=part, kind=kind, cb={}, img={}, dac={}, torn={}, wret=set(), restore=None, entry=None,
               install=None, load=None, setup_end=None, starts={}, copies={}, tops={})
    active = False
    drawn = 0
    cur = None
    cur_dac = None
    copying = None
    last_start = None
    latched = -1
    for e in ev:
        kind_e, k, line, t, p, cbn = e[0], e[1], e[2], e[3], e[4], e[5]
        if kind_e == 'part':
            if e[12].strip() == part:
                active = True
                out['entry'] = (k, line)
                continue
            elif active:
                break
        if not active:
            continue
        if kind == 'B' and latched < k and (line >= vrs or kind_e == 'rec'):
            if last_start is not None:
                cur = last_start
            latched = k
        if kind_e == 'rec':
            out['img'][k] = cur
            out['dac'][k] = cur_dac
            if copying is not None and copying[1] <= k:
                out['torn'][k] = copying[0]
            continue
        if p != part:
            continue
        if kind_e == 'cb':
            out['cb'].setdefault(k, []).append(line)
        elif kind_e == 'wret':
            drawn = cbn
            out['wret'].add(k)
        elif kind_e == 'cstart' and kind != 'B':
            copying = (drawn, k)
        elif kind_e == 'copy':
            cur = drawn
            copying = None
            out['copies'].setdefault(k, []).append(line)
        elif kind_e == 'top':
            out['tops'].setdefault(k, []).append(line)
        elif kind_e == 'start':
            last_start = drawn
            out['starts'].setdefault(k, []).append(line)
        elif kind_e == 'dac':
            cur_dac = drawn
        elif kind_e == 'restore':
            out['restore'] = (k, line, cbn, e[9], e[8])
        elif kind_e == 'install':
            out['install'] = (k, line)
        elif kind_e == 'load':
            out['load'] = (k, line)
    out['F'] = min(out['cb']) if out['cb'] else None
    return out


def main():
    table = '--table' in sys.argv
    T = ticks()
    tstart = [r['t'] for r in T]
    hand = gus_handlers()
    hstart = [h[1] for h in hand]
    rows = rows_list()
    res = {}
    for part in PARTS:
        ev = events(os.path.join(RUNS, RUNOF[part] + '.ev'))
        res[part] = analyse(part, ev, T)
    entries = [res[p]['entry'][0] for p in PARTS] + [len(T)]
    print('refresh k starts at full.ticks time t_k; lines: mode A 524 per refresh (retrace 442..443), mode B 527 '
          '(retrace 490..491)\n')
    for i, part in enumerate(PARTS):
        r = res[part]
        kind, vrs, vt = r['kind'], VRS[r['kind']], VT[r['kind']]
        F = r['F']
        k_end = entries[i + 1] - 1
        X = r['restore'][0] if r['restore'] else None
        cbk = sorted(r['cb'])
        multi = [k for k in cbk if len(r['cb'][k]) != 1]
        gaps = [k for k in range(F, cbk[-1] + 1) if k not in r['cb']]
        lines = [l for k in cbk for l in r['cb'][k]]
        last_loop = X if X is not None else k_end
        missed = [k for k in range(F, last_loop) if k in r['cb'] and k not in r['wret']]
        print('%s (%s): entered %d:%.1f, install %d:%.1f, load %d:%.1f, first callback F = %d; %d callbacks, '
              'lines %.2f..%.2f, refreshes with other than one: %s %s' % (
                  part, kind, r['entry'][0], r['entry'][1], r['install'][0], r['install'][1], r['load'][0],
                  r['load'][1], F, len(lines), min(lines), max(lines), multi[:5], gaps[:5]))
        if r['restore']:
            k, line, cbn, pat, rw = r['restore']
            print('    exit: restore at %d:%.2f after callback %d, position seen %d:%d' % (k, line, cbn, pat, rw))
        if EXIT[part]:
            j = next(j for j, x in enumerate(rows) if EXIT[part](x[0], x[1]))
            o, rw, tick, tt = rows[j]
            kk = bisect.bisect_right(tstart, tt) - 1
            print('    exit row %d:%02d (tick %d, %.6f s) in refresh %d line %.2f; X - that refresh = %d' % (
                o, rw, tick, tt, kk, (tt - tstart[kk]) / (tstart[kk + 1] - tstart[kk]) * vt, (X or 0) - kk))
        # where the exit test runs: after the copy (A), after the retrace wait (0x5e143, 0x63069), after the
        # start address write (0x675a5)
        if part in ('5b4bc', '61640', '6a942'):
            tl = [min(v) for v in r['copies'].values()]
        elif part == '675a5':
            tl = [max(v) for v in r['starts'].values()]
        elif part == '6b3a4':
            tl = [min(v) for v in r['copies'].values()]
        else:
            tl = [492.0]
        print('    exit test (once per frame) at lines %.2f..%.2f (median %.2f)' % (
            min(tl), max(tl), sorted(tl)[len(tl) // 2]))
        # images
        recs = list(range(r['entry'][0], k_end + 1))
        rule_off = {}
        late = []
        for k in recs:
            n = r['img'].get(k)
            if k < F or n is None:
                continue
            d = n - (k - F)
            rule_off[d] = rule_off.get(d, 0) + 1
            if d != 0:
                late.append((k, d))
        dac_off = {}
        for k in recs:
            n, dn = r['img'].get(k), r['dac'].get(k)
            if n is None or dn is None or k < F:
                continue
            dac_off[dn - n] = dac_off.get(dn - n, 0) + 1
        pre = [(k, r['img'].get(k)) for k in recs if k <= F]
        print('    records %d..%d: image n - (k - F): %s; DAC n - image n: %s; torn: %d' % (
            recs[0], recs[-1], dict(sorted(rule_off.items())), dict(sorted(dac_off.items())), len(r['torn'])))
        print('    records up to F (image n): %s' % pre)
        # missed retraces and their cause
        causes = []
        for k in missed:
            if k + 1 >= len(tstart):
                continue
            tv = tstart[k] + vrs * (tstart[k + 1] - tstart[k]) / vt
            te = tv + 2 * (tstart[k + 1] - tstart[k]) / vt
            j = bisect.bisect_right(hstart, te) - 1
            c = None
            while j >= 0 and hand[j][1] > tv - 0.02:
                if hand[j][2] > te:
                    c = hand[j]
                    break
                j -= 1
            slow = False
            if kind == 'B':     # the page was not written before the retrace: the draw was too slow
                prev = [l for l in r['starts'].get(k, [])]
                slow = not prev or min(prev) >= vrs
            if kind != 'B' and not [l for l in r['tops'].get(k, []) if l < vrs]:
                slow = True     # the loop reached its wait only after the retrace
            causes.append((k, 'slow' if slow and c is None else (None if c is None else (c[0], round((c[1] - tv) * 1e3, 3), round((c[2] - te) * 1e3, 3)))))
        unexplained = [k for k, c in causes if c is None]
        nslow = sum(1 for k, c in causes if c == 'slow')
        ngus = sum(1 for k, c in causes if c not in (None, 'slow'))
        print('    missed retraces: %d with a GUS handler across the retrace, %d after a draw that ended after the '
              'retrace' % (ngus, nslow))
        print('    retraces the main loop missed: %d %s; not explained by a GUS handler covering the retrace: %s' % (
            len(missed), missed[:12], unexplained[:12]))
        if causes:
            print('      e.g. (refresh, (tick, handler start - retrace start ms, handler end - retrace end ms)): %s' %
                  causes[:4])
        if late:
            print('      records off the rule: %d, first %s' % (len(late), late[:10]))
        res[part]['missed'] = missed
        res[part]['causes'] = dict(causes)
    # predicted misses: a GUS handler that starts before the retrace start and ends after the retrace end
    if table:
        with open(os.path.join(HERE, 'record_clock.txt'), 'w') as f:
            f.write('# every record k of full.frames: k, part, n = callbacks done when the frame its image shows was '
                    'drawn (- = no frame of this part yet), n of the frame whose palette its DAC holds, F (first '
                    'callback of the part), d = n - c(k-1) where c(j) = callbacks done by the end of refresh j '
                    '(0 = the rule; -1 after a missed retrace; part 0x6b3a4 draws every second refresh: -1 / -2), '
                    'notes: before-F (set-up and timer calibration), repeat (same frame as record k-1), torn m (a copy '
                    'or direct draw runs across the end of the refresh: its top rows already show frame m)\n')
            for k in range(len(T)):
                part = T[k]['part']
                if part not in res:
                    f.write('%d %s - - - - set-up\n' % (k, part))
                    continue
                r = res[part]
                n, dn, F = r['img'].get(k), r['dac'].get(k), r['F']
                c = sum(len(r['cb'][j]) for j in r['cb'] if j <= k - 1)
                note = []
                if k < F:
                    note.append('before-F')
                if n is not None and k > r['entry'][0] and r['img'].get(k - 1) == n:
                    note.append('repeat')
                if k in r['torn']:
                    note.append('torn %d' % r['torn'][k])
                d = '-' if n is None else '%d' % (n - c)
                f.write('%d %s %s %s %d %s %s\n' % (k, part, '-' if n is None else n, '-' if dn is None else dn, F,
                                                    d, ' '.join(note)))
    return res


if __name__ == '__main__':
    main()
