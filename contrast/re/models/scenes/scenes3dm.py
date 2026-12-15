"""The animation lengths of the five 3D parts' scenes, read from the .3dm files (layout as in notes-engine.md and
models/engine/engine3d.py): camera keys, and per object the number of position and rotation keys, which decide the
clamps of 0x147d0 (camera: min(F, n - 1)) and 0x14aa0 (object: min(F, [obj+4]), min(F, [obj+6])).

With --snap SNAP (a snapshot inside a part's loop) the counts are compared with what the loader left in memory
(camera [0x6292c] word, object [+4] and [+6] words).

usage: python3 scenes3dm.py [--snap SNAP --part N]
"""
import argparse
import os
import pickle
import struct

HERE = os.path.dirname(os.path.abspath(__file__))
FILES = os.path.join(HERE, '..', '..', 'unpacked', 'files')
SCENES = {3: 'scenebis.3dm', 5: 'cirk4.3dm', 7: 'line3.3dm', 8: 'poto4.3dm', 9: 'meduse2.3dm'}
LOOP_END = {3: 5950, 5: 6370, 7: 1650, 8: 3360, 9: None}   # last loop top counter (part 9: until sync 9)


def parse(name):
    data = open(os.path.join(FILES, name), 'rb').read()
    assert data[:4] == b'3DM!'
    h16 = lambda o: struct.unpack_from('<h', data, o)[0]
    u32 = lambda o: struct.unpack_from('<I', data, o)[0]
    cam = h16(u32(4))
    nobj = h16(14)
    objs = []
    for i in range(nobj):
        o = u32(16 + 4 * i)
        vo, fo, po, ro = (o + u32(o + 4 * j) for j in range(4))
        objs.append(dict(verts=h16(vo), faces=h16(fo), pos=h16(po), rot=h16(ro), id=h16(o + 20), parent=h16(o + 22)))
    return len(data), cam, objs


def summary(part):
    size, cam, objs = parse(SCENES[part])
    end = LOOP_END[part]
    print('part %d %s (%d bytes): camera %d keys (frames 0..%d), %d objects%s' % (
        part, SCENES[part], size, cam, cam - 1, len(objs),
        '' if end is None else '; the loop ends at the first top with counter >= %d' % end))
    groups = {}
    for i, o in enumerate(objs):
        groups.setdefault((o['pos'], o['rot']), []).append(i)
    for (p, r), idx in sorted(groups.items()):
        print('  pos keys %5d rot keys %5d: objects %s' % (p, r, compact(idx)))
    return cam, objs


def compact(idx):
    out, a = [], idx[0]
    for k in range(1, len(idx) + 1):
        if k == len(idx) or idx[k] != idx[k - 1] + 1:
            b = idx[k - 1]
            out.append(str(a) if a == b else '%d..%d' % (a, b))
            if k < len(idx):
                a = idx[k]
    return ', '.join(out)


def check_snap(path, part, cam, objs):
    import unicorn  # noqa: F401  (the pickle needs it)
    snap = pickle.load(open(path, 'rb'))
    mem = snap['mem']
    rd16 = lambda a: struct.unpack_from('<h', mem, a)[0]
    rd32 = lambda a: struct.unpack_from('<I', mem, a)[0]
    arr, n = rd32(0x62a54), rd32(0x62924)
    bad = 0
    if rd16(0x6292c) != cam:
        print('  camera: memory %d, file %d' % (rd16(0x6292c), cam))
        bad += 1
    for i in range(n):
        ob = rd32(arr + 4 * i)
        m4, m6 = rd16(ob + 4), rd16(ob + 6)
        if (m4, m6) != (max(objs[i]['pos'] - 1, 0), max(objs[i]['rot'] - 1, 0)):
            print('  object %d: memory [+4] %d [+6] %d, file keys %d / %d' % (i, m4, m6, objs[i]['pos'], objs[i]['rot']))
            bad += 1
    print('  snapshot %s: %d objects, %d differences (memory [+4] / [+6] = keys - 1)' % (os.path.basename(path), n, bad))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--snap')
    ap.add_argument('--part', type=int)
    a = ap.parse_args()
    for part in SCENES:
        cam, objs = summary(part)
        if a.snap and a.part == part:
            check_snap(a.snap, part, cam, objs)


if __name__ == '__main__':
    main()
