"""Map every MIDAS routine of VIVID.EXE to the same routine of CONTRAST.EXE and count the instructions that differ.

Starts from the sound device's function table (same layout in both: Vivid 0x824358.., Contrast 0x3938c..), the GMP's
command tables and the API calls main makes, compares each pair (cmpfn.compare) and adds the pairs of call targets
found in equal instructions, until nothing new turns up.

usage: python3 matchall.py [--diff]     (--diff prints the differing instructions of every pair that has some)
"""
import argparse
import difflib

import img
import cmpfn


def seeds():
    p = {}
    for k in range(0x30, 0xb8, 4):                      # SoundDevice functions
        p[img.V.rd32(0x824328 + k)] = img.C.rd32(0x3935c + k)
    p.update({0x40d4fc: 0x1a0b8,     # midasSetDefaults
              0x40d25c: 0x19e18,     # midasInit
              0x40d618: 0x1a1c8,     # midasPlayModule
              0x418d44: 0x1badc,     # xmLoadModule
              0x410ab6: 0x1d0f6,     # tmrGetScrSync
              0x410d23: 0x1d363,     # tmrSyncScr
              0x40de94: 0x1de08,     # gmpGetInformation
              0x40d728: 0x1a2d8,     # midasStopModule (main 0x106e1)
              0x40d3c4: 0x19f80,     # midasClose (main 0x106f8)
              0x40de40: 0x1ddb4,     # gmpPlay
              0x40dec4: 0x1de38,     # update
              0x40e3dc: 0x1e220,     # playRow
              0x40eaf8: 0x1e9dc,     # tickCommands
              0x40ec10: 0x1eafc,     # notePeriod
              0x40ee6c: 0x1ed58,     # periodToRate
              0x40eef4: 0x1ede0,     # setPeriod
              0x40ef58: 0x1ee44,     # changePeriod
              0x40efb0: 0x1ee9c,     # setVolume
              0x40f000: 0x1eeec,     # setPanning
              0x40f0a4: 0x1ef8c,     # newNote
              })
    # the GMP's command handlers (Vivid: 6 tables of 31 at 0x824c70; Contrast: 6 tables of 29 at 0x39be8)
    for t in range(6):
        for k in range(29):
            v = img.V.rd32(0x824c70 + 4 * (t * 31 + k))
            c = img.C.rd32(0x39be8 + 4 * (t * 29 + k))
            p.setdefault(v, c)
    return p


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--diff', action='store_true')
    a = ap.parse_args()
    pairs = seeds()
    done = {}
    while True:
        todo = [v for v in pairs if v not in done]
        if not todo:
            break
        for v in todo:
            c = pairs[v]
            dmap = {}
            import io
            import contextlib
            buf = io.StringIO()
            with contextlib.redirect_stdout(buf):
                n = cmpfn.compare(c, v, quiet=not a.diff, dmap=dmap)
            done[v] = (n, buf.getvalue())
            ci = img.C.func(c)
            vi = img.V.func(v)
            # call targets in equal instructions
            for (kind, x), ys in dmap.items():
                if kind != 'code':
                    continue
                y = max(ys, key=ys.get)
                is_call_v = any(i.mnemonic == 'call' and i.op_str == hex(x) for i in vi.values())
                if is_call_v and x not in pairs:
                    pairs[x] = y
    for v in sorted(pairs):
        n, txt = done[v]
        ni = len(img.V.func(v))
        print('V %06x  C %05x  %4d insns  %3d differ' % (v, pairs[v], ni, n))
        if a.diff and n:
            print('\n'.join(txt.splitlines()[1:]))


if __name__ == '__main__':
    main()
