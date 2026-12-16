"""Writes src/hyper/frame_steps.h: the capture's main-loop schedule (hyper/re/notes-core.md "The main loop", PORT.md
"Time").

    python3 tools/frame_steps.py [CLOCK ...] > src/hyper/frame_steps.h        (inside the toolbox: numpy)

The original draws a picture whenever the previous one is done: each pass of the main loop reads the music position,
handles the sync value that came, waits until the refresh counter [0x45dba0] differs from the previous pass's, calls
the part's frame routine (or, with none, the end of frame alone) and runs the script entries the position it read
has reached. In the capture the parts drew 0.56 to 1.0 frames per refresh, and showed each picture 0 to 3 refreshes
after the one its pass began in. This tool lists every pass from the music's start to the end: the counter it saw
(its iteration), the instant of its position read and the record from which the capture shows its picture; and the
parts' counter bases. These are values measured from the capture, not data of the program.

Reads the clock logs (default hyper/re/full.clock; models/core/hooks_clock.py says how to make them; several logs of
runs from several snapshots are merged by pass) and hyper/re/full.ticks, and checks the one against the other: the
frame-routine calls per record (the draws column) and the counter of every call.
"""
import collections
import os
import sys

import numpy as np

RE = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 're')
LINES = 525                 # lines per refresh period; the retrace (where the counters change) starts at line 490
RETRACE = 490
FIRST_RECORD = 432          # record c + 432 is the first that can show the picture of iteration c
READ_OFFSET = 430 + RETRACE / LINES     # [0x45dba0] becomes c at record scale READ_OFFSET + c


def fail(msg):
    sys.exit('frame_steps.py: ' + msg)


# full.ticks: per record k the part counter [0x45db9c], [0x45dba0], the frame routine and the calls so far
ticks = {}
for line in open(os.path.join(RE, 'full.ticks')):
    if line.startswith('#'):
        continue
    f = line.split()
    ticks[int(f[0])] = (int(f[5]), int(f[6]), int(f[8], 16), int(f[9]))
last_record = max(ticks)


# The clock logs. A pass begins with its position read (and the sync value main handles after it), then its
# frame-routine call (or the end of frame alone); its picture's flip and its script entries follow.
def read_clock(path):
    out, cur = [], None
    for line in open(path):
        f = line.split()
        if line.startswith('# event'):           # a run's header: logs of several runs can follow each other
            if cur is not None and 'c' in cur:
                cur['partial'] = True
                out.append(cur)
            cur = None
            continue
        if not f or f[0].startswith('#'):
            continue
        ev, period, ln, refresh2 = f[0], int(f[1]), float(f[2]), int(f[3])
        at = period - 1 + ln / LINES        # the record scale: record k is taken at the start of period k + 1
        if ev == 'pos':
            if cur is not None and 'c' in cur:
                out.append(cur)              # the next pass has begun
            cur = {'read': at, 'flip': None, 'script': []}
        elif cur is None and ev in ('call', 'noframe'):
            cur = {'read': None, 'flip': None, 'script': [], 'partial': True}   # its read came before the run
            cur.update(c=refresh2, frame=ev == 'call', call=at)
        elif cur is None:
            continue
        elif ev in ('call', 'noframe') and 'c' not in cur:
            cur.update(c=refresh2, frame=ev == 'call', call=at)
        elif ev == 'flip' and 'c' in cur and cur['flip'] is None:
            cur['flip'] = period
        elif ev == 'script' and 'c' in cur:
            cur['script'].append(int(f[6]))
    if cur is not None and 'c' in cur:
        cur['partial'] = True                # the run stopped in this pass (or the demo ended)
        out.append(cur)
    return out


paths = sys.argv[1:] or [os.path.join(RE, 'full.clock')]
by_counter = {}
for path in paths:
    if not os.path.exists(path):
        fail('no %s: make it with hyper/re/models/core/hooks_clock.py (see there)' % path)
    for p in read_clock(path):
        q = by_counter.get(p['c'])
        if q is None or (q.get('partial') and not p.get('partial')):
            by_counter[p['c']] = p
        elif not p.get('partial') and (abs(q['call'] - p['call']) > 1e-3 or q['flip'] != p['flip'] or
                                       q['script'] != p['script']):
            fail('%s: pass %d differs from an earlier log' % (path, p['c']))
passes = [by_counter[k] for k in sorted(by_counter)]
if not passes:
    fail('no passes in %s' % ' '.join(paths))

# The first pass (counter 1, no frame routine: entries 0 and 1 start space2 and the writer) comes before the snapshot
# at the music's start: its read sees 0:00 (MIDASplayModule ran in period 431), its wait ends at the retrace of period
# 432 and nothing new is drawn. The second pass's read came before the snapshot too, at row 0 (taken half a refresh
# before its counter; nothing depends on it).
if passes[0]['c'] == 2 and passes[0]['read'] is None:
    passes[0]['read'] = READ_OFFSET + 2 - 0.5
if passes[0]['c'] != 1:
    passes.insert(0, {'c': 1, 'frame': False, 'read': 431.0, 'call': READ_OFFSET + 1, 'flip': FIRST_RECORD,
                      'script': [0, 1]})
if any(p['read'] is None for p in passes):
    fail('a pass without its position read')
