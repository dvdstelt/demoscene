"""Compare the parts' retrace-timer copies in RELIGION.EXE with okean's (KORSO2.EXE 0x14be0..0x14d1b).

Each copy is 0x13c bytes: callback pointer, saved vectors, install (+0xc), restore (+0x60), measure (+0x87),
IRQ 0 handler (+0xd8), real-mode stub (+0x114), count word (+0x12d). A byte that differs must be part of a dword
that differs by exactly the copy's displacement from okean's 0x14be0 (relocated absolute address); the callback
pointer (+0) is reported separately. KORSO2's unpacked image is read from the main checkout (read only):
  python3 models/core/find_timers.py [path/to/korso2.bin]
"""
import os, sys, struct
HERE = os.path.dirname(os.path.abspath(__file__))
RE = os.path.dirname(os.path.dirname(HERE))
rob = open(os.path.join(RE, 'unpacked', 'religion.bin'), 'rb').read()
kpath = sys.argv[1] if len(sys.argv) > 1 else '/home/dennis/src/dvdstelt/demoscene/okean/re/unpacked/korso2.bin'
kor = open(kpath, 'rb').read()
B = 0xec0
K0, N = 0x14be0, 0x13c
ref = kor[B + K0:B + K0 + N]
# the handler signature "in al,dx; and eax,8; dec eax; neg eax" finds every copy
sig = bytes([0xec, 0x83, 0xe0, 0x08, 0x48, 0xf7, 0xd8])
hits, i = [], 0
while True:
    i = rob.find(sig, i + 1)
    if i < 0:
        break
    hits.append(i - B)
hoff = ref.find(sig)                      # offset of the signature inside the copy
print('okean handler signature at +%#x; RELIGION hits: %s' % (hoff, ' '.join('%05x' % h for h in hits)))
EXPECT = {0x3fd60: 0x5ba32, 0x5bc60: 0x5eaa9, 0x61b00: 0x631b4, 0x5ed70: 0x6193d, 0x63350: 0x67e4c,
          0x68100: 0x6ac37, 0x6ad20: 0x6b67e}
for h in hits:
    base = h - hoff
    cp = rob[B + base:B + base + N]
    d = base - K0
    bad = []
    for k in range(4, N):
        if ref[k] == cp[k]:
            continue
        ok = False
        for s in range(max(4, k - 3), min(k, N - 4) + 1):
            r = struct.unpack_from('<I', ref, s)[0]
            c = struct.unpack_from('<I', cp, s)[0]
            if (c - r) & 0xffffffff == d & 0xffffffff:
                ok = True
                break
        if not ok:
            bad.append('+%#x' % k)
    cb = struct.unpack_from('<I', cp, 0)[0]
    kcb = struct.unpack_from('<I', ref, 0)[0]
    print('copy %05x..%05x (displacement %+#07x): callback %05x (expected %s), okean %05x; install %05x, restore %05x, '
          'measure %05x, handler %05x, stub %05x, count word %05x; bytes not explained by relocation: %s' % (
              base, base + N - 1, d, cb, '%05x' % EXPECT[base] if base in EXPECT else '?', kcb, base + 0xc,
              base + 0x60, base + 0x87, base + 0xd8, base + 0x114, base + 0x12d, ' '.join(bad) or 'none'))
    # the count immediate in the stub (file value)
    print('    file value of the count word: %#06x' % struct.unpack_from('<H', cp, 0x12d)[0])
