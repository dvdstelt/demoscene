"""Read the blend tables the writer's blits use from a snapshot and check closed forms.

M64  at 0x498a18: byte M64[a * 256 + v] for a = 0..64 (alpha in 64ths), used by the indexed sprite fillers.
M256 at 0x4a9218: byte M256[a * 256 + v] for a = 0..255, used by the full-screen alpha blends 0x418e4c / 0x418ebf.
"""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import snap

s = snap.load(432)
m = s['mem']
M64 = [m[0x498a18 + i] for i in range(65 * 256)]
M256 = [m[0x4a9218 + i] for i in range(256 * 256)]

def check(name, tab, na, f):
    bad = [(a, v, tab[a * 256 + v], f(a, v)) for a in range(na) for v in range(256) if tab[a * 256 + v] != f(a, v)]
    print(name, 'mismatches', len(bad), bad[:8])

if __name__ == '__main__':
    print('M64 rows 1, 32, 64:', M64[256:256+8], M64[32*256+250:32*256+256], M64[64*256+250:64*256+256])
    print('M256 rows 1, 128, 255:', M256[256 + 250:256 + 256], M256[128*256+250:128*256+256], M256[255*256+250:255*256+256])
    check('M64 = a*v >> 6', M64, 65, lambda a, v: (a * v) >> 6)
    check('M64 = a*v/64 clamp', M64, 65, lambda a, v: min(255, a * v // 64))
    check('M256 = a*v >> 8', M256, 256, lambda a, v: (a * v) >> 8)
    check('M256 = a*v // 255', M256, 256, lambda a, v: (a * v) // 255)
    check('M256 = round(a*v/255)', M256, 256, lambda a, v: (a * v + 127) // 255)
