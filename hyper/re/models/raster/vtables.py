"""List the code-pointer runs (vtables) in the data object 0x452ee4 .. 0x453a90 and where each is referenced."""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
import rep

a = 0x452ee0
end = 0x453aa0
run = None
while a < end:
    v = rep.rd32(a)
    if 0x400000 <= v < 0x44e2d8:
        if run is None:
            run = a
    else:
        if run is not None:
            n = (a - run) // 4
            refs = [hex(x) for x in rep.xref(run)]
            print(f'{run:06x} n={n:3d} refs={refs}')
            print('   ', ' '.join(f'{rep.rd32(run + 4 * i):06x}' for i in range(n)))
            run = None
    a += 4
