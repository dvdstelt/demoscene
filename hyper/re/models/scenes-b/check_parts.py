"""Timing of the scenes-b parts in a .ticks file: per frame routine, the refreshes it is active, the music positions,
the frames drawn and the frame rate.

usage (inside the toolbox, from hyper/re):
  python3 models/scenes-b/check_parts.py full.ticks
"""
import sys

ROUTINES = {0x4084a8: 'fil', 0x408ac8: 'blob', 0x407f08: 'ball2', 0x4045b8: 'tvfin',
            0x404bac: 'mulju', 0x408d80: 'mefis'}


def main():
    path = sys.argv[1] if len(sys.argv) > 1 else 'full.ticks'
    rows = []
    for line in open(path):
        if line.startswith('#'):
            continue
        f = line.split()
        rows.append((int(f[0]), float(f[1]), int(f[2]), int(f[4]), int(f[5]), int(f[6]), int(f[8], 16), int(f[9])))
    runs = []
    for r in rows:
        if runs and runs[-1][0] == r[6]:
            runs[-1][2] = r
        else:
            runs.append([r[6], r, r])
    for fn, a, b in runs:
        name = ROUTINES.get(fn)
        if not name and fn not in (0x404254,):
            continue
        n = b[0] - a[0] + 1
        d = b[7] - a[7]
        print('%-6s %06x refreshes %5d .. %5d (%4d)  %d:%02d .. %d:%02d  t %d .. %d  drawn %d  %.2f per refresh' % (
            name, fn, a[0], b[0], n, a[2], a[3], b[2], b[3], a[4], b[4], d, d / max(n, 1)))


if __name__ == '__main__':
    main()
