"""Convert run_fashion.py's .frames to an MP4 (no sound).

usage: python3 frames2mp4.py full.frames out.mp4 [--from SEC] [--to SEC] [--all] [--size 960x720]
                             [--vcodec "-c:v libopenh264 -b:v 12M"]

Every record is one screen refresh, at 70.086 Hz except in the 640x480 mode (59.94 Hz) and the 320x256 mode (57.64 Hz). The video
has a constant 70.086 frames per second and shows at each of its frames the refresh that is on screen then, at 4:3 whatever
the mode. It starts where the remake's time 0 is: the music player's first interrupt, 0.438 s after the program's start.
--from / --to are seconds relative to that; --all starts at program start.
"""
import argparse
import bisect
import shutil
import subprocess

import numpy as np
from PIL import Image

from sheet import open_frames, rgb, read_ticks

FPS = 25175000 / (800 * 449)
MUSIC_START = 0.438075          # program time (s) of the remake's time 0 (Soundtrack::kProgramStart in remake/src/music.h)

ap = argparse.ArgumentParser()
ap.add_argument('frames')
ap.add_argument('out')
ap.add_argument('--from', dest='t0', type=float, default=0.0)
ap.add_argument('--to', dest='t1', type=float, default=1e9)
ap.add_argument('--all', action='store_true')
ap.add_argument('--size', default='960x720')
ap.add_argument('--vcodec', default='-c:v libopenh264 -b:v 12M')
a = ap.parse_args()

frames = open_frames(a.frames)
ticks = read_ticks(a.frames.rsplit('.', 1)[0] + '.ticks')
times = [float(t[1]) for t in ticks][:len(frames)]
base = 0.0 if a.all else MUSIC_START
t0, t1 = base + a.t0, min(base + a.t1, times[-1])
w, h = (int(x) for x in a.size.split('x'))
cmd = (['flatpak-spawn', '--host'] if shutil.which('ffmpeg') is None else []) + [
    'ffmpeg', '-hide_banner', '-loglevel', 'error', '-y', '-f', 'rawvideo', '-pix_fmt', 'rgb24',
    '-s', '%dx%d' % (w, h), '-r', '%.6f' % FPS, '-i', '-'] + a.vcodec.split() + ['-pix_fmt', 'yuv420p', a.out]
p = subprocess.Popen(cmd, stdin=subprocess.PIPE)
n = int((t1 - t0) * FPS)
last, img = None, None
for i in range(n):
    k = max(bisect.bisect_right(times, t0 + i / FPS + 1e-6) - 1, 0)
    if k != last:
        img = np.asarray(Image.fromarray(rgb(frames[k])).resize((w, h), Image.NEAREST)).tobytes()
        last = k
    p.stdin.write(img)
p.stdin.close()
p.wait()
print('wrote %s: %d frames, %.2f s' % (a.out, n, n / FPS))
