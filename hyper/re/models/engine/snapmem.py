"""Read engine globals and objects from a run_hyper.py snapshot (snaps/f<frame>.snap).

usage (inside the toolbox):
  python3 models/engine/snapmem.py snaps/f2236.snap globals     projection, camera and queue globals
  python3 models/engine/snapmem.py snaps/f2236.snap f 0x498990 8  eight floats from an address
  python3 models/engine/snapmem.py snaps/f2236.snap d 0x45db64 8  eight dwords from an address
In Python: import snapmem; m = snapmem.Mem(path); m.f(a), m.d(a), m.s(a).
"""
import os
import pickle
import struct
import sys


class Mem:
    def __init__(self, path):
        snap = pickle.load(open(path, 'rb'))
        self.mem = snap['mem']

    def d(self, a): return struct.unpack_from('<I', self.mem, a)[0]
    def i(self, a): return struct.unpack_from('<i', self.mem, a)[0]
    def f(self, a): return struct.unpack_from('<f', self.mem, a)[0]
    def b(self, a): return self.mem[a]

    def s(self, a, n=32):
        e = a
        while e < a + n and 32 <= self.mem[e] < 256 and self.mem[e] != 0: e += 1
        return bytes(self.mem[a:e]).decode('latin1')


SCENE_VT = 0x453464


def scenes(m):
    """Every beSCENE in the snapshot (also freed ones whose memory is not reused yet): list of (scene, {camera name:
    camera})."""
    out = []
    pat = SCENE_VT.to_bytes(4, 'little')
    i = m.mem.find(pat)
    while i >= 0:
        sc = i - 4
        if sc % 4 == 0:
            cams, c, seen = {}, m.d(sc + 0xa0), set()
            while 0 < c < len(m.mem) and c not in seen:
                seen.add(c)
                cams[m.s(m.d(c + 0x74))] = c
                c = m.d(c + 0x80)
            out.append((sc, cams))
        i = m.mem.find(pat, i + 4)
    return out


def scene_of(m, nodes):
    """The scene loaded from a .3DS file (tracks.load nodes): the one whose cameras have the file's camera names and
    position keys (count, frames and values). Returns (scene, {camera name: camera}) or (None, {})."""
    want = {nd.name: nd.tracks['pos'].keys for nd in nodes if nd.kind == 'camera'}

    def same(cam, keys):
        ts = m.d(cam + 0x90)
        if not 0 < ts < len(m.mem) or m.i(ts + 0x14) != len(keys):
            return False
        arr = m.d(ts + 0x5c)
        for i, k in enumerate(keys):
            a = arr + 0x3c * i
            if not 0 < a < len(m.mem) or m.i(a + 0x38) != k.frame:
                return False
            if max(abs(m.f(a + 4 * j) - k.value[j]) for j in range(3)) > 1e-3 * max(1.0, max(map(abs, k.value))):
                return False
        return True
    for sc, cams in scenes(m):
        if set(cams) == set(want) and all(same(c, want[n]) for n, c in cams.items()):
            return sc, cams
    return None, {}


GLOBALS = [
    ('focal x (half projection width)', 0x498990, 'f'), ('aspect proj w/h', 0x498994, 'f'),
    ('aspect proj h/w', 0x498998, 'f'), ('centre x', 0x49899c, 'f'), ('centre y', 0x4989a0, 'f'),
    ('proj width', 0x498988, 'f'), ('proj height', 0x49898c, 'f'), ('clip x0', 0x498978, 'f'),
    ('clip y0', 0x49897c, 'f'), ('clip x1', 0x498980, 'f'), ('clip y1', 0x498984, 'f'),
    ('screen width', 0x4989a8, 'i'), ('screen height', 0x4989ac, 'i'), ('pixel aspect', 0x455a8c, 'f'),
    ('fov scale', 0x455a88, 'f'), ('roll offset', 0x498974, 'f'), ('zbuf scale', 0x498968, 'f'),
    ('sort scale', 0x49896c, 'f'), ('active camera', 0x4988c0, 'x'), ('raster', 0x4988b8, 'x'),
    ('queue', 0x45db64, 'x'), ('fill mask', 0x455a78, 'x'), ('fill or', 0x4988d4, 'x'),
    ('animate', 0x455a98, 'x'), ('recurse', 0x498a04, 'x'), ('dt refreshes', 0x498948, 'i'),
    ('dt seconds', 0x498944, 'f'), ('time', 0x45db9c, 'i'), ('dcue near', 0x4989f0, 'f'),
    ('dcue far', 0x455a94, 'f'),
]


def main():
    m = Mem(sys.argv[1])
    cmd = sys.argv[2]
    if cmd == 'globals':
        for name, a, k in GLOBALS:
            v = m.f(a) if k == 'f' else (m.i(a) if k == 'i' else hex(m.d(a)))
            print(f'{a:#x} {name:34s} {v}')
    elif cmd in ('f', 'd'):
        a = int(sys.argv[3], 0)
        n = int(sys.argv[4]) if len(sys.argv) > 4 else 8
        for k in range(n):
            print(f'{a + 4 * k:#x} ' + (f'{m.f(a + 4 * k)}' if cmd == 'f' else f'{m.d(a + 4 * k):#x}'))


if __name__ == '__main__':
    main()
