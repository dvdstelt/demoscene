"""Compares the port of the player with the register logs of runs that start at a later part (run_fashion.py --from-part
PART@ORDER:ROW --out dump/p/pNN). Such a run starts in the middle of the song, so a channel can slide before its first note;
the original then reads its frequency table outside its ends. Those writes (r01 of a voice that has not started) are
silent and are counted apart.

usage (toolbox): python3 -B parts.py ../../dump/p/p*.gus
"""
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
EXE = os.path.join(HERE, '..', '..', '..', 'original', 'FASHION.EXE')
FIRST = 9                                       # the first tick after a part has switched the interrupts on
END = {'14': ('2960', '2996', '2998')}          # the ticks of the end part's pause, jump and resume in p14.ticks


def lines(text):
    """the log from the first interrupt on, without the interrupts' times"""
    out = [w[0] + ' irq' if w[1] == 'irq' else ' '.join(w) for w in map(str.split, text) if len(w) > 1 and w[0] != '#']
    return out[out.index('1 irq'):]


def main():
    for path in sys.argv[1:]:
        start = re.search(r'part (\d\d) starts: .* music (\w+):(\w+)', open(path[:-4] + '.log').read())
        if not start:
            print('%s: no part starts' % path)
            continue
        part, order, row = start[1], int(start[2], 16), int(start[3], 16)
        original = lines(open(path))
        last = original[-1].split()[0]
        port = lines(subprocess.run([os.path.join(HERE, 'runs', 'playpart'), EXE, last, str(FIRST), str(order), str(row),
                                     *END.get(part, ())], capture_output=True, text=True).stdout.splitlines())
        started, silent, bad = set(), 0, abs(len(original) - len(port))
        for a, b in zip(original, port):
            w = a.split()
            if a != b:
                early = w[1:3] == b.split()[1:3] and w[2] == 'r01' and w[1] not in started
                silent += early
                bad += not early
            if w[-2] == 'r00' and not int(w[-1], 16) & 3:
                started.add(w[1])
        print('%s: from %02x:%02x, %d lines: %d differ, and %d frequencies of voices that have not started' % (
            os.path.basename(path), order, row, len(original), bad, silent))


if __name__ == '__main__':
    main()
