"""Run the original camera update 0x415128 on a snapshot's memory for many keyframes and compare the camera
matrix, position, cot(fov/2) and the scaled view matrix with the model (tracks.py + the look-at / roll / FOV of
notes-engine.md section 7).

usage (inside the toolbox, from hyper/re):
  python3 models/engine/check_camera.py snaps/f2236.snap SPACE2.3DS [step]
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import emu  # noqa: E402
import snapmem  # noqa: E402
import tracks  # noqa: E402


def camera_model(cam, tgt, frame, zoom=1.0):
    pos = cam.tracks['pos'].eval(frame)
    target = tgt.tracks['pos'].eval(frame) if tgt else pos
    roll = cam.tracks['roll'].eval(frame) if 'roll' in cam.tracks else 0.0
    fov = cam.tracks['fov'].eval(frame)
    fv = [target[i] - pos[i] for i in range(3)]
    ln = math.sqrt(sum(x * x for x in fv))
    fx, fy, fz = (x / ln for x in fv)
    h = 1 / math.sqrt(fx * fx + fz * fz)
    a, b = fx * h, fz * h
    R0 = [b, 0.0, -a]
    R1 = [-a * fy, a * fx + b * fz, -b * fy]
    R2 = [fx, fy, fz]
    th = -roll
    c, s = math.cos(th), math.sin(th)
    r0 = [c * R0[i] + s * R1[i] for i in range(3)]
    r1 = [c * R1[i] - s * R0[i] for i in range(3)]
    fov = min(fov, 1.50796447)
    cot = 1 / math.tan(fov * zoom * 0.5)     # zoom = [0x455a88], the core scope's zoom pulse (1 outside it)
    return [r0, r1, R2], pos, cot


def main():
    e = emu.Emu(sys.argv[1])
    nodes = tracks.load(sys.argv[2])
    step = int(sys.argv[3]) if len(sys.argv) > 3 else 7
    scene, cams = snapmem.scene_of(snapmem.Mem(sys.argv[1]), nodes)
    if scene is None:
        sys.exit('no scene in the snapshot has this file\'s cameras')
    for nd in nodes:
        if nd.kind != 'camera' or nd.name not in cams:
            continue
        tgt = next((t for t in nodes if t.kind == 'target' and t.name == nd.name), None)
        cam = cams[nd.name]
        last = max(k.frame for tr in nd.tracks.values() for k in tr.keys)
        if tgt:
            last = max(last, max(k.frame for k in tgt.tracks['pos'].keys))
        worst_m = worst_p = worst_c = 0.0
        where = None
        for frame in list(range(0, last + 60, step)):
            e.call(0x415128, eax=cam, edx=frame)
            M = [[e.f(cam + 8 + 12 * r + 4 * k) for k in range(3)] for r in range(3)]
            P = [e.f(cam + 0x2c + 4 * k) for k in range(3)]
            cot = e.f(cam + 0xbc)
            m, p, ct = camera_model(nd, tgt, frame, e.f(0x455a88))
            dm = max(abs(M[r][k] - m[r][k]) for r in range(3) for k in range(3))
            dp = max(abs(P[k] - p[k]) for k in range(3)) / max(1.0, max(abs(x) for x in p))
            dc = abs(cot - ct)
            if dm > worst_m:
                worst_m, where = dm, frame
            worst_p, worst_c = max(worst_p, dp), max(worst_c, dc)
        print(f'{nd.name}: frames 0..{last + 59} step {step}: matrix {worst_m:.2e} (frame {where}), '
              f'position (relative) {worst_p:.2e}, cot {worst_c:.2e}')


if __name__ == '__main__':
    main()
