"""Side-by-side check of remake frames against the original's capture.

    python3 tools/compare.py OUT.jpg --shots DIR R1 R2 ...      (run inside the toolbox: numpy + PIL)

R are records of the capture (hyper/re/full.frames record R: the 320x240 screen on show from program time
(R + 1) / 59.94048 s; the demo's picture is lines 20..219; see hyper/re/NOTES.md). The remake renders record R with
`hyper-remake --refshots R1,R2,... --shotdir DIR`, which writes DIR/shot_r<R>.png (R with two decimals). Left = the
capture, right = the remake; one row per record, labelled with the record, the music position, the part's frame
routine and its counter.
Options:
  --frames FILE      capture (default ../../re/full.frames relative to this script; full.ticks next to it)
  --panel WxH        size of each half (default 480x360)
  --crop X,Y,W,H     zoom both into this rectangle of picture coordinates (320x200 space)
  --score            print the mean absolute RGB difference (0..255) per record, remake area-downscaled to 320x200
  --smooth           show the original with bilinear instead of nearest-neighbour scaling
  --offset N         compare the remake's record R with the capture's record R + N
"""
import argparse
import os
import struct

import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
W, H, TOP = 320, 240, 20          # the capture's screen and the first line of the 320x200 picture

ap = argparse.ArgumentParser()
ap.add_argument('out')
ap.add_argument('records', nargs='+', type=float)
ap.add_argument('--shots', required=True)
ap.add_argument('--frames', default=os.path.join(HERE, '..', '..', 're', 'full.frames'))
ap.add_argument('--panel', default='480x360')
ap.add_argument('--crop')
ap.add_argument('--score', action='store_true')
ap.add_argument('--smooth', action='store_true')
ap.add_argument('--offset', type=int, default=0)
a = ap.parse_args()

pw, ph = map(int, a.panel.split('x'))
data = np.memmap(a.frames, dtype=np.uint8, mode='r')
assert bytes(data[:8]) == b'HYPRFRM1', 'not a Hyperventilation capture'
w, h, RECORD, HEADER = struct.unpack('<IIII', bytes(data[8:24]))
assert (w, h) == (W, H)
nrec = (len(data) - HEADER) // RECORD
ticks = {}
for line in open(os.path.splitext(a.frames)[0] + '.ticks'):
    if line.startswith('#'):
        continue
    f = line.split()
    if len(f) >= 12:
        ticks[int(f[0])] = (int(f[2]), int(f[4]), f[8], int(f[5]))   # order, row, frame routine, part counter


def capture(k):
    """The 320x200 picture of record k (RGB)."""
    o = HEADER + k * RECORD
    return np.asarray(data[o:o + W * H * 3]).reshape(H, W, 3)[TOP:TOP + 200]


crop = tuple(map(float, a.crop.split(','))) if a.crop else (0, 0, 320, 200)
try:
    font = ImageFont.truetype('DejaVuSans-Bold.ttf', 16)
except OSError:
    font = ImageFont.load_default()
sheet = Image.new('RGB', (2 * pw, ph * len(a.records)))
d = ImageDraw.Draw(sheet)
for i, r in enumerate(a.records):
    k = int(np.floor(r)) + a.offset
    y = i * ph
    if 0 <= k < nrec:
        orig = Image.fromarray(np.ascontiguousarray(capture(k)))
        cx, cy, cw, chh = crop
        orig = orig.crop((int(cx), int(cy), int(cx + cw), int(cy + chh)))
        orig = orig.resize((pw, ph), Image.BILINEAR if a.smooth else Image.NEAREST)
        sheet.paste(orig, (0, y))
    path = os.path.join(a.shots, 'shot_r%07.2f.png' % r)
    score = None
    if os.path.exists(path):
        rem = Image.open(path).convert('RGB')
        rw, rh = rem.size
        if a.score and 0 <= k < nrec:
            small = np.asarray(rem.resize((320, 200), Image.BOX), dtype=np.int32)
            score = np.abs(small - capture(k).astype(np.int32)).mean()
        cx, cy, cw, chh = crop
        rem = rem.crop((int(cx * rw / 320), int(cy * rh / 200), int((cx + cw) * rw / 320), int((cy + chh) * rh / 200)))
        sheet.paste(rem.resize((pw, ph), Image.LANCZOS), (pw, y))
    else:
        d.text((pw + 10, y + 10), 'missing ' + os.path.basename(path), fill=(255, 80, 80), font=font)
    t = ticks.get(k)
    label = 'record %d  %s' % (k, '%d:%02d  frame %s  counter %d' % t if t else '')
    if score is not None:
        label += '  diff %.1f' % score
        print('record %.2f (capture %d): mean abs diff %.2f' % (r, k, score))
    d.text((6, y + 4), label, fill=(255, 255, 0), font=font)
    d.text((pw + 6, y + 4), 'remake %.2f' % r, fill=(255, 255, 0), font=font)
sheet.save(a.out, quality=90)
print('wrote', a.out)
