"""Checks that the event-log runs (models/core/runs/p0..p7) reproduce the capture: their .ticks equal full.ticks
(every column but the EIP), and from a snapshot their GUS timer interrupts come at the times of full.gus."""
import os
HERE = os.path.dirname(os.path.abspath(__file__))
RE = os.path.dirname(os.path.dirname(HERE))


def rows(path):
    out = {}
    for ln in open(path):
        if ln.startswith('#'):
            continue
        f = ln.split()
        out[int(f[0])] = f[:-1]
    return out


def irqs(path):
    out = {}
    for ln in open(path):
        f = ln.split()
        if len(f) == 4 and f[1] == 'irq' and f[2] == 't':
            out[int(f[0])] = float(f[3])
    return out


full = rows(os.path.join(RE, 'full.ticks'))
fg = irqs(os.path.join(RE, 'full.gus'))
for n in range(8):
    p = os.path.join(HERE, 'runs', 'p%d' % n)
    r = rows(p + '.ticks')
    ks = sorted(r)
    bad = [k for k in ks if k in full and r[k] != full[k]]
    missing = [k for k in ks if k not in full]
    eip = sum(1 for ln in open(p + '.ticks') if not ln.startswith('#'))
    g = irqs(p + '.gus')
    gd = [i for i in g if i in fg and abs(g[i] - fg[i]) > 1e-6]
    off = sorted(set(round(g[i] - fg[i], 6) for i in gd))[:3]
    print('p%d: records %d..%d: %s; GUS timer interrupts %d..%d: %s' % (
        n, ks[0], ks[-1], 'equal to full.ticks' if not bad and not missing else '%d differ (%s), %d beyond' % (
            len(bad), bad[:5], len(missing)),
        min(g) if g else -1, max(g) if g else -1,
        'times equal to full.gus' if not gd else '%d differ (offsets %s)' % (len(gd), off)))
