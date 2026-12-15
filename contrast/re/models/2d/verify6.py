"""Check the part 6 model (part6.py) against a run of the scope's run_contrast.py copy with --grab records:
<run>.var<p> / .ang<p> (the variables before the transform, every frame) and <run>.buf<p> (the 200 screen rows of the
frame buffer after drawing and dissolving, every 8th counter) for the phases p = 1, 2, 3.

usage: python3 verify6.py runs/p6             the variables and the drawn buffers
       python3 verify6.py runs/p6 records     the run's VGA records and DAC (needs the .frames)
       python3 verify6.py ../../full.frames capture [N]   every Nth record of part 6 in a capture, without grabs
"""
import bisect
import struct
import sys
import os

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import grabs   # noqa: E402
import part6   # noqa: E402


def main():
    run = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, 'runs', 'p6')
    p = part6.Part6()
    for ph in (1, 2, 3):
        var = grabs.read(run + '.var%d' % ph, 0x70)
        ang = grabs.read(run + '.ang%d' % ph, 8)
        bad = 0
        cs = []
        for (f, c, v), (_, _, a) in zip(var, ang):
            vv = grabs.p6vars(v)
            a1, a2, a3 = struct.unpack('<3h', a[:6])
            pts, aa, D, cx, cy, k = p.state(ph, c)
            base = vv['frames'] if ph < 3 else vv['ptr'] - 2
            fidx = (vv['ptr'] - base) // (vv['N'] * 8) if ph < 3 else 0
            want = [(aa[0] & 0xffff), (aa[1] & 0xffff), (aa[2] & 0xffff), D, cx, cy, k]
            got = [a1 & 0xffff, a2 & 0xffff, a3 & 0xffff, vv['D'], vv['cx'], vv['cy'], vv['k'] if ph < 3 else -1]
            if ph < 3:
                ref = p.debut if ph == 1 else p.fleur
                fm = [i for i, fr in enumerate(ref) if fr is pts][0]
                want.append(fm)
                got.append(fidx)
            if want != got:
                bad += 1
                if bad <= 5:
                    print('  phase %d frame %d counter %d: model %s run %s' % (ph, f, c, want, got))
            cs.append(c)
        print('phase %d: %d frames (counter %d..%d, %d distinct), state mismatches %d' % (
            ph, len(var), cs[0] if cs else -1, cs[-1] if cs else -1, len(set(cs)), bad))
        buf = grabs.read(run + '.buf%d' % ph, 0x25800)
        nd = 0
        # the buffer is grabbed after the drawing, when the counter may have moved on: take the counter of the
        # same loop iteration from the variable grab before it (the last one at or before the same refresh)
        vf = [f for f, c, v in var]
        vc = [c for f, c, v in var]
        import bisect
        for f, c0, b in buf:
            c = vc[bisect.bisect_right(vf, f) - 1]
            got = np.frombuffer(b, '<i2').reshape(200, 384)[:, 32:352]
            m = p.frame(ph, c)[32:232, 32:352].astype(np.int16)
            d = int((got != m).sum())
            if d:
                nd += 1
                if nd <= 5:
                    print('  phase %d frame %d counter %d: %d words differ' % (ph, f, c, d))
        print('phase %d: %d buffers (every 8th counter at the grab), %d with differences' % (ph, len(buf), nd))


if __name__ == '__main__' and not (len(sys.argv) > 2 and sys.argv[2] in ('records', 'capture')):
    main()


def dac_model(ph, c):
    if ph == 1:
        k = c if c < 64 else 63
    elif ph == 2:
        k = 63
    else:
        k = c if c < 64 else 63
        if 1680 <= c < 1744:
            k = 63 - (c - 1680)
        elif c >= 1744:
            k = 0
    pal = part6.fade(k).copy()
    pal[0] = 0
    return pal


