"""Checks the writer's model and the shared rand() replay (src/hyper/writer.cpp) against the original's runs.

    HYPER_WRITER_LOG=writer.txt hyper-remake --cues          (writes the model's passes)
    python3 tools/check_writer.py writer.txt                (inside the toolbox)

Reads hyper/re/full.clock (models/core/hooks_clock.py: per pass of the main loop the position read, the sync value
handled, the frame-routine call with rand()'s seed [0x4557f4], the script entries) and compares, pass by pass, the
seed at the frame-routine call, the sync value handled and how late (refreshes), and the script entries the pass runs.
Then it reads hyper/re/models/writer/runs/*.writer (models/writer/run_hyper.py --check-writer: per call of the
per-frame draw 0x405a48 its period, dt and the sprites, noise frames and glitch radii it drew) and compares, call by
call, every sprite's centre (x, y, to 0.01 pixel) and alpha (to 1e-4), the glitch radius and the noise frame with the
model's pass, where the call is one of the capture's (some of those runs drifted from the capture's timing: their
other calls are counted apart). Prints the passes and calls that match.
"""
import argparse
import ast
import collections
import glob
import os

HERE = os.path.dirname(os.path.abspath(__file__))
RE = os.path.join(HERE, '..', '..', 're')

ap = argparse.ArgumentParser()
ap.add_argument('model')
ap.add_argument('--runs', default=os.path.join(RE, 'models', 'writer', 'runs'))
ap.add_argument('--clock', default=os.path.join(RE, 'full.clock'))
ap.add_argument('-v', '--verbose', action='store_true')
a = ap.parse_args()

# the model: per counter c the pass's seed, sync, entries, sprites (sprite, x, y, alpha, blur) and noise frame
model = {}
cur = None
for line in open(a.model):
    f = line.split()
    if f[0] == 'f':
        cur = {'pass': int(f[1]), 'writer': f[3] == '1', 'seed': int(f[4], 16), 'sync': int(f[5]),
               'late': int(f[6]), 'sprites': [], 'noise': None, 'script': []}
        model[int(f[2])] = cur
    elif f[0] == 's':
        cur['sprites'].append((int(f[1]), float(f[2]), float(f[3]), float(f[4]), int(f[5])))
    elif f[0] == 'n':
        cur['noise'] = int(f[1])
    elif f[0] == 'e':
        cur['script'].append(int(f[1]))

# the clock: per pass (keyed by its counter at the call) the same, and the period of its writer call; where the logs
# of two runs have the same pass, the one that holds the whole pass (up to the next pass's read)
clock = {}
writer_pass = collections.defaultdict(list)


def keep(p, complete):
    if p is None or 'c' not in p:
        return
    p['complete'] = complete
    q = clock.get(p['c'])
    if q is None or (complete and not q['complete']):
        clock[p['c']] = p
    for period in p['writers']:
        if (p['c'], p['dt']) not in writer_pass[period]:
            writer_pass[period].append((p['c'], p['dt']))


pend = None
for line in open(a.clock):
    f = line.split()
    if line.startswith('# event'):
        keep(pend, False)
        pend = None
        continue
    if not f or f[0].startswith('#'):
        continue
    ev = f[0]
    if ev == 'pos':
        keep(pend, True)
        pend = {'sync': -1, 'late': 0, 'script': [], 'writers': []}
    elif pend is None:
        continue
    elif ev == 'sync':
        pend['sync'] = int(f[6])
        pend['late'] = int(f[3]) - int(f[7])
    elif ev in ('call', 'noframe') and 'c' not in pend:
        pend['c'] = int(f[3])
        pend['seed'] = int(f[5], 16)
        pend['dt'] = int(f[7]) if ev == 'call' else 0
    elif ev == 'writer' and 'c' in pend:
        pend['writers'].append(int(f[1]))
    elif ev == 'script' and 'c' in pend:
        pend['script'].append(int(f[6]))
