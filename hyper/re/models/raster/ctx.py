"""Print a few instructions around each given address (context of an xref)."""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
import rep
before = int(sys.argv[1]); after = int(sys.argv[2])
for s in sys.argv[3:]:
    a = int(s, 16)
    # decode backwards: find a start that lands exactly on a
    seq = []
    for back in range(before * 7, 0, -1):
        ins = list(rep.md.disasm(rep.rd(a - back, back + 15 * after), a - back))
        addrs = [i.address for i in ins]
        hits = [k for k in range(len(addrs)) if addrs[k] <= a < addrs[k] + ins[k].size]
        if hits and addrs[hits[0]] <= a:
            k = hits[0]
            if k >= before:
                seq = ins[k - before:k + after]
                break
    print(f'--- {a:06x}')
    for i in seq: print('   ', rep.annotate(i))
