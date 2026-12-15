"""Check the reference capture against the frame loop's palette handling, using a scene log for the loop tops.

usage: python3 capture_check.py FRAMES PART PALETTE_GIF LOG [LOG ...] [--names] [--frame0=N]
  --frame0=N: the .frames file starts at refresh N (a resumed run), as in sheet.py.
  --names-from=R: only the ending check, from record R on (no log needed; PALETTE_GIF and LOG are ignored).
  For every record from the part's first loop top to its last: the DAC must be fade[i] >> 2 (fade = 0x10f64 from
  black to the GIF's palette), with i = c_top for c_top < 63, the fade out (parts 3 and 5) 63 - (c_top - start), else
  the last index set, where c_top is the counter at the last loop top at or before the record (the palette is set at the top, the
  record shows it). Prints the records that do not match.
  --names (part 9): also checks the ending: after the loop, the screen is black with contr / oxyge / tank.gif in
  rows 84..115 and the names' palette, then the fade to black over 128 refreshes.
"""
import os
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', '..'))
from sheet import open_frames, indexed  # noqa: E402
import looplog  # noqa: E402

FILES = os.path.join(HERE, '..', '..', 'unpacked', 'files')
FADE_OUT = {3: (5881, 5740), 5: (6161, 6020)}


def gif(name):
    im = Image.open(os.path.join(FILES, name))
    return np.array(im), np.array(im.getpalette(), np.int64)[:768]


def fade(frm, to):
    frm = np.zeros(768, np.int64) if frm is None else frm
    to = np.zeros(768, np.int64) if to is None else to
    i = np.arange(64)[:, None]
    return ((frm[None, :] * 256 + i * (to - frm)[None, :] * 4) >> 8)


def main():
    args = [x for x in sys.argv[1:] if not x.startswith('--')]
    frames, part, palgif, logs = args[0], int(args[1]), args[2], args[3:]
    f0 = ([int(x.split('=')[1]) for x in sys.argv if x.startswith('--frame0=')] or [0])[0]
    raw, n = open_frames(frames)
    n += f0

    def at(raw, r):
        return indexed(raw, r - f0)

    names_from = [int(x.split('=')[1]) for x in sys.argv if x.startswith('--names-from=')]
    if names_from:
        names_scan(raw, names_from[0], n, at)
        return
    _, pal = gif(palgif)
    tab = fade(None, pal)
    ev = [e for e in looplog.read(logs) if e['part'] == part]
    tops = sorted({e['frame']: e for e in ev if e['kind'] == 'top'}.values(), key=lambda e: e['frame'])
    first, last = tops[0]['frame'], tops[-1]['frame']
    # the palette index each loop top sets (none: the palette stays)
    cur = None
    for t in tops:
        c = t['counter']
        if c < 63:
            cur = c
        if part in FADE_OUT:
            s, d = FADE_OUT[part]
            if c > d and 0 <= c - s < 63:
                cur = 63 - (c - s)
        t['pal'] = cur
    bad = []
    k = 0
    checked = 0
    for r in range(first, min(last + 1, n)):
        while k + 1 < len(tops) and tops[k + 1]['frame'] <= r:
            k += 1
        c, i = tops[k]['counter'], tops[k]['pal']
        want = (tab[i] >> 2)
        _, dac = at(raw, r)
        got = dac.reshape(-1).astype(np.int64)
        checked += 1
        if not (got == want).all():
            match = [j for j in range(64) if ((tab[j] >> 2) == got).all()]
            bad.append((r, c, i, match))
    print('part %d: records %d..%d, %d checked, %d palettes not as expected' % (part, first, last, checked, len(bad)))
    for b in bad[:20]:
        print('  record %d counter %d: expected fade[%d], got %s' % (b[0], b[1], b[2], b[3] or 'no fade entry'))
    if '--names' in sys.argv:
        names_scan(raw, last, n, at)

def names_scan(raw, first, n, at):
    """Part 9's ending: per record from first on, which name picture is in rows 84..115 of an otherwise black screen
    (or black, or something else) and which step of the names -> black fade the palette is; prints the changes."""
    names = {}
    for nm in ('contr', 'oxyge', 'tank'):
        names[nm] = gif(nm + '.gif')
    npal = names['oxyge'][1]
    ntab = fade(npal, None)
    seen = []
    for r in range(first, n):
        px, dac = at(raw, r)
        got = dac.reshape(-1).astype(np.int64)
        what = 'other (3D)'
        for nm, (pix, _) in names.items():
            if (px[84:116] == pix).all() and not px[:84].any() and not px[116:].any():
                what = nm
        if not px.any():
            what = 'black'
        pi = [j for j in range(64) if ((ntab[j] >> 2) == got).all()]
        p = 'black' if not got.any() else ('fade[%d]' % pi[0] if pi else 'other')
        key = (what, p)
        if not seen or seen[-1][1] != key:
            seen.append((r, key))
    for r, (what, p) in seen:
        print('  from record %d: picture %s, palette %s' % (r, what, p))


if __name__ == '__main__':
    main()