keep(pend, False)

# pass by pass
count = collections.Counter()
first_bad = {}
for c_, q in sorted(clock.items()):
    m = model.get(c_)
    if m is None:
        count['missing'] += 1
        continue
    for key in ('seed', 'sync', 'late', 'script'):
        if key == 'late' and q['sync'] < 0:
            continue
        if key == 'script' and not q['script'] and not m['script']:
            continue
        count[key + ' passes'] += 1
        if m[key] == q[key]:
            count[key + ' ok'] += 1
        else:
            first_bad.setdefault(key, (c_, m[key], q[key]))
            if a.verbose:
                print('pass %d: %s model %s, capture %s' % (c_, key, m[key], q[key]))
for key in ('seed', 'sync', 'late', 'script'):
    print('%-6s %5d / %5d passes%s' % (key, count[key + ' ok'], count[key + ' passes'],
                                      '' if key not in first_bad else '   first differs at counter %d: %s, capture %s'
                                      % first_bad[key]))
if count['missing']:
    print('passes not in the model: %d' % count['missing'])

# the writer's sprites
by_pass = {m['pass']: (c_,) for c_, m in model.items()}
total = collections.Counter()
for path in sorted(glob.glob(os.path.join(a.runs, '*.writer'))):
    run = os.path.splitext(os.path.basename(path))[0]
    seen = collections.Counter()
    used = collections.Counter()
    for line in open(path):
        if not line.startswith('frame '):
            continue
        period, dt = int(line.split()[1]), int(line.split()[3])
        log = ast.literal_eval(line[line.index('log ') + 4:].strip())
        sprites = [e for e in log if isinstance(e, tuple) and e and e[0] == 'sprite']
        noise = [e for e in log if isinstance(e, tuple) and e and e[0] == 'noise']
        glitch = {e[1]: e[2] for e in log if isinstance(e, tuple) and e and e[0] == 'glitch'}
        passes = writer_pass.get(period, [])
        k = used[period]
        used[period] += 1
        if not sprites and not noise:
            continue
        if k >= len(passes) or passes[k][1] != dt:
            seen['other timing'] += 1    # the run's frame is not one of the capture's (its emulation ran otherwise)
            continue
        m = model.get(passes[k][0])
        if m is None or not m['writer']:
            seen['no model frame'] += 1
            continue
        if sprites:
            def same(mm):
                if mm is None or len(mm['sprites']) != len(sprites):
                    return False
                for (_, i, x, y, al), (j, mx, my, mal, blur) in zip(sprites, mm['sprites']):
                    if i != j or abs(x - mx) > 0.01 or abs(y - my) > 0.01 or abs(al - mal) > 1e-4:
                        return False
                    if i in glitch and max(0, glitch[i]) != blur and blur != 0:
                        return False
                return True
            seen['sprite calls'] += 1
            good = same(m)
            seen['sprite calls ok'] += good
            if not good:
                # the run's call is the model's previous or next pass: the run drew it a period off the capture
                nb = [model.get(c_) for c_ in by_pass.get(m['pass'] - 1, ()) + by_pass.get(m['pass'] + 1, ())]
                seen['a frame off'] += any(same(x) for x in nb)
            if a.verbose and not good:
                print(run, period, passes[k][0], sprites, glitch, m['sprites'])
        if noise:
            seen['noise calls'] += 1
            seen['noise calls ok'] += m['noise'] == noise[0][1]
    print('%-2s sprites %4d / %4d   noise %3d / %3d%s' % (
        run, seen['sprite calls ok'], seen['sprite calls'], seen['noise calls ok'], seen['noise calls'],
        ''.join('   %s %d' % (k, seen[k]) for k in ('a frame off', 'other timing', 'no model frame') if seen[k])))
    total += seen
print('all sprites %d / %d, noise %d / %d' % (total['sprite calls ok'], total['sprite calls'],
                                              total['noise calls ok'], total['noise calls']))
