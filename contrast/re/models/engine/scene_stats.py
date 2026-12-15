"""Facts about the five .3dm scenes that the remake needs, computed with engine3d.py over the whole animation:
materials and which objects use them, faces drawn while a vertex is closer than z = 64 (no near clipping in the
original), sort keys outside the 16-bit range, objects culled for being smaller than 5 pixels.

usage: python3 scene_stats.py [--step N]   (needs a snapshot for the trig tables: ../../snaps/f3398.snap)
"""
import os
import pickle
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import engine3d as E

SCENES = (('scenebis.3dm', 'scene2.gif', 2, 3), ('cirk4.3dm', 'ref01.gif', 0, 5), ('line3.3dm', 'bump9.gif', 0, 7),
          ('poto4.3dm', 'centre.gif', 2, 8), ('meduse2.3dm', 'meduse.gif', 0, 9))


def main():
    step = int(sys.argv[sys.argv.index('--step') + 1]) if '--step' in sys.argv else 25
    import unicorn  # noqa: F401  (the snapshot pickle needs it)
    m = pickle.load(open(os.path.join(HERE, '..', '..', 'snaps', 'f3398.snap'), 'rb'))['mem']
    E.set_trig([struct.unpack_from('<i', m, 0x3ae0c + 4 * i)[0] for i in range(4096)],
               [struct.unpack_from('<i', m, 0x40e0c + 4 * i)[0] for i in range(4096)])
    for name, gif, mode, part in SCENES:
        _, pal, _ = E.load_gif(gif)
        sc = E.load3dm(open(os.path.join(E.FILES, name), 'rb').read(), pal, load_textures=False)
        print('== part %d %s: %d camera keys, %d objects, %d vertices, %d faces' % (
            part, name, len(sc['cam']), len(sc['objs']), sum(len(o.v) for o in sc['objs']),
            sum(len(o.f) for o in sc['objs'])))
        for i, mt in enumerate(sc['mats']):
            users = [o.index for o in sc['objs'] if any(f[3] & 0x3fff == i for f in o.f)]
            print('   material %d %-10s texture %-12s type 0x%02x rgb %06x -> index %d; objects %s' % (
                i, mt.name, mt.texname or '-', mt.type, mt.rgb, mt.colour, users))
        near_frames, near_max, bad_keys, small = [], 0, 0, 0
        for fr in range(0, len(sc['cam']), step):
            cam, pos, tgt = E.camera(sc, fr)
            for ob in sc['objs']:
                E.animate(ob, fr)
            E.hierarchy(sc, cam)
            lst = []
            light = (pos[0] + tgt[0], pos[1] + tgt[1], pos[2] + tgt[2])
            for ob in sc['objs']:
                E.transform(sc, ob, light)
                E.face_list(ob, mode, lst)
                cx, cy, cz = ob.cc
                czc = max(cz, 16)
                rs = E.idiv(ob.radius << 8, czc)
                if rs < 5 and czc > 0x800 and abs(E.idiv(cx << 8, czc)) <= 160 + rs and abs(E.idiv(cy << 8, czc)) <= 100 + rs:
                    small += 1
            k = 0
            for key, ob, fi in lst:
                zs = [ob.sz[i] for i in ob.f[fi][:3]]
                if min(zs) < 64:
                    k += 1
                d = max(zs) if mode == 2 else (min(zs) if mode == 1 else sum(zs))
                if not 0 < d < 65536:
                    bad_keys += 1
            if k:
                near_frames.append(fr)
            near_max = max(near_max, k)
        print('   every %d frames: frames with a drawn face with a vertex at z < 64: %d %s; at most %d faces;'
              ' listed faces whose depth key wraps: %d; objects culled as < 5 pixels: %d' % (
                  step, len(near_frames), near_frames[:12], near_max, bad_keys, small))


if __name__ == '__main__':
    main()
