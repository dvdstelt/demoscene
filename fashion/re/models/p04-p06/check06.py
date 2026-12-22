"""Compares the remake's part 06 with the integer model (part06.py), whose frames are whole (the capture's are torn).

usage (in fashion/re, inside the toolbox): python3 -B models/p04-p06/check06.py REMAKE FRAME ...
For each frame of the part: the mean absolute difference (0..255) with the model's frame, its neighbours and shifts by a
pixel (the smallest must be the frame itself, unshifted), and the mean colour of both.
"""
import os
import subprocess
import sys
import tempfile

import numpy as np
from PIL import Image

sys.path[:0] = ['.', 'models/engine', 'models/p04-p06']
from part06 import Part06  # noqa: E402

FIRST = 2602.26                       # r of the part's frame 1 (record 2553)


def main():
    remake, want = sys.argv[1], [int(a) for a in sys.argv[2:]]
    clock = [l.split() for l in open('dump/full.clock') if l.startswith('06 ')]
    img = open('unpacked/files/06.bin', 'rb').read()[0x20:]
    pal = np.frombuffer(img, np.uint8, 768, 0x10afc).reshape(-1, 3) * (255 / 63.0)
    p, model = Part06(), {}
    for n in range(1, max(want) + 2):
        now = int(clock[n - 2][4]) if n > 1 else 0
        before = int(clock[n - 3][4]) if n > 2 else 0
        at = (int(clock[n - 2][6]), int(clock[n - 2][7])) if n > 1 else (0x10, 0)
        p.frame(now - before, at[0] >= 0x12 and at[1] >= 0x28)
        model[n] = pal[p.mean[:64000].reshape(200, 320)]
    with tempfile.TemporaryDirectory() as d:
        r = ['%.4f' % (FIRST + n - 1) for n in want]
        subprocess.run([remake, '--refshots', ','.join(r), '--shotdir', d, '--shotsize', '1280x960', '--original-art'],
                       check=True, capture_output=True)
        for n, f in zip(want, sorted(os.listdir(d))):
            a = np.asarray(Image.open(os.path.join(d, f)).convert('RGB').resize((320, 200), Image.BOX)).astype(float)
            diff = lambda b, x=0, y=0: np.abs(np.roll(a, (y, x), (0, 1)) - b)[2:-2, 2:-2].mean()
            print('frame %d: %.2f; before %.2f, after %.2f; left %.2f, right %.2f, up %.2f, down %.2f; mean %.2f, model %.2f' % (
                n, diff(model[n]), diff(model[n - 1]) if n > 1 else 0, diff(model[n + 1]), diff(model[n], -1), diff(model[n], 1),
                diff(model[n], 0, -1), diff(model[n], 0, 1), a.mean(), model[n].mean()))


if __name__ == '__main__':
    main()
