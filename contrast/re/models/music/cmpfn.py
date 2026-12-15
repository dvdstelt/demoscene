"""Compare a MIDAS routine of CONTRAST.EXE with the same routine of VIVID.EXE, instruction by instruction, after
normalising addresses (img.norm), and collect the data addresses that correspond.

usage (inside the toolbox, from this folder):
  python3 cmpfn.py C_ADDR V_ADDR [C_ADDR V_ADDR ...]      differences of each pair (both from their recursive descent)
  python3 cmpfn.py --pairs pairs.txt                      every pair of the file (lines: c_addr v_addr name)
  options: --map (print the data-address map Vivid -> Contrast found in equal instructions), --quiet (counts only)
"""
import argparse
import difflib

import img


def compare(ca, va, quiet=False, dmap=None, name=''):
    ci = img.C.func(ca)
    vi = img.V.func(va)
    cl = [ci[a] for a in sorted(ci)]
    vl = [vi[a] for a in sorted(vi)]
    cn, cr = img.norm(img.C, cl, ca)
    vn, vr = img.norm(img.V, vl, va)
    sm = difflib.SequenceMatcher(None, vn, cn, autojunk=False)
    ndiff = 0
    lines = []
    for op, i1, i2, j1, j2 in sm.get_opcodes():
        if op == 'equal':
            if dmap is not None:
                for k in range(i2 - i1):
                    for (kv, x), (kc, y) in zip(vr[i1 + k], cr[j1 + k]):
                        if kv == kc:
                            dmap.setdefault((kv, x), {}).setdefault(y, 0)
                            dmap[(kv, x)][y] += 1
            continue
        ndiff += max(i2 - i1, j2 - j1)
        lines.append('  %s' % op)
        for k in range(max(i2 - i1, j2 - j1)):
            v = vl[i1 + k] if i1 + k < i2 else None
            c = cl[j1 + k] if j1 + k < j2 else None
            vs = '%06x: %s %s' % (v.address, v.mnemonic, v.op_str) if v else ''
            cs = '%05x: %s %s' % (c.address, c.mnemonic, c.op_str) if c else ''
            lines.append('    V %-50s | C %s' % (vs, cs))
    print('%s C %#x (%d insns) vs V %#x (%d insns): %d differing' % (name, ca, len(cl), va, len(vl), ndiff))
    if not quiet:
        print('\n'.join(lines))
    return ndiff


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('addrs', nargs='*')
    ap.add_argument('--pairs')
    ap.add_argument('--map', action='store_true')
    ap.add_argument('--quiet', action='store_true')
    a = ap.parse_args()
    pairs = []
    for i in range(0, len(a.addrs), 2):
        pairs.append((int(a.addrs[i], 16), int(a.addrs[i + 1], 16), ''))
    if a.pairs:
        for line in open(a.pairs):
            line = line.split('#')[0].split()
            if len(line) >= 2:
                pairs.append((int(line[0], 16), int(line[1], 16), ' '.join(line[2:])))
    dmap = {}
    for ca, va, name in pairs:
        compare(ca, va, a.quiet, dmap, name)
    if a.map:
        for k, v in sorted(dmap):
            cs = dmap[(k, v)]
            print('%s %#x -> %s' % (k, v, ', '.join('%#x (%d)' % (c, n) for c, n in sorted(cs.items()))))


if __name__ == '__main__':
    main()