gaps = [(a['c'], b['c']) for a, b in zip(passes, passes[1:]) if b['c'] - a['c'] > 9]
if gaps:
    fail('passes missing between counters %s' % ', '.join('%d and %d' % g for g in gaps))
if not passes[-1]['script']:
    fail('the logs end at counter %d, before the script ends' % passes[-1]['c'])

# checks against full.ticks: the frame-routine calls per record and the counter of every call
calls = collections.Counter(int(np.floor(p['call'])) + 1 for p in passes if p['frame'])
for k in range(FIRST_RECORD + 1, min(last_record, int(passes[-1]['call']))):
    if calls[k] != ticks[k][3] - ticks[k - 1][3]:
        fail('record %d: %d frame-routine calls in the logs, %d in full.ticks' % (k, calls[k],
                                                                                 ticks[k][3] - ticks[k - 1][3]))
for p in passes:
    k = int(np.floor(p['call'])) + 1       # the record taken after the call
    before_retrace = p['call'] - (k - 1) < (RETRACE - 0.5) / LINES
    if k in ticks and p['c'] != ticks[k][1] - (1 if before_retrace else 0):
        fail('the call at %.3f: counter %d, full.ticks has %d at record %d' % (p['call'], p['c'], ticks[k][1], k))
    if p['flip'] is None:
        fail('pass %d shows no picture' % p['c'])

c = np.array([p['c'] for p in passes])
if np.any(np.diff(c) < 1):
    fail('the counter does not grow from pass to pass')
dt = np.diff(c, prepend=c[0])
flip = np.maximum.accumulate(np.array([p['flip'] for p in passes]))   # a picture is never shown before an earlier one
shown = flip - (c + FIRST_RECORD)
read = np.round((np.array([p['read'] for p in passes]) - (READ_OFFSET + c)) * LINES * 10).astype(int)
if dt.max() > 9 or shown.min() < -1 or shown.max() > 8 or np.abs(read).max() > 32767:
    fail('a step, a delay or a read out of range: %d, %d .. %d, %d' % (dt.max(), shown.min(), shown.max(),
                                                                        np.abs(read).max()))

# The parts' counter bases: [0x45dba0] - [0x45db9c] where a frame routine is set (the start-ups reset [0x45db9c]
# while they load, which can take a refresh or two past the pass that runs them; a set-up that resumes a part
# restores its count).
bases = []
prev = None
for k in range(FIRST_RECORD, last_record + 1):
    fn = ticks[k][2]
    if fn and fn != prev:
        bases.append((fn, ticks[k][1] - ticks[k][0]))
    prev = fn

hist = lambda a: ' '.join('%d: %d' % kv for kv in sorted(collections.Counter(a.tolist()).items()))
print('%d passes, counters %d .. %d; steps %s; shown after %s; %d bases' % (
    len(passes), c[0], c[-1], hist(dt[1:]), hist(shown), len(bases)), file=sys.stderr)


def digits(values, per=100):
    return '\n'.join('    "%s"' % ''.join(str(v) for v in values[i:i + per]) for i in range(0, len(values), per))


def rows(values, per=16):
    return '\n'.join('    ' + ' '.join('%d,' % v for v in values[i:i + per]) for i in range(0, len(values), per))


print('''// Generated by tools/frame_steps.py from hyper/re/full.clock and hyper/re/full.ticks: the capture's main-loop schedule
// (hyper/re/notes-core.md "The main loop", PORT.md "Time"). Values measured from the capture: its %d passes of the main
// loop from the music's start to the end, and the parts' counter bases.
#pragma once
#include <cstdint>

namespace hyper::frame_steps {

// Pass j saw the refresh counter [0x45dba0] = c_j (its iteration): c_0 = kFirstCounter, c_j = c_(j-1) + kSteps[j] - '0'
// ([0x498948], the refreshes since the previous pass; kSteps[0] is '0').
inline constexpr int kFirstCounter = %d;
inline constexpr int kPasses = %d;
inline constexpr char kSteps[kPasses + 1] =
%s;

// The record from which the capture shows pass j's picture: c_j + 432 + kShown[j] - '1' (from its page flip; a
// picture replaced within the same refresh is never shown, and its record is the next one's).
inline constexpr char kShown[kPasses + 1] =
%s;

// The instant of pass j's position read (main's MIDASgetPlayStatus, right after the previous pass's frame and script
// entries) and its sync handling, relative to the retrace where [0x45dba0] became c_j, in tenths of a line (525 lines
// per refresh): negative before it (the pass then waits for the retrace), positive when the previous frame ended later
// and the pass started at once.
inline constexpr int16_t kRead[kPasses] = {
%s
};

// [0x45dba0] - [0x45db9c] from each pass that sets a part's frame routine on, in time order: the frame routine and the
// base (the counter [0x45dba0] at which its start-up or set-up left [0x45db9c] at 0).
struct Base {
    uint32_t frame;
    int base;
};
inline constexpr Base kBases[] = {
%s
};

}  // namespace hyper::frame_steps''' % (
    len(passes), c[0], len(passes), digits(dt.tolist()), digits((shown + 1).tolist()), rows(read.tolist()),
    '\n'.join('    {0x%x, %d},' % b for b in bases)))
