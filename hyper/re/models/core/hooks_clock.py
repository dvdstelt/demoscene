"""Hooks for run_hyper.py --hooks: the main loop's clock, pass by pass (notes-core.md "The main loop"). Writes
<out>.clock, one line per event:

    event period line refresh2 refresh seed [extra]

period and line as models/core/events.py (record k is taken at the start of period k + 1; the retrace starts at line
490), refresh2 = [0x45dba0], refresh = [0x45db9c], seed = rand()'s seed [0x4557f4] (hex). Events:

    pos      0x4004fb  main's position read returned (MIDASgetPlayStatus): extra = order row
    sync     0x4007af  main handles a sync value: extra = the value [0x45dbc8] and [0x45dbc0] (refresh2 at its arrival)
    call     0x4005b1  main calls the frame routine: extra = the routine [0x45dbb8] and [0x498948] (dt)
    noframe  0x400904  no frame routine: main calls the end of frame alone
    writer   0x405a48  the writer's per-frame draw
    eof      0x40c6fc  the engine's end of frame
    flip     0x4254fc  VBE 4F07: the new page is on screen from this period's record on (in the capture)
    script   0x4005eb  main runs a script entry: extra = its index

The capture's file is made from the snapshot at the music's start (the first pass, with no frame routine, comes
before it; remake/tools/frame_steps.py adds it):

    python3 run_hyper.py --load --snap snaps/f432.snap --out clock --frames 11590 --no-frames \\
        --hooks models/core/hooks_clock.py && mv clock.clock full.clock

That takes hours (about 0.6 records a second); the same in pieces, in parallel, from the snapshots of the part
starts (snaps/f432, f2236, f3083, ... f10748), each run to three records past the next snapshot, and the pieces'
logs concatenated in time order (each begins with its header line; the tools merge the passes two pieces share):

    python3 run_hyper.py --load --snap snaps/f2236.snap --out runs/r2236 --frames 3086 --no-frames \\
        --hooks models/core/hooks_clock.py
    cat runs/r432.clock runs/r2236.clock ... > full.clock
"""
import struct

from unicorn.x86_const import UC_X86_REG_ESI

PIT_HZ = 1193182.0
EVENTS = (
    (0x4004fb, 'pos'),
    (0x4007af, 'sync'),
    (0x4005b1, 'call'),
    (0x400904, 'noframe'),
    (0x405a48, 'writer'),
    (0x40c6fc, 'eof'),
    (0x4254fc, 'flip'),
    (0x4005eb, 'script'),
)


def install(mu, st, args):
    out = open(args.out + '.clock', 'w')
    out.write('# event period line refresh2 refresh seed extra\n')
    frame = PIT_HZ / args.hz

    def r32(a):
        return struct.unpack('<I', bytes(mu.mem_read(a, 4)))[0]

    def extra(name):
        if name == 'pos':
            return ' %d %d' % (r32(0x45db50), r32(0x45db58))
        if name == 'sync':
            return ' %d %d' % (r32(0x45dbc8), r32(0x45dbc0))
        if name == 'call':
            return ' %x %d' % (r32(0x45dbb8), r32(0x498948))
        if name == 'script':
            return ' %d' % mu.reg_read(UC_X86_REG_ESI)
        return ''

    def hook(mu, addr, size, name):
        t = st['now'] / frame
        p = int(t)
        out.write('%s %d %.1f %d %d %08x%s\n' % (name, p, (t - p) * 525, r32(0x45dba0), r32(0x45db9c),
                                                  r32(0x4557f4), extra(name)))
        if name == 'flip':
            out.flush()

    for addr, name in EVENTS:
        mu.hook_add(1 << 2, hook, name, addr, addr)   # UC_HOOK_CODE
