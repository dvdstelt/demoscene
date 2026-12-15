"""Render every record of the part (5933..7593) with the model and compare with the capture: indices of the whole
320x240 screen and the DAC. A new frame is shown when the latched start address changes; its callback count is
found by trying n = irqs - 5718 - 1 first (the rule when every refresh is drawn), then neighbours.

python3 verify.py [first last]   prints a summary and writes verify.log
"""
import sys
import numpy as np
from capture import record, ticks
from setup_model import build
import model

K0, K1 = (int(sys.argv[1]), int(sys.argv[2])) if len(sys.argv) > 2 else (5933, 7594)
FIRST = 5933            # record of the part's start (timer installed); irqs counted from t[FIRST]['irqs']
tabs = build()
t = ticks()

# the part's variables at the part start (snapshot) are the file's values the model starts from
from snaputil import load, Mem, fd  # noqa: E402
_m = Mem(load('part_63069.snap'))
for a in [0x61c44, 0x61c48, 0x61c4c, 0x61c50, 0x61c54, 0x61c58, 0x61c68, 0x61eb0, 0x61eb4, 0x61ebc, 0x61ec0,
          0x61ee8, 0x61eec, 0x62228, 0x6222c, 0x62230]:
    assert _m.d(a) == fd(a), hex(a)
assert not np.asarray(load('part_63069.snap')['vga']['planes']).any()      # video memory cleared by main
base = t[FIRST]['irqs']


CB_REC = {}
for kk in range(FIRST, max(t) + 1):
    CB_REC.setdefault(t[kk]['irqs'] - base, kk)


def order_at(n):
    """music order (the player's copy [0x3d986]) seen by callback n (1-based): the order of the first record whose
    timer interrupt count includes callback n"""
    return t[CB_REC.get(n, max(t))]['order']


states = [model.State()]
for n in range(1, K1 - FIRST + 8):
    s = states[-1].copy(); s.callback(order_at(n)); states.append(s)

pages = {0: np.zeros((240, 320), np.uint8), 0x4b00: np.zeros((240, 320), np.uint8),
         0x9600: np.zeros((240, 320), np.uint8), 0xa000: np.zeros((240, 320), np.uint8)}
v = model.State().v
log = open('verify.log', 'w')
prev = t[FIRST]['start']
nframes = nexact = 0
idx_bad = dac_bad = 0
seq = []                 # (record, n) of every new frame
first_draw = True
for k in range(K0, K1):
    r = t[k]
    idx, dac = record(k)
    if r['start'] != prev and k > FIRST:
        # a new frame: the page just latched was drawn with callback count n
        guess = r['irqs'] - base - 1
        best = None
        for n in [guess, guess - 1, guess + 1, guess - 2, guess + 2, guess - 3]:
            if n < 0:
                continue
            st = states[n].copy(); st.v = v
            img = model.render(st, tabs)
            page = pages[r['start']].copy()
            w = img >= 0
            sub = page[20:220]
            sub[w] = img[w]
            d = int((page != idx).sum())
            if best is None or d < best[1]:
                best = (n, d, st.v, page)
            if d == 0:
                break
        n, d, v, page = best
        pages[r['start']] = page
        nframes += 1
        nexact += d == 0
        seq.append((k, n))
        log.write('%d new frame page %04x n %d (irqs-1 %d) diff %d v %d\n' % (k, r['start'], n, r['irqs'] - base - 1, d, v))
    prev = r['start']
    page = pages[r['start']]
    di = int((page != idx).sum())
    idx_bad += di != 0
    # DAC: fade of the frame started during this record
    m = None
    for c in [r['irqs'] - base, r['irqs'] - base - 1, r['irqs'] - base + 1, r['irqs'] - base - 2]:
        if 0 <= c < len(states) and (model.palette(states[c].fade).reshape(256, 3) == dac).all():
            m = c
            break
    if m is None and (dac == model.PAL.reshape(256, 3)).all():
        m = 'main'          # main's DAC (the palette at full brightness) before the part's first frame
    dac_bad += m is None
    log.write('%d start %04x idx diff %d dac n %s (irqs %d) order %02x:%02x\n' % (k, r['start'], di, m, r['irqs'] - base,
                                                                              r['order'], r['row']))
print('records %d..%d: %d new frames, %d exact; records with index differences %d; records whose DAC is no model '
      'palette %d' % (K0, K1 - 1, nframes, nexact, idx_bad, dac_bad))
np.save('frame_seq.npy', np.array(seq))
