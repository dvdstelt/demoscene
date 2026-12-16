"""run_hyper.py with a log of the clock events, to see when each counter changes relative to the retrace, the page
flip and the music tick.

usage: python3 events.py --events runs/X.events [run_hyper.py's arguments]
  e.g. python3 events.py --load --snap ../../snaps/f2236.snap --out runs/ev2236 --frames 2400 --no-frames \
           --events runs/ev2236.events

It writes runs/run_hyper_events.py (run_hyper.py plus the hooks below) and runs it. The log has one line per event:
  event period line refresh2 refresh order row
period = int(PIT time / refresh period), line = 0 .. 525 within it (line 0 = first displayed line, the retrace is at
lines 490 .. 491); record k of .ticks / .frames is taken at the start of period k + 1. refresh2 = [0x45dba0],
refresh = [0x45db9c], draws = end-of-frame calls so far, order / row = the music position. Events:
  preVR 0x400e80, inVR 0x400e94 (the timer callbacks), player 0x41da90 (one player tick: sound device + music
  player), sync 0x400d2c (the music sync callback), wakeup 0x400572 (main loop leaves its wait), framefn 0x4005b1
  (calls the frame routine), endframe 0x40c6fc (engine end of frame), flip 0x4254fc (VBE 4F07), script 0x4005eb
  (a script entry is called).
"""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
src = open(os.path.join(HERE, '..', '..', 'run_hyper.py')).read()
src = src.replace("HERE = os.path.dirname(os.path.abspath(__file__))",
                  "HERE = %r" % os.path.abspath(os.path.join(HERE, '..', '..')), 1)
src = src.replace("""    ap.add_argument('--clock', default='12:00:00',""", """    ap.add_argument('--events', default='')
    ap.add_argument('--clock', default='12:00:00',""", 1)
hooks = """
    if a.events:
        evlog = open(a.events, 'w')
        evlog.write('# event period line refresh2 refresh draws order row\\n')

        def ev_at(name):
            def hook(mu, addr, size, _):
                t = st['now'] / FRAME
                p = int(t)
                o, pat, r = music()
                evlog.write('%s %d %.1f %d %d %d %d %d\\n' % (name, p, (t - p) * 525, rd32(V_REFRESH2),
                                                           rd32(V_REFRESH), st['draws'], o, r))
            return hook
        for addr, name in ((0x400e94, 'inVR'), (0x400e80, 'preVR'), (0x4005b1, 'framefn'), (0x40c6fc, 'endframe'),
                           (0x4254fc, 'flip'), (0x4005eb, 'script'), (0x400d2c, 'sync'), (0x41da90, 'player'),
                           (0x400572, 'wakeup')):
            mu.hook_add(UC_HOOK_CODE, ev_at(name), None, addr, addr)
"""
anchor = "    mu.hook_add(UC_HOOK_CODE, on_draw, None, FRAME_CALL, FRAME_CALL)\n"
assert anchor in src
src = src.replace(anchor, anchor + hooks, 1)
os.makedirs(os.path.join(HERE, 'runs'), exist_ok=True)
out = os.path.join(HERE, 'runs', 'run_hyper_events.py')
open(out, 'w').write(src)
sys.path.insert(0, os.path.join(HERE, '..', '..'))
sys.exit(subprocess.call([sys.executable, out] + sys.argv[1:], cwd=os.path.join(HERE, '..', '..'),
                         env=dict(os.environ, PYTHONPATH=os.path.join(HERE, '..', '..'))))
