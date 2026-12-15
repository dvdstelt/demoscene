"""The caption fades of notes-core.md section 5, replayed from the callbacks of the event logs (the pattern
counter [0x3d986] each callback sees): part 0x5b4bc's [0x3fec4] (callback 0x5ba32), part 0x61640's [0x5eeb8]
(callback 0x5eaa9... see notes) and part 0x6a942's. Prints the records where each fade starts to move, reaches its
end values, and the order:row then."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from capture import events

HERE = os.path.dirname(os.path.abspath(__file__))


def part1(p):
    v = 0
    out = []
    for k, n, pat, row in p:
        if pat >= 11 and v < 256:
            v += 1
        if 13 <= pat < 15 and v > 0:
            v -= 2
        if 15 <= pat < 17 and v < 256:
            v += 1
        if pat >= 17 and v > 0:
            v -= 2
        out.append((k, n, pat, row, v))
    return out


def report(name, seq):
    print(name)
    prev = None
    for k, n, pat, row, v in seq:
        state = 'max' if v >= 256 else ('zero' if v <= 0 else 'moving')
        if state != prev:
            print('   refresh %5d callback %4d at %2d:%02d: fade %4d (%s)' % (k, n, pat, row, v, state))
            prev = state


def cbs(run, part):
    return [(e[1], e[5], e[9], e[8]) for e in events(os.path.join(HERE, 'runs', run + '.ev'))
            if e[0] == 'cb' and e[4] == part]


report('part 0x5b4bc caption fade [0x3fec4]', part1(cbs('p1', '5b4bc')))
