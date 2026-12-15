"""Print MIDAS's timer, GMP and GUS-device globals of a CONTRAST.EXE snapshot (inside the toolbox: the pickled context
needs unicorn).

usage: python3 snapinfo.py ../../snaps/f19.snap [--chans]
"""
import pickle
import struct
import sys

import unicorn  # noqa: F401  (the pickled context needs it)

# Contrast's addresses (Vivid's in notes-music.md section 9 of vividexp)
GLOBALS = [('sync [0x44e44]', 0x44e44), ('sysCount 0x377fa', 0x377fa), ('playCount 0x377fe', 0x377fe),
           ('playTmrCnt (P) 0x37802', 0x37802), ('SD 0x37806', 0x37806), ('playSD 0x3784a', 0x3784a),
           ('inPlayer 0x3784e', 0x3784e), ('scrCount 0x3785a', 0x3785a), ('scrTmrCnt (S) 0x3785e', 0x3785e),
           ('scrRem (R) 0x37862', 0x37862), ('syncScr 0x37872', 0x37872), ('inRetrace 0x37876', 0x37876),
           ('tempoFlag 0x3787a', 0x3787a), ('mode 0x3787e', 0x3787e),
           ('GUS channels 0x38984', 0x38984), ('GUS outrate 0x38990', 0x38990), ('GUS updrate 0x38994', 0x38994),
           ('GUS nexthandle 0x38998', 0x38998), ('GUS master 0x389a4', 0x389a4), ('GUS maxhandle 0x389ac', 0x389ac),
           ('GUS mem 0x389b0', 0x389b0), ('GUS free 0x389b4', 0x389b4), ('GUS mono 0x389c4', 0x389c4),
           ('GUS open 0x389d0', 0x389d0), ('surround 0x69984', 0x69984), ('GMP tempo 0x698e4', 0x698e4),
           ('GMP handle 0x698dc', 0x698dc), ('GMP type 0x698d8', 0x698d8), ('module 0x44e30', 0x44e30),
           ('refreshes 0x44e20', 0x44e20)]


def main():
    s = pickle.load(open(sys.argv[1], 'rb'))
    mem = s['mem']
    d = lambda a: struct.unpack_from('<i', mem, a)[0]
    for name, a in GLOBALS:
        print('%-26s %d (%#x)' % (name, d(a), d(a) & 0xffffffff))
    h = d(0x698dc)
    print('handle %#x:' % h, ' '.join('%x' % (d(h + 4 * k) & 0xffffffff) for k in range(0x54 // 4)))
    info = d(h + 0x48)
    print('info %#x:' % info, ' '.join('%x' % (d(info + 4 * k) & 0xffffffff) for k in range(7)))
    if '--chans' in sys.argv:
        base = d(h + 0x44)
        for i in range(d(h + 0x30)):
            print('ch %2d' % i, mem[base + 0x50 * i:base + 0x50 * (i + 1)].hex())
        for v in range(d(0x38984)):
            a = 0x389d8 + 0x4c * v
            print('voice %2d' % v, ' '.join('%x' % (d(a + 4 * k) & 0xffffffff) for k in range(0x4c // 4)))
    print('st:', {k: v for k, v in s['st'].items() if not isinstance(v, (bytes, bytearray, list, dict))})


if __name__ == '__main__':
    main()
