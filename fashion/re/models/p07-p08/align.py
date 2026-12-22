"""Compares the remake's parts 07 and 08 with the capture in levels of light, at the capture's instants and shifted in time.

usage (in fashion/re, inside the toolbox):
    python3 -B models/p07-p08/align.py REMAKE 07|08 [--sheet OUT.jpg] [--offsets 0,-1,1] RECORD ...
Per record and offset (refreshes added to the remake's time): the mean absolute difference (0..255) and the mean signed
difference, remake minus capture, over the original's pixels. Part 08's capture is mixed first the way the remake mixes it:
the three lights' cells, a third of the light each (80 x 128 cells). The sheet has the capture left and the remake right.
"""
import argparse
import os
import subprocess
import sys
import tempfile

import numpy as np
from PIL import Image

sys.path.insert(0, 'models/p07-p08')
sys.path.insert(0, '.')
from parts import lights_of  # noqa: E402
from sheet import open_frames, read_ticks, rgb  # noqa: E402

HZ = 25175000 / (800 * 449)
GAMMA = 2.2


def mixed(rec):
    """a record of part 08 as the eye sees it: 128 x 80 cells, 0..255"""
    levels, _, _ = lights_of(rec)
    if levels is None:
        return np.zeros((128, 80, 3))
    pal = rec[5].astype(float) / 63
    return (sum(pal[64 * i + v] ** GAMMA for i, v in enumerate(levels)) / 3) ** (1 / GAMMA) * 255


def original(rec, part):
    return mixed(rec) if part == '08' else rgb(rec).astype(float)


def shrunk(im, part):
    if part == '08':                                          # the 384 scan lines from 8.5 on
        w, h = im.size
        return np.asarray(im.resize((80, 128), Image.BOX, (0, 8.5 / 400 * h, w, 392.5 / 400 * h))).astype(float)
    w, h = im.size
    return np.asarray(im.resize((320, 133), Image.BOX, (0, 0, w, h * 133 * 3 / 400))).astype(float)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('remake')
    ap.add_argument('part')
    ap.add_argument('records', nargs='+', type=int)
    ap.add_argument('--sheet')
    ap.add_argument('--offsets', default='0')
    a = ap.parse_args()
    offsets = [float(o) for o in a.offsets.split(',')]
    frames, ticks = open_frames('dump/full.frames'), read_ticks('dump/full.ticks')
    out = tempfile.mkdtemp(prefix='fashion-align-')
    want = [float(ticks[k][1]) * HZ + o for k in a.records for o in offsets]
    p = subprocess.run([a.remake, '--refshots', ','.join('%.2f' % r for r in want), '--shotdir', out, '--shotsize', '1280x960'],
                       capture_output=True, text=True)
    if p.returncode:
        sys.exit(p.stdout + p.stderr)
    rows = []
    for i, k in enumerate(a.records):
        want_im = original(frames[k], a.part)
        line = 'record %d ' % k
        for j, o in enumerate(offsets):
            im = Image.open(os.path.join(out, 'shot_r%07.2f.png' % want[i * len(offsets) + j])).convert('RGB')
            d = shrunk(im, a.part) - want_im
            line += '  %+.2f: %.2f (%+.2f)' % (o, np.abs(d).mean(), d.mean())
            if j == 0:
                rows.append((Image.fromarray(want_im.round().clip(0, 255).astype(np.uint8)).resize((480, 346), Image.NEAREST), im))
        print(line)
    if a.sheet:
        sheet = Image.new('RGB', (964, 364 * len(rows)), (60, 60, 60))
        for i, (l, r) in enumerate(rows):
            sheet.paste(l, (0, 364 * i + 7))
            sheet.paste(r.resize((480, 360), Image.LANCZOS), (484, 364 * i))
        sheet.save(a.sheet, quality=92)
    for f in os.listdir(out):
        os.remove(os.path.join(out, f))
    os.rmdir(out)


if __name__ == '__main__':
    main()
