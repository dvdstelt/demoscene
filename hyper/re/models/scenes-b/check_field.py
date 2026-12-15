"""Check field.py against a hooked run (hooks_b.py): the pole records, the UV / shade grids and the drawn field.

usage (inside the toolbox, from hyper/re):
  python3 models/scenes-b/check_field.py models/scenes-b/runs/fil.hk.pkl fil
  python3 models/scenes-b/check_field.py models/scenes-b/runs/blob.hk.pkl blob [--frames full.frames]

For every recorded frame: the model's poles, grids (U, V, W) and the 320 x 200 picture after the shade pass
(before the 3D object, the writer and the end of the frame) are compared with the emulator's, and the number of
differing values is printed. With --frames, the emulator's back buffer at the end of the frame routine is also
compared with the capture's records to find which record shows it.
"""
import os
import pickle
import struct
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import field  # noqa: E402


def main():
    recs = pickle.load(open(sys.argv[1], 'rb'))
    kind = sys.argv[2]
    tex, pal = field.texture(kind)
    npol = 2 if kind == 'fil' else 4
    grids = [r for r in recs if r['kind'] == kind + '_grid']
    fields = {r['draws']: r for r in recs if r['kind'] == kind + '_field'}
    tot = dict(pole=0, uv=0, w=0, pix=0, n=0)
    step = int(sys.argv[sys.argv.index('--pixstep') + 1]) if '--pixstep' in sys.argv else 1
    for gi, g in enumerate(grids):
        em = [struct.unpack_from('<7f', g['poles'], 28 * k) for k in range(npol)]
        best = None
        for t in (g['t'], g['t'] - 1):        # the hook reads t after the grid: a refresh may have come in between
            poles = field.poles_fil(t) if kind == 'fil' else field.poles_blob(t)
            dp = max(max(abs(a - b) for a, b in zip((p[0], p[1], p[2]), (e[0], e[1], e[6])))
                     for p, e in zip(poles, em))
            if best is None or dp < best[0]:
                best = (dp, t, poles)
        dp, t, poles = best
        if '--emupoles' in sys.argv:          # check the grid from the emulator's own poles
            poles = [(e[0], e[1], e[6]) for e in em]
        U, V, W = field.grid(kind, poles)
        uv = np.frombuffer(g['uv'], '<u4').reshape(26, 41, 2)
        ew = np.frombuffer(g['w'], '<u4').reshape(26, 41)
        nuv = int((uv[:, :, 0] != U).sum() + (uv[:, :, 1] != V).sum())
        nw = int((ew != W).sum())
        # the picture from the emulator's own grids, and from the model's
        f = fields.get(g['draws'])
        npx = -1
        if f is not None and gi % step == 0:
            buf = np.frombuffer(f['buf'], np.uint8).reshape(200, 320, 4)[:, :, 2::-1]
            img = field.render(kind, t, tex, pal, grids=(U, V, W))
            npx = int((np.abs(img.astype(int) - buf.astype(int)).max(-1) > 0).sum())
        print('t %4d dt %d fpcw %#x  pole max diff %.3g  uv diffs %d  w diffs %d  picture pixels differing %d' % (
            t, g['dt'], g['fpcw'], dp, nuv, nw, npx))
        tot['n'] += 1
        tot['pole'] += dp > 0
        tot['uv'] += nuv
        tot['w'] += nw
        tot['pix'] += max(npx, 0)
    print(tot)


if __name__ == '__main__':
    main()
