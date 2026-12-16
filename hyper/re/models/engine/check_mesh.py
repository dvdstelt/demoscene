"""Run the original mesh animation (beMESH vtable +8 = 0x4299bc: position, rotation, morph) on a snapshot's memory
for many keyframes and compare the mesh matrix and the morphed vertices and normals with the model (tracks.py, and
the morph blend of notes-engine.md section 6.5).

usage (inside the toolbox, from hyper/re):
  python3 models/engine/check_mesh.py snaps/f8143.snap MORPH.3DS ball [step]
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import emu  # noqa: E402
import tracks  # noqa: E402

MESH_VT = 0x453724


def find_meshes(e, mem):
    """name -> address of every beMESH in the snapshot (by its vtable at +4)."""
    out = {}
    pat = MESH_VT.to_bytes(4, 'little')
    i = mem.find(pat)
    while i >= 0:
        obj = i - 4
        if obj % 4 == 0:
            np = int.from_bytes(mem[obj + 0x74:obj + 0x78], 'little')
            if 0 < np < len(mem) - 32:
                nm = bytes(mem[np:np + 32]).split(b'\0')[0]
                if nm and all(32 <= c < 256 for c in nm):
                    out.setdefault(nm.decode('latin1'), []).append(obj)
        i = mem.find(pat, i + 4)
    return out


def verts(e, geo, n):
    base = e.d(geo + 0xc)
    return [([e.f(base + 0x4c * i + 4 + 4 * k) for k in range(3)],
             [e.f(base + 0x4c * i + 0x40 + 4 * k) for k in range(3)]) for i in range(n)]


def main():
    e = emu.Emu(sys.argv[1])
    name, obj = sys.argv[2], sys.argv[3]
    step = int(sys.argv[4]) if len(sys.argv) > 4 else 5
    mem = bytes(e.mu.mem_read(0, e.size))
    meshes = find_meshes(e, mem)
    node = next(nd for nd in tracks.load(name) if nd.kind == 'object' and nd.name == obj)
    # the scene of this file: the mesh of that name whose track set has the node's rotation key count
    cands = [m for m in meshes.get(obj, []) if e.d(m + 0x90) and e.i(e.d(m + 0x90) + 0x18) ==
             len(node.tracks['rot'].keys)]
    mesh = cands[-1]
    ts = e.d(mesh + 0x90)
    print(f'mesh {obj} at {mesh:#x}, track set {ts:#x}, morph keys {e.i(ts + 0x28)}')
    geo = e.d(mesh + 0x164)
    nv = e.i(geo)
    # the morph targets' own (original) geometry: +0x168 if set, else +0x164
    targets = {}
    if 'morph' in node.tracks:
        arr = e.d(ts + 0x70)
        for i in range(e.i(ts + 0x28)):
            t = e.d(arr + 0x24 * i + 8)
            g = e.d(t + 0x168) or e.d(t + 0x164)
            nm = bytes(e.mu.mem_read(e.d(t + 0x74), 32)).split(b'\0')[0].decode('latin1')
            targets[nm] = verts(e, g, nv)
    worst_m = worst_v = worst_n = 0.0
    last = max(k.frame for tr in node.tracks.values() for k in tr.keys)
    prev_blend = None
    nan_frames = []
    for frame in range(0, last + 60, step):
        e.call(0x4299bc, eax=mesh, edx=frame)
        M = [[e.f(mesh + 8 + 12 * r + 4 * c) for c in range(3)] for r in range(3)]
        m = tracks.qmatrix(node.tracks['rot'].eval(frame))
        if any(x != x for row in m for x in row):       # the NaN of an ease (tracks.ease): both must be NaN
            nan_frames.append(frame)
            if not all(x != x for row in M for x in row):
                print(f'frame {frame}: the model is NaN, the original is not')
        else:
            worst_m = max(worst_m, max(abs(M[r][c] - m[r][c]) for r in range(3) for c in range(3)))
        if targets:
            blend = node.tracks['morph'].eval(frame)
            if blend is None:
                blend = prev_blend          # frame 0, or held: the geometry is not touched
            prev_blend = blend
            if blend is None:
                continue
            a, b, u = blend
            got = verts(e, geo, nv)
            if u != u:
                nan_frames.append(frame)
                if not all(x != x for x in got[0][0]):
                    print(f'frame {frame}: the model\'s morph is NaN, the original is not')
                continue
            for (p, nrm), (pa, na), (pb, nb) in zip(got, targets[a], targets[b]):
                q = [x + (y - x) * u for x, y in zip(pa, pb)]
                nn = [x + (y - x) * u for x, y in zip(na, nb)]
                ln = math.sqrt(sum(x * x for x in nn)) or 1.0
                nn = [x / ln for x in nn]
                worst_v = max(worst_v, max(abs(x - y) for x, y in zip(p, q)))
                worst_n = max(worst_n, max(abs(x - y) for x, y in zip(nrm, nn)))
    print(f'frames 0..{last + 59} step {step}: rotation matrix {worst_m:.2e}, morphed vertices {worst_v:.2e}, '
          f'normals {worst_n:.2e} (the original normalises with a table)')
    if nan_frames:
        print(f'NaN (eased key with no ease on the next key) in both at frames {sorted(set(nan_frames))}')


if __name__ == '__main__':
    main()
