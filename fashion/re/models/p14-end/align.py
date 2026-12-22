"""How far the remake's picture is from a capture's in time: for each record the offset (in refreshes) at which the remake looks
most like it. usage (in the toolbox): python3 -B align.py REMAKE CAPTURE_PREFIX SHIFT RECORD ...
SHIFT = what to add to a record's time (x 70.0863) to get the program's r (0 for dump/full)"""
import os
import subprocess
import sys
import tempfile

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
from sheet import open_frames, read_ticks, rgb  # noqa: E402

remake, prefix, shift, recs = sys.argv[1], sys.argv[2], float(sys.argv[3]), [int(a) for a in sys.argv[4:]]
fr, ticks = open_frames(prefix + '.frames'), read_ticks(prefix + '.ticks')
OFF = [o / 2 for o in range(-8, 9)]
rs = {k: [float(ticks[k][1]) * 25175000 / (800 * 449) + shift + o for o in OFF] for k in recs}
d = tempfile.mkdtemp()
subprocess.run([remake, '--refshots', ','.join('%.4f' % r for k in recs for r in rs[k]), '--shotdir', d, '--shotsize', '640x480'],
               check=True, capture_output=True)
for k in recs:
    ref = rgb(fr[k]).astype(float)
    s = []
    for r in rs[k]:
        im = Image.open(os.path.join(d, 'shot_r%07.2f.png' % r)).convert('RGB').resize(ref.shape[1::-1], Image.BOX)
        s.append(np.abs(np.asarray(im).astype(float) - ref).mean())
    i = int(np.argmin(s))
    print('record %d (r %.2f): best at %+.1f (%.2f), at 0 %.2f' % (k, rs[k][len(OFF) // 2], OFF[i], s[i], s[len(OFF) // 2]))
