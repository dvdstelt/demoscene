"""Which capture record shows a hooked frame: compares the back buffer that a hook saved (before the end of the
frame) with the records of full.frames around the hook's refresh period.

usage (inside the toolbox, from hyper/re):
  python3 models/scenes-b/check_capture.py models/scenes-b/runs/blob.hk.pkl blob_end [--every 10] [--frames full.frames]
Prints per checked frame: the hook's refresh period, t, and for records period - 1 .. period + 2 the number of
pixels that differ.
"""
import os
import pickle
import sys

import numpy as np

sys.path.insert(0, os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')))
from sheet import open_frames, rgb  # noqa: E402


def main():
    recs = [r for r in pickle.load(open(sys.argv[1], 'rb')) if r['kind'] == sys.argv[2]]
    every = int(sys.argv[sys.argv.index('--every') + 1]) if '--every' in sys.argv else 10
    path = sys.argv[sys.argv.index('--frames') + 1] if '--frames' in sys.argv else 'full.frames'
    raw, n = open_frames(path)
    same = 0
    for e in recs[::every]:
        buf = np.frombuffer(e['buf'], np.uint8).reshape(200, 320, 4)[:, :, 2::-1].astype(int)
        res = []
        for k in range(e['frame'] - 1, e['frame'] + 3):
            if k >= n:
                break
            sc = rgb(raw, k)[20:220].astype(int)
            res.append((k - e['frame'], int((np.abs(sc - buf).max(-1) > 0).sum())))
        same += any(d == 0 for _, d in res)
        print(e['frame'], e['t'], res)
    print('exact match in', same, 'of', len(recs[::every]))


if __name__ == '__main__':
    main()