def records(run):
    """The VGA records of the run against the model. A record at counter c shows, above the copy's position, the
    frame drawn by the last iteration that started before c, and below it the frame before that (the copy runs
    during the display); when no iteration started at c the whole record is the last copied frame."""
    from sheet import open_frames, indexed, read_ticks
    p = part6.Part6()
    raw, n = open_frames(run + '.frames')
    ticks = read_ticks(run + '.ticks')
    f0 = min(ticks)
    drawn = {}
    for ph in (1, 2, 3):
        drawn[ph] = sorted(c for _, c, _ in grabs.read(run + '.var%d' % ph, 0x70))
    recs = [k for k in sorted(ticks) if ticks[k].part == 6 and k - f0 < n]
    seg, last = 0, None
    cache = {}

    def shown(ph, d):
        if (ph, d) not in cache:
            cache.clear()
            cache[(ph, d)] = part6.screen(p.frame(ph, d))
        return cache[(ph, d)]

    stats = {}
    for k in recs[::3]:
        t = ticks[k]
        c = t.frames
        if last is not None and c < last:
            seg += 1
        last = c
        if seg == 0 or seg > 3:
            continue
        ph = seg
        px, pal = indexed(raw, k - f0)
        ds = drawn[ph]
        i = bisect.bisect_left(ds, c)              # ds[i - 1] < c
        if i < 2:
            continue
        new = shown(ph, ds[i - 1])
        rows_new = (px == new).all(1)
        st = stats.setdefault(ph, dict(n=0, whole=0, torn=0, other=0, tears=[], dac=0, dacprev=0, bad=[]))
        st['n'] += 1
        if rows_new.all():
            st['whole'] += 1
        else:
            old = shown(ph, ds[i - 2]) if ds[i - 2] != ds[i - 1] else new
            t = int(np.argmin(rows_new))
            if rows_new[:t].all() and (px[t:] == old[t:]).all(1).all() or \
                    rows_new[:t].all() and (px[t + 1:] == old[t + 1:]).all(1).all():
                st['torn'] += 1
                st['tears'].append(t)
            else:
                st['other'] += 1
                if len(st['bad']) < 5:
                    st['bad'].append((k, c, int((px != new).sum())))
        if (dac_model(ph, c) == pal).all():
            st['dac'] += 1
        elif (dac_model(ph, c - 1) == pal).all():
            st['dacprev'] += 1
    for ph, st in sorted(stats.items()):
        tears = st['tears']
        print('phase %d: %d records (every 3rd): %d whole frames, %d torn (new frame above row %s, the frame '
              'before below), %d other %s; DAC as the model at this counter %d, at the counter before %d' % (
                  ph, st['n'], st['whole'], st['torn'], '%d..%d' % (min(tears), max(tears)) if tears else '-',
                  st['other'], st['bad'], st['dac'], st['dacprev']))


if __name__ == '__main__' and len(sys.argv) > 2 and sys.argv[2] == 'records':
    records(sys.argv[1])


def capture(frames_path, every=5):
    """Part 6 in a capture without grabs: each record at counter c must be the frame drawn at some d1 < c (c - d1
    in 1..3) whole, or torn with the frame drawn at some d2 < d1 below the tear."""
    from sheet import open_frames, indexed, read_ticks
    p = part6.Part6()
    raw, n = open_frames(frames_path)
    ticks = read_ticks(frames_path.rsplit('.', 1)[0] + '.ticks')
    f0 = min(ticks)
    recs = [k for k in sorted(ticks) if ticks[k].part == 6 and k - f0 < n]
    print('part 6 records', recs[0], '..', recs[-1], len(recs))
    seg, last = 0, None
    starts = {}
    phases = []
    for k in recs:
        c = ticks[k].frames
        if last is not None and c < last:
            seg += 1
            starts[seg] = (k, ticks[k].order, ticks[k].row)
        last = c
        phases.append((k, seg, c))
    print('phase starts (record, order, row):', starts)
    cache = {}

    def shown(ph, d):
        if (ph, d) not in cache:
            if len(cache) > 12:
                cache.clear()
            cache[(ph, d)] = part6.screen(p.frame(ph, d))
        return cache[(ph, d)]

    stats = {}
    for k, ph, c in phases[::every]:
        if ph < 1 or ph > 3 or c < 6:
            continue
        px, pal = indexed(raw, k - f0)
        st = stats.setdefault(ph, dict(n=0, whole={}, torn={}, other=[], dac=0, dacprev=0))
        st['n'] += 1
        found = False
        for d1 in (c - 1, c - 2, c - 3):
            rows = (px == shown(ph, d1)).all(1)
            if rows.all():
                st['whole'][c - d1] = st['whole'].get(c - d1, 0) + 1
                found = True
                break
            t = int(np.argmin(rows))
            if t == 0 or not rows[:t].all():
                continue
            for d2 in (d1 - 1, d1 - 2, d1 - 3):
                old = shown(ph, d2)
                if (px[t:] == old[t:]).all(1).all() or (px[t + 1:] == old[t + 1:]).all(1).all():
                    key = (c - d1, d1 - d2)
                    st['torn'][key] = st['torn'].get(key, 0) + 1
                    found = True
                    break
            if found:
                break
        if not found and len(st['other']) < 8:
            st['other'].append((k, c))
        if (dac_model(ph, c) == pal).all():
            st['dac'] += 1
        elif (dac_model(ph, c - 1) == pal).all():
            st['dacprev'] += 1
    for ph, st in sorted(stats.items()):
        print('phase %d: %d records (every %dth): whole {c - d: count} %s, torn {(c - d1, d1 - d2): count} %s, '
              'unexplained %s; DAC at c %d, at c - 1 %d' % (ph, st['n'], every, st['whole'], st['torn'],
                                                              st['other'], st['dac'], st['dacprev']))


if __name__ == '__main__' and len(sys.argv) > 2 and sys.argv[2] == 'capture':
    capture(sys.argv[1], int(sys.argv[3]) if len(sys.argv) > 3 else 5)
