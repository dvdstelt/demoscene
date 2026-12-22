"""Side-by-side check of remake frames against the original's capture.

    python3 -B tools/compare.py OUT.jpg [options] R1 R2 ...      (in fashion/remake, inside the toolbox)

R are refreshes of the program (r in src/demo.h: program time x 70.0863 Hz); the script takes the record of the capture that
is on screen at r. It renders the remake itself (--remake PROGRAM, default build/fashion-remake) into a temporary folder.
Left = the capture, right = the remake; one row per R, labelled with r, the record, the music position and the part.
Options:
  --frames FILE    another capture (default ../re/dump/full.frames; its .ticks next to it). For a preview made with
                   --from-part, --shift S adds S to r before the record is looked up
  --part NN        R are relative to the start of part NN (main's call: 03 .. 14, sys, end) in the remake and in the
                   capture alike, so previews (--from-part) compare without --shift
  --panel WxH      size of each half (default 480x360)
  --crop X,Y,W,H   zoom both into this rectangle of picture coordinates (320 x 200 space)
  --size WxH       size the remake renders (default 1280x960)
  --score          print the mean absolute RGB difference (0..255) per R, the remake averaged down to the original's pixels
  --original-art   render the remake with the original's pixels
  --keep DIR       keep the remake's frames there
"""
import argparse
import bisect
import os
import re
import shutil
import subprocess
import sys
import tempfile

import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
RE = os.path.join(HERE, '..', '..', 're')
sys.path.insert(0, RE)
from sheet import open_frames, rgb, read_ticks  # noqa: E402

HZ = 25175000 / (800 * 449)

ap = argparse.ArgumentParser()
ap.add_argument('out')
ap.add_argument('r', nargs='+', type=float)
ap.add_argument('--frames', default=os.path.join(RE, 'dump', 'full.frames'))
ap.add_argument('--shift', type=float, default=0)
ap.add_argument('--part')
ap.add_argument('--panel', default='480x360')
ap.add_argument('--crop')
ap.add_argument('--size', default='1280x960')
ap.add_argument('--score', action='store_true')
ap.add_argument('--original-art', action='store_true')
ap.add_argument('--remake', default=os.path.join(HERE, '..', 'build', 'fashion-remake'))
ap.add_argument('--keep')
a = ap.parse_args()

prefix = a.frames.rsplit('.', 1)[0]
frames = open_frames(a.frames)
ticks = read_ticks(prefix + '.ticks')[:len(frames)]
times = [float(t[1]) * HZ for t in ticks]
base_remake = base_capture = 0.0
if a.part:
    cues = subprocess.run([a.remake, '--cues'], capture_output=True, text=True).stdout
    name = a.part if a.part in ('sys', 'end') else 'p%02d' % int(a.part)
    base_remake = next(float(l.split()[2]) for l in cues.splitlines() if l.split() and l.split()[0] == name)
    log = open(prefix + '.log').read()
    base_capture = float(re.search(r'part %s starts: frame \d+, time ([\d.]+)' % a.part, log).group(1)) * HZ

out = a.keep or tempfile.mkdtemp(prefix='fashion-cmp-')
os.makedirs(out, exist_ok=True)
want = [base_remake + r for r in a.r]
cmd = [a.remake, '--refshots', ','.join('%.4f' % r for r in want), '--shotdir', out, '--shotsize', a.size]
p = subprocess.run(cmd + (['--original-art'] if a.original_art else []), capture_output=True, text=True)
if p.returncode:
    sys.exit(p.stdout + p.stderr)

pw, ph = map(int, a.panel.split('x'))
crop = [float(v) for v in a.crop.split(',')] if a.crop else [0, 0, 320, 200]
box = lambda w, h: (crop[0] / 320 * w, crop[1] / 200 * h, (crop[0] + crop[2]) / 320 * w, (crop[1] + crop[3]) / 200 * h)
sheet = Image.new('RGB', (2 * pw + 4, len(want) * (ph + 14)), (60, 60, 60))
d = ImageDraw.Draw(sheet)
for i, r in enumerate(want):
    rc = a.r[i] + base_capture + a.shift
    k = max(bisect.bisect_right(times, rc + 1e-3) - 1, 0)
    left = Image.fromarray(rgb(frames[k]))
    right = Image.open(os.path.join(out, 'shot_r%07.2f.png' % r)).convert('RGB')
    w, h = left.size
    if a.score:
        small = np.asarray(right.resize((w, h), Image.BOX)).astype(float)
        print('r %.2f record %d: %.2f' % (r, k, np.abs(small - np.asarray(left).astype(float)).mean()))
    y = i * (ph + 14)
    sheet.paste(left.resize((pw, ph), Image.NEAREST, box(w, h)), (0, y + 14))
    sheet.paste(right.resize((pw, ph), Image.LANCZOS, box(*right.size)), (pw + 4, y + 14))
    t = ticks[k]
    d.text((2, y + 1), 'r %.2f (%+.2f)  record %d  %02x:%02x  %s' % (r, a.r[i], k, int(t[2]), int(t[3]), t[6]), fill=(255, 255, 0))
sheet.save(a.out, quality=92)
if not a.keep:
    shutil.rmtree(out)
