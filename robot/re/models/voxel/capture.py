"""Read the capture: records (indices 240x320, DAC 256x3) and the ticks of this part."""
import os
import numpy as np
from snaputil import RE
import sys
sys.path.insert(0, RE)
from sheet import open_frames  # noqa: E402

RAW, W, H_, REC, HDR, N = open_frames(os.path.join(RE, 'full.frames'))


def record(k):
    o = HDR + k * REC
    pal = np.asarray(RAW[o + 8:o + 776]).reshape(256, 3)
    idx = np.asarray(RAW[o + 776:o + 776 + W * H_]).reshape(H_, W)
    return idx, pal


def ticks():
    rows = {}
    for line in open(os.path.join(RE, 'full.ticks')):
        if line.startswith('#'):
            continue
        f = line.split()
        rows[int(f[0])] = dict(time=float(f[1]), order=int(f[2]), row=int(f[3]), count=int(f[4]), mtick=int(f[5]),
                               part=f[6], start=int(f[7], 16), flips=int(f[8]), irqs=int(f[9]), eip=int(f[11], 16))
    return rows
