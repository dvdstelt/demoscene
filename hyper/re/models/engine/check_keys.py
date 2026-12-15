"""Compare the keys and tangents the original stored (snapshot memory) with tracks.py's model of the loader and
the finaliser, for every camera of a scene.

usage (inside the toolbox, from hyper/re):
  python3 models/engine/check_keys.py snaps/f2236.snap SPACE2.3DS
The scene is found by its cameras' names and position keys; a part loads its scene when it starts and frees it at
its end, so a snapshot has the scenes of the current part (and freed ones whose memory is not reused yet).
Prints, per camera track, the largest difference of values and tangents, and every key that differs. The model
reads 0 for the roll key after the last one (where 0x41b8dc reads past the array); that matches every scene so far
(the heap there was still empty when the scene was loaded; what it holds in the snapshot is printed for reference).
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import snapmem  # noqa: E402
import tracks  # noqa: E402


def read_track(m, ts, kind):
    if kind == 'pos':
        n, arr, size = m.i(ts + 0x14), m.d(ts + 0x5c), 0x3c
    else:
        n, arr, size = m.i(ts + 0x1c), m.d(ts + 0x68), 0x24
    out = []
    for i in range(n):
        a = arr + size * i
        if kind == 'pos':
            out.append(dict(frame=m.i(a + 0x38), value=[m.f(a + 4 * j) for j in range(3)],
                            ts=[m.f(a + 0xc + 4 * j) for j in range(3)], td=[m.f(a + 0x18 + 4 * j) for j in range(3)]))
        else:
            out.append(dict(frame=m.i(a + 0xc), value=m.f(a + 8), ts=m.f(a), td=m.f(a + 4)))
    return out, arr, size


def diff(a, b):
    if isinstance(a, list):
        return max(abs(x - y) for x, y in zip(a, b))
    return abs(a - b)


def main():
    m = snapmem.Mem(sys.argv[1])
    nodes = tracks.load(sys.argv[2])
    scene, cams = snapmem.scene_of(m, nodes)
    if scene is None:
        sys.exit('no scene in the snapshot has this file\'s cameras')
    print(f'scene {scene:#x}' + (' (active)' if m.d(0x4988c0) in cams.values() else ''))
    for nd in nodes:
        if nd.kind not in ('camera', 'target') or nd.name not in cams:
            continue
        cam = cams[nd.name]
        ts = m.d(cam + (0x90 if nd.kind == 'camera' else 0x94))
        print(f'{nd.kind} {nd.name}: track set {ts:#x}, position count copy {m.i(ts + 4)}, '
              f'loop pos {m.i(ts + 0x44)} roll {m.i(ts + 0x48)}')
        for kind in ('pos', 'roll'):
            if kind not in nd.tracks:
                continue
            mine = nd.tracks[kind].keys
            orig, arr, size = read_track(m, ts, kind)
            worst = 0.0
            for i, (k, o) in enumerate(zip(mine, orig)):
                dv = diff(k.value, o['value'])
                dt = max(diff(k.ts, o['ts']), diff(k.td, o['td'])) if k.ts is not None else 0.0
                scale = max(1.0, max(abs(x) for x in (o['td'] if isinstance(o['td'], list) else [o['td']])))
                worst = max(worst, dv, dt / scale)
                if k.frame != o['frame'] or dv > 1e-3 or dt > 1e-3 * scale:
                    print(f'   {kind} key {i} frame {o["frame"]}: value {o["value"]} model {k.value}; '
                          f'ts {o["ts"]} model {k.ts}; td {o["td"]} model {k.td}')
            print(f'   {kind}: {len(orig)} keys, worst relative difference {worst:.2e}')
            if kind == 'roll':
                past = arr + size * len(orig)
                print(f'   roll: (in the snapshot the float after the array, key n +8, is now {m.f(past + 8)})')


if __name__ == '__main__':
    main()
